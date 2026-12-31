// How bones move the vertices of a mesh, as one list of numbers.
//
// For each vertex that is drawn it has one number for each bone, and the place on the texture. The bits of such a number:
//   0..11	the bone, times 6
//   0..27	the weight. It takes the bits of the bone with it, they are too small to matter.
//   28..30	how many bones there are for the vertex, less one. Only in the first number.
//   31		other vertices need the result as well. Only in the first number.
// A vertex that only takes the result of another one has one number instead: which result, times 6.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

const DWORD SKIN_Keep	= 0x80000000;
const DWORD SKIN_Again	= 0xf0000000;
const DWORD SKIN_End	= 0xffffffff;

inline INT SkinInfluences(DWORD First)		{ return (First >> 28 & 7) + 1; }
inline INT SkinBone(DWORD Word)				{ return (Word & 0xfff) / 6; }
inline FLOAT SkinWeight(DWORD Word)			{ return (INT)(Word & 0x0fffffff) * (1.f / (65535.f * 4096.f)); }
