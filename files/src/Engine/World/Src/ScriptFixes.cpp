// Mistakes in functions of the game's packages that are put right in memory.
//
// Each function gets a handler in C++ that does what is missing before or after the old code, or keeps it from running.
#include "ScriptFixes.h"
#include "../../GUI/Inc/GUI.h"

/*-----------------------------------------------------------------------------
	Variables and functions that only script knows.
-----------------------------------------------------------------------------*/

template <class T> static T& Variable(UStruct* Struct, void* Data, const TCHAR* Name)
{
	UProperty* const Property = FindField<UProperty>(Struct, Name);
	if (!Property)
		appThrowf(TEXT("%s has no variable %s"), Struct->GetFullName(), Name);
	return *(T*)((BYTE*)Data + Property->Offset);
}
template <class T> static T& Variable(UObject* Object, const TCHAR* Name)	{ return Variable<T>(Object->GetClass(), Object, Name); }
template <class T> static T& Local(FFrame& Stack, const TCHAR* Name)		{ return Variable<T>(Stack.Node, Stack.Locals, Name); }
// Parameters that come back are in the place of the caller.
template <class T> static T& OutLocal(FFrame& Stack, const TCHAR* Name)
{
	FOutParmRec* Parm = Stack.OutParms;
	while (Parm && appStricmp(Parm->Property->GetName(), Name))
		Parm = Parm->NextOutParm;
	check(Parm);
	return *(T*)Parm->PropAddr;
}

static BITFIELD MaskOf(UStruct* Struct, const TCHAR* Name)
{
	UBoolProperty* const Property = FindField<UBoolProperty>(Struct, Name);
	return Property ? Property->BitMask : 0;
}
static UBOOL IsSet(UObject* Object, const TCHAR* Name)
{
	return (Variable<BITFIELD>(Object, Name) & MaskOf(Object->GetClass(), Name)) != 0;
}
static void Set(UObject* Object, const TCHAR* Name, UBOOL Value)
{
	BITFIELD& Bits = Variable<BITFIELD>(Object, Name);
	const BITFIELD Mask = MaskOf(Object->GetClass(), Name);
	Bits = Value ? Bits | Mask : Bits & ~Mask;
}

static UBOOL IsKindOf(UObject* Object, const TCHAR* ClassName)
{
	const FName Name(ClassName);
	for (UClass* Class = Object ? Object->GetClass() : NULL; Class; Class = Class->GetSuperClass())
		if (Class->GetFName() == Name)
			return 1;
	return 0;
}

// Calls a function by its name. What is left out at the end is optional. Functions of None do nothing.
template <class R, class... A> static R Ask(UObject* Object, const TCHAR* Name, A... Values)
{
	if (!Object)
		return R();
	UFunction* const Function = Object->FindFunctionChecked(Name);
	BYTE Parms[256];
	appMemzero(Parms, sizeof(Parms));
	check(Function->ParmsSize <= (INT)sizeof(Parms));
	UProperty* Parm = (UProperty*)Function->Children;
	auto Put = [&](const auto& Value)
	{
		check(Parm && Parm->PropertyFlags & CPF_Parm && Parm->ElementSize == sizeof(Value));
		appMemcpy(Parms + Parm->Offset, &Value, sizeof(Value));
		Parm = (UProperty*)Parm->Next;
	};
	(Put(Values), ...);
	Object->ProcessEvent(Function, Parms);
	R Result = R();
	if (Function->ReturnValueOffset != MAXWORD)
		appMemcpy(&Result, Parms + Function->ReturnValueOffset, sizeof(R));
	for (UProperty* Property = Function->ConstructorLink; Property; Property = Property->ConstructorLinkNext)
		if (Property->Offset < Function->ParmsSize)
			Property->DestroyValue(Parms + Property->Offset);
	return Result;
}
template <class... A> static void Call(UObject* Object, const TCHAR* Name, A... Values)	{ Ask<BYTE>(Object, Name, Values...); }

// The function that the class of the running one has inherited.
static void CallSuper(UObject* Object, FFrame& Stack)
{
	UClass* const Class = Stack.Node->GetOwnerClass()->GetSuperClass();
	if (UFunction* const Function = FindField<UFunction>(Class, Stack.Node->GetName()))
		Object->ProcessEvent(Function, Stack.Locals);
}

/*-----------------------------------------------------------------------------
	Game modes of mods. A mod names one in its translation file:
	Object=(Class=Class,MetaClass=Engine.GameInfo,Name=Package.Class,Description="PREFIX|Name|Hint|Picture")
	They have the numbers after those of the game, in the arrays of CharacterInformation and in the menu.
-----------------------------------------------------------------------------*/

struct FModGameType
{
	FString ClassName, Prefix, Name, Hint, Picture;
};
enum { GameTypesOfGame = 6 };

static const TArray<FModGameType>& ModGameTypes()
{
	static TArray<FModGameType> Types;
	static UBOOL bRead = 0;
	UClass* const GameInfo = bRead ? NULL : FindObject<UClass>(NULL, TEXT("Engine.GameInfo"));
	if (GameInfo)
	{
		bRead = 1;
		TArray<FRegistryObjectInfo> Entries;
		UObject::GetRegistryObjects(Entries, UClass::StaticClass(), GameInfo, 0);
		for (INT Index = 0; Index < Entries.Num(); ++Index)
		{
			FModGameType& Type = *new(Types) FModGameType;
			Type.ClassName = Entries(Index).Object;
			FString Rest = Entries(Index).Description;
			FString* const Parts[] = { &Type.Prefix, &Type.Name, &Type.Hint, &Type.Picture };
			for (INT Part = 0; Part < ARRAY_COUNT(Parts); ++Part)
			{
				const INT End = Rest.InStr(TEXT("|"));
				*Parts[Part] = End < 0 ? Rest : Rest.Left(End);
				Rest = End < 0 ? FString() : Rest.Mid(End + 1);
			}
			if (!Type.Name.Len())
				Type.Name = Type.ClassName;
		}
	}
	return Types;
}

static BYTE* ModGameTypeElement(UProperty* Property, INT Index)
{
	if (appStrnicmp(Property->GetName(), TEXT("GameType"), 8) || appStricmp(Property->GetOuter()->GetName(), TEXT("CharacterInformation")))
		return NULL;
	const TArray<FModGameType>& Types = ModGameTypes();
	if (Index - GameTypesOfGame >= Types.Num())
		return NULL;
	const FModGameType& Type = Types(Index - GameTypesOfGame);
	const FString* Value = NULL;
	if (!appStricmp(Property->GetName(), TEXT("GameTypeClassName")))
		Value = &Type.ClassName;
	else if (!appStricmp(Property->GetName(), TEXT("GameTypePrefix")))
		Value = &Type.Prefix;
	else if (!appStricmp(Property->GetName(), TEXT("GameTypeName")))
		Value = &Type.Name;
	else if (!appStricmp(Property->GetName(), TEXT("GameTypeHint")))
		Value = &Type.Hint;
	else if (!appStricmp(Property->GetName(), TEXT("GameTypeIconMaterialName")))
		Value = &Type.Picture;
	return (BYTE*)Value;
}

/*-----------------------------------------------------------------------------
	The handlers. They are functions of the object like those of script.
-----------------------------------------------------------------------------*/

namespace
{

struct FFixes : public UObject
{
	#define FIX(Name) void Name(FFrame& Stack, RESULT_DECL)

	void RunOld(FFrame& Stack, RESULT_DECL)		{ ProcessInternal(Stack, Result); }

	// New functions of actors stay silent where script would not run.
	UBOOL RunsHere(FFrame& Stack)				{ return !ProcessRemoteFunction((UFunction*)Stack.Node, Stack.Locals, NULL); }

	/*-----------------------------------------------------------------------------
		Rounds, players and the HUD.
	-----------------------------------------------------------------------------*/

	// The dead of the last round stayed on clients: the server does not know them any more.
	FIX(EndIntermission)
	{
		RunOld(Stack, Result);
		ULevel* const Level = ((AActor*)this)->GetLevel();
		if (Level->GetLevelInfo()->NetMode != NM_Client)
			return;
		for (INT i = Level->iFirstDynamicActor; i < Level->Actors.Num(); i++)
		{
			APawn* const Pawn = Cast<APawn>(Level->Actors(i));
			if (Pawn && !Pawn->bDeleteMe && Pawn->bTearOff)
				Level->DestroyActor(Pawn);
		}
	}

	// Games without a scoreboard did not tell the HUD which part of the screen it has.
	FIX(ClientSetHUD)
	{
		RunOld(Stack, Result);
		AHUD* const HUD = ((APlayerController*)this)->myHUD;
		if (HUD && !Local<UClass*>(Stack, TEXT("newScoringType")) && Local<BITFIELD>(Stack, TEXT("bSplitScreenClient")))
			Call(HUD, TEXT("SetSplitPosition"), Local<INT>(Stack, TEXT("ViewportIndex")), Local<INT>(Stack, TEXT("ViewportCount")));
	}

	// Those who only look around while the game loads belong to the client itself, and need their HUD as well.
	FIX(ReceivedViewport)
	{
		RunOld(Stack, Result);
		APlayerController* const Player = (APlayerController*)this;
		if (Player->Role != ROLE_Authority || Player->Level->Role == ROLE_Authority || !Player->myHUD)
			return;
		UObject* const Board = (UObject*)Player->myHUD->Scoreboard;
		Call(this, TEXT("ClientSetHUD"), Player->myHUD->GetClass(), Board ? Board->GetClass() : (UClass*)NULL);
	}

	// Raiden has a spirit of the warrior of his own, that the list of combos does not know.
	FIX(FindComboIndex)
	{
		RunOld(Stack, Result);
		FString& Name = *(FString*)Stack.Locals;
		if (*(INT*)Result != INDEX_NONE || Name != TEXT("UCCharacters.UCCombo_WarriorSpirit_Raiden"))
			return;
		Name = TEXT("UCCharacters.UCCombo_WarriorSpirit");
		Stack.Code = &Stack.Node->Script(0);
		RunOld(Stack, Result);
	}

	// Two reasons at the same time ended a game twice.
	FIX(EndGame)
	{
		if (!((AGameInfo*)this)->bGameEnded)
			RunOld(Stack, Result);
	}

	/*-----------------------------------------------------------------------------
		Pawns, weapons and things.
	-----------------------------------------------------------------------------*/

	// Weapons of an unknown kind had no animation. The kinds with one put it over this text.
	FIX(AnimateStanding)
	{
		*(FString*)Stack.Locals = TEXT("Race");
		RunOld(Stack, Result);
	}

	// Where the animation has to begin again, only its strength was set.
	FIX(LoopIfNeeded)
	{
		AActor* const Actor = (AActor*)this;
		const struct { FName Animation; FLOAT Rate, BlendTime; } Parms = *(decltype(Parms)*)Stack.Locals;
		UMeshInstance* Instance = NULL;
		if (Actor->Mesh)
		{
			Actor->Mesh->MeshGetInstance(Actor);
			Instance = Actor->MeshInstance;
		}
		const UBOOL Moves = Actor->IsAnimating(0);
		const UBOOL Changes = Moves && Parms.Animation != (Instance ? Instance->GetActiveAnimSequence(0) : FName(NAME_None));
		AController* const Controller = ((APawn*)this)->Controller;
		if (Changes || (Moves && Parms.Rate == (Instance ? Instance->GetActiveAnimRate(0) : 0.f) && !(Controller && Controller->bPreparingMove)))
			RunOld(Stack, Result);
		else if (Parms.Animation != NAME_None)
			Actor->PlayAnim(0, Parms.Animation, Parms.Rate, 0.f, 1);
	}

	// Weapons that need to be seen from behind win against the rule to see all from the eyes.
	FIX(SetThirdCam)
	{
		APlayerController* const Player = (APlayerController*)this;
		if (!Player->bFirstPersonOnly || !Ask<BITFIELD>(this, TEXT("MustBeThirdCam")))
		{
			RunOld(Stack, Result);
			return;
		}
		*(BITFIELD*)Stack.Locals = 0;		// The view that is saved stays as the rule wants it.
		Player->bFirstPersonOnly = 0;
		RunOld(Stack, Result);
		Player->bFirstPersonOnly = 1;
	}

	// A shield that was put down pushed its owner out of walls one second later.
	FIX(EndShield)
	{
		RunOld(Stack, Result);
		((AActor*)this)->DisableFuncTimer(TEXT("CheckInsideGeometry"));
	}
	// And a raised one pushed them away from walls.
	FIX(ShieldHitsWall)
	{}

	// Nobody takes a flag that came home after the end.
	FIX(TakeFlagAtHome)
	{
		const AGameInfo* const Game = ((AActor*)this)->Level->Game;
		if (!Game || !Game->bGameEnded)
			RunOld(Stack, Result);
	}

	// Clients saw the ball where it was thrown.
	FIX(StartBall)
	{
		RunOld(Stack, Result);
		((AActor*)this)->bUpdateSimulatedPosition = 1;
	}

	// Only the server listens. Clients have zoomed already.
	FIX(ServerSetZoomLevel)
	{
		if (((AActor*)this)->Level->NetMode != NM_Client)
			RunOld(Stack, Result);
		else
			RunsHere(Stack);		// Sends it.
	}

	// Killing a friend counted for the weapon.
	FIX(ScoreKill)
	{
		const struct { AController *Killer, *Other; } Parms = *(decltype(Parms)*)Stack.Locals;
		const APlayerReplicationInfo* const Killer = Parms.Killer ? Parms.Killer->PlayerReplicationInfo : NULL;
		const APlayerReplicationInfo* const Other = Parms.Other ? Parms.Other->PlayerReplicationInfo : NULL;
		if (Killer && Other && Killer->Team && Killer->Team == Other->Team)
			CallSuper(this, Stack);
		else
			RunOld(Stack, Result);
	}

	// What mutators have left from the last round.
	FIX(ResetRadioactive)
	{
		if (!RunsHere(Stack))
			return;
		ULevel* const Level = ((AActor*)this)->GetLevel();
		for (INT i = Level->iFirstDynamicActor; i < Level->Actors.Num(); i++)
		{
			AActor* const Actor = Level->Actors(i);
			if (Actor && !Actor->bDeleteMe && IsKindOf(Actor, TEXT("UCEM_RadioactiveGlow")))
				Level->DestroyActor(Actor);
		}
	}
	FIX(ResetWeaponMaster)
	{
		if (!RunsHere(Stack))
			return;
		Variable<INT>(this, TEXT("KillsWithWeapon")) = 0;
		NetDirty(FindField<UProperty>(GetClass(), TEXT("KillsWithWeapon")));
	}

	/*-----------------------------------------------------------------------------
		Menus.
	-----------------------------------------------------------------------------*/

	// What a code has unlocked is for one session, not for the settings.
	FIX(InitializeController)
	{
		Set(this, TEXT("bUnlockCharacters"), 0);
		Set(this, TEXT("bUnlockRaiden"), 0);
		RunOld(Stack, Result);
	}

	// Pages that belong to no player came back as player -1.
	FIX(CharacterReopened)
	{
		const struct { UObject* Closed; BITFIELD bCancelled; } Parms = *(decltype(Parms)*)Stack.Locals;
		if (!Parms.Closed || !Parms.bCancelled || IsKindOf(Parms.Closed, TEXT("UC2OverlayProfile")) || Variable<INT>(Parms.Closed, TEXT("Tag")) != INDEX_NONE)
		{
			RunOld(Stack, Result);
			return;
		}
		Call(this, TEXT("UpdateJoinText"));
		if (Variable<UObject*>(Variable<UObject*>(this, TEXT("Controller")), TEXT("ActivePage")) == this)
			Set(this, TEXT("bIgnoreActivation"), 0);
		CallSuper(this, Stack);
	}

	// The page of the characters comes here when it closes: whoever wanted to join a friend does not want it any more.
	FIX(ArenaBack)
	{
		if (IsKindOf(this, TEXT("UC2Arena_Character")) && IsSet(this, TEXT("bFriendJoin")))
			Call(Variable<UObject*>(this, TEXT("gameStart")), TEXT("Clear"));
		RunOld(Stack, Result);
	}

	/*-----------------------------------------------------------------------------
		More characters to choose. The eight that were only bots have the numbers from 32 on, and the class
		RevivedCharacters answers for them with functions like those of CharacterInformation.
	-----------------------------------------------------------------------------*/

	enum { FirstAddedCharacter = 32 };

	// A server has no menus that would have loaded the class.
	FIX(PaintPicture)
	{
		*(UBOOL*)Result = PaintAddedPortrait(**(FString*)Stack.Locals);
	}

	static UClass* GetAddedCharacters()
	{
		static UBOOL bTried = 0;
		static UClass* Class = NULL;
		if (!bTried)
		{
			bTried = 1;
			Class = UObject::StaticLoadClass(UObject::StaticClass(), NULL, TEXT("UCRevivedPatch.RevivedCharacters"), NULL, LOAD_NoWarn | LOAD_Quiet, NULL);
			if (Class)
			{
				Class->AddToRoot();
				if (UFunction* const Paint = FindField<UFunction>(Class, TEXT("PaintPicture")))
					Paint->Func = (Native)&FFixes::PaintPicture;
			}
		}
		return Class;
	}

	static UBOOL AskAddedCharacters(FFrame& Stack, RESULT_DECL)
	{
		UClass* const Class = GetAddedCharacters();
		UFunction* const Asked = (UFunction*)Stack.Node;
		UFunction* const Answer = Class ? FindField<UFunction>(Class, Asked->GetName()) : NULL;
		if (!Answer || Answer->ParmsSize != Asked->ParmsSize || Answer->ReturnValueOffset != Asked->ReturnValueOffset)
			return 0;

		// Parameters that belong to the caller are not among the locals.
		BYTE Parms[256];
		check(Answer->ParmsSize <= (INT)sizeof(Parms));
		appMemzero(Parms, sizeof(Parms));
		for (UProperty* Parm = (UProperty*)Asked->Children; Parm && Parm->PropertyFlags & CPF_Parm; Parm = (UProperty*)Parm->Next)
			if (!(Parm->PropertyFlags & (CPF_OutParm | CPF_ReturnParm)))
				Parm->CopyCompleteValue(Parms + Parm->Offset, Stack.Locals + Parm->Offset);
		Class->GetDefaultObject()->ProcessEvent(Answer, Parms);

		for (FOutParmRec* Out = Stack.OutParms; Out; Out = Out->NextOutParm)
			Out->Property->CopyCompleteValue(Out->PropAddr, Parms + Out->Property->Offset);
		for (UProperty* Parm = (UProperty*)Asked->Children; Parm && Parm->PropertyFlags & CPF_Parm; Parm = (UProperty*)Parm->Next)
		{
			if (Parm->PropertyFlags & CPF_ReturnParm)
				Parm->CopyCompleteValue(Result, Parms + Parm->Offset);
			if (Parm->PropertyFlags & CPF_NeedCtorLink)
				Parm->DestroyValue(Parms + Parm->Offset);
		}
		return 1;
	}

	FIX(CharacterByNumber)
	{
		if (*(INT*)Stack.Locals < FirstAddedCharacter || !AskAddedCharacters(Stack, Result))
			RunOld(Stack, Result);
	}
	FIX(TallPortrait)
	{
		if (*(INT*)Stack.Locals < FirstAddedCharacter || !AskAddedCharacters(Stack, Result))
			RunOld(Stack, Result);
		*(UObject**)Result = FitTallPortrait(*(UObject**)Result);
	}
	FIX(CharacterByName)
	{
		const FString Name = *(FString*)Stack.Locals;		// The old function cuts it.
		RunOld(Stack, Result);
		if (*(INT*)Result != INDEX_NONE || Local<BITFIELD>(Stack, TEXT("bNoVariants")) & MaskOf(Stack.Node, TEXT("bNoVariants")))
			return;
		*(FString*)Stack.Locals = Name;
		AskAddedCharacters(Stack, Result);
	}

	FIX(FillCharacterPage)
	{
		RunOld(Stack, Result);
		if (UClass* const Class = GetAddedCharacters())
			Call(Class->GetDefaultObject(), TEXT("AddToPage"), (UObject*)this);
	}
	FIX(PickBot)
	{
		if (UClass* const Class = GetAddedCharacters())
			Call(Class->GetDefaultObject(), TEXT("AddToRoster"), (UObject*)this);
		RunOld(Stack, Result);
	}

	FIX(NamePlayer)
	{
		RunOld(Stack, Result);
		if (UClass* const Class = GetAddedCharacters())
			Call(Class->GetDefaultObject(), TEXT("NamePlayer"), (UObject*)this, Local<UObject*>(Stack, TEXT("PC")), Local<UObject*>(Stack, TEXT("Profile")));
	}

	// What the console had to download or what only bots could be does not have to be unlocked.
	FIX(IsCharacterFree)
	{
		RunOld(Stack, Result);
		enum { OriginalCharacters = 15 };
		if (Local<INT>(Stack, TEXT("CharacterIndex")) >= OriginalCharacters
			|| Local<BITFIELD>(Stack, TEXT("bUseVariant")) & MaskOf(Stack.Node, TEXT("bUseVariant")))
			*(UBOOL*)Result = 1;
	}
	FIX(IsBotFree)
	{
		FString Name = *(FString*)Stack.Locals;
		if (!Name.Len() && IsKindOf(this, TEXT("BotRosterPanel")))
			Name = Variable<FString>(this, TEXT("LastCharacterName"));
		UClass* const Characters = FindObject<UClass>(NULL, TEXT("Engine.CharacterInformation"));
		if (Name.Len() && Characters)
			for (const FString& Bot : Variable<TArray<FString>>(Characters->GetDefaultObject(), TEXT("BotNames")))
				if (Bot == Name)
				{
					*(UBOOL*)Result = 1;
					return;
				}
		RunOld(Stack, Result);
	}

	// What is known of a new game has room for the names of two players. Those of the others are kept with the options of
	// their players, and the functions find them in the place of the second one.
	enum { NamedPlayers = 2, MostPlayers = 4 };
	FIX(VerifyPlayer)
	{
		const INT Player = OutLocal<INT>(Stack, TEXT("PlayerIndex"));
		if (Player < NamedPlayers || Player >= MostPlayers)
			RunOld(Stack, Result);
	}
	// Menus remember what two players have marked. On a page for more of them the third and the fourth share it with the
	// second one. Pages where all choose at the same time keep it themselves.
	FIX(FocusOfPlayer)
	{
		INT& Player = Local<INT>(Stack, TEXT("Index"));
		Player = Min<INT>(Player, NamedPlayers - 1);
		RunOld(Stack, Result);
	}
	FIX(SetFocusOfPlayer)
	{
		FString& Player = Local<FString>(Stack, TEXT("PlayerIndexString"));
		if (!Player.Len() && Ask<INT>(this, TEXT("GetPlayerIndex")) >= NamedPlayers)
			Player = FString::Printf(TEXT("%i"), NamedPlayers - 1);
		RunOld(Stack, Result);
	}
	FIX(FurtherPlayerName)
	{
		INT& Player = Local<INT>(Stack, TEXT("PlayerIndex"));
		const UBOOL bKeyed = FindField<UProperty>(Stack.Node, TEXT("k")) != NULL;
		if (Player < NamedPlayers || Player >= MostPlayers || (bKeyed && appStricmp(*Local<FString>(Stack, TEXT("k")), TEXT("Name"))))
		{
			RunOld(Stack, Result);
			return;
		}
		UGameStartInfoBase* const Start = (UGameStartInfoBase*)this;
		auto FindName = [Start](INT Owner)
		{
			INT i = 0;
			while (i < Start->URLInformation.Num() && (Start->URLInformation(i).PlayerIndex != Owner || Start->URLInformation(i).Key != TEXT("PlayerName")))
				i++;
			return i;
		};
		const INT Owner = Player;
		FString& Place = Start->PlayerName[NamedPlayers - 1];
		const FString Kept = Place;
		INT Entry = FindName(Owner);
		Place = Entry < Start->URLInformation.Num() ? *Start->URLInformation(Entry).Value : TEXT("");
		Player = NamedPlayers - 1;
		RunOld(Stack, Result);
		Entry = FindName(Owner);
		if (Entry == Start->URLInformation.Num() && Place.Len())
		{
			Start->URLInformation.AddZeroed();
			Start->URLInformation(Entry).Key = TEXT("PlayerName");
			Start->URLInformation(Entry).PlayerIndex = Owner;
		}
		if (Entry < Start->URLInformation.Num())
			Start->URLInformation(Entry).Value = Place;
		Place = Kept;
	}

	// Without a connection the way back to the menu may fail, and the message was hidden for good.
	FIX(FailureOpened)
	{
		RunOld(Stack, Result);
		if (!IsSet(this, TEXT("bVisible")))
			Call(this, TEXT("SetTimer"), 0.2f);
	}
	FIX(FailureTimer)
	{
		Call(this, TEXT("Show"));
	}
	FIX(FailureClicked)
	{
		RunOld(Stack, Result);
		if (!*(UBOOL*)Result || Variable<FLOAT>(this, TEXT("TimerCountdown")) > 0.f)
			return;
		UObject* const Controller = Variable<UObject*>(this, TEXT("Controller"));
		Call(Controller, TEXT("Disconnect"));
		Call(this, TEXT("Hide"));
		Call(Controller, TEXT("RemoveMenu"), (UObject*)this, (BITFIELD)0, (BITFIELD)1);
	}

	// Whoever has lost their gamepad may be gone themselves when the message comes.
	FIX(GamepadLost)
	{
		RunOld(Stack, Result);
		FScriptDelegate& OnOpen = Variable<FScriptDelegate>(this, TEXT("__OnOpen__Delegate"));
		OnOpen.Object = this;
		OnOpen.FunctionName = TEXT("InternalOnOpen");
	}
	FIX(GamepadLostOpened)
	{
		UObject* const Controller = Variable<UObject*>(this, TEXT("Controller"));
		const BYTE Port = Variable<BYTE>(this, TEXT("ControllerPort"));
		for (INT i = 0; i < Ask<INT>(Controller, TEXT("GetViewportCount"), (BITFIELD)1); i++)
		{
			UPlayer* const Player = Cast<UPlayer>(Ask<UObject*>(Controller, TEXT("GetViewport"), i));
			if (Player && Player->GetGamepadID() == Port)
				return;
		}

		const BYTE Mask = Variable<BYTE>(this, TEXT("ControllerMask")) & ~(1 << Port);
		Variable<BYTE>(Controller, TEXT("ControllerMask")) = Mask ? Mask : 255;
		FScriptDelegate& OnCanClose = Variable<FScriptDelegate>(this, TEXT("__OnCanClose__Delegate"));
		OnCanClose.Object = NULL;
		OnCanClose.FunctionName = NAME_None;
		Call(this, TEXT("CloseMenu"), (BITFIELD)1);
	}
	FIX(LoadGameTypes)
	{
		RunOld(Stack, Result);
		UObject* const List = Variable<UObject*>(this, TEXT("li_Games"));
		UFunction* const Add = List ? List->FindFunction(TEXT("Add")) : NULL;
		const TArray<FModGameType>& Types = ModGameTypes();
		for (INT Index = 0; Add && Index < Types.Num(); ++Index)
		{
			struct { FString Item; UObject* Object; FString Extra; } Parms;
			check(Add->ParmsSize <= (INT)sizeof(Parms));
			Parms.Item = Types(Index).Name;
			Parms.Object = NULL;
			Parms.Extra = FString::Printf(TEXT("%i"), GameTypesOfGame + Index);
			List->ProcessEvent(Add, &Parms);
		}
	}

	// The profile has rules for the modes of the game. Those of a mod are added when they are first asked for.
	FIX(ValidGameIndex)
	{
		const INT Index = *(INT*)Stack.Locals;
		const TArray<FModGameType>& Types = ModGameTypes();
		if (Index >= GameTypesOfGame && Index - GameTypesOfGame < Types.Num())
		{
			UPlayerProfile* const Profiles[] = { (UPlayerProfile*)(UObject*)this, (UPlayerProfile*)GetClass()->GetDefaultObject() };
			for (INT Which = 0; Which < ARRAY_COUNT(Profiles); ++Which)
			{
				TArray<FGameConfiguration>& Rules = Profiles[Which]->GameRules;
				while (Rules.Num() >= GameTypesOfGame && Rules.Num() <= Index)
				{
					// Like DeathMatch, but with the limits that the mode itself starts with.
					FGameConfiguration Added = Rules(1);
					const FString& ClassName = Types(Rules.Num() - GameTypesOfGame).ClassName;
					if (UClass* const Mode = UObject::StaticLoadClass(UObject::StaticClass(), NULL, *ClassName, NULL, LOAD_NoWarn | LOAD_Quiet, NULL))
					{
						UObject* const Defaults = Mode->GetDefaultObject();
						Added.GoalScore = Variable<INT>(Defaults, TEXT("GoalScore"));
						Added.TimeLimit = Variable<INT>(Defaults, TEXT("TimeLimit"));
					}
					Rules.AddItem(Added);
				}
			}
		}
		RunOld(Stack, Result);
	}

	// The fourth field of a mutator is the unlock that it needs. A mutator of a mod that names none is open, not the first unlock.
	FIX(OpenModMutators)
	{
		RunOld(Stack, Result);
		UClass* const Mutator = FindObject<UClass>(NULL, TEXT("Engine.Mutator"));
		UArrayProperty* const List = FindField<UArrayProperty>(GetClass(), TEXT("Mutators"));
		UStructProperty* const Record = List ? Cast<UStructProperty>(List->Inner) : NULL;
		if (!Mutator || !Record)
			return;
		TArray<FRegistryObjectInfo> Entries;
		UObject::GetRegistryObjects(Entries, UClass::StaticClass(), Mutator, 0);
		FArray& Mutators = Variable<FArray>(this, TEXT("Mutators"));
		for (INT Index = 0; Index < Entries.Num(); ++Index)
		{
			FString Rest = Entries(Index).Description;
			for (INT Field = 0; Field < 3; ++Field)
			{
				const INT End = Rest.InStr(TEXT("|"));
				Rest = End < 0 ? FString() : Rest.Mid(End + 1);
			}
			if (Rest.Len())
				continue;
			for (INT Which = 0; Which < Mutators.Num(); ++Which)
			{
				void* const Element = (BYTE*)Mutators.GetData() + Which * List->Inner->ElementSize;
				if (!appStricmp(*Variable<FString>(Record->Struct, Element, TEXT("ClassName")), *Entries(Index).Object))
					Variable<INT>(Record->Struct, Element, TEXT("UnlockIndex")) = -1;
			}
		}
	}

	// The game writes an underscore for every space of a name. A bot keeps its spaces, as its portrait is looked up by them.
	FIX(KeepBotName)
	{
		UObject* const Other = Local<UObject*>(Stack, TEXT("Other"));
		const FString Wanted = Local<FString>(Stack, TEXT("S")).Left(20);
		RunOld(Stack, Result);
		if (!Other || Other->IsA(APlayerController::StaticClass()))
			return;
		UObject* const Info = Variable<UObject*>(Other, TEXT("PlayerReplicationInfo"));
		if (!Info)
			return;
		FString Underscored = Wanted;
		for (TCHAR* Letter = (TCHAR*)*Underscored; *Letter; ++Letter)
			if (*Letter == ' ')
				*Letter = '_';
		FString& Name = Variable<FString>(Info, TEXT("PlayerName"));
		if (Name == Underscored)
			Name = Wanted;
	}

	// The number of players is placed by where the text was drawn last, which is off the panel while it slides in.
	FIX(PlaceMaxPlayers)
	{
		UObject* const Text = Variable<UObject*>(this, TEXT("lb_Text"));
		if (Text)
			static_cast<UGUIComponent*>(Text)->UpdateBounds();
		RunOld(Stack, Result);
	}

	#undef FIX
};

}

/*-----------------------------------------------------------------------------
	The list.
-----------------------------------------------------------------------------*/

#define FIX(Path, Name)		{TEXT(Path), (Native)&FFixes::Name, 0}
#define FIX_NEW(Path, Name)	{TEXT(Path), (Native)&FFixes::Name, 1}

static const FScriptFix Fixes[] =
{
	FIX("Engine.PlayerController.RoundIntermission.EndState", EndIntermission),
	FIX("Engine.PlayerController.ClientSetHUD", ClientSetHUD),
	FIX("Engine.PlayerController.ReceivedViewport", ReceivedViewport),
	FIX("Engine.CharacterInformation.FindComboIndex", FindComboIndex),
	FIX("Engine.CharacterInformation.GetCharacterIndex", CharacterByName),
	FIX("Engine.CharacterInformation.GetCharacterName", CharacterByNumber),
	FIX("Engine.CharacterInformation.GetCharacterClass", CharacterByNumber),
	FIX("Engine.CharacterInformation.GetCharacterIconNameAt", CharacterByNumber),
	FIX("Engine.CharacterInformation.GetCharacterIconAtIndex", CharacterByNumber),
	FIX("Engine.CharacterInformation.GetCharacterMovieName", CharacterByNumber),
	FIX("Engine.CharacterInformation.GetCharacterMovie", CharacterByNumber),
	FIX("Engine.CharacterInformation.GetCharacterPortraitNameAt", CharacterByNumber),
	FIX("Engine.CharacterInformation.GetCharacterStaticPortrait", TallPortrait),
	FIX("Engine.CharacterInformation.GetCharacterComboListAt", CharacterByNumber),
	FIX("Engine.CharacterInformation.GetCharacterCombosAt", CharacterByNumber),
	FIX("Engine.CharacterInformation.GetDefensiveComboIndex", CharacterByNumber),
	FIX("Engine.CharacterInformation.GetOffensiveComboIndex", CharacterByNumber),
	FIX("Engine.CharacterInformation.GetCharacterBio", CharacterByNumber),
	FIX("Engine.CharacterInformation.GetCharacterHint", CharacterByNumber),
	FIX("Engine.CharacterInformation.GetCharacterVitals", CharacterByNumber),
	FIX("Engine.CharacterInformation.GetCharacterRaceIndex", CharacterByNumber),
	FIX("Engine.CharacterInformation.GetCharacterMeleeIndex", CharacterByNumber),
	FIX("GUI.GUIController.GetFocusedControlAt", FocusOfPlayer),
	FIX("GUI.GUIController.SetFocusedControlAt", FocusOfPlayer),
	FIX("GUI.GUIMultiComponent.SetFocusedControl", SetFocusOfPlayer),
	FIX("GUI.GameStartInfo.VerifyPlayerIndex", VerifyPlayer),
	FIX("Engine.GameStartInfoBase.GetName", FurtherPlayerName),
	FIX("Engine.GameStartInfoBase.HasURLKeyValue", FurtherPlayerName),
	FIX("Engine.GameStartInfoBase.GetURLKeyValue", FurtherPlayerName),
	FIX("Engine.GameStartInfoBase.SetURLKeyValue", FurtherPlayerName),
	FIX("Engine.GameStartInfoBase.RemoveURLKeyValue", FurtherPlayerName),
	FIX("UnrealGame.DeathMatch.EndGame", EndGame),

	FIX("UCGameplay.UCPawn.AnimateStanding", AnimateStanding),
	FIX("UCGameplay.UCPawn.LoopIfNeeded", LoopIfNeeded),
	FIX("UCGameplay.UCPlayerController.SetThirdCam", SetThirdCam),
	FIX("UCGameplay.UCWeap_Melee.BusyShieldOn.EndState", EndShield),
	FIX("UCGameplay.UCWeap_Melee.BusyShieldOn.HitWall", ShieldHitsWall),
	FIX("UCGameplay.CTFFlag.home.CheckTouching", TakeFlagAtHome),
	FIX("UCGameplay.OverflowBall.PostBeginPlay", StartBall),
	FIX("UCInventory.UCWeap_SniperRifle.ServerSetZoomLevel", ServerSetZoomLevel),
	FIX("UCMutators.GameRules_WeaponMaster.ScoreKill", ScoreKill),
	FIX_NEW("UCMutators.MutRadioactive.Reset", ResetRadioactive),
	FIX_NEW("UCMutators.WeaponMasterReplicationInfo.Reset", ResetWeaponMaster),

	FIX("UCMenu.Arena_PanelMain.LoadGameTypes", LoadGameTypes),
	FIX("Engine.PlayerProfile.ValidGameIndex", ValidGameIndex),
	FIX("UnrealGame.DeathMatch.ChangeName", KeepBotName),
	FIX("UCMenu.DescriptionPanel.PreDrawMaxPlayers", PlaceMaxPlayers),
	FIX("GUI.GUIController.SetMutatorList", OpenModMutators),
	FIX("GUI.GUIController.InitializeController", InitializeController),
	FIX("GUI.GUIController.SetProfilePlayerName", NamePlayer),
	FIX("UCMenu.UC2Arena_Character.InternalOnReopened", CharacterReopened),
	FIX("UCMenu.UC2Arena_PageBase.BClicked", ArenaBack),
	FIX("UCMenu.UC2PageBase.ValidCharacterIndex", IsCharacterFree),
	FIX("UCMenu.UC2Arena_BotConfig.ValidCharacter", IsBotFree),
	FIX("UCGameplay.UCRoster.GetRosterEntry", PickBot),
	FIX("UCMenu.BotRosterPanel.ValidCharacter", IsBotFree),
	FIX("UCMenu.UC2MidGame_Character.RefreshList", FillCharacterPage),
	FIX("UCMenu.ConnectionFailureMenu.InternalOnOpen", FailureOpened),
	FIX_NEW("UCMenu.ConnectionFailureMenu.Timer", FailureTimer),
	FIX("UCMenu.ConnectionFailureMenu.MessageBoxClicked", FailureClicked),
	FIX("UCMenu.ControllerRemovedMenu.Opened", GamepadLost),
	FIX_NEW("UCMenu.ControllerRemovedMenu.InternalOnOpen", GamepadLostOpened),
};

UBOOL ApplyScriptFix(const FScriptFix& Fix)
{
	guard(ApplyScriptFix);
	UFunction* Function = FindObject<UFunction>(NULL, Fix.Path);
	if (!Function && Fix.IsNew)
	{
		FString Owner, Name;
		verify(FString(Fix.Path).Split(TEXT("."), &Owner, &Name, 1));
		UClass* const Class = FindObject<UClass>(NULL, *Owner);
		if (!Class)
			return 0;
		Function = new(Class, *Name, RF_Public) UFunction(FindField<UFunction>(Class, *Name));
		Function->FunctionFlags = FUNC_Defined | FUNC_Event | FUNC_Public;
		Function->FriendlyName = Function->GetFName();
		Function->ReturnValueOffset = MAXWORD;
		Function->Next = Class->Children;
		Class->Children = Function;
		Class->FuncMap.Set(Function->GetFName(), Function);
	}
	if (!Function)
		return 0;
	Function->Func = Fix.Handler;
	return 1;
	unguardf((TEXT("(%s)"), Fix.Path));
}

// A flag at home looks after a moment who stands there. The time is the only operand of the first instruction, a native function.
static void WaitForFlag(FLOAT Seconds)
{
	UState* const Home = FindObject<UState>(NULL, TEXT("UCGameplay.CTFFlag.home"));
	if (Home && Home->Script.Num() > 7 && Home->Script(0) >= EX_ExtendedNative && Home->Script(0) < EX_FirstNative && Home->Script(2) == EX_FloatConst)
		appMemcpy(&Home->Script(3), &Seconds, sizeof(Seconds));
}

void ApplyScriptFixes()
{
	guard(ApplyScriptFixes);
	WaitForFlag(0.1f);
	GArrayOverflow = &ModGameTypeElement;
	for (const FScriptFix& Fix : Fixes)
		ApplyScriptFix(Fix);
	unguard;
}
