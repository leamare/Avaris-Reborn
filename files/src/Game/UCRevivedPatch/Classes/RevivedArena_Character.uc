//==============================================================================
// The choice of a fighter with all of them at once: those of the disc, their
// other selves, which took a press of X before, and the eight that only bots could
// be. Up to four players choose at the same time, each with a marker of their own.
//==============================================================================
class RevivedArena_Character extends UC2Arena_PageBase;

const PLAYER_COUNT = 4;
const CELL_COUNT = 33;
const LAST_SHOWN_ROW = 6;
const COLUMN_COUNT = 5;

struct HoneyCell
{
	var byte Character;
	var bool bVariant;
};

struct PlayerChoice
{
	var int					Cell;			// -1 before the player's profile was read.
	var float				Height;			// Of the row that left and right follow.
	var bool				bHandicap, bReady, bWarned;
	var float				MarkerX, MarkerY;
	var bool				bMarkerPlaced;
	var float				PictureTime;	// Since the picture has changed.
	var Material			Picture;
	var name				LastCue;
};

struct PlayerPlace
{
	var float X, Y, TextX, TextWidth;
};

// The first CELL_COUNT are laid out by Rows, any further ones continue the columns downwards.
var() array<HoneyCell>	Cells;
var() int				Rows[COLUMN_COUNT];
var() float				GridLeft, GridTop, GridDX, GridDY, CellSize, FocusSize;
var() Material			Markers[PLAYER_COUNT];
var() color				HandicapColors[PLAYER_COUNT];
var() PlayerPlace		FewPlaces[PLAYER_COUNT], ManyPlaces[PLAYER_COUNT];
var() color				FullColor;

var automated RevivedClickArea			img_Area;
var automated CharacterStatsPanel		pnl_Stats;
var automated ControllerButton			btn_Info;
var automated CharacterHandicapPanel	pnl_Handicap[PLAYER_COUNT];

var PlayerChoice		Choices[PLAYER_COUNT];
var array<byte>			Available;		// 1 for those that can be chosen.
var int					ScrollRow;		// The first row that is shown.
var array<Material>		RandomPictures;
var Material			NoPicture;
var GUIStyles			NameStyle, TextStyle;

var string				MutatorString;
var bool				bFriendJoin, bClosing;
var float				Clock, CloseClock, LastX, LastY;

const PICTURE_WIDTH = 182.0;
const PICTURE_HEIGHT = 350.0;
const SMALL_SCALE = 0.457;
const CELL_DELAY = 0.033;

// =====================================================================================================================
//  The cells
// =====================================================================================================================

final function GetCellPlace( int Cell, out float X, out float Y )
{
	local int Column, Row;

	if ( Cell >= CELL_COUNT )
	{
		Column = (Cell - CELL_COUNT) % COLUMN_COUNT;
		Row = Rows[Column] + (Cell - CELL_COUNT) / COLUMN_COUNT;
	}
	else
	{
		Row = Cell;
		while ( Column < COLUMN_COUNT - 1 && Row >= Rows[Column] )
			Row -= Rows[Column++];
	}
	X = GridLeft + Column * GridDX;
	Y = GridTop + (Row + 0.5 * (Column % 2)) * GridDY;
}

final function bool IsShown( int Cell )
{
	local float X, Y;

	GetCellPlace(Cell, X, Y);
	Y -= ScrollRow * GridDY;
	return Y > GridTop - 1.0 && Y < GridTop + LAST_SHOWN_ROW * GridDY + 1.0;
}

// Scrolls as little as it takes.
final function ShowCell( int Cell )
{
	local float X, Y, Row;

	GetCellPlace(Cell, X, Y);
	Row = (Y - GridTop) / GridDY;
	if ( Row - ScrollRow > LAST_SHOWN_ROW + 0.25 )
		ScrollRow = int(Row - LAST_SHOWN_ROW + 0.75);
	else if ( Row - ScrollRow < -0.25 )
		ScrollRow = int(Row + 0.25);
}

final function int FindCell( int Character, bool bVariant )
{
	local int i;

	for ( i = 0; i < Cells.Length; i++ )
		if ( Cells[i].Character == Character && Cells[i].bVariant == bVariant )
			return i;
	return -1;
}

final function int CellAt( float X, float Y )
{
	local int i;
	local float Left, Top;

	for ( i = 0; i < Cells.Length; i++ )
	{
		if ( !IsShown(i) )
			continue;
		GetCellPlace(i, Left, Top);
		Top -= ScrollRow * GridDY;
		if ( Square(X - Left - CellSize * 0.5) + Square(Y - Top - CellSize * 0.5) < Square(CellSize * 0.45) )
			return i;
	}
	return -1;
}

final function bool IsRandom( int Cell )
{
	return Cells[Cell].Character == RANDOM_IDX;
}

final function UpdateFreeCells()
{
	local int i, Place;
	local string PictureName;
	local Material Picture;

	RandomPictures.Length = 0;
	Available.Length = Cells.Length;
	for ( i = 0; i < Cells.Length; i++ )
	{
		Available[i] = byte(IsRandom(i) || ValidCharacterIndex(Cells[i].Character, Cells[i].bVariant));
		if ( Available[i] != 0 && !IsRandom(i) && Cells[i].Character < CHARACTER_COUNT )
		{
			// A still picture, by a number behind the name if the other one is a movie.
			PictureName = CharInfo.GetCharacterMovieName(Cells[i].Character, Cells[i].bVariant);
			Picture = Texture(DynamicLoadObject(PictureName $ (Cells[i].bVariant ? "" : "02"), class'Texture', true));
			if ( Picture != None )
			{
				Place = Rand(RandomPictures.Length + 1);
				RandomPictures.Insert(Place, 1);
				RandomPictures[Place] = Picture;
			}
		}
	}
}

// =====================================================================================================================
//  The players
// =====================================================================================================================

final function int PlayerCount()
{
	return Min(Controller.GetViewportCount(true), PLAYER_COUNT);
}

final function PlayerPlace GetPlace( int Player )
{
	return PlayerCount() > 2 ? ManyPlaces[Player] : FewPlaces[Player];
}

final function float PictureScale()
{
	return PlayerCount() > 2 ? SMALL_SCALE : 1.0;
}

final function SelectCell( int Player, int Cell, optional bool bKeepHeight )
{
	local float X, Y;

	if ( Cell < 0 || Cell == Choices[Player].Cell )
		return;
	if ( Choices[Player].Cell >= 0 && Controller.bCurMenuInitialized )
		PlayAction(CS_Modify);
	Choices[Player].Cell = Cell;
	ShowCell(Cell);
	if ( !bKeepHeight )
	{
		GetCellPlace(Cell, X, Y);
		Choices[Player].Height = Y;
	}
	UpdatePicture(Player);
	UpdateStats();
}

final function MoveSelection( int Player, int DX, int DY )
{
	local int i, Best, Cell;
	local float X, Y, OldX, OldY, Distance, BestDistance;

	Cell = Choices[Player].Cell;
	if ( Cell < 0 )
		return;
	GetCellPlace(Cell, OldX, OldY);
	Best = -1;
	for ( i = 0; i < Cells.Length; i++ )
	{
		GetCellPlace(i, X, Y);
		if ( DX != 0 )
		{
			// To the next column, and there as near to the row where this way began as possible.
			if ( Abs(X - OldX - DX * GridDX) > 1.0 )
				continue;
			Distance = Abs(Y - Choices[Player].Height);
		}
		else
		{
			if ( Abs(X - OldX) > 1.0 || (Y - OldY) * DY <= 1.0 )
				continue;
			Distance = Abs(Y - OldY);
		}
		if ( Best < 0 || Distance < BestDistance - 1.0 )
		{
			Best = i;
			BestDistance = Distance;
		}
	}
	SelectCell(Player, Best, DX != 0);
}

final function ReadProfile( int Player )
{
	local PlayerProfile Profile;
	local string ClassName;
	local int Cell;

	Profile = GetProfile(Player);
	if ( Profile == None )
		return;
	ClassName = Profile.GetCharacterClass();
	Cell = FindCell(CharInfo.GetCharacterIndex(ClassName), CharInfo.IsVariant(ClassName));
	if ( Cell < 0 )
		Cell = FindCell(ANUBIS_IDX, false);
	SelectCell(Player, Cell);
}

// =====================================================================================================================
//  The picture of a fighter
// =====================================================================================================================

final function bool IsPictureUsed( Material Picture, int ExceptPlayer )
{
	local int i;

	for ( i = 0; i < PLAYER_COUNT; i++ )
		if ( i != ExceptPlayer && Choices[i].Picture == Picture )
			return true;
	return false;
}

final function SetPicture( int Player, Material Picture )
{
	if ( Picture == Choices[Player].Picture )
		return;
	if ( MovieMaterial(Choices[Player].Picture) != None && !IsPictureUsed(Choices[Player].Picture, Player) )
		MovieMaterial(Choices[Player].Picture).Dispose();
	Choices[Player].Picture = Picture;
}

final function UpdatePicture( int Player )
{
	local int Cell;
	local string PictureName;

	Cell = Choices[Player].Cell;
	Choices[Player].PictureTime = 0;
	if ( IsRandom(Cell) )
	{
		SetPicture(Player, None);
		return;
	}
	PictureName = CharInfo.GetCharacterMovieName(Cells[Cell].Character, Cells[Cell].bVariant);
	if ( Available[Cell] == 0 )
		PictureName = ReplaceSubStr(PictureName, "_Char_", "_Locked_");
	SetPicture(Player, Material(DynamicLoadObject(PictureName, class'Material')));
}

final function UpdateStats()
{
	local int Cell;

	Cell = Choices[0].Cell;
	if ( Cell >= 0 && PlayerCount() == 1 )
		pnl_Stats.Update(Cells[Cell].Character, Available[Cell] != 0 && !IsRandom(Cell), Cells[Cell].bVariant);
}

// =====================================================================================================================
//  Drawing
// =====================================================================================================================

final function float Appeared( float Delay, float Time )
{
	if ( bClosing )
		return FClamp(1.0 - CloseClock / 0.12, 0, 1);
	return FClamp((Clock - Delay) / Time, 0, 1);
}

final function DrawImage( Canvas C, Material Picture, float X, float Y, float XL, float YL, optional bool bMirrored )
{
	if ( Picture == None )
		return;
	C.SetPos(X, Y);
	if ( bMirrored )
		C.DrawTile(Picture, XL, YL, Picture.MaterialUSize(), 0, -Picture.MaterialUSize(), Picture.MaterialVSize());
	else
		C.DrawTile(Picture, XL, YL, 0, 0, Picture.MaterialUSize(), Picture.MaterialVSize());
}

final function SetColor( Canvas C, color Color, float Alpha )
{
	Color.A = Color.A * Alpha;
	C.DrawColor = Color;
}

final function DrawCell( Canvas C, int Cell )
{
	local float X, Y, Size;
	local int i, Character, Row, Column;
	local bool bFocused;
	local Material Icon;
	local color Color;

	for ( i = 0; i < PlayerCount(); i++ )
		bFocused = bFocused || (Choices[i].Cell == Cell && Available[Cell] != 0);

	if ( !IsShown(Cell) )
		return;
	GetCellPlace(Cell, X, Y);
	Y -= ScrollRow * GridDY;
	Row = (Y - GridTop) * 2 / GridDY + 0.5;
	Column = (X - GridLeft) / GridDX + 0.5;
	Size = bFocused ? FocusSize : CellSize;
	X -= (Size - CellSize) * 0.5;
	Y -= (Size - CellSize) * 0.5;

	Color = FullColor;
	Character = Cells[Cell].Character;
	if ( Available[Cell] == 0 )
		Icon = Material'T_Portrait.Portrait_Icon_Lock_0';
	else
		Icon = CharInfo.GetCharacterIconAtIndex(Character, bFocused, Cells[Cell].bVariant);
	SetColor(C, Color, Appeared((Row + Column * 0.5) * CELL_DELAY, 0.25));
	DrawImage(C, Icon, X, Y, Size, Size);
}

final function DrawMarker( Canvas C, int Player )
{
	local float X, Y, Size, Part;

	if ( Choices[Player].Cell < 0 || Choices[Player].bHandicap || !IsShown(Choices[Player].Cell) )
		return;
	GetCellPlace(Choices[Player].Cell, X, Y);
	Y -= ScrollRow * GridDY;
	Size = (Available[Choices[Player].Cell] != 0) ? FocusSize : CellSize;
	X += (CellSize - Size * 1.1) * 0.5;
	Y += (CellSize - Size * 1.1) * 0.5;
	if ( !Choices[Player].bMarkerPlaced )
	{
		// It falls down to the first one.
		if ( Clock < 0.35 )
			return;
		Choices[Player].bMarkerPlaced = true;
		Choices[Player].MarkerX = X;
		Choices[Player].MarkerY = -Size;
	}
	Part = FMin(1.0, Controller.RenderDelta * 25);
	Choices[Player].MarkerX += (X - Choices[Player].MarkerX) * Part;
	Choices[Player].MarkerY += (Y - Choices[Player].MarkerY) * Part;
	SetColor(C, FullColor, Appeared(0.35, 0.1));
	DrawImage(C, Markers[Player], Choices[Player].MarkerX, Choices[Player].MarkerY, Size * 1.1, Size * 1.1);
}

// The width of one bar beside the 4:3 canvas in a wider window, in units of the canvas.
final function float GetSideBar()
{
	local string Width, Height;

	if ( !Divide(Controller.GetCurrentRes(), "x", Width, Height) || int(Height) <= 0 )
		return 0;
	return FMax(0, (float(Width) * 480 / int(Height) - 640) * 0.5);
}

final function DrawPicture( Canvas C, int Player, PlayerPlace Place )
{
	local float X, Y, XL, YL, Out, Bar;
	local bool bRight;
	local Material Picture;

	bRight = Player % 2 == 1;
	XL = PICTURE_WIDTH * PictureScale();
	YL = PICTURE_HEIGHT * PictureScale();
	// In from the side and out to it.
	Out = 1.0 - Appeared(0.3, 0.15);
	Bar = GetSideBar();
	X = Place.X + (bRight ? 640 + Bar - Place.X : -Place.X - XL - Bar) * Out;
	Y = Place.Y;

	C.DrawColor = FullColor;
	Choices[Player].PictureTime += Controller.RenderDelta;
	Picture = Choices[Player].Picture;
	if ( Choices[Player].Cell >= 0 && IsRandom(Choices[Player].Cell) && RandomPictures.Length > 0 )
		Picture = RandomPictures[int(Clock * 20) % RandomPictures.Length];
	if ( Choices[Player].PictureTime > 0.2 )
		DrawImage(C, Picture, X, Y, XL, YL, bRight);
	// Like a television that looks for the other channel.
	SetColor(C, FullColor, FClamp(2.0 - Choices[Player].PictureTime * 5, 0, 1));
	if ( C.DrawColor.A > 0 )
		DrawImage(C, NoPicture, X, Y, XL, YL, bRight);
	C.DrawColor = FullColor;
}

final function string GetPlayerText( int Player )
{
	local string Text;

	Text = Caps(class'Localizer'.default.sPlayerTitle) @ (Player + 1);
	if ( Player < PlayerCount() && Choices[Player].bReady )
		Text @= "[" $ Caps(class'Localizer'.default.sReady) $ "]";
	return Text;
}

final function string GetProfileText( int Player )
{
	local PlayerProfile Profile;

	if ( Player < PlayerCount() )
		Profile = GetProfile(Player);
	if ( Profile == None )
		return Caps(class'Localizer'.default.sPressStart);
	if ( Profile.IsTransient() )
		return Caps(class'Localizer'.default.sNoProfile);
	return Profile.GetDisplayName();
}

final function string GetFighterName( int Cell )
{
	if ( IsRandom(Cell) )
		return Caps(class'Localizer'.default.sRandom);
	if ( Available[Cell] == 0 )
		return class'Localizer'.default.sUnknown;
	return CharInfo.GetCharacterName(Cells[Cell].Character, Cells[Cell].bVariant);
}

final function DrawPlayer( Canvas C, int Player )
{
	local PlayerPlace Place;
	local bool bMany, bPresent;
	local eTextAlign Align;
	local float Y;

	bMany = PlayerCount() > 2;
	bPresent = Player < PlayerCount();
	if ( !bPresent && (Player > PlayerCount() || !AllowsControllerJoin()) )
		return;
	Place = GetPlace(Player);
	if ( bPresent )
		DrawPicture(C, Player, Place);
	if ( Appeared(0.5, 0.01) < 1 )
		return;

	if ( bMany )
	{
		// The name beside the picture, the rest below it.
		Align = Player % 2 == 1 ? TXTA_Right : TXTA_Left;
		if ( bPresent && Choices[Player].Cell >= 0 )
			TextStyle.DrawText(C, MSAT_Focused, Place.TextX, Place.Y + 8, Place.TextWidth, 18, Align, GetFighterName(Choices[Player].Cell));
		Place.TextX = Player % 2 == 1 ? 416 : 40;
		Place.TextWidth = 184;
		Y = Place.Y + 129;
	}
	else
	{
		Align = TXTA_Center;
		if ( bPresent && Choices[Player].Cell >= 0 )
			NameStyle.DrawText(C, MSAT_Focused, Place.X + 6, 66, PICTURE_WIDTH, 26, TXTA_Left, GetFighterName(Choices[Player].Cell));
		Y = Place.TextWidth > 190 ? 388 : 366;
	}
	if ( bPresent && Choices[Player].bHandicap && !Choices[Player].bReady )
		return;
	TextStyle.DrawText(C, MSAT_Blurry, Place.TextX, Y, Place.TextWidth, 16, Align, GetPlayerText(Player));
	TextStyle.DrawText(C, MSAT_Blurry, Place.TextX, Y + 15, Place.TextWidth, 16, Align, GetProfileText(Player));
}

// The row that the grid can be scrolled to at most, 0 if all cells fit.
final function int GetLastScroll()
{
	local int i, LastScroll;
	local float X, Y;

	for ( i = 0; i < Cells.Length; i++ )
	{
		GetCellPlace(i, X, Y);
		LastScroll = Max(LastScroll, int((Y - GridTop) / GridDY - LAST_SHOWN_ROW + 0.75));
	}
	return LastScroll;
}

// Arrows above and below the middle column, on the sides where there is more.
final function DrawScrollArrows( Canvas C )
{
	local Texture Arrow;
	local float X, Size;
	local int LastScroll;

	LastScroll = GetLastScroll();
	if ( LastScroll == 0 )
		return;
	Arrow = Texture'T_UI_2.UI_Main_UpArrow';
	Size = 12;
	X = GridLeft + (COLUMN_COUNT / 2) * GridDX + (CellSize - Size) * 0.5;
	SetColor(C, FullColor, Appeared(0.35, 0.1));
	if ( ScrollRow > 0 )
		DrawImage(C, Arrow, X, GridTop - Size, Size, Size);
	if ( ScrollRow < LastScroll )
	{
		C.SetPos(X, GridTop + LAST_SHOWN_ROW * GridDY + CellSize);
		C.DrawTile(Arrow, Size, Size, 0, Arrow.VSize, Arrow.USize, -Arrow.VSize);
	}
}

final function bool DrawPage( Canvas C )
{
	local int i;
	local byte OldStyle;

	Clock += Controller.RenderDelta;
	if ( bClosing )
		CloseClock += Controller.RenderDelta;
	FollowMouse();

	OldStyle = C.Style;
	C.Style = 5;
	for ( i = 0; i < Cells.Length; i++ )
		DrawCell(C, i);
	DrawScrollArrows(C);
	for ( i = PlayerCount() - 1; i >= 0; i-- )
		DrawMarker(C, i);
	for ( i = 0; i < PLAYER_COUNT; i++ )
		DrawPlayer(C, i);
	C.DrawColor = FullColor;
	C.Style = OldStyle;
	return true;
}

// =====================================================================================================================
//  Input
// =====================================================================================================================

// The pointer belongs to the first player.
final function FollowMouse()
{
	if ( Controller.MouseX == LastX && Controller.MouseY == LastY )
		return;
	if ( LastX >= 0 && Controller.ActivePage == Self && !bBlockingAnimation && !Choices[0].bHandicap )
		SelectCell(0, CellAt(Controller.MouseX, Controller.MouseY));
	LastX = Controller.MouseX;
	LastY = Controller.MouseY;
}

final function bool AreaClick( GUIComponent Sender )
{
	local int Cell;

	if ( bBlockingAnimation || Choices[0].bHandicap )
		return true;
	Cell = CellAt(Controller.MouseX, Controller.MouseY);
	if ( Cell >= 0 )
	{
		SelectCell(0, Cell);
		Accept(0);
	}
	return true;
}

final function bool PageXControllerEvent( GUIComponent Sender, byte Id, eXControllerCodes Code )
{
	local int Player, DX, DY;

	if ( Controller.ActivePage == Self && !bBlockingAnimation )
	{
		Player = GetPlayerIndex();
		switch ( Code )
		{
			case XC_Up:		case XC_PadUp:		DY = -1;	break;
			case XC_Down:	case XC_PadDown:	DY = 1;		break;
			case XC_Left:	case XC_PadLeft:	DX = -1;	break;
			case XC_Right:	case XC_PadRight:	DX = 1;		break;
		}
		if ( DX != 0 || DY != 0 )
		{
			if ( Player < 0 || Player >= PlayerCount() )
				return true;
			if ( !Choices[Player].bHandicap )
				MoveSelection(Player, DX, DY);
			else if ( !Choices[Player].bReady && DX != 0 )
				pnl_Handicap[Player].mo_Handicap.InternalOnXControllerEvent(pnl_Handicap[Player].mo_Handicap, Id, Code);
			return true;
		}
	}
	return InternalOnXControllerEvent(Sender, Id, Code);
}

// The wheel scrolls the grid by a row, if it has more rows than are shown.
function bool ScrollWheel( out byte Key, out byte State, float Delta )
{
	local int LastScroll;

	// IK_MouseWheelUp and IK_MouseWheelDown
	if ( State != 1 || (Key != 236 && Key != 237) || bBlockingAnimation )
		return false;
	LastScroll = GetLastScroll();
	if ( LastScroll == 0 )
		return false;
	if ( Key == 236 )
		ScrollRow = Max(ScrollRow - 1, 0);
	else
		ScrollRow = Min(ScrollRow + 1, LastScroll);
	return true;
}

function bool AClicked()
{
	local int Player;

	Player = GetPlayerIndex();
	if ( Player >= 0 && Player < PlayerCount() )
		Accept(Player);
	return true;
}

function bool StartClicked()
{
	return AClicked();
}

final function int PickRandomCell()
{
	local array<int> Found;
	local int i;

	for ( i = 0; i < Cells.Length; i++ )
		if ( Available[i] != 0 && !IsRandom(i) )
			Found[Found.Length] = i;
	return Found[Rand(Found.Length)];
}

final function Accept( int Player )
{
	local int Cell;
	local Name Cue;
	local PlayerController PC;

	if ( Choices[Player].bReady || Choices[Player].Cell < 0 )
		return;
	if ( Choices[Player].bHandicap )
	{
		GetProfile(Player).SetHandicap(pnl_Handicap[Player].GetValue());
		Choices[Player].bReady = true;
		UpdateControls();
		ShowNextMenu();
		return;
	}
	if ( IsRandom(Choices[Player].Cell) )
	{
		SelectCell(Player, PickRandomCell());
		Choices[Player].LastCue = '';
	}
	Cell = Choices[Player].Cell;
	if ( Available[Cell] == 0 )
	{
		PlayAction(CS_Error);
		return;
	}

	SetCharacterIndex(Player, Cells[Cell].Character, Cells[Cell].bVariant);
	NamePlayer(Player);
	bDirty = true;

	PC = PlayerOwner(Player);
	Cue = CharInfo.GetCharacterAnnouncer(Cells[Cell].Character, Cells[Cell].bVariant);
	if ( Cue != 'None' && Cue != '' && Cue != Choices[Player].LastCue )
	{
		Choices[Player].LastCue = Cue;
		if ( PC != None && PC.AlternateAnnouncer != None )
			PC.AlternateAnnouncer.static.GetReplacement(Cue);
		PlaySound(Cue);
	}

	Choices[Player].bHandicap = true;
	if ( AsksForHandicap() )
		pnl_Handicap[Player].SetValue(GetProfile(Player).GetHandicap());
	else
		Choices[Player].bReady = true;
	UpdateControls();
	if ( Choices[Player].bReady )
		ShowNextMenu();
}

// Players without a profile are called like their fighter. The original does not know the added ones and takes Anubis.
final function NamePlayer( int Player )
{
	local PlayerProfile Profile;
	local PlayerController PC;
	local int Character;

	Profile = GetProfile(Player);
	PC = PlayerOwner(Player);
	Character = Cells[Choices[Player].Cell].Character;
	if ( Profile == None || PC == None || !Profile.IsTransient() || !class'RevivedCharacters'.static.IsAdded(Character) )
		return;
	GameStart.SetURLKeyValue(Player, "Name", CharInfo.GetCharacterName(Character));
	PC.SetName(GameStart.GetName(Player, Profile));
}

function bool WhiteClicked()
{
	local int Player, Cell;

	Player = GetPlayerIndex();
	if ( Player < 0 || Choices[Player].Cell < 0 )
		return true;
	Cell = Choices[Player].Cell;
	if ( Available[Cell] == 0 || IsRandom(Cell) )
		PlayAction(CS_Error);
	else
		Controller.OpenMenu("UCMenu.UC2CharacterInfoPage", string(Cells[Cell].Character), string(Cells[Cell].bVariant));
	return true;
}

// One step back for this player. The page closes only if nobody else has decided yet.
function bool BClicked()
{
	local int Player, i;

	Player = GetPlayerIndex();
	if ( Player >= 0 && Choices[Player].bHandicap )
	{
		if ( Choices[Player].bReady && AsksForHandicap() )
			Choices[Player].bReady = false;
		else
			Unlock(Player);
		UpdateControls();
		return true;
	}
	for ( i = 0; i < PlayerCount(); i++ )
		if ( Choices[i].bHandicap )
			return true;

	// The page below is the main menu then, which knows nothing of the game that was to be joined.
	if ( bFriendJoin )
		GameStart.Clear();
	return Super.BClicked();
}

final function Unlock( int Player )
{
	Choices[Player].bHandicap = false;
	Choices[Player].bReady = false;
}

function bool ValidXControl( byte Code )
{
	return EXControllerCodes(Code) == XC_White || Super.ValidXControl(Code);
}

// =====================================================================================================================
//  What comes after the choice
// =====================================================================================================================

final function bool AsksForHandicap()
{
	if ( InXboxLiveArea() )
		return false;
	if ( InSystemLinkArea() && GameStart.HasURLKeyValue(0, "listen") && !CurrentProfile.GetAllowHandicaps() )
		return false;
	if ( !InSystemLinkArea() && PlayerCount() == 1 )
		return false;
	if ( GameStart.HasURLKeyValue(0, "ServerAllowsHandicaps") )
		return bool(GameStart.GetURLKeyValue(0, "ServerAllowsHandicaps"));
	return true;
}

// Mutators that hand out the weapons leave nothing to choose.
final function bool SkipsArmory()
{
	local array<string> Names;
	local array<MutatorRecord> Mutators;
	local int i, j;

	if ( Controller.LastSelectedGameIdx == GAME_NS )
		return true;
	Controller.GetMutatorList(Mutators);
	Names = ParseMutatorString(MutatorString);
	for ( i = 0; i < Names.Length; i++ )
		for ( j = 0; j < Mutators.Length; j++ )
			if ( Names[i] ~= Mutators[j].ClassName && Mutators[j].bAffectsLoadout )
				return true;
	return false;
}

function ShowNextMenu()
{
	local int i;
	local ConfirmLaunchMenu Menu;

	for ( i = 0; i < PlayerCount(); i++ )
		if ( !Choices[i].bReady )
			return;

	if ( !InMenuLevel() )
		Controller.CloseMenu(false, true);
	else if ( SkipsArmory() )
	{
		Menu = LaunchGame();
		if ( Menu != None )
			Menu.Tag = GetPlayerIndex();
	}
	else
		BeginCloseAnimation();
}

// Whoever pressed the button to come back decides again.
final function ComeBack( int Player )
{
	if ( Player >= 0 && Player < PLAYER_COUNT )
	{
		if ( AsksForHandicap() )
			Choices[Player].bReady = false;
		else
			Unlock(Player);
	}
	UpdateControls();
}

function InternalOnReopened( GUIPage ClosedMenu, bool bCancelled )
{
	if ( bCancelled && !ClosedMenu.IsA('UC2OverlayProfile') && !ClosedMenu.IsA('UC2CharacterInfoPage') )
		ComeBack(ClosedMenu.Tag);
	Super.InternalOnReopened(ClosedMenu, bCancelled);
}

function ConfirmLaunchGame( GUIPage ClosingMenu, bool bCancelled )
{
	Super.ConfirmLaunchGame(ClosingMenu, bCancelled);
	if ( bCancelled )
	{
		ComeBack(ClosingMenu.Tag);
		Super.InternalOnReopened(ClosingMenu, bCancelled);
	}
}

function ConfirmBlankProfileReopen( GUIPage Closing, bool bCancelled )
{
	local int Player;

	Super.ConfirmBlankProfileReopen(Closing, bCancelled);
	Player = GetPlayerIndex();
	if ( bCancelled && Player >= 0 && Player < PLAYER_COUNT )
		Choices[Player].bWarned = true;
}

// =====================================================================================================================
//  The state of the page
// =====================================================================================================================

final function UpdateControls()
{
	local int i;
	local bool bMany, bAsks;

	if ( !bVisible )
		return;
	bMany = PlayerCount() > 2;
	bAsks = AsksForHandicap();
	pnl_Stats.SetVisibility(PlayerCount() == 1);
	btn_Info.SetVisibility(!bMany);
	for ( i = 0; i < PLAYER_COUNT; i++ )
	{
		pnl_Handicap[i].WinLeft = i % 2 == 0 ? 44.0 : 413.0;
		pnl_Handicap[i].WinTop = bMany ? ManyPlaces[i].Y + 95 : 338.0;
		pnl_Handicap[i].SetVisibility(i < PlayerCount() && Choices[i].bHandicap && !Choices[i].bReady && bAsks);
	}
}

function SetVisibility( bool bShow )
{
	Super.SetVisibility(bShow);
	UpdateControls();
}

function SetProfileCaption()
{
}

function Refresh( bool bCharacterOnly )
{
	Super.Refresh(bCharacterOnly);
	if ( !bCharacterOnly )
	{
		UpdateFreeCells();
		if ( GetPlayerIndex() >= 0 )
			ReadProfile(GetPlayerIndex());
		UpdateStats();
	}
}

function LoadSettings()
{
	Super.LoadSettings();
	UpdateFreeCells();
	ReadProfile(0);
}

function SaveSettings( optional bool bNoWrite )
{
	local int i;
	local PlayerProfile Profile;

	for ( i = 0; i < PlayerCount(); i++ )
	{
		Profile = GetProfile(i);
		if ( Profile != None && !GameStart.HasURLKeyValue(i, "Name") )
			GameStart.SetURLKeyValue(i, "Name", Profile.GetCharacterName());
	}
	Super.SaveSettings(bNoWrite);
}

// str2 is what is known of the game of a friend that will be joined.
function HandleParameters( string str1, string str2 )
{
	local array<string> Parts;

	MutatorString = str1;
	if ( str2 != "" )
	{
		Split(str2, Parts, "|");
		GameStart.SetURLKeyValue(0, "XboxLiveClient", true);
		GameStart.IP = Parts[0];
		GameStart.Map = Parts[1];
		GameStart.SetURLKeyValue(0, "SessionID", Parts[0]);
		GameStart.SetURLKeyValue(0, "ExchangeKey", Parts[2]);
		GameStart.SetURLKeyValue(0, "HostAddr", Parts[3]);
		GameStart.SetURLKeyValue(0, "WasInvited", int(bool(Parts[4])));
		bFriendJoin = true;
	}
	if ( GameStart.bUsingXboxLive )
	{
		bRequiresLive = true;
		bRequiresNetwork = true;
	}
}

final function ConnectionLost()
{
	if ( bFriendJoin )
		Controller.ReplaceMenu("UCMenu.UC2NetworkMain");
	else
		Controller.RemoveMenu(Self);
}

function NetworkStatusUpdated( bool bNetworkActive )
{
	local GUIPage Below;

	Below = ParentPage;
	if ( !bNetworkActive && bRequiresNetwork )
		ConnectionLost();
	if ( Below != None )
		Below.NetworkStatusUpdated(bNetworkActive);
}

function LoginStateUpdated( UIXInteraction.EOnlineState OnlineState )
{
	local GUIPage Below;

	SetGamerTag();
	Below = ParentPage;
	if ( bRequiresLive && (OnlineState == ONLINE_Failed || OnlineState == ONLINE_None) )
		ConnectionLost();
	if ( Below != None )
		Below.LoginStateUpdated(OnlineState);
}

event EMenuInputMode GetMenuInputMode()
{
	return MIM_Simultaneous;
}

event bool AllowsControllerJoin()
{
	return !InXboxLiveArea();
}

event NotifyAddViewport( Viewport InViewport )
{
	local int Player;

	if ( InViewport == None )
		return;
	Super.NotifyAddViewport(InViewport);
	Player = Controller.FindViewportIndex(InViewport, true);
	if ( Player >= 0 && Player < PLAYER_COUNT )
	{
		if ( !Choices[Player].bWarned )
			ForceProfileLoad(Player);
		UpdateFreeCells();
		if ( Choices[Player].Cell < 0 )
			ReadProfile(Player);
	}
	UpdateControls();
}

event NotifyRemoveViewport( Viewport InViewport )
{
	local int Player, i;

	if ( InViewport == None )
		return;
	Super.NotifyRemoveViewport(InViewport);
	Player = Controller.FindViewportIndex(InViewport, true);
	if ( Player > 0 && Player < PLAYER_COUNT )
	{
		// Those behind move up.
		SetPicture(Player, None);
		for ( i = Player; i < PLAYER_COUNT - 1; i++ )
			Choices[i] = Choices[i + 1];
		Choices[PLAYER_COUNT - 1] = default.Choices[PLAYER_COUNT - 1];
	}
	UpdateControls();
}

event InitComponent( GUIController InController, GUIComponent InOwner )
{
	local int i;

	NoPicture = Material(DynamicLoadObject("T_Portrait.Portrait_Char_Null_LG", class'Material'));
	Super.InitComponent(InController, InOwner);

	// Characters of mods get cells below the others.
	for ( i = class'RevivedCharacters'.const.FIRST_CHARACTER + class'RevivedCharacters'.const.ADDED_COUNT;
		class'RevivedCharacters'.static.IsAdded(i); i++ )
	{
		if ( FindCell(i, false) >= 0 )
			continue;
		Cells.Length = Cells.Length + 1;
		Cells[Cells.Length - 1].Character = i;
	}

	NameStyle = Controller.GetStyle("Sui28pt_C8C8C8FF");
	TextStyle = Controller.GetStyle("Sui18pt_C8C8C8FF");
	btn_Info.Setup(XC_White);
	btn_Info.SetCaption(Caps(class'Localizer'.default.sMoreInfo));
	for ( i = 0; i < PLAYER_COUNT; i++ )
	{
		pnl_Handicap[i].lbl_PlayerNum.Caption = (i + 1) $ "P";
		pnl_Handicap[i].lbl_PlayerNum.ComponentColor = HandicapColors[i];
	}
}

event Free()
{
	local int i;

	for ( i = 0; i < PLAYER_COUNT; i++ )
		SetPicture(i, None);
	RandomPictures.Length = 0;
	NameStyle = None;
	TextStyle = None;
	Super.Free();
}

// =====================================================================================================================
//  Animation
// =====================================================================================================================

final function Appear()
{
	local int i;

	Clock = 0;
	CloseClock = 0;
	bClosing = false;
	for ( i = 0; i < PLAYER_COUNT; i++ )
		Choices[i].bMarkerPlaced = false;
	UpdateControls();
	pnl_Stats.PerformOpenAnimation(pnl_Stats.WinLeft, pnl_Stats.WinTop, 4 * SecondsPerFrame);
}

function BeginOpenAnimation()
{
	Appear();
	Super.BeginOpenAnimation();
}

function BeginReopenAnimation()
{
	Super.BeginReopenAnimation();
	Appear();
}

final function Disappear()
{
	bClosing = true;
	CloseClock = 0;
	pnl_Stats.Hide();
	btn_Info.Hide();
}

function BeginTitleFadeOut()
{
	Super.BeginTitleFadeOut();
	Disappear();
}

function BeginTitleCancelFade()
{
	Super.BeginTitleCancelFade();
	Disappear();
}

function CloseComplete( GUIComponent Sender, EAnimationType Type )
{
	Super.CloseComplete(Sender, Type);
	if ( PlayerCount() > 2 )
		Controller.OpenMenu("UCRevivedPatch.RevivedArena_Armory");
	else
		Controller.OpenMenu(SecondPlayerActive() ? "UCMenu.UC2Arena_DualArmory" : "UCMenu.UC2Arena_Armory");
}

defaultproperties
{
	bPopFocusedControl=false
	bRestorable=false
	bRequiresProfile=true
	OnXControllerEvent=PageXControllerEvent
	OnKeyEvent=ScrollWheel

	TitleText="CHARACTER"
	ExtendedHint="This menu is used to select your warrior for the arena.||By choosing a character, you are selecting all of his or her adrenaline abilities, their melee weapons and pistols.  Press A to select the character and continue to the armory.||To get more detailed information about the abilities of the highlighted character, press c.||You can choose a random character by selecting the ? icon.||To unlock some characters, you will have to beat various challenges in the game.  Highlighting a locked character will tell you how to unlock them.||Up to four players can play on one screen: press Start on another controller to join.||With more than one player, you will also be given a chance to set your Handicap rating.  Higher numbers mean that you will have more health and do more damage, while lower numbers mean you have less health and do less damage.||At any time, you can load or change a profile by pressing Y."

	GridLeft=226
	GridTop=84
	GridDX=35.25
	GridDY=40.7
	CellSize=45
	FocusSize=49
	Rows(0)=7
	Rows(1)=6
	Rows(2)=7
	Rows(3)=6
	Rows(4)=7

	// Humans and their machines.
	Cells(0)=(Character=1)
	Cells(1)=(Character=0)
	Cells(2)=(Character=10)
	Cells(3)=(Character=10,bVariant=true)
	Cells(4)=(Character=4)
	Cells(5)=(Character=4,bVariant=true)
	Cells(6)=(Character=5)
	Cells(7)=(Character=13)
	Cells(8)=(Character=13,bVariant=true)
	Cells(9)=(Character=14)
	Cells(10)=(Character=14,bVariant=true)
	Cells(11)=(Character=11)
	Cells(12)=(Character=11,bVariant=true)
	// The Nakhti with the question mark in between.
	Cells(13)=(Character=9)
	Cells(14)=(Character=9,bVariant=true)
	Cells(15)=(Character=8)
	Cells(16)=(Character=7)
	Cells(17)=(Character=8,bVariant=true)
	Cells(18)=(Character=39)
	Cells(19)=(Character=33)
	Cells(20)=(Character=36)
	Cells(21)=(Character=38)
	Cells(22)=(Character=34)
	Cells(23)=(Character=37)
	// Liandri and Skaarj.
	Cells(24)=(Character=32)
	Cells(25)=(Character=2,bVariant=true)
	Cells(26)=(Character=2)
	Cells(27)=(Character=12)
	Cells(28)=(Character=3)
	Cells(29)=(Character=3,bVariant=true)
	Cells(30)=(Character=6)
	Cells(31)=(Character=6,bVariant=true)
	Cells(32)=(Character=35)

	FullColor=(R=255,G=255,B=255,A=255)
	Markers(0)=Material'T_UI_2.UI_Char_1PSelector'
	Markers(1)=Material'T_UI_2.UI_Char_2PSelector'
	Markers(2)=Texture'UCRevivedGlyphs.HUD_Selector3P'
	Markers(3)=Texture'UCRevivedGlyphs.HUD_Selector4P'
	HandicapColors(0)=(R=255,G=230,B=0,A=220)
	HandicapColors(1)=(R=0,G=230,B=255,A=220)
	HandicapColors(2)=(R=87,G=224,B=74,A=220)
	HandicapColors(3)=(R=255,G=90,B=74,A=220)

	FewPlaces(0)=(X=38,Y=92,TextX=40,TextWidth=182)
	FewPlaces(1)=(X=418,Y=92,TextX=412,TextWidth=188)
	FewPlaces(2)=(TextX=222,TextWidth=194)
	ManyPlaces(0)=(X=38,Y=84,TextX=126,TextWidth=98)
	ManyPlaces(1)=(X=519,Y=84,TextX=416,TextWidth=98)
	ManyPlaces(2)=(X=38,Y=252,TextX=126,TextWidth=98)
	ManyPlaces(3)=(X=519,Y=252,TextX=416,TextWidth=98)

	Choices(0)=(Cell=-1)
	Choices(1)=(Cell=-1)
	Choices(2)=(Cell=-1)
	Choices(3)=(Cell=-1)
	LastX=-1

	Begin Object Class=RevivedClickArea Name=PageArea
		WinLeft=0
		WinTop=60
		WinWidth=640
		WinHeight=368
		BoundingType=SCALE_All
		ScalingType=SCALE_All
		RenderWeight=0.5
		OnDraw=DrawPage
		OnClick=AreaClick
		bNeverFocus=false
	End Object
	img_Area=PageArea

	Begin Object Class=CharacterStatsPanel Name=CharacterStatPanel
		WinWidth=0.301563
		WinHeight=0.490105
		WinLeft=412
		WinTop=129
		bConvertBoundY=false
	End Object
	pnl_Stats=CharacterStatPanel

	Begin Object Class=ControllerButton Name=CharacterInfoButton
		WinWidth=0.198437
		WinHeight=0.050000
		WinLeft=0.640625
		WinTop=0.828750
	End Object
	btn_Info=CharacterInfoButton

	Begin Object Class=CharacterHandicapPanel Name=HandicapOne
		WinWidth=182
		WinHeight=0.135313
		WinLeft=44
		WinTop=338
		bConvertBoundX=false
		bVisible=false
		bNeverFocus=true
		bAcceptsInput=false
		RenderWeight=3.0
	End Object
	pnl_Handicap(0)=HandicapOne

	Begin Object Class=CharacterHandicapPanel Name=HandicapTwo
		WinWidth=182
		WinHeight=0.135313
		WinLeft=413
		WinTop=338
		bConvertBoundX=false
		bVisible=false
		bNeverFocus=true
		bAcceptsInput=false
		bPlayerTwo=true
		RenderWeight=3.0
	End Object
	pnl_Handicap(1)=HandicapTwo

	Begin Object Class=CharacterHandicapPanel Name=HandicapThree
		WinWidth=182
		WinHeight=0.135313
		WinLeft=44
		WinTop=338
		bConvertBoundX=false
		bVisible=false
		bNeverFocus=true
		bAcceptsInput=false
		RenderWeight=3.0
	End Object
	pnl_Handicap(2)=HandicapThree

	Begin Object Class=CharacterHandicapPanel Name=HandicapFour
		WinWidth=182
		WinHeight=0.135313
		WinLeft=413
		WinTop=338
		bConvertBoundX=false
		bVisible=false
		bNeverFocus=true
		bAcceptsInput=false
		bPlayerTwo=true
		RenderWeight=3.0
	End Object
	pnl_Handicap(3)=HandicapFour
}
