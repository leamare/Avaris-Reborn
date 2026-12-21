#pragma once

#include <d3d8.h>

HRESULT D3DLockReadbackSurface(IDirect3DDevice8* Device, IDirect3DSurface8* BackBuffer,
	const D3DSURFACE_DESC& SurfaceDesc, const RECT* Rect,
	IDirect3DSurface8** ReadbackSurface, D3DLOCKED_RECT* LockedRect);
