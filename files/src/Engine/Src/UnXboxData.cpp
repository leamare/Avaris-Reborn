/*=============================================================================
	UnXboxData.cpp: Reading of the content packages of the original Xbox disc.
	See UnXboxData.h.
=============================================================================*/

#include "EnginePrivate.h"
#include "UnLinker.h"

/*-----------------------------------------------------------------------------
	Resource files.
-----------------------------------------------------------------------------*/

enum EXboxFileKind
{
	XBF_Textures,
	XBF_Arrays,
	XBF_Indices,
	XBF_MAX
};

// A resource file. It starts with
//
//		"XPR1", file size, header size, number of items
//
// and a pair of offsets for each item: its name and its record. The offsets
// are relative to the third number. The header holds the names and the
// records, the bulk of the data follows it.
class FXboxFile
{
public:
	enum { OffsetBase=12 };

	FString				Path;
	FString				Group;		// Upper case.
	INT					Kind;
	UBOOL				IsLevel;
	UBOOL				IsOpen;
	INT					FileSize;
	INT					HeaderSize;
	TArray<BYTE>		Header;
	TMap<FString,INT>	Records;	// Upper case name to position in the header.

	FXboxFile()
	:	Kind(0), IsLevel(0), IsOpen(0), FileSize(0), HeaderSize(0)
	{}

	// Read the header when it is needed for the first time.
	void Open()
	{
		guard(FXboxFile::Open);
		if( IsOpen )
			return;
		IsOpen = 1;
		FArchive* Reader = GetReader();
		if( !Reader )
			return;
		FileSize = Reader->TotalSize();
		DWORD Head[4] = {0,0,0,0};
		if( FileSize >= (INT)sizeof(Head) )
			Reader->Serialize( Head, sizeof(Head) );
		if( Head[0]!=0x31525058 || Head[2]>(DWORD)FileSize || Head[2]<sizeof(Head) || Head[3]>(Head[2]-sizeof(Head))/8 )
		{
			debugf( NAME_Warning, TEXT("%s is not a resource file"), *Path );
			return;
		}
		HeaderSize = Head[2];
		Header.Add( HeaderSize );
		Reader->Seek( 0 );
		Reader->Serialize( &Header(0), HeaderSize );
		for( DWORD i=0; i<Head[3]; i++ )
		{
			DWORD Name   = GetDword( 16+8*i ) + OffsetBase;
			DWORD Record = GetDword( 20+8*i ) + OffsetBase;
			FString Key;
			for( ; Name<(DWORD)HeaderSize && Header(Name); Name++ )
				Key += FString::Printf( TEXT("%c"), (TCHAR)Header(Name) );
			Key = Key.Caps();
			if( Record<=(DWORD)HeaderSize-8 && !Records.Find(Key) )
				Records.Set( *Key, Record );
		}
		unguard;
	}

	// The order in which the groups are searched.
	INT GetPass() const
	{
		return Group==TEXT("NATIVES") ? 0 : IsLevel ? 2 : 1;
	}

	INT Find( const TCHAR* Name )
	{
		Open();
		INT* Record = Records.Find( FString(Name) );
		return Record ? *Record : INDEX_NONE;
	}

	DWORD GetDword( INT Pos ) const
	{
		DWORD Value = 0;
		if( Pos>=0 && Pos<=Header.Num()-4 )
			appMemcpy( &Value, &Header(Pos), 4 );
		return Value;
	}

	// Read from the part behind the header.
	UBOOL ReadBulk( DWORD Offset, INT Size, void* Dest )
	{
		guard(FXboxFile::ReadBulk);
		if( Size<0 || Offset>(DWORD)(FileSize-HeaderSize) || Size>FileSize-HeaderSize-(INT)Offset )
			return 0;
		FArchive* Reader = GetReader();
		if( !Reader )
			return 0;
		Reader->Seek( HeaderSize+Offset );
		Reader->Serialize( Dest, Size );
		return !Reader->IsError();
		unguard;
	}

private:
	// The files are read one after the other, so one open file is enough.
	FArchive* GetReader()
	{
		static FArchive* Reader = NULL;
		static FString ReaderPath;
		if( !Reader || ReaderPath!=Path )
		{
			delete Reader;
			Reader = GFileManager->CreateFileReader( *Path );
			ReaderPath = Path;
			if( !Reader )
				debugf( NAME_Warning, TEXT("Can't open %s"), *Path );
		}
		return Reader;
	}
};

static INT Compare( const FString& A, const FString& B )
{
	return appStricmp( *A, *B );
}

// All files in ../XboxTextures.
class FXboxFiles
{
public:
	static FXboxFiles& Get()
	{
		static FXboxFiles Files;
		return Files;
	}

	// Find a named item. Names are unique in a group only. Therefore the group
	// with the name of the package goes first: maps have copies of everything
	// they use, and number many of the names. Shared packages have no group,
	// their data is in the group of the native classes, in the groups of the
	// characters and weapons, or only in those of the maps which need it.
	FXboxFile* Find( UObject* Owner, const TCHAR* Name, INT Kind, INT& Record, UBOOL OwnOnly=0 )
	{
		guard(FXboxFiles::Find);
		FString Key = FString(Name).Caps();
		FString Group = GetGroup( Owner );
		INT i;
		for( i=0; i<Files[Kind].Num(); i++ )
			if( Files[Kind](i)->Group==Group && (Record=Files[Kind](i)->Find(*Key))!=INDEX_NONE )
				return Files[Kind](i);
		if( !OwnOnly )
			for( INT Pass=0; Pass<3; Pass++ )
				for( i=0; i<Files[Kind].Num(); i++ )
					if( Files[Kind](i)->GetPass()==Pass && (Record=Files[Kind](i)->Find(*Key))!=INDEX_NONE )
						return Files[Kind](i);
		return NULL;
		unguard;
	}

	TArray<FXboxFile*> Files[XBF_MAX];

	static FString GetGroup( UObject* Owner )
	{
		guard(FXboxFiles::GetGroup);
		FString Name;
		if( Owner->GetLinker() )
		{
			Name = Owner->GetLinker()->Filename;
			INT i;
			for( i=Name.Len()-1; i>=0 && (*Name)[i]!='/' && (*Name)[i]!='\\'; i-- );
			Name = Name.Mid( i+1 );
			if( (i=Name.InStr(TEXT("."),1))!=INDEX_NONE )
				Name = Name.Left( i );
		}
		else
		{
			UObject* Top = Owner;
			while( Top->GetOuter() )
				Top = Top->GetOuter();
			Name = Top->GetName();
		}
		return Name.Caps();
		unguard;
	}

private:
	FXboxFiles()
	{
		guard(FXboxFiles::FXboxFiles);
		static const TCHAR* const Directory = TEXT("..") PATH_SEPARATOR TEXT("XboxTextures") PATH_SEPARATOR;
		TArray<FString> Names = GFileManager->FindFiles( *(FString(Directory)+TEXT("*.xpr")), 1, 0 );
		if( Names.Num() )
			Sort( &Names(0), Names.Num() );
		for( INT i=0; i<Names.Num(); i++ )
		{
			FXboxFile* File = new FXboxFile;
			File->Path  = FString(Directory) + Names(i);
			File->Group = Names(i).Left( Names(i).Len()-4 ).Caps();
			File->Kind  = XBF_Textures;
			if( File->Group.Right(4)==TEXT("_UMA") )
			{
				File->Kind  = XBF_Arrays;
				File->Group = File->Group.Left( File->Group.Len()-4 );
			}
			else if( File->Group.Right(3)==TEXT("_PB") )
			{
				File->Kind  = XBF_Indices;
				File->Group = File->Group.Left( File->Group.Len()-3 );
			}
			FString Map = Names(i).Left( File->Group.Len() ) + TEXT(".unr");
			File->IsLevel = GFileManager->FileSize( *(FString(TEXT("..") PATH_SEPARATOR TEXT("Maps") PATH_SEPARATOR)+Map) )>0;
			Files[File->Kind].AddItem( File );
		}
		debugf( NAME_Init, TEXT("%i resource files of the disc"), Names.Num() );
		unguard;
	}
};

/*-----------------------------------------------------------------------------
	Arrays.
-----------------------------------------------------------------------------*/

// The packed forms, as they are in memory on the Xbox. They have a serializer
// as well since the order of the members in a package can be another one.
#if SUPPORTS_PRAGMA_PACK
#pragma pack (push,1)
#endif

struct FXboxMeshVertex
{
	FPackedPosition	Position;
	FPackedNormal	Normal;

	friend FArchive& operator<<( FArchive& Ar, FXboxMeshVertex& V )
	{
		return Ar << V.Position << V.Normal;
	}
	void Unpack( FStaticMeshVertex& Out ) const
	{
		Out.Position = FVector( Position );
		Out.Normal   = FVector( Normal );
	}
};

struct FXboxUV
{
	FLOAT U, V;

	friend FArchive& operator<<( FArchive& Ar, FXboxUV& V )
	{
		return Ar << V.U << V.V;
	}
	void Unpack( FStaticMeshUV& Out ) const
	{
		Out.U = U;
		Out.V = V;
	}
};

struct FXboxColor
{
	FColor Color;

	friend FArchive& operator<<( FArchive& Ar, FXboxColor& V )
	{
		return Ar << V.Color;
	}
	void Unpack( FColor& Out ) const
	{
		Out = Color;
	}
};

struct FXboxBspVertex
{
	FLOAT			X, Y, Z;
	FPackedNormal	Normal;
	FLOAT			U, V;
	SWORD			U2, V2;

	friend FArchive& operator<<( FArchive& Ar, FXboxBspVertex& V )
	{
		return Ar << V.X << V.Y << V.Z << V.U << V.V << V.U2 << V.V2 << V.Normal;
	}
	void Unpack( FBspVertex& Out ) const
	{
		Out.Position = FVector( X, Y, Z );
		Out.Normal   = FVector( Normal );
		Out.U        = U;
		Out.V        = V;
		Out.U2       = U2 * OneOverMaxSignedWord;
		Out.V2       = V2 * OneOverMaxSignedWord;
	}
};

struct FXboxSkinVertex
{
	FPackedPosition	Position;
	FPackedNormal	Normal;
	SWORD			U, V;
	FColor			Index;
	FColor			Weight;

	friend FArchive& operator<<( FArchive& Ar, FXboxSkinVertex& V )
	{
		return Ar << V.Position << V.Normal << V.U << V.V << V.Index << V.Weight;
	}
	void Unpack( FSkinGPUVertex& Out ) const
	{
		Out.Position = FVector( Position );
		Out.Normal   = FVector( Normal );
		Out.U        = U * OneOverMaxSignedWord;
		Out.V        = V * OneOverMaxSignedWord;
		Out.Index[0] = Index.R;
		Out.Index[1] = Index.G;
		Out.Index[2] = Index.B;
		Out.Index[3] = Index.A;
		// The rounding to bytes changed the sum of the weights.
		FLOAT Sum = Weight.R + Weight.G + Weight.B + Weight.A;
		FLOAT Scale = Sum>0.f ? 1.f/Sum : 0.f;
		Out.Weight[0] = Weight.R * Scale;
		Out.Weight[1] = Weight.G * Scale;
		Out.Weight[2] = Weight.B * Scale;
		Out.Weight[3] = Weight.A * Scale;
	}
};

#if SUPPORTS_PRAGMA_PACK
#pragma pack (pop)
#endif

template<class P,class T> static UBOOL SerializeItems( FArchive& Ar, TArray<T>& Items )
{
	guard(SerializeXboxItems);
	Items.Empty();
	UBOOL bIsInXPR = 0;
	Ar << bIsInXPR;
	if( !bIsInXPR )
	{
		INT Num = 0;
		Ar << AR_INDEX(Num);
		Items.Add( Num );
		for( INT i=0; i<Num; i++ )
		{
			P Packed;
			Ar << Packed;
			Packed.Unpack( Items(i) );
		}
	}
	return bIsInXPR;
	unguard;
}

// The record of an array has the number of items and the position.
static UBOOL ReadArray( UObject* Owner, const TCHAR* Name, INT ItemSize, TArray<BYTE>& Data )
{
	guard(ReadXboxArray);
	Data.Empty();
	INT Record = 0;
	FXboxFile* File = FXboxFiles::Get().Find( Owner, Name, XBF_Arrays, Record );
	if( File )
	{
		INT Num = File->GetDword( Record );
		if( Num>=0 && Num<=File->FileSize/ItemSize )
		{
			Data.Add( Num*ItemSize );
			if( !Num || File->ReadBulk(File->GetDword(Record+4),Num*ItemSize,&Data(0)) )
				return 1;
			Data.Empty();
		}
	}
	debugf( NAME_Warning, TEXT("No data for %s of %s"), Name, Owner->GetFullName() );
	return 0;
	unguard;
}

template<class P,class T> static void LoadItems( UObject* Owner, const TCHAR* Name, TArray<T>& Items )
{
	guard(LoadXboxItems);
	TArray<BYTE> Data;
	ReadArray( Owner, Name, sizeof(P), Data );
	Items.Empty();
	Items.Add( Data.Num()/sizeof(P) );
	for( INT i=0; i<Items.Num(); i++ )
	{
		P Packed;
		appMemcpy( &Packed, &Data(i*sizeof(P)), sizeof(P) );
		Packed.Unpack( Items(i) );
	}
	unguard;
}

#define XBOX_ITEMS(Type,Packed) \
	UBOOL SerializeXboxItems( FArchive& Ar, TArray<Type>& Items ) { return SerializeItems<Packed>( Ar, Items ); } \
	void LoadXboxItems( UObject* Owner, const TCHAR* Name, TArray<Type>& Items ) { LoadItems<Packed>( Owner, Name, Items ); }

XBOX_ITEMS(FStaticMeshVertex,FXboxMeshVertex)
XBOX_ITEMS(FStaticMeshUV,FXboxUV)
XBOX_ITEMS(FColor,FXboxColor)
XBOX_ITEMS(FBspVertex,FXboxBspVertex)
XBOX_ITEMS(FSkinGPUVertex,FXboxSkinVertex)

void LoadXboxItems( UObject* Owner, const TCHAR* Name, TArray<BYTE>& Items )
{
	ReadArray( Owner, Name, 1, Items );
}

/*-----------------------------------------------------------------------------
	Indices.
-----------------------------------------------------------------------------*/

// The record of a command list has flags, its size twice and its position.
// The commands are those of the graphics chip: a word with the method and the
// number of parameters, followed by the parameters.
UBOOL LoadXboxIndices( UObject* Owner, const TCHAR* Name, _WORD* Indices, INT Count )
{
	guard(LoadXboxIndices);

	enum
	{
		PB_InHeader		= 0x80000000,	// The commands follow the record.
		CMD_BeginEnd	= 0x17fc,		// Primitive type, 0 = end.
		CMD_Indices16	= 0x1800,		// Two indices in each parameter.
		CMD_Indices32	= 0x1808,		// One index in each parameter.
	};
	INT Record = 0, Num = 0;
	FXboxFile* File = FXboxFiles::Get().Find( Owner, Name, XBF_Indices, Record );
	if( File )
	{
		INT Size = File->GetDword( Record+4 );
		TArray<DWORD> Commands;
		if( Size>0 && Size<=File->FileSize )
		{
			Commands.AddZeroed( Size/4 );
			if( File->GetDword(Record) & PB_InHeader )
			{
				for( INT i=0; i<Commands.Num(); i++ )
					Commands(i) = File->GetDword( Record+16+4*i );
			}
			else if( !File->ReadBulk(File->GetDword(Record+12),Commands.Num()*4,&Commands(0)) )
				Commands.Empty();
		}
		UBOOL Ended = 0;
		for( INT i=0; i<Commands.Num() && Num<Count; )
		{
			INT Method = Commands(i) & 0x1ffc;
			INT Params = (Commands(i)>>18) & 0x7ff;
			// What follows the last end command is not initialized.
			if( Ended && !(Method==CMD_BeginEnd && Params==1) )
				break;
			i++;
			Params = Min( Params, Commands.Num()-i );
			if( Method==CMD_BeginEnd )
				Ended = Params==1 && Commands(i)==0;
			else if( Method==CMD_Indices16 || Method==CMD_Indices32 )
				for( INT p=0; p<Params; p++ )
				{
					if( Num<Count )
						Indices[Num++] = (_WORD)Commands(i+p);
					if( Num<Count && Method==CMD_Indices16 )
						Indices[Num++] = (_WORD)(Commands(i+p)>>16);
				}
			i += Params;
		}
	}
	if( Num==Count )
		return 1;
	// A strip or list with a single vertex has no triangles.
	appMemzero( Indices, Count*sizeof(_WORD) );
	debugf( NAME_Warning, TEXT("%i of %i indices for %s of %s"), Num, Count, Name, Owner->GetFullName() );
	return 0;

	unguard;
}

/*-----------------------------------------------------------------------------
	Textures.
-----------------------------------------------------------------------------*/

// The record of a texture is the one of the Direct3D of the Xbox. The word
// at 12 has the format of the graphics chip.
struct FXboxTextureInfo
{
	DWORD	Offset;
	BYTE	Format;
	UBOOL	Swizzled;
	INT		UBits, VBits, NumMips;

	UBOOL Read( FXboxFile* File, INT Record )
	{
		enum { NV_CubeMap=0x04 };
		DWORD Bits = File->GetDword( Record+12 );
		Offset   = File->GetDword( Record+4 );
		NumMips  = (Bits>>16) & 15;
		UBits    = (Bits>>20) & 15;
		VBits    = (Bits>>24) & 15;
		Swizzled = 0;
		switch( (Bits>>8) & 255 )
		{
			case 0x0c: Format = TEXF_DXT1; break;
			case 0x0e: Format = TEXF_DXT3; break;
			case 0x0f: Format = TEXF_DXT5; break;
			case 0x3b: Format = TEXF_RGBA8; Swizzled = 1; break;
			default: return 0;
		}
		return !(Bits & NV_CubeMap) && UBits<=12 && VBits<=12;
	}
	INT MipSize( INT Mip ) const
	{
		INT U = Max( 1<<UBits>>Mip, 1 ), V = Max( 1<<VBits>>Mip, 1 );
		if( Format==TEXF_RGBA8 )
			return U*V*4;
		return Max(U/4,1) * Max(V/4,1) * (Format==TEXF_DXT1 ? 8 : 16);
	}
};

// The graphics chip keeps uncompressed texels in an order in which the bits
// of both coordinates alternate. Alpha is the first byte there and blue the
// last one, the reverse of the order in the packages.
static void Unswizzle( const DWORD* Src, DWORD* Dest, INT USize, INT VSize )
{
	DWORD MaskU = 0, MaskV = 0;
	for( DWORD Bit=1, Pos=1; Bit<(DWORD)USize || Bit<(DWORD)VSize; Bit<<=1 )
	{
		if( Bit<(DWORD)USize ) { MaskU |= Pos; Pos <<= 1; }
		if( Bit<(DWORD)VSize ) { MaskV |= Pos; Pos <<= 1; }
	}
	DWORD V = 0;
	for( INT y=0; y<VSize; y++, V=(V-MaskV)&MaskV )
	{
		DWORD U = 0;
		for( INT x=0; x<USize; x++, U=(U-MaskU)&MaskU )
		{
			DWORD Texel = Src[U|V];
			*Dest++ = (Texel>>24) | ((Texel>>8)&0xff00) | ((Texel<<8)&0xff0000) | (Texel<<24);
		}
	}
}

// Whether the name was made from a number. Such names say nothing outside of
// the package.
static UBOOL IsNumbered( const TCHAR* Name )
{
	INT Skip = appStrnicmp(Name,TEXT("cla"),3)==0 ? 3 : appStrnicmp(Name,TEXT("Texture"),7)==0 ? 7 : 0;
	if( !Skip )
		return 0;
	for( Name+=Skip; *Name; Name++ )
		if( !appIsDigit(*Name) )
			return 0;
	return 1;
}

// The disc has no picture for what none of its maps shows. Other maps can
// still use it, they get the average color.
static void FillTexture( UTexture* Texture )
{
	guard(FillTexture);
	// Terrain has its heights elsewhere.
	if( Texture->Format==TEXF_G16 || Texture->bParametric || Texture->USize<=0 || Texture->VSize<=0 )
		return;
	// The packages have a quarter of the average, or this default.
	FColor Color( 96, 96, 96, 255 );
	const FColor Average = Texture->MipZero;
	if( Average!=FColor(64,128,64,0) )
		Color = FColor( Min(Average.R*4,255), Min(Average.G*4,255), Min(Average.B*4,255), Min(Average.A*4,255) );
	const UBOOL  Alpha = Texture->Format!=TEXF_DXT1;
	const INT    Words = Alpha ? 8 : 4;
	Texture->Format = Alpha ? TEXF_DXT3 : TEXF_DXT1;
	const INT Blocks = Max(Texture->USize/4,1) * Max(Texture->VSize/4,1);
	FMipmap* Dest = new(Texture->Mips) FMipmap( Texture->UBits, Texture->VBits, Blocks*Words*2 );
	_WORD* Data = (_WORD*)&Dest->DataArray(0);
	for( INT i=0; i<Blocks; i++, Data+=Words )
	{
		if( Alpha )
			Data[0] = Data[1] = Data[2] = Data[3] = (Color.A>>4) * 0x1111;
		Data[Words-4] = Data[Words-3] = (Color.R>>3)<<11 | (Color.G>>2)<<5 | Color.B>>3;
		Data[Words-2] = Data[Words-1] = 0;
	}
	unguard;
}

UBOOL LoadXboxTexture( UTexture* Texture )
{
	guard(LoadXboxTexture);

	INT Record = 0;
	FXboxTextureInfo Info;
	FXboxFile* File = FXboxFiles::Get().Find( Texture, Texture->GetName(), XBF_Textures, Record, 1 );
	if( File && !Info.Read(File,Record) )
		File = NULL;
	if( !File && !IsNumbered(Texture->GetName()) )
	{
		// Prefer the same size over a smaller copy of the same shape. Others
		// only share the name.
		FString Key = FString(Texture->GetName()).Caps();
		TArray<FXboxFile*>& Files = FXboxFiles::Get().Files[XBF_Textures];
		INT BestSize = 0;
		for( INT Pass=0; Pass<3 && !File; Pass++ ) for( INT i=0; i<Files.Num(); i++ )
		{
			FXboxTextureInfo Test;
			INT TestRecord;
			if( Files(i)->GetPass()!=Pass || (TestRecord=Files(i)->Find(*Key))==INDEX_NONE || !Test.Read(Files(i),TestRecord) )
				continue;
			INT USize = 1<<Test.UBits, VSize = 1<<Test.VBits;
			if( USize*Texture->VSize==VSize*Texture->USize && USize<=Texture->USize && USize*4>=Texture->USize && USize>BestSize )
			{
				File     = Files(i);
				Info     = Test;
				BestSize = USize;
			}
		}
	}
	if( !File )
	{
		debugf( NAME_DevLoad, TEXT("%s has no data on the disc"), Texture->GetFullName() );
		FillTexture( Texture );
		return 0;
	}

	INT Mip, Size = 0;
	for( Mip=0; Mip<Info.NumMips; Mip++ )
		Size += Info.MipSize( Mip );
	TArray<BYTE> Data;
	Data.Add( Size );
	if( !Size || !File->ReadBulk(Info.Offset,Size,&Data(0)) )
	{
		debugf( NAME_Warning, TEXT("Can't read %s from %s"), Texture->GetFullName(), *File->Path );
		FillTexture( Texture );
		return 0;
	}

	Texture->Format = Info.Format;
	if( Texture->USize!=1<<Info.UBits || Texture->VSize!=1<<Info.VBits )
	{
		Texture->UBits = Info.UBits;
		Texture->VBits = Info.VBits;
		Texture->USize = Texture->UClamp = 1<<Info.UBits;
		Texture->VSize = Texture->VClamp = 1<<Info.VBits;
	}
	const BYTE* Src = &Data(0);
	for( Mip=0; Mip<Info.NumMips; Mip++ )
	{
		Size = Info.MipSize( Mip );
		FMipmap* Dest = new(Texture->Mips) FMipmap( Max(Info.UBits-Mip,0), Max(Info.VBits-Mip,0), Size );
		if( Info.Swizzled )
			Unswizzle( (const DWORD*)Src, (DWORD*)&Dest->DataArray(0), Dest->USize, Dest->VSize );
		else
			appMemcpy( &Dest->DataArray(0), Src, Size );
		Src += Size;
	}
	return 1;

	unguard;
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
