#include "D3DReadback.h"

HRESULT D3DLockReadbackSurface(IDirect3DDevice8* Device, IDirect3DSurface8* BackBuffer,
	const D3DSURFACE_DESC& SurfaceDesc, const RECT* Rect,
	IDirect3DSurface8** ReadbackSurface, D3DLOCKED_RECT* LockedRect)
{
	if (!Device || !BackBuffer || !ReadbackSurface || !LockedRect)
		return E_INVALIDARG;
	*ReadbackSurface = NULL;
	HRESULT Result = BackBuffer->LockRect(LockedRect, const_cast<RECT*>(Rect), D3DLOCK_READONLY);
	if (SUCCEEDED(Result))
	{
		BackBuffer->AddRef();
		*ReadbackSurface = BackBuffer;
		return S_OK;
	}
	IDirect3DSurface8* SystemSurface = NULL;
	Result = Device->CreateImageSurface(SurfaceDesc.Width, SurfaceDesc.Height, SurfaceDesc.Format, &SystemSurface);
	if (FAILED(Result))
		return Result;
	Result = Device->CopyRects(BackBuffer, NULL, 0, SystemSurface, NULL);
	if (SUCCEEDED(Result))
		Result = SystemSurface->LockRect(LockedRect, const_cast<RECT*>(Rect), D3DLOCK_READONLY);
	if (FAILED(Result))
	{
		SystemSurface->Release();
		return Result;
	}
	*ReadbackSurface = SystemSurface;
	return S_OK;
}
