// What scripts call the type of a variable.
#pragma once

template <class T> inline const T* As(const UObject* Object)	{ return Cast<T>((UObject*)Object); }

inline FString DescribeType(const UProperty* Property)
{
	if (const UByteProperty* const Byte = As<UByteProperty>(Property))
		return Byte->Enum ? Byte->Enum->GetName() : TEXT("byte");
	if (As<UIntProperty>(Property))
		return TEXT("int");
	if (As<UBoolProperty>(Property))
		return TEXT("bool");
	if (As<UFloatProperty>(Property))
		return TEXT("float");
	if (As<UStrProperty>(Property))
		return TEXT("string");
	if (As<UNameProperty>(Property))
		return TEXT("name");
	if (const UClassProperty* const Class = As<UClassProperty>(Property))
		return Class->MetaClass && Class->MetaClass != UObject::StaticClass() ? FString::Printf(TEXT("class<%s>"), Class->MetaClass->GetName()) : FString(TEXT("class"));
	if (const UObjectProperty* const Object = As<UObjectProperty>(Property))
		return Object->PropertyClass ? Object->PropertyClass->GetName() : TEXT("Object");
	if (const UStructProperty* const Struct = As<UStructProperty>(Property))
		return Struct->Struct ? Struct->Struct->GetName() : TEXT("struct");
	if (const UArrayProperty* const Array = As<UArrayProperty>(Property))
		return Array->Inner ? FString(TEXT("array<")) + DescribeType(Array->Inner) + TEXT(">") : FString(TEXT("array"));
	if (const UDelegateProperty* const Delegate = As<UDelegateProperty>(Property))
		return Delegate->Function ? FString::Printf(TEXT("delegate<%s>"), Delegate->Function->GetName()) : FString(TEXT("delegate"));
	return Property->GetClass()->GetName();
}
