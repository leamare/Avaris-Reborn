//==============================================================================
// The banner behind reward announcements such as KILLING SPREE: the glow and
// the moving wisps of the original. The mask of the original shows the blocks of
// its compression, and its right end as a line at the left end. That and the
// soft left end are from src/UCRevivedGlyphs/announcement.py.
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
	Begin Object Class=Combiner Name=MaskedWisps
		CombineOperation=CO_Multiply
		Material1=Texture'UCRevivedGlyphs.HUD_AnnounceMask'
		Material2=TexPanner'T_HUD.HUD_Overlay_Ann_Effect_Pan'
	End Object
	Begin Object Class=Combiner Name=GlowWithWisps
		CombineOperation=CO_Add
		AlphaOperation=AO_Multiply
		Material1=MaskedWisps
		Material2=Texture'T_HUD.HUD_Overlay_Ann_Wispy'
	End Object
	Begin Object Class=Combiner Name=FadedGlow
		CombineOperation=CO_Multiply
		AlphaOperation=AO_Multiply
		Material1=GlowWithWisps
		Material2=Texture'UCRevivedGlyphs.HUD_AnnounceFade'
	End Object
	Begin Object Class=Shader Name=Glow
		Diffuse=FadedGlow
		OutputBlending=OB_Translucent
	End Object
	Background=Glow
}
