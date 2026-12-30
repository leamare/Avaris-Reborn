// Where profiles are kept: Profiles/<name>/AVARIS_PROFILE.PRO next to the settings.
#pragma once

class ENGINE_API ULoadSaveManager : public USubsystem
{
	DECLARE_CLASS(ULoadSaveManager, USubsystem, CLASS_Transient, Engine)
	NO_DEFAULT_CONSTRUCTOR(ULoadSaveManager)

public:
	virtual void Init(UClient* Client);
	void Destroy();
	UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar)		{ return 0; }

	// What the profile of a player is. Mods may have their own class.
	UClass* GetProfileClass() const		{ return ProfileClass; }

	// The object has to be of the same class as the saved one. If the file is damaged it stays as it was.
	virtual UBOOL LoadGameObject(const FString& Name, UObject* Object);
	virtual UBOOL SaveGameObject(const FString& Name, UObject* Object);
	virtual UBOOL DeleteGameObject(const FString& Name);
	virtual UBOOL ListGameObjects(TArray<FString>& Names);

private:
	UClass*	ProfileClass;
};
