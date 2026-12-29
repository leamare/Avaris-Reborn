// Rigid bodies with Bullet (https://github.com/bulletphysics/bullet3, zlib License).

#include <memory>
#include <btBulletDynamicsCommon.h>
#include "BulletWorld.h"

#ifdef _MSC_VER
// Bullet has one std::vector. The function of the static library does not link with the objects of the engine.
namespace std
{
	[[noreturn]] void __cdecl _Xlength_error( const char* )
	{
		abort();
	}
}
#endif

// Bullet wants sizes around one, the units of the game are about two centimetres.
static const float WorldScale = 1.f/50.f;

struct FRigidMesh
{
	btTriangleMesh Triangles;
	std::unique_ptr<btBvhTriangleMeshShape> Shape;

	FRigidMesh( const float* Data, int Count )
	{
		Triangles.preallocateVertices( Count*3 );
		Triangles.preallocateIndices( Count*3 );
		for( int i=0; i<Count; i++, Data+=9 )
			Triangles.addTriangle( btVector3(Data[0],Data[1],Data[2])*WorldScale, btVector3(Data[3],Data[4],Data[5])*WorldScale,
				btVector3(Data[6],Data[7],Data[8])*WorldScale );
		Shape = std::make_unique<btBvhTriangleMeshShape>( &Triangles, true );
		Shape->setMargin( 0.01f );
	}
};

struct FRigidBody
{
	std::unique_ptr<FRigidMesh> Mesh;
	std::unique_ptr<btConvexHullShape> Hull;
	std::unique_ptr<btDefaultMotionState> Motion;
	std::unique_ptr<btRigidBody> Body;
	// The centre of mass in the body.
	btVector3 Centre = btVector3(0,0,0);
};

struct FRigidWorld
{
	btDefaultCollisionConfiguration Configuration;
	btCollisionDispatcher Dispatcher{ &Configuration };
	btDbvtBroadphase Broadphase;
	btSequentialImpulseConstraintSolver Solver;
	btDiscreteDynamicsWorld World{ &Dispatcher, &Broadphase, &Solver, &Configuration };
	btAlignedObjectArray<FRigidBody*> Ground;

	FRigidWorld()
	{
		// One point of contact a step makes a box that lands flat fall over.
		Configuration.setConvexConvexMultipointIterations( 4, 4 );
	}
};

static btTransform ToBullet( const FRigidPlace& Place, const btVector3& Centre )
{
	const auto& A = Place.Axes;
	btMatrix3x3 Basis( A[0][0],A[1][0],A[2][0], A[0][1],A[1][1],A[2][1], A[0][2],A[1][2],A[2][2] );
	return btTransform( Basis, btVector3(Place.Origin[0],Place.Origin[1],Place.Origin[2])*WorldScale + Basis*Centre );
}

FRigidWorld* RigidWorldCreate()
{
	return new FRigidWorld;
}

void RigidWorldDestroy( FRigidWorld* World )
{
	if( World )
		for( int i=0; i<World->Ground.size(); i++ )
			RigidBodyRemove( World, World->Ground[i] );
	delete World;
}

static FRigidBody* Add( FRigidWorld* World, std::unique_ptr<FRigidBody> New, btCollisionShape* Shape, const FRigidPlace& Place, float Mass, bool Moved )
{
	btVector3 Inertia( 0, 0, 0 );
	if( Mass>0.f )
		Shape->calculateLocalInertia( Mass, Inertia );
	New->Motion = std::make_unique<btDefaultMotionState>( ToBullet(Place,New->Centre) );
	btRigidBody::btRigidBodyConstructionInfo Info( Mass, New->Motion.get(), Shape, Inertia );
	Info.m_friction = 0.7f;
	Info.m_restitution = 0.2f;
	Info.m_linearDamping = 0.02f;
	Info.m_angularDamping = 0.1f;
	New->Body = std::make_unique<btRigidBody>( Info );
	if( Moved )
	{
		New->Body->setCollisionFlags( New->Body->getCollisionFlags() | btCollisionObject::CF_KINEMATIC_OBJECT );
		New->Body->setActivationState( DISABLE_DEACTIVATION );
	}
	World->World.addRigidBody( New->Body.get() );
	return New.release();
}

static const FRigidPlace Zero = { {0,0,0}, {{1,0,0},{0,1,0},{0,0,1}} };

void RigidWorldAddGround( FRigidWorld* World, const float* Triangles, int Count )
{
	if( Count<=0 )
		return;
	auto New = std::make_unique<FRigidBody>();
	New->Mesh = std::make_unique<FRigidMesh>( Triangles, Count );
	btCollisionShape* Shape = New->Mesh->Shape.get();
	World->Ground.push_back( Add(World,std::move(New),Shape,Zero,0.f,false) );
}

static FRigidBody* AddHull( FRigidWorld* World, const FRigidPlace& Place, const float* Points, int Count, float Mass, bool Moved )
{
	if( Count<4 )
		return nullptr;
	auto New = std::make_unique<FRigidBody>();
	btVector3 Low( BT_LARGE_FLOAT,BT_LARGE_FLOAT,BT_LARGE_FLOAT ), High = -Low;
	for( int i=0; i<Count; i++ )
	{
		btVector3 Point( Points[i*3], Points[i*3+1], Points[i*3+2] );
		Low.setMin( Point );
		High.setMax( Point );
	}
	New->Centre = (Low+High)*0.5f*WorldScale;
	New->Hull = std::make_unique<btConvexHullShape>();
	for( int i=0; i<Count; i++ )
		New->Hull->addPoint( btVector3(Points[i*3],Points[i*3+1],Points[i*3+2])*WorldScale-New->Centre, false );
	New->Hull->recalcLocalAabb();
	New->Hull->optimizeConvexHull();
	New->Hull->setMargin( 0.01f );
	// Whole faces touch the ground.
	New->Hull->initializePolyhedralFeatures();
	btCollisionShape* Shape = New->Hull.get();
	FRigidBody* Body = Add( World, std::move(New), Shape, Place, Mass, Moved );
	if( !Moved )
	{
		// Fast bodies do not fly through thin walls.
		float Radius = (High-Low).length()*0.5f*WorldScale;
		Body->Body->setCcdMotionThreshold( Radius*0.5f );
		Body->Body->setCcdSweptSphereRadius( Radius*0.3f );
	}
	return Body;
}

FRigidBody* RigidBodyAdd( FRigidWorld* World, const FRigidPlace& Place, const float* Points, int Count, float Mass )
{
	return AddHull( World, Place, Points, Count, Mass>0.f ? Mass : 1.f, false );
}

FRigidBody* RigidBodyAddMoved( FRigidWorld* World, const FRigidPlace& Place, const float* Points, int Count )
{
	return AddHull( World, Place, Points, Count, 0.f, true );
}

FRigidBody* RigidBodyAddMovedTriangles( FRigidWorld* World, const FRigidPlace& Place, const float* Triangles, int Count )
{
	if( Count<=0 )
		return nullptr;
	auto New = std::make_unique<FRigidBody>();
	New->Mesh = std::make_unique<FRigidMesh>( Triangles, Count );
	btCollisionShape* Shape = New->Mesh->Shape.get();
	return Add( World, std::move(New), Shape, Place, 0.f, true );
}

void RigidBodyRemove( FRigidWorld* World, FRigidBody* Body )
{
	if( !Body )
		return;
	// What lay on it falls.
	btAlignedObjectArray<btCollisionObject*>& Objects = World->World.getCollisionObjectArray();
	btVector3 Low, High;
	Body->Body->getAabb( Low, High );
	for( int i=0; i<Objects.size(); i++ )
	{
		btVector3 OtherLow, OtherHigh;
		btRigidBody* Other = btRigidBody::upcast( Objects[i] );
		if( !Other || Other==Body->Body.get() || Other->isStaticOrKinematicObject() )
			continue;
		Other->getAabb( OtherLow, OtherHigh );
		btVector3 Margin( 0.1f, 0.1f, 0.1f );
		if( TestAabbAgainstAabb2(Low-Margin,High+Margin,OtherLow,OtherHigh) )
			Other->activate( true );
	}
	World->World.removeRigidBody( Body->Body.get() );
	delete Body;
}

void RigidWorldStep( FRigidWorld* World, float Seconds )
{
	World->World.stepSimulation( Seconds, 24, 1.f/60.f );
}

void RigidBodyGetPlace( const FRigidBody* Body, FRigidPlace& Place )
{
	btTransform Transform;
	Body->Motion->getWorldTransform( Transform );
	btVector3 Origin = (Transform.getOrigin()-Transform.getBasis()*Body->Centre)/WorldScale;
	for( int i=0; i<3; i++ )
	{
		btVector3 Axis = Transform.getBasis().getColumn( i );
		Place.Origin[i] = Origin[i];
		for( int j=0; j<3; j++ )
			Place.Axes[i][j] = Axis[j];
	}
}

void RigidBodySetPlace( FRigidBody* Body, const FRigidPlace& Place )
{
	btTransform Transform = ToBullet( Place, Body->Centre );
	Body->Motion->setWorldTransform( Transform );
	if( !Body->Body->isKinematicObject() )
	{
		Body->Body->setCenterOfMassTransform( Transform );
		Body->Body->setInterpolationWorldTransform( Transform );
		Body->Body->activate( true );
	}
}

void RigidBodyGetVelocity( const FRigidBody* Body, float* Velocity )
{
	for( int i=0; i<3; i++ )
		Velocity[i] = Body->Body->getLinearVelocity()[i]/WorldScale;
}

void RigidBodySetVelocity( FRigidBody* Body, const float* Velocity )
{
	Body->Body->setLinearVelocity( btVector3(Velocity[0],Velocity[1],Velocity[2])*WorldScale );
	Body->Body->activate( true );
}

void RigidBodySetGravity( FRigidBody* Body, const float* Gravity )
{
	btVector3 New = btVector3(Gravity[0],Gravity[1],Gravity[2])*WorldScale;
	if( Body->Body->getGravity()!=New )
	{
		Body->Body->setGravity( New );
		Body->Body->activate( true );
	}
}

bool RigidBodyIsAwake( const FRigidBody* Body )
{
	return Body->Body->isActive();
}
