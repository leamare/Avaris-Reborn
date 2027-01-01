# Licensing

This tree contains code from several sources, each under its own terms.

## Epic Games

The engine, game code, UnrealScript packages, and game data belong to Epic Games, Inc. or their respective owners. They are not covered by the `LICENSE` file, and this repository grants no license to them. Existing copyright and license notices must be preserved.

## Avaris modernization

The new code written for this project, and changes to existing files as far as their authors can license them, are under the Mozilla Public License 2.0 in `LICENSE`. Epic's code and data and third-party components are excluded.

The project's files carry no additional license header. This notice takes its place, as Exhibit A of the license allows.

## References

- [ZooLSmith/avaris-fixes](https://github.com/ZooLSmith/avaris-fixes): reference for minimal D3D, ALAudio, FFmpeg, PC input, and settings patch approaches. No direct source code has been imported at the time of writing.
- [K-Adam/UT2004](https://github.com/K-Adam/UT2004): reference for SDL3/OpenAL and portable-platform architecture. `src/Drivers/Video/OpenGL` started from its `OpenGLDrv` (commit 0f3cb76, Mozilla Public License 2.0) and was modified here; its files name the origin at the top.
- [GloriousEggroll/OpenUT2k4](https://github.com/GloriousEggroll/OpenUT2k4): reference for the behaviour of Unreal Engine 2 in modules rewritten here. `src/Engine/Net` started from its network code (commit a3e35ed) and was changed and completed here; the files name the origin at the top. Copyright (c) 2026 OpenUT2k4 contributors, MIT License, the same text as for AMD FidelityFX Super Resolution 1 below.
- [dpjudas/SurrealEngine](https://github.com/dpjudas/SurrealEngine): `src/Engine/World/Src/LipSync.cpp` started from its lip sync (commit 8291c70) and was modified here; the file names the origin at the top. Copyright (c) 2021-2026 Magnus Norddahl, Lupert Everett and contributors, zlib License:

  > This software is provided 'as-is', without any express or implied warranty. In no event will the authors be held liable for any damages arising from the use of this software. Permission is granted to anyone to use this software for any purpose, including commercial applications, and to alter it and redistribute it freely, subject to the following restrictions:
  >
  > 1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is not required.
  > 2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
  > 3. This notice may not be removed or altered from any source distribution.

- [AMD FidelityFX Super Resolution 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR): the edge adaptive upsampling (EASU) in `src/Drivers/Video/Common/Shaders/TextureFilter.glsl`, `src/Drivers/Video/Common/Shaders/Upscale.glsl` and `src/Drivers/Video/Common/Src/TextureUpscale.cpp` and the sharpening (RCAS) in `Upscale.glsl` follow its algorithms and constants. Copyright (c) 2021 Advanced Micro Devices, Inc., MIT License:

  > Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
  >
  > The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
  >
  > THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

- [AMD FidelityFX SDK](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK) 1.1.4: the FSR 3 upscaler in `src/ThirdParty/FidelityFX`, unmodified files of the SDK. Copyright (c) 2024 Advanced Micro Devices, Inc., MIT License, the text is in `src/ThirdParty/FidelityFX/LICENSE.txt`.

Any future imported implementation must retain its notices and be identified here and in the relevant README.

## Third parties

Bundled or linked libraries retain their own licenses. The packages made by `package.sh` contain SDL3 (zlib License), FFmpeg (LGPL 2.1 or later, built without GPL parts, from the unmodified release that `tests/windows_d3d_runtime.py` names) and OpenAL Soft (LGPL 2 or later; for Windows the unmodified DLL of its authors), all as separate shared libraries that can be replaced.

`src/ThirdParty/zlib` has the unmodified files of zlib 1.4 that the engine needs. Copyright (C) 1995-2026 Jean-loup Gailly and Mark Adler, zlib License, the text is in `src/ThirdParty/zlib/LICENSE`.

`src/ThirdParty/bcdec` decodes compressed textures. Copyright (c) 2022 Sergii Kudlai, MIT License or public domain (The Unlicense), the text is in `src/ThirdParty/bcdec/LICENSE`.

`src/ThirdParty/stb` compresses textures (`stb_dxt.h`) and makes the terrain noise of UnrealEd (`stb_perlin.h`). Copyright (c) 2017 Sean Barrett, MIT License or public domain (The Unlicense), the text is in `src/ThirdParty/stb/LICENSE`.

`src/ThirdParty/libunibreak` finds the places where a line of text can break. Copyright (C) Wu Yongwei, Tom Hacohen, Petr Filipsky and Andreas Röver, zlib License, the text is in `src/ThirdParty/libunibreak/LICENSE`.

`src/ThirdParty/meshoptimizer` makes strips of triangles and orders them for the graphics card. Copyright (c) 2016-2026 Arseny Kapoulkine, MIT License, the text is in `src/ThirdParty/meshoptimizer/LICENSE`.

`src/ThirdParty/imgui` is [Dear ImGui](https://github.com/ocornut/imgui) 1.93.1, branch docking, with its SDL3 backend, unmodified. The interface of the editor is made with it. Copyright (c) 2014-2026 Omar Cornut, MIT License, the text is in `src/ThirdParty/imgui/LICENSE`.

Builds contain [Bullet](https://github.com/bulletphysics/bullet3) 3.25, zlib License. `tools/fetch_bullet.py` fetches its unmodified source, it is not in this repository. The option `AVARIS_BULLET=OFF`, or `--no-bullet` for Windows, builds without it.

Builds contain [PocketSphinx](https://github.com/cmusphinx/pocketsphinx) (commit f20ff1b) and its model of English phonemes, which find the shapes of a mouth for a voice. Copyright (c) 1999-2016 Carnegie Mellon University, the model Copyright (c) 2015 Alpha Cephei Inc., BSD License; the texts are `LICENSE` and `README` in `System/Speech` of a build. `tools/fetch_pocketsphinx.py` fetches the unmodified source, it is not in this repository. The option `AVARIS_SPEECH=OFF` builds the Linux version without it. How it is set up follows [Rhubarb Lip Sync](https://github.com/DanielSWolf/rhubarb-lip-sync) by Daniel S. Wolf.

Builds contain the libraries for direct connections between players. `tools/fetch_webrtc.py` fetches their source, it is not in this repository. Packages have the texts of the licenses in `Help`.

- [libdatachannel](https://github.com/paullouisageneau/libdatachannel) 0.25.1 by Paul-Louis Ageneau and contributors, Mozilla Public License 2.0, unmodified.
- [libjuice](https://github.com/paullouisageneau/libjuice) (commit 637a613) by Paul-Louis Ageneau and contributors, Mozilla Public License 2.0, changed by `src/ThirdParty/libjuice/relay-peers.patch`.
- [usrsctp](https://github.com/sctplab/usrsctp) (commit b80710d), Copyright (c) 2015 Randall Stewart and Michael Tuexen, BSD License, unmodified.
- [plog](https://github.com/SergiusTheBest/plog) (commit 94899e0), Copyright (c) 2022 Sergey Podobry, MIT License, unmodified.
- [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) 3.6.8 by the Mbed TLS Contributors, Apache License 2.0, unmodified.

`src/Assets/Michroma-Regular.ttf` is the font Michroma. The installation window uses it, and the game takes letters from it that its own fonts do not have. Copyright 2011 The Michroma Project Authors, SIL Open Font License 1.1, the text is in `src/Assets/Michroma-OFL.txt`.

`src/Assets/Tektur-SemiBold.ttf` is the font Tektur, for Russian. Copyright 2023 The Tektur Project Authors, SIL Open Font License 1.1, the text is in `src/Assets/Tektur-OFL.txt`.

`src/Assets/JetBrainsMono.ttf` is the font of the script editor, the Latin and Cyrillic letters of [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) 2.304. Copyright 2020 The JetBrains Mono Project Authors, SIL Open Font License 1.1, the text is in `src/Assets/JetBrainsMono-OFL.txt`.

`src/Assets/TablerIcons.ttf` has the icons of the editor, a part of the font of [Tabler Icons](https://github.com/tabler/tabler-icons) 3.65.0. Copyright (c) 2020-2026 Paweł Kuna, MIT License, the text is in `src/Assets/Tabler-MIT.txt`.

The logo of the game (`src/Assets/Logo.png`) is artwork and a trademark of Epic Games, scaled down, and the icon (`src/Help/Avaris.png`, `src/Assets/Avaris.ico`) is the ball of that logo, redrawn. They only name the game this engine runs, and the license of the project does not cover them.

Nothing in this notice grants rights to game assets or redistributed proprietary runtimes.
