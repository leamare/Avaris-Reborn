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
	if (!Status)
	{
		struct FColorVertex
		{
			FLOAT Position[4];
			DWORD Diffuse;
			DWORD Specular;
		};
		const DWORD ExpectedDiffuse = D3DCOLOR_ARGB(255, 10, 20, 30);
		const DWORD ExpectedSpecular = D3DCOLOR_ARGB(255, 200, 150, 100);
		FColorVertex Vertices[3];
		for (INT Index = 0; Index < 3; ++Index)
		{
			Vertices[Index].Position[0] = Index == 1 ? 3.f : -1.f;
			Vertices[Index].Position[1] = Index == 2 ? -3.f : 1.f;
			Vertices[Index].Position[2] = 0.f;
			Vertices[Index].Position[3] = 1.f;
			Vertices[Index].Diffuse = ExpectedDiffuse;
			Vertices[Index].Specular = ExpectedSpecular;
		}
		Device->SetRenderState(D3DRS_LIGHTING, FALSE);
		Device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
		Device->SetRenderState(D3DRS_COLORVERTEX, FALSE);
		Device->SetRenderState(D3DRS_DIFFUSEMATERIALSOURCE, D3DMCS_COLOR2);
		Device->SetRenderState(D3DRS_AMBIENTMATERIALSOURCE, D3DMCS_COLOR2);
		Device->SetRenderState(D3DRS_SPECULARMATERIALSOURCE, D3DMCS_MATERIAL);
		Device->SetTexture(0, NULL);
		Device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
		Device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
		Device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
		Device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
		Device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
		Device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
		Device->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_SPECULAR);
		if (FAILED(Device->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 0, 0, 0), 1.f, 0)) ||
			FAILED(Device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, Vertices, sizeof(FColorVertex))))
		{
			Status = 14;
			goto Cleanup;
		}
		Readback->Release();
		Readback = NULL;
		if (FAILED(D3DLockReadbackSurface(Device, BackBuffer, SurfaceDesc, NULL, &Readback, &Locked)))
		{
			Status = 15;
			goto Cleanup;
		}
		const DWORD ColorPixel = *(const DWORD*)Locked.pBits;
		Readback->UnlockRect();
		char Output[96];
		const int OutputLength = wsprintfA(Output, "D3D8 unlit diffuse-stage pixel ARGB=%08x\n", ColorPixel);
		DWORD Written = 0;
		WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), Output, OutputLength, &Written, NULL);
		Status = ColorPixel == ExpectedDiffuse ? 0 : ColorPixel == ExpectedSpecular ? 16 : 17;
		for (int CullCase = 0; CullCase < 4 && !Status; ++CullCase)
		{
			Device->SetRenderState(D3DRS_CULLMODE, CullCase % 2 == 0 ? D3DCULL_CW : D3DCULL_CCW);
			FColorVertex CullVertices[3] = {Vertices[0], Vertices[1], Vertices[2]};
			if (CullCase >= 2)
			{
				FColorVertex Swap = CullVertices[1];
				CullVertices[1] = CullVertices[2];
				CullVertices[2] = Swap;
			}
			if (FAILED(Device->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 0, 0, 0), 1.f, 0)) ||
				FAILED(Device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, CullVertices, sizeof(FColorVertex))))
			{
				Status = 18;
				goto Cleanup;
			}
			Readback->Release();
			Readback = NULL;
			if (FAILED(D3DLockReadbackSurface(Device, BackBuffer, SurfaceDesc, NULL, &Readback, &Locked)))
			{
				Status = 19;
				goto Cleanup;
			}
			const DWORD CullPixel = *(const DWORD*)Locked.pBits;
			const DWORD ExpectedCullPixel = (CullCase == 0 || CullCase == 3) ? ExpectedDiffuse : D3DCOLOR_ARGB(255, 0, 0, 0);
			if (CullPixel != ExpectedCullPixel)
				Status = 20;
			Readback->UnlockRect();
			char CullOutput[96];
			const int CullLength = wsprintfA(CullOutput, "D3D8 cull mode=%s pixel ARGB=%08x\n", CullCase % 2 == 0 ? "CW" : "CCW", CullPixel);
			WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), CullOutput, CullLength, &Written, NULL);
		}
	}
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
