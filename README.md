# Avaris Reborn

<p align="center"><img src="files/src/Assets/Logo.png" alt="Unreal Championship 2: The Liandri Conflict" width="380"></p>

A set of patches for the Unreal Championship 2 codebase to make it complete and modernize it.

Final goal is to get the game playable and accessible on modern systems, using compiled build of the engine from this repo + assets from the original disc image.

Currently this repository only has patches you have to apply to Avaris codebase to get the full version of the code, along with tooling to do this. Assets come from the original disc image.

This project was inspired by [UT2004-modernized](https://github.com/K-Adam/UT2004).

Improvements compared to 2021 leak
- Linux native build
- Working OpenAL sound
- Vulkan, OpenGL renderers, Direct3D 11 on Windows
- SDL3
- Fixed and complete DX8 renderer (only in the patched branch for now, likely going to be dropped)
- Antialiasing (FXAA, SSAA 2x)
- Option to upscale the image with FSR
- Texture filters - including bicubic and FSR for sharper look on upscaled textures
- 2x texture upscaling at load, for menus and HUD or for all textures
- 64bit
- Build scripts moved from MSVS to clang/cmake
- Re-enabled in-game cursor, proper mouse and keyboard input
- Separate modification of the game's menu system, adding PC settings and UT2k style network play
- Launcher/installer, which unpacks resources from the official disc image
- Widescreen HUD, general HUD improvements
- Reconstruction of video playback between matches and special effects during gameplay
- Fixed buffer overflow issue in netcode
- Improved fonts and UI rendering and open font for non-latin glyphs

Tested and should be fully working
- Launcher-installer and image unpacking
- Single player campaign and progression
- FSR texture filters, upscaling
- Vulkan renderer

What should work, but currently not tested (list to be updated)
- Network play (tested on local machine with two game clients)
- OpenSpy compatible master servers
- Dedicated server
- UnrealEd patches
- Windows build
- Android/Mac/Web builds

## NOTICE

Unreal Championship 2: The Liandri Conflict is a game by Epic Games, trademark owned by them. The logo of the game is artwork and a trademark of Epic Games, same applies to the game icon.

The project started as a set of patches for the original leaked codebase of UC2, and the patches are preserved in the Avaris-Patches branch. While Epic Games seems to be fairly open to such projects based on other UT games, all proprietary components of the original game's engine were replaced with their counterparts from (or based on) open source reimplementations.

A lot of the components are modified parts of one of the repositories below or was rewritten. While it probably doesn't exactly qualify as a clean room implementation (if it was a set of patches initially, then one can make a point, that these are derivatives of Epic's own work), switching as many of the components as possible to components from reimplementations (or at least to parts of the publicly available and blessed by Epic, with modifications to reach feature parity). Some parts were remade with a focus on preserving the compatibility and interfaces and deliberately reusing parts of open source projects to distance from the original. The structure of the code base is more or less similar, interfaces are compatible, but the actual contents are different.

This makes this project more akin to a Frankenstein made from different parts from different projects and made to work together. The original patched engine served as a starting point there. You can still switch to the patched branch if need be.

To install and play the game you still need a legally obtained image of the original game. Nothing in this notice grants rights to game assets or redistributed proprietary runtimes.

- Open Source repositories used as references for implementations of some of the systems
  - [ZooLSmith/avaris-fixes](https://github.com/ZooLSmith/avaris-fixes) - Another repository of similar nature. I used it as a reference for my patch approach, D3D, ALAudio, FFmpeg and PC input. 
  - [K-Adam/UT2004](https://github.com/K-Adam/UT2004) - UT2004 source port. Reference for SDL3 port, OpenAL, OpenGL ES, build scripts for other platforms. It still uses original UT2004 code under the hood though. While UT2004 source was more "blessed", I would still try to avoid using these parts.
  - [GloriousEggroll/OpenUT2k4](https://github.com/GloriousEggroll/OpenUT2k4) - Reimplementation of UT2004 on Unreal Engine 5.8. Was used as a reference for UnrealScript and netcode reimplementations.
  - [dpjudas/SurrealEngine](https://github.com/dpjudas/surrealengine) - Some bits of rendering, UnrealScript
- This project is AI assisted. While I'm using it to study rendering and internals of the game engine, the main purpose is to connect all the different pieces together and turn it into a coherent package.
  - In particular, the models used were local Qwen 4 35B A3B Q4_K_XL and Kimi 3.2 Flash.
  - Primary usage in this project comes down to:
    - build scripts and patch generation
    - automated debugging and rendering tests
    - codebases research and finding suitable components for replacements and implementation
    - related topics research
    - documentation for personal research

## Build

```sh
python3 apply.py --source ../Avaris-UC2004-Original --output ../Avaris-Modern
cd ../Avaris-Modern
./unpack-disc.sh /path/to/disc.iso
./run.sh
```

`--source` is a clean git checkout of the original source, commit from `BASE_COMMIT`.

Needs Git, Python 3, Clang, CMake 3.26+, Ninja, pkg-config, SDL3, Vulkan, OpenGL ES, OpenAL, FFmpeg, glslangValidator and xxd.

`./run-windows.sh` builds the Windows version and runs it in Wine. It also needs lld, the LLVM tools and, in `build/dependencies`:
- `msvc` - MSVC CRT and Windows SDK, from `xwin`
- `sdl3-vc/SDL3-3.4.22` - SDL3 development package for VC
- `directx8` - `.lib` files and `d3dx8math.inl` of the DirectX 8 SDK

`./run-windows.sh --editor` opens UnrealEd. Its icons and other resources are not in this repository, they have to be in `../UnrealEd-Resources`, in the same folders as in the original source.

`./package.sh linux windows` makes packages in `dist`.
