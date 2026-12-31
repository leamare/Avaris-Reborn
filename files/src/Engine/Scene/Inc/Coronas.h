// The glare around lights. It appears at once and fades when something comes in between.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_CORONAS_H
#define AVARIS_CORONAS_H

class FCoronas
{
public:
	// The light is in the view that will be drawn next.
	void Add(UViewport* Viewport, AActor* Light);
	void Draw(FLevelSceneNode* SceneNode, FRenderInterface* RI);
	void Reset();

private:
	enum { MAX_CORONAS = 128 };

	struct FCorona
	{
		UViewport*	Viewport;
		AActor*		Light;			// may be gone by now
		INT			iActor;			// its place in the level, to find that out
		UBOOL		bInView;		// since the last picture
		DOUBLE		LastDrawn;
		DOUBLE		LastLook;		// when it was last checked whether something is in between
		UBOOL		bHidden;
		FLOAT		Faded;			// from 0 to 1
	};
	FCorona	Coronas[MAX_CORONAS];
	INT		NumCoronas;
	INT		NextReplaced;

	// Whether the light is still there and still has a glare.
	static UBOOL Exists(const ULevel* Level, const FCorona& Corona);
	void Update(FLevelSceneNode* SceneNode, FCorona& Corona, DOUBLE Now);
	void DrawOne(FLevelSceneNode* SceneNode, const FCorona& Corona, FRenderInterface* RI);
};

extern FCoronas GCoronas;

#endif
