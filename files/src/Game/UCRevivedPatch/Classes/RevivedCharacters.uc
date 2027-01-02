//==============================================================================
// The eight fighters that only bots could be. They continue the list of
// CharacterInformation: its functions ask the ones of the same name here for
// every number from FIRST_CHARACTER on. So the parameters have to be the same.
//==============================================================================
class RevivedCharacters extends Object
	dependson(CharacterInformation)
	abstract;

const FIRST_CHARACTER = 32;
const ADDED_COUNT = 8;

struct AddedCharacter
{
	var string	Name, ClassName;
	var int		MaxHealth, Agility;
	var byte	RaceWeapon, MeleeWeapon;
	var byte	Combos[7];
	var string	Icon, Portrait, Hint, Bio;	// Only those of mods name these here.
};

var const AddedCharacter	Characters[ADDED_COUNT];
var localized string		Hints[ADDED_COUNT], Bios[ADDED_COUNT];
var array<AddedCharacter>	All;		// The added ones, then those of mods.

// A mod names a character in its translation file:
// Object=(Class=Class,MetaClass=UCGameplay.UCPawn,Name=Package.Class,
//   Description="Name|Health|Agility|RaceWeapon|MeleeWeapon|seven combos with commas|Icon|Portrait|Hint|Bio")
static final function ReadAll()
{
	local array<string> Classes, Descriptions;
	local AddedCharacter Added;
	local string Rest, Combos;
	local int i, j;

	if ( default.All.Length > 0 )
		return;
	for ( i = 0; i < ADDED_COUNT; i++ )
		default.All[i] = default.Characters[i];
	class'Object'.static.GetRegistryObjects("UCGameplay.UCPawn", Classes, Descriptions);
	for ( i = 0; i < Classes.Length; i++ )
	{
		Rest = Descriptions[i];
		Added.ClassName = Classes[i];
		Added.Name = Cut(Rest, "|");
		Added.MaxHealth = int(Cut(Rest, "|"));
		Added.Agility = int(Cut(Rest, "|"));
		Added.RaceWeapon = int(Cut(Rest, "|"));
		Added.MeleeWeapon = int(Cut(Rest, "|"));
		Combos = Cut(Rest, "|");
		for ( j = 0; j < ArrayCount(Added.Combos); j++ )
			Added.Combos[j] = int(Cut(Combos, ","));
		Added.Icon = Cut(Rest, "|");
		Added.Portrait = Cut(Rest, "|");
		Added.Hint = Cut(Rest, "|");
		Added.Bio = Rest;
		if ( Added.Name != "" )
			default.All[default.All.Length] = Added;
	}
}

// Takes the text before the mark off the front.
static final function string Cut( out string Rest, string Mark )
{
	local string Part;
	local int i;

	i = InStr(Rest, Mark);
	if ( i < 0 )
	{
		Part = Rest;
		Rest = "";
		return Part;
	}
	Part = Left(Rest, i);
	Rest = Mid(Rest, i + 1);
	return Part;
}

static final function bool IsAdded( int CharacterIndex )
{
	ReadAll();
	return CharacterIndex >= FIRST_CHARACTER && CharacterIndex < FIRST_CHARACTER + default.All.Length;
}

static final function int GetCharacterIndex( string CharNameOrClass, optional bool bNoVariants, optional bool bCheckBots )
{
	local int i;

	// Players of the same name get a number behind it.
	if ( InStr(CharNameOrClass, ".") == -1 && InStr(CharNameOrClass, "-") != -1 )
		CharNameOrClass = Left(CharNameOrClass, InStr(CharNameOrClass, "-"));

	ReadAll();
	for ( i = 0; i < default.All.Length; i++ )
		if ( CharNameOrClass ~= default.All[i].ClassName || CharNameOrClass ~= default.All[i].Name )
			return FIRST_CHARACTER + i;

	return -1;
}

static final function string GetCharacterName( int CharacterIndex, optional bool bAltVersion )
{
	if ( IsAdded(CharacterIndex) )
		return default.All[CharacterIndex - FIRST_CHARACTER].Name;
	return "";
}

static final function string GetCharacterClass( int CharacterIndex, optional bool bAltVersion )
{
	if ( IsAdded(CharacterIndex) )
		return default.All[CharacterIndex - FIRST_CHARACTER].ClassName;
	return "";
}

// Makes a picture of them in the package AddedPortraits if it is not there yet. The engine puts a function of its own here,
// see AddedPortraits.cpp.
static final function bool PaintPicture( string PictureName )
{
	return false;
}

static final function string GetPicture( string Kind, int CharacterIndex, string Otherwise )
{
	local string PictureName;

	if ( !IsAdded(CharacterIndex) )
		return Otherwise;
	if ( CharacterIndex >= FIRST_CHARACTER + ADDED_COUNT )
	{
		PictureName = default.All[CharacterIndex - FIRST_CHARACTER].Portrait;
		if ( PictureName == "" )
			return Otherwise;
		return PictureName;
	}
	PictureName = Kind $ "_" $ default.All[CharacterIndex - FIRST_CHARACTER].Name;
	return PaintPicture(PictureName) ? "AddedPortraits." $ PictureName : Otherwise;
}

static final function string GetCharacterIconNameAt( int CharacterIndex, bool bWantColor, optional bool bAltVersion )
{
	local string IconName;

	if ( !IsAdded(CharacterIndex) )
		return "";
	if ( CharacterIndex >= FIRST_CHARACTER + ADDED_COUNT )
		return default.All[CharacterIndex - FIRST_CHARACTER].Icon;
	IconName = "T_Portrait.Portrait_Icon_" $ default.All[CharacterIndex - FIRST_CHARACTER].Name;
	return bWantColor ? IconName : GetPicture("Gray", CharacterIndex, IconName);
}

static final function Material GetCharacterIconAtIndex( int Index, optional bool bWantColorIcon, optional bool bAltVersion )
{
	if ( IsAdded(Index) )
		return Material(DynamicLoadObject(GetCharacterIconNameAt(Index, bWantColorIcon), class'Material'));
	return None;
}

static final function string GetCharacterMovieName( int CharacterIndex, optional bool bAltVersion )
{
	return GetPicture("Large", CharacterIndex, "T_Portrait.Portrait_Char_Null_LG");
}

static final function string GetCharacterPortraitNameAt( int CharacterIndex, optional bool bAltVersion )
{
	return GetPicture("Tall", CharacterIndex, "T_Portrait.Portrait_Char_Null_LG");
}

static final function Material GetCharacterMovie( int CharacterIndex, int PlayerIndex, optional bool bUseLockedVersion, optional bool bAltVersion )
{
	return Material(DynamicLoadObject(GetCharacterMovieName(CharacterIndex), class'Material'));
}

static final function Material GetCharacterStaticPortrait( int CharacterIndex, int PlayerIndex, optional bool bAltVersion )
{
	return Material(DynamicLoadObject(GetCharacterPortraitNameAt(CharacterIndex), class'Material'));
}

static final function array<byte> GetCharacterComboListAt( int CharacterIndex, optional bool bAltVersion )
{
	local array<byte> List;
	local int i;

	if ( IsAdded(CharacterIndex) )
		for ( i = 0; i < ArrayCount(default.Characters[0].Combos); i++ )
			List[i] = default.All[CharacterIndex - FIRST_CHARACTER].Combos[i];
	return List;
}

static final function bool GetCharacterCombosAt( int CharacterIndex, out array<CharacterInformation.ComboIconData> ComboData, optional bool bAltVersion )
{
	local int i;
	local Material Icon;
	local string ComboName;
	local float ComboCost;

	if ( !IsAdded(CharacterIndex) )
		return false;
	ComboData.Length = ArrayCount(default.Characters[0].Combos);
	for ( i = 0; i < ComboData.Length; i++ )
	{
		class'CharacterInformation'.static.GetComboData(default.All[CharacterIndex - FIRST_CHARACTER].Combos[i],
			Icon, ComboData[i].IconU, ComboData[i].IconV, ComboName, ComboCost);
		ComboData[i].ComboIconMaterialName = string(Icon);
	}
	return true;
}

static final function int GetDefensiveComboIndex( int CharacterIndex, optional bool bAltVersion )
{
	return IsAdded(CharacterIndex) ? int(default.All[CharacterIndex - FIRST_CHARACTER].Combos[0]) : -1;
}

static final function int GetOffensiveComboIndex( int CharacterIndex, optional bool bAltVersion )
{
	return IsAdded(CharacterIndex) ? int(default.All[CharacterIndex - FIRST_CHARACTER].Combos[2]) : -1;
}

static final function string GetCharacterBio( int CharacterIndex, optional bool bAltVersion )
{
	if ( !IsAdded(CharacterIndex) )
		return "";
	if ( CharacterIndex >= FIRST_CHARACTER + ADDED_COUNT )
		return default.All[CharacterIndex - FIRST_CHARACTER].Bio;
	return default.Bios[CharacterIndex - FIRST_CHARACTER];
}

static final function string GetCharacterHint( int CharacterIndex, optional bool bAltVersion )
{
	if ( !IsAdded(CharacterIndex) )
		return "";
	if ( CharacterIndex >= FIRST_CHARACTER + ADDED_COUNT )
		return default.All[CharacterIndex - FIRST_CHARACTER].Hint;
	return default.Hints[CharacterIndex - FIRST_CHARACTER];
}

static final function bool GetCharacterVitals( int CharacterIndex, out int Health, out int Agility )
{
	if ( !IsAdded(CharacterIndex) )
		return false;
	Health = default.All[CharacterIndex - FIRST_CHARACTER].MaxHealth;
	Agility = default.All[CharacterIndex - FIRST_CHARACTER].Agility;
	return true;
}

static final function byte GetCharacterRaceIndex( int CharacterIndex, optional bool bAltVersion )
{
	return IsAdded(CharacterIndex) ? default.All[CharacterIndex - FIRST_CHARACTER].RaceWeapon : byte(255);
}

static final function byte GetCharacterMeleeIndex( int CharacterIndex, optional bool bAltVersion )
{
	return IsAdded(CharacterIndex) ? default.All[CharacterIndex - FIRST_CHARACTER].MeleeWeapon : byte(255);
}

// Who plays without a profile is called like the fighter. The game knows only its own ones and takes Anubis for the rest.
static final function NamePlayer( GUIController Controller, PlayerController PC, PlayerProfile Profile )
{
	local int i;
	local string PlayerName;

	if ( PC == None || Profile == None || !Profile.IsTransient() || Controller.GetGameStart() == None )
		return;

	PlayerName = ReplaceSubstr(GetCharacterName(GetCharacterIndex(Profile.GetCharacterClass())), " ", "_");
	if ( PlayerName == "" )
		return;

	for ( i = 0; i < Controller.GetViewportCount(true); i++ )
		if ( Controller.GetPlayerController(i) == PC )
			Controller.GetGameStart().SetURLKeyValue(i, "Name", PlayerName);

	// In a match the name stays as it is until the next one.
	if ( Controller.IsMenuLevel() )
		PC.SetName(PlayerName);
	else
		PC.UpdateURL("Name", PlayerName);
}

// =====================================================================================================================
//  The lists of others
// =====================================================================================================================

// The page of the pause menu: the added ones, and other selves of fighters that are still locked.
static final function AddToPage( UC2MidGame_Character Page )
{
	local int i;

	for ( i = 0; i < class'Object'.const.CHARACTER_COUNT; i++ )
		if ( i != class'Object'.const.RANDOM_IDX && Page.CharInfo.HasVariant(i)
			&& Page.li_Chars.findExtraNdx(Page.CharInfo.GetCharacterClass(i, true)) < 0 )
			AddFighter(Page, i, true);
	for ( i = FIRST_CHARACTER; IsAdded(i); i++ )
		AddFighter(Page, i, false);
}

static final function AddFighter( UC2MidGame_Character Page, int Character, bool bVariant )
{
	Page.li_Chars.AddWithHint(Page.CharInfo.GetCharacterName(Character, bVariant), Page.CharInfo.GetCharacterIconAtIndex(Character,, bVariant),
		Page.CharInfo.GetCharacterClass(Character, bVariant), Page.CharInfo.GetCharacterHint(Character, bVariant));
	if ( Page.CurrentProfile.GetCharacterClass() ~= Page.CharInfo.GetCharacterClass(Character, bVariant) )
		Page.li_Chars.SetIndex(Page.li_Chars.ItemCount() - 1);
}

// Two that no bot has been.
static final function AddToRoster( UCRoster Roster )
{
	AddBot(Roster, "Anubis", "Merc Anubis", "UCCharacters.UCPawn_Nakhti_Anubis_Tutorial");
	AddBot(Roster, "Selket", "Necris Selket", "UCCharacters.UCPawn_Necris_Selket");
}

static final function AddBot( UCRoster Roster, string Original, string NewName, string ClassName )
{
	local int i, Found;

	Found = -1;
	for ( i = 0; i < Roster.RosterEntries.Length; i++ )
	{
		if ( Roster.RosterEntries[i].BotName ~= NewName )
			return;
		if ( Roster.RosterEntries[i].BotName ~= Original )
			Found = i;
	}
	if ( Found < 0 )
		return;
	i = Roster.RosterEntries.Length;
	Roster.RosterEntries.Length = i + 1;
	Roster.RosterEntries[i] = Roster.RosterEntries[Found];
	Roster.RosterEntries[i].BotName = NewName;
	Roster.RosterEntries[i].PlayerName = NewName;
	Roster.RosterEntries[i].CharacterClass = ClassName;
	Roster.RosterEntries[i].bTaken = false;
}

defaultproperties
{
	Characters(0)=(Name="Corrosion",ClassName="UCCharacters.UCPawn_Liandri_Corrosion",MaxHealth=200,Agility=33,RaceWeapon=4,MeleeWeapon=5,Combos[0]=4,Combos[1]=20,Combos[2]=34,Combos[3]=37,Combos[4]=31,Combos[5]=24)
	Characters(1)=(Name="Darius",ClassName="UCCharacters.UCPawn_Nakhti_Darius",MaxHealth=125,Agility=67,RaceWeapon=7,MeleeWeapon=7,Combos[0]=26,Combos[1]=20,Combos[2]=10,Combos[3]=15,Combos[4]=31,Combos[5]=40)
	Characters(2)=(Name="Hyena",ClassName="UCCharacters.UCPawn_Nakhti_Hyena",MaxHealth=125,Agility=67,RaceWeapon=7,MeleeWeapon=4,Combos[0]=26,Combos[1]=20,Combos[2]=6,Combos[3]=15,Combos[4]=31,Combos[5]=40)
	Characters(3)=(Name="Korig",ClassName="UCCharacters.UCPawn_Skaarj_Korig",MaxHealth=125,Agility=67,RaceWeapon=9,MeleeWeapon=14,Combos[0]=3,Combos[1]=20,Combos[2]=21,Combos[3]=25,Combos[4]=31,Combos[5]=22)
	Characters(4)=(Name="Memphis",ClassName="UCCharacters.UCPawn_Nakhti_Memphis",MaxHealth=85,Agility=100,RaceWeapon=7,MeleeWeapon=10,Combos[0]=26,Combos[1]=20,Combos[2]=6,Combos[3]=15,Combos[4]=32,Combos[5]=40)
	Characters(5)=(Name="Mirage",ClassName="UCCharacters.UCPawn_Nakhti_Mirage",MaxHealth=125,Agility=67,RaceWeapon=7,MeleeWeapon=4,Combos[0]=26,Combos[1]=20,Combos[2]=9,Combos[3]=15,Combos[4]=31,Combos[5]=40)
	Characters(6)=(Name="Nepthys",ClassName="UCCharacters.UCPawn_Nakhti_Nepthys",MaxHealth=85,Agility=100,RaceWeapon=7,MeleeWeapon=10,Combos[0]=26,Combos[1]=20,Combos[2]=10,Combos[3]=15,Combos[4]=32,Combos[5]=40)
	Characters(7)=(Name="Ra",ClassName="UCCharacters.UCPawn_Nakhti_Ra",MaxHealth=125,Agility=67,RaceWeapon=7,MeleeWeapon=7,Combos[0]=26,Combos[1]=20,Combos[2]=13,Combos[3]=15,Combos[4]=31,Combos[5]=40)

	Hints(0)="AN OLD MACHINE THAT REFUSES TO RUST"
	Hints(1)="A MERCENARY WHO FIGHTS FOR THE FIRST TO PAY"
	Hints(2)="A NEWCOMER WHO WAITS FOR HIS MOMENT"
	Hints(3)="THE FAVORITE OF EVERY BOOKMAKER"
	Hints(4)="QUICK, SILENT AND SHORT OF MONEY"
	Hints(5)="NOBODY KNOWS THE FACE BEHIND THE VISOR"
	Hints(6)="TWO SWORDS AND NO MERCY"
	Hints(7)="A SUN GOD IN SEARCH OF AN AUDIENCE"

	Bios(0)="Race: Liandri|Age: Unknown||Corrosion left the same production line as Syzygy, but with an older processor that nobody can upgrade. Thick armor and two heavy hammers make up for the slow thinking. The owners send this machine wherever a match is expected to be expensive."
	Bios(1)="Race: Nakhti|Age: 33||Darius fights for the first one to pay. Teammates say he is hard to get along with, opponents say he is hard to get rid of. When he left the guard of the palace he took the armor with him, and the palace would like to have it back."
	Bios(2)="Race: Nakhti|Age: 24||This is the first tournament for Hyena. He joins the team that looks like winning and leaves the hard part to others. Those who turn their back on him learn how quickly he finds his courage."
	Bios(3)="Race: Skaarj|Age: Unknown||No bookmaker offers good odds against Korig when Nali are to be hunted. He hunts alone, counts nobody's kills but his own and has little patience for teammates who stand in the way."
	Bios(4)="Race: Nakhti|Age: 27||Memphis and Nepthys paid for their place in the tournament with the last of their savings, the new taxes took the rest. Memphis makes the plans of the two and means to win every coin back in the arena."
	Bios(5)="Race: Nakhti|Age: Unknown||Mirage has once come as far as the semifinal, and people still argue whether that match was lost or simply left. Mirage speaks little, gives no interviews and appears where nobody is looking."
	Bios(6)="Race: Nakhti|Age: 26||Nepthys fights at the side of Memphis. Those who know both say that Memphis makes the plans and Nepthys makes the noise. She has never lost a duel that she started herself."
	Bios(7)="Race: Nakhti|Age: 38||Ra wears the helmet of a sun god and expects to be treated like one. He served in the same guard as Apophis and never forgave him for being promoted first. In the arena he looks for the brightest place and the largest audience."
}
