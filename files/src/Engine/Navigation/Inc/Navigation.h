// The network of paths that bots walk on: what a path asks of a pawn, and the tools of the editor that build it.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) and
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// were used as closest reference implementation.

#pragma once

/*-----------------------------------------------------------------------------
	Measures. Maps are built with them, so other values need new paths in all maps.
-----------------------------------------------------------------------------*/

// Of bodies.
constexpr INT	HUMANRADIUS				= 36;
constexpr INT	HUMANHEIGHT				= 78;
constexpr INT	COMMONRADIUS			= 40;		// Paths that a level designer asks for are at least that wide
constexpr INT	COMMONHEIGHT			= 60;		// and high.
constexpr INT	MAXCOMMONRADIUS			= 120;
constexpr INT	MAXCOMMONHEIGHT			= 120;

// Of the pawn that tries the paths out.
constexpr FLOAT	TESTJUMPZ				= 420.f;
constexpr FLOAT	TESTGROUNDSPEED			= 600.f;
constexpr FLOAT	TESTMAXFALLSPEED		= 2500.f;
constexpr INT	TESTSTANDARDFALLSPEED	= 1200;		// Anybody can take a fall that is not faster.

// Of ways.
constexpr INT	MAXPATHDIST				= 1200;
constexpr INT	MAXPATHDISTSQ			= MAXPATHDIST * MAXPATHDIST;
constexpr FLOAT	MAXJUMPHEIGHT			= 96.f;		// Of a ledge that a pawn can jump up to.
constexpr FLOAT	MINMOVETHRESHOLD		= 4.1f;		// A shorter step counts as standing still.

// What a pawn must be able to do on a path. The numbers are saved in maps.
enum EReachSpecFlags
{
	R_WALK			= 0x001,
	R_FLY			= 0x002,
	R_SWIM			= 0x004,
	R_JUMP			= 0x008,
	R_DOOR			= 0x010,
	R_SPECIAL		= 0x020,	// By lift or teleporter.
	R_LADDER		= 0x040,
	R_PROSCRIBED	= 0x080,	// The level designer does not want this path.
	R_FORCED		= 0x100,	// The level designer wants it, whether it can be walked or not.
	R_PLAYERONLY	= 0x200,
	R_PRUNED		= 0x400,	// Goes away soon.
};

/*-----------------------------------------------------------------------------
	Searching.
-----------------------------------------------------------------------------*/

// The navigation points that are nearest to something. When there are too many the far ones fall out.
class FNearestNodes
{
public:
	enum { MaxCount = 32 };

	ANavigationPoint*	Nodes[MaxCount];
	INT					Count = 0;

	// Any distance will do, also a squared one. Of two that are equally far the later one comes first.
	void Add(ANavigationPoint* Node, INT Distance);

	// The first one that a pawn can go to from where it is.
	ANavigationPoint* FindStart(APawn* Pawn) const;

	// The first one from which a pawn could go on to a place, or to an actor that is there. With AcceptVisible one from which
	// the place can only be seen is better than nothing, with OnlyLook nobody tries to walk.
	ANavigationPoint* FindEnd(APawn* Pawn, AActor* Goal, const FVector& Place, UBOOL AcceptVisible, UBOOL OnlyLook) const;

private:
	INT					Distances[MaxCount];
};

/*-----------------------------------------------------------------------------
	Building, for the editor.
-----------------------------------------------------------------------------*/

class ENGINE_API FPathNetwork
{
public:
	explicit FPathNetwork(ULevel* InLevel) : Level(InLevel) {}

	void Connect();					// All paths of the level.
	void ConnectChanged();			// Only the ones around points that were moved or are new.
	void Clear();					// Takes away all paths, and the points that belong to items and doors.
	void Review();					// Reports what will give trouble.

	// Puts points on the floor where bots need them and connects everything. Gives their number.
	INT PlaceNodes();
	INT RemovePlacedNodes();

private:
	ULevel*				Level;

	void AddMarkers(class AScout* Scout);
	void ListNodes();
	void Finish(AScout* Scout);
};

// The pawn that tries out paths. While it is there the actors that move out of the way of bots are no obstacle.
class FScoutVisit
{
public:
	explicit FScoutVisit(ULevel* InLevel);
	~FScoutVisit();

	AScout*				Scout;

private:
	ULevel*				Level;
};
