// Starting point: ArenaHUDUT.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// The parts of the head-up display that are drawn by the engine: health and adrenaline, combos, compass, leaderboard.
#include "UCGameplay.h"

IMPLEMENT_CLASS(AUCHUD);

// A color from the list of the display, by its name there.
#define HUD_COLOR(name)	GetColor([]{ static const FName Name(TEXT(#name)); return Name; }())

FColor AUCHUD::GetColor(FName Name)
{
	for (INT Index = 0; Index < Colors.Num(); ++Index)
		if (Colors(Index).ColorName == Name)
			return Colors(Index).ActualColor;
#ifndef FINAL_RELEASE
	debugf(NAME_Warning, TEXT("%s has no color %s"), GetName(), *Name);
#endif
	return FColor(255, 255, 255, 255);
}
SCRIPT_BODY(AUCHUD, GetColor)

UFont* AUCHUD::GetSmallFont()
{
	if (!SmallFont)
		SmallFont = (UFont*)StaticLoadObject(UFont::StaticClass(), NULL, *SmallFontName, NULL, LOAD_NoWarn, NULL);
	return SmallFont;
}

// =====================================================================================================================
//  Pictures
// =====================================================================================================================

// Without a size the whole image is drawn; the size is kept for the next time.
void AUCHUD::DrawPart(UCanvas* Canvas, UMaterial* Image, FIconCoords& Coords, const FIconPosn& Posn)
{
	if (Coords.UL == 0.f && Coords.VL == 0.f)
	{
		Coords.UL = Image->MaterialUSize();
		Coords.VL = Image->MaterialVSize();
	}
	Canvas->Style = Coords.Style == STY_None ? STY_Alpha : Coords.Style;
	if (Coords.Alpha)
		Canvas->Color.A = Coords.Alpha;

	const FLOAT X = Canvas->OrgX + Posn.X + SafeZoneOffsetX, Y = Canvas->OrgY + Posn.Y + SafeZoneOffsetY;
	if (Coords.bDrawStretched)
		Canvas->DrawTileStretchedUV(Image, X, Y, Posn.W, Posn.H, Coords.U, Coords.V, Coords.UL, Coords.VL);
	else
		Canvas->DrawTile(Image, X, Y, Posn.W, Posn.H, Coords.U, Coords.V, Coords.UL, Coords.VL, 0.f, Canvas->Color);
}

void AUCHUD::DrawIcon(UCanvas* Canvas, UMaterial* Image, Script::Optional<FIconCoords> Coords, Script::Optional<FIconPosn> Posn)
{
	if (Canvas && Image)
		DrawPart(Canvas, Image, Coords.Value, Posn.Value);
}
SCRIPT_BODY(AUCHUD, DrawIcon)

// The image has one quarter of a round picture; the other three are its mirror images.
void AUCHUD::DrawMirrored(UCanvas* Canvas, const FIconCoords& Coords, const FIconPosn& Posn)
{
	if (Coords.Alpha)
		Canvas->Color.A = Coords.Alpha;
	for (INT Quarter = 0; Quarter < 4; ++Quarter)
	{
		const FLOAT Right = Quarter & 1, Below = Quarter >> 1;
		Canvas->DrawTile(tHUD,
			Posn.X + SafeZoneOffsetX + Right * 2.f * Posn.W, Posn.Y + SafeZoneOffsetY + Below * 2.f * Posn.H,
			Right ? -Posn.W : Posn.W, Below ? -Posn.H : Posn.H,
			Coords.U, Coords.V, Coords.UL, Coords.VL, 0.f, Canvas->Color);
	}
}

void AUCHUD::DrawCompass(UCanvas* Canvas, AUCPawn* Pawn)
{
	if (!Canvas)
		return;
	const FHudSide Move(Canvas, GetCompassSide());
	Canvas->Color = HUD_COLOR(CompassGradientFill);
	DrawMirrored(Canvas, coord_CompassGradientFill, pos_CompassGradientFill);
	Canvas->Color = HUD_COLOR(CompassRings);
	DrawMirrored(Canvas, coord_CompassBorder, pos_CompassBorder);
	DrawMirrored(Canvas, coord_CompassInnerRing, pos_CompassInnerRing);
	Canvas->Color = cHUDWhite;
	DrawMirrored(Canvas, coord_CompassLatLong, pos_CompassLatLong);
	Canvas->Color = HUD_COLOR(CompassRings);
	DrawMirrored(Canvas, coord_CompassCenterDot, pos_CompassCenterDot);

	// The letters turn against the player.
	const FIconPosn& Letters = pos_CompassCardsRot;
	CompassCardsRot->Rotation.Yaw = PlayerOwner->Rotation.Yaw / 2;
	Canvas->DrawTile(CompassCardsRot, Letters.X + SafeZoneOffsetX, Letters.Y + SafeZoneOffsetY, Letters.W, Letters.H,
		0.f, 0.f, CompassCardsRot->MaterialUSize(), CompassCardsRot->MaterialVSize(), 0.f, cCompassCardsRot);
}
SCRIPT_BODY(AUCHUD, DrawCompass)

// =====================================================================================================================
//  Health
// =====================================================================================================================

namespace
{

// A bar that is filled in part. With a negative width it is filled from the right.
struct FBar
{
	UCanvas*			Canvas;
	UMaterial*			Image;
	const FIconPosn&	Posn;
	const FIconCoords&	Coords;
	FLOAT				X, Y;

	void Fill(FLOAT Part, const FColor& Color, FLOAT ImageRight) const
	{
		const UBOOL bFromRight = Posn.W < 0.f;
		const FLOAT ImageWidth = Coords.UL * Part;
		Canvas->Color = Color;
		Canvas->DrawTile(Image,
			bFromRight ? X + Posn.W * (1.f - Part) : X, Y, Posn.W * Part, Posn.H,
			bFromRight ? ImageRight - ImageWidth : Coords.U, Coords.V, ImageWidth, Coords.VL,
			0.f, Color);
	}

	// Shows how the value has changed: what was lost or gained has another color for a while.
	void Draw(FLOAT Before, FLOAT Now, const FColor& Gained, const FColor& Lost, const FColor& Filled, FLOAT FilledRight) const
	{
		if (Abs(Before - Now) > 0.01f)
			Fill(Max(Before, Now), Now > Before ? Gained : Lost, Coords.U + Coords.UL);
		if (Min(Before, Now) > 0.01f)
			Fill(Min(Before, Now), Filled, FilledRight);
	}
};

} // namespace

void AUCHUD::DrawHealth(UCanvas* Canvas, APawn* Pawn)
{
	Canvas->Color = HUD_COLOR(Symbols);
	DrawPart(Canvas, tHUD, coord_HealthSymbol, pos_HealthSymbol);

	const FLOAT Left = Canvas->OrgX + SafeZoneOffsetX, Top = Canvas->OrgY + SafeZoneOffsetY;
	const FColor Gained = HUD_COLOR(Health_Fill), Lost = HUD_COLOR(Health_Drain);
	FColor Filled = HUD_COLOR(Health_Amt);

	const FLOAT Normal = Pawn->MaxHealthAmount, Above = Pawn->Health - Normal;
	const FBar Bar = { Canvas, tHUD, pos_HealthFill, coord_HealthFill, Left + pos_HealthFill.X, Top + pos_HealthFill.Y };
	const BYTE FullAlpha = Filled.A;
	Filled.A = appTrunc(HealthAlpha);
	Bar.Draw(fLastHealthPercentage, Min(1.f, Pawn->Health / Normal), Gained, Lost, Filled, coord_HealthFill.U + coord_HealthFill.UL);

	if (Above > 0.f || fLastSuperHealthPercentage > 0.f)
	{
		// The mirrored bar of the split screen starts at twice U, as in the original.
		const FBar SuperBar = { Canvas, tHUD, pos_HiHealthFill, coord_HiHealthFill, Left + pos_HiHealthFill.X, Top + pos_HiHealthFill.Y };
		Filled.A = FullAlpha;
		SuperBar.Draw(fLastSuperHealthPercentage, Max(0.f, Above / (Pawn->SuperHealthAmount - Normal)), Gained, Lost, Filled, coord_HiHealthFill.U * 2.f);
	}
}

// The plates behind the numbers first, then their outlines.
void AUCHUD::DrawFrames(UCanvas* Canvas, APawn* Pawn)
{
	const FColor Off = HUD_COLOR(Adren_Disabled);
	for (INT Outline = 0; Outline < 2; ++Outline)
	{
		Canvas->Color = Outline ? HUD_COLOR(Vitals_Line) : HUD_COLOR(Vitals_Back);
		if (Outline)
			DrawPart(Canvas, tHUD, coord_HealthOutline, pos_HealthOutline);
		else
			DrawPart(Canvas, tHUD, coord_HealthBackground, pos_HealthBackground);
		if (!Pawn->bDrawAdrenalineOnHUD)
			continue;

		if (!Pawn->bAdrenalineEnabled)
			Canvas->Color = Off;
		if (Outline)
		{
			DrawPart(Canvas, tHUD, coord_AdrenOutlineLeft, pos_AdrenOutlineLineLeft);
			DrawPart(Canvas, tHUD, coord_AdrenLineRight, pos_AdrenOutlineRight);
			DrawPart(Canvas, tHUD, coord_AdrenTabOutline, pos_AdrenTabOutline);
		}
		else
		{
			DrawPart(Canvas, tHUD, coord_AdrenBackground, pos_AdrenBackgroundLeft);
			DrawPart(Canvas, tHUD, coord_AdrenBackground, pos_AdrenBackgroundRight);
			DrawPart(Canvas, tHUD, coord_AdrenTabBackground, pos_AdrenTabBackground);
		}
	}
}

void AUCHUD::DrawVitals(UCanvas* Canvas, APawn* Pawn)
{
	if (!Canvas || !Pawn)
		return;
	AUCPawn* const Fighter = Cast<AUCPawn>(Pawn);
	{
		const FHudSide Move(Canvas, HUD_Left);
		DrawFrames(Canvas, Pawn);
		DrawHealth(Canvas, Pawn);
		if (Pawn->bDrawAdrenalineOnHUD)
			DrawAdrenaline(Canvas, Pawn);
#ifndef FINAL_RELEASE
		if (bDebugNumbers)
			DrawNumbers(Canvas, Pawn);
#endif
		if (Fighter)
			DrawActiveCombos(Canvas, Fighter);
	}
	DrawComboMenu(Canvas, Fighter);
}
SCRIPT_BODY(AUCHUD, DrawVitals)

void AUCHUD::DrawNumbers(UCanvas* Canvas, APawn* Pawn)
{
	if (!Canvas->Font)
		Canvas->Font = (UFont*)StaticLoadObject(UFont::StaticClass(), NULL, TEXT("T_Fonts2.SuiGeneris_18pt"), NULL, LOAD_NoWarn, NULL);
	if (!Canvas->Font || Canvas->Style == STY_None)
		return;

	FLOAT Width = 0.f, Height = 0.f;
	Canvas->ClippedStrLen(Canvas->Font, 1.f, 1.f, Width, Height, TEXT("Health: ###"));
	Canvas->CurX = 0.f;
	Canvas->CurY = Canvas->SizeY / 3.f;
	Canvas->WrappedPrintf(Canvas->Font, 0, TEXT("Health: %d"), (INT)Pawn->Health);
	Canvas->CurY += Height * 1.1f;
	Canvas->WrappedPrintf(Canvas->Font, 0, TEXT("Adren: %d"), (INT)Pawn->Adrenaline);
	if (Pawn->Weapon)
	{
		Canvas->CurY += Height * 1.1f;
		Canvas->WrappedPrintf(Canvas->Font, 0, TEXT("Ammo: %d"), (INT)Pawn->Weapon->eventGetAmmoAmount());
	}
}

// =====================================================================================================================
//  Adrenaline
// =====================================================================================================================

// Ten blocks in two halves. A block that becomes full flashes. When a half is complete, a wave runs through its blocks,
// and then they pulse until adrenaline is used.
enum { BLOCKS = UCONST_MAX_ADREN_CHUNKS, HALF = BLOCKS / 2 };

static UBOOL EndsHalf(INT Block)
{
	return (Block + 1) % HALF == 0;
}

// How much of a block is filled, if Part of all is.
static FLOAT BlockFill(FLOAT Part, INT Block)
{
	return Clamp<FLOAT>((Part - Block * 0.1f) / 0.1f, 0.f, 1.f);
}

void AUCHUD::SetBlockState(FAdrenalineChunk& Block, BYTE State, FLOAT Duration) const
{
	Block.ChunkState = State;
	Block.StateDuration = Duration;
	Block.NextStateChange = Level->TimeSeconds + Duration;
}

void AUCHUD::SetBlockStates(INT Last, BYTE State, FLOAT Duration, FLOAT DelayPerBlock)
{
	for (INT Index = 0; Index <= Last; ++Index)
		SetBlockState(AdrenalineBlock[Index], State, Duration + DelayPerBlock * Index);
}

// From 0 to 1 while a block is in a state.
FLOAT AUCHUD::GetBlockProgress(const FAdrenalineChunk& Block) const
{
	const FLOAT Length = Max(0.0001f, Block.StateDuration * AdrenCurveMultiplier);
	return Max(0.f, 1.f - (Block.NextStateChange - Level->TimeSeconds) / Length);
}

// Moves a full block through its states and sets its color.
void AUCHUD::StepAdrenalineBlock(INT Index)
{
	FAdrenalineChunk& Block = AdrenalineBlock[Index];
	const FColor Bright = HUD_COLOR(Adren_Bright), Normal = HUD_COLOR(Adren_Normal);
	const FLOAT WaveDelay = AdrenWaveSeconds * AdrenWaveMultiplier;

	if (Block.NextStateChange >= Level->TimeSeconds)
	{
		switch (Block.ChunkState)
		{
			case ADST_Popping:
			case ADST_PulsePopping:
			case ADST_WavePassB:	Block.ChunkColor.Lerp(Bright, GetBlockProgress(Block));					break;
			case ADST_PulseFull:
			case ADST_WavePassC:	Block.ChunkColor.Lerp(Normal, GetBlockProgress(Block));					break;
			case ADST_WavePassA:	Block.ChunkColor.Lerp(HUD_COLOR(Adren_Fill), GetBlockProgress(Block));	break;
			case ADST_Full:
				// Ready for the wave from the next frame on.
				Block.ChunkColor = Normal;
				Block.StateDuration = 0.f;
				Block.NextStateChange = Level->TimeSeconds;
				break;
		}
		return;
	}

	switch (Block.ChunkState)
	{
		case ADST_PartialFill:	SetBlockState(Block, ADST_Filled, AdrenFillPause);				break;
		case ADST_PulseWait:	SetBlockState(Block, ADST_PulsePopping, AdrenPopSeconds);		break;
		case ADST_PulseFull:	SetBlockState(Block, ADST_PulseWait, AdrenPulseCycleSeconds);	break;
		case ADST_WaveWait:		SetBlockState(Block, ADST_WavePassA, AdrenWaveSeconds);			break;
		case ADST_WavePassA:	SetBlockState(Block, ADST_WavePassB, AdrenWaveSeconds);			break;
		case ADST_WavePassB:	SetBlockState(Block, ADST_WavePassC, AdrenWaveSeconds);			break;
		case ADST_Filled:
			SetBlockState(Block, ADST_Popping, AdrenPopSeconds);
			Block.ChunkColor.Lerp(Bright, GetBlockProgress(Block));
			break;
		case ADST_Popping:
			SetBlockState(Block, ADST_Full, AdrenFadeSeconds);
			Block.ChunkColor.Lerp(Normal, 0.5f);
			break;
		case ADST_PulsePopping:
			SetBlockState(Block, ADST_PulseFull, AdrenFadeSeconds);
			Block.ChunkColor.Lerp(Normal, 0.5f);
			break;
		// The last block of a half leads all blocks up to it.
		case ADST_Full:
			if (EndsHalf(Index))
				SetBlockStates(Index, ADST_WaveWait, WaveDelay, WaveDelay);
			break;
		case ADST_WavePassC:
			if (EndsHalf(Index))
				SetBlockStates(Index, ADST_PulseWait, AdrenPulseCycleSeconds + WaveDelay * (BLOCKS - 1 - Index), 0.f);
			break;
	}
}

void AUCHUD::DrawAdrenaline(UCanvas* Canvas, APawn* Pawn)
{
	// The bar follows the real value by a hundredth in each frame.
	const FLOAT Part = Pawn->Adrenaline / Pawn->AdrenalineMax;
	fLastAdrenPercentage = Clamp<FLOAT>(Part, fLastAdrenPercentage - 0.01f, fLastAdrenPercentage + 0.01f);

	Canvas->Color = HUD_COLOR(Symbols);
	DrawPart(Canvas, tHUD, coord_AdrenSymbol, pos_AdrenSymbol);

	for (INT Index = 0; Index < BLOCKS; ++Index)
	{
		FAdrenalineChunk& Block = AdrenalineBlock[Index];
		const FLOAT Fill = BlockFill(fLastAdrenPercentage, Index);
		if (Fill <= 0.f)
		{
			SetBlockState(Block, ADST_None, 0.f);
			continue;
		}
		if (!Pawn->bAdrenalineEnabled)
			Block.ChunkColor = HUD_COLOR(Adren_Disabled);
		else if (Fill < 0.98f || Block.ChunkState == ADST_None)
		{
			SetBlockState(Block, ADST_PartialFill, 0.f);
			Block.ChunkColor = HUD_COLOR(Adren_Fill);
		}
		else
			StepAdrenalineBlock(Index);

		// The blocks overlap by six units.
		const FIconPosn& Half = Index < HALF ? pos_AdrenOutlineLineLeft : pos_AdrenOutlineRight;
		Canvas->DrawTile(tHUD,
			Half.X + 1.f + (Index % HALF) * (pos_AdrenChunk.W - 6.f) + SafeZoneOffsetX, Half.Y + 1.f + SafeZoneOffsetY,
			pos_AdrenChunk.W * Fill, pos_AdrenChunk.H,
			coord_AdrenChunk.U, coord_AdrenChunk.V, coord_AdrenChunk.UL * Fill, coord_AdrenChunk.VL, 0.f, Block.ChunkColor);
	}
}

// Another pawn is on the screen: its blocks are shown as they are, without the flashes of getting there.
void AUCHUD::ResetAdrenaline()
{
	const APawn* const Pawn = PlayerOwner ? Cast<APawn>(PlayerOwner->ViewTarget) : NULL;
	const FLOAT Part = Pawn ? Pawn->Adrenaline / Pawn->AdrenalineMax : 0.f;
	for (INT Index = 0; Index < BLOCKS; ++Index)
	{
		FAdrenalineChunk& Block = AdrenalineBlock[Index];
		const FLOAT Fill = BlockFill(Part, Index);
		if (Fill <= 0.f)
			SetBlockState(Block, ADST_None, 0.f);
		else if (!Pawn->bAdrenalineEnabled)
			Block.ChunkColor = HUD_COLOR(Adren_Disabled);
		else if (Fill < 0.98f)
		{
			SetBlockState(Block, ADST_PartialFill, 0.f);
			Block.ChunkColor = HUD_COLOR(Adren_Fill);
		}
		else
		{
			Block.ChunkColor = HUD_COLOR(Adren_Normal);
			if (EndsHalf(Index))
				SetBlockStates(Index - 1, ADST_PulsePopping, AdrenPopSeconds, 0.f);
			else
				SetBlockState(Block, ADST_Full, 0.f);
		}
	}
}
SCRIPT_BODY(AUCHUD, ResetAdrenaline)

// =====================================================================================================================
//  Combos
// =====================================================================================================================

// The icon on its plate. The plate empties from above as the combo is used up.
void AUCHUD::DrawComboIcon(UCanvas* Canvas, AUCCombo* Look, FLOAT Used, const FIconPosn& Place, FName Line, FName Fill)
{
	const FLOAT Size = UCONST_COMBO_ICON_SIZE;
	const FLOAT X = Canvas->OrgX + Place.X + SafeZoneOffsetX, Y = Canvas->OrgY + Place.Y + SafeZoneOffsetY;
	Canvas->DrawTile(ComboIconBaseMaterial, X, Y + Place.H * Used, Place.W, Place.H * (1.f - Used),
		ComboIconFillIndexX * Size, (ComboIconFillIndexY + Used) * Size, Size, Size * (1.f - Used), Canvas->CurZ, GetColor(Fill).Plane());
	Canvas->DrawTile(ComboIconBaseMaterial, X, Y, Place.W, Place.H,
		ComboIconOutlineIndexX * Size, ComboIconOutlineIndexY * Size, Size, Size, Canvas->CurZ, GetColor(Line).Plane());

	if (Look->IconMaterial)
		Canvas->DrawTile(Look->IconMaterial, X + (Place.W - Size) * 0.5f, Y + (Place.H - Size) * 0.5f, Size, Size,
			Look->IconIndexX * Size, Look->IconIndexY * Size, Size, Size, Canvas->CurZ, cHUDWhite.Plane());
	else
		debugf(NAME_Warning, TEXT("%s has no icon"), Look->GetName());
}

void AUCHUD::DrawActiveCombos(UCanvas* Canvas, AUCPawn* Pawn)
{
	static const FName Combo_Neg(TEXT("Combo_Neg")), Combo_Neg_Fill(TEXT("Combo_Neg_Fill"));
	static const FName Combo(TEXT("Combo")), Combo_Fill(TEXT("Combo_Fill"));

	// Good ones and bad ones each have places of their own.
	INT Shown[2] = { 0, 0 };
	for (AUCCombo* Active = Pawn->CurrentCombo; Active; Active = Active->NextCombo)
	{
		if (Active->bNoDraw)
			continue;
		const UBOOL bBad = Active->bNegativeCombo || bDebugNegComboHUD;
		const TArrayNoInit<FIconPosn>& Places = bBad ? pos_NegCombo : pos_ActiveCombo;
		const INT Place = Shown[bBad ? 1 : 0]++;
		if (Places.IsValidIndex(Place))
		{
			const FLOAT Used = bDebugComboHUD ? 0.f : Min(0.85f, (Active->TotalDuration - Active->Duration) / Active->TotalDuration);
			DrawComboIcon(Canvas, Active, Used, Places(Place), bBad ? Combo_Neg : Combo, bBad ? Combo_Neg_Fill : Combo_Fill);
		}
		Active->eventDrawCombo(Canvas, this);
	}
}

// The button for a combo and, if the player has the screen alone, the name of the combo. The three of a row are for the
// left trigger, the A button and the right trigger.
void AUCHUD::DrawComboButton(UCanvas* Canvas, INT Slot, FLOAT CenterX, FLOAT CenterY, const FString& Title)
{
	enum { LeftTrigger = 8, RightTrigger = 9 };
	const INT Column = Slot % 3;
	const TCHAR* const Button = Column == 0 ? *XboxButtons(LeftTrigger).ButtonCode : Column == 1 ? TEXT("A") : *XboxButtons(RightTrigger).ButtonCode;
	const FIconPosn& Icon = pos_Combo(Slot);

	FLOAT X = CenterX + Icon.X + pos_ComboButtons(Slot).X + SafeZoneOffsetX;
	const FLOAT Overhang = FButtonGlyph::Overhang(ButtonFont, *Button);
	if (Overhang > 0.f)
	{
		// The name of a key is wider than the button: center it in the same place, but beside the icon in the middle.
		const FIconPosn& Middle = pos_Combo(Slot - Column + 1);
		const FLOAT MiddleX = CenterX + Middle.X + SafeZoneOffsetX;
		FLOAT KeyWidth, KeyHeight;
		ButtonFont->GetCharSize(*Button, KeyWidth, KeyHeight);
		X -= Overhang * 0.5f;
		if (Column == 0)
			X = Min(X, MiddleX - KeyWidth);
		else if (Column == 2)
			X = Max(X, MiddleX + Middle.W);
	}

	FLOAT Width = 0.f, Height = 0.f;
	Canvas->Color = cHUDWhite;
	Canvas->CurX = X;
	Canvas->CurY = CenterY + Icon.Y + pos_ComboButtons(Slot).Y + SafeZoneOffsetY;
	Canvas->WrappedPrint((ERenderStyle)Canvas->Style, Width, Height, ButtonFont, 1.f, 1.f, Canvas->bCenter, Button);

	const UClient* const Client = GetLevel() && GetLevel()->Engine ? GetLevel()->Engine->Client : NULL;
	if (Client && Client->Viewports.Num() > 1)
		return;
	UFont* const Font = GetSmallFont();
	if (Column < 2)
		Canvas->WrappedPrint(STY_None, Width, Height, Font, 1.f, 1.f, 0, *Title);
	Canvas->CurX = CenterX + Icon.X + pos_ComboName(Slot).X - (Column == 0 ? Width : Column == 1 ? Width * 0.5f : 0.f);
	Canvas->CurY = CenterY + Icon.Y + pos_ComboName(Slot).Y;
	Canvas->WrappedPrint((ERenderStyle)Canvas->Style, Width, Height, Font, 1.f, 1.f, Canvas->bCenter, *Title);
}

// Two rows of three combos around the crosshair. The first button of a combo chooses the row, the second one the combo.
void AUCHUD::DrawComboMenu(UCanvas* Canvas, AUCPawn* Pawn)
{
	if (!Canvas || !Pawn)
		return;
	static const FName Combo_Inactive(TEXT("Combo_Inactive")), Combo_Inactive_Fill(TEXT("Combo_Inactive_Fill"));
	static const FName Combo(TEXT("Combo")), Combo_Fill(TEXT("Combo_Fill"));

	const AUCPlayerController* const Player = Cast<AUCPlayerController>(PlayerOwner);
	const INT Row = Player ? Player->ComboLevel : 0;
	if (!bDebugComboHUD && (Row == 0 || Pawn->bIsStunned))
		return;

	// The places are a little off the middle themselves.
	const FLOAT CenterX = Canvas->SizeX * 0.5f + 1.f, CenterY = Canvas->SizeY * 0.5f - 4.f;
	for (INT Slot = 0; Slot < UCONST_COMBO_INDEX_AWAKEN; ++Slot)
	{
		UClass* const Class = Pawn->ComboList(Slot);
		AUCCombo* const Look = Class ? Class->GetDefaultObject<AUCCombo>() : NULL;
		if (!Look || Look->bNoDraw)
			continue;

		const INT SlotRow = Slot < 3 ? 1 : 2;
		const UBOOL bForbidden = Pawn->ComboListValid.IsValidIndex(Slot) && !Pawn->ComboListValid(Slot);
		const UBOOL bInactive = !bDebugComboHUD && (Row == 3 - SlotRow || Pawn->Adrenaline < Look->AdrenalineCost || bForbidden);
		FIconPosn Place = pos_Combo(Slot);
		Place.X += CenterX;
		Place.Y += CenterY;
		DrawComboIcon(Canvas, Look, 0.f, Place, bInactive ? Combo_Inactive : Combo, bInactive ? Combo_Inactive_Fill : Combo_Fill);
		if (Row == SlotRow || bDebugComboHUD)
			DrawComboButton(Canvas, Slot, CenterX, CenterY, Look->ExecMessage);
	}
}
SCRIPT_BODY(AUCHUD, DrawComboMenu)

// =====================================================================================================================
//  Leaderboard
// =====================================================================================================================

// The best players of a game without teams, and the player at the end if not among them.
void AUCHUD::DrawFFALeaderboard(UCanvas* Canvas)
{
	if (!Canvas || !PlayerOwner || !ScoreBoard || !PlayerOwner->GameReplicationInfo)
		return;
	const FHudSide Move(Canvas, GetLeaderboardSide());
	const FLOAT TextScale = 0.9f;
	UFont* const Font = GetSmallFont();
	APlayerReplicationInfo* const Own = PlayerOwner->PlayerReplicationInfo;
	const auto& Players = PlayerOwner->GameReplicationInfo->PRIArray;
	const INT Lines = Max(1, Min(Players.Num(), pos_LeaderBoard.Num()));

	// The column of the scores is as wide as the longest number needs.
	INT Widest = 10;
	UBOOL bNegative = 0;
	for (INT Index = 0; Index < Min(Lines, Players.Num()); ++Index)
	{
		const FLOAT Score = Players(Index) ? Players(Index)->Score : 0.f;
		bNegative |= Score < 0.f;
		while (Abs(Score) > Widest)
			Widest *= 10;
	}
	FLOAT ColumnWidth, Height;
	Canvas->ClippedStrLen(Font, TextScale, TextScale, ColumnWidth, Height, *FString::Printf(TEXT(" %i"), bNegative ? -Widest : Widest));

	UBOOL bOwnShown = 0;
	INT Line = 0;
	for (INT Index = 0; Index < Players.Num() && Line < Lines; ++Index)
	{
		APlayerReplicationInfo* Player = Players(Index);
		if (!Player || Player->bDedicatedServerSpectator)
			continue;
		const FIconPosn& Plate = pos_LeaderBoard(Line);
		Canvas->Color = cEnemyColor;
		DrawPart(Canvas, tHUD, coord_LeaderBoardBackground(Line), Plate);
		Canvas->Color = cLeaderColor;
		DrawPart(Canvas, tHUD, coord_LeaderBoardOutline(Line), Plate);

		if (!bOwnShown && Own && Line == Lines - 1)
			Player = Own;
		Canvas->Color = cHUDWhite;
		if (Player == Own)
			bOwnShown = 1;
		else
			Canvas->Color.A = 100;

		const FIconPosn& Text = pos_LeaderBoardName(Line);
		const FLOAT Right = Text.X + SafeZoneOffsetX, Top = Text.Y + SafeZoneOffsetY;
		const FString Score = FString::Printf(TEXT("%i"), (INT)Player->Score);
		FLOAT Width;
		Canvas->ClippedStrLen(Font, TextScale, TextScale, Width, Height, *Score);
		Canvas->CurX = Right - Width;
		Canvas->CurY = Top;
		Canvas->WrappedPrint((ERenderStyle)Canvas->Style, Width, Height, Font, TextScale, TextScale, Canvas->bCenter, *Score);

		// A name that is too long is cut, and made smaller if that is not enough.
		FString Name = Player->PlayerName;
		Canvas->ClippedStrLen(Font, TextScale, TextScale, Width, Height, *Name);
		const FLOAT Room = Plate.W - ColumnWidth - 15.f;
		FLOAT Shrink = 1.f;
		if (Width > Room)
		{
			if (Name.Len() > 10)
			{
				Name = Name.Left(8) + TEXT("...");
				Canvas->ClippedStrLen(Font, TextScale, TextScale, Width, Height, *Name);
			}
			Shrink = Min(1.f, Room / Width);
		}
		Canvas->CurX = Right - ColumnWidth - Width * Shrink;
		Canvas->CurY = Top + Height * (1.f - Shrink) * 0.5f;
		Canvas->WrappedPrint((ERenderStyle)Canvas->Style, Width, Height, Font, TextScale * Shrink, TextScale * Shrink, Canvas->bCenter, *Name);
		++Line;
	}
}
SCRIPT_BODY(AUCHUD, DrawFFALeaderboard)
