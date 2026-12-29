// A box falls on a floor, comes to rest, is pushed, and a moved wall takes it along.

#include <cmath>
#include <cstdio>
#include "BulletWorld.h"

static int Failures = 0;
#define CHECK( Condition ) do { if( !(Condition) ) { std::printf( "FAIL line %d: %s\n", __LINE__, #Condition ); Failures++; } } while( 0 )

static void AddBox( float* Points, float X, float Y, float Z )
{
	for( int i=0; i<8; i++ )
	{
		Points[i*3] = i&1 ? X : -X;
		Points[i*3+1] = i&2 ? Y : -Y;
		Points[i*3+2] = i&4 ? Z : -Z;
	}
}

static void Run( FRigidWorld* World, float Seconds )
{
	for( float Time=0; Time<Seconds; Time+=0.02f )
		RigidWorldStep( World, 0.02f );
}

int main()
{
	const float Floor[18] = { -5000,-5000,0, 5000,-5000,0, 5000,5000,0, -5000,-5000,0, 5000,5000,0, -5000,5000,0 };
	const float Gravity[3] = { 0, 0, -950 };
	float Box[24], Wall[24], Velocity[3];
	AddBox( Box, 20, 20, 20 );
	AddBox( Wall, 10, 200, 200 );

	FRigidWorld* World = RigidWorldCreate();
	RigidWorldAddGround( World, Floor, 2 );
	FRigidPlace Place = { {0,0,500}, {{1,0,0},{0,1,0},{0,0,1}} };
	FRigidBody* Body = RigidBodyAdd( World, Place, Box, 8, 100.f );
	RigidBodySetGravity( Body, Gravity );

	Run( World, 0.5f );
	RigidBodyGetPlace( Body, Place );
	// Half a second of free fall.
	CHECK( std::fabs(Place.Origin[2]-(500.f-0.5f*950.f*0.25f))<15.f );

	Run( World, 6.f );
	RigidBodyGetPlace( Body, Place );
	CHECK( std::fabs(Place.Origin[2]-20.f)<3.f );
	CHECK( std::fabs(Place.Origin[0])<5.f );
	CHECK( !RigidBodyIsAwake(Body) );

	const float Push[3] = { 600, 0, 200 };
	RigidBodySetVelocity( Body, Push );
	CHECK( RigidBodyIsAwake(Body) );
	RigidBodyGetVelocity( Body, Velocity );
	CHECK( std::fabs(Velocity[0]-600.f)<1.f );
	Run( World, 4.f );
	RigidBodyGetPlace( Body, Place );
	CHECK( Place.Origin[0]>100.f );
	CHECK( Place.Origin[2]<30.f );

	// The axes stay a rotation.
	for( int i=0; i<3; i++ )
	{
		float Length = 0;
		for( int j=0; j<3; j++ )
			Length += Place.Axes[i][j]*Place.Axes[i][j];
		CHECK( std::fabs(Length-1.f)<0.01f );
	}

	const float Start = Place.Origin[0];
	FRigidPlace WallPlace = { {Start-60,Place.Origin[1],200}, {{1,0,0},{0,1,0},{0,0,1}} };
	FRigidBody* Moved = RigidBodyAddMoved( World, WallPlace, Wall, 8 );
	const float Still[3] = { 0, 0, 0 };
	RigidBodySetVelocity( Body, Still );
	for( int i=0; i<100; i++ )
	{
		WallPlace.Origin[0] += 2.f;
		RigidBodySetPlace( Moved, WallPlace );
		RigidWorldStep( World, 0.02f );
	}
	RigidBodyGetPlace( Body, Place );
	CHECK( Place.Origin[0]>Start+100.f );

	RigidBodyRemove( World, Moved );
	RigidBodyRemove( World, Body );
	RigidWorldDestroy( World );
	std::printf( Failures ? "%d checks failed\n" : "PASS\n", Failures );
	return Failures ? 1 : 0;
}
