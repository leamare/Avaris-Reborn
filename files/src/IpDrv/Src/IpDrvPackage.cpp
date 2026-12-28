// Registers the package and what IpDrvClasses.h lists for the scripts.
#include "UnIpDrv.h"

IMPLEMENT_PACKAGE(IpDrv);

#define NAMES_ONLY
#define AUTOGENERATE_NAME(name) IPDRV_API FName IPDRV_##name;
#define AUTOGENERATE_FUNCTION(cls, idx, name) IMPLEMENT_FUNCTION(cls, idx, name)
#include "IpDrvClasses.h"
#undef AUTOGENERATE_FUNCTION
#undef AUTOGENERATE_NAME
#undef NAMES_ONLY
