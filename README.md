# Avaris Reborn

A set of patches for the Unreal Championship 2 codebase to make it complete and modernize it.

Final goal is to get the game playable and accessible on modern systems, using compiled build of the engine from this repo + assets from the original disc image.

Currently this repository only has patches you have to apply to Avaris codebase to get the full version of the code, along with tooling to do this. Assets come from the original disc image.

Improvements compared to 2021 leak
- Working OpenAL sound
- Vulkan, OpenGL renderers
- SDL3
- Fixed and complete DX8 renderer
- Antialiasing
- Linux native build
- 64bit
- Build scripts moved from MSVS to clang/cmake/ninja
- Re-enabled in-game cursor, proper mouse and keyboard input
- Separate modification of the game's menu system, adding PC settings and UT2k style network play

NOTICE
- Unreal Championship 2: The Liandri Conflict is a game by Epic Games, trademark owned by them
- This project is started as a set of patches to the original leaked codebase, but the final goal is to gradually replace the components with the source port counterparts, to turn it into a complete build. Assets will still have to come from the original disc image.
- [ZooLSmith/avaris-fixes](https://github.com/ZooLSmith/avaris-fixes) - Another repository of similar nature. I used it as a reference for my patch approach, D3D, ALAudio, FFmpeg and PC input.
- [K-Adam/UT2004](https://github.com/K-Adam/UT2004) - UT2004 source port. Reference for SDL3 port, OpenAL, OpenGL ES, some build scripts. Probably more in the future
- This project is AI assisted. While I'm using it to study rendering and internals of the game engine, the main purpose is to connect all the different pieces together and turn it into a coherent package.

## Build

Apply the patches to a clean git checkout of the original source (commit in `BASE_COMMIT`); needs Git and Python 3:

```sh
python3 apply.py --source ../Avaris-UC2004-Original --output ../Avaris-Modern
cd ../Avaris-Modern
```

Linux dependencies: Clang, CMake 3.26+, Ninja, pkg-config, SDL3, Vulkan, OpenGL ES (libGLESv2), OpenAL, FFmpeg (libavformat, libavcodec, libswscale, libavutil), glslangValidator, xxd. Tests also use the `ffmpeg` executable and Xvfb.

```sh
CC=clang CXX=clang++ ./build.sh
./run.sh --assets /path/to/Avaris-UC2004             # --build rebuilds first
./run.sh -- 'DM-Horizon?Game=UCGameplay.UCDeathmatch' # a map goes before other game options
ctest --test-dir build/linux --output-on-failure
```

New UnrealScript lives in the `UCRevivedPatch` package. The launchers compile it with the native `UCC` against the original packages, which stay unmodified (`build-scripts.sh` does only that step).

Windows build with the original D3D8 renderer, run through Wine. Needs clang-cl, lld-link and Wine, plus the MSVC CRT/SDK (`xwin`) in `build/dependencies/msvc` and the SDL3 VC package in `build/dependencies/sdl3-vc`:

```sh
./run-windows.sh --build
./run-windows.sh --editor   # UnrealEd; copies the content (3.5 GB) to build/windows, maps are saved there
```

| Build and launcher variables | |
|---|---|
| `AVARIS_BUILD_DIR`, `AVARIS_BUILD_TYPE`, `AVARIS_JOBS` | build directory, CMake build type (`RelWithDebInfo`), parallel jobs |
| `AVARIS_32BIT=ON` | 32-bit Linux build |
| `AVARIS_ASSETS_DIR`, `AVARIS_RUNTIME_DIR` | same as `--assets`, `--runtime` |
| `SDL_VIDEODRIVER=wayland` | native Wayland instead of X11 |
| `LIBGL_ALWAYS_SOFTWARE=0` | GPU instead of software rendering in `run-windows.sh` |

| Game options (after `--`) | |
|---|---|
| `-SERVER` | dedicated server |
| `-MOD=MyMod` | start with a mod, see below |
| `-EXITFRAMES=N` | quit after N frames |
| `-CAPTURE=file.bmp -CAPTUREFRAME=N` | save frame N |

Settings live in `System/Default.ini` of the runtime directory: `RenderDevice=` in `[Engine.Engine]` selects `VulkanDrv.VulkanRenderDevice` or `OpenGLDrv.OpenGLRenderDevice`, `AntiAliasing=` (0 off, 1 FXAA, 2 SSAA 2x) in the section of the renderer.

### Mods

A mod is a directory next to `System` of the runtime directory. USER MODS in the main menu lists every directory with a `UC2Mod.ini` and starts the game again with `-MOD=MyMod`:

```ini
[MOD]
ModTitle=My Mod
ModDesc=What the menu shows about it.
ModLogo=MyModTex.Logo
ModCmdLine=
ModURL=https://example.com
```

- `MyMod/System/Default.ini` and `DefUser.ini` change the settings of the game: `Key=` replaces a value or a whole list, `+Key=` adds to a list, `-Key=` removes from it. The first start writes the result to `MyMod.ini` and `MyModUser.ini` in the same directory; delete them after changing the defaults.
- Other files of the same name, such as `Maplists.ini` or `Localization/int/MyMod.int`, are read on top of those of the game.
- `System`, `Maps`, `Textures`, `Sounds`, `Music`, `StaticMeshes` and `Animations` of the mod are searched before those of the game.
- Scripts are in `MyMod/Package/Classes`. With `+EditPackages=Package` in `[Editor.EditorEngine]`, `LD_LIBRARY_PATH=. ./UCC make -INI=Default.ini -USERINI=User.ini -nohomedir -MOD=MyMod` in `System` of the runtime directory compiles them into `MyMod/System`.
