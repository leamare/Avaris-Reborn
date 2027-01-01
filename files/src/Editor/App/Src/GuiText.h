// The engine has one byte for each letter, the interface shows UTF-8.
#pragma once

#include <string>

#include "Engine.h"

std::string ToUtf8(const std::string& Text);
std::string FromUtf8(const char* Text);		// Letters that the language of the game does not have become question marks.
