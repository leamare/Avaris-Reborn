#include "SetupWindow.h"
#include "AssetInstall.h"
#include "LauncherTexts.h"
#include "../../Drivers/Platform/SDL/Inc/RendererList.h"
#include "OutlineFont.h"
#include "Michroma.h"
#include "Tektur.h"
#include "Logo.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <stdio.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

/*-----------------------------------------------------------------------------
	Window.
-----------------------------------------------------------------------------*/

// Of text with the scale 1: the height of capitals, how far below the top of the text its line is, and the
// thickness that makes the letters more like those of the game, as a part of the height.
static const float CapitalHeight = 21, TextLine = 33, BoldX = 0.045f, BoldY = 0.025f;

static const float Width = 960, Height = 540, RowHeight = 44, ListLeft = 90, ListWidth = 500, PanelRight = ListLeft + ListWidth + 20;
static const SDL_FRect LogoPlace = { 628, 92, 315, 300 };
// The language in the corner. The list opens below it.
static const SDL_FRect LanguagePlace = { Width - 60 - 190, 36, 190, 34 };
static const float LanguageHeight = 34;
static const int MaxRows = 6;		// Of a longer list the rest is scrolled.
static const Uint64 RepeatAfter = 400, RepeatEvery = 90;		// Milliseconds, of a button or a stick that is held.

struct FRow
{
	std::string	Label, Value, Hint;
	bool		Enabled = true;		// Otherwise it only shows its hint.
};

enum EAction
{
	ACTION_None, ACTION_Select, ACTION_Back, ACTION_Left, ACTION_Right, ACTION_Close
};

class FSetupWindow
{
public:
	FSetupWindow() : ChosenEvent( SDL_RegisterEvents(1) ) {}

	~FSetupWindow()
	{
		for( SDL_Gamepad* Gamepad : Gamepads )
			SDL_CloseGamepad( Gamepad );
		SDL_DestroyTexture( Logo );
		ClearLetters();
		SDL_DestroyRenderer( Renderer );
		SDL_DestroyWindow( Window );
		// The engine starts it again with its own settings.
		SDL_Quit();
	}

	bool Open()
	{
		SDL_SetHint( SDL_HINT_APP_NAME, "Unreal Championship 2" );
		if( !SDL_Init( SDL_INIT_VIDEO ) )
			return false;
		SDL_InitSubSystem( SDL_INIT_GAMEPAD );
		if( !SDL_CreateWindowAndRenderer( "Unreal Championship 2", (int)Width, (int)Height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &Window, &Renderer ) )
			return false;
		if( SDL_Surface* Icon = SDL_LoadPNG( "../Help/Avaris.png" ) )
		{
			SDL_SetWindowIcon( Window, Icon );
			SDL_DestroySurface( Icon );
		}
		SDL_SetRenderVSync( Renderer, 1 );
		SDL_SetRenderLogicalPresentation( Renderer, (int)Width, (int)Height, SDL_LOGICAL_PRESENTATION_LETTERBOX );
		SDL_SetRenderDrawBlendMode( Renderer, SDL_BLENDMODE_BLEND );

		SDL_Surface* Picture = SDL_LoadPNG_IO( SDL_IOFromConstMem( LogoPng, LogoPng_len ), true );
		Logo = Picture ? SDL_CreateTextureFromSurface( Renderer, Picture ) : nullptr;
		SDL_DestroySurface( Picture );

		return Font.Load( MichromaTtf, MichromaTtf_len ) && Cyrillic.Load( TekturTtf, TekturTtf_len );
	}

	// Handles what has happened since the last frame. Rows can be chosen with everything a player may have.
	// The language is changed in here, the caller does not notice.
	EAction Update( const std::vector<FRow>& Rows )
	{
		EAction Action = ACTION_None;
		SDL_Event Event;
		// Everything moves with the picture, so it is enough to wait for that.
		while( Action == ACTION_None && SDL_PollEvent( &Event ) )
		{
			SDL_ConvertEventToRenderCoordinates( Renderer, &Event );
			if( Event.type == SDL_EVENT_QUIT )
				return ACTION_Close;
			else if( Event.type == SDL_EVENT_KEY_DOWN )
				UsedPad = nullptr, Action = Press( Event.key.key, Rows.size() );
			else if( Event.type == SDL_EVENT_GAMEPAD_ADDED )
			{
				if( SDL_Gamepad* Gamepad = SDL_OpenGamepad( Event.gdevice.which ) )
					Gamepads.push_back( Gamepad );
			}
			else if( Event.type == SDL_EVENT_GAMEPAD_REMOVED )
			{
				SDL_Gamepad* const Gamepad = SDL_GetGamepadFromID( Event.gdevice.which );
				if( Gamepad == UsedPad )
					UsedPad = nullptr, HeldKey = SDLK_UNKNOWN, Stick[0] = Stick[1] = 0;
				Gamepads.erase( std::remove( Gamepads.begin(), Gamepads.end(), Gamepad ), Gamepads.end() );
				SDL_CloseGamepad( Gamepad );
			}
			else if( Event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN )
				Action = PressPad( Event.gbutton.which, FromButton( Event.gbutton.button ), Rows.size() );
			else if( Event.type == SDL_EVENT_GAMEPAD_BUTTON_UP )
			{
				if( FromButton( Event.gbutton.button ) == HeldKey )
					HeldKey = SDLK_UNKNOWN;
			}
			else if( Event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && Event.gaxis.axis <= SDL_GAMEPAD_AXIS_LEFTY )
			{
				// One step each time the stick leaves the middle.
				const bool Vertical = Event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY;
				const int Side = Event.gaxis.value > 20000 ? 1 : Event.gaxis.value < -20000 ? -1 : abs( Event.gaxis.value ) < 10000 ? 0 : Stick[Vertical];
				if( !Side && Stick[Vertical] )
					HeldKey = SDLK_UNKNOWN;
				if( Side && Side != Stick[Vertical] )
					Action = PressPad( Event.gaxis.which, Vertical ? (Side > 0 ? SDLK_DOWN : SDLK_UP) : (Side > 0 ? SDLK_RIGHT : SDLK_LEFT), Rows.size() );
				Stick[Vertical] = Side;
			}
			else if( Event.type == SDL_EVENT_MOUSE_WHEEL && !ListOpen )
				Selected = SDL_clamp( Selected - (int)Event.wheel.integer_y, 0, (std::max)( (int)Rows.size() - 1, 0 ) );
			else if( Event.type == SDL_EVENT_MOUSE_MOTION )
			{
				UsedPad = nullptr;
				const int Language = FindLanguage( Event.motion.x, Event.motion.y );
				const int Row = ListOpen ? -1 : FindRow( Event.motion.x, Event.motion.y, Rows.size() );
				if( Language >= 0 )
					ListSelected = Language;
				if( Row >= 0 )
					Selected = Row;
				if( !ListOpen && (Row >= 0 || IsInside( LanguagePlace, Event.motion.x, Event.motion.y )) )
					InCorner = Row < 0 && HasLanguages;
			}
			else if( Event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && Event.button.button == SDL_BUTTON_LEFT )
			{
				const int Row = FindRow( Event.button.x, Event.button.y, Rows.size() );
				if( ListOpen || (HasLanguages && IsInside( LanguagePlace, Event.button.x, Event.button.y )) )
				{
					ListSelected = FindLanguage( Event.button.x, Event.button.y );
					SwitchList();
				}
				else if( Row >= 0 )
				{
					InCorner = false;
					Selected = Row;
					Action = ACTION_Select;
				}
			}
			else if( Event.type == SDL_EVENT_DROP_FILE && Event.drop.data )
				Chosen = Event.drop.data;
			else if( Event.type == ChosenEvent )
			{
				DialogOpen = false;
				DialogFailed = !Event.user.code;
				if( char* Path = (char*)Event.user.data1 )
				{
					Chosen = Path;
					SDL_free( Path );
				}
			}
			Action = Settle( Action, Rows );
		}
		if( Action == ACTION_None && HeldKey != SDLK_UNKNOWN && SDL_GetTicks() >= NextRepeat )
		{
			NextRepeat = SDL_GetTicks() + RepeatEvery;
			Action = Settle( Press( HeldKey, Rows.size() ), Rows );
		}
		return Action;
	}

	void Draw( const std::string& Title, const std::vector<std::string>& Text, const std::vector<FRow>& Rows, float Part=-1 )
	{
		SDL_SetRenderDrawColor( Renderer, 0, 22, 20, 255 );
		SDL_RenderClear( Renderer );
		// With the middle color in the other two corners there is no edge between the triangles.
		const SDL_FColor Dark = { 0.f, 0.08f, 0.07f, 1.f }, Middle = { 0.01f, 0.23f, 0.2f, 1.f }, Bright = { 0.02f, 0.38f, 0.33f, 1.f };
		Quad( 0, 0, Width, 0, Width, Height, 0, Height, Dark, Middle, Bright, Middle );

		const SDL_FColor Panel = { 0.f, 0.03f, 0.03f, 0.86f }, White = { 0.86f, 0.9f, 0.89f, 1.f }, Gray = { 0.5f, 0.6f, 0.58f, 1.f }, Faint = { 0.24f, 0.32f, 0.31f, 1.f };
		SDL_RenderTexture( Renderer, Logo, nullptr, &LogoPlace );
		const float TitleRoom = (HasLanguages ? LanguagePlace.x - 20 : Width - 60) - (ListLeft - 30);
		Print( Title, ListLeft - 30, 44, 0.9f * (std::min)( 1.f, TitleRoom / GetTextWidth( Title, 0.9f ) ), White );

		float Y = 104;
		for( const std::string& Line : Text )
			for( const std::string& Piece : Wrap( Line, 0.55f, PanelRight - ListLeft + 30 ) )
			{
				Print( Piece, ListLeft - 30, Y, 0.55f, White );
				Y += 25;
			}

		if( Part >= 0 )
		{
			Quad( ListLeft - 30, 340, PanelRight, 340, PanelRight, 364, ListLeft - 30, 364, Panel, Panel, Panel, Panel );
			const float Right = ListLeft - 27 + (PanelRight - 3 - ListLeft + 27) * SDL_clamp( Part, 0.f, 1.f );
			const SDL_FColor From = { 0.05f, 0.35f, 0.3f, 1.f }, To = { 0.2f, 0.8f, 0.68f, 1.f };
			Quad( ListLeft - 27, 343, Right, 343, Right, 361, ListLeft - 27, 361, From, To, To, From );
		}

		if( !Rows.empty() )
		{
			const float Top = GetTop( Rows.size() ) - 14, Bottom = Height - 62, Left = ListLeft - 30, Right = PanelRight;
			Quad( Left, Top, Right - 24, Top, Right, Top + 24, Left, Top + 24, Panel, Panel, Panel, Panel );
			Quad( Left, Top + 24, Right, Top + 24, Right, Bottom, Left, Bottom, Panel, Panel, Panel, Panel );
		}
		First = GetFirst( Rows.size() );
		for( size_t Index = First; Index < Rows.size() && Index < (size_t)First + MaxRows; Index++ )
		{
			const float RowTop = GetTop( Rows.size() ) + (Index - First) * RowHeight;
			const bool Active = (int)Index == Selected && !(HasLanguages && InCorner);
			if( Active )
			{
				const float Light = Rows[Index].Enabled ? 1.f : 0.4f;
				const SDL_FColor From = { 0.16f * Light, 0.55f * Light, 0.48f * Light, 1.f }, To = { 0.07f * Light, 0.34f * Light, 0.3f * Light, 1.f };
				const float Right = ListLeft + ListWidth;
				Quad( ListLeft - 14, RowTop + 3, Right - 14, RowTop + 3, Right, RowTop + 17, ListLeft - 14, RowTop + 17, From, To, To, From );
				Quad( ListLeft - 14, RowTop + 17, Right, RowTop + 17, Right, RowTop + RowHeight - 3, ListLeft - 14, RowTop + RowHeight - 3, From, To, To, From );
			}
			const float Room = ListWidth - 30 - (Rows[Index].Value.empty() ? 0 : GetTextWidth( Rows[Index].Value, 0.7f ) + 60);
			Print( Shorten( Rows[Index].Label, 0.75f, Room ), ListLeft, RowTop + 7, 0.75f, !Rows[Index].Enabled ? (Active ? Gray : Faint) : Active ? White : Gray );
			if( !Rows[Index].Value.empty() )
			{
				const std::string Value = Active ? "< " + Rows[Index].Value + " >" : Rows[Index].Value;
				Print( Value, ListLeft + ListWidth - 20 - GetTextWidth( Value, 0.7f ), RowTop + 8, 0.7f, Active ? White : Gray );
			}
		}
		if( (int)Rows.size() > MaxRows )
		{
			const float Top = GetTop( Rows.size() ), RowPart = MaxRows * RowHeight / Rows.size();
			Quad( PanelRight - 12, Top + First * RowPart, PanelRight - 8, Top + First * RowPart, PanelRight - 8, Top + (First + MaxRows) * RowPart, PanelRight - 12, Top + (First + MaxRows) * RowPart, Gray, Gray, Gray, Gray );
		}
		if( UsedPad )
		{
			const float End = DrawButton( SDL_GAMEPAD_BUTTON_EAST, Tr( ListOpen ? "BACK" : BackText ), Width - 60, White );
			DrawButton( SDL_GAMEPAD_BUTTON_SOUTH, Tr( "CHOOSE" ), End - 24, White );
		}
		Quad( ListLeft - 30, Height - 48, Width - 60, Height - 48, Width - 60, Height - 18, ListLeft - 30, Height - 18, Panel, Panel, Panel, Panel );
		if( HasLanguages && InCorner )
			Print( Tr( "LANGUAGE OF THIS WINDOW AND THE GAME" ), ListLeft - 16, Height - 44, 0.5f, White );
		else if( Selected < (int)Rows.size() )
			Print( Rows[Selected].Hint, ListLeft - 16, Height - 44, 0.5f, White );
		if( HasLanguages )
			DrawLanguages( White, Gray );
		SDL_RenderPresent( Renderer );
		// Not every system waits for the display.
		SDL_Delay( 5 );
	}

	bool UsesGamepad() const { return UsedPad != nullptr; }

	void Choose( bool Folder )
	{
		if( DialogOpen )
			return;
		DialogOpen = true;
		const SDL_DialogFileCallback Callback = []( void* User, const char* const* Paths, int )
		{
			// This may be another thread.
			SDL_Event Event = {};
			Event.type = static_cast<FSetupWindow*>( User )->ChosenEvent;
			Event.user.code = Paths != nullptr;
			if( Paths && Paths[0] )
				Event.user.data1 = SDL_strdup( Paths[0] );
			SDL_PushEvent( &Event );
		};
		// They have to stay until the answer comes.
		static SDL_DialogFileFilter Filters[] = { { "", "xiso;iso;zip" }, { "", "*" } };
		Filters[0].name = Tr( "Disc images and zip archives" );
		Filters[1].name = Tr( "All files" );
		if( Folder )
			SDL_ShowOpenFolderDialog( Callback, this, Window, nullptr, false );
		else
			SDL_ShowOpenFileDialog( Callback, this, Window, Filters, 2, nullptr, false );
	}

	int			Selected = 0;
	bool		HasLanguages = false;		// Shows the language in the corner. It is above the first row for the keys.
	const char*	BackText = "QUIT";			// What the button to go back does, for who has a gamepad.
	std::string	Chosen;
	bool		DialogFailed = false;		// That of the system could not be opened.

private:
	// Keeps the selection in the list, and what cannot be chosen from being it.
	EAction Settle( EAction Action, const std::vector<FRow>& Rows )
	{
		const int Count = (int)Rows.size();
		Selected = Count ? (Selected + Count) % Count : 0;
		return Action == ACTION_Select && Count && !Rows[Selected].Enabled ? ACTION_None : Action;
	}

	EAction PressPad( SDL_JoystickID Pad, SDL_Keycode Key, size_t Rows )
	{
		UsedPad = SDL_GetGamepadFromID( Pad );
		// To choose or to leave something twice is never meant.
		HeldKey = Key == SDLK_RETURN || Key == SDLK_ESCAPE ? (SDL_Keycode)SDLK_UNKNOWN : Key;
		NextRepeat = SDL_GetTicks() + RepeatAfter;
		return Press( Key, Rows );
	}

	EAction Press( SDL_Keycode Key, size_t Rows )
	{
		const int Count = (int)GetLauncherLanguages().size();
		if( HasLanguages && (InCorner || ListOpen) )
		{
			const int Step = Key == SDLK_UP ? -1 : Key == SDLK_DOWN ? 1 : 0;
			if( ListOpen && Step )
				ListSelected = ListSelected < 0 ? 0 : (ListSelected + Step + Count) % Count;
			else if( Step )
			{
				InCorner = false;
				Selected = Step > 0 ? 0 : (int)Rows - 1;
			}
			else if( Key == SDLK_RETURN || Key == SDLK_KP_ENTER || Key == SDLK_SPACE )
				SwitchList();
			else if( Key == SDLK_ESCAPE && ListOpen )
				ListOpen = false;
			else if( Key == SDLK_ESCAPE )
				return ACTION_Back;
			return ACTION_None;
		}
		if( HasLanguages && ((Key == SDLK_UP && Selected == 0) || (Key == SDLK_DOWN && Selected == (int)Rows - 1)) )
		{
			InCorner = true;
			return ACTION_None;
		}
		switch( Key )
		{
			case SDLK_UP:		Selected--;	return ACTION_None;
			case SDLK_DOWN:		Selected++;	return ACTION_None;
			case SDLK_PAGEUP:	Selected = (std::max)( Selected - MaxRows, 0 );	return ACTION_None;
			case SDLK_PAGEDOWN:	Selected = (std::min)( Selected + MaxRows, (int)Rows - 1 );	return ACTION_None;
			case SDLK_LEFT:		return ACTION_Left;
			case SDLK_RIGHT:	return ACTION_Right;
			case SDLK_RETURN:
			case SDLK_KP_ENTER:
			case SDLK_SPACE:	return ACTION_Select;
			case SDLK_ESCAPE:	return ACTION_Back;
			default:			return ACTION_None;
		}
	}

	static SDL_Keycode FromButton( int Button )
	{
		switch( Button )
		{
			case SDL_GAMEPAD_BUTTON_DPAD_UP:	return SDLK_UP;
			case SDL_GAMEPAD_BUTTON_DPAD_DOWN:	return SDLK_DOWN;
			case SDL_GAMEPAD_BUTTON_DPAD_LEFT:	return SDLK_LEFT;
			case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:	return SDLK_RIGHT;
			case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:	return SDLK_PAGEUP;
			case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:	return SDLK_PAGEDOWN;
			case SDL_GAMEPAD_BUTTON_SOUTH:
			case SDL_GAMEPAD_BUTTON_START:		return SDLK_RETURN;
			case SDL_GAMEPAD_BUTTON_EAST:		return SDLK_ESCAPE;
			default:							return SDLK_UNKNOWN;
		}
	}

	static float GetTop( size_t Rows )
	{
		return Height - 76 - (std::min)( (int)Rows, MaxRows ) * RowHeight;
	}

	// The first row that is shown, so that the selected one is.
	int GetFirst( size_t Rows ) const
	{
		return (std::max)( (std::min)( SDL_clamp( First, Selected - MaxRows + 1, Selected ), (int)Rows - MaxRows ), 0 );
	}

	int FindRow( float X, float Y, size_t Rows ) const
	{
		const float Row = (Y - GetTop( Rows )) / RowHeight;
		return X >= ListLeft - 14 && X < ListLeft + ListWidth && Row >= 0 && Row < (std::min)( (int)Rows, MaxRows ) ? (int)Row + GetFirst( Rows ) : -1;
	}

	std::string Shorten( const std::string& Text, float Scale, float Limit )
	{
		if( GetTextWidth( Text, Scale ) <= Limit )
			return Text;
		std::string Short;
		for( int Code : GetLetters( Text ) )
		{
			char Bytes[5] = {};
			SDL_UCS4ToUTF8( Code, Bytes );
			if( GetTextWidth( Short + Bytes + "...", Scale ) > Limit )
				break;
			Short += Bytes;
		}
		return Short + "...";
	}

	// A button of the gamepad with what it does, in front of Right. Returns where it starts.
	float DrawButton( SDL_GamepadButton Button, const std::string& Text, float Right, SDL_FColor Color )
	{
		const SDL_GamepadButtonLabel Label = SDL_GetGamepadButtonLabel( UsedPad, Button );
		const bool South = Button == SDL_GAMEPAD_BUTTON_SOUTH;
		const char* const Name = Label == SDL_GAMEPAD_BUTTON_LABEL_A ? "A" : Label == SDL_GAMEPAD_BUTTON_LABEL_B ? "B"
			: Label == SDL_GAMEPAD_BUTTON_LABEL_CROSS ? "X" : Label == SDL_GAMEPAD_BUTTON_LABEL_CIRCLE ? "O" : South ? "A" : "B";
		const float Y = Height - 80, Radius = 12, Left = Right - GetTextWidth( Text, 0.5f ) - Radius * 2 - 8;
		SDL_Vertex Circle[3 * 24];
		for( int Index = 0; Index < 24; Index++ )
			for( int Corner = 0; Corner < 3; Corner++ )
			{
				const float Angle = (Index + (Corner == 2)) * SDL_PI_F / 12, Size = Corner ? Radius : 0;
				Circle[Index * 3 + Corner] = { { Left + Radius + SDL_cosf( Angle ) * Size, Y + SDL_sinf( Angle ) * Size }, { 0.f, 0.03f, 0.03f, 1.f }, {} };
			}
		SDL_RenderGeometry( Renderer, nullptr, Circle, 3 * 24, nullptr, 0 );
		Print( Name, Left + Radius - GetTextWidth( Name, 0.5f ) / 2, Y + CapitalHeight * 0.25f - TextLine * 0.5f, 0.5f, { 0.2f, 0.8f, 0.68f, 1.f } );
		Print( Text, Right - GetTextWidth( Text, 0.5f ), Y + CapitalHeight * 0.25f - TextLine * 0.5f, 0.5f, Color );
		return Left;
	}

	static bool IsInside( const SDL_FRect& Place, float X, float Y )
	{
		return X >= Place.x && X < Place.x + Place.w && Y >= Place.y && Y < Place.y + Place.h;
	}

	// Of the open list, or -1.
	int FindLanguage( float X, float Y ) const
	{
		const float Row = (Y - LanguagePlace.y - LanguagePlace.h) / LanguageHeight;
		return ListOpen && X >= LanguagePlace.x && X < LanguagePlace.x + LanguagePlace.w && Row >= 0 && Row < GetLauncherLanguages().size() ? (int)Row : -1;
	}

	static int GetCurrentLanguage()
	{
		const std::vector<FLauncherLanguage>& Languages = GetLauncherLanguages();
		int Index = 0;
		while( SDL_strcmp( Languages[Index].Code, GetLauncherLanguage() ) )
			Index++;
		return Index;
	}

	// Opens the list, or closes it and takes what is chosen in it.
	void SwitchList()
	{
		if( ListOpen && ListSelected >= 0 )
			SetLauncherLanguage( GetLauncherLanguages()[ListSelected].Code );
		ListOpen = !ListOpen;
		InCorner = true;
		ListSelected = GetCurrentLanguage();
	}

	void DrawLanguages( SDL_FColor White, SDL_FColor Gray )
	{
		const SDL_FColor Panel = { 0.f, 0.03f, 0.03f, 0.86f }, Solid = { 0.f, 0.05f, 0.045f, 1.f };
		const SDL_FColor From = { 0.16f, 0.55f, 0.48f, 1.f }, To = { 0.07f, 0.34f, 0.3f, 1.f };
		const std::vector<FLauncherLanguage>& Languages = GetLauncherLanguages();
		const float Left = LanguagePlace.x, Right = Left + LanguagePlace.w, Top = LanguagePlace.y, Bottom = Top + LanguagePlace.h;
		const SDL_FColor Start = InCorner ? From : Panel, End = InCorner ? To : Panel;
		// The cut corner is that of the other panels.
		Quad( Left, Top, Right - 14, Top, Right, Top + 14, Left, Top + 14, Start, End, End, Start );
		Quad( Left, Top + 14, Right, Top + 14, Right, Bottom, Left, Bottom, Start, End, End, Start );
		const SDL_FColor Color = InCorner ? White : Gray;
		Print( Languages[GetCurrentLanguage()].Title, Left + 14, Top + 5, 0.55f, Color );
		const float Middle = Right - 24, Tip = ListOpen ? Top + 13 : Top + 22, Base = ListOpen ? Top + 21 : Top + 14;
		Quad( Middle - 7, Base, Middle + 7, Base, Middle, Tip, Middle, Tip, Color, Color, Color, Color );
		if( !ListOpen )
			return;
		const float ListEnd = Bottom + Languages.size() * LanguageHeight;
		Quad( Left, Bottom, Right, Bottom, Right, ListEnd, Left, ListEnd, Solid, Solid, Solid, Solid );
		for( size_t Index = 0; Index < Languages.size(); Index++ )
		{
			const float RowTop = Bottom + Index * LanguageHeight;
			const bool Active = (int)Index == ListSelected;
			if( Active )
				Quad( Left + 3, RowTop + 2, Right - 3, RowTop + 2, Right - 3, RowTop + LanguageHeight - 2, Left + 3, RowTop + LanguageHeight - 2, From, To, To, From );
			Print( Languages[Index].Title, Left + 14, RowTop + 5, 0.55f, Active ? White : Gray );
		}
	}

	void Quad( float X0, float Y0, float X1, float Y1, float X2, float Y2, float X3, float Y3, SDL_FColor A, SDL_FColor B, SDL_FColor C, SDL_FColor D )
	{
		const SDL_Vertex Corners[] = { { { X0, Y0 }, A, {} }, { { X1, Y1 }, B, {} }, { { X2, Y2 }, C, {} }, { { X3, Y3 }, D, {} } };
		static const int Order[] = { 0, 1, 2, 0, 2, 3 };
		SDL_RenderGeometry( Renderer, nullptr, Corners, 4, Order, 6 );
	}

	struct FLetter
	{
		SDL_Texture*	Texture = nullptr;
		float			Left = 0, Top = 0;		// From the start of the letter on the line, in pixels.
	};

	void ClearLetters()
	{
		for( const auto& Letter : Letters )
			SDL_DestroyTexture( Letter.second.Texture );
		Letters.clear();
	}

	static std::vector<int> GetLetters( const std::string& Text )
	{
		std::vector<int> Codes;
		for( const char* Position = Text.c_str(); const Uint32 Code = SDL_StepUTF8( &Position, nullptr ); )
			Codes.push_back( (int)Code );
		return Codes;
	}

	// Russian is written in the other font from the first to the last letter, one text never has two of them.
	static int GetKey( int Code ) { return SDL_strcmp( GetLauncherLanguage(), "rus" ) ? Code : Code | 1 << 21; }

	// What the fonts have for a character. Paths may have others.
	const FOutline& GetOutline( int Code, float& Advance )
	{
		const int Key = GetKey( Code );
		auto Known = Outlines.find( Key );
		if( Known == Outlines.end() )
		{
			auto& New = Outlines[Key];
			bool IsCyrillic = Key != Code && Cyrillic.GetOutline( Code, New.first, New.second );
			if( !IsCyrillic && !Font.GetOutline( Code, New.first, New.second ) )
				IsCyrillic = Cyrillic.GetOutline( Code, New.first, New.second ) || !Font.GetOutline( '?', New.first, New.second );
			if( !IsCyrillic && !New.first.IsEmpty() )
				New.first.Embolden( BoldX, BoldY );
			Known = Outlines.find( Key );
		}
		Advance = Known->second.second * CapitalHeight;
		return Known->second.first;
	}

	float GetTextWidth( const std::string& Text, float Scale )
	{
		float Sum = 0, Advance;
		for( int Letter : GetLetters( Text ) )
		{
			GetOutline( Letter, Advance );
			Sum += Advance * Scale;
		}
		return Sum;
	}

	// Letters are drawn once in the size they have on the screen.
	const FLetter& GetLetter( int Character, int Capital, int Quarter )
	{
		const Sint64 Key = ((Sint64)Capital * 4 + Quarter) << 24 | GetKey( Character );
		auto Known = Letters.find( Key );
		if( Known != Letters.end() )
			return Known->second;

		FLetter& Letter = Letters[Key];
		float Advance, MinX, MinY, MaxX, MaxY;
		FOutline Outline = GetOutline( Character, Advance );
		if( Outline.IsEmpty() )
			return Letter;
		Outline.Transform( (float)Capital, (float)Capital, Quarter / 4.f, 0 );
		Outline.GetBounds( MinX, MinY, MaxX, MaxY );
		Letter.Left = std::floor( MinX );
		Letter.Top = std::floor( MinY );
		const int Wide = (int)std::ceil( MaxX - Letter.Left ), High = (int)std::ceil( MaxY - Letter.Top );
		if( Wide <= 0 || High <= 0 )
			return Letter;
		Outline.Transform( 1, 1, -Letter.Left, -Letter.Top );
		std::vector<uint8_t> Alpha( Wide * High, 0 );
		DrawOutline( Outline, Alpha.data(), Wide, Wide, High );
		std::vector<Uint32> Pixels( Wide * High );
		for( size_t i=0; i<Pixels.size(); i++ )
			Pixels[i] = (Uint32)Alpha[i] << 24 | 0xFFFFFF;
		Letter.Texture = SDL_CreateTexture( Renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, Wide, High );
		if( Letter.Texture )
		{
			SDL_UpdateTexture( Letter.Texture, nullptr, Pixels.data(), Wide * 4 );
			SDL_SetTextureBlendMode( Letter.Texture, SDL_BLENDMODE_BLEND );
		}
		return Letter;
	}

	void Print( const std::string& Text, float X, float Y, float Scale, SDL_FColor Color )
	{
		SDL_FRect Place = { 0, 0, Width, Height };
		SDL_GetRenderLogicalPresentationRect( Renderer, &Place );
		const float Pixels = Place.w / Width;
		if( Pixels <= 0 )
			return;
		if( Pixels != LettersFor )
		{
			ClearLetters();
			LettersFor = Pixels;
		}
		const int Capital = (std::max)( (int)std::lround( CapitalHeight * Scale * Pixels ), 1 );
		// The window may stand on a part of a pixel in the logical size, the letters must not.
		const float Row = std::round( Place.y + (Y + TextLine * Scale) * Pixels ) - Place.y;
		for( int Character : GetLetters( Text ) )
		{
			const int Quarter = (int)std::floor( (Place.x + X * Pixels) * 4 + 0.5f );
			const FLetter& Letter = GetLetter( Character, Capital, Quarter & 3 );
			if( Letter.Texture )
			{
				SDL_SetTextureColorModFloat( Letter.Texture, Color.r, Color.g, Color.b );
				const SDL_FRect To = { ((Quarter >> 2) + Letter.Left - Place.x) / Pixels, (Row + Letter.Top) / Pixels, Letter.Texture->w / Pixels, Letter.Texture->h / Pixels };
				SDL_RenderTexture( Renderer, Letter.Texture, nullptr, &To );
			}
			float Advance;
			GetOutline( Character, Advance );
			X += Advance * Scale;
		}
	}

	// Paths can be longer than a line, so words break as well.
	std::vector<std::string> Wrap( const std::string& Text, float Scale, float Limit )
	{
		std::vector<std::string> Lines( 1 );
		size_t Space = std::string::npos;
		for( int Code : GetLetters( Text ) )
		{
			char Bytes[5] = {};
			SDL_UCS4ToUTF8( Code, Bytes );
			const std::string Letter = Bytes;
			if( GetTextWidth( Lines.back() + Letter, Scale ) > Limit )
			{
				std::string Rest;
				if( Space != std::string::npos )
				{
					Rest = Lines.back().substr( Space + 1 );
					Lines.back().resize( Space );
				}
				Lines.push_back( Rest );
				Space = std::string::npos;
			}
			if( Code == ' ' )
				Space = Lines.back().size();
			Lines.back() += Letter;
		}
		return Lines;
	}

	SDL_Window*					Window = nullptr;
	SDL_Renderer*				Renderer = nullptr;
	FTrueTypeFont				Font, Cyrillic;
	std::map<int,std::pair<FOutline,float>>	Outlines;		// By GetKey, with the advance, for capitals of the height 1.
	std::map<Sint64,FLetter>	Letters;
	float						LettersFor = 0;		// Pixels of the screen for one of the logical size.
	SDL_Texture*				Logo = nullptr;
	std::vector<SDL_Gamepad*>	Gamepads;
	SDL_Gamepad*				UsedPad = nullptr;		// Unless the keys or the mouse were used after it.
	int							Stick[2] = {};
	SDL_Keycode					HeldKey = SDLK_UNKNOWN;	// What the button or the stick stands for that is held.
	Uint64						NextRepeat = 0;
	int							First = 0;
	bool						InCorner = false, ListOpen = false;		// At the language, with the keys or the mouse.
	int							ListSelected = 0;						// -1 with the mouse next to the list.
	bool						DialogOpen = false;
	Uint32						ChosenEvent;
};

/*-----------------------------------------------------------------------------
	Content.
-----------------------------------------------------------------------------*/

struct FInstallThread
{
	std::string				Root, Source, Error;
	FInstallProgress		Progress;
	std::atomic<bool>		Finished{false};
	bool					Good = false;
	FAssetInstall			Install;
	// Valid as soon as Ready is set.
	std::atomic<bool>		Ready{false};

	FInstallThread( const std::string& InRoot, const std::string& InSource ) : Root( InRoot ), Source( InSource ), Install( InRoot ) {}

	void Run()
	{
		std::unique_ptr<FAssetSource> Files = OpenAssetSource( Source, Error );
		if( Files && Install.Prepare( *Files, Error ) )
		{
			Ready = true;
			Good = Install.Run( *Files, Progress, Error );
		}
		Finished = true;
	}

	std::string Describe() const
	{
		if( !Ready || Progress.File < 0 )
			return "";
		return Tr( "%s of %s MB   %s", { std::to_string( Progress.Done / 1000000 ), std::to_string( Progress.Total / 1000000 ), Install.GetFiles()[Progress.File].Path } );
	}

	float GetPart() const
	{
		return Progress.Total ? (float)((double)Progress.Done / Progress.Total) : 0.f;
	}
};

static bool SetupInTerminal( const std::string& Root, const std::string& Source )
{
	if( Source.empty() )
	{
		fprintf( stderr, "The content of the original game is missing. Start with -install=PATH, an image of the Xbox disc (.xiso, .iso), or a folder or a zip archive that has it.\n" );
		return false;
	}
	FInstallThread Work( Root, Source );
	printf( "Installing the game content from %s\n", Source.c_str() );
	fflush( stdout );
	Work.Run();
	if( Work.Good )
	{
		// The game starts without them, only what they are for does not.
		if( !Work.Install.GetSkipped().empty() )
			fprintf( stderr, "Not everything fits, %s\n", Work.Install.DescribeSkipped().c_str() );
		printf( "Installed.\n" ), fflush( stdout );
	}
	else
		fprintf( stderr, "%s\n", Work.Error.c_str() );
	return Work.Good;
}

// Where a player may have the game: an empty path stands for the list of them.
static std::vector<std::string> GetPlaces()
{
	std::vector<std::string> Places;
	for( SDL_Folder Folder : { SDL_FOLDER_HOME, SDL_FOLDER_DOWNLOADS } )
		if( const char* Path = SDL_GetUserFolder( Folder ) )
			Places.push_back( Path );
#ifdef _WIN32
	for( int Drive = 0; Drive < 26; Drive++ )
		if( GetLogicalDrives() & 1u << Drive )
			Places.push_back( std::string( 1, (char)('A' + Drive) ) + ":\\" );
#else
	if( const char* User = SDL_getenv( "USER" ) )
		for( const char* Path : { "/run/media/", "/media/" } )
			if( SDL_GetPathInfo( (std::string( Path ) + User + "/").c_str(), nullptr ) )
				Places.push_back( std::string( Path ) + User + "/" );
	Places.push_back( "/" );
#endif
	return Places;
}

// The folder above one that ends with a slash, empty above the topmost.
static std::string GetParent( const std::string& Path )
{
	const size_t Slash = Path.size() > 1 ? Path.find_last_of( "/\\", Path.size() - 2 ) : std::string::npos;
	return Slash == std::string::npos ? "" : Path.substr( 0, Slash + 1 );
}

// Chooses the source inside of the window, as no gamepad works in the dialog of the system. False if the window was closed.
static bool Browse( FSetupWindow& Window, bool WantsFolder )
{
	const int Before = Window.Selected;
	static std::string Path = SDL_GetUserFolder( SDL_FOLDER_HOME ) ? SDL_GetUserFolder( SDL_FOLDER_HOME ) : "";
	std::string From;		// The folder that was left upwards.
	EAction Action = ACTION_None;
	Window.HasLanguages = false;
	Window.BackText = "BACK";
	for( bool Done = false; !Done; )
	{
		struct FFound { std::vector<std::string> Folders, Files; } Found;
		if( Path.empty() )
			Found.Folders = GetPlaces();
		else
			SDL_EnumerateDirectory( Path.c_str(), []( void* User, const char* Folder, const char* Name )
			{
				SDL_PathInfo Info;
				if( Name[0] == '.' || !SDL_GetPathInfo( (std::string( Folder ) + Name).c_str(), &Info ) )
					return SDL_ENUM_CONTINUE;
				const char* const Extension = SDL_strrchr( Name, '.' );
				if( Info.type == SDL_PATHTYPE_DIRECTORY )
					static_cast<FFound*>( User )->Folders.push_back( Name );
				else if( Extension && (!SDL_strcasecmp( Extension, ".xiso" ) || !SDL_strcasecmp( Extension, ".iso" ) || !SDL_strcasecmp( Extension, ".zip" )) )
					static_cast<FFound*>( User )->Files.push_back( Name );
				return SDL_ENUM_CONTINUE;
			}, &Found );
		const auto Less = []( const std::string& A, const std::string& B ) { return SDL_strcasecmp( A.c_str(), B.c_str() ) < 0; };
		if( !Path.empty() )
			std::sort( Found.Folders.begin(), Found.Folders.end(), Less );
		std::sort( Found.Files.begin(), Found.Files.end(), Less );

		std::vector<FRow> Rows;
		const bool CanTake = WantsFolder && !Path.empty();
		if( CanTake )
			Rows.push_back( { Tr( "THIS FOLDER" ), "", Tr( "A FOLDER WITH SYSTEM AND THE REST OF THE GAME" ) } );
		Window.Selected = 0;
		for( const std::string& Name : Found.Folders )
		{
			if( Name == From )
				Window.Selected = (int)Rows.size();
			Rows.push_back( { Name, "", Name } );
		}
		if( !WantsFolder )
			for( const std::string& Name : Found.Files )
				Rows.push_back( { Name, "", Tr( "AN IMAGE OF THE XBOX DISC (.XISO, .ISO) OR A .ZIP WITH THE FILES OF THE GAME" ) } );
		if( Rows.empty() )
			Rows.push_back( { Tr( "NOTHING IS HERE" ), "", "", false } );

		do
		{
			Action = Window.Update( Rows );
			Window.Draw( Tr( WantsFolder ? "CHOOSE FOLDER" : "CHOOSE FILE" ), { Path }, Rows );
		}
		while( Window.Chosen.empty() && Action != ACTION_Select && Action != ACTION_Back && Action != ACTION_Close );

		const int Folder = Window.Selected - CanTake;
		if( !Window.Chosen.empty() || Action == ACTION_Close || (Action == ACTION_Back && Path.empty()) )
			Done = true;
		else if( Action == ACTION_Back )
		{
			const std::string Parent = GetParent( Path );
			From = Parent.empty() ? Path : Path.substr( Parent.size(), Path.size() - Parent.size() - 1 );
			Path = Parent;
		}
		else if( Folder < 0 )
			Window.Chosen = Path, Done = true;
		else if( Folder < (int)Found.Folders.size() )
		{
			From.clear();
			Path += Found.Folders[Folder];
			if( Path.back() != '/' && Path.back() != '\\' )
				Path += '/';
		}
		else
			Window.Chosen = Path + Rows[Window.Selected].Label, Done = true;
	}
	Window.Selected = Before;
	return Action != ACTION_Close;
}

bool SetupAssets( const std::string& Root, const std::string& InSource, bool Interactive )
{
	FSetupWindow Window;
	if( !Interactive || !Window.Open() )
		return SetupInTerminal( Root, InSource );

	std::string Error;
	Window.Chosen = InSource;
	for( ;; )
	{
		// Asks for a place.
		const bool Interrupted = FAssetInstall( Root ).IsInterrupted();
		while( Window.Chosen.empty() )
		{
			enum { ROW_File, ROW_Folder, ROW_Editor, ROW_Quit };
			const std::vector<FRow> Choices =
			{
				{ Tr( "CHOOSE FILE" ), "", Tr( "AN IMAGE OF THE XBOX DISC (.XISO, .ISO) OR A .ZIP WITH THE FILES OF THE GAME" ) },
				{ Tr( "CHOOSE FOLDER" ), "", Tr( "A FOLDER WITH SYSTEM AND THE REST OF THE GAME" ) },
				{ Tr( "EDITOR" ), "", Tr( "NEEDS THE CONTENT OF THE GAME" ), false },
				{ Tr( "QUIT" ), "", Tr( "THE GAME ASKS AGAIN AT THE NEXT START" ) },
			};
			Window.HasLanguages = true;
			Window.BackText = "QUIT";
			const EAction Action = Window.Update( Choices );
			if( Action == ACTION_Close || Action == ACTION_Back || (Action == ACTION_Select && Window.Selected == ROW_Quit) )
				return false;
			if( Action == ACTION_Select && !Window.UsesGamepad() )
				Window.Choose( Window.Selected == ROW_Folder );
			else if( Action == ACTION_Select || Window.DialogFailed )
			{
				Window.DialogFailed = false;
				if( !Browse( Window, Window.Selected == ROW_Folder ) )
					return false;
				continue;
			}
			std::vector<std::string> Text = { Interrupted ? Tr( "The installation of the game content was not finished. Choose the same place to go on." )
				: Tr( "The content of the original game is not installed yet: maps, textures, sounds, movies." ),
				Tr( "Choose where it is, or drop it on this window. It will be copied into the folder of the game." ) };
			if( !Error.empty() )
				Text = { Error };
			Window.Draw( Error.empty() ? Tr( "GAME CONTENT" ) : Tr( "THIS DID NOT WORK" ), Text, Choices );
		}

		// Copies.
		FInstallThread Work( Root, Window.Chosen );
		SDL_Thread* Thread = SDL_CreateThread( []( void* User ) { static_cast<FInstallThread*>( User )->Run(); return 0; }, "Install", &Work );
		if( !Thread )
			Work.Run();
		Window.Selected = 0;
		Window.HasLanguages = false;
		Window.BackText = "CANCEL";
		bool Closed = false;
		const std::vector<FRow> Stop = { { Tr( "CANCEL" ), "", Tr( "WHAT IS COPIED SO FAR STAYS FOR THE NEXT TIME" ) } };
		while( !Work.Finished )
		{
			const EAction Action = Window.Update( Stop );
			if( Action == ACTION_Close )
				Closed = true;
			if( Action == ACTION_Close || Action == ACTION_Back || Action == ACTION_Select )
				Work.Progress.Cancel = true;
			Window.Draw( Tr( "INSTALLING" ), { Tr( "From %s", { Work.Source } ), Work.Ready ? Work.Describe() : Tr( "Looking for the files" ) }, Stop, Work.GetPart() );
		}
		SDL_WaitThread( Thread, nullptr );
		if( Work.Good && (Closed || Work.Install.GetSkipped().empty()) )
			return !Closed;
		if( Work.Good )
		{
			const std::vector<FRow> Go = { { Tr( "CONTINUE" ), "", Tr( "THE GAME WORKS WITHOUT THESE FILES, ONLY WHAT THEY ARE FOR IS MISSING" ) }, { Tr( "QUIT" ), "", Tr( "THE GAME IS INSTALLED, IT STARTS THE NEXT TIME" ) } };
			Window.Selected = 0;
			Window.BackText = "QUIT";
			for( ;; )
			{
				const EAction Action = Window.Update( Go );
				if( Action == ACTION_Select || Action == ACTION_Close || Action == ACTION_Back )
					return Action == ACTION_Select && Window.Selected == 0;
				Window.Draw( Tr( "INSTALLED, BUT NOT COMPLETE" ), { Tr( "This source has not all of the game, or has another edition of it." ), Work.Install.DescribeSkipped() }, Go );
			}
		}
		if( Closed )
			return false;
		Error = Work.Error;
		Window.Chosen.clear();
	}
}

/*-----------------------------------------------------------------------------
	Start.
-----------------------------------------------------------------------------*/

std::vector<FSetupRenderer> GetSetupRenderers()
{
	static const struct { const char *Module, *Class, *Library, *Title; } Known[] =
	{
#define RENDERER( Module, Class, Library, Title ) { Module, Class, Library, Title },
		FOR_EACH_RENDERER( RENDERER )
#undef RENDERER
	};
#ifdef _WIN32
	const std::string Extension = ".dll";
#else
	const std::string Extension = ".so";
#endif
	std::vector<FSetupRenderer> Renderers;
	for( const auto& Renderer : Known )
	{
		SDL_SharedObject* Library = SDL_GetPathInfo( (Renderer.Module + Extension).c_str(), nullptr ) ? SDL_LoadObject( Renderer.Library ) : nullptr;
		if( Library )
			Renderers.push_back( { Renderer.Class, Renderer.Title } );
		SDL_UnloadObject( Library );
	}
	return Renderers;
}

std::string FindEditor()
{
#ifdef _WIN32
	// The old editor stands in until ours is there. Its settings are only made together with it.
	if( SDL_GetPathInfo( "AvarisEditor.exe", nullptr ) )
		return "AvarisEditor.exe";
	return SDL_GetPathInfo( "UnrealEd.exe", nullptr ) && SDL_GetPathInfo( "Editor.ini", nullptr ) ? "UnrealEd.exe" : "";
#else
	return access( "./AvarisEditor", X_OK ) == 0 ? "./AvarisEditor" : "";
#endif
}

bool StartEditor()
{
	const std::string Program = FindEditor();
	const char* const Own[] = { Program.c_str(), nullptr };
	const char* const Old[] = { Program.c_str(), "-INI=Editor.ini", "-USERINI=User.ini", "-nohomedir", nullptr };
	const SDL_PropertiesID Options = SDL_CreateProperties();
	SDL_SetPointerProperty( Options, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void*)(Program == "UnrealEd.exe" ? Old : Own) );
	SDL_SetBooleanProperty( Options, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true );
	SDL_Process* Process = Program.empty() ? nullptr : SDL_CreateProcessWithProperties( Options );
	SDL_DestroyProperties( Options );
	if( !Process )
		SDL_ShowSimpleMessageBox( SDL_MESSAGEBOX_ERROR, "Unreal Championship 2", Tr( "Cannot start the editor. %s", { SDL_GetError() } ).c_str(), nullptr );
	SDL_DestroyProcess( Process );
	return Process != nullptr;
}

ESetupChoice SetupStart( const std::vector<FSetupRenderer>& Renderers, std::string& Class, bool Crashed, const volatile int& Stop )
{
	FSetupWindow Window;
	Crashed = Crashed && !Renderers.empty();
	if( !Window.Open() )
		return SETUP_Play;
	int Current = 0;
	for( size_t Index = 0; Index < Renderers.size(); Index++ )
		if( Renderers[Index].Class == Class )
			Current = (int)Index;
	const bool HasEditor = !FindEditor().empty();
	Window.HasLanguages = true;
	for( ;; )
	{
		std::vector<FRow> Rows = { { Tr( "PLAY" ), "", Tr( "START THE GAME" ) } };
		if( Crashed )
			Rows.push_back( { Tr( "RENDERER" ), Renderers[Current].Title, Tr( "ANOTHER ONE MAY WORK BETTER ON THIS SYSTEM" ) } );
		Rows.push_back( { Tr( "EDITOR" ), "", Tr( HasEditor ? "MAKE MAPS AND MODS" : "THIS VERSION OF THE GAME COMES WITHOUT THE EDITOR" ), HasEditor } );
		Rows.push_back( { Tr( "QUIT" ), "", "" } );

		const EAction Action = Window.Update( Rows );
		const std::string Row = Rows[Window.Selected].Label;
		if( Stop || Action == ACTION_Close || Action == ACTION_Back || (Action == ACTION_Select && Row == Tr( "QUIT" )) )
			return SETUP_Quit;
		if( Action == ACTION_Select && Row == Tr( "EDITOR" ) )
			return SETUP_Editor;
		if( Action == ACTION_Select && Row == Tr( "PLAY" ) )
		{
			if( Crashed )
				Class = Renderers[Current].Class;
			return SETUP_Play;
		}
		if( Row == Tr( "RENDERER" ) && Action != ACTION_None )
			Current = (Current + (Action == ACTION_Left ? (int)Renderers.size() - 1 : 1)) % (int)Renderers.size();
		if( Crashed )
			Window.Draw( Tr( "THE GAME DID NOT CLOSE PROPERLY" ), { Tr( "This happened more than once in a row. If it crashes at the start, try another renderer." ) }, Rows );
		else
			Window.Draw( "UNREAL CHAMPIONSHIP 2", {}, Rows );
	}
}

/*-----------------------------------------------------------------------------
	Crashes.
-----------------------------------------------------------------------------*/

static const char* const CounterFile = "Running.ini";

// The lock ends with the process, however that ends.
#ifdef _WIN32

FCrashCounter::FCrashCounter()
{
	File = CreateFileA( CounterFile, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_DELETE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
	const bool Existed = GetLastError() == ERROR_ALREADY_EXISTS;
	char Text[16] = {};
	DWORD Count = 0;
	if( File != INVALID_HANDLE_VALUE && Existed && ReadFile( File, Text, sizeof(Text) - 1, &Count, NULL ) )
		Crashes = Text[0] ? SDL_max( atoi( Text ), 0 ) : 1;
	Write( Crashes );
}

FCrashCounter::~FCrashCounter()
{
	if( File != INVALID_HANDLE_VALUE )
		CloseHandle( File );
}

void FCrashCounter::Write( int Number )
{
	if( File == INVALID_HANDLE_VALUE )
		return;
	const std::string Text = std::to_string( Number );
	DWORD Count;
	SetFilePointer( File, 0, NULL, FILE_BEGIN );
	WriteFile( File, Text.c_str(), (DWORD)Text.size(), &Count, NULL );
	SetEndOfFile( File );
}

void FCrashCounter::Finish()
{
	if( File == INVALID_HANDLE_VALUE )
		return;
	CloseHandle( File );
	File = INVALID_HANDLE_VALUE;
	DeleteFileA( CounterFile );
}

#else

FCrashCounter::FCrashCounter()
{
	const bool Existed = access( CounterFile, F_OK ) == 0;
	File = open( CounterFile, O_RDWR | O_CREAT | O_CLOEXEC, 0666 );
	if( File >= 0 && flock( File, LOCK_EX | LOCK_NB ) != 0 )
	{
		close( File );
		File = -1;
	}
	char Text[16] = {};
	if( File >= 0 && Existed && read( File, Text, sizeof(Text) - 1 ) >= 0 )
		Crashes = Text[0] ? SDL_max( atoi( Text ), 0 ) : 1;
	Write( Crashes );
}

FCrashCounter::~FCrashCounter()
{
	if( File >= 0 )
		close( File );
}

void FCrashCounter::Write( int Number )
{
	const std::string Text = std::to_string( Number );
	if( File >= 0 && ftruncate( File, 0 ) == 0 )
		pwrite( File, Text.c_str(), Text.size(), 0 );
}

void FCrashCounter::Finish()
{
	if( File < 0 )
		return;
	unlink( CounterFile );
	close( File );
	File = -1;
}

#endif
