//==============================================================================
// A fighter that stands in a menu, for those of whom there is no picture. Only
// DrawActorTile shows it: it stands far outside of the map, with its own lights.
//==============================================================================
class RevivedMannequin extends Actor;

var UCHead					Head;
var RevivedMannequinLight	Lights[2];
var class<UCPawn>			Look;

var() vector	LightPlaces[2];
var() byte		LightStrengths[2], LightHues[2];
var() float		ViewDistance, ViewHeight, ViewAngle, HugeViewAngle;
var() rotator	ViewSide;
var() name		Poses[2];

event PostBeginPlay()
{
	local int i;

	Super.PostBeginPlay();
	for ( i = 0; i < ArrayCount(Lights); i++ )
	{
		Lights[i] = Spawn(class'RevivedMannequinLight',,, Location + LightPlaces[i]);
		if ( Lights[i] != None )
		{
			Lights[i].LightBrightness = LightStrengths[i];
			Lights[i].LightHue = LightHues[i];
		}
	}
}

event Destroyed()
{
	local int i;

	if ( Head != None )
		Head.Destroy();
	Head = None;
	for ( i = 0; i < ArrayCount(Lights); i++ )
	{
		if ( Lights[i] != None )
			Lights[i].Destroy();
		Lights[i] = None;
	}
	Super.Destroyed();
}

final function SetLook( class<UCPawn> NewLook )
{
	local int i;

	if ( NewLook == None || NewLook == Look )
		return;
	Look = NewLook;

	Skins.Length = 0;
	LinkMesh(Mesh(DynamicLoadObject(Look.default.BodyMeshString, class'Mesh')));
	CopyMaterialsToSkins(true);
	for ( i = 0; i < Skins.Length && i < Look.default.BodySkinStrings.Length; i++ )
		if ( Look.default.BodySkinStrings[i] != "" )
			Skins[i] = Material(DynamicLoadObject(Look.default.BodySkinStrings[i], class'Material'));

	if ( Head != None )
		Head.Destroy();
	Head = None;
	if ( Look.default.HeadMeshString != "" )
	{
		Head = Spawn(class'UCHead', Self,, Location, Rotation);
		Head.bUseOwnerVis = true;
		Head.SetBase(Self);
		Head.LinkMesh(Mesh(DynamicLoadObject(Look.default.HeadMeshString, class'Mesh')));
		Head.SetRotation(Rotation);
		Head.CopyMaterialsToSkins(false);
		for ( i = 0; i < Head.Skins.Length && Look.default.HeadSkinString != ""; i++ )
			Head.Skins[i] = Material(DynamicLoadObject(Look.default.HeadSkinString, class'Material'));
	}

	for ( i = 0; i < Look.default.AnimationSets.Length; i++ )
		if ( Look.default.AnimationSets[i] != "" )
			LinkSkelAnim(MeshAnimation(DynamicLoadObject(Look.default.AnimationSets[i], class'MeshAnimation')));
	for ( i = 0; i < ArrayCount(Poses); i++ )
		if ( HasAnim(Poses[i]) )
		{
			LoopAnim(Poses[i]);
			break;
		}
}

final function Show( Canvas C, float X, float Y, float XL, float YL )
{
	local vector Middle, Eye;
	local bool bHuge;

	bHuge = Look.default.CollisionHeight >= 56;
	Middle = Location;
	Middle.Z += ViewHeight;
	Eye = Middle + ViewDistance * vector(Rotation + ViewSide);
	C.SetPos(X, Y);
	C.DrawActorTile(Self, XL, YL, rotator(Middle - Eye), Eye, bHuge ? HugeViewAngle : ViewAngle);
}

defaultproperties
{
	DrawType=DT_Mesh
	RemoteRole=ROLE_None
	bCollideActors=false
	bCollideWorld=false
	bBlockActors=false
	bAlwaysTick=true
	// It stands in no room, so every line to its lights ends in a wall.
	bLightingVisibility=false
	AmbientGlow=32
	MaxLights=4

	LightPlaces(0)=(X=90,Y=-70,Z=80)
	LightPlaces(1)=(X=-50,Y=90,Z=50)
	LightStrengths(0)=170
	LightStrengths(1)=150
	LightHues(0)=28
	LightHues(1)=140
	ViewDistance=150
	ViewHeight=1
	ViewAngle=27
	HugeViewAngle=36
	ViewSide=(Yaw=3000)

	Poses(0)=Idle_Ready_Melee
	Poses(1)=Idle_Ready_Race
}
