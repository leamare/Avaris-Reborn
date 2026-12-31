// A renderer that draws nothing.

#include "Engine.h"
#include "NullRenderDevice.h"

IMPLEMENT_CLASS(UNullRenderDevice);

UBOOL UNullRenderDevice::SetRes(UViewport* Viewport, INT NewX, INT NewY, UBOOL Fullscreen, INT ColorBytes, UBOOL bSaveSize)
{
	return Viewport->ResizeViewport(BLIT_Direct3D, NewX, NewY);
}
