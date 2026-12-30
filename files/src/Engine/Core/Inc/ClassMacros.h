// What every class of C++ that is an object needs: its declaration, its registration and checks against the script.
#pragma once

#define ANY_PACKAGE		((UPackage*)-1)		// For FindObject and the like: wherever it is.

// Only InternalConstructor makes objects without parameters. Such a constructor leaves the memory as it is.
#define NO_DEFAULT_CONSTRUCTOR(Type)	protected: Type() {} public:

// The end of a guarded method. The path of an error then names the object.
#define unguardobj			unguardf((TEXT("(%s)"), GetFullName()))
#define unguardobjSlow		unguardfSlow((TEXT("(%s)"), GetFullName()))

/*-----------------------------------------------------------------------------
	Declaration.
-----------------------------------------------------------------------------*/

#define DECLARE_BASE_CLASS(Type, SuperType, Flags, Package) \
private: \
	static UClass PrivateStaticClass; \
public: \
	enum { StaticClassFlags = Flags }; \
	typedef SuperType Super; \
	typedef Type ThisClass; \
	static UClass* StaticClass()						{ return &PrivateStaticClass; } \
	void* operator new(size_t, UObject* InOuter = (UObject*)GetTransientPackage(), FName InName = NAME_None, DWORD InFlags = 0) \
	{ \
		return StaticAllocateObject(StaticClass(), InOuter, InName, InFlags); \
	} \
	void* operator new(size_t, EInternal* Memory)		{ return Memory; }

// A class without objects of its own.
#define DECLARE_ABSTRACT_CLASS(Type, SuperType, Flags, Package) \
	DECLARE_BASE_CLASS(Type, SuperType, (Flags) | CLASS_Abstract, Package) \
	virtual ~Type()										{ ConditionalDestroy(); } \
	friend FArchive& operator<<(FArchive& Ar, Type*& Object)	{ return Ar << *(UObject**)&Object; }

#define DECLARE_CLASS(Type, SuperType, Flags, Package) \
	DECLARE_BASE_CLASS(Type, SuperType, Flags, Package) \
	virtual ~Type()										{ ConditionalDestroy(); } \
	friend FArchive& operator<<(FArchive& Ar, Type*& Object)	{ return Ar << *(UObject**)&Object; } \
	static void InternalConstructor(void* Memory)		{ new((EInternal*)Memory) Type; }

// All objects of the class are inside of one of the other class.
#define DECLARE_WITHIN(OuterType) \
	typedef OuterType WithinClass; \
	OuterType* GetOuter##OuterType() const				{ return (OuterType*)GetOuter(); }

// The C++ side of a function of script.
#define DECLARE_FUNCTION(Name)		void Name(FFrame& TheStack, RESULT_DECL);

// Whether somebody has set the delegate of this name, and is still there.
#define DELEGATE_IS_SET(Name)				(__##Name##__Delegate.Object && !__##Name##__Delegate.Object->IsPendingKill())
#define OBJ_DELEGATE_IS_SET(Owner, Name)	(Owner->__##Name##__Delegate.Object && !Owner->__##Name##__Delegate.Object->IsPendingKill())

/*-----------------------------------------------------------------------------
	Registration.
-----------------------------------------------------------------------------*/

// The class as an object. The module exports a pointer to it with the name autoclass and that of the class.
#define IMPLEMENT_CLASS(Type) \
	UClass Type::PrivateStaticClass(EC_NativeConstructor, sizeof(Type), Type::StaticClassFlags, Type::Super::StaticClass(), \
		Type::WithinClass::StaticClass(), TEXT(#Type) + 1, GPackage, Type::StaticConfigName(), \
		RF_Public | RF_Standalone | RF_Transient | RF_Native, Type::InternalConstructor, \
		(void (UObject::*)())&Type::StaticConstructor); \
	extern "C" DLL_EXPORT_CLASS UClass* autoclass##Type; \
	UClass* autoclass##Type = Type::StaticClass();

// Once in each module: the package that its classes are in.
#define IMPLEMENT_PACKAGE(Name) \
	extern "C" DLL_EXPORT_CLASS TCHAR GPackage[]; \
	TCHAR GPackage[] = TEXT(#Name); \
	IMPLEMENT_PACKAGE_PLATFORM(Name)

/*-----------------------------------------------------------------------------
	C++ and script have to agree on where the variables of a class are.
-----------------------------------------------------------------------------*/

// Both write what is wrong to the log.
CORE_API UBOOL appVerifyClassOffset(UClass* Class, const TCHAR* Variable, INT Offset);
CORE_API UBOOL appVerifyClassSize(UClass* Class, INT Size);

#define VERIFY_CLASS_OFFSET(Prefix, Name, Variable) \
	{ if (!appVerifyClassOffset(Prefix##Name::StaticClass(), TEXT(#Variable), STRUCT_OFFSET(Prefix##Name, Variable))) \
		appErrorf(TEXT("%s.%s is at another place in script"), TEXT(#Name), TEXT(#Variable)); }
#define VERIFY_CLASS_SIZE(Type) \
	{ if (!appVerifyClassSize(Type::StaticClass(), sizeof(Type))) \
		appErrorf(TEXT("%s has another size in script"), TEXT(#Type)); }

// For a list of them in one function. It has a variable Mismatch.
#define VERIFY_CLASS_OFFSET_NODIE(Prefix, Name, Variable) \
	{ if (!appVerifyClassOffset(Prefix##Name::StaticClass(), TEXT(#Variable), STRUCT_OFFSET(Prefix##Name, Variable))) Mismatch = true; }
#define VERIFY_CLASS_SIZE_NODIE(Type) \
	{ if (!appVerifyClassSize(Type::StaticClass(), sizeof(Type))) Mismatch = true; }
