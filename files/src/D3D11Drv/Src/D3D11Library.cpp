#include "D3D11Library.h"

#include <cstdio>

static HMODULE GetCompiler()
{
	static const HMODULE Library = LoadLibraryA("d3dcompiler_47.dll");
	return Library;
}

bool FD3D11Compiler::Compile(const unsigned char* Source, size_t Size, const char* Entry, const char* Profile, ComPtr<ID3DBlob>& Code, std::string& Error,
	const D3D_SHADER_MACRO* Macros, UINT Flags)
{
	const auto Function = reinterpret_cast<pD3DCompile>(GetProcAddress(GetCompiler(), "D3DCompile"));
	if (!Function)
	{
		Error = "d3dcompiler_47.dll is missing";
		return false;
	}
	ComPtr<ID3DBlob> Messages;
	const HRESULT Result = Function(Source, Size, Entry, Macros, nullptr, Entry, Profile, Flags, 0, Code.Receive(), Messages.Receive());
	if (SUCCEEDED(Result))
		return true;
	D3D11Check(Result, Entry, Error);
	if (Messages)
		Error += ": " + std::string(static_cast<const char*>(Messages->GetBufferPointer()), Messages->GetBufferSize());
	return false;
}

HRESULT FD3D11Compiler::Reflect(ID3DBlob* Code, REFIID Interface, void** Reflection)
{
	const auto Function = reinterpret_cast<decltype(&D3DReflect)>(GetProcAddress(GetCompiler(), "D3DReflect"));
	return Function ? Function(Code->GetBufferPointer(), Code->GetBufferSize(), Interface, Reflection) : E_NOTIMPL;
}

bool D3D11Check(HRESULT Result, const char* Stage, std::string& Error)
{
	if (SUCCEEDED(Result))
		return true;
	char Code[16];
	snprintf(Code, sizeof(Code), "0x%08lx", static_cast<unsigned long>(Result));
	Error = std::string(Stage) + " failed with " + Code;
	return false;
}
