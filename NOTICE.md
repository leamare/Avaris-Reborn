# Licensing

This repository contains patches to the original source and newly written systems, each under its own terms. The original source itself, Xbox executables and the content of the game are not included. Exceptions are the lines a patch quotes, the default settings in `Default.ini` and `DefUser.ini`, and declarations in headers whose names and order the scripts of the game require.

## Epic Games

The original engine, game code, UnrealScript packages, and game data belong to Epic Games, Inc. or their respective owners. They are not covered by the `LICENSE` file, and this repository grants no license to them. Existing copyright and license notices must be preserved.

## Avaris modernization

The new code written for this project, the patch transformations, and changes to existing files as far as their authors can license them, are under the Mozilla Public License 2.0 in `LICENSE`. Epic's code and data and third-party components are excluded.

The project's files carry no additional license header. This notice takes its place, as Exhibit A of the license allows.

## References

- [ZooLSmith/avaris-fixes](https://github.com/ZooLSmith/avaris-fixes): reference for minimal D3D, ALAudio, FFmpeg, PC input, and settings patch approaches. No direct source code has been imported at the time of writing.
- [K-Adam/UT2004](https://github.com/K-Adam/UT2004): reference for SDL3/OpenAL and portable-platform architecture. `files/src/Drivers/Video/OpenGL` started from its `OpenGLDrv` (commit 0f3cb76, Mozilla Public License 2.0) and was modified here; its files name the origin at the top.
- [GloriousEggroll/OpenUT2k4](https://github.com/GloriousEggroll/OpenUT2k4): reference for the behaviour of Unreal Engine 2 in modules rewritten here. `files/src/Engine/Net` started from its network code (commit a3e35ed) and was changed and completed here; the files name the origin at the top. Copyright (c) 2026 OpenUT2k4 contributors, MIT License, the same text as for AMD FidelityFX Super Resolution 1 below.
- [dpjudas/SurrealEngine](https://github.com/dpjudas/SurrealEngine): `files/src/Engine/World/Src/LipSync.cpp` and `files/src/Drivers/Audio/OpenAL/Inc/VoiceLoudness.h` started from its lip sync (commit 8291c70) and were modified here; the files name the origin at the top. Copyright (c) 2021-2026 Magnus Norddahl, Lupert Everett and contributors, zlib License:

  > This software is provided 'as-is', without any express or implied warranty. In no event will the authors be held liable for any damages arising from the use of this software. Permission is granted to anyone to use this software for any purpose, including commercial applications, and to alter it and redistribute it freely, subject to the following restrictions:
  >
  > 1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is not required.
  > 2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
  > 3. This notice may not be removed or altered from any source distribution.

- [AMD FidelityFX Super Resolution 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR): the edge adaptive upsampling (EASU) in `files/src/Drivers/Video/Common/Shaders/TextureFilter.glsl`, `files/src/Drivers/Video/Common/Shaders/Upscale.glsl` and `files/src/Drivers/Video/Common/Src/TextureUpscale.cpp` and the sharpening (RCAS) in `Upscale.glsl` follow its algorithms and constants. Copyright (c) 2021 Advanced Micro Devices, Inc., MIT License:

  > Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
  >
  > The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
  >
  > THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

- [AMD FidelityFX SDK](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK) 1.1.4: the FSR 3 upscaler in `files/src/ThirdParty/FidelityFX`, unmodified files of the SDK. Copyright (c) 2024 Advanced Micro Devices, Inc., MIT License, the text is in `files/src/ThirdParty/FidelityFX/LICENSE.txt`.

Any future imported implementation must retain its notices and be identified here and in the relevant README.

## Third parties

Bundled or linked libraries retain their own licenses. The packages made by `package.sh` contain SDL3 (zlib License), FFmpeg (LGPL 2.1 or later, built without GPL parts, from the unmodified release that `tests/windows_d3d_runtime.py` names) and OpenAL Soft (LGPL 2 or later; for Windows the unmodified DLL of its authors), all as separate shared libraries that can be replaced.

`files/src/ThirdParty/zlib` has the unmodified files of zlib 1.4 that the engine needs. Copyright (C) 1995-2026 Jean-loup Gailly and Mark Adler, zlib License, the text is in `files/src/ThirdParty/zlib/LICENSE`.

Unmodified files of these libraries are in `files/src/ThirdParty`, each with its license in `LICENSE` and its version in `README.md`:

- [bcdec](https://github.com/iOrange/bcdec), Copyright (c) 2022 Sergii Kudlai, MIT License
- [stb_dxt and stb_perlin](https://github.com/nothings/stb), Copyright (c) 2017 Sean Barrett, MIT License
- [libunibreak](https://github.com/adah1972/libunibreak), Copyright (C) Wu Yongwei, Tom Hacohen, Petr Filipsky and Andreas Röver, zlib License
- [meshoptimizer](https://github.com/zeux/meshoptimizer), Copyright (c) 2016-2026 Arseny Kapoulkine, MIT License

Builds contain [Bullet](https://github.com/bulletphysics/bullet3) 3.25, zlib License. `tools/fetch_bullet.py` fetches its unmodified source, it is not in this repository. The option `AVARIS_BULLET=OFF`, or `--no-bullet` for Windows, builds without it.

The font of the installation window, `files/src/Assets/SetupFont.png`, is drawn from Michroma. Copyright 2011 The Michroma Project Authors, SIL Open Font License 1.1, the text is in `files/src/Assets/SetupFont-OFL.txt`.

The logo of the game (`files/src/Assets/Logo.png`) is artwork and a trademark of Epic Games, scaled down, and the icon (`files/src/Help/Avaris.png`, `files/src/Assets/Avaris.ico`) is the ball of that logo, redrawn. They only name the game this engine runs, and the license of the project does not cover them.

Nothing in this notice grants rights to game assets or redistributed proprietary runtimes.
