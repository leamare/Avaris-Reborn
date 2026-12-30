// Small functions for values of any type, and the hashes that maps use.
#pragma once

#define ARRAY_COUNT(array)			(sizeof(array) / sizeof((array)[0]))
#define STRUCT_OFFSET(type, member)	((INT)__builtin_offsetof(type, member))

template <class T> inline T Abs(const T Value)							{ return Value < (T)0 ? -Value : Value; }
template <class T> inline T Sgn(const T Value)							{ return (T)((Value > 0) - (Value < 0)); }
template <class T> inline T Max(const T A, const T B)					{ return A >= B ? A : B; }
template <class T> inline T Min(const T A, const T B)					{ return A <= B ? A : B; }
template <class T> inline T Max3(const T A, const T B, const T C)		{ return Max(Max(A, B), C); }
template <class T> inline T Min3(const T A, const T B, const T C)		{ return Min(Min(A, B), C); }
template <class T> inline T Square(const T Value)						{ return Value * Value; }

// Gives High when the borders are the wrong way round.
template <class T> inline T Clamp(const T Value, const T Low, const T High)
{
	if (Value < Low)
		return Low;
	return Value < High ? Value : High;
}

template <class T> inline T Lerp(const T& From, const T& To, FLOAT Alpha)	{ return (T)(From + Alpha * (To - From)); }

template <class T> inline void Exchange(T& A, T& B)
{
	T Old(std::move(A));
	A = std::move(B);
	B = std::move(Old);
}

// The next multiple of a power of two, for numbers and for addresses.
template <class T> inline T Align(const T Value, INT Alignment)
{
	const UPTRINT Mask = (UPTRINT)Alignment - 1;
	return (T)(((UPTRINT)Value + Mask) & ~Mask);
}

inline DWORD GetTypeHash(const BYTE Value)			{ return Value; }
inline DWORD GetTypeHash(const SBYTE Value)			{ return Value; }
inline DWORD GetTypeHash(const _WORD Value)			{ return Value; }
inline DWORD GetTypeHash(const SWORD Value)			{ return Value; }
inline DWORD GetTypeHash(const INT Value)			{ return Value; }
inline DWORD GetTypeHash(const DWORD Value)			{ return Value; }
inline DWORD GetTypeHash(const QWORD Value)			{ return (DWORD)Value ^ (DWORD)(Value >> 32) * 31; }
inline DWORD GetTypeHash(const SQWORD Value)		{ return GetTypeHash((QWORD)Value); }
inline DWORD GetTypeHash(const TCHAR* Text)			{ return appStrihash(Text); }
