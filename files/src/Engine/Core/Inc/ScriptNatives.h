// For the files that define the instructions of script and the native functions of Object.
#pragma once

// An instruction or function that takes care of its operands itself.
#define SCRIPT_CODE(Number, Name) \
	IMPLEMENT_FUNCTION(UObject, Number, exec##Name) \
	void UObject::exec##Name(FFrame& Stack, RESULT_DECL)

// A native function that is only an expression: its number, name, type and parameters. A parameter of type T& belongs to the
// caller and can change, one of type FFrame& gives the machine.
#define SCRIPT_FUNCTION(Number, Name, Type, Parms, ...) \
	static Type Name##Value Parms { return __VA_ARGS__; } \
	SCRIPT_CODE(Number, Name) { CallNative<true, Name##Value>(Stack, Result); }

// The same for ECastToken.
#define SCRIPT_CAST(Number, Name, Type, Parms, ...) \
	static Type Name##Value Parms { return __VA_ARGS__; } \
	SCRIPT_CODE(INDEX_NONE, Name) { CallNative<false, Name##Value>(Stack, Result); } \
	static BYTE Name##Registered = GRegisterCast(Number, intUObjectexec##Name);

/*-----------------------------------------------------------------------------
	Parameters by their type.
-----------------------------------------------------------------------------*/

template <class T> struct TNativeParm
{
	std::remove_const_t<T> Value;
	TNativeParm(FFrame& Stack) : Value()		{ Stack.Step(Stack.Object, &Value); }
	T& Get()									{ return Value; }
};
template <class T> struct TNativeParm<const T&> : TNativeParm<T>
{
	using TNativeParm<T>::TNativeParm;
};
template <class T> struct TNativeParm<T&>
{
	T	Value;
	T*	Place;
	TNativeParm(FFrame& Stack) : Value()		{ Place = NextReference<T>(Stack, &Value); }
	T& Get()									{ return *Place; }
};
template <> struct TNativeParm<FFrame&>
{
	FFrame& Stack;
	TNativeParm(FFrame& InStack) : Stack(InStack) {}
	FFrame& Get()								{ return Stack; }
};

// All of them, read one after the other. The number tells two of the same type apart.
template <size_t Index, class T> struct TNumberedParm : TNativeParm<T>
{
	using TNativeParm<T>::TNativeParm;
};
template <class TIndices, class... T> struct TNativeParms;
template <size_t... Index, class... T> struct TNativeParms<std::index_sequence<Index...>, T...> : TNumberedParm<Index, T>...
{
	TNativeParms(FFrame& Stack) : TNumberedParm<Index, T>(Stack)... {}

	template <class TResult> TResult Call(TResult (*Function)(T...))
	{
		return Function(TNumberedParm<Index, T>::Get()...);
	}
};

template <bool HasEnd, class TResult, class... T> inline void CallWithParms(TResult (*Function)(T...), FFrame& Stack, RESULT_DECL)
{
	TNativeParms<std::index_sequence_for<T...>, T...> Parms(Stack);
	if (HasEnd)
		P_FINISH;
	if constexpr (std::is_void_v<TResult>)
		Parms.Call(Function);
	else
		*(TResult*)Result = Parms.Call(Function);
}
// The function is known to the compiler here, so that nothing is called for a small one.
template <bool HasEnd, auto Function> inline void CallNative(FFrame& Stack, RESULT_DECL)
{
	CallWithParms<HasEnd>(Function, Stack, Result);
}

// Divisions by zero give zero and a warning.
template <class T, class TDivisor> T DivideOrWarn(FFrame& Stack, const T& A, TDivisor B, const T& Zero)
{
	if (B != 0)
		return A / B;
	if (GLineNumber != INDEX_NONE)
		Stack.Logf(NAME_ScriptWarning, TEXT("Divide by zero on line %d"), GLineNumber);
	else
		Stack.Logf(NAME_ScriptWarning, TEXT("Divide by zero"));
	return Zero;
}
