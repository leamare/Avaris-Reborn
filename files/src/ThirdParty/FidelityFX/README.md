The upscaler of [FidelityFX SDK](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK) 1.1.4 (FSR 3.1.4), MIT License, see `LICENSE.txt`.

Only what the upscaler needs, in the folders of the SDK and without changes. `Portability.h` belongs to this project, and so do the backends, `src/Drivers/Video/Vulkan/Src/VulkanFSR.cpp` and `src/Drivers/Video/D3D11/Src/D3D11FSR.cpp`. What the Direct3D 11 compiler needs in another way, `cmake/FlattenShader.cmake` replaces in the build.
