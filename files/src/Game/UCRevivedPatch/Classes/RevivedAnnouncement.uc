//==============================================================================
// The announcements at the bottom of the screen: rewards such as KILLING SPREE,
// and news of the match. The game writes rewards almost black on a black bar
// with a glow that is always cyan. Here there is no bar, and each kind of event
// has a color of its own. The native HUD calls Draw instead of the original
// function; the small views of a split screen keep the original.
// The pictures are from src/Game/UCRevivedGlyphs/announcement.py.
//==============================================================================
class RevivedAnnouncement extends Object
	abstract;

const ZAP_TIME		= 0.15;		// A flash runs to the right end ...
const GLOW_TIME		= 0.12;		// ... where the glow grows out of it ...
const TEXT_TIME		= 0.2;		// ... and the text comes in, a little too far ...
const SETTLE_TIME	= 0.1;		// ... and settles.
const OVERSHOOT		= 22.0;
const GLOW_LEFT		= 150.0;	// The glow begins this far before the text.
const GLOW_TOP		= 52.0;
const GLOW_HEIGHT	= 100.0;

var Material	Glow, Wisps;
var Color		Kills[8], Sprees[6];
var Color		RewardColor, ComboColor, BloodColor, NewsColor, KillColor, RedColor, BlueColor;

static final function Color Faded( Color Shade, float Part )
{
	Shade.R = Shade.R * Part;
	Shade.G = Shade.G * Part;
	Shade.B = Shade.B * Part;
	Shade.A = 255;
	return Shade;
}

static final function Color GetEventColor( UCHUD H )
{
	local class<Announcement> Event;
	local string Kind;
	local int i;

	Event = H.AnnClass;
	if ( Event == None )
		return default.NewsColor;
	if ( Event.default.bOverrideHUDColor )
		return Event.default.OverrideColor;

	Kind = string(Event.Name);
	if ( Kind ~= "Ann_MultiKill" )
	{
		for ( i = 0; i < 7 && class'UCMultiKillMessage'.default.KillString[i] != H.AnnText; i++ );
		return default.Kills[i];
	}
	if ( Kind ~= "Ann_KillingSpree" )
	{
		for ( i = 0; i < 5 && class'KillingSpreeMessage'.default.SelfSpreeNote[i] != H.AnnText; i++ );
		return default.Sprees[i];
	}
	if ( Kind ~= "Ann_Combo" )
		return default.ComboColor;
	if ( Left(Kind, 14) ~= "Ann_FirstBlood" )
		return default.BloodColor;
	if ( Kind ~= "Ann_Killed" )
		return default.KillColor;
	if ( Left(Kind, 7) ~= "Ann_Red" )
		return default.RedColor;
	if ( Left(Kind, 8) ~= "Ann_Blue" && !(Kind ~= "Ann_BlueStreak") )
		return default.BlueColor;
	if ( H.bAnnGameCritical )
		return default.NewsColor;
	return default.RewardColor;
}

// Legible on anything: a dark edge at both sides.
static final function DrawAnnText( Canvas C, string Text, float X, float Y, Color Shade, float Part )
{
	local float ClipX;

	// Text that does not fit gets dots at its end, but this one only comes in from the side.
	ClipX = C.ClipX;
	C.ClipX = X + C.SizeX;
	C.Style = 5;
	C.SetDrawColor(0, 0, 0, 170 * Part);
	C.SetPos(X + 1.5, Y + 1.5);
	C.DrawTextClipped(Text);
	C.SetPos(X - 0.75, Y - 0.75);
	C.DrawTextClipped(Text);
	Shade.A = 255 * Part;
	C.DrawColor = Shade;
	C.SetPos(X, Y);
	C.DrawTextClipped(Text);
	C.ClipX = ClipX;
}

static function Draw( Canvas C, UCHUD H )
{
	local float X, Y, XL, YL, Time, Part, Size, Left;
	local Color Shade;

	Part = FClamp(H.AnnDuration, 0, 1);
	Shade = GetEventColor(H);

	if ( H.bAnnGameCritical )
	{
		C.Font = H.StaticGetAvarisFont(H.CriticalAnnounceFontIndex);
		C.TextSize(H.AnnText, XL, YL);
		DrawAnnText(C, H.AnnText, H.CriticalAnnounceX + H.SafeZoneOffsetX - XL, H.CriticalAnnounceY + H.SafeZoneOffsetY, Shade, Part);
		return;
	}

	Time = H.Level.TimeSeconds - H.AnnStartTime;
	C.Font = H.StaticGetAvarisFont(H.AnnounceFontIndex);
	C.TextSize(H.AnnText, XL, YL);
	X = H.AnnPositionX + H.SafeZoneOffsetX - XL;
	Y = H.AnnPositionY + H.SafeZoneOffsetY;

	if ( Time < ZAP_TIME )
	{
		// The glow, flat and long, as a flash.
		C.Style = 6;
		C.DrawColor = Shade;
		C.SetPos(Lerp(Time / ZAP_TIME, -C.SizeX, 0), Y + YL * 0.5 - 12);
		C.DrawTile(default.Glow, C.SizeX, 20, 0, 0, 256, 64);
		return;
	}
	Time -= ZAP_TIME;

	Size = FMin(1, Time / GLOW_TIME);
	Left = FMax(0, X - GLOW_LEFT);
	C.Style = 6;
	C.DrawColor = Faded(Shade, 0.5 * Part);
	C.SetPos(Left, Y + YL * 0.5 - Lerp(Size, 12, GLOW_TOP + YL * 0.25));
	C.DrawTile(default.Glow, C.SizeX - Left, Lerp(Size, 20, GLOW_HEIGHT), 0, 0, 256, 64);
	C.DrawColor = Faded(Shade, Part);
	C.SetPos(Left, Y + YL * 0.5 - Lerp(Size, 12, GLOW_TOP + YL * 0.25));
	C.DrawTile(default.Wisps, C.SizeX - Left, Lerp(Size, 20, GLOW_HEIGHT), 0, 0, 256, 64);

	if ( Time < TEXT_TIME )
		X = Lerp(Time / TEXT_TIME, C.SizeX, X - OVERSHOOT);
	else if ( Time < TEXT_TIME + SETTLE_TIME )
		X -= Lerp((Time - TEXT_TIME) / SETTLE_TIME, OVERSHOOT, 0);
	// Nearly white, with a touch of the color.
	Shade.R = 200 + Shade.R * 0.2;
	Shade.G = 200 + Shade.G * 0.2;
	Shade.B = 200 + Shade.B * 0.2;
	DrawAnnText(C, H.AnnText, X, Y, Shade, Part);
}

// The task of a training map, which the HUD of the game writes too far in on a wide screen.
static function DrawGoal( Canvas C, UCHUD H )
{
	local UCHUD_Training Training;
	local float XL, YL;

	Training = UCHUD_Training(H);
	if ( Training == None || Training.GoalText == "" || Training.bDoNotDrawHUD || H.PlayerOwner.ViewTarget != H.PlayerOwner.Pawn
		|| (H.Level.Pauser != None && !Training.bTutorialPause) )
		return;
	C.Style = 5;
	C.DrawColor = H.cHUDWhite;
	C.Font = H.StaticGetAvarisFont(0);
	C.StrLen(Training.GoalText, XL, YL);
	C.SetPos(592 - XL, 444 - YL);
	C.DrawText(Training.GoalText);
}

defaultproperties
{
	Begin Object Class=TexPanner Name=MovingWisps
		Material=Texture'UCRevivedGlyphs.HUD_AnnounceWisps'
		PanRate=0.35
	End Object
	Begin Object Class=Combiner Name=GlowTimesWisps
		CombineOperation=CO_Multiply
		AlphaOperation=AO_Use_Alpha_From_Material1
		Material1=Texture'UCRevivedGlyphs.HUD_AnnounceGlow'
		Material2=MovingWisps
	End Object
	Begin Object Class=Shader Name=WispyGlow
		Diffuse=GlowTimesWisps
		OutputBlending=OB_Translucent
	End Object
	Glow=Texture'UCRevivedGlyphs.HUD_AnnounceGlow'
	Wisps=WispyGlow

	Kills(0)=(R=255,G=200,B=40,A=255)
	Kills(1)=(R=255,G=160,B=30,A=255)
	Kills(2)=(R=255,G=115,B=20,A=255)
	Kills(3)=(R=255,G=70,B=20,A=255)
	Kills(4)=(R=255,G=35,B=30,A=255)
	Kills(5)=(R=235,G=20,B=80,A=255)
	Kills(6)=(R=220,G=30,B=170,A=255)
	Kills(7)=(R=170,G=60,B=255,A=255)
	Sprees(0)=(R=20,G=230,B=230,A=255)
	Sprees(1)=(R=30,G=180,B=255,A=255)
	Sprees(2)=(R=50,G=120,B=255,A=255)
	Sprees(3)=(R=110,G=90,B=255,A=255)
	Sprees(4)=(R=170,G=70,B=255,A=255)
	Sprees(5)=(R=240,G=60,B=220,A=255)
	RewardColor=(R=60,G=220,B=110,A=255)
	ComboColor=(R=28,G=124,B=196,A=255)
	BloodColor=(R=235,G=20,B=20,A=255)
	NewsColor=(R=0,G=234,B=255,A=255)
	KillColor=(R=255,G=204,B=25,A=255)
	RedColor=(R=255,G=80,B=70,A=255)
	BlueColor=(R=80,G=165,B=255,A=255)
}
