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
- Added re-generation of weapon icons in vector form (better quality and shape representation)
- Added language selection settings, added new languages
- Added subtitles for videos
- OpenSpy support
- SDL based custom Editor (like UnrealEd)

## Why and How

I think Unreal Championship 2 is a very important game in the Unreal series, showing the development of both gameplay and visual language of the game, being a precursor to what eventually would become Unreal Tournament III and Gears of War. While the game itself was technically available on Xbox (and then through compatibility program) it wasn't exactly available on PC, wasn't available for modding and was pretty much lost to time.

The leaked source code essentially allowed to build the game for any platform, but it was incomplete and required adjustments to make it work. The original goal of the project was to make a set of patches to improve the original game and make it build for modern platforms. For the history preservation and also for my own amusement, as I am fascinated with what the UT2005 essentially turned out to be and how many things eventually affected the future of the series and Epic's games as a whole.

The process was simple and straight forward enough: use LLM to figure out the internal structure, write my own renderer driver and port everything to SDL3, then debug it until it performs like the original. Eventually it was clear that there are many other improvements to be made. And also I wanted to make this project available like a "recompilation", being compatible with the original assets and requiring only them.

While Tim Sweeney mentioned that they wanted to make UE1/2/3 open source, he also mentioned that it was using a lot of 3rd party dependencies and also required restructuring. So to make the project publicly available, I had to replace all non-Epic components with open alternatives first and make them compatible, which was done pretty much the same way. Then all Epic's components were also replaced with alternatives, based on open projects, though it's hard to say it's exactly the same and required a lot of adjustments and testing in the process.

The end result can't be exactly called an open source UE2X, but it's certainly compatible with UC2 specifically and gives a new life to the original game. It still requires you to bring your own Xbox disc image for assets, and thus the game code itself is untouched. But the updated engine has a set of new features, compatible with a modernized renderer and UI, implemented as a mod.

There is also a UT2005 mutator/mod, which reshuffles some models and elements around to give you a feel of how the game would play and look if it was a classic UT title. It doesn't replace the melee attacks with Impact Hammer and it also doesn't change damage numbers, but it brings some of the series staples back (without any custom models unfortunately) and unlocks weapon slots.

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
  - [TheCherno/Hazel](https://github.com/TheCherno/Hazel) - Used as a case study in implementing game engine UI (the actual code used in the project is from my private repo experiment, but I was studying Hazel for my own implementation and Cherno's game engine series)
- This project is AI assisted. While I'm using it to study rendering and internals of the game engine, the main purpose is to connect all the different pieces together and turn it into a coherent package.
  - In particular, the models used were local Qwen 4 35B A3B Q4_K_XL and Kimi 3.2 Flash.
  - Primary usage in this project comes down to:
    - build scripts and patch generation (migrating from MSVS and adding support for other platforms)
    - automated debugging and rendering tests
    - codebases research and finding suitable components for replacements and implementation
    - related topics research
    - documentation for personal research
    - recreating behavior of some engine components based on observed in-game behavior (parts of Core/Engine/Network) or interface (UnrealEd)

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
