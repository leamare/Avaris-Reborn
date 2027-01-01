// Texts in the language of the player. Those of a package Game are in Game.int, Game.fra and so on.
#include "CorePrivate.h"

// The names of maps are translated like everything else, unless the player wants them in English.
static UBOOL IsMapName(const TCHAR* Section, const TCHAR* Key, const TCHAR* Package)
{
	const TCHAR* const Dash = appStrchr(Package, '-');
	return Dash && Dash[1] && !appStricmp(Key, TEXT("Title")) && (!appStrnicmp(Section, TEXT("LevelInfo"), 9) || !appStricmp(Section, TEXT("LevelSummary")));
}

static UBOOL WantsTranslatedMapNames()
{
	UBOOL Wanted = 1;
	GConfig->GetBool(TEXT("Engine.Engine"), TEXT("TranslateMapNames"), Wanted);
	return Wanted;
}

// Texts that a language does not have are taken in English. Without them, an optional one is empty, and another one says
// what is missing.
UBOOL LocalizePropertyValue(const TCHAR* Section, const TCHAR* Key, const TCHAR* Package, TCHAR* Result, INT Size, const TCHAR* Language, UBOOL Optional)
{
	guard(LocalizePropertyValue);
	// Errors at the start.
	if (!GIsStarted || !GConfig)
	{
		appStrncpy(Result, Key, Size);
		return 1;
	}
	const UBOOL MapName = IsMapName(Section, Key, Package);
	if ((!MapName || WantsTranslatedMapNames()) &&
		GConfig->GetString(Section, Key, Result, Size, *FString::Printf(TEXT("%s%s.%s"), UObject::GetLocalizationFolder(), Package, Language)))
		return 1;
	if (appStricmp(UObject::GetLanguage(), TEXT("int")) &&
		GConfig->GetString(Section, Key, Result, Size, *FString::Printf(TEXT("%s%s.int"), UObject::GetDefaultLocalizationFolder(), Package)))
		return 1;

	// Maps of others often have no texts. DM-Deck is Deck then.
	if (MapName && !appStricmp(Section, TEXT("LevelSummary")))
	{
		appStrncpy(Result, appStrchr(Package, '-') + 1, Size);
		for (TCHAR* Letter = Result; *Letter; ++Letter)
			if (*Letter == '_')
				*Letter = ' ';
		return 1;
	}

	*Result = 0;
	if (!Optional)
	{
		debugf(NAME_Localization, TEXT("No localization: %s.%s.%s (%s)"), Package, Section, Key, Language);
		appSnprintf(Result, Size, TEXT("<?%s?%s.%s.%s?>"), Language, Package, Section, Key);
	}
	return 0;
	unguard;
}

const TCHAR* Localize(const TCHAR* Section, const TCHAR* Key, const TCHAR* Package, const TCHAR* Language, UBOOL Optional)
{
	TCHAR* const Result = appStaticString1024();
	LocalizePropertyValue(Section, Key, Package, Result, 1024, Language, Optional);
	return Result;
}
const TCHAR* LocalizeError(const TCHAR* Key, const TCHAR* Package, const TCHAR* Language)
{
	return Localize(TEXT("Errors"), Key, Package, Language);
}
const TCHAR* LocalizeProgress(const TCHAR* Key, const TCHAR* Package, const TCHAR* Language)
{
	return Localize(TEXT("Progress"), Key, Package, Language);
}
const TCHAR* LocalizeQuery(const TCHAR* Key, const TCHAR* Package, const TCHAR* Language)
{
	return Localize(TEXT("Query"), Key, Package, Language);
}
const TCHAR* LocalizeGeneral(const TCHAR* Key, const TCHAR* Package, const TCHAR* Language)
{
	return Localize(TEXT("General"), Key, Package, Language);
}
