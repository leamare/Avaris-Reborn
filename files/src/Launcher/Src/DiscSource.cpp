// Reads the disc of the Xbox. Its content has other names than the one of the PC, and the maps are in linear
// files: only the bytes the Xbox needs, in the order in which it reads them.
// Everything in the directories of the content is taken, also what is another file than on the disc this was made
// with. What cannot be converted keeps its form and name.
#include "LauncherTexts.h"
#include "AssetInstall.h"
#include "zlib.h"
#include <algorithm>
#include <map>
#include <set>
#include <string.h>

struct FDiscMap
{
	const char*	Name;
	Uint32		LinearSize, LinearCRC, Size, CRC;
	Uint32		Recipe, RecipeSize;		// Of MapRecipes.
};

// See MakeDiscMaps.py.
#include "DiscMaps.inc"

static const char* const DiscList[] =
{
#include "DiscList.inc"
};

static Uint32 Get32( const Uint8* Data )
{
	return Data[0] | Data[1] << 8 | Data[2] << 16 | (Uint32)Data[3] << 24;
}

static Uint32 GetCRC( const std::vector<Uint8>& Data )
{
	return (Uint32)crc32( crc32( 0, NULL, 0 ), Data.data(), (uInt)Data.size() );
}

/*-----------------------------------------------------------------------------
	The file system of the disc.
-----------------------------------------------------------------------------*/

class FDiscImage : public FAssetSource
{
public:
	explicit FDiscImage( SDL_IOStream* InStream ) : Stream( InStream, SDL_CloseIO ) {}

	bool Open( std::string& Error )
	{
		const Sint64 Length = SDL_GetIOSize( Stream.get() );
		Uint8 Volume[28];
		// An image of the whole disc has a part for video players first.
		for( const Uint64 Start : { (Uint64)0, (Uint64)0x18300000 } )
			if( ReadAt( Start + 0x10000, Volume, sizeof(Volume) ) && !memcmp( Volume, "MICROSOFT*XBOX*MEDIA", 20 ) )
			{
				Base = Start;
				End = Length;
				std::set<Uint32> Seen;
				if( AddDirectory( "", Get32( Volume + 20 ), Get32( Volume + 24 ), Seen ) )
					return true;
				Error = Tr( "The disc image is damaged" );
				return false;
			}
		Error.clear();
		return false;
	}

	bool Read( const FFile& File, const FWrite& Write, std::string& Error ) override
	{
		std::vector<char> Buffer( 256 * 1024 );
		Uint64 Left = File.Size;
		if( SDL_SeekIO( Stream.get(), Offsets.at( File.Path ), SDL_IO_SEEK_SET ) >= 0 )
			while( Left )
			{
				const size_t Count = SDL_ReadIO( Stream.get(), Buffer.data(), (size_t)std::min<Uint64>( Left, Buffer.size() ) );
				if( !Count )
					break;
				if( !Write( Buffer.data(), Count ) )
					return false;
				Left -= Count;
			}
		if( Left )
			Error = Tr( "Cannot read %s from the disc image", { File.Path } );
		return !Left;
	}

private:
	bool ReadAt( Uint64 Offset, void* Data, size_t Size )
	{
		return SDL_SeekIO( Stream.get(), Offset, SDL_IO_SEEK_SET ) >= 0 && SDL_ReadIO( Stream.get(), Data, Size ) == Size;
	}

	// The entries of a directory are a binary tree.
	bool AddDirectory( const std::string& Path, Uint32 Sector, Uint32 Size, std::set<Uint32>& Seen )
	{
		if( !Size )
			return true;
		std::vector<Uint8> Data( Size <= 1024 * 1024 ? Size : 0 );
		if( Data.empty() || !Seen.insert( Sector ).second || !ReadAt( Base + (Uint64)Sector * 2048, Data.data(), Size ) )
			return false;
		// An empty directory is filled up like the rest of a sector.
		if( Size >= 4 && Get32( Data.data() ) == 0xFFFFFFFF )
			return true;
		std::vector<Uint32> Pending( 1, 0 );
		std::set<Uint32> Done;
		while( !Pending.empty() )
		{
			const Uint32 At = Pending.back();
			Pending.pop_back();
			if( At + 14 > Size || !Done.insert( At ).second )
				return false;
			const Uint8* Entry = &Data[At];
			const Uint32 NameSize = Entry[13], FileSector = Get32( Entry + 4 ), FileSize = Get32( Entry + 8 );
			const std::string Name( (const char*)Entry + 14, std::min( NameSize, Size - At - 14 ) );
			if( Name.empty() || Name.size() != NameSize || Name.find_first_of( "/\\" ) != std::string::npos )
				return false;
			for( const Uint32 Child : { Entry[0] | Entry[1] << 8, Entry[2] | Entry[3] << 8 } )
				if( Child && Child != 0xFFFF )
					Pending.push_back( Child * 4 );
			if( Entry[12] & 0x10 )
			{
				if( !AddDirectory( Path + Name + "/", FileSector, FileSize, Seen ) )
					return false;
			}
			else
			{
				const Uint64 Offset = Base + (Uint64)FileSector * 2048;
				if( Offset + FileSize > End )
					return false;
				if( Offsets.emplace( Path + Name, Offset ).second )
					Files.push_back( { Path + Name, FileSize } );
			}
		}
		return true;
	}

	std::unique_ptr<SDL_IOStream, bool(*)( SDL_IOStream* )>	Stream;
	Uint64							Base = 0, End = 0;
	std::map<std::string, Uint64>	Offsets;
};

/*-----------------------------------------------------------------------------
	The content of the disc under the names of the PC.
-----------------------------------------------------------------------------*/

// Larger files are not read into memory to convert them.
enum { MaxMapSize = 64 * 1024 * 1024, MaxPictureSize = 16 * 1024 * 1024 };

// The pictures of the first screens are 640x480 with 32 bits, on the PC they are bitmaps with 24.
enum { PictureWidth = 640, PictureHeight = 480, PictureSize = 54 + PictureWidth * PictureHeight * 3 + 2 };

class FDiscSource : public FAssetSource
{
public:
	explicit FDiscSource( std::unique_ptr<FAssetSource> InDisc ) : Disc( std::move(InDisc) ) {}

	bool Open( std::string& Error )
	{
		Extra.assign( std::begin(DiscList), std::end(DiscList) );
		static const char* const Moved[][2] = { { "xboxanimations/", "Animations/" }, { "xboxstaticmeshes/", "StaticMeshes/" }, { "xboxtextures/", "Textures/" } };
		bool Game = false;
		for( const FFile& File : Disc->Files )
		{
			const std::string Path = LowerCase( File.Path );
			if( Path == "startup/uc2startup.xpr" )
			{
				AddOriginal( File );
				if( File.Size > MaxPictureSize )
				{
					Extra.push_back( File.Path );
					continue;
				}
				Add( "Startup/UC2Legal.bmp", PictureSize, { &File, nullptr, "UC2Legal" } );
				Add( "Startup/UC2ESRB.bmp", PictureSize, { &File, nullptr, "UC2Rating" } );
				continue;
			}
			if( Path.compare( 0, 9, "xboxmaps/" ) == 0 || Path == "system/script.lin" )
			{
				const std::string Name = Path == "system/script.lin" ? "entry" : Path.substr( 9, Path.rfind('.') - 9 );
				const FDiscMap* Known = nullptr;
				for( const FDiscMap& Map : DiscMaps )
					if( LowerCase( Map.Name ) == Name && Path.compare( Path.size() - 4, 4, ".lin" ) == 0 && File.Size <= MaxMapSize )
						Known = &Map;
				AddOriginal( File );
				if( Known )
					Add( std::string("Maps/") + Known->Name + ".unr", Known->Size, { &File, Known, nullptr } );
				else
					Extra.push_back( File.Path );
				continue;
			}
			std::string Name = File.Path;
			if( Path.size() < 4 || Path.compare( Path.size() - 4, 4, ".xpr" ) != 0 )
				for( const auto& Move : Moved )
					if( Path.compare( 0, strlen(Move[0]), Move[0] ) == 0 )
						Name = Move[1] + File.Path.substr( strlen(Move[0]) );
			// The case of the directories matters on Linux.
			const char* const Directory = FindContent( LowerCase( Name ) );
			if( Directory )
				Name.replace( 0, strlen(Directory), Directory );
			Add( Name, File.Size, { &File, nullptr, nullptr } );
			// Not the programs of the Xbox, and this engine has its own configuration.
			if( Directory && Path != "system/default.ini" && Path != "system/defuser.ini" )
				Extra.push_back( Name );
			Game = Game || Path == "system/engine.u";
		}
		if( !Game )
			Error = Tr( "There is no System/Engine.u on this disc" );
		return Game;
	}

	bool Read( const FFile& File, const FWrite& Write, std::string& Error ) override
	{
		const FItem& Item = Items.at( File.Path );
		if( !Item.Map && !Item.Picture )
			return Disc->Read( *Item.File, Write, Error );

		std::vector<Uint8> In, Out;
		In.reserve( (size_t)Item.File->Size );
		if( !Disc->Read( *Item.File, [&]( const void* Data, size_t Size )
			{
				// Asks whether to go on, nothing is ready to be written yet.
				In.insert( In.end(), (const Uint8*)Data, (const Uint8*)Data + Size );
				return Write( Data, 0 );
			}, Error ) )
			return false;
		if( Item.Map ? !MakeMap( *Item.Map, In, Out ) : !MakePicture( Item.Picture, In, Out ) )
		{
			Error = Tr( "This is another edition of the disc, or it is damaged at %s", { Item.File->Path } );
			Unfit = Item.File->Path;
			return false;
		}
		return Write( Out.data(), Out.size() );
	}

private:
	struct FItem
	{
		const FFile*	File;
		const FDiscMap*	Map;
		const char*		Picture;
	};

	// For the case that the file cannot be converted.
	void AddOriginal( const FFile& File )
	{
		Add( File.Path, File.Size, { &File, nullptr, nullptr } );
	}

	// The directory of the content a path in lower case is in.
	static const char* FindContent( const std::string& Path )
	{
		for( const char* Directory : { "Movies/", "Sounds/", "Startup/", "System/", "Textures/", "Animations/", "Maps/", "StaticMeshes/", "XboxTextures/", "XboxVertexShaders/" } )
			if( Path.compare( 0, strlen(Directory), LowerCase( Directory ) ) == 0 )
				return Directory;
		return nullptr;
	}

	void Add( const std::string& Path, Uint64 Size, const FItem& Item )
	{
		if( Items.emplace( Path, Item ).second )
			Files.push_back( { Path, Size } );
	}

	// The order in the linear file is different for every map. The recipe says where each part is: numbers of
	// 7 bits per byte, the lower two bits are the kind of the part, the others its size.
	static bool MakeMap( const FDiscMap& Map, const std::vector<Uint8>& In, std::vector<Uint8>& Out )
	{
		const Uint8 *At = MapRecipes + Map.Recipe, *const Last = At + Map.RecipeSize;
		const auto Number = [&]
		{
			Uint32 Value = 0;
			for( int Shift = 0; At < Last && Shift < 32; Shift += 7 )
			{
				Value |= (Uint32)(*At & 127) << Shift;
				if( !(*At++ & 128) )
					break;
			}
			return Value;
		};
		Out.reserve( Map.Size );
		Sint64 From = 0;
		while( At < Last )
		{
			const Uint32 Part = Number(), Size = Part >> 2;
			if( Size > Map.Size - Out.size() )
				return false;
			if( (Part & 3) == 0 )		// Something only the editor needs, not on the disc.
				Out.resize( Out.size() + Size );
			else if( (Part & 3) == 1 )	// Follows here.
			{
				if( Size > (size_t)(Last - At) )
					return false;
				Out.insert( Out.end(), At, At + Size );
				At += Size;
			}
			else						// In the linear file, so far behind the end of the last one.
			{
				const Uint32 Distance = Number();
				From += Distance & 1 ? -(Sint64)(Distance >> 1) - 1 : (Sint64)(Distance >> 1);
				if( From < 0 || From + Size > (Sint64)In.size() )
					return false;
				Out.insert( Out.end(), In.begin() + (size_t)From, In.begin() + (size_t)From + Size );
				From += Size;
			}
		}
		if( Out.size() != Map.Size )
			return false;
		// A map that differs is taken too if it can be read at all.
		return (GetCRC( In ) == Map.LinearCRC && GetCRC( Out ) == Map.CRC) || IsPackage( Out );
	}

	// Whether the tables of a package are whole and lead to places inside of it.
	static bool IsPackage( const std::vector<Uint8>& Data )
	{
		if( Data.size() < 36 || Get32( Data.data() ) != 0x9E2A83C1 )
			return false;
		const Uint32 Names = Get32( &Data[12] ), Exports = Get32( &Data[20] ), Imports = Get32( &Data[28] );
		if( !Names || !Exports || Names > Data.size() || Imports > Data.size() || Exports > Data.size() / 26 )
			return false;
		// The length of a name, its letters with a zero, its flags.
		Uint64 At = Get32( &Data[16] );
		for( Uint32 Name = 0; Name < Names; Name++ )
		{
			const Uint32 Length = At + 4 <= Data.size() ? Get32( &Data[(size_t)At] ) : 0;
			if( !Length || Length > 64 || At + Length + 8 > Data.size() || Data[(size_t)At + 3 + Length] )
				return false;
			At += Length + 8;
		}
		const Uint64 Table = Get32( &Data[24] );
		if( Table + 26 * (Uint64)Exports > Data.size() )
			return false;
		for( Uint32 Export = 0; Export < Exports; Export++ )
		{
			const Uint8* Entry = &Data[(size_t)Table + 26 * Export];
			if( Get32( Entry + 10 ) >= Names || (Uint64)Get32( Entry + 18 ) + Get32( Entry + 22 ) > Data.size() )
				return false;
		}
		return true;
	}

	static bool MakePicture( const char* Name, const std::vector<Uint8>& In, std::vector<Uint8>& Out )
	{
		if( In.size() < 16 || memcmp( In.data(), "XPR1", 4 ) != 0 )
			return false;
		const Uint32 Header = Get32( &In[8] ), Count = Get32( &In[12] );
		for( Uint32 Index = 0; Index < Count && 24 + 8 * (Uint64)Index <= In.size(); Index++ )
		{
			const Uint64 NameAt = 12 + (Uint64)Get32( &In[16 + 8 * Index] ), RecordAt = 12 + (Uint64)Get32( &In[20 + 8 * Index] );
			if( NameAt + strlen(Name) + 1 > In.size() || memcmp( &In[(size_t)NameAt], Name, strlen(Name) + 1 ) != 0 )
				continue;
			const Uint64 Pixels = RecordAt + 20 <= In.size() ? Header + (Uint64)Get32( &In[(size_t)RecordAt + 4] ) : In.size();
			// Rows of 32 bit pixels, alpha first and blue last.
			if( Pixels + PictureWidth * PictureHeight * 4 > In.size() || In[(size_t)RecordAt + 13] != 0x40
				|| (Get32( &In[(size_t)RecordAt + 16] ) & 0xFFFFFF) != (PictureWidth - 1 | (PictureHeight - 1) << 12) )
				return false;
			static const Uint32 Info[] = { PictureSize, 0, 54, 40, PictureWidth, PictureHeight, 1 | 24 << 16, 0, PictureSize - 54, 2834, 2834, 0, 0 };
			Out = { 'B', 'M' };
			for( const Uint32 Value : Info )
				for( int Shift = 0; Shift < 32; Shift += 8 )
					Out.push_back( (Uint8)(Value >> Shift) );
			for( int Y = PictureHeight - 1; Y >= 0; Y-- )
				for( int X = 0; X < PictureWidth; X++ )
				{
					const Uint8* Pixel = &In[(size_t)Pixels + 4 * (Y * PictureWidth + X)];
					Out.insert( Out.end(), { Pixel[3], Pixel[2], Pixel[1] } );
				}
			Out.resize( PictureSize );
			return true;
		}
		return false;
	}

	static std::string LowerCase( std::string Text )
	{
		std::transform( Text.begin(), Text.end(), Text.begin(), []( char Letter ) { return Letter >= 'A' && Letter <= 'Z' ? (char)(Letter + 'a' - 'A') : Letter; } );
		return Text;
	}

	std::unique_ptr<FAssetSource>	Disc;
	std::map<std::string, FItem>	Items;
};

std::unique_ptr<FAssetSource> OpenDiscFiles( std::unique_ptr<FAssetSource> Disc, std::string& Error )
{
	std::unique_ptr<FDiscSource> Source( new FDiscSource( std::move(Disc) ) );
	if( !Source->Open( Error ) )
		return nullptr;
	return Source;
}

std::unique_ptr<FAssetSource> OpenDiscImage( SDL_IOStream* Stream, std::string& Error )
{
	std::unique_ptr<FDiscImage> Image( new FDiscImage( Stream ) );
	if( !Image->Open( Error ) )
		return nullptr;
	return OpenDiscFiles( std::move(Image), Error );
}
