// What the engine tells the editor, through UEngine::EdCallback.
#pragma once

enum EEditorEvent
{
	EDC_None,

	// Something else is selected, or was changed.
	EDC_SelChange,
	EDC_SelPolyChange,
	EDC_CurTexChange,
	EDC_CurStaticMeshChange,
	EDC_ActorPropertiesChange,
	EDC_MapChange,
	EDC_CamModeChange,
	EDC_MaterialTreeClick,

	// A window should come up, or be drawn again.
	EDC_Browse,
	EDC_UseCurrent,
	EDC_SurfProps,
	EDC_DisplayLoadErrors,
	EDC_RefreshEditor,					// The number with it: ERefreshEditor.
	EDC_RedrawAllViewports,
	EDC_RedrawCurrentViewport,
	EDC_ViewportsDisableRealtime,
	EDC_ViewportUpdateWindowFrame,

	// Keys for the menu.
	EDC_LoadMap,
	EDC_SaveMap,
	EDC_SaveMapAs,
	EDC_PlayMap,

	// The right mouse button on something.
	EDC_RtClickActor,
	EDC_RtClickActorStaticMesh,
	EDC_RtClickAnimSeq,
	EDC_RtClickMatScene,
	EDC_RtClickPoly,
	EDC_RtClickStaticMesh,
	EDC_RtClickTerrainLayer,
	EDC_RtClickTexture,
	EDC_RtClickWindow,
	EDC_RtClickWindowCanAdd,
};

// Parts of the editor that show old things.
enum ERefreshEditor
{
	ERefreshEditor_Misc					= 1 << 0,		// All that is no browser.
	ERefreshEditor_ActorBrowser			= 1 << 1,
	ERefreshEditor_GroupBrowser			= 1 << 2,
	ERefreshEditor_MeshBrowser			= 1 << 3,
	ERefreshEditor_AnimationBrowser		= 1 << 4,
	ERefreshEditor_MusicBrowser			= 1 << 5,
	ERefreshEditor_PrefabBrowser		= 1 << 6,
	ERefreshEditor_SoundBrowser			= 1 << 7,
	ERefreshEditor_StaticMeshBrowser	= 1 << 8,
	ERefreshEditor_TextureBrowser		= 1 << 9,
	ERefreshEditor_Matinee				= 1 << 10,
	ERefreshEditor_Terrain				= 1 << 11,

	// Without those of actors and textures, which take long.
	ERefreshEditor_AllBrowsers			= ERefreshEditor_GroupBrowser | ERefreshEditor_MeshBrowser | ERefreshEditor_AnimationBrowser
										| ERefreshEditor_MusicBrowser | ERefreshEditor_PrefabBrowser | ERefreshEditor_SoundBrowser
										| ERefreshEditor_StaticMeshBrowser,
};
