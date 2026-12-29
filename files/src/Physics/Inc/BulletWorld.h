// A small interface to Bullet that knows nothing of the engine: the headers of the two do not go together.

#pragma once

struct FRigidWorld;
struct FRigidBody;

// A position and three axes, each a direction in the world.
struct FRigidPlace
{
	float Origin[3];
	float Axes[3][3];
};

FRigidWorld* RigidWorldCreate();
void RigidWorldDestroy( FRigidWorld* World );

// Triangles that never move, nine numbers each, in the coordinates of the world.
void RigidWorldAddGround( FRigidWorld* World, const float* Triangles, int Count );
void RigidWorldStep( FRigidWorld* World, float Seconds );

// A body that falls and is pushed: the convex hull around the points, which are relative to its place.
FRigidBody* RigidBodyAdd( FRigidWorld* World, const FRigidPlace& Place, const float* Points, int Count, float Mass );
// Bodies that only push others and go where they are put: a hull, or triangles.
FRigidBody* RigidBodyAddMoved( FRigidWorld* World, const FRigidPlace& Place, const float* Points, int Count );
FRigidBody* RigidBodyAddMovedTriangles( FRigidWorld* World, const FRigidPlace& Place, const float* Triangles, int Count );
void RigidBodyRemove( FRigidWorld* World, FRigidBody* Body );

void RigidBodyGetPlace( const FRigidBody* Body, FRigidPlace& Place );
// Bodies that are moved pass their speed on, bodies that fall appear at the new place.
void RigidBodySetPlace( FRigidBody* Body, const FRigidPlace& Place );
void RigidBodyGetVelocity( const FRigidBody* Body, float* Velocity );
void RigidBodySetVelocity( FRigidBody* Body, const float* Velocity );
void RigidBodySetGravity( FRigidBody* Body, const float* Gravity );
bool RigidBodyIsAwake( const FRigidBody* Body );
