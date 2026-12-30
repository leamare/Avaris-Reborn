// The shapes that a mouth makes for the sounds of a language. The names are the usual ones of lip sync programs.

#pragma once

enum EViseme
{
	VIS_aa,		// "father", "cat", "cut"
	VIS_E,		// "bed", "bird"
	VIS_I,		// "see", "sit"
	VIS_O,		// "law", "go"
	VIS_U,		// "food", "we"
	VIS_PP,		// "p", "b", "m": the lips are closed
	VIS_SS,		// "s", "z", "sh"
	VIS_TH,		// "th"
	VIS_DD,		// "t", "d"
	VIS_FF,		// "f", "v"
	VIS_kk,		// "k", "g"
	VIS_nn,		// "n", "ng"
	VIS_RR,		// "r", "l"
	VIS_CH,		// "ch", "j"
	VIS_sil,	// Silence.
	VIS_Count
};
