// Direct3D 11 headers and what goes with them. Has to come before the headers of the engine.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11_1.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>

#include <string>
#include <utility>

template<class T> class ComPtr
{
public:
	ComPtr() = default;
	ComPtr(const ComPtr& Other) : Object(Other.Object) { if (Object) Object->AddRef(); }
	ComPtr(ComPtr&& Other) noexcept : Object(Other.Object) { Other.Object = nullptr; }
	~ComPtr() { Reset(); }
	ComPtr& operator=(ComPtr Other) noexcept { std::swap(Object, Other.Object); return *this; }
	void Reset() { if (Object) std::exchange(Object, nullptr)->Release(); }
	T* Get() const { return Object; }
	T* operator->() const { return Object; }
	explicit operator bool() const { return Object != nullptr; }
	// For functions that create an object.
	T** Receive() { Reset(); return &Object; }

private:
	T* Object = nullptr;
};

// The shaders come as text. Their compiler is a part of Windows, loaded here because older ones may not have it.
struct FD3D11Compiler
{
	static bool Compile(const unsigned char* Source, size_t Size, const char* Entry, const char* Profile, ComPtr<ID3DBlob>& Code, std::string& Error,
		const D3D_SHADER_MACRO* Macros = nullptr, UINT Flags = D3DCOMPILE_OPTIMIZATION_LEVEL3);
	static HRESULT Reflect(ID3DBlob* Code, REFIID Interface, void** Reflection);
};

bool D3D11Check(HRESULT Result, const char* Stage, std::string& Error);
