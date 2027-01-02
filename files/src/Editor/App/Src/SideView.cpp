// A view as a picture in a window.
#include "SideView.h"

#include "EditorTools.h"
#include "GuiDrawing.h"

UBOOL FSideView::Open(const TCHAR* Name)
{
	guard(FSideView::Open);
	if (!View)
	{
		View = CastChecked<USDLViewport>(GUnrealEd->Client->NewViewport(Name));
		if (!View->Actor)
			GUnrealEd->Level->SpawnViewActor(View);
		View->Input->Init(View);
		View->OpenWindow(0, 0, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE);
	}
	if (!View->Actor)
		return 0;
	View->Actor->bHiddenEd = 1;
	// As the game sees it.
	View->Actor->RendMap = REN_MatineePreview;
	View->Actor->ShowFlags = (SHOW_GameDefault & ~(SHOW_PlayerCtrl | SHOW_RealTime)) | SHOW_MovingBrushes;
	return 1;
	unguard;
}

void FSideView::Show(const ImVec2& Size)
{
	guard(FSideView::Show);
	const ImVec2 Scale = ImGui::GetIO().DisplayFramebufferScale;
	Width = Clamp(appRound(Size.x * Scale.x), 32, 2048);
	Height = Clamp(appRound(Size.y * Scale.y), 32, 2048);
	if (!Picture || Picture->GetWidth() != Width || Picture->GetHeight() != Height)
		Picture = std::make_unique<FAuxRenderTarget>(Width, Height, TEXF_RGBA8);
	bVisible = 1;
	ImGui::Image(GuiPicture(Picture.get()), Size);
	unguard;
}

void FSideView::Draw(const std::function<void(FRenderInterface* RI, FAuxRenderTarget* Target, INT Width, INT Height)>& Render)
{
	guard(FSideView::Draw);
	if (!bVisible || !View || !View->Actor || !Picture)
		return;
	View->OffsetX = View->OffsetY = 0;
	View->SizeX = Width;
	View->SizeY = Height;
	if (!View->Lock())
		return;
	FRenderInterface* const RI = View->RI;
	RI->PushState();
	View->Canvas->Update();
	if (RI->SetRenderTarget(Picture.get()))
	{
		Render(RI, Picture.get(), Width, Height);
		RI->ResetViewport();
	}
	RI->PopState();
	RI->ResetRenderTarget();
	View->Unlock();
	View->PendingFrame = 0;
	View->DirtyViewport = 0;
	unguard;
}
