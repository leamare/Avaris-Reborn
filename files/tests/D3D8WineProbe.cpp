#include <windows.h>
#include <d3d8.h>
#include "D3DReadback.h"
#include "d3dx8core.h"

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
		if (!Status)
		{
			D3DMATERIAL8 Material = {};
			Material.Ambient.r = Material.Ambient.g = Material.Ambient.b = Material.Ambient.a = 1.f;
			Material.Diffuse.r = Material.Diffuse.g = Material.Diffuse.b = Material.Diffuse.a = 1.f;
			Material.Specular.r = Material.Specular.g = Material.Specular.b = Material.Specular.a = 1.f;
			Device->SetMaterial(&Material);
			Device->SetRenderState(D3DRS_EMISSIVEMATERIALSOURCE, D3DMCS_COLOR1);
			Device->SetRenderState(D3DRS_LIGHTING, TRUE);
			Device->SetRenderState(D3DRS_COLORVERTEX, TRUE);
			Device->SetRenderState(D3DRS_AMBIENT, D3DCOLOR_ARGB(255, 255, 255, 255));
			struct FWorldColorVertex
			{
				FLOAT Position[3];
				DWORD Diffuse;
				DWORD Specular;
			};
			FWorldColorVertex LitVertices[3];
			for (INT Index = 0; Index < 3; ++Index)
			{
				for (INT Axis = 0; Axis < 3; ++Axis)
				LitVertices[Index].Position[Axis] = Vertices[Index].Position[Axis];
				LitVertices[Index].Diffuse = Vertices[Index].Diffuse;
				LitVertices[Index].Specular = Vertices[Index].Specular;
			}
			Device->SetVertexShader(D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_SPECULAR);
			if (FAILED(Device->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 0, 0, 0), 1.f, 0)) ||
				FAILED(Device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, LitVertices, sizeof(FWorldColorVertex))))
			{
				Status = 21;
				goto Cleanup;
			}
			Readback->Release();
			Readback = NULL;
			if (FAILED(D3DLockReadbackSurface(Device, BackBuffer, SurfaceDesc, NULL, &Readback, &Locked)))
			{
				Status = 22;
				goto Cleanup;
			}
			const DWORD LitPixel = *(const DWORD*)Locked.pBits;
			Readback->UnlockRect();
			char LitOutput[96];
			const int LitLength = wsprintfA(LitOutput, "D3D8 white-ambient COLOR2 pixel ARGB=%08x\n", LitPixel);
			WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), LitOutput, LitLength, &Written, NULL);
			if (LitPixel != D3DCOLOR_ARGB(255, 210, 170, 130))
			{
				Status = 23;
				goto Cleanup;
			}
			for (INT Index = 0; Index < 3; ++Index)
			{
				LitVertices[Index].Diffuse = D3DCOLOR_ARGB(64, 10, 20, 30);
				LitVertices[Index].Specular = D3DCOLOR_ARGB(128, 200, 150, 100);
			}
			Device->SetRenderState(D3DRS_AMBIENT, D3DCOLOR_ARGB(0, 0, 0, 0));
			if (FAILED(Device->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 0, 0, 0), 1.f, 0)) ||
				FAILED(Device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, LitVertices, sizeof(FWorldColorVertex))))
			{
				Status = 35;
				goto Cleanup;
			}
			Readback->Release();
			Readback = NULL;
			if (FAILED(D3DLockReadbackSurface(Device, BackBuffer, SurfaceDesc, NULL, &Readback, &Locked)))
			{
				Status = 36;
				goto Cleanup;
			}
			const DWORD DarkPixel = *(const DWORD*)Locked.pBits;
			Readback->UnlockRect();
			char DarkOutput[96];
			const int DarkLength = wsprintfA(DarkOutput, "D3D8 zero-ambient COLOR2 pixel ARGB=%08x\n", DarkPixel);
			WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), DarkOutput, DarkLength, &Written, NULL);
			if (DarkPixel != D3DCOLOR_ARGB(128, 10, 20, 30))
			{
				Status = 37;
				goto Cleanup;
			}
			for (INT Index = 0; Index < 3; ++Index)
			{
				LitVertices[Index].Diffuse = ExpectedDiffuse;
				LitVertices[Index].Specular = ExpectedSpecular;
			}
			Device->SetRenderState(D3DRS_AMBIENT, D3DCOLOR_ARGB(255, 255, 255, 255));
			Device->SetRenderState(D3DRS_COLORVERTEX, FALSE);
			if (FAILED(Device->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 0, 0, 0), 1.f, 0)) ||
				FAILED(Device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, LitVertices, sizeof(FWorldColorVertex))))
			{
				Status = 38;
				goto Cleanup;
			}
			Readback->Release();
			Readback = NULL;
			if (FAILED(D3DLockReadbackSurface(Device, BackBuffer, SurfaceDesc, NULL, &Readback, &Locked)))
			{
				Status = 39;
				goto Cleanup;
			}
			const DWORD MaterialPixel = *(const DWORD*)Locked.pBits;
			Readback->UnlockRect();
			char MaterialOutput[96];
			const int MaterialLength = wsprintfA(MaterialOutput, "D3D8 vertex-colors-disabled pixel ARGB=%08x\n", MaterialPixel);
			WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), MaterialOutput, MaterialLength, &Written, NULL);
			if (MaterialPixel != D3DCOLOR_ARGB(255, 255, 255, 255))
			{
				Status = 40;
				goto Cleanup;
			}
			Device->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_SPECULAR);
			Device->SetRenderState(D3DRS_LIGHTING, FALSE);
		}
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
		// Exact source FTeamSkinShaderSpecLight sequence, with the same
		// non-gray input textures as the corresponding Vulkan readback test.
		// Expected BGR=(36,36,48): (diffuse + specular*diffuse.a + rim)
		// * vertex lighting * 2 * (1 + team color * team-mask alpha).
		IDirect3DTexture8* ShaderTextures[4] = {NULL, NULL, NULL, NULL};
		const DWORD ShaderPixels[4] = {
			D3DCOLOR_ARGB(255, 64, 48, 32), D3DCOLOR_ARGB(255, 0, 0, 0),
			D3DCOLOR_ARGB(255, 0, 0, 16), D3DCOLOR_ARGB(255, 255, 255, 255)};
		DWORD Shader = 0;
		typedef HRESULT (WINAPI *AssembleShaderFunction)(LPCVOID, UINT, const void*, const void*, DWORD, ID3DXBuffer**, ID3DXBuffer**);
		HMODULE ShaderLibrary = LoadLibraryA("d3dx9_43.dll");
		AssembleShaderFunction AssembleShader = ShaderLibrary ?
			(AssembleShaderFunction)GetProcAddress(ShaderLibrary, "D3DXAssembleShader") : NULL;
		ID3DXBuffer* ShaderCode = NULL;
		ID3DXBuffer* ShaderErrors = NULL;
		const char ShaderSource[] =
			"ps.1.1\r\n"
			"tex t0\r\n" "tex t1\r\n" "tex t2\r\n" "tex t3\r\n"
			"mul r1, t1, t0.a\r\n"
			"add r1, r1, t2\r\n"
			"add r0, t0, r1\r\n"
			"mul_x2 r0, r0, v0\r\n"
			"mul r1, c0, t3.a\r\n"
			"mul r1, r0, r1\r\n"
			"add r0, r0, r1\r\n";
		for (INT Index = 0; Index < 4 && !Status; ++Index)
		{
			if (FAILED(Device->CreateTexture(1, 1, 1, 0, D3DFMT_A8R8G8B8,
				D3DPOOL_MANAGED, &ShaderTextures[Index])))
				Status = 21;
			else
			{
				D3DLOCKED_RECT TextureRect;
				if (FAILED(ShaderTextures[Index]->LockRect(0, &TextureRect, NULL, 0)))
					Status = 22;
				else
				{
					*(DWORD*)TextureRect.pBits = ShaderPixels[Index];
					ShaderTextures[Index]->UnlockRect(0);
				}
			}
			Device->SetTexture(Index, (IDirect3DBaseTexture8*)ShaderTextures[Index]);
		}
		if (!Status && (!AssembleShader || FAILED(AssembleShader(ShaderSource, sizeof(ShaderSource) - 1,
			NULL, NULL, 0, &ShaderCode, &ShaderErrors))))
			Status = 23;
		const char* ShaderError = ShaderErrors ? (const char*)ShaderErrors->GetBufferPointer() : "D3DX9 assembler unavailable";
		if (!Status && (!ShaderCode || FAILED(Device->CreatePixelShader((const DWORD*)ShaderCode->GetBufferPointer(), &Shader))))
		{
			Status = 24;
			if (ShaderErrors)
			{
				WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), ShaderError, ShaderErrors->GetBufferSize(), &Written, NULL);
				WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), "\n", 1, &Written, NULL);
			}
		}
		const FLOAT TeamColor[4] = {0.5f, 0.5f, 0.5f, 1.f};
		for (INT Index = 0; Index < 3; ++Index)
			Vertices[Index].Diffuse = D3DCOLOR_ARGB(255, 64, 64, 64);
		Device->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
		Device->SetPixelShader(Shader);
		Device->SetPixelShaderConstant(0, TeamColor, 1);
		Device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
		if (!Status && (FAILED(Device->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 0, 0, 0), 1.f, 0)) ||
			FAILED(Device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, Vertices, sizeof(FColorVertex)))))
			Status = 25;
		Readback->Release();
		Readback = NULL;
		if (!Status && FAILED(D3DLockReadbackSurface(Device, BackBuffer, SurfaceDesc, NULL, &Readback, &Locked)))
			Status = 26;
		if (!Status)
		{
			const DWORD ShaderPixel = *(const DWORD*)Locked.pBits;
			const INT Blue = ShaderPixel & 255;
			const INT Green = (ShaderPixel >> 8) & 255;
			const INT Red = (ShaderPixel >> 16) & 255;
			if (Blue < 35 || Blue > 37 || Green < 35 || Green > 37 || Red < 47 || Red > 49)
				Status = 27;
			Readback->UnlockRect();
			char ShaderOutput[128];
			const int ShaderLength = wsprintfA(ShaderOutput, "D3D8 team specular+rim pixel ARGB=%08x expected BGR approximately 36,36,48\n", ShaderPixel);
			WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), ShaderOutput, ShaderLength, &Written, NULL);
		}
		for (INT Stage = 0; Stage < 4 && !Status; ++Stage)
		{
			char SampleSource[256];
			const int SampleLength = wsprintfA(SampleSource,
				"ps.1.1\r\ntex t0\r\ntex t1\r\ntex t2\r\ntex t3\r\nmov r0, t%d\r\n", Stage);
			ID3DXBuffer* SampleCode = NULL;
			ID3DXBuffer* SampleErrors = NULL;
			DWORD SampleShader = 0;
			if (FAILED(AssembleShader(SampleSource, SampleLength, NULL, NULL, 0, &SampleCode, &SampleErrors)) ||
				FAILED(Device->CreatePixelShader((const DWORD*)SampleCode->GetBufferPointer(), &SampleShader)))
			{
				Status = 28;
				break;
			}
			Device->SetPixelShader(SampleShader);
			if (FAILED(Device->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 0, 0, 0), 1.f, 0)) ||
				FAILED(Device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, Vertices, sizeof(FColorVertex))))
				Status = 29;
			Readback->Release();
			Readback = NULL;
			if (!Status && FAILED(D3DLockReadbackSurface(Device, BackBuffer, SurfaceDesc, NULL, &Readback, &Locked)))
				Status = 30;
			if (!Status)
			{
				const DWORD SamplePixel = *(const DWORD*)Locked.pBits;
				Readback->UnlockRect();
				if (SamplePixel != ShaderPixels[Stage])
					Status = 31;
			}
			Device->SetPixelShader(0);
			Device->DeletePixelShader(SampleShader);
			SampleCode->Release();
			if (SampleErrors)
				SampleErrors->Release();
		}
		// Re-run the original shader without team color to isolate its rim term.
		const FLOAT ZeroColor[4] = {0.f, 0.f, 0.f, 1.f};
		Device->SetPixelShader(Shader);
		Device->SetPixelShaderConstant(0, ZeroColor, 1);
		if (!Status && (FAILED(Device->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 0, 0, 0), 1.f, 0)) ||
			FAILED(Device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, Vertices, sizeof(FColorVertex)))))
			Status = 32;
		Readback->Release();
		Readback = NULL;
		if (!Status && FAILED(D3DLockReadbackSurface(Device, BackBuffer, SurfaceDesc, NULL, &Readback, &Locked)))
			Status = 33;
		if (!Status)
		{
			const DWORD RimPixel = *(const DWORD*)Locked.pBits;
			const INT Blue = RimPixel & 255;
			const INT Green = (RimPixel >> 8) & 255;
			const INT Red = (RimPixel >> 16) & 255;
			if (Blue < 23 || Blue > 25 || Green < 23 || Green > 25 || Red < 31 || Red > 33)
				Status = 34;
			Readback->UnlockRect();
			char RimOutput[128];
			const int RimLength = wsprintfA(RimOutput, "D3D8 neutral-team specular+rim pixel ARGB=%08x expected BGR approximately 24,24,32\n", RimPixel);
			WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), RimOutput, RimLength, &Written, NULL);
		}
		Device->SetPixelShader(0);
		for (INT Index = 0; Index < 4; ++Index)
		{
			Device->SetTexture(Index, NULL);
			if (ShaderTextures[Index])
				ShaderTextures[Index]->Release();
		}
		if (Shader)
			Device->DeletePixelShader(Shader);
		if (ShaderCode)
			ShaderCode->Release();
		if (ShaderErrors)
			ShaderErrors->Release();
		if (ShaderLibrary)
			FreeLibrary(ShaderLibrary);
		if (Status)
			goto Cleanup;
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
