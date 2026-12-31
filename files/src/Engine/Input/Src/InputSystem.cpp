// Keys, mouse and sticks change variables of the player.
// Input of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(UInput)

// The scripts want to know how much an axis has moved in a time of this many seconds.
static const FLOAT AxisSeconds = 20.f;

/*-----------------------------------------------------------------------------
	Start.
-----------------------------------------------------------------------------*/

static UEnum* FindKeyNames()
{
	return FindObjectChecked<UEnum>(UInteractions::StaticClass(), TEXT("EInputKey"));
}

UInput::UInput()
{
	guard(UInput::UInput);
	KeyNames = FindKeyNames();
	unguard;
}

void UInput::Serialize(FArchive& Ar)
{
	guard(UInput::Serialize);
	Super::Serialize(Ar);
	Ar << KeyNames;
	unguard;
}

// The settings have a line for each key and each alias. No script tells about these variables, and the names of the keys
// are only known from one.
void UInput::StaticInitInput()
{
	guard(UInput::StaticInitInput);
	UClass* const Class = StaticClass();
	FArchive Nothing;

	UStruct* const Alias = new(Class, TEXT("Alias")) UStruct(NULL);
	Alias->SetPropertiesSize(sizeof(FAlias));
	new(Alias, TEXT("Alias"), RF_Public) UNameProperty(EC_CppProperty, STRUCT_OFFSET(FAlias, Alias), TEXT(""), CPF_Config);
	new(Alias, TEXT("Command"), RF_Public) UStrProperty(EC_CppProperty, STRUCT_OFFSET(FAlias, Command), TEXT(""), CPF_Config);
	Alias->Link(Nothing, 0);
	UProperty* const List = new(Class, TEXT("Aliases"), RF_Public) UStructProperty(EC_CppProperty, STRUCT_OFFSET(UInput, Aliases), TEXT("Aliases"), CPF_Config, Alias);
	List->ArrayDim = ARRAY_COUNT(Class->GetDefaultObject<UInput>()->Aliases);

	const UEnum* const Names = FindKeyNames();
	for (INT Key = 0; Key < IK_MAX; ++Key)
		if (Names->Names(Key) != NAME_None)
			new(Class, *Names->Names(Key) + 3, RF_Public) UStrProperty(EC_CppProperty,
				STRUCT_OFFSET(UInput, Bindings) + Key * sizeof(FString), TEXT("RawKeys"), CPF_Config);
	Class->Link(Nothing, 0);
	Class->GetDefaultObject()->LoadConfig(1);
	unguard;
}

void UInput::Init(UViewport* InViewport)
{
	guard(UInput::Init);
	Viewport = InViewport;
	CorrectBindings();
	ResetInput();
	debugf(NAME_Init, TEXT("Input of %s is ready"), Viewport->GetName());
	unguard;
}

void UInput::ResetInput()
{
	guard(UInput::ResetInput);
	check(Viewport);
	APlayerController* const Player = Viewport->Actor;
	if (!Player)
		return;

	appMemzero(IsDown, sizeof(IsDown));
	for (UProperty* Variable = Player->GetClass()->PropertyLink; Variable; Variable = Variable->PropertyLinkNext)
	{
		if (!(Variable->PropertyFlags & CPF_Input))
			continue;
		BYTE* const Value = (BYTE*)Player + Variable->Offset;
		if (Variable->IsA(UByteProperty::StaticClass()))
			*Value = 0;
		else if (Variable->IsA(UFloatProperty::StaticClass()))
			*(FLOAT*)Value = 0.f;
	}
	Action = IST_None;
	Viewport->UpdateInput(1, 0.f);
	unguard;
}

/*-----------------------------------------------------------------------------
	Keys.
-----------------------------------------------------------------------------*/

UBOOL UInput::PreProcess(EInputKey InKey, EInputAction State, FLOAT)
{
	guard(UInput::PreProcess);
	if (State != IST_Press && State != IST_Release)
		return 1;
	const BYTE Down = State == IST_Press;
	const UBOOL IsNew = IsDown[InKey] != Down;
	IsDown[InKey] = Down;
	return IsNew;
	unguard;
}

UBOOL UInput::Process(FOutputDevice& Ar, EInputKey InKey, EInputAction State, FLOAT InDelta)
{
	guard(UInput::Process);
	check(InKey >= 0 && InKey < IK_MAX);
	if (!Bindings[InKey].Len())
		return 0;
	Run(Bindings[InKey], InKey, State, InDelta, Ar);
	return 1;
	unguard;
}

void UInput::DirectAxis(EInputKey InKey, FLOAT Length, FLOAT InDelta)
{
	guard(UInput::DirectAxis);
	const TCHAR* Commands = *Bindings[InKey];
	FString Command;
	while (ParseLine(&Commands, Command))
		Run(FString::Printf(TEXT("%s Speed=%f"), *Command, Length), IK_None, IST_Hold, InDelta, *GLog);
	unguard;
}

void UInput::ReadInput(FLOAT DeltaSeconds, FOutputDevice& Ar)
{
	guard(UInput::ReadInput);
	if (!GIsRunning)
		return;
	const UBOOL HasTime = DeltaSeconds != -1.f;
	for (INT i = 0; i < IK_MAX && HasTime; ++i)
		if (IsDown[i])
			Process(Ar, (EInputKey)i, IST_Hold, DeltaSeconds);

	APlayerController* const Player = Viewport->Actor;
	const FLOAT Scale = HasTime ? AxisSeconds / DeltaSeconds : 0.f;
	for (UProperty* Variable = Player->GetClass()->PropertyLink; Variable; Variable = Variable->PropertyLinkNext)
		if (Variable->PropertyFlags & CPF_Input && Variable->IsA(UFloatProperty::StaticClass()))
			*(FLOAT*)((BYTE*)Player + Variable->Offset) *= Scale;

	// A tilted stick adds up to 100 to these, a key that is held 24000. The scripts only make up for that on the Xbox.
	Player->aBaseY += Player->aForward * 240.f;
	Player->aBaseX += Player->aStrafe * 240.f;
	unguard;
}

UBOOL UInput::ConsumeMouseLook(UViewport* Viewport, FLOAT& OutX, FLOAT& OutY)
{
	UInput* const Input = Viewport->Input;
	OutX = Input->MouseLookX;
	OutY = Input->MouseLookY;
	Input->MouseLookX = Input->MouseLookY = 0.f;
	return OutX != 0.f || OutY != 0.f;
}

/*-----------------------------------------------------------------------------
	Commands.
-----------------------------------------------------------------------------*/

// A copy, for one of the commands may be to bind the key again.
void UInput::Run(FString Commands, EInputKey InKey, EInputAction InAction, FLOAT InDelta, FOutputDevice& Ar)
{
	Key = InKey;
	Action = InAction;
	Delta = InDelta;
	RunLine(*Commands, Ar);
	Key = IK_None;
	Action = IST_None;
	Delta = 0.f;
}

void UInput::RunLine(const TCHAR* Commands, FOutputDevice& Ar)
{
	guard(UInput::RunLine);
	FString Command;
	while (ParseLine(&Commands, Command))
	{
		const TCHAR* Text = *Command;
		if (Action == IST_Press || (Action == IST_Release && ParseCommand(&Text, TEXT("OnRelease"))))
			Viewport->Exec(Text, Ar);		// Asks Exec first.
		else
			Exec(Text, Ar);
	}
	unguard;
}

template <class T> static BYTE* FindVariable(AActor* Owner, const FName& Name)
{
	if (Owner && Name != NAME_None)
		for (UProperty* Variable = Owner->GetClass()->PropertyLink; Variable; Variable = Variable->PropertyLinkNext)
			if (Variable->GetFName() == Name && Variable->PropertyFlags & CPF_Input && Variable->IsA(T::StaticClass()))
				return (BYTE*)Owner + Variable->Offset;
	return NULL;
}

BYTE* UInput::FindButton(const TCHAR*& Text, UBOOL AlsoPawn) const
{
	FString Word;
	APlayerController* const Player = Viewport->Actor;
	if (!Player || !ParseToken(Text, Word, 0))
		return NULL;
	const FName Name(*Word, FNAME_Find);
	BYTE* const Button = FindVariable<UByteProperty>(Player, Name);
	return Button || !AlsoPawn ? Button : FindVariable<UByteProperty>(Player->Pawn, Name);
}

// Axis Name [Speed=] [Invert=-1], or for sticks Axis Name SpeedBase= [DeadZone=] with the tilt as Speed.
void UInput::MoveAxis(const TCHAR* Text, FOutputDevice& Ar)
{
	guard(UInput::MoveAxis);
	FString Name;
	FLOAT* const Axis = Viewport->Actor && ParseToken(Text, Name, 0)
		? (FLOAT*)FindVariable<UFloatProperty>(Viewport->Actor, FName(*Name, FNAME_Find)) : NULL;
	if (!Axis)
	{
		Ar.Logf(TEXT("There is no axis %s"), *Name);
		return;
	}
	FLOAT Speed = 1.f, SpeedBase = 0.f, DeadZone = 0.f;
	INT Invert = 1;
	Parse(Text, TEXT("SPEED="), Speed);
	Parse(Text, TEXT("SPEEDBASE="), SpeedBase);
	Parse(Text, TEXT("INVERT="), Invert);
	Parse(Text, TEXT("DEADZONE="), DeadZone);

	if (SpeedBase > 0.f)
	{
		// How far a stick is tilted has nothing to do with the time, so this takes back what ReadInput will do.
		const FLOAT Tilt = Max(Abs(Speed) - DeadZone, 0.f) / (1.f - DeadZone);
		*Axis += SpeedBase * (Speed > 0.f ? Tilt : -Tilt) * Invert * Delta / AxisSeconds;
	}
	else if (Action == IST_Hold)
		*Axis += Delta * Speed * Invert;
	else if (Action == IST_Axis)
	{
		const UBOOL IsMouse = Key == IK_MouseX || Key == IK_MouseY;
		FLOAT& Target = IsMouse && Name == TEXT("aMouseX") ? MouseLookX : IsMouse && Name == TEXT("aMouseY") ? MouseLookY : *Axis;
		Target += 0.01f * Delta * Speed * Invert;
	}
	unguard;
}

UBOOL UInput::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(UInput::Exec);
	const auto NoButton = [&Ar]() { Ar.Log(TEXT("There is no such button")); };
	if (ParseCommand(&Cmd, TEXT("BUTTON")))
	{
		BYTE* const Button = FindButton(Cmd, 1);
		if (!Button)
			NoButton();
		else if (Action == IST_Press || Action == IST_Release)
			*Button = Action == IST_Press;
	}
	else if (ParseCommand(&Cmd, TEXT("PULSE")))
	{
		// Who reads it sets it back.
		BYTE* const Button = FindButton(Cmd, 1);
		if (!Button)
			NoButton();
		else if (Action == IST_Press)
			*Button = 1;
	}
	else if (ParseCommand(&Cmd, TEXT("TOGGLE")))
	{
		BYTE* const Button = FindButton(Cmd, 0);
		if (!Button)
			NoButton();
		else if (Action == IST_Press)
			*Button ^= 0x80;
	}
	else if (ParseCommand(&Cmd, TEXT("COUNT")))
	{
		if (BYTE* const Counter = FindButton(Cmd, 0))
			++*Counter;
		else
			NoButton();
	}
	else if (ParseCommand(&Cmd, TEXT("AXIS")))
		MoveAxis(Cmd, Ar);
	else if (ParseCommand(&Cmd, TEXT("KEYNAME")))
		Ar.Log(GetKeyName((EInputKey)appAtoi(Cmd)));
	else if (ParseCommand(&Cmd, TEXT("LOCALIZEDKEYNAME")))
		Ar.Log(GetLocalizedKeyName((EInputKey)appAtoi(Cmd)));
	else if (ParseCommand(&Cmd, TEXT("KEYLABEL")))
		Ar.Log(*GetKeyLabel((EInputKey)appAtoi(Cmd)));
	else if (ParseCommand(&Cmd, TEXT("KEYBINDING")))
	{
		EInputKey Found;
		if (FindKeyName(Cmd, Found) && Bindings[Found].Len())
			Ar.Log(*Bindings[Found]);
	}
	else if (ParseCommand(&Cmd, TEXT("BINDKEY")))
	{
		EInputKey Found;
		FString Name;
		if (ParseToken(Cmd, Name, 0) && FindKeyName(*Name, Found))
		{
			while (*Cmd == ' ')
				++Cmd;
			SaveBinding(Found, Cmd);
			GConfig->Flush(0);
		}
	}
	else
	{
		// An alias does not lead to another one, so there is no circle.
		FString Word;
		const FName Name = !InAlias && ParseToken(Cmd, Word, 0) ? FName(*Word, FNAME_Find) : FName(NAME_None);
		for (INT i = 0; Name != NAME_None && i < ARRAY_COUNT(Aliases); ++i)
			if (Aliases[i].Alias == Name)
			{
				InAlias = 1;
				RunLine(*Aliases[i].Command, Ar);
				InAlias = 0;
				return 1;
			}
		return 0;
	}
	return 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	Which key does what.
-----------------------------------------------------------------------------*/

FString UInput::MainCommand(const FString& Binding)
{
	const INT End = Binding.InStr(TEXT(" | "));
	return End < 0 ? Binding : Binding.Left(End);
}

UBOOL UInput::IsCommandDown(EInputKey InKey) const
{
	guard(UInput::IsCommandDown);
	const FString Command = MainCommand(Bindings[InKey]);
	for (INT i = 0; Command.Len() && i < IK_MAX; ++i)
		if (IsDown[i] && MainCommand(Bindings[i]) == Command)
			return 1;
	return 0;
	unguard;
}

EInputKey UInput::FindCommandKey(const TCHAR* Command) const
{
	guard(UInput::FindCommandKey);
	EInputKey Arrow = IK_None;		// Only if no other key does this.
	for (INT i = 0; *Command && i < IK_MAX; ++i)
	{
		if (IsGamepadKey(i) || MainCommand(Bindings[i]) != Command)
			continue;
		if (i < IK_Left || i > IK_Down)
			return (EInputKey)i;
		Arrow = (EInputKey)i;
	}
	return Arrow;
	unguard;
}

void UInput::SaveBinding(EInputKey InKey, const TCHAR* Command)
{
	guard(UInput::SaveBinding);
	UClass* const Class = GetClass();
	Class->GetDefaultObject<UInput>()->Bindings[InKey] = Command;
	for (TObjectIterator<UInput> It; It; ++It)
		It->Bindings[InKey] = Command;
	GConfig->SetString(Class->GetPathName(), GetKeyName(InKey), Command, *Class->ClassConfigName);
	unguard;
}

/*-----------------------------------------------------------------------------
	Names of keys.
-----------------------------------------------------------------------------*/

const TCHAR* UInput::GetKeyName(EInputKey InKey) const
{
	guard(UInput::GetKeyName);
	const TCHAR* const Name = InKey >= 0 && InKey < IK_MAX ? *KeyNames->Names(InKey) : TEXT("");
	return appStrlen(Name) > 3 ? Name + 3 : TEXT("");		// Without IK_
	unguard;
}

const TCHAR* UInput::GetLocalizedKeyName(EInputKey InKey) const
{
	guard(UInput::GetLocalizedKeyName);
	if (InKey < 0 || InKey >= IK_MAX)
		return TEXT("");
	const TCHAR* const Name = Viewport->GetLocalizedKeyName(InKey);
	return *Name && appStrcmp(Name, TEXT("UNKNOWN")) ? Name : GetKeyName(InKey);
	unguard;
}

// The label is that of the keyboard in use. ButtonGlyphs.ini has names for keys whose label is too long or not clear.
FString UInput::GetKeyLabel(EInputKey InKey) const
{
	guard(UInput::GetKeyLabel);
	if (InKey == IK_None)
		return TEXT("");
	const FString Label = FString(GetLocalizedKeyName(InKey)).Caps();
	const auto Find = [](const TCHAR* Key, FString& Name)
	{
		return *Key && GConfig->GetString(TEXT("KeyNames"), Key, Name, TEXT("ButtonGlyphs.ini"));
	};
	FString Name;
	return Find(GetKeyName(InKey), Name) || Find(*Label, Name) ? Name : Label;
	unguard;
}

UBOOL UInput::FindKeyName(const TCHAR* KeyName, EInputKey& OutKey) const
{
	guard(UInput::FindKeyName);
	const FName Name(*(FString(TEXT("IK_")) + KeyName), FNAME_Find);
	const INT Found = Name != NAME_None ? KeyNames->Names.FindItemIndex(Name) : INDEX_NONE;
	if (Found == INDEX_NONE)
		return 0;
	OutKey = (EInputKey)Found;
	return 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	The settings that come with the game.
-----------------------------------------------------------------------------*/

void UInput::CorrectBindings()
{
	guard(UInput::CorrectBindings);

	// DefUser.ini has two commands of UT2003 for the wheel, which this game does not know.
	if (Bindings[IK_MouseWheelUp] == TEXT("NextSkill"))
		Bindings[IK_MouseWheelUp] = TEXT("CycleWeaponBack");
	if (Bindings[IK_MouseWheelDown] == TEXT("PrevSkill"))
		Bindings[IK_MouseWheelDown] = TEXT("NextWeapon");

	// So does the middle button. It takes the lock from L where both are still as they were.
	static const TCHAR* const Lock = TEXT("Lock 1 | onrelease Lock 0");
	if (Bindings[IK_MiddleMouse] == TEXT("Zoom") && Bindings[IK_L] == Lock)
	{
		Bindings[IK_MiddleMouse] = Lock;
		Bindings[IK_L] = TEXT("");
	}

	// Some keys were for testing the game, one of them gives all weapons. Once, they get another use or none.
	if (Bindings[IK_Q] == TEXT("AllAmmo"))
	{
		static const struct { EInputKey Key; const TCHAR *Old, *New; } TestKeys[] =
		{
			{ IK_Q,	TEXT("AllAmmo"),		TEXT("MeleeFinishAttack | NextWeapon") },
			{ IK_E,	TEXT(""),				TEXT("MeleeWeapon | MeleeHeavyAttack | MeleePounceAttack") },
			{ IK_O,	TEXT("ShowDebug"),		TEXT("") },
			{ IK_P,	TEXT("PlayersOnly"),	TEXT("") },
			{ IK_I,	TEXT("set d3drenderdevice reducemouselag false | onrelease set d3drenderdevice reducemouselag true"), TEXT("") },
			{ IK_M,	TEXT("Look | ACTOR SELECT MATCHINGSTATICMESH"), TEXT("") },
		};
		for (INT i = 0; i < ARRAY_COUNT(TestKeys); ++i)
			if (Bindings[TestKeys[i].Key] == TestKeys[i].Old)
				SaveBinding(TestKeys[i].Key, TestKeys[i].New);
		for (INT i = IK_NumPad0; i <= IK_NumPad6; ++i)
			if (Bindings[i].InStr(TEXT("set playercontroller")) == 0)
				SaveBinding((EInputKey)i, TEXT(""));
		GConfig->Flush(0);
	}

	// The coup de grace asks for directions. UCPlayerInput reads them from the stick or from these buttons.
	static const struct { const TCHAR *Alias, *Axis, *Button; } Moves[] =
	{
		{ TEXT("MoveForward"),	TEXT("Axis aBaseY  Speed=+1200.0"),	TEXT("bDpad_Up") },
		{ TEXT("MoveBackward"),	TEXT("Axis aBaseY  Speed=-1200.0"),	TEXT("bDpad_Down") },
		{ TEXT("StrafeLeft"),	TEXT("Axis aBaseX Speed=-1200.0"),	TEXT("bDpad_Left") },
		{ TEXT("StrafeRight"),	TEXT("Axis aBaseX Speed=+1200.0"),	TEXT("bDpad_Right") },
	};
	for (INT i = 0; i < ARRAY_COUNT(Moves); ++i)
		for (INT j = 0; j < ARRAY_COUNT(Aliases); ++j)
			if (Aliases[j].Alias == FName(Moves[i].Alias) && Aliases[j].Command == Moves[i].Axis)
				Aliases[j].Command = FString::Printf(TEXT("%s | Button %s"), Moves[i].Axis, Moves[i].Button);

	// The layouts for controllers only name the sticks when they are swapped, the rest is in a file of the Xbox. The
	// buttons are for a further player without a profile, who has no layout.
	static const struct { EInputKey Key; const TCHAR* Command; } Gamepad[] =
	{
		{ IK_Joy1,	TEXT("SmartJump 0") },
		{ IK_Joy2,	TEXT("MeleeWeapon | MeleeHeavyAttack | MeleePounceAttack") },
		{ IK_Joy3,	TEXT("button bCombo | ComboPressed") },
		{ IK_Joy4,	TEXT("MeleeFinishAttack | NextWeapon") },
		{ IK_Joy5,	TEXT("BlackButton | ToggleThirdCam") },
		{ IK_Joy6,	TEXT("WhiteButton | Use | VoiceMenuNext") },
		{ IK_Joy7,	TEXT("AltFire | Shield 1 | onrelease Shield 0") },
		{ IK_Joy8,	TEXT("Fire") },
		{ IK_Joy9,	TEXT("Dpad_Up | VoiceMenuUp") },
		{ IK_Joy10,	TEXT("Dpad_Down | VoiceMenuDown") },
		{ IK_Joy11,	TEXT("Dpad_Right | ServerSetTeamChat 0") },
		{ IK_Joy12,	TEXT("Dpad_Left | ServerSetTeamChat 1") },
		{ IK_Joy13,	TEXT("ShowMenu") },
		{ IK_Joy14,	TEXT("ShowScores") },
		{ IK_Joy15,	TEXT("SmartJump 1") },
		{ IK_Joy16,	TEXT("Lock 1 | onrelease Lock 0") },
		{ IK_JoyX, TEXT("Axis aStrafe SpeedBase=100.0 DeadZone=0.3") },
		{ IK_JoyY, TEXT("Axis aForward SpeedBase=100.0 DeadZone=0.3") },
		{ IK_JoyU, TEXT("Axis aMouseX SpeedBase=100.0 DeadZone=0.3 | Count bXAxis") },
		{ IK_JoyV, TEXT("Axis aMouseY SpeedBase=100.0 DeadZone=0.3 | Count bYAxis") },
	};
	for (INT i = 0; i < ARRAY_COUNT(Gamepad); ++i)
		if (!Bindings[Gamepad[i].Key].Len())
			Bindings[Gamepad[i].Key] = Gamepad[i].Command;
	unguard;
}
