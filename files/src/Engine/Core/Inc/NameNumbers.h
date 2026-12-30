// The numbers of the names in NameList.h. The names themselves are in Names.h.
#ifndef AVARIS_NAME_NUMBERS_H
#define AVARIS_NAME_NUMBERS_H

enum EName
{
#define NAME(Number, Text) NAME_##Text = Number,
#define WORD(Number, Text) NAME_##Text = Number,
#include "NameList.h"
#undef NAME
#undef WORD

	// The probes. The end is not one of them.
	NAME_PROBEMIN = NAME_Spawned,
	NAME_PROBEMAX = NAME_All + 1,
};

#endif
