// The renderers a player can choose, the preferred one first: X( module, class, library of the system, title ).
#pragma once

#ifdef _WIN32
#define FOR_EACH_RENDERER( X ) \
	X( "D3D11Drv",	"D3D11Drv.D3D11RenderDevice",	"d3d11.dll",	"DIRECT3D 11" ) \
	X( "VulkanDrv",	"VulkanDrv.VulkanRenderDevice",	"vulkan-1.dll",	"VULKAN" ) \
	X( "OpenGLDrv",	"OpenGLDrv.OpenGLRenderDevice",	"opengl32.dll",	"OPENGL" ) \
	X( "D3DDrv",	"D3DDrv.D3DRenderDevice",		"d3d8.dll",		"DIRECT3D 8" )
#else
#define FOR_EACH_RENDERER( X ) \
	X( "VulkanDrv",	"VulkanDrv.VulkanRenderDevice",	"libvulkan.so.1",	"VULKAN" ) \
	X( "OpenGLDrv",	"OpenGLDrv.OpenGLRenderDevice",	"libGLESv2.so.2",	"OPENGL" )
#endif
