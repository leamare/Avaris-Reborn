// Connects the actors with the physics PHYS_Karma to Bullet.

#include "EnginePrivate.h"
#include "BulletWorld.h"
#include "RigidPhysics.h"

struct FActorBody
{
	FRigidBody* Body;
	UBOOL Falls;
	// What the body was made of, and what the actor was given last.
	UStaticMesh* Mesh;
	FVector Scale, Location, Velocity;
	FRotator Rotation;
	INT Seen;
};

struct FLevelBodies
{
	ULevel* Level;
	FRigidWorld* World;
	TMap<AActor*,FActorBody> Bodies;
	INT Falling, Ticks;
};

static TArray<FLevelBodies*> GLevels;

static FLevelBodies* FindLevel( ULevel* Level )
{
	for( INT i=0; i<GLevels.Num(); i++ )
		if( GLevels(i)->Level==Level )
			return GLevels(i);
	return NULL;
}

static void AddPoint( TArray<FLOAT>& Numbers, const FVector& Point )
{
	Numbers.AddItem( Point.X );
	Numbers.AddItem( Point.Y );
	Numbers.AddItem( Point.Z );
}

static FVector ActorScale( AActor* Actor )
{
	return Actor->DrawScale3D*Actor->DrawScale;
}

static FRigidPlace PlaceOf( const FVector& Location, const FRotator& Rotation )
{
	FRigidPlace Place;
	FRotationMatrix Matrix( Rotation );
	for( INT i=0; i<3; i++ )
	{
		Place.Origin[i] = (&Location.X)[i];
		for( INT j=0; j<3; j++ )
			Place.Axes[i][j] = Matrix.M[i][j];
	}
	return Place;
}

static UStaticMesh* CollisionMesh( AActor* Actor )
{
	if( Actor->DrawType!=DT_StaticMesh || !Actor->StaticMesh || Actor->bUseCylinderCollision )
		return NULL;
	return Actor->StaticMesh->CollisionStaticMesh ? Actor->StaticMesh->CollisionStaticMesh : Actor->StaticMesh;
}

// The triangles of a mesh, relative to the actor or in the world.
static void AddMesh( TArray<FLOAT>& Numbers, AActor* Actor, UStaticMesh* Mesh, UBOOL InWorld )
{
	FMatrix ToWorld = Actor->LocalToWorld();
	FVector Scale = ActorScale( Actor );
	FPackedPosition::SetCompressionVectors( &Mesh->CompressionScale, &Mesh->CompressionInvScale, &Mesh->CompressionOffset );
	for( INT i=0; i<Mesh->kDOPTree.Triangles.Num(); i++ )
	{
		const FkDOPCollisionTriangle& Triangle = Mesh->kDOPTree.Triangles(i);
		const _WORD Corners[3] = { Triangle.v1, Triangle.v2, Triangle.v3 };
		for( INT j=0; j<3; j++ )
		{
			FVector Point = Mesh->VertexStream.Vertices(Corners[j]).Position;
			AddPoint( Numbers, InWorld ? ToWorld.TransformFVector(Point) : (Point-Actor->PrePivot)*Scale );
		}
	}
}

static void AddCylinder( TArray<FLOAT>& Numbers, AActor* Actor )
{
	FLOAT Radius = Max( Actor->CollisionRadius, 1.f ), Height = Max( Actor->CollisionHeight, 1.f );
	for( INT i=0; i<12; i++ )
	{
		FLOAT Angle = i*PI/6.f;
		for( INT Side=-1; Side<=1; Side+=2 )
			AddPoint( Numbers, FVector(appCos(Angle)*Radius,appSin(Angle)*Radius,Side*Height) );
	}
}

static UBOOL Stops( AActor* Actor )
{
	return Actor->bCollideActors && (Actor->bBlockActors || Actor->bBlockKarma);
}

static void AddGround( FLevelBodies* Bodies )
{
	guard(AddGround);
	ULevel* Level = Bodies->Level;
	TArray<FLOAT> Numbers;

	UModel* Model = Level->Model;
	for( INT i=0; Model && i<Model->Nodes.Num(); i++ )
	{
		const FBspNode& Node = Model->Nodes(i);
		if( Node.NumVertices<3 || (Model->Surfs(Node.iSurf).PolyFlags & (PF_NotSolid|PF_Portal)) )
			continue;
		for( INT j=2; j<Node.NumVertices; j++ )
		{
			AddPoint( Numbers, Model->Points(Model->Verts(Node.iVertPool).pVertex) );
			AddPoint( Numbers, Model->Points(Model->Verts(Node.iVertPool+j-1).pVertex) );
			AddPoint( Numbers, Model->Points(Model->Verts(Node.iVertPool+j).pVertex) );
		}
	}

	for( INT i=0; i<Level->Actors.Num(); i++ )
	{
		AActor* Actor = Level->Actors(i);
		if( !Actor || Actor->bDeleteMe )
			continue;
		if( ATerrainInfo* Terrain=Cast<ATerrainInfo>(Actor) )
		{
			for( INT Y=0; Y+1<Terrain->HeightmapY; Y++ )
				for( INT X=0; X+1<Terrain->HeightmapX; X++ )
				{
					if( !Terrain->GetQuadVisibilityBitmap(X,Y) )
						continue;
					const FVector Corners[4] = { Terrain->GetVertexPos(X,Y), Terrain->GetVertexPos(X+1,Y),
						Terrain->GetVertexPos(X+1,Y+1), Terrain->GetVertexPos(X,Y+1) };
					INT First = Terrain->GetEdgeTurnBitmap(X,Y) ? 1 : 0;
					for( INT j=0; j<2; j++ )
					{
						AddPoint( Numbers, Corners[First] );
						AddPoint( Numbers, Corners[(First+1+j)&3] );
						AddPoint( Numbers, Corners[(First+2+j)&3] );
					}
				}
		}
		else if( Actor->bStatic && Stops(Actor) )
		{
			if( UStaticMesh* Mesh=CollisionMesh(Actor) )
				AddMesh( Numbers, Actor, Mesh, 1 );
		}
	}
	if( Numbers.Num() )
		RigidWorldAddGround( Bodies->World, &Numbers(0), Numbers.Num()/9 );
	debugf( TEXT("Bullet: %i triangles of the level"), Numbers.Num()/9 );
	unguard;
}

static void Remove( FLevelBodies* Bodies, AActor* Actor, FActorBody& Entry )
{
	RigidBodyRemove( Bodies->World, Entry.Body );
	if( Entry.Falls )
		Bodies->Falling--;
	// The entry is gone after this.
	Bodies->Bodies.Remove( Actor );
}

void RigidPhysicsForget( AActor* Actor )
{
	for( INT i=0; i<GLevels.Num(); i++ )
		if( FActorBody* Entry=GLevels(i)->Bodies.Find(Actor) )
			Remove( GLevels(i), Actor, *Entry );
}

void RigidPhysicsForget( ULevel* Level )
{
	FLevelBodies* Bodies = FindLevel( Level );
	if( !Bodies )
		return;
	for( TMap<AActor*,FActorBody>::TIterator It(Bodies->Bodies); It; ++It )
		RigidBodyRemove( Bodies->World, It.Value().Body );
	RigidWorldDestroy( Bodies->World );
	GLevels.RemoveItem( Bodies );
	delete Bodies;
}

static UBOOL Falls( AActor* Actor )
{
	// A copy that a server controls gets its places from there.
	return Actor->Physics==PHYS_Karma && Actor->Role==ROLE_Authority;
}

// Makes or renews the body of an actor and tells it what the game has changed.
static void Update( FLevelBodies* Bodies, AActor* Actor )
{
	UStaticMesh* Mesh = CollisionMesh( Actor );
	UBOOL Falling = Falls( Actor );
	FActorBody* Entry = Bodies->Bodies.Find( Actor );
	if( Entry && (Entry->Falls!=Falling || Entry->Mesh!=Mesh || Entry->Scale!=ActorScale(Actor)) )
	{
		Remove( Bodies, Actor, *Entry );
		Entry = NULL;
	}
	// Players and whatever stands upright do not turn over.
	FRotator Rotation = Falling || Mesh ? Actor->Rotation : FRotator(0,Actor->Rotation.Yaw,0);
	FRigidPlace Place = PlaceOf( Actor->Location, Rotation );
	if( !Entry )
	{
		FActorBody New;
		appMemzero( &New, sizeof(New) );
		New.Falls = Falling;
		New.Mesh = Mesh;
		New.Scale = ActorScale( Actor );
		TArray<FLOAT> Numbers;
		if( Mesh )
			AddMesh( Numbers, Actor, Mesh, 0 );
		if( !Numbers.Num() )
			AddCylinder( Numbers, Actor );
		if( Falling )
			New.Body = RigidBodyAdd( Bodies->World, Place, &Numbers(0), Numbers.Num()/3, Actor->Mass );
		else if( Mesh && Mesh->kDOPTree.Triangles.Num() )
			New.Body = RigidBodyAddMovedTriangles( Bodies->World, Place, &Numbers(0), Numbers.Num()/9 );
		else
			New.Body = RigidBodyAddMoved( Bodies->World, Place, &Numbers(0), Numbers.Num()/3 );
		if( !New.Body )
			return;
		New.Location = Actor->Location;
		New.Rotation = Actor->Rotation;
		if( Falling )
			Bodies->Falling++;
		Entry = &Bodies->Bodies.Set( Actor, New );
	}
	else if( Entry->Location!=Actor->Location || Entry->Rotation!=Actor->Rotation )
	{
		RigidBodySetPlace( Entry->Body, Place );
		Entry->Location = Actor->Location;
		Entry->Rotation = Actor->Rotation;
	}
	if( Falling )
	{
		if( Entry->Velocity!=Actor->Velocity )
		{
			RigidBodySetVelocity( Entry->Body, &Actor->Velocity.X );
			Entry->Velocity = Actor->Velocity;
		}
		FVector Gravity = Actor->PhysicsVolume ? Actor->PhysicsVolume->Gravity : FVector(0,0,-950);
		RigidBodySetGravity( Entry->Body, &Gravity.X );
	}
	Entry->Seen = Bodies->Ticks;
}

void RigidPhysicsTick( ULevel* Level, FLOAT DeltaSeconds )
{
	guard(RigidPhysicsTick);
	FLevelBodies* Bodies = FindLevel( Level );

	TArray<AActor*> Falling;
	for( INT i=Level->iFirstDynamicActor; i<Level->Actors.Num(); i++ )
	{
		AActor* Actor = Level->Actors(i);
		if( Actor && !Actor->bDeleteMe && !Actor->bStatic && Falls(Actor) )
			Falling.AddItem( Actor );
	}
	if( !Falling.Num() && (!Bodies || !Bodies->Falling) )
		return;

	if( !Bodies )
	{
		Bodies = new FLevelBodies;
		Bodies->Level = Level;
		Bodies->World = RigidWorldCreate();
		Bodies->Falling = Bodies->Ticks = 0;
		GLevels.AddItem( Bodies );
		AddGround( Bodies );
	}

	Bodies->Ticks++;
	for( INT i=Level->iFirstDynamicActor; i<Level->Actors.Num(); i++ )
	{
		AActor* Actor = Level->Actors(i);
		if( Actor && !Actor->bDeleteMe && !Actor->bStatic && (Falls(Actor) || Stops(Actor)) )
			Update( Bodies, Actor );
	}
	TArray<AActor*> Gone;
	for( TMap<AActor*,FActorBody>::TIterator It(Bodies->Bodies); It; ++It )
		if( It.Value().Seen!=Bodies->Ticks )
			Gone.AddItem( It.Key() );
	for( INT i=0; i<Gone.Num(); i++ )
		Remove( Bodies, Gone(i), *Bodies->Bodies.Find(Gone(i)) );

	RigidWorldStep( Bodies->World, DeltaSeconds );

	// Moving an actor runs scripts, which may destroy any other.
	for( INT i=0; i<Falling.Num(); i++ )
	{
		AActor* Actor = Falling(i);
		FActorBody* Entry = Bodies->Bodies.Find( Actor );
		if( !Entry || Actor->bDeleteMe || !RigidBodyIsAwake(Entry->Body) )
			continue;
		FRigidPlace Place;
		RigidBodyGetPlace( Entry->Body, Place );
		FMatrix Matrix = FMatrix::Identity;
		for( INT j=0; j<3; j++ )
			for( INT k=0; k<3; k++ )
				Matrix.M[j][k] = Place.Axes[j][k];
		FVector Location( Place.Origin[0], Place.Origin[1], Place.Origin[2] );
		RigidBodyGetVelocity( Entry->Body, &Actor->Velocity.X );
		Entry->Velocity = Actor->Velocity;
		FCheckResult Hit( 1.f );
		Level->MoveActor( Actor, Location-Actor->Location, Matrix.Rotator(), Hit, 0, 0, 0, 1 );
		Entry = Bodies->Bodies.Find( Actor );
		if( !Entry || Actor->bDeleteMe )
			continue;
		Entry->Location = Actor->Location;
		Entry->Rotation = Actor->Rotation;
		Actor->bNetDirty = 1;
		if( Actor->Region.Zone && Actor->Location.Z<Actor->Region.Zone->KillZ )
			Actor->eventFellOutOfWorld( Actor->Region.Zone->KillZType );
	}
	unguard;
}
