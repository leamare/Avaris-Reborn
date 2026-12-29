// UXWeatherEmitter.h of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
//
// Rain, snow and dust around the camera. This file replaces the proprietary weather module of Digital Extremes.
// The class and its fields come from the scripts of the game.

#include "Engine.h"
#include "UnRender.h"

namespace
{

const INT MaxDrawn = 16000;

struct FWeatherVertex
{
	FVector	Point;
	DWORD	Color;
	FLOAT	U, V;
};

FLOAT Uniform( const FRange& Range )
{
	return Range.Min + (Range.Max - Range.Min) * appFrand();
}

FVector Uniform( const FRangeVector& Range )
{
	return FVector( Uniform(Range.X), Uniform(Range.Y), Uniform(Range.Z) );
}

class FWeatherVertices : public FVertexStream
{
public:
	TArray<FWeatherVertex>	Vertices;
	INT						Revision;

	FWeatherVertices() : Revision(1) {}
	INT GetRevision()	{ return Revision; }
	INT GetSize()		{ return Vertices.Num() * sizeof(FWeatherVertex); }
	INT GetStride()		{ return sizeof(FWeatherVertex); }
	INT GetComponents( FVertexComponent* Components )
	{
		const EComponentType Types[] = { CT_Float3, CT_Color, CT_Float2 };
		const EFixedVertexFunction Functions[] = { FVF_Position, FVF_Diffuse, FVF_TexCoord0 };
		for( INT i=0; i<ARRAY_COUNT(Types); i++ )
		{
			Components[i].Type		= Types[i];
			Components[i].Function	= Functions[i];
		}
		return ARRAY_COUNT(Types);
	}
	void GetStreamData( void* Dest )						{ appMemcpy( Dest, &Vertices(0), GetSize() ); }
	void GetRawStreamData( void** Dest, INT FirstVertex )	{ *Dest = &Vertices(FirstVertex); }

	void AddCorner( const FVector& Point, DWORD Color, FLOAT U, FLOAT V )
	{
		FWeatherVertex Vertex = { Point, Color, U, V };
		Vertices.AddItem( Vertex );
	}
};

}

// Moves the cloud of particles to the camera.
void AxWeatherEffect::UpdateViewer( FLevelSceneNode* SceneNode )
{
	const FLOAT Now		= GetLevel()->TimeSeconds;
	const FLOAT Passed	= Clamp( Now - LastRenderTime, 0.0001f, 10.f );
	LastRenderTime		= Now;

	eyeMoveVec	= SceneNode->ViewOrigin - eyePos;
	eyeVel		= eyeMoveVec.Size();
	eyeMoveVec	= eyeVel>0.001f ? eyeMoveVec / eyeVel : FVector(0,0,0);
	eyePos		= SceneNode->ViewOrigin;
	eyeDir		= SceneNode->CameraToWorld.TransformNormal( FVector(0,0,1) );

	// A moving camera would otherwise leave the cloud behind.
	spawnOrigin	= eyePos + eyeMoveVec * Min( eyeVel / Passed, 300.f );

	// Weather that belongs to a volume does not start outside of it.
	if( PhysicsVolume && PhysicsVolume->Brush && !PhysicsVolume->IsA(ADefaultPhysicsVolume::StaticClass()) )
	{
		FCheckResult Hit(0);
		const FVector None(0,0,0);
		if( PhysicsVolume->Brush->PointCheck( Hit, PhysicsVolume, spawnOrigin, None, 0 )
		&&	!PhysicsVolume->Brush->LineCheck( Hit, PhysicsVolume, NULL, Location, spawnOrigin, None, 0, 0 ) )
			spawnOrigin = Hit.Location;
	}
}

// Volumes with the tag of the effect keep it out.
void AxWeatherEffect::CacheBlockers()
{
	pclBlockers.Empty();
	for( INT i=0; XLevel && i<XLevel->Actors.Num(); i++ )
	{
		AVolume* Volume = Cast<AVolume>( XLevel->Actors(i) );
		if( Volume && Volume->Brush && Volume->Tag==Tag )
			pclBlockers.AddItem( Volume );
	}
}

void AxWeatherEffect::PreCalc()
{
	numParticles	= Max( numParticles, 0 );
	numCols			= Max( numCols, 1.f );
	numRows			= Max( numRows, 1.f );
	numFrames		= (INT)(numCols * numRows);
	texU			= 1.f / numCols;
	texV			= 1.f / numRows;
	eyePos			= Location;
	spawnOrigin		= Location;
	if( pcl.Num()!=numParticles )
	{
		pcl.Empty();
		pcl.AddZeroed( numParticles );
	}
	CacheBlockers();
}

void AxWeatherEffect::SetZone( UBOOL bTest, UBOOL bForceRefresh )
{
	Super::SetZone( bTest, bForceRefresh );
}

void AxWeatherEffect::PostEditLoad()
{
	SetZone( 0, 0 );
	PreCalc();
}

void AxWeatherEffect::PostEditChange()
{
	Super::PostEditChange();
	PreCalc();
	SetZone( 0, 0 );
}

void AxWeatherEffect::PostLoad()
{
	Super::PostLoad();
	PreCalc();
}

void AxWeatherEffect::Destroy()
{
	Super::Destroy();
}

void AxWeatherEffect::Spawned()
{
	Super::Spawned();
	PreCalc();
	for( INT i=0; i<pcl.Num(); i++ )
		InitParticle( pcl(i) );
}

void AxWeatherEffect::InitParticle( FWeatherPcl& Particle )
{
	const FLOAT Seconds		= Max( Uniform(Life), 0.01f );
	Particle.pos			= spawnOrigin + Uniform(Position);
	Particle.Vel			= spawnVel * Uniform(Speed);
	Particle.Size			= Uniform(Size);
	Particle.Life			= 1.f;
	Particle.InvLifeSpan	= 1.f / Seconds;
	Particle.DistAtten		= 0.f;
	Particle.HitTime		= 0.f;
	Particle.frame			= appRand() % (INT)numFrames;

	// Life counts down from one, the particle ends where it meets the first volume. Rotated volumes count as straight ones.
	for( INT i=0; i<pclBlockers.Num(); i++ )
	{
		AVolume* Volume = pclBlockers(i);
		const FVector Start = Particle.pos - Volume->Location + Volume->PrePivot;
		FCheckResult Hit(0);
		if( !Volume->Brush->LineCheck( Hit, NULL, NULL, Start + Particle.Vel * Seconds, Start, FVector(0,0,0), 0, 0 ) )
			Particle.HitTime = Max( Particle.HitTime, 1.f - Hit.Time );
	}
}

UBOOL AxWeatherEffect::Tick( FLOAT DeltaTime, ELevelTick TickType )
{
	guard(AxWeatherEffect::Tick);
	if( !bHidden && Level->NetMode!=NM_DedicatedServer && DetailLevel<=Level->DetailMode )
	{
		numActive	= pcl.Num();
		Box			= FBox( Location, Location );
		for( INT i=0; i<pcl.Num(); i++ )
		{
			FWeatherPcl& Particle = pcl(i);
			Particle.Life -= DeltaTime * Particle.InvLifeSpan;
			if( Particle.Life<=0.f )
				InitParticle( Particle );
			else if( Particle.Life>=Particle.HitTime )
			{
				Particle.pos		+= Particle.Vel * DeltaTime;
				Particle.DistAtten	= 1.f - (Particle.pos - eyePos).SizeSquared() / Square(maxPclEyeDist);
				if( Particle.DistAtten<=0.f )
					Particle.Life = 0.f;
				if( WeatherType==WT_Snow && appFrand()<=deviation )
				{
					// Flakes tumble, but not faster and faster.
					for( INT Axis=0; Axis<2; Axis++ )
					{
						FLOAT& Speed = Particle.Vel[Axis];
						Speed += appFrand() * 40.f - 20.f;
						if( Abs(Speed)>40.f )
							Speed *= 0.75f;
					}
				}
			}
			else continue;
			Box += Particle.pos;
		}
	}
	return Super::Tick( DeltaTime, TickType );
	unguard;
}

void AxWeatherEffect::Render( FLevelSceneNode* SceneNode, FRenderInterface* RI )
{
	guard(AxWeatherEffect::Render);
	if( SceneNode->Viewport->IsOrtho() )
		return;
	UpdateViewer( SceneNode );
	if( !GIsEditor )
		GetLevel()->FarMoveActor( this, SceneNode->ViewOrigin );
	if( !Skins.Num() || !Skins(0) || !SceneNode->Viewport->bShowWeather )
		return;

	// The corners are placed in the space of the camera, so all particles face it.
	static FWeatherVertices Stream;
	FRawIndexBuffer Triangles;
	Stream.Vertices.Empty( pcl.Num() * 4 );
	Stream.Revision++;
	const FPlane Eye( SceneNode->ViewOrigin, eyeDir );
	for( INT i=0; i<pcl.Num() && Stream.Vertices.Num()<MaxDrawn*4; i++ )
	{
		FWeatherPcl& Particle = pcl(i);
		Particle.Visible = Particle.Life>0.f && Particle.Life>=Particle.HitTime && Eye.PlaneDot(Particle.pos)>=0.f;
		if( !Particle.Visible )
			continue;

		// Fades in and out, twenty times faster at the end of its life.
		const FLOAT Fade	= Particle.Life<0.05f ? Particle.Life/0.05f : (1.f-Particle.Life)/0.95f;
		const DWORD Bright	= appRound( Clamp( 255.f * Fade * Max(Particle.Size*0.5f,1.f) * Particle.DistAtten, 0.f, 255.f ) );
		const DWORD Color	= Bright * 0x01010101;
		const INT Columns	= (INT)numCols;
		const FLOAT U = Particle.frame % Columns * texU, V = Particle.frame / Columns * texV;
		const FVector Here	= SceneNode->WorldToCamera.TransformFVector( Particle.pos );
		const FVector Side( Particle.Size, 0, 0 ), Up( 0, Particle.Size, 0 );
		const INT First		= Stream.Vertices.Num();
		if( WeatherType==WT_Rain )
		{
			// A streak as long as the way of a thirtieth of a second.
			const FVector End = SceneNode->WorldToCamera.TransformFVector( Particle.pos + Particle.Vel * 0.03f );
			Stream.AddCorner( Here + Side, Color, U + texU, V );
			Stream.AddCorner( Here - Side, Color, U, V );
			Stream.AddCorner( End - Side, Color, U, V + texV );
			Stream.AddCorner( End + Side, Color, U + texU, V + texV );
		}
		else
		{
			Stream.AddCorner( Here + Up, Color, U, V );
			Stream.AddCorner( Here - Side, Color, U, V + texV );
			Stream.AddCorner( Here - Up, Color, U + texU, V + texV );
			Stream.AddCorner( Here + Side, Color, U + texU, V );
		}
		const INT Corners[] = { 0, 1, 2, 0, 2, 3 };
		for( INT j=0; j<ARRAY_COUNT(Corners); j++ )
			Triangles.Indices.AddItem( First + Corners[j] );
	}
	if( !Triangles.Indices.Num() )
		return;

	RI->SetMaterial( Skins(0) );
	RI->EnableLighting( 0 );
	RI->SetTransform( TT_WorldToCamera, FMatrix::Identity );
	RI->SetTransform( TT_LocalToWorld, FMatrix::Identity );
	const INT FirstVertex	= RI->SetDynamicStream( VS_FixedFunction, &Stream );
	const INT FirstIndex	= RI->SetDynamicIndexBuffer( &Triangles, FirstVertex );
	RI->DrawPrimitive( PT_TriangleList, FirstIndex, Triangles.Indices.Num()/3, 0, Stream.Vertices.Num()-1 );
	RI->SetTransform( TT_WorldToCamera, SceneNode->WorldToCamera );
	unguard;
}

IMPLEMENT_CLASS(AxWeatherEffect);
