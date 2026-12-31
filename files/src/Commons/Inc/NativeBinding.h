// Connects the scripts with ordinary C++ functions. A native function takes its arguments as parameters of their own
// types instead of reading them one by one from the bytecode:
//
//	void UExample::Draw(UCanvas* Canvas, FLOAT X, Script::Optional<FLOAT> Scale, FVector& Size);
//	SCRIPT_NATIVE(UExample, Draw)		// Defines UExample::execDraw, which the class has to declare.
//
// A reference is an "out" parameter. Event() is the other direction: it calls a function of the scripts.
#pragma once

#include <new>
#include <type_traits>
#include <utility>

namespace Script
{

// A parameter that the caller may leave out.
template<class T> struct Optional
{
	T		Value;
	UBOOL	Given;

	Optional() : Value(), Given(0)	{}
	Optional(const T& InValue, UBOOL InGiven = 1) : Value(InValue), Given(InGiven)	{}

	T Or(const T& Default) const	{ return Given ? Value : Default; }
};

// A static array as a parameter.
template<class T, INT Count> struct TArrayOf
{
	T Values[Count];

	TArrayOf() : Values()			{}
	TArrayOf(const T* From)			{ for (INT Index = 0; Index < Count; ++Index) Values[Index] = From[Index]; }
};

namespace Detail
{

// Zero if the script gives nothing. The constructors of vectors and their like leave them as they are.
template<class T> struct TValue
{
	T Value;

	TValue() : Value()
	{
		if constexpr (std::is_trivially_destructible<T>::value)
			appMemzero((void*)&Value, sizeof(T));
	}
};
template<> struct TValue<FName>				{ FName Value; TValue() : Value(NAME_None) {} };

// The next argument in the bytecode.
template<class T> struct TArgument : TValue<typename std::decay<T>::type>
{
	explicit TArgument(FFrame& Stack)		{ Stack.Step(Stack.Object, &this->Value); }
	T& Get()								{ return this->Value; }
};

template<class T> struct TArgument<const T&> : TArgument<T>
{
	using TArgument<T>::TArgument;
};

// Refers to the variable of the caller, or to a place of its own if the expression is not a variable.
template<class T> struct TArgument<T&> : TValue<T>
{
	T* Variable;

	explicit TArgument(FFrame& Stack)
	{
		GPropAddr = NULL;
		Stack.Step(Stack.Object, &this->Value);
		if (GPropObject)
			GPropObject->NetDirty(GProperty);
		Variable = GPropAddr ? (T*)GPropAddr : &this->Value;
	}
	T& Get()								{ return *Variable; }
};

template<class T> struct TArgument<Optional<T> > : TValue<T>
{
	UBOOL Given;

	explicit TArgument(FFrame& Stack)
	{
		// Nothing at all is written for the last ones.
		Given = *Stack.Code != EX_Nothing && *Stack.Code != EX_EndFunctionParms;
		Stack.Step(Stack.Object, &this->Value);
	}
	Optional<T> Get()						{ return Optional<T>{ this->Value, Given }; }
};

// Not an argument: for functions that write to the log where in the scripts they were called.
template<> struct TArgument<FFrame&>
{
	FFrame& Stack;

	explicit TArgument(FFrame& InStack) : Stack(InStack)	{}
	FFrame& Get()							{ return Stack; }
};

inline void EndOfArguments(FFrame& Stack)
{
	++Stack.Code;
#ifndef FINAL_RELEASE
	if (Stack.HasCode() && *Stack.Code == EX_DebugInfo)
		Stack.Step(Stack.Object, NULL);
#endif
}

template<class R> struct TReturn
{
	template<class F, class... A> static void Store(void* Result, F&& Function, A&&... Arguments)
	{
		*(typename std::decay<R>::type*)Result = Function(std::forward<A>(Arguments)...);
	}
};
template<> struct TReturn<void>
{
	template<class F, class... A> static void Store(void*, F&& Function, A&&... Arguments)
	{
		Function(std::forward<A>(Arguments)...);
	}
};

// Reads the arguments from the left to the right, then calls the function.
template<class R, class... Unread> struct TReader;

template<class R> struct TReader<R>
{
	template<class F, class... Read> static void Run(FFrame& Stack, void* Result, F& Function, Read&... Arguments)
	{
		EndOfArguments(Stack);
		TReturn<R>::Store(Result, Function, Arguments.Get()...);
	}
};
template<class R, class Next, class... Unread> struct TReader<R, Next, Unread...>
{
	template<class F, class... Read> static void Run(FFrame& Stack, void* Result, F& Function, Read&... Arguments)
	{
		TArgument<Next> Argument(Stack);
		TReader<R, Unread...>::Run(Stack, Result, Function, Arguments..., Argument);
	}
};

template<class C, class Base, class R, class... P> void Invoke(C* Object, R (Base::*Method)(P...), FFrame& Stack, void* Result)
{
	auto Function = [&](auto&&... Arguments) -> R { return (Object->*Method)(std::forward<decltype(Arguments)>(Arguments)...); };
	TReader<R, P...>::Run(Stack, Result, Function);
}
template<class C, class Base, class R, class... P> void Invoke(C* Object, R (Base::*Method)(P...) const, FFrame& Stack, void* Result)
{
	auto Function = [&](auto&&... Arguments) -> R { return (Object->*Method)(std::forward<decltype(Arguments)>(Arguments)...); };
	TReader<R, P...>::Run(Stack, Result, Function);
}
template<class C, class R, class... P> void Invoke(C*, R (*Static)(P...), FFrame& Stack, void* Result)
{
	TReader<R, P...>::Run(Stack, Result, Static);
}

// For a function outside of the class. It gets the object first.
template<class C, class R, class... P> void InvokeFor(C* Object, R (*Function)(C*, P...), FFrame& Stack, void* Result)
{
	auto Bound = [&](auto&&... Arguments) -> R { return Function(Object, std::forward<decltype(Arguments)>(Arguments)...); };
	TReader<R, P...>::Run(Stack, Result, Bound);
}

// The parameters of an event lie one behind the other, aligned like the members of a class of the scripts.
template<class... P> struct TFrame;
template<> struct TFrame<>
{
	static constexpr INT Size(INT Offset)	{ return Offset; }
	TFrame(BYTE*, INT)						{}
};
template<class First, class... Others> struct TFrame<First, Others...>
{
	typedef typename std::decay<First>::type Type;
	static constexpr INT Alignment = alignof(Type) < 4 ? (INT)alignof(Type) : 4;

	static constexpr INT Place(INT Offset)	{ return (Offset + Alignment - 1) & ~(Alignment - 1); }
	static constexpr INT Size(INT Offset)	{ return TFrame<Others...>::Size(Place(Offset) + (INT)sizeof(Type)); }

	First				Source;
	Type*				Value;
	TFrame<Others...>	Next;

	template<class A, class... B> TFrame(BYTE* Frame, INT Offset, A&& Argument, B&&... Arguments)
	:	Source(static_cast<First>(std::forward<A>(Argument)))
	,	Value(::new((void*)(Frame + Place(Offset))) Type(Source))
	,	Next(Frame, Place(Offset) + (INT)sizeof(Type), std::forward<B>(Arguments)...)
	{}
	~TFrame()
	{
		// What the script did to a reference is copied back.
		if constexpr (std::is_lvalue_reference<First>::value && !std::is_const<typename std::remove_reference<First>::type>::value)
			Source = *Value;
		Value->~Type();
	}
};

template<class R, class... P, class F, class... A> R Launch(F&& Run, A&&... Arguments)
{
	if constexpr (std::is_void<R>::value)
	{
		alignas(8) BYTE Memory[TFrame<P...>::Size(0) + 8] = {};
		TFrame<P...> Frame(Memory, 0, std::forward<A>(Arguments)...);
		Run(Memory);
	}
	else
	{
		R Result = R();
		{
			// The result follows the parameters.
			alignas(8) BYTE Memory[TFrame<P..., R&>::Size(0) + 8] = {};
			TFrame<P..., R&> Frame(Memory, 0, std::forward<A>(Arguments)..., Result);
			Run(Memory);
		}
		return Result;
	}
}

} // namespace Detail

// Calls an event of the scripts: Event<FLOAT, AActor*, FVector&>(Object, NAME_Example, Actor, Location). The types are
// those that the script declares, because they decide where it looks for the values. A bool is a BITFIELD.
template<class R, class... P, class... A> R Event(UObject* Object, FName Name, A&&... Arguments)
{
	return Detail::Launch<R, P...>([&](void* Frame) { Object->ProcessEvent(Object->FindFunctionChecked(Name), Frame); }, std::forward<A>(Arguments)...);
}
template<class R, class... P, class... A> R Delegate(UObject* Object, FName Name, FScriptDelegate& Target, A&&... Arguments)
{
	return Detail::Launch<R, P...>([&](void* Frame) { Object->ProcessDelegate(Name, &Target, Frame); }, std::forward<A>(Arguments)...);
}

// For the loop of a script (foreach): runs it once for each time that Next() finds something. The function has to be an
// iterator in the script and takes an FFrame& as its last parameter.
template<class F> void Loop(FFrame& Stack, F&& Next)
{
	PRE_ITERATOR
		if (!Next())
		{
			Stack.Code = &Stack.Node->Script(wEndOffset + 1);
			break;
		}
	POST_ITERATOR
}

// A member of a native class that is read from the configuration. To be called by StaticConstructor.
template<class TProperty, class T> void Setting(UObject* Object, const TCHAR* Name, T& Member, const TCHAR* Category)
{
	new(Object->GetClass(), Name, RF_Public) TProperty(EC_CppProperty, (INT)((BYTE*)&Member - (BYTE*)Object), Category, CPF_Config);
}

// One that has a name for each value.
template<class T> void Setting(UObject* Object, const TCHAR* Name, T& Member, const TCHAR* Category, UEnum* Enum)
{
	new(Object->GetClass(), Name, RF_Public) UByteProperty(EC_CppProperty, (INT)((BYTE*)&Member - (BYTE*)Object), Category, CPF_Config, Enum);
}

} // namespace Script

#define SCRIPT_BODY(cls, func) \
	void cls::exec##func(FFrame& Stack, RESULT_DECL) \
	{ \
		guard(cls::exec##func); \
		Script::Detail::Invoke(this, &cls::func, Stack, Result); \
		unguardexec; \
	}

// For Natives::func, an ordinary function whose first parameter is the object.
#define SCRIPT_CODE(cls, func) \
	void cls::exec##func(FFrame& Stack, RESULT_DECL) \
	{ \
		guard(cls::exec##func); \
		Script::Detail::InvokeFor(this, &Natives::func, Stack, Result); \
		unguardexec; \
	}

// For classes without a list of their native functions in a header.
#define SCRIPT_NATIVE(cls, func) \
	SCRIPT_BODY(cls, func) \
	IMPLEMENT_FUNCTION(cls, INDEX_NONE, exec##func)
