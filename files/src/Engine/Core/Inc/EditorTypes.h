// Small types that the engine shares with the editor.
#pragma once

enum EAxis { AXIS_X, AXIS_Y, AXIS_Z };

// Something that a level needs and that is not there.
struct CORE_API FEdLoadError
{
	enum { TYPE_FILE, TYPE_RESOURCE };

	INT		Type;
	FString	Desc;

	FEdLoadError() {}
	FEdLoadError(INT InType, const TCHAR* InDesc) : Type(InType), Desc(InDesc) {}

	UBOOL operator==(const FEdLoadError& Other) const { return Type == Other.Type && Desc == Other.Desc; }
};

// A mistake in a level.
enum { MCTYPE_ERROR, MCTYPE_WARNING, MCTYPE_NOTE };
struct MAPCHECK
{
	INT				Type;
	class AActor*	Actor;
	FString			Message;
};
