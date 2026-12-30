/*=============================================================================
	UnButtonGlyphs.cpp: What prompts show for a button.
=============================================================================*/

#include "Engine.h"

UFont*		FButtonGlyph::ButtonFont	= NULL;
UViewport*	FButtonGlyph::Viewport		= NULL;
UBOOL		FButtonGlyph::InMenu		= 0;

static const TCHAR* GlyphConfig = TEXT("ButtonGlyphs.ini");

struct FPromptButton
{
	const TCHAR*	Characters;	// In the button font. The first is English, the others are for other languages.
	const TCHAR*	Name;		// In ButtonGlyphs.ini.
	BYTE			Button;		// Of the gamepad.
	BYTE			MenuKey;	// Does the same in menus, see UGUIController::NativeKeyEvent.
	const TCHAR*	Command;	// Of the keys that do the same as moving the stick.
};

static const FPromptButton PromptButtons[] =
{
	{ TEXT("A"),		TEXT("A"),				IK_Joy1,	IK_Enter,			NULL },
	{ TEXT("B"),		TEXT("B"),				IK_Joy2,	IK_Escape,			NULL },
	{ TEXT("X"),		TEXT("X"),				IK_Joy3,	IK_X,				NULL },
	{ TEXT("Y"),		TEXT("Y"),				IK_Joy4,	IK_Y,				NULL },
	{ TEXT("b"),		TEXT("Black"),			IK_Joy5,	IK_K,				NULL },
	{ TEXT("c"),		TEXT("White"),			IK_Joy6,	IK_W,				NULL },
	{ TEXT("l[gio"),	TEXT("LeftTrigger"),	IK_Joy7,	IK_LeftBracket,		NULL },
	{ TEXT("r]dp"),		TEXT("RightTrigger"),	IK_Joy8,	IK_RightBracket,	NULL },
	{ TEXT(">"),		TEXT("Start"),			IK_Joy13,	IK_Enter,			NULL },
	{ TEXT("<"),		TEXT("Back"),			IK_Joy14,	IK_Escape,			NULL },
	{ TEXT("L{GIO"),	TEXT("LeftStick"),		IK_Joy15,	IK_None,			NULL },
	{ TEXT("R}DP"),		TEXT("RightStick"),		IK_Joy16,	IK_None,			NULL },
	{ TEXT("7"),		TEXT("Up"),				IK_None,	IK_None,			TEXT("MoveForward") },
	{ TEXT("1"),		TEXT("Left"),			IK_None,	IK_None,			TEXT("StrafeLeft") },
	{ TEXT("3"),		TEXT("Down"),			IK_None,	IK_None,			TEXT("MoveBackward") },
	{ TEXT("5"),		TEXT("Right"),			IK_None,	IK_None,			TEXT("StrafeRight") },
	{ TEXT("9"),		TEXT("All"),			IK_None,	IK_None,			NULL },
};

static const FPromptButton* FindPromptButton( TCHAR Character )
{
	for( INT i=0; i<ARRAY_COUNT(PromptButtons); i++ )
		if( appStrchr( PromptButtons[i].Characters, Character ) )
			return &PromptButtons[i];
	return NULL;
}

//
// The picture ButtonGlyphs.ini gives for a button or key, NULL without one.
//
static UTexture* FindPicture( const TCHAR* Style, const TCHAR* Name )
{
	guard(FindPicture);

	FString File;
	if( !GConfig->GetString( Style, Name, File, GlyphConfig ) || !File.Len() )
		return NULL;

	// Remembers missing pictures too.
	static TMap<FString,UTexture*> Pictures;
	const FString Path = FString::Printf( TEXT("UCRevivedGlyphs.%s_%s"), Style, *File );
	if( UTexture** Known = Pictures.Find( Path ) )
		return *Known;
	UTexture* Picture = Cast<UTexture>( UObject::StaticLoadObject( UTexture::StaticClass(), NULL, *Path, NULL, LOAD_NoWarn | LOAD_Quiet, NULL ) );
	if( Picture )
		Picture->AddToRoot();
	else
		debugf( NAME_Warning, TEXT("Missing button picture %s"), *Path );
	Pictures.Set( *Path, Picture );
	return Picture;

	unguard;
}

static UFont* GetLabelFont()
{
	static UFont* Font = NULL;
	if( !Font )
	{
		Font = CastChecked<UFont>( UObject::StaticLoadObject( UFont::StaticClass(), NULL, TEXT("T_Fonts2.SuiGeneris_18pt"), NULL, LOAD_NoWarn, NULL ) );
		Font->AddToRoot();
	}
	return Font;
}

static FString GetCommandLabel( UInput* Input, const TCHAR* Command )
{
	return Input->GetKeyLabel( Input->FindCommandKey( Command ) );
}

//
// Name the keys that do the same as a button of the gamepad.
//
static void FindKeys( UViewport* Viewport, UBOOL InMenu, const FPromptButton& Button, FButtonGlyph& Glyph )
{
	guard(FindKeys);

	UInput* Input = Viewport->Input;
	EInputKey Key = IK_None;
	if( InMenu )
	{
		// The arrows of the button font are right for the arrow keys as well.
		Key = (EInputKey)Button.MenuKey;
		if( Viewport->TypingInMenu && Key == IK_X )
			Key = IK_Backspace;
		else if( Viewport->TypingInMenu && Key == IK_Y )
			Key = IK_Space;
		if( Button.Button == IK_Joy15 )
			Glyph.Character = '9';
		else if( Button.Button == IK_Joy16 )
		{
			Glyph.Picture = Viewport->GetOuterUClient()->KeyPictures ? FindPicture( TEXT("Keyboard"), TEXT("Scroll") ) : NULL;
			if( !Glyph.Picture )
				Glyph.Label = Input->GetKeyLabel( IK_PageUp ) + TEXT(" / ") + Input->GetKeyLabel( IK_PageDown );
		}
	}
	else if( Button.Command )
		Key = Input->FindCommandKey( Button.Command );
	else if( Button.Button == IK_Joy15 )
	{
		static const TCHAR* Moves[] = { TEXT("MoveForward"), TEXT("StrafeLeft"), TEXT("MoveBackward"), TEXT("StrafeRight") };
		for( INT i=0; i<ARRAY_COUNT(Moves); i++ )
		{
			const FString Move = GetCommandLabel( Input, Moves[i] );
			if( Glyph.Label.Len() && Move.Len() > 1 )
				Glyph.Label += TEXT(" ");
			Glyph.Label += Move;
		}
	}
	else if( Button.Button != IK_None )
	{
		Key = Input->FindCommandKey( *UInput::MainCommand( Input->Bindings[Button.Button] ) );
		if( Key == IK_None && Button.Button == IK_Joy16 )
			Glyph.Label = TEXT("MOUSE");
	}

	const UBOOL Pictures = Viewport->GetOuterUClient()->KeyPictures;
	if( Key != IK_None )
	{
		if( Pictures )
			Glyph.Picture = FindPicture( TEXT("Keyboard"), Input->GetKeyName( Key ) );
		if( !Glyph.Picture )
			Glyph.Label = Input->GetKeyLabel( Key );
	}
	if( Pictures && Glyph.Label.Len() )
		Glyph.Picture = FindPicture( TEXT("Keyboard"), Glyph.Label.Len() > 1 ? TEXT("WideKey") : TEXT("Key") );

	unguard;
}

// Sizes of a label in units of the button font.
enum { LABEL_HEIGHT = 18, LABEL_MARGIN = 6, KEY_TOP = 2, KEY_SIDE = 1 };

// Keys and mice fill this part of the place of the button, which leaves some room to the text next to them.
static const FLOAT KeySize = 0.86f;

// The middle of the top of a key in Key.svg and WideKey.svg, which show its front below, and of a capital in the font.
static const FLOAT KeyFaceMiddle = 59.f / 128.f, CapitalMiddle = 0.6f;

static FLOAT GetLabelScale()
{
	FLOAT W, H;
	GetLabelFont()->GetCharSize( 'A', W, H );
	return H > 0.f ? LABEL_HEIGHT / H : 1.f;
}

const FButtonGlyph* FButtonGlyph::Find( UFont* Font, TCHAR Character )
{
	guard(FButtonGlyph::Find);

	if( !Font || Font != ButtonFont || !Viewport || !Viewport->Input || GIsEditor )
		return NULL;
	const FPromptButton* Button = FindPromptButton( Character );
	if( !Button )
		return NULL;

	// Prompts are measured many times before they are drawn.
	static struct FCached { UViewport* Viewport; QWORD Tick; FButtonGlyph Glyph; } Cache[2][128];
	FCached& Cached = Cache[InMenu != 0][Character & 127];
	FButtonGlyph& Glyph = Cached.Glyph;
	if( Cached.Viewport != Viewport || Cached.Tick != GTicks )
	{
		Cached.Viewport = Viewport;
		Cached.Tick = GTicks;
		Glyph.Picture = NULL;
		Glyph.Label.Empty();
		Glyph.Character = Character;

		if( !Viewport->UsingGamepad )
			FindKeys( Viewport, InMenu, *Button, Glyph );
		else
		{
			const BYTE Style = Viewport->GetOuterUClient()->GamepadGlyphs;
			const UBOOL PlayStation = Style == GAMEPADGLYPHS_PlayStation || (Style == GAMEPADGLYPHS_Auto && Viewport->Gamepad.IsPlayStation);
			// Pictures of the original controller have English letters.
			if( PlayStation || Character == *Button->Characters )
				Glyph.Picture = FindPicture( PlayStation ? TEXT("PlayStation") : TEXT("Xbox"), Button->Name );
		}

		// The arrows of the button font are blurred and end early.
		if( !Glyph.Picture && !Glyph.Label.Len() )
			if( const FPromptButton* Arrow = FindPromptButton( Glyph.Character ) )
				if( Arrow->Button == IK_None )
					Glyph.Picture = FindPicture( TEXT("Arrows"), Arrow->Name );

		// Not through UFont::GetCharSize, which asks here.
		const FFontCharacter& Cell = Font->Characters( (TCHARU)Font->RemapChar( Glyph.Character ) );
		Glyph.Width = Cell.USize;
		Glyph.Height = Cell.VSize;
		if( Glyph.Label.Len() )
		{
			FLOAT W, H;
			const FLOAT Scale = GetLabelScale();
			GetLabelFont()->StrLen( *Glyph.Label, W, H, Scale, Scale );
			Glyph.Width = appCeil( ::Max<FLOAT>( W + 2 * LABEL_MARGIN, Glyph.Height - 2 * KEY_TOP ) + 2 * KEY_SIDE );
		}
	}
	return Glyph.Picture || Glyph.Label.Len() || Glyph.Character != Character ? &Glyph : NULL;

	unguard;
}

FLOAT FButtonGlyph::Overhang( UFont* Font, TCHAR Character )
{
	guard(FButtonGlyph::Overhang);

	const FButtonGlyph* Glyph = Find( Font, Character );
	return Glyph ? Glyph->Width - Font->Characters( (TCHARU)Font->RemapChar( Character ) ).USize : 0.f;

	unguard;
}

static void DrawRect( UCanvas* Canvas, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FPlane Color )
{
	// Engine.WhiteSquareTexture has no render hints, so the canvas draws it opaque whatever its alpha is.
	static UTexture* White = NULL;
	if( !White )
	{
		White = CastChecked<UTexture>( UObject::StaticLoadObject( UTexture::StaticClass(), NULL, TEXT("T_UI_2.UI_Main_WhiteBlock"), NULL, LOAD_NoWarn, NULL ) );
		White->AddToRoot();
	}
	Canvas->DrawTile( White, X, Y, XL, YL, 0.f, 0.f, White->USize, White->VSize, 0.f, Color );
}

void FButtonGlyph::Draw( UCanvas* Canvas, FLOAT X, FLOAT Y, FLOAT ScaleX, FLOAT ScaleY, FPlane Color ) const
{
	guard(FButtonGlyph::Draw);

	const BYTE LastStyle = Canvas->Style;
	Canvas->Style = STY_Alpha;
	X += Canvas->OrgX;
	Y += Canvas->OrgY;
	if( !Viewport->UsingGamepad && (Picture || Label.Len()) )
	{
		X += Width * ScaleX * (1.f - KeySize) / 2.f;
		Y += Height * ScaleY * (1.f - KeySize) / 2.f;
		ScaleX *= KeySize;
		ScaleY *= KeySize;
	}

	if( !Label.Len() )
	{
		if( Picture )
		{
			// A picture may have empty sides to fill the size textures must have.
			const FLOAT WholeUL = Picture->VSize * Width / Height, UL = ::Min<FLOAT>( WholeUL, Picture->USize );
			const FLOAT XL = Width * ScaleX * UL / WholeUL;
			Canvas->DrawTile( Picture, X + (Width * ScaleX - XL) / 2.f, Y, XL, Height * ScaleY, (Picture->USize - UL) / 2.f, 0.f, UL, Picture->VSize, 0.f, Color );
		}
		else
		{
			const FFontCharacter& Cell = ButtonFont->Characters( (TCHARU)ButtonFont->RemapChar( Character ) );
			Canvas->DrawTile( ButtonFont->Textures( Cell.TextureIndex ), X, Y, Width * ScaleX, Height * ScaleY,
				Cell.StartU, Cell.StartV, Cell.USize, Cell.VSize, 0.f, Color );
		}
	}
	else
	{
		const FLOAT KeyX = X + KEY_SIDE * ScaleX, KeyY = Y + KEY_TOP * ScaleY;
		const FLOAT KeyXL = (Width - 2 * KEY_SIDE) * ScaleX, KeyYL = (Height - 2 * KEY_TOP) * ScaleY;
		if( Picture )
		{
			// The ends keep their shape, the middle stretches.
			const FLOAT EndU = Picture->USize / 4.f;
			const FLOAT EndXL = ::Min<FLOAT>( KeyXL / 2.f, KeyYL * EndU / Picture->VSize );
			Canvas->DrawTile( Picture, KeyX, KeyY, EndXL, KeyYL, 0.f, 0.f, EndU, Picture->VSize, 0.f, Color );
			Canvas->DrawTile( Picture, KeyX + EndXL, KeyY, KeyXL - 2.f * EndXL, KeyYL, EndU, 0.f, Picture->USize - 2.f * EndU, Picture->VSize, 0.f, Color );
			Canvas->DrawTile( Picture, KeyX + KeyXL - EndXL, KeyY, EndXL, KeyYL, Picture->USize - EndU, 0.f, EndU, Picture->VSize, 0.f, Color );
		}
		else
		{
			// Nothing overlaps, or the border would shine through the face while the key fades.
			const FPlane Border( Color.X * 0.48f, Color.Y * 0.54f, Color.Z * 0.54f, Color.W );
			const FPlane Face( 0.05f, 0.09f, 0.09f, Color.W );
			const FLOAT FaceXL = KeyXL - 2.f * ScaleX, FaceYL = KeyYL - 2.f * ScaleY;
			DrawRect( Canvas, KeyX, KeyY, KeyXL, ScaleY, Border );
			DrawRect( Canvas, KeyX, KeyY + KeyYL - ScaleY, KeyXL, ScaleY, Border );
			DrawRect( Canvas, KeyX, KeyY + ScaleY, ScaleX, FaceYL, Border );
			DrawRect( Canvas, KeyX + KeyXL - ScaleX, KeyY + ScaleY, ScaleX, FaceYL, Border );
			DrawRect( Canvas, KeyX + ScaleX, KeyY + ScaleY, FaceXL, FaceYL, Face );
		}

		UFont* Font = GetLabelFont();
		const FLOAT Scale = GetLabelScale();
		FLOAT XL, YL;
		Font->StrLen( *Label, XL, YL, Scale * ScaleX, Scale * ScaleY );
		FLOAT TextX = KeyX + (KeyXL - XL) / 2.f;
		const FLOAT TextY = KeyY + KeyYL * (Picture ? KeyFaceMiddle : 0.5f) - YL * CapitalMiddle;
		for( const TCHAR* Text=*Label; *Text; Text++ )
		{
			FFontCharacter Cell = Font->Characters( (TCHARU)Font->RemapChar( *Text ) );
			FLOAT CellWidth;
			FOutlineText::GetCell( Font, *Text, Cell, CellWidth );
			if( Font->Textures.IsValidIndex( Cell.TextureIndex ) &&
				!FOutlineText::Draw( Canvas, Font, *Text, TextX, TextY, CellWidth * Scale * ScaleX, Cell.VSize * Scale * ScaleY,
					0.f, 0.f, CellWidth, Cell.VSize, Color ) )
				Canvas->DrawTile( Font->Textures( Cell.TextureIndex ), TextX, TextY, Cell.USize * Scale * ScaleX, Cell.VSize * Scale * ScaleY,
					Cell.StartU, Cell.StartV, Cell.USize, Cell.VSize, 0.f, Color );
			TextX += (CellWidth + Font->Kerning) * Scale * ScaleX;
		}
	}
	Canvas->Style = LastStyle;

	unguard;
}

UBOOL FButtonGlyph::DrawIcon( UCanvas* Canvas, UMaterial* Icon, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FPlane Color )
{
	guard(FButtonGlyph::DrawIcon);

	static const FName White( TEXT("UI_Button_White") ), Black( TEXT("UI_Button_Black") );
	const TCHAR Character = Icon->GetFName() == White ? 'c' : Icon->GetFName() == Black ? 'b' : 0;
	const FButtonGlyph* Glyph = Character ? Find( ButtonFont, Character ) : NULL;
	if( !Glyph )
		return 0;
	const FLOAT Scale = YL / Glyph->Height;
	Glyph->Draw( Canvas, X + (XL - Glyph->Width * Scale) / 2.f, Y, Scale, Scale, Color );
	return 1;

	unguard;
}
