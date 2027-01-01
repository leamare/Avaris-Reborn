#include "AssetInstall.h"
#include "LauncherTexts.h"
#include "zlib.h"
#include <algorithm>
#include <map>
#include <set>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/statvfs.h>
#endif

static const char* const AssetList[] =
{
#include "AssetList.inc"
};

// Directories of the content, the last five are those of the disc.
static const char* const Directories[] = { "System", "Animations", "Maps", "Movies", "Sounds", "StaticMeshes", "Startup", "Textures",
	"XboxAnimations", "XboxMaps", "XboxStaticMeshes", "XboxTextures", "XboxVertexShaders" };

// Without these the game does not reach its menu: each package was taken away and the start failed.
static const char* const KeyFiles[] =
{
	"System/Core.u", "System/Engine.u", "System/UCMenu.u", "Maps/Entry.unr", "Maps/Menu.unr",
	"Animations/K_Pickups.ukx", "Animations/K_Skaarj.ukx", "StaticMeshes/S_FX.usx", "StaticMeshes/S_Pickups.usx",
	"StaticMeshes/S_Weapons.usx", "Textures/CIN_Tech_Hallway.utx", "Textures/CIN_Tech_stadium_all.utx",
	"Textures/T_CharacterSkins.utx", "Textures/T_Cinematic.utx", "Textures/T_CinematicSkins.utx",
	"Textures/T_Combo_UDamage_Temp.utx", "Textures/T_Crosshair.utx", "Textures/T_Detail.utx", "Textures/T_FX.utx",
	"Textures/T_Fonts2.utx", "Textures/T_HUD.utx", "Textures/T_LI_Dammed.utx", "Textures/T_LI_Drill.utx",
	"Textures/T_LI_Industry.utx", "Textures/T_LI_LostOutpost.utx", "Textures/T_LI_Meshskins.utx",
	"Textures/T_LI_Skybox.utx", "Textures/T_Liandri.utx", "Textures/T_Lights.utx", "Textures/T_Liquid.utx",
	"Textures/T_Marble.utx", "Textures/T_NK_MeshSkins.utx", "Textures/T_NK_Ruins.utx", "Textures/T_NK_Team.utx",
	"Textures/T_NK_Tech.utx", "Textures/T_NK_TechSkins.utx", "Textures/T_NK_Temple.utx", "Textures/T_Pickups.utx",
	"Textures/T_Portrait.utx", "Textures/T_Team.utx", "Textures/T_Terrain.utx", "Textures/T_UI.utx",
	"Textures/T_UI_2.utx", "Textures/T_WeaponSkins.utx", "Textures/UCPixelShaderEffects.utx"
};

static const char* const Marker = "System/Installing.tmp";
static const size_t BufferSize = 256 * 1024;

typedef std::unique_ptr<SDL_IOStream, bool(*)( SDL_IOStream* )> FStream;

static FStream OpenStream( const std::string& Path, const char* Mode )
{
	return FStream( SDL_IOFromFile( Path.c_str(), Mode ), SDL_CloseIO );
}

static std::string Lower( std::string Text )
{
	for( char& Letter : Text )
		if( Letter >= 'A' && Letter <= 'Z' )
			Letter += 'a' - 'A';
	return Text;
}

static bool EndsWith( const std::string& Text, const std::string& End )
{
	return Text.size() >= End.size() && Text.compare( Text.size() - End.size(), End.size(), End ) == 0;
}

static bool GetInfo( const std::string& Path, SDL_PathType Type, Uint64* Size=nullptr )
{
	SDL_PathInfo Info;
	if( !SDL_GetPathInfo( Path.c_str(), &Info ) || Info.type != Type )
		return false;
	if( Size )
		*Size = Info.size;
	return true;
}

const std::vector<std::string>& GetAssetList()
{
	static const std::vector<std::string> List( std::begin(AssetList), std::end(AssetList) );
	return List;
}

/*-----------------------------------------------------------------------------
	A directory.
-----------------------------------------------------------------------------*/

static std::vector<std::string> ListDirectory( const std::string& Path )
{
	std::vector<std::string> Names;
	SDL_EnumerateDirectory( Path.c_str(), []( void* User, const char*, const char* Name ) -> SDL_EnumerationResult
	{
		if( strcmp( Name, "." ) && strcmp( Name, ".." ) )
			static_cast<std::vector<std::string>*>( User )->push_back( Name );
		return SDL_ENUM_CONTINUE;
	}, &Names );
	return Names;
}

class FDirectorySource : public FAssetSource
{
public:
	explicit FDirectorySource( const std::string& InRoot ) : Root( InRoot + "/" )
	{
		for( const std::string& Name : ListDirectory( InRoot ) )
			for( const char* Directory : Directories )
				if( Lower(Name) == Lower(Directory) )
					AddDirectory( Name, 0 );
	}

	bool Read( const FFile& File, const FWrite& Write, std::string& Error ) override
	{
		FStream Stream = OpenStream( Root + File.Path, "rb" );
		std::vector<char> Buffer( BufferSize );
		Uint64 Left = File.Size;
		while( Stream && Left )
		{
			const size_t Count = SDL_ReadIO( Stream.get(), Buffer.data(), (size_t)std::min<Uint64>( Left, BufferSize ) );
			if( !Count )
				break;
			if( !Write( Buffer.data(), Count ) )
				return false;
			Left -= Count;
		}
		if( Stream && !Left )
			return true;
		Error = Tr( "Cannot read %s", { File.Path } );
		return false;
	}

	static bool HasContent( const std::string& Path )
	{
		for( const std::string& Name : ListDirectory( Path ) )
			if( Lower(Name) == "system" )
				for( const std::string& File : ListDirectory( Path + "/" + Name ) )
					if( Lower(File) == "engine.u" )
						return true;
		return false;
	}

private:
	void AddDirectory( const std::string& Path, int Depth )
	{
		for( const std::string& Name : ListDirectory( Root + Path ) )
		{
			const std::string Child = Path + "/" + Name;
			SDL_PathInfo Info;
			if( !SDL_GetPathInfo( (Root + Child).c_str(), &Info ) )
				continue;
			if( Info.type == SDL_PATHTYPE_FILE )
				Files.push_back( { Child, Info.size } );
			// No content lies deeper, and a link could lead back up.
			else if( Info.type == SDL_PATHTYPE_DIRECTORY && Depth < 3 )
				AddDirectory( Child, Depth + 1 );
		}
	}

	std::string Root;
};

/*-----------------------------------------------------------------------------
	A zip archive.
-----------------------------------------------------------------------------*/

class FZipSource : public FAssetSource
{
public:
	explicit FZipSource( FStream InStream ) : Stream( std::move(InStream) ) {}

	bool Open( std::string& Error )
	{
		Error = Tr( "This is not a zip archive or an image of the Xbox disc, or it is damaged" );
		const Sint64 Length = SDL_GetIOSize( Stream.get() );

		// The end record is followed by a comment of any length up to 64 KB, which can look like a record too.
		std::vector<Uint8> Tail( (size_t)std::min<Sint64>( std::max<Sint64>( Length, 0 ), 22 + 0xFFFF ) );
		if( Tail.size() < 22 || !ReadAt( Length - Tail.size(), Tail.data(), Tail.size() ) )
			return false;
		size_t End = Tail.size() - 22;
		while( Get( &Tail[End], 4 ) != 0x06054b50 || End + 22 + Get( &Tail[End + 20], 2 ) != Tail.size() )
			if( End-- == 0 )
				return false;
		Uint64 Count = Get( &Tail[End + 10], 2 ), Size = Get( &Tail[End + 12], 4 ), Offset = Get( &Tail[End + 16], 4 );
		if( Count == 0xFFFF || Size == 0xFFFFFFFF || Offset == 0xFFFFFFFF )
		{
			// Too large for the original format, the values are in a record of their own.
			Uint8 Locator[20], Record[56];
			const Sint64 LocatorAt = Length - (Sint64)Tail.size() + (Sint64)End - 20;
			if( LocatorAt < 0 || !ReadAt( LocatorAt, Locator, 20 ) )
				return false;
			if( Get( Locator, 4 ) == 0x07064b50 )
			{
				if( !ReadAt( Get( Locator + 8, 8 ), Record, 56 ) || Get( Record, 4 ) != 0x06064b50 )
					return false;
				Count = Get( Record + 32, 8 );
				Size = Get( Record + 40, 8 );
				Offset = Get( Record + 48, 8 );
			}
		}
		if( Size > 256 * 1024 * 1024 || Offset > (Uint64)Length || Size > (Uint64)Length - Offset )
			return false;
		std::vector<Uint8> Directory( (size_t)Size );
		if( Size && !ReadAt( Offset, Directory.data(), Directory.size() ) )
			return false;

		size_t At = 0;
		for( Uint64 Index = 0; Index < Count; Index++ )
		{
			if( Directory.size() - At < 46 )
				return false;
			const Uint8* Header = &Directory[At];
			const size_t NameSize = Get( Header + 28, 2 ), ExtraSize = Get( Header + 30, 2 ), CommentSize = Get( Header + 32, 2 );
			if( Get( Header, 4 ) != 0x02014b50 || Directory.size() - At - 46 < NameSize + ExtraSize + CommentSize )
				return false;
			FEntry Entry;
			Entry.Flags = (int)Get( Header + 8, 2 );
			Entry.Method = (int)Get( Header + 10, 2 );
			Entry.CRC = (Uint32)Get( Header + 16, 4 );
			Entry.Packed = Get( Header + 20, 4 );
			Entry.Offset = Get( Header + 42, 4 );
			Uint64 Unpacked = Get( Header + 24, 4 );
			std::string Name( (const char*)Header + 46, NameSize );
			std::replace( Name.begin(), Name.end(), '\\', '/' );
			// The large values are in a block of the extra field, in this order.
			for( const Uint8* Extra = Header + 46 + NameSize, *ExtraEnd = Extra + ExtraSize; ExtraEnd - Extra >= 4; )
			{
				const size_t BlockSize = Get( Extra + 2, 2 );
				const Uint8* Value = Extra + 4;
				if( (size_t)(ExtraEnd - Value) < BlockSize )
					break;
				if( Get( Extra, 2 ) == 1 )
					for( Uint64* Large : { &Unpacked, &Entry.Packed, &Entry.Offset } )
						if( *Large == 0xFFFFFFFF && Extra + 4 + BlockSize - Value >= 8 )
						{
							*Large = Get( Value, 8 );
							Value += 8;
						}
				Extra += 4 + BlockSize;
			}
			At += 46 + NameSize + ExtraSize + CommentSize;
			if( !Name.empty() && Name.back() != '/' && Entries.emplace( Name, Entry ).second )
				Files.push_back( { Name, Unpacked } );
		}

		// The content may lie in directories of the archive.
		const std::string Key = "system/engine.u";
		bool Found = false;
		for( const FFile& File : Files )
			if( EndsWith( "/" + Lower(File.Path), "/" + Key ) && (!Found || File.Path.size() - Key.size() < Folder.size()) )
			{
				Folder = File.Path.substr( 0, File.Path.size() - Key.size() );
				Found = true;
			}
		if( !Found )
		{
			Error = Tr( "There is no System/Engine.u in this archive" );
			return false;
		}
		std::vector<FFile> Content;
		for( const FFile& File : Files )
			if( File.Path.compare( 0, Folder.size(), Folder ) == 0 )
				Content.push_back( { File.Path.substr( Folder.size() ), File.Size } );
		Files.swap( Content );
		for( const FFile& File : Files )
			if( !CanRead( Entries.at( Folder + File.Path ), Error ) )
				return false;
		Error.clear();
		return true;
	}

	bool Read( const FFile& File, const FWrite& Write, std::string& Error ) override
	{
		const FEntry& Entry = Entries.at( Folder + File.Path );
		Uint8 Header[30];
		if( !ReadAt( Entry.Offset, Header, 30 ) || Get( Header, 4 ) != 0x04034b50
			|| SDL_SeekIO( Stream.get(), Entry.Offset + 30 + Get( Header + 26, 2 ) + Get( Header + 28, 2 ), SDL_IO_SEEK_SET ) < 0 )
			Error = Tr( "The archive is damaged at %s", { File.Path } );
		if( !Error.empty() )
			return false;

		std::vector<Uint8> In( BufferSize ), Out( BufferSize );
		z_stream Z = {};
		if( Entry.Method == 8 && inflateInit2( &Z, -MAX_WBITS ) != Z_OK )
		{
			Error = Tr( "Out of memory" );
			return false;
		}
		Uint64 Packed = Entry.Packed, Left = File.Size;
		uLong CRC = crc32( 0, NULL, 0 );
		bool Good = true, Wanted = true, Finished = false;
		while( Good && Wanted && Left )
		{
			if( !Z.avail_in )
			{
				size_t Count = 0;
				if( Packed )
					Count = SDL_ReadIO( Stream.get(), In.data(), (size_t)std::min<Uint64>( Packed, BufferSize ) );
				// This version of zlib wants one more byte to find the end of a stream without a header.
				else if( Entry.Method == 8 && !Finished )
				{
					In[0] = 0;
					Count = 1;
					Finished = true;
				}
				if( !Count )
				{
					Good = false;
					break;
				}
				Packed -= std::min<Uint64>( Packed, Count );
				Z.next_in = In.data();
				Z.avail_in = (uInt)Count;
			}
			const Uint8* Data = Out.data();
			size_t Count;
			if( Entry.Method == 8 )
			{
				Z.next_out = Out.data();
				Z.avail_out = (uInt)BufferSize;
				const int Result = inflate( &Z, Z_SYNC_FLUSH );
				Count = BufferSize - Z.avail_out;
				Good = (Result == Z_OK || Result == Z_STREAM_END || Result == Z_BUF_ERROR) && (Result != Z_STREAM_END || Count == Left);
			}
			else
			{
				Data = In.data();
				Count = Z.avail_in;
				Z.avail_in = 0;
			}
			Good = Good && Count <= Left;
			if( Good && Count )
			{
				CRC = crc32( CRC, Data, (uInt)Count );
				Left -= Count;
				Wanted = Write( Data, Count );
			}
		}
		if( Entry.Method == 8 )
			inflateEnd( &Z );
		if( !Wanted )
			return false;
		if( Good && (Uint32)CRC == Entry.CRC )
			return true;
		Error = Tr( "The archive is damaged at %s", { File.Path } );
		return false;
	}

private:
	struct FEntry
	{
		int		Flags, Method;
		Uint32	CRC;
		Uint64	Packed, Offset;
	};

	static bool CanRead( const FEntry& Entry, std::string& Error )
	{
		if( Entry.Flags & 1 )
			Error = Tr( "The archive has a password" );
		else if( Entry.Method != 0 && Entry.Method != 8 )
			Error = Tr( "The archive uses a compression other than Deflate" );
		else
			return true;
		return false;
	}

	static Uint64 Get( const Uint8* Data, int Bytes )
	{
		Uint64 Value = 0;
		while( Bytes-- )
			Value = Value << 8 | Data[Bytes];
		return Value;
	}

	bool ReadAt( Uint64 Offset, void* Data, size_t Size )
	{
		return Offset <= (Uint64)SDL_MAX_SINT64 && SDL_SeekIO( Stream.get(), Offset, SDL_IO_SEEK_SET ) >= 0
			&& SDL_ReadIO( Stream.get(), Data, Size ) == Size;
	}

	FStream							Stream;
	std::string						Folder;
	std::map<std::string, FEntry>	Entries;
};

// The files of the disc, unless there are those of the PC too.
static std::unique_ptr<FAssetSource> ConvertDisc( std::unique_ptr<FAssetSource> Source, std::string& Error )
{
	bool Disc = false;
	for( const FAssetSource::FFile& File : Source->Files )
	{
		if( Lower(File.Path) == "maps/menu.unr" )
			return Source;
		Disc = Disc || Lower(File.Path) == "xboxmaps/menu.lin";
	}
	return Disc ? OpenDiscFiles( std::move(Source), Error ) : std::move(Source);
}

std::unique_ptr<FAssetSource> OpenAssetSource( const std::string& InPath, std::string& Error )
{
	std::string Path = InPath;
	while( Path.size() > 1 && (Path.back() == '/' || Path.back() == '\\') )
		Path.pop_back();
	if( GetInfo( Path, SDL_PATHTYPE_DIRECTORY ) )
	{
		// The directory itself, one inside of it, or the one above if this is System.
		std::vector<std::string> Candidates = { Path };
		if( EndsWith( Lower(Path), "system" ) )
			Candidates.push_back( Path + "/.." );
		for( const std::string& Name : ListDirectory( Path ) )
			Candidates.push_back( Path + "/" + Name );
		for( const std::string& Candidate : Candidates )
			if( FDirectorySource::HasContent( Candidate ) )
				return ConvertDisc( std::unique_ptr<FAssetSource>( new FDirectorySource( Candidate ) ), Error );
		Error = Tr( "There is no System/Engine.u in this folder" );
		return nullptr;
	}
	FStream Stream = OpenStream( Path, "rb" );
	if( !Stream )
	{
		Error = Tr( "Cannot open %s", { Path } );
		return nullptr;
	}
	std::unique_ptr<FAssetSource> Disc = OpenDiscImage( Stream.release(), Error );
	if( Disc || !Error.empty() )
		return Disc;
	Stream = OpenStream( Path, "rb" );
	std::unique_ptr<FZipSource> Zip( new FZipSource( std::move(Stream) ) );
	if( !Zip->Open( Error ) )
		return nullptr;
	return ConvertDisc( std::move(Zip), Error );
}

/*-----------------------------------------------------------------------------
	Installation.
-----------------------------------------------------------------------------*/

static Uint64 GetFreeBytes( const std::string& Path )
{
#ifdef _WIN32
	wchar_t Wide[MAX_PATH] = {};
	ULARGE_INTEGER Free;
	if( MultiByteToWideChar( CP_UTF8, 0, Path.c_str(), -1, Wide, MAX_PATH ) && GetDiskFreeSpaceExW( Wide, &Free, NULL, NULL ) )
		return Free.QuadPart;
#else
	struct statvfs Info;
	if( statvfs( Path.c_str(), &Info ) == 0 )
		return (Uint64)Info.f_bavail * Info.f_frsize;
#endif
	return SDL_MAX_UINT64;
}

// Languages can be missing, the game then shows the English texts.
static bool IsOptional( const std::string& Path )
{
	return Path.compare( 0, 20, "System/Localization/" ) == 0 && Path.compare( 20, 4, "int/" ) != 0;
}

// Without these the game does not run: all scripts and KeyFiles.
static bool IsNeeded( const std::string& Path )
{
	for( const char* File : KeyFiles )
		if( Path == File )
			return true;
	return EndsWith( Path, ".u" );
}

// Names on a disc or in an archive must not lead out of the directory.
static bool IsInside( const std::string& Path )
{
	for( size_t From = 0; From <= Path.size(); )
	{
		const size_t To = std::min<size_t>( Path.find( '/', From ), Path.size() );
		const std::string Name = Path.substr( From, To - From );
		if( Name.empty() || Name == "." || Name == ".." || Name.find_first_of( "\\:" ) != std::string::npos )
			return false;
		From = To + 1;
	}
	return true;
}

static std::string Describe( const std::vector<std::string>& Files )
{
	std::string Names;
	for( size_t Index = 0; Index < Files.size() && Index < 5; Index++ )
		Names += (Index ? ", " : "") + Files[Index];
	if( Files.size() > 5 )
		Names += " ...";
	return Tr( Files.size() == 1 ? "%s file is missing: %s" : "%s files are missing: %s", { std::to_string( Files.size() ), Names } );
}

std::string FAssetInstall::DescribeSkipped() const
{
	return Skipped.empty() ? "" : Describe( Skipped );
}

// The configuration of the player stays as it is.
static bool IsConfiguration( const std::string& Path )
{
	return EndsWith( Path, ".ini" );
}

bool FAssetInstall::IsInterrupted() const
{
	return GetInfo( Root + "/" + Marker, SDL_PATHTYPE_FILE );
}

bool FAssetInstall::IsInstalled() const
{
	for( const char* File : KeyFiles )
		if( !GetInfo( Root + "/" + File, SDL_PATHTYPE_FILE ) )
			return false;
	return !IsInterrupted();
}

bool FAssetInstall::IsComplete() const
{
	for( const std::string& File : GetAssetList() )
		if( !IsOptional(File) && !GetInfo( Root + "/" + File, SDL_PATHTYPE_FILE ) )
			return false;
	return !IsInterrupted();
}

bool FAssetInstall::Prepare( FAssetSource& Source, std::string& Error )
{
	std::map<std::string, const FAssetSource::FFile*> Found;
	for( const FAssetSource::FFile& File : Source.Files )
		Found.emplace( Lower(File.Path), &File );

	Jobs.clear();
	Skipped.clear();
	std::vector<std::string> Missing, Wanted = GetAssetList();
	Wanted.insert( Wanted.end(), Source.Extra.begin(), Source.Extra.end() );
	std::set<std::string> Seen;
	for( const std::string& Path : Wanted )
	{
		if( !IsInside( Path ) || !Seen.insert( Lower(Path) ).second )
			continue;
		const auto File = Found.find( Lower(Path) );
		if( File != Found.end() )
			Jobs.push_back( { Path, File->second } );
		else if( IsNeeded(Path) )
			Missing.push_back( Path );
		else if( !IsOptional(Path) )
			Skipped.push_back( Path );
	}
	if( Missing.empty() )
		return true;
	Jobs.clear();
	Error = Describe( Missing );
	return false;
}

bool FAssetInstall::CopyOne( FAssetSource& Source, const FJob& Job, FInstallProgress& Progress, std::string& Error )
{
	const std::string Target = Root + "/" + Job.Path, Part = Target + ".part";
	SDL_CreateDirectory( Target.substr( 0, Target.rfind('/') ).c_str() );
	FStream Stream = OpenStream( Part, "wb" );
	bool Good = Stream != nullptr;
	if( !Good )
		Error = Tr( "Cannot write %s", { Target } );
	else
	{
		Good = Source.Read( *Job.File, [&]( const void* Data, size_t Size )
		{
			if( SDL_WriteIO( Stream.get(), Data, Size ) != Size )
				Error = Tr( "Cannot write %s", { Target } );
			Progress.Done += Size;
			return Error.empty() && !Progress.Cancel;
		}, Error );
		// What is left in the buffer can fail as well.
		if( !SDL_CloseIO( Stream.release() ) && Good )
		{
			Good = false;
			Error = Tr( "Cannot write %s", { Target } );
		}
	}
	if( Good && !SDL_RenamePath( Part.c_str(), Target.c_str() ) )
	{
		Good = false;
		Error = Tr( "Cannot write %s", { Target } );
	}
	if( !Good )
		SDL_RemovePath( Part.c_str() );
	return Good;
}

bool FAssetInstall::Run( FAssetSource& Source, FInstallProgress& Progress, std::string& Error )
{
	Error.clear();
	// The same file can have the same size and other content on the disc and in a PC build.
	const char Kind = Source.Extra.empty() ? 'P' : 'D';
	char Before = Kind;
	if( IsInterrupted() )
		if( FStream Mark = OpenStream( Root + "/" + Marker, "rb" ) )
			SDL_ReadIO( Mark.get(), &Before, 1 );
	// Files that are complete stay after an interrupted installation, they only get their name at the end.
	std::vector<int> Wanted;
	Uint64 Total = 0;
	for( size_t Index = 0; Index < Jobs.size(); Index++ )
	{
		Uint64 Size;
		if( GetInfo( Root + "/" + Jobs[Index].Path, SDL_PATHTYPE_FILE, &Size ) && ((Size == Jobs[Index].File->Size && Before == Kind) || IsConfiguration(Jobs[Index].Path)) )
			continue;
		Wanted.push_back( (int)Index );
		Total += Jobs[Index].File->Size;
	}
	Progress.Total = Total;
	std::set<std::string> Originals;

	const Uint64 Free = GetFreeBytes( Root );
	if( Free < Total + 16 * 1024 * 1024 )
	{
		Error = Tr( "Not enough space: %s MB are needed, %s MB are free", { std::to_string( Total / 1000000 + 17 ), std::to_string( Free / 1000000 ) } );
		return false;
	}
	SDL_CreateDirectory( (Root + "/System").c_str() );
	FStream Mark = OpenStream( Root + "/" + Marker, "wb" );
	if( !Mark || SDL_WriteIO( Mark.get(), &Kind, 1 ) != 1 || !SDL_FlushIO( Mark.get() ) )
	{
		Error = Tr( "Cannot write to %s", { Root } );
		return false;
	}
	Mark.reset();
	for( int Index : Wanted )
	{
		Progress.File = Index;
		Source.Unfit.clear();
		if( Progress.Cancel )
			return false;
		if( CopyOne( Source, Jobs[Index], Progress, Error ) )
			continue;
		if( Progress.Cancel || Source.Unfit.empty() || IsNeeded(Jobs[Index].Path) )
			return false;
		Skipped.push_back( Jobs[Index].Path );
		Progress.Total -= Jobs[Index].File->Size;
		Error.clear();
		// The window reads Jobs meanwhile, so the original has no place there.
		for( const FAssetSource::FFile& File : Source.Files )
			if( File.Path == Source.Unfit && Originals.insert( File.Path ).second )
			{
				Progress.Total += File.Size;
				if( !CopyOne( Source, { File.Path, &File }, Progress, Error ) )
					return false;
			}
	}
	if( !SDL_RemovePath( (Root + "/" + Marker).c_str() ) )
	{
		Error = Tr( "Cannot write to %s", { Root } );
		return false;
	}
	return true;
}
