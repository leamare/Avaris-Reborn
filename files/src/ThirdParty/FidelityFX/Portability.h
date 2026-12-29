// Included ahead of the files of the SDK: what they take from the Microsoft library, for the two byte wchar_t this
// project is compiled with.
#pragma once

#ifndef _WIN32
#include <cfloat>
#include <cstddef>
#include <cstring>
#include <cwchar>

#define _countof(Array) (sizeof(Array) / sizeof((Array)[0]))
#define wcscmp FfxWideCompare

inline int FfxWideCompare(const wchar_t* A, const wchar_t* B)
{
	while (*A && *A == *B)
		++A, ++B;
	return int(*A) - int(*B);
}

template <size_t Size>
inline int wcscpy_s(wchar_t (&Target)[Size], const wchar_t* Source)
{
	size_t Index = 0;
	for (; Index + 1 < Size && Source[Index]; ++Index)
		Target[Index] = Source[Index];
	Target[Index] = 0;
	return 0;
}
#endif

#include <FidelityFX/host/ffx_util.h>
