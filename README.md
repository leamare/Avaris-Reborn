<p align="center"><img src="files/src/SDLLaunch/Res/Logo.png" alt="Unreal Championship 2: The Liandri Conflict" width="380"></p>

# Avaris Reborn

A set of patches for the Unreal Championship 2 codebase to make it complete and modernize it.

Final goal is to get the game playable and accessible on modern systems, using compiled build of the engine from this repo + assets from the original disc image.

Currently this repository only has patches you have to apply to Avaris codebase to get the full version of the code, along with tooling to do this. Assets come from the original disc image.

Improvements compared to 2021 leak
- Linux native build
- Working OpenAL sound
- Vulkan, OpenGL renderers, Direct3D 11 on Windows
- SDL3
- Fixed and complete DX8 renderer
- Antialiasing (FXAA, SSAA 2x)
- Option to upscale the image with FSR
- Texture filters - including bicubic and FSR for sharper look on upscaled textures
- 2x texture upscaling at load, for menus and HUD or for all textures
- 64bit
- Build scripts moved from MSVS to clang/cmake
- Re-enabled in-game cursor, proper mouse and keyboard input
- Separate modification of the game's menu system, adding PC settings and UT2k style network play
- Launcher/installer, which unpacks resources from the official disc image

NOTICE
- Unreal Championship 2: The Liandri Conflict is a game by Epic Games, trademark owned by them
- This project is started as a set of patches to the original leaked codebase, but the final goal is to gradually replace the components with the source port counterparts, to turn it into a complete build. Assets will still have to come from the original disc image.
- [ZooLSmith/avaris-fixes](https://github.com/ZooLSmith/avaris-fixes) - Another repository of similar nature. I used it as a reference for my patch approach, D3D, ALAudio, FFmpeg and PC input.
- [K-Adam/UT2004](https://github.com/K-Adam/UT2004) - UT2004 source port. Reference for SDL3 port, OpenAL, OpenGL ES, some build scripts. Probably more in the future
- This project is AI assisted. While I'm using it to study rendering and internals of the game engine, the main purpose is to connect all the different pieces together and turn it into a coherent package.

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

The `.lib` files of the DirectX 8 SDK go into `src/DirectX8/Lib`, `d3dx8math.inl` into `src/DirectX8/Inc`.

`./run-windows.sh --editor` opens UnrealEd. Its icons and other resources are not in this repository, they have to be in `src`, in the same folders as in the original source.

`./package.sh linux windows` makes packages in `dist`.
