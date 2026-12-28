The upscaler of [FidelityFX SDK](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK) 1.1.4 (FSR 3.1.4), MIT License, see `LICENSE.txt`.

Only what the upscaler needs, in the folders of the SDK and without changes. `Portability.h` belongs to this project, and so do the backends, `src/VulkanDrv/Src/VulkanFSR.cpp` and `src/D3D11Drv/Src/D3D11FSR.cpp`. What the Direct3D 11 compiler needs in another way, `cmake/FlattenShader.cmake` replaces in the build.
