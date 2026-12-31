// Objects that C++ code makes for itself at their first use and keeps for all later ones. They are forgotten with the
// level, so the variable is empty then and the next use makes a new object.
#pragma once

// The rest of the arguments is done once, after the object is made.
#define DECLARE_STATIC_UOBJECT(Class, Name, ...) \
	static Class* Name = NULL; \
	if (!Name) \
	{ \
		Name = ConstructObject<Class>(Class::StaticClass()); \
		GGlobalTempObjects->AddGlobalObject((UObject**)&Name); \
		__VA_ARGS__; \
	}

#define DECLARE_STATIC_UOBJECT_ARRAY(Class, Name, Count, ...) \
	static Class* Name[Count]; \
	if (!Name[0]) \
	{ \
		for (INT Made = 0; Made < Count; ++Made) \
		{ \
			Name[Made] = ConstructObject<Class>(Class::StaticClass()); \
			GGlobalTempObjects->AddGlobalObject((UObject**)&Name[Made]); \
		} \
		__VA_ARGS__; \
	}
