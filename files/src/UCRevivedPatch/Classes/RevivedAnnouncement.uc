//==============================================================================
// The glow behind reward announcements such as KILLING SPREE. That of the
// original is brighter than white, which hides its movement, and shows the
// blocks of its compression. src/UCRevivedGlyphs/announcement.py draws it.
//==============================================================================
class RevivedAnnouncement extends Object
	abstract;

var Material	Background;

static function Install( UCHUD H )
{
	// A HUD with a picture of its own keeps it.
	if ( H != None && H.RewardAnnBackMaterial == class'UCHUD'.default.RewardAnnBackMaterial )
		H.RewardAnnBackMaterial = default.Background;
}

defaultproperties
{
	Begin Object Class=TexPanner Name=MovingRays
		Material=Texture'UCRevivedGlyphs.HUD_AnnounceRays'
		PanDirection=(Yaw=0)
		PanRate=0.35
	End Object
	Begin Object Class=Combiner Name=MaskedRays
		CombineOperation=CO_Multiply
		Material1=Texture'UCRevivedGlyphs.HUD_AnnounceMask'
		Material2=MovingRays
	End Object
	Begin Object Class=Combiner Name=GlowWithRays
		CombineOperation=CO_Add
		AlphaOperation=AO_Multiply
		Material1=MaskedRays
		Material2=Texture'UCRevivedGlyphs.HUD_AnnounceGlow'
	End Object
	Begin Object Class=Shader Name=Glow
		Diffuse=GlowWithRays
		OutputBlending=OB_Translucent
	End Object
	Background=Glow
}
