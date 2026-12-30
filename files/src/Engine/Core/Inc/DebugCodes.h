// The marks that the compiler leaves in the script for a debugger.
#pragma once

#define DEBUG_CODES(CODE) \
	CODE(Let,				0x00) CODE(SimpleIf,			0x01) CODE(Switch,			0x02) CODE(While,			0x03) \
	CODE(Assert,			0x04) CODE(Return,				0x10) CODE(ReturnNothing,	0x11) \
	CODE(NewStack,			0x20) CODE(NewStackLatent,		0x21) CODE(NewStackLabel,	0x22) CODE(NewStackState,	0x23) \
	CODE(PrevStack,			0x30) CODE(PrevStackLatent,		0x31) CODE(PrevStackLabel,	0x32) CODE(PrevStackState,	0x33) \
	CODE(EFP,				0x40) CODE(EFPOper,				0x41) CODE(EFPIter,			0x42) \
	CODE(ForInit,			0x50) CODE(ForEval,				0x51) CODE(ForInc,			0x52) \
	CODE(BreakLoop,			0x60) CODE(BreakFor,			0x61) CODE(BreakForEach,	0x62) CODE(BreakSwitch,		0x63) \
	CODE(ContinueLoop,		0x70) CODE(ContinueForeach,		0x71) CODE(ContinueFor,		0x72)

enum EDebugInfo
{
#define CODE(Name, Number) DI_##Name = Number,
	DEBUG_CODES(CODE)
#undef CODE
};

// NULL if there is no such mark.
inline const TCHAR* GetOpCodeName(BYTE Number)
{
	switch (Number)
	{
#define CODE(Name, Number) case Number: return TEXT(#Name);
		DEBUG_CODES(CODE)
#undef CODE
	}
	return NULL;
}
