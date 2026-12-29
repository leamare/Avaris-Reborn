// Rigid bodies for the actors with the physics PHYS_Karma. Not in builds with AVARIS_BULLET=OFF.

#pragma once

// Moves the actors with PHYS_Karma: static meshes as their convex hull, everything else as its collision cylinder.
// A script pushes such an actor by setting its Velocity.
void RigidPhysicsTick( ULevel* Level, FLOAT DeltaSeconds );
void RigidPhysicsForget( AActor* Actor );
void RigidPhysicsForget( ULevel* Level );
