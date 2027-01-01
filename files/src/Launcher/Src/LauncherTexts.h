// The texts of the window before the game, in the languages of the game. All of them are UTF-8.
#pragma once

#include <string>
#include <vector>

struct FLauncherLanguage
{
	const char	*Code, *Title;		// As in the settings of the game, "int" for English.
};
const std::vector<FLauncherLanguage>& GetLauncherLanguages();

const char* GetLauncherLanguage();
void SetLauncherLanguage( const char* Code );		// English if there is none of that name.
// The one that the system prefers.
const char* FindSystemLanguage();

// The text in the current language. English if it has none.
const char* Tr( const char* English );
// The same with %s in it, for each of which there is a value.
std::string Tr( const char* English, const std::vector<std::string>& Values );
