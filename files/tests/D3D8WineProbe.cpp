#include <windows.h>
#include <d3d8.h>
#include "D3DReadback.h"

extern "C" int _fltused = 0;

extern "C" void mainCRTStartup()
{
	UINT Status = 1;
	IDirect3D8* D3D = NULL;
	IDirect3DDevice8* Device = NULL;
	IDirect3DSurface8* BackBuffer = NULL;
	IDirect3DSurface8* Readback = NULL;
	D3DPRESENT_PARAMETERS Parameters;
	D3DLOCKED_RECT Locked;
	DWORD Pixel = 0;
	HWND Window = CreateWindowExA(0, "static", "Avaris D3D8 probe", WS_OVERLAPPED,
		0, 0, 64, 64, NULL, NULL, GetModuleHandleA(NULL), NULL);
	if (!Window)
	{
		Status = 4;
		goto Cleanup;
	}
	D3D = Direct3DCreate8(D3D_SDK_VERSION);
	if (!D3D)
	{
		Status = 2;
		goto Cleanup;
	}
	ZeroMemory(&Parameters, sizeof(Parameters));
	Parameters.BackBufferWidth = 64;
	Parameters.BackBufferHeight = 64;
	Parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
	Parameters.BackBufferCount = 1;
	Parameters.MultiSampleType = D3DMULTISAMPLE_NONE;
	Parameters.SwapEffect = D3DSWAPEFFECT_COPY;
	Parameters.hDeviceWindow = Window;
	Parameters.Windowed = TRUE;
	if (FAILED(D3D->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, Window,
		D3DCREATE_SOFTWARE_VERTEXPROCESSING, &Parameters, &Device)))
	{
		Status = 5;
		goto Cleanup;
	}
	if (FAILED(Device->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 1, 2, 3), 1.f, 0)))
	{
		Status = 6;
		goto Cleanup;
	}
	if (FAILED(Device->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &BackBuffer)))
	{
		Status = 7;
		goto Cleanup;
	}
	D3DSURFACE_DESC SurfaceDesc;
	if (FAILED(BackBuffer->GetDesc(&SurfaceDesc)))
	{
		Status = 7;
		goto Cleanup;
	}
	if (FAILED(D3DLockReadbackSurface(Device, BackBuffer, SurfaceDesc, NULL, &Readback, &Locked)))
	{
		Status = 11;
		goto Cleanup;
	}
	if (Readback == BackBuffer)
	{
		Status = 13;
		goto Cleanup;
	}
	Pixel = *(const DWORD*)Locked.pBits;
	Readback->UnlockRect();
	Status = Pixel == D3DCOLOR_ARGB(255, 1, 2, 3) ? 0 : 9;
	if (FAILED(Device->Present(NULL, NULL, NULL, NULL)) && !Status)
		Status = 10;
Cleanup:
	if (Readback)
		Readback->Release();
	if (BackBuffer)
		BackBuffer->Release();
	if (Device)
		Device->Release();
	if (D3D)
		D3D->Release();
	if (Window)
		DestroyWindow(Window);
	ExitProcess(Status);
}
