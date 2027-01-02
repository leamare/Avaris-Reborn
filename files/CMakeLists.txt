cmake_minimum_required(VERSION 3.26)
project(Avaris LANGUAGES C CXX)

option(AVARIS_32BIT "Build the original 32-bit x86 compatibility engine" OFF)
option(AVARIS_BULLET "Rigid bodies for actors with PHYS_Karma, made with Bullet (fetched when it is missing)" ON)
option(AVARIS_SPEECH "Mouths move by the phonemes of a voice, found by PocketSphinx (fetched when it is missing)" ON)

set(AVARIS_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(AVARIS_SYSTEM_DIR ${CMAKE_BINARY_DIR}/System)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${AVARIS_SYSTEM_DIR})
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${AVARIS_SYSTEM_DIR})

# The modules find each other and the libraries beside them wherever the game is.
set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
set(CMAKE_BUILD_RPATH "\$ORIGIN")
add_library(avaris_build_flags INTERFACE)
target_compile_definitions(avaris_build_flags INTERFACE
  __LINUX__=1 __UNIX__=1 __FILE_NOCASE=1
  _FILE_OFFSET_BITS=64 NO_UNICODE_OS_SUPPORT=1)
target_compile_options(avaris_build_flags INTERFACE
  -fshort-wchar -fsigned-char -fno-strict-aliasing -fno-delete-null-pointer-checks
  -fpermissive -w
  # The names of source files in messages, without the place on the computer that built them.
  -fmacro-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}/=
  $<$<CXX_COMPILER_ID:Clang>:-fdelayed-template-parsing>
  # Objects get the values of the scripts before their constructor runs.
  $<$<CXX_COMPILER_ID:GNU>:-fno-lifetime-dse>
  # Functions that other modules can see are inlined too, like Clang does it.
  $<$<CXX_COMPILER_ID:GNU>:-fno-semantic-interposition>)
if(AVARIS_32BIT)
  target_compile_definitions(avaris_build_flags INTERFACE __LINUX_X86__=1)
  target_compile_options(avaris_build_flags INTERFACE -m32 -msse2 -mfpmath=sse)
  target_link_options(avaris_build_flags INTERFACE -m32)
else()
  target_compile_definitions(avaris_build_flags INTERFACE __LINUX_X86_64__=1)
endif()

find_package(Threads REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
find_package(Vulkan REQUIRED)
find_package(OpenAL REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavformat libavcodec libswscale libavutil)
set(AVARIS_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
set(AVARIS_SHADER_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
include(cmake/Shaders.cmake)

add_library(avaris_ffmpeg STATIC src/Drivers/Video/Movie/Src/FFmpegLoader.cpp)
target_include_directories(avaris_ffmpeg PUBLIC src/Drivers/Video/Movie/Inc ${FFMPEG_INCLUDE_DIRS})
target_link_libraries(avaris_ffmpeg PRIVATE avaris_build_flags ${CMAKE_DL_LIBS})

add_library(avaris_xact STATIC src/Drivers/Audio/Xact/Src/XactAudio.cpp src/Drivers/Audio/Xact/Src/XactFFmpeg.cpp src/Drivers/Audio/Xact/Src/XactSoundBank.cpp)
target_include_directories(avaris_xact PUBLIC src/Drivers/Audio/Xact/Inc)
target_link_libraries(avaris_xact PRIVATE avaris_build_flags PUBLIC avaris_ffmpeg)

# 2x textures, for both renderers.
add_library(avaris_upscale STATIC src/Drivers/Video/Common/Src/TextureUpscale.cpp)
target_include_directories(avaris_upscale PUBLIC src/Drivers/Video/Common/Inc)
target_link_libraries(avaris_upscale PRIVATE avaris_build_flags)

add_library(avaris_fsr STATIC src/ThirdParty/FidelityFX/src/components/fsr3upscaler/ffx_fsr3upscaler.cpp
  src/ThirdParty/FidelityFX/src/shared/ffx_assert.cpp src/ThirdParty/FidelityFX/src/shared/ffx_message.cpp src/ThirdParty/FidelityFX/src/shared/ffx_object_management.cpp)
target_include_directories(avaris_fsr PUBLIC src/ThirdParty/FidelityFX/include PRIVATE src/ThirdParty/FidelityFX/src/shared src/ThirdParty/FidelityFX/src/components/fsr3upscaler)
target_compile_options(avaris_fsr PRIVATE -include ${AVARIS_FSR_DIR}/Portability.h)
target_link_libraries(avaris_fsr PRIVATE avaris_build_flags)

add_library(avaris_vulkan STATIC src/Drivers/Video/Vulkan/Src/VulkanContext.cpp src/Drivers/Video/Vulkan/Src/VulkanFSR.cpp src/Drivers/Video/Vulkan/Src/VulkanMotion.cpp
  src/Drivers/Video/Vulkan/Src/VulkanScene.cpp)
add_dependencies(avaris_vulkan avaris_shaders)
target_include_directories(avaris_vulkan PUBLIC src/Drivers/Video/Vulkan/Inc src/Engine/Render/Inc PRIVATE ${AVARIS_SHADER_DIR})
target_link_libraries(avaris_vulkan PUBLIC SDL3::SDL3 Vulkan::Vulkan PRIVATE avaris_build_flags avaris_fsr)

add_library(avaris_movie STATIC src/Drivers/Video/Movie/Src/FFmpegMoviePlayer.cpp)
target_include_directories(avaris_movie PUBLIC src/Drivers/Video/Movie/Inc src/Commons/Inc ${FFMPEG_INCLUDE_DIRS})
target_link_libraries(avaris_movie PUBLIC avaris_build_flags avaris_ffmpeg ${CMAKE_DL_LIBS})

add_library(avaris_alcuedistance STATIC src/Drivers/Audio/OpenAL/Src/ALCueDistance.cpp src/Drivers/Audio/OpenAL/Src/ALRoom.cpp)
target_include_directories(avaris_alcuedistance PUBLIC src/Drivers/Audio/OpenAL/Inc)
target_link_libraries(avaris_alcuedistance PRIVATE avaris_build_flags PUBLIC avaris_xact OpenAL::OpenAL)

# Shapes of the mouth for a recorded voice.
add_library(avaris_voice STATIC src/Drivers/Audio/Voice/Src/VoiceShapes.cpp)
target_include_directories(avaris_voice PUBLIC src/Drivers/Audio/Voice/Inc src/Commons/Inc)
target_link_libraries(avaris_voice PRIVATE avaris_build_flags PUBLIC avaris_xact)
configure_file(src/Engine/World/Config/Mouths.ini ${CMAKE_BINARY_DIR}/System/Speech/Mouths.ini COPYONLY)
if(AVARIS_SPEECH)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  execute_process(COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/fetch_pocketsphinx.py ${CMAKE_CURRENT_SOURCE_DIR}/build/dependencies
    OUTPUT_VARIABLE AVARIS_SPEECH_DIR OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
  file(GLOB_RECURSE AVARIS_SPEECH_SOURCES ${AVARIS_SPEECH_DIR}/src/*.c)
  add_library(avaris_pocketsphinx STATIC ${AVARIS_SPEECH_SOURCES})
  target_include_directories(avaris_pocketsphinx PUBLIC src/ThirdParty/pocketsphinx ${AVARIS_SPEECH_DIR}/include PRIVATE ${AVARIS_SPEECH_DIR}/src)
  target_compile_definitions(avaris_pocketsphinx PRIVATE HAVE_CONFIG_H)
  target_compile_options(avaris_pocketsphinx PRIVATE -w -fvisibility=hidden $<$<BOOL:${AVARIS_32BIT}>:-m32>)
  target_compile_definitions(avaris_voice PRIVATE WITH_POCKETSPHINX)
  target_link_libraries(avaris_voice PRIVATE avaris_pocketsphinx)
  file(COPY ${AVARIS_SPEECH_DIR}/model/ DESTINATION ${CMAKE_BINARY_DIR}/System/Speech)
endif()

add_library(ALAudio SHARED src/Drivers/Audio/OpenAL/Src/ALAudio.cpp)
target_include_directories(ALAudio PUBLIC src/Drivers/Audio/OpenAL/Inc)
target_compile_definitions(ALAudio PRIVATE GPackage=GPackageALAudio ThisPackage=ALAudio)
target_link_libraries(ALAudio PRIVATE avaris_build_flags PUBLIC Engine avaris_xact avaris_alcuedistance avaris_voice OpenAL::OpenAL)
set_target_properties(ALAudio PROPERTIES PREFIX "")

add_library(VulkanDrv SHARED src/Drivers/Video/Vulkan/Src/VulkanDrv.cpp src/Drivers/Video/Vulkan/Src/VulkanRenderInterface.cpp src/Drivers/Video/Movie/Src/MoviePlayback.cpp)
target_include_directories(VulkanDrv PUBLIC src/Drivers/Video/Vulkan/Inc src/Drivers/Platform/SDL/Inc)
target_compile_definitions(VulkanDrv PRIVATE GPackage=GPackageVulkanDrv ThisPackage=VulkanDrv)
target_link_libraries(VulkanDrv PRIVATE avaris_build_flags PUBLIC Engine avaris_vulkan avaris_upscale avaris_movie SDL3::SDL3 Vulkan::Vulkan)
set_target_properties(VulkanDrv PROPERTIES PREFIX "")

find_library(GLESV2_LIBRARY GLESv2 REQUIRED)
add_library(avaris_opengl STATIC src/Drivers/Video/OpenGL/Src/OpenGLContext.cpp)
add_dependencies(avaris_opengl avaris_es_shaders)
target_include_directories(avaris_opengl PUBLIC src/Drivers/Video/OpenGL/Inc src/Engine/Render/Inc PRIVATE ${AVARIS_SHADER_DIR})
target_link_libraries(avaris_opengl PUBLIC SDL3::SDL3 ${GLESV2_LIBRARY} PRIVATE avaris_build_flags)

add_library(OpenGLDrv SHARED src/Drivers/Video/OpenGL/Src/OpenGLDrv.cpp src/Drivers/Video/OpenGL/Src/OpenGLRenderInterface.cpp src/Drivers/Video/Movie/Src/MoviePlayback.cpp)
target_include_directories(OpenGLDrv PUBLIC src/Drivers/Video/OpenGL/Inc src/Drivers/Platform/SDL/Inc)
target_compile_definitions(OpenGLDrv PRIVATE GPackage=GPackageOpenGLDrv ThisPackage=OpenGLDrv)
target_link_libraries(OpenGLDrv PRIVATE avaris_build_flags PUBLIC Engine avaris_opengl avaris_upscale avaris_movie SDL3::SDL3)
set_target_properties(OpenGLDrv PROPERTIES PREFIX "")

add_library(SDLDrv SHARED
  src/Drivers/Platform/SDL/Src/SDLClient.cpp
  src/Drivers/Platform/SDL/Src/SDLDrv.cpp
  src/Drivers/Platform/SDL/Src/SDLInput.cpp
  src/Drivers/Platform/SDL/Src/SDLStartupScreens.cpp
  src/Drivers/Platform/SDL/Src/SDLViewport.cpp)
target_include_directories(SDLDrv PUBLIC src/Drivers/Platform/SDL/Inc)
target_compile_definitions(SDLDrv PRIVATE GPackage=GPackageSDLDrv ThisPackage=SDLDrv)
target_link_libraries(SDLDrv PRIVATE avaris_build_flags avaris_movie avaris_xact PUBLIC Engine SDL3::SDL3)
set_target_properties(SDLDrv PROPERTIES PREFIX "")

add_library(avaris_zlib STATIC
  src/ThirdParty/zlib/adler32.c
  src/ThirdParty/zlib/compress.c
  src/ThirdParty/zlib/crc32.c
  src/ThirdParty/zlib/deflate.c
  src/ThirdParty/zlib/inffast.c
  src/ThirdParty/zlib/inflate.c
  src/ThirdParty/zlib/inftrees.c
  src/ThirdParty/zlib/trees.c
  src/ThirdParty/zlib/uncompr.c
  src/ThirdParty/zlib/zutil.c)
target_include_directories(avaris_zlib PUBLIC src/ThirdParty/zlib)
target_link_libraries(avaris_zlib PRIVATE avaris_build_flags)

add_library(avaris_unibreak STATIC
  src/ThirdParty/libunibreak/eastasianwidthdef.c
  src/ThirdParty/libunibreak/linebreak.c
  src/ThirdParty/libunibreak/linebreakdata.c
  src/ThirdParty/libunibreak/linebreakdef.c
  src/ThirdParty/libunibreak/unibreakbase.c
  src/ThirdParty/libunibreak/unibreakdef.c)
target_include_directories(avaris_unibreak PUBLIC src/ThirdParty/libunibreak)

add_library(avaris_meshoptimizer STATIC
  src/ThirdParty/meshoptimizer/allocator.cpp
  src/ThirdParty/meshoptimizer/indexanalyzer.cpp
  src/ThirdParty/meshoptimizer/stripifier.cpp
  src/ThirdParty/meshoptimizer/vcacheoptimizer.cpp)
target_include_directories(avaris_meshoptimizer PUBLIC src/ThirdParty/meshoptimizer)

add_library(Core SHARED
  src/Engine/Core/Src/Globals.cpp
  src/Engine/Core/Src/Archive.cpp
  src/Commons/Src/Guid.cpp
  src/Engine/Core/Src/CoreObjects.cpp
  src/Engine/Core/Src/ImportExport.cpp
  src/Engine/Core/Src/Properties.cpp
  src/Engine/Core/Src/PropertyGroups.cpp
  src/Engine/Core/Src/PackageFiles.cpp
  src/Engine/Core/Src/PackageReader.cpp
  src/Engine/Core/Src/PackageLoading.cpp
  src/Engine/Core/Src/PackageWriter.cpp
  src/Engine/Core/Src/BitStream.cpp
  src/Engine/Core/Src/DynamicArray.cpp
  src/Engine/Core/Src/TextString.cpp
  src/Engine/Core/Src/MemoryCache.cpp
  src/Engine/Core/Src/PointerNumbers.cpp
  src/Engine/Core/Src/ScriptClasses.cpp
  src/Engine/Core/Src/ScriptCode.cpp
  src/Engine/Core/Src/TaggedProperties.cpp
  src/Engine/Core/Src/PackageMap.cpp
  src/Engine/Core/Src/ScriptMachine.cpp
  src/Engine/Core/Src/ScriptTrust.cpp
  src/Engine/Core/Src/ScriptExpressions.cpp
  src/Engine/Core/Src/ScriptConversions.cpp
  src/Engine/Core/Src/ScriptOperators.cpp
  src/Engine/Core/Src/ScriptGeometry.cpp
  src/Engine/Core/Src/ScriptObjects.cpp
  src/Engine/Core/Src/Mathematics.cpp
  src/Engine/Core/Src/MemoryStack.cpp
  src/Engine/Core/Src/SystemFiles.cpp
  src/Engine/Core/Src/LibraryFunctions.cpp
  src/Engine/Core/Src/TextParsing.cpp
  src/Engine/Core/Src/CodePages.cpp
  src/Engine/Core/Src/Localization.cpp
  src/Engine/Core/Src/FileUtilities.cpp
  src/Engine/Core/Src/Startup.cpp
  src/Engine/Core/Src/ConfigFiles.cpp
  src/Engine/Core/Src/Messages.cpp
  src/Engine/Core/Src/UnMods.cpp
  src/Engine/Core/Src/Objects.cpp
  src/Engine/Core/Src/ObjectTable.cpp
  src/Engine/Core/Src/GarbageCollection.cpp
  src/Engine/Core/Src/ObjectSettings.cpp
  src/Engine/Core/Src/ObjectRegistry.cpp
  src/Engine/Core/Src/ObjectCommands.cpp
  src/Engine/Core/Src/Names.cpp
  src/Engine/Core/Src/Platform.cpp
  src/Engine/Core/Src/SystemCommands.cpp)
target_include_directories(Core PUBLIC src/Commons/Inc src/Engine/Core/Inc src/ThirdParty/zlib)
target_compile_definitions(Core PRIVATE GPackage=GPackageCore)
target_link_libraries(Core PRIVATE avaris_build_flags avaris_zlib Threads::Threads ${CMAKE_DL_LIBS})
set_target_properties(Core PROPERTIES PREFIX "")

add_library(Engine SHARED
  src/Engine/Render/Src/RenderTrace.cpp
  src/Engine/Navigation/Src/NavigationPoint.cpp
  src/Engine/Navigation/Src/PathNetwork.cpp
  src/Engine/Navigation/Src/PathPlacement.cpp
  src/Engine/Navigation/Src/ReachSpec.cpp
  src/Engine/Navigation/Src/Route.cpp
  src/Engine/Canvas/Src/Canvas.cpp
  src/Engine/Canvas/Src/CanvasBatches.cpp
  src/Engine/Canvas/Src/CanvasScale.cpp
  src/Engine/Canvas/Src/CanvasText.cpp
  src/Engine/Canvas/Src/CanvasTiles.cpp
  src/Engine/Cinematics/Src/CameraPath.cpp
  src/Engine/Cinematics/Src/CinematicActions.cpp
  src/Engine/Cinematics/Src/CinematicPreview.cpp
  src/Engine/Cinematics/Src/ComboScene.cpp
  src/Engine/Cinematics/Src/MatineeTools.cpp
  src/Engine/Cinematics/Src/SceneManager.cpp
  src/Engine/Bsp/Src/LightMapCompression.cpp
  src/Engine/Bsp/Src/LightMapLayout.cpp
  src/Engine/Bsp/Src/LightRays.cpp
  src/Engine/Bsp/Src/LightView.cpp
  src/Engine/Bsp/Src/Model.cpp
  src/Engine/Bsp/Src/ModelCollision.cpp
  src/Engine/Bsp/Src/ModelFormat.cpp
  src/Engine/Bsp/Src/ModelProjection.cpp
  src/Engine/Bsp/Src/ModelSections.cpp
  src/Engine/Bsp/Src/ModelWireframe.cpp
  src/Engine/Bsp/Src/Polygon.cpp
  src/Engine/Collision/Src/ActorOctree.cpp
  src/Engine/Collision/Src/MeshCollision.cpp
  src/Engine/Collision/Src/Primitive.cpp
  src/Engine/Collision/Src/TriangleTree.cpp
  src/Engine/Particles/Src/BeamEmitter.cpp
  src/Engine/Particles/Src/Emitter.cpp
  src/Engine/Particles/Src/MeshEmitter.cpp
  src/Engine/Particles/Src/ParticleDrawing.cpp
  src/Engine/Particles/Src/ParticleEmitter.cpp
  src/Engine/Particles/Src/ParticleMotion.cpp
  src/Engine/Particles/Src/RibbonEmitter.cpp
  src/Engine/Particles/Src/SparkEmitter.cpp
  src/Engine/Particles/Src/SpriteEmitter.cpp
  src/Engine/Particles/Src/TrailEmitter.cpp
  src/Engine/Projectors/Src/Projector.cpp
  src/Engine/Projectors/Src/ProjectorCollision.cpp
  src/Engine/Projectors/Src/ProjectorMaterials.cpp
  src/Engine/Projectors/Src/ProjectorSurfaces.cpp
  src/Engine/Projectors/Src/ShadowTexture.cpp
  src/Engine/Profiles/Src/PlayerProfile.cpp
  src/Engine/Profiles/Src/SavedGames.cpp
  src/Engine/Profiles/Src/Statistics.cpp
  src/Engine/Level/Src/ActorMovement.cpp
  src/Engine/Level/Src/ActorSpawning.cpp
  src/Engine/Level/Src/ActorTick.cpp
  src/Engine/Level/Src/ActorZones.cpp
  src/Engine/Level/Src/LevelReplication.cpp
  src/Engine/Level/Src/LevelTick.cpp
  src/Engine/Level/Src/LevelTraces.cpp
  src/Engine/Level/Src/PlayerSpawning.cpp
  src/Engine/Level/Src/GameRules.cpp
  src/Engine/Level/Src/LevelScript.cpp
  src/Engine/Level/Src/Level.cpp
  src/Engine/Level/Src/LevelCommands.cpp
  src/Engine/Level/Src/LevelEditing.cpp
  src/Engine/Level/Src/LevelNet.cpp
  src/Engine/Pawns/Src/Jumps.cpp
  src/Engine/Pawns/Src/LatentMoves.cpp
  src/Engine/Pawns/Src/Pawn.cpp
  src/Engine/Pawns/Src/PawnAnimation.cpp
  src/Engine/Pawns/Src/PawnSteering.cpp
  src/Engine/Pawns/Src/PlayerController.cpp
  src/Engine/Pawns/Src/Reach.cpp
  src/Engine/Pawns/Src/RouteChoice.cpp
  src/Engine/Pawns/Src/Senses.cpp
  src/Engine/Pawns/Src/ServerMove.cpp
  src/Engine/Pawns/Src/StateStack.cpp
  src/Engine/Pawns/Src/Targeting.cpp
  src/Engine/Actors/Src/Actor.cpp
  src/Engine/Actors/Src/ActorAnimation.cpp
  src/Engine/Actors/Src/ActorAttachment.cpp
  src/Engine/Actors/Src/ActorClasses.cpp
  src/Engine/Actors/Src/ActorCollision.cpp
  src/Engine/Actors/Src/ActorIterators.cpp
  src/Engine/Actors/Src/ActorNetReceive.cpp
  src/Engine/Actors/Src/ActorRemoteCalls.cpp
  src/Engine/Actors/Src/ActorReplication.cpp
  src/Engine/Actors/Src/ActorScript.cpp
  src/Engine/Actors/Src/ActorSound.cpp
  src/Engine/Actors/Src/ActorState.cpp
  src/Engine/Actors/Src/MapChecks.cpp
  src/Engine/Physics/Src/Falling.cpp
  src/Engine/Physics/Src/Flying.cpp
  src/Engine/Physics/Src/Mover.cpp
  src/Engine/Physics/Src/Obstacles.cpp
  src/Engine/Physics/Src/PhysicsModes.cpp
  src/Engine/Physics/Src/Turning.cpp
  src/Engine/Physics/Src/Walking.cpp
  src/Engine/Materials/Src/ColorMaterials.cpp
  src/Engine/Materials/Src/Font.cpp
  src/Engine/Materials/Src/Material.cpp
  src/Engine/Materials/Src/Palette.cpp
  src/Engine/Materials/Src/PixelShaderMaterials.cpp
  src/Engine/Materials/Src/ScriptedTexture.cpp
  src/Engine/Materials/Src/SurfaceFlags.cpp
  src/Engine/Materials/Src/Texture.cpp
  src/Engine/Materials/Src/TextureModifiers.cpp
  src/Engine/Materials/Src/TexturePixels.cpp
  src/Engine/Materials/Src/TextureResource.cpp
  src/Engine/Terrain/Src/Terrain.cpp
  src/Engine/Terrain/Src/TerrainCollision.cpp
  src/Engine/Terrain/Src/TerrainDecorations.cpp
  src/Engine/Terrain/Src/TerrainDrawing.cpp
  src/Engine/Terrain/Src/TerrainEditing.cpp
  src/Engine/Terrain/Src/TerrainLayers.cpp
  src/Engine/Terrain/Src/TerrainLighting.cpp
  src/Engine/Terrain/Src/TerrainProjection.cpp
  src/Engine/Terrain/Src/TerrainSector.cpp
  src/Engine/Terrain/Src/TerrainTools.cpp
  src/Engine/Water/Src/FluidDrawing.cpp
  src/Engine/Water/Src/FluidSurface.cpp
  src/Engine/World/Src/WeatherEffect.cpp
  src/Engine/World/Src/LipSync.cpp
  src/Engine/World/Src/AddedPortraits.cpp
  src/Engine/World/Src/ScriptFixes.cpp
  src/Commons/Src/LineBreaking.cpp
  src/Engine/Render/Src/MeshIndices.cpp
  src/Engine/Render/Src/MovieMaterial.cpp
  src/Engine/Render/Src/UnOutlinePages.cpp
  src/Engine/Render/Src/UnOutlineShapes.cpp
  src/Engine/Render/Src/UnOutlineText.cpp
  src/Commons/Src/OutlineFont.cpp
  src/Commons/Src/TextureBlocks.cpp
  src/Engine/Sound/Src/SoundSystem.cpp
  src/Engine/Counters/Src/CounterGraph.cpp
  src/Engine/Counters/Src/CounterScreen.cpp
  src/Engine/Counters/Src/Counters.cpp
  src/Engine/Game/Src/EngineBase.cpp
  src/Engine/Game/Src/GameCommands.cpp
  src/Engine/Game/Src/GameDrawing.cpp
  src/Engine/Game/Src/GameEngine.cpp
  src/Engine/Game/Src/GameLoading.cpp
  src/Engine/Game/Src/GameTravel.cpp
  src/Engine/Game/Src/GameUrl.cpp
  src/Engine/Game/Src/LevelStart.cpp
  src/Engine/Game/Src/LogFile.cpp
  src/Engine/Game/Src/MapFixes.cpp
  src/Engine/Game/Src/MapNames.cpp
  src/Engine/Game/Src/MemoryCommands.cpp
  src/Engine/Game/Src/Player.cpp
  src/Engine/Game/Src/GameSaves.cpp
  src/Engine/Game/Src/ServerCommandlet.cpp
  src/Engine/Game/Src/ServerConsole.cpp
  src/Engine/View/Src/CameraEffects.cpp
  src/Engine/View/Src/Client.cpp
  src/Engine/View/Src/ExtraViewports.cpp
  src/Engine/View/Src/RenderSettings.cpp
  src/Engine/View/Src/SplitScreen.cpp
  src/Engine/View/Src/Viewport.cpp
  src/Engine/View/Src/ViewportCommands.cpp
  src/Engine/View/Src/ViewportInput.cpp
  src/Engine/Meshes/Src/Mesh.cpp
  src/Engine/Meshes/Src/AnimationEditing.cpp
  src/Engine/Meshes/Src/AnimNotify.cpp
  src/Engine/Meshes/Src/BoneTracks.cpp
  src/Engine/Meshes/Src/MeshAnimation.cpp
  src/Engine/Meshes/Src/SkeletalChannels.cpp
  src/Engine/Meshes/Src/SkeletalMesh.cpp
  src/Engine/Meshes/Src/SkeletalMeshCollision.cpp
  src/Engine/Meshes/Src/SkeletalMeshDrawing.cpp
  src/Engine/Meshes/Src/SkeletalMeshMaking.cpp
  src/Engine/Meshes/Src/SkeletalMeshParts.cpp
  src/Engine/Meshes/Src/SkeletalSkinning.cpp
  src/Engine/Meshes/Src/PortraitPainter.cpp
  src/Engine/Meshes/Src/SkeletonPose.cpp
  src/Engine/Meshes/Src/StaticMesh.cpp
  src/Engine/Meshes/Src/StaticMeshBuild.cpp
  src/Engine/Meshes/Src/StaticMeshFormat.cpp
  src/Engine/Meshes/Src/StaticMeshLighting.cpp
  src/Engine/Meshes/Src/VertexMesh.cpp
  src/Engine/Meshes/Src/VertexMeshDrawing.cpp
  src/Engine/Render/Src/ClipVolume.cpp
  src/Engine/Render/Src/LineDrawing.cpp
  src/Engine/Render/Src/NullRenderDevice.cpp
  src/Engine/Render/Src/RenderBuffers.cpp
  src/Engine/Render/Src/RenderResource.cpp
  src/Engine/Bsp/Src/RebuildOptions.cpp
  src/Engine/Render/Src/ActorLights.cpp
  src/Engine/Render/Src/Lights.cpp
  src/Engine/Bsp/Src/LightMapDrawing.cpp
  src/Engine/Projectors/Src/ProjectorBatches.cpp
  src/Engine/Bsp/Src/BspDrawing.cpp
  src/Engine/Meshes/Src/StaticMeshDrawing.cpp
  src/Engine/Scene/Src/Occlusion.cpp
  src/Engine/Scene/Src/VisibleZones.cpp
  src/Engine/Scene/Src/VisibleFrame.cpp
  src/Engine/Scene/Src/VisibleNodes.cpp
  src/Engine/Scene/Src/VisibleActors.cpp
  src/Engine/Scene/Src/VisibleFrameDrawing.cpp
  src/Engine/Scene/Src/ActorView.cpp
  src/Engine/Scene/Src/CameraView.cpp
  src/Engine/Scene/Src/Coronas.cpp
  src/Engine/Scene/Src/DrawnActor.cpp
  src/Engine/Scene/Src/EditorMarks.cpp
  src/Engine/Scene/Src/PlayerView.cpp
  src/Engine/Scene/Src/SceneNodes.cpp
  src/Engine/Scene/Src/Sprites.cpp
  src/Engine/Input/Src/InputSystem.cpp
  src/Engine/Input/Src/Interactions.cpp
  src/Engine/Input/Src/UnButtonGlyphs.cpp
  src/Engine/Input/Src/Vibration.cpp
  src/Engine/Render/Src/UnMovieScreen.cpp
  src/Engine/Render/Src/UnScreenEffect.cpp
  src/Commons/Src/UnXboxData.cpp
  src/Engine/Net/Src/ActorChannel.cpp
  src/Engine/Net/Src/FileChannel.cpp
  src/Engine/Net/Src/NetBunch.cpp
  src/Engine/Net/Src/NetChannel.cpp
  src/Engine/Net/Src/NetConnection.cpp
  src/Engine/Net/Src/NetDemo.cpp
  src/Engine/Net/Src/NetDownload.cpp
  src/Engine/Net/Src/NetJoin.cpp
  src/Engine/Net/Src/NetworkDriver.cpp)
target_include_directories(Engine PUBLIC src/Engine/Net/Inc src/Engine/Render/Inc src/Engine/Input/Inc src/Engine/Sound/Inc src/Engine/World/Inc src/Engine/Navigation/Inc src/Engine/Profiles/Inc src/Engine/Cinematics/Inc src/Engine/Projectors/Inc src/Engine/Bsp/Inc src/Engine/Particles/Inc src/Engine/Water/Inc src/Engine/Terrain/Inc src/Engine/Physics/Inc src/Engine/Level/Inc src/Engine/Collision/Inc src/Engine/Pawns/Inc src/Engine/Actors/Inc src/Engine/Materials/Inc src/Engine/Canvas/Inc src/Engine/Counters/Inc src/Engine/Game/Inc src/Engine/View/Inc src/Engine/Meshes/Inc src/Engine/Scene/Inc
  PRIVATE src/ThirdParty/bcdec src/ThirdParty/stb)
target_compile_definitions(Engine PRIVATE GPackage=GPackageEngine ThisPackage=Engine)
target_link_libraries(Engine PRIVATE avaris_build_flags avaris_meshoptimizer avaris_unibreak PUBLIC Core)
set_target_properties(Engine PROPERTIES PREFIX "")
if(AVARIS_BULLET)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  execute_process(COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/fetch_bullet.py ${CMAKE_CURRENT_SOURCE_DIR}/build/dependencies
    OUTPUT_VARIABLE AVARIS_BULLET_DIR OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
  add_library(avaris_bullet STATIC
    src/Drivers/Physics/Src/BulletWorld.cpp
    ${AVARIS_BULLET_DIR}/btLinearMathAll.cpp
    ${AVARIS_BULLET_DIR}/btBulletCollisionAll.cpp
    ${AVARIS_BULLET_DIR}/btBulletDynamicsAll.cpp)
  target_include_directories(avaris_bullet PUBLIC src/Drivers/Physics/Inc PRIVATE ${AVARIS_BULLET_DIR})
  target_compile_features(avaris_bullet PRIVATE cxx_std_17)
  target_compile_options(avaris_bullet PRIVATE -w -fvisibility=hidden $<$<BOOL:${AVARIS_32BIT}>:-m32>)
  target_sources(Engine PRIVATE src/Drivers/Physics/Src/RigidPhysics.cpp)
  target_compile_definitions(Engine PRIVATE WITH_BULLET=1)
  target_link_libraries(Engine PRIVATE avaris_bullet)
endif()

# Direct connections between players.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(Threads REQUIRED)
execute_process(COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/fetch_webrtc.py ${CMAKE_CURRENT_SOURCE_DIR}/build/dependencies
  OUTPUT_VARIABLE AVARIS_WEBRTC_DIR OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
file(GLOB AVARIS_JUICE_SOURCES ${AVARIS_WEBRTC_DIR}/libjuice/src/*.c)
add_library(avaris_juice STATIC ${AVARIS_JUICE_SOURCES})
target_include_directories(avaris_juice PUBLIC ${AVARIS_WEBRTC_DIR}/libjuice/include PRIVATE ${AVARIS_WEBRTC_DIR}/libjuice/include/juice ${AVARIS_WEBRTC_DIR}/libjuice/src)
target_compile_definitions(avaris_juice PUBLIC JUICE_STATIC PRIVATE USE_NETTLE=0 JUICE_EXPORTS RELEASE=1)
target_link_libraries(avaris_juice PUBLIC Threads::Threads)

file(GLOB AVARIS_MBEDTLS_SOURCES ${AVARIS_WEBRTC_DIR}/mbedtls/library/*.c)
add_library(avaris_mbedtls STATIC ${AVARIS_MBEDTLS_SOURCES})
target_include_directories(avaris_mbedtls PUBLIC ${AVARIS_WEBRTC_DIR}/mbedtls/include PRIVATE ${AVARIS_WEBRTC_DIR}/mbedtls/library)
target_compile_definitions(avaris_mbedtls PUBLIC MBEDTLS_SSL_DTLS_SRTP)

file(GLOB AVARIS_SCTP_SOURCES ${AVARIS_WEBRTC_DIR}/usrsctp/usrsctplib/*.c ${AVARIS_WEBRTC_DIR}/usrsctp/usrsctplib/netinet/*.c ${AVARIS_WEBRTC_DIR}/usrsctp/usrsctplib/netinet6/*.c)
add_library(avaris_sctp STATIC ${AVARIS_SCTP_SOURCES})
target_include_directories(avaris_sctp PUBLIC ${AVARIS_WEBRTC_DIR}/usrsctp/usrsctplib)
target_compile_definitions(avaris_sctp PRIVATE __Userspace__ SCTP_SIMPLE_ALLOCATOR SCTP_PROCESS_LEVEL_LOCKS _GNU_SOURCE)
target_link_libraries(avaris_sctp PUBLIC Threads::Threads)

file(GLOB AVARIS_DATACHANNEL_SOURCES ${AVARIS_WEBRTC_DIR}/libdatachannel/src/*.cpp ${AVARIS_WEBRTC_DIR}/libdatachannel/src/impl/*.cpp)
add_library(avaris_datachannel STATIC ${AVARIS_DATACHANNEL_SOURCES})
target_include_directories(avaris_datachannel PUBLIC ${AVARIS_WEBRTC_DIR}/libdatachannel/include
  PRIVATE ${AVARIS_WEBRTC_DIR}/libdatachannel/include/rtc ${AVARIS_WEBRTC_DIR}/libdatachannel/src ${AVARIS_WEBRTC_DIR}/plog/include)
target_compile_definitions(avaris_datachannel PUBLIC RTC_STATIC RTC_ENABLE_WEBSOCKET=0 RTC_ENABLE_MEDIA=0
  PRIVATE RTC_EXPORTS USE_MBEDTLS=1 USE_GNUTLS=0 USE_NICE=0 RTC_SYSTEM_JUICE=0)
target_link_libraries(avaris_datachannel PUBLIC avaris_mbedtls PRIVATE avaris_juice avaris_sctp)
foreach(library avaris_juice avaris_mbedtls avaris_sctp avaris_datachannel)
  target_compile_features(${library} PRIVATE cxx_std_17)
  target_compile_options(${library} PRIVATE -w -fvisibility=hidden $<$<BOOL:${AVARIS_32BIT}>:-m32>)
  set_target_properties(${library} PROPERTIES POSITION_INDEPENDENT_CODE ON)
endforeach()

# The server that brings them together, a mode of the program.
add_library(avaris_rendezvous STATIC src/Rendezvous/Src/Rendezvous.cpp)
target_include_directories(avaris_rendezvous PUBLIC src/Rendezvous/Inc)
target_compile_features(avaris_rendezvous PRIVATE cxx_std_17)
target_compile_options(avaris_rendezvous PRIVATE $<$<BOOL:${AVARIS_32BIT}>:-m32>)
target_link_libraries(avaris_rendezvous PRIVATE avaris_juice)

add_library(IpDrv SHARED
  src/Drivers/Network/IpDrv/Src/CompressFiles.cpp
  src/Drivers/Network/IpDrv/Src/GameSpy.cpp
  src/Drivers/Network/IpDrv/Src/HttpDownload.cpp
  src/Drivers/Network/IpDrv/Src/NetDriver.cpp
  src/Drivers/Network/IpDrv/Src/NetLinks.cpp
  src/Drivers/Network/IpDrv/Src/PeerDriver.cpp
  src/Drivers/Network/IpDrv/Src/PeerLink.cpp
  src/Drivers/Network/IpDrv/Src/ScriptLinks.cpp
  src/Drivers/Network/IpDrv/Src/ServerQuery.cpp
  src/Drivers/Network/IpDrv/Src/ServerUplink.cpp
  src/Drivers/Network/IpDrv/Src/Sockets.cpp)
target_include_directories(IpDrv PUBLIC src/Drivers/Network/IpDrv/Inc PRIVATE src/Drivers/Network/IpDrv/Src src/Rendezvous/Inc)
target_compile_definitions(IpDrv PRIVATE GPackage=GPackageIpDrv ThisPackage=IpDrv)
target_link_libraries(IpDrv PRIVATE avaris_build_flags avaris_datachannel PUBLIC Engine)
set_target_properties(IpDrv PROPERTIES PREFIX "")

add_library(UnrealGame SHARED src/Game/UnrealGame/Src/UnrealGame.cpp)
target_include_directories(UnrealGame PUBLIC src/Game/UnrealGame/Inc PRIVATE src/Game/UnrealGame/Src)
target_compile_definitions(UnrealGame PRIVATE GPackage=GPackageUnrealGame ThisPackage=UnrealGame)
target_link_libraries(UnrealGame PRIVATE avaris_build_flags PUBLIC Engine)
set_target_properties(UnrealGame PROPERTIES PREFIX "")

add_library(UCGameplay SHARED
  src/Game/UCGameplay/Src/UCCamera.cpp
  src/Game/UCGameplay/Src/UCCameraEffects.cpp
  src/Game/UCGameplay/Src/UCGameplay.cpp
  src/Game/UCGameplay/Src/UCHUD.cpp
  src/Game/UCGameplay/Src/UCHUDSides.cpp
  src/Game/UCGameplay/Src/UCLadder.cpp
  src/Game/UCGameplay/Src/UCManualJumpPad.cpp
  src/Game/UCGameplay/Src/UCPawn.cpp
  src/Game/UCGameplay/Src/UCReplication.cpp
  src/Game/UCGameplay/Src/UCWeapons.cpp)
target_include_directories(UCGameplay PUBLIC src/Game/UCGameplay/Inc
  PRIVATE src/Game/UCGameplay/Src src/Game/UnrealGame/Inc)
target_compile_definitions(UCGameplay PRIVATE GPackage=GPackageUCGameplay ThisPackage=UCGameplay)
target_link_libraries(UCGameplay PRIVATE avaris_build_flags PUBLIC UnrealGame)
set_target_properties(UCGameplay PROPERTIES PREFIX "")

add_library(UCElements SHARED src/Game/UCElements/Src/UCElements.cpp)
target_include_directories(UCElements PUBLIC src/Game/UCElements/Inc PRIVATE src/Game/UCElements/Src)
target_compile_definitions(UCElements PRIVATE GPackage=GPackageUCElements ThisPackage=UCElements)
target_link_libraries(UCElements PRIVATE avaris_build_flags PUBLIC Engine)
set_target_properties(UCElements PROPERTIES PREFIX "")

add_library(GUI SHARED
  src/Engine/GUI/Src/Component.cpp
  src/Engine/GUI/Src/ComponentObjects.cpp
  src/Engine/GUI/Src/Controls.cpp
  src/Engine/GUI/Src/GUI.cpp
  src/Engine/GUI/Src/Lists.cpp
  src/Engine/GUI/Src/MenuController.cpp
  src/Engine/GUI/Src/MenuDesigner.cpp
  src/Engine/GUI/Src/MenuInput.cpp
  src/Engine/GUI/Src/MenuPointer.cpp
  src/Engine/GUI/Src/Pages.cpp
  src/Engine/GUI/Src/Styles.cpp
  src/Engine/GUI/Src/UIXInteraction.cpp)
target_include_directories(GUI PUBLIC src/Engine/GUI/Inc
  PRIVATE src/Engine/GUI/Src src/Drivers/Network/IpDrv/Inc)
target_compile_definitions(GUI PRIVATE GPackage=GPackageGUI ThisPackage=GUI)
target_link_libraries(GUI PRIVATE avaris_build_flags PUBLIC IpDrv UCGameplay)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_options(GUI PRIVATE "LINKER:-z,defs")
endif()
set_target_properties(GUI PROPERTIES PREFIX "")

# Installs the original content and opens before the game.
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/Logo.h
  COMMAND ${XXD} -i -n LogoPng ${CMAKE_CURRENT_SOURCE_DIR}/src/Assets/Logo.png ${CMAKE_CURRENT_BINARY_DIR}/generated/Logo.h
  DEPENDS src/Assets/Logo.png)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/Michroma.h
  COMMAND ${XXD} -i -n MichromaTtf ${CMAKE_CURRENT_SOURCE_DIR}/src/Assets/Michroma-Regular.ttf ${CMAKE_CURRENT_BINARY_DIR}/generated/Michroma.h
  DEPENDS src/Assets/Michroma-Regular.ttf)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/Tektur.h
  COMMAND ${XXD} -i -n TekturTtf ${CMAKE_CURRENT_SOURCE_DIR}/src/Assets/Tektur-SemiBold.ttf ${CMAKE_CURRENT_BINARY_DIR}/generated/Tektur.h
  DEPENDS src/Assets/Tektur-SemiBold.ttf)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/TablerIcons.h
  COMMAND ${XXD} -i -n TablerIconsTtf ${CMAKE_CURRENT_SOURCE_DIR}/src/Assets/TablerIcons.ttf ${CMAKE_CURRENT_BINARY_DIR}/generated/TablerIcons.h
  DEPENDS src/Assets/TablerIcons.ttf)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/JetBrainsMono.h
  COMMAND ${XXD} -i -n JetBrainsMonoTtf ${CMAKE_CURRENT_SOURCE_DIR}/src/Assets/JetBrainsMono.ttf ${CMAKE_CURRENT_BINARY_DIR}/generated/JetBrainsMono.h
  DEPENDS src/Assets/JetBrainsMono.ttf)
add_library(avaris_setup STATIC src/Launcher/Src/AssetInstall.cpp src/Launcher/Src/DiscSource.cpp src/Launcher/Src/LauncherTexts.cpp src/Launcher/Src/SetupWindow.cpp
  src/Commons/Src/OutlineFont.cpp ${CMAKE_CURRENT_BINARY_DIR}/generated/Michroma.h ${CMAKE_CURRENT_BINARY_DIR}/generated/Tektur.h ${CMAKE_CURRENT_BINARY_DIR}/generated/Logo.h)
target_include_directories(avaris_setup PUBLIC src/Launcher/Src PRIVATE src/Commons/Inc ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(avaris_setup PRIVATE avaris_build_flags PUBLIC avaris_zlib SDL3::SDL3)

# The connection between the editor and the game that it follows.
add_library(avaris_debuglink STATIC src/Debugger/Src/DebugLink.cpp)
target_include_directories(avaris_debuglink PUBLIC src/Debugger/Inc)
target_link_libraries(avaris_debuglink PRIVATE avaris_build_flags)

add_executable(Avaris src/Launcher/Src/SDLLaunch.cpp src/Debugger/Src/ScriptDebugger.cpp)
target_include_directories(Avaris PRIVATE src/Launcher/Src)
target_link_libraries(Avaris PRIVATE avaris_build_flags avaris_debuglink avaris_rendezvous avaris_setup avaris_zlib Engine)
set_target_properties(Avaris PROPERTIES BUILD_RPATH "\$ORIGIN" INSTALL_RPATH "\$ORIGIN")

# For the root of an installed game.
add_executable(AvarisStarter src/Launcher/Src/Starter.cpp)

# For unpack-disc.sh.
add_executable(AvarisUnpack src/Launcher/Src/Unpack.cpp)
target_link_libraries(AvarisUnpack PRIVATE avaris_build_flags avaris_setup)

add_library(UWeb SHARED src/Drivers/Network/UWeb/Src/WebServer.cpp)
target_include_directories(UWeb PUBLIC src/Drivers/Network/UWeb/Inc)
target_compile_definitions(UWeb PRIVATE GPackage=GPackageUWeb ThisPackage=UWeb)
target_link_libraries(UWeb PRIVATE avaris_build_flags PUBLIC Engine IpDrv)
set_target_properties(UWeb PROPERTIES PREFIX "")

# The compiler of the scripts, for the command line and the editor.
add_library(ScriptCompiler STATIC
  src/Editor/Compiler/Src/ClassText.cpp
  src/Editor/Compiler/Src/Declarations.cpp
  src/Editor/Compiler/Src/DefaultValues.cpp
  src/Editor/Compiler/Src/ExpressionCode.cpp
  src/Editor/Compiler/Src/ExpressionTrees.cpp
  src/Editor/Compiler/Src/MakePackages.cpp
  src/Editor/Compiler/Src/Preprocessor.cpp
  src/Editor/Compiler/Src/ScriptBuild.cpp
  src/Editor/Compiler/Src/ScriptExec.cpp
  src/Editor/Compiler/Src/ScriptReader.cpp
  src/Editor/Compiler/Src/ScriptTypes.cpp
  src/Editor/Compiler/Src/StatementCode.cpp
  src/Editor/Compiler/Src/TextureImport.cpp)
target_include_directories(ScriptCompiler PUBLIC src/Editor/Compiler/Inc)
target_link_libraries(ScriptCompiler PRIVATE avaris_build_flags PUBLIC Engine)

# The old editor with the content commandlets of UCC, as long as Original/ is there. Nothing else needs it.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/Original/Editor/Inc/Editor.h)
  add_library(Editor SHARED
    Original/Editor/Src/Editor.cpp
    Original/Editor/Src/TTFontImport.cpp
    Original/Editor/Src/UAnalyzeContentCommandlet.cpp
    Original/Editor/Src/UAnalyzeMeshesCommandlet.cpp
    Original/Editor/Src/UAnalyzeScriptCommandlet.cpp
    Original/Editor/Src/UBatchExportCommandlet.cpp
    Original/Editor/Src/UBrushBuilder.cpp
    Original/Editor/Src/UCheckLODActorsCommandlet.cpp
    Original/Editor/Src/UCompileWeaponsCommandlet.cpp
    Original/Editor/Src/UConformCommandlet.cpp
    Original/Editor/Src/UContentCommandlets.cpp
    Original/Editor/Src/UConvertMaterialCommandlet.cpp
    Original/Editor/Src/UCutdownContentCommandlet.cpp
    Original/Editor/Src/UDXTConvertCommandlet.cpp
    Original/Editor/Src/UDumpIntCommandlet.cpp
    Original/Editor/Src/UFindInstancesCommandlet.cpp
    Original/Editor/Src/UFindRefCommandlet.cpp
    Original/Editor/Src/UFontKerningCommandlet.cpp
    Original/Editor/Src/UFontUpdateCommandlet.cpp
    Original/Editor/Src/UInvalidMaterialsCommandlet.cpp
    Original/Editor/Src/UListAmbientSoundsCommandlet.cpp
    Original/Editor/Src/UListBrokenDistortionCommandlet.cpp
    Original/Editor/Src/UListDuplicateEmittersCommandlet.cpp
    Original/Editor/Src/UMapConvertCommandlet.cpp
    Original/Editor/Src/UPkgCommandlet.cpp
    Original/Editor/Src/URebuildPathsCommandlet.cpp
    Original/Editor/Src/URedigestAnimationsCommandlet.cpp
    Original/Editor/Src/UReferenceCountCommandlet.cpp
    Original/Editor/Src/URemoveDuplicatesCommandlet.cpp
    Original/Editor/Src/URemoveTwoSidedCommandlet.cpp
    Original/Editor/Src/UResavePackageCommandlet.cpp
    Original/Editor/Src/UStaticMeshCacheEfficiency.cpp
    Original/Editor/Src/UStripSourceCommandlet.cpp
    Original/Editor/Src/UnBsp.cpp
    Original/Editor/Src/UnEdCnst.cpp
    Original/Editor/Src/UnEdCsg.cpp
    Original/Editor/Src/UnEdExp.cpp
    Original/Editor/Src/UnEdFact.cpp
    Original/Editor/Src/UnEdLevelStat.cpp
    Original/Editor/Src/UnEdSrv.cpp
    Original/Editor/Src/UnEdTran.cpp
    Original/Editor/Src/UnEditor.cpp
    Original/Editor/Src/UnLightwaveImporter.cpp
    Original/Editor/Src/UnMeshEd.cpp
    Original/Editor/Src/UnMeshLP.cpp
    Original/Editor/Src/UnParams.cpp
    Original/Editor/Src/UnPrefab.cpp
    Original/Editor/Src/UnShadow.cpp
    Original/Editor/Src/UnStaticMesh.cpp
    Original/Editor/Src/UnTopics.cpp
    Original/Editor/Src/UnVisi.cpp
    Original/Editor/Src/xObjExporters.cpp
    src/Editor/Compiler/Src/OldEditor.cpp)
  target_include_directories(Editor PUBLIC Original/Editor/Inc PRIVATE Original/Editor/Src)
  target_compile_definitions(Editor PRIVATE GPackage=GPackageEditor ThisPackage=Editor)
  target_link_libraries(Editor PRIVATE avaris_build_flags ScriptCompiler PUBLIC Engine)
  set_target_properties(Editor PROPERTIES PREFIX "")

  # The new one: what works on the map, and the program with the windows.
  add_library(UnrealEd SHARED
    src/Editor/Tools/Src/ActorCommands.cpp
    src/Editor/Tools/Src/AnimationTools.cpp
    src/Editor/Tools/Src/AssetTools.cpp
    src/Editor/Tools/Src/Clicks.cpp
    src/Editor/Tools/Src/EditModes.cpp
    src/Editor/Tools/Src/Movement.cpp
    src/Editor/Tools/Src/Outlines.cpp
    src/Editor/Tools/Src/PropertyEdit.cpp
    src/Editor/Tools/Src/ScriptTools.cpp
    src/Editor/Tools/Src/Selection.cpp
    src/Editor/Tools/Src/ShapeTools.cpp
    src/Editor/Tools/Src/SurfaceTools.cpp
    src/Editor/Tools/Src/TerrainWork.cpp
    src/Editor/Tools/Src/MatineeWork.cpp
    src/Editor/Tools/Src/MaterialWork.cpp
    src/Editor/Tools/Src/ClassExport.cpp
    src/Editor/Tools/Src/ParticleWork.cpp
    src/Editor/Tools/Src/ToolsEngine.cpp
    src/Editor/Tools/Src/ViewCamera.cpp
    src/Editor/Tools/Src/ViewDrawing.cpp
    src/Editor/Tools/Src/ViewGrid.cpp)
  target_include_directories(UnrealEd PUBLIC src/Editor/Tools/Inc src/Debugger/Inc Original/Editor/Src)
  target_include_directories(UnrealEd SYSTEM PRIVATE src/ThirdParty/stb)
  target_compile_definitions(UnrealEd PRIVATE GPackage=GPackageUnrealEd ThisPackage=UnrealEd)
  target_link_libraries(UnrealEd PRIVATE avaris_build_flags PUBLIC Editor Engine)
  set_target_properties(UnrealEd PROPERTIES PREFIX "")

  add_library(avaris_imgui STATIC
    src/ThirdParty/imgui/imgui.cpp
    src/ThirdParty/imgui/imgui_draw.cpp
    src/ThirdParty/imgui/imgui_impl_sdl3.cpp
    src/ThirdParty/imgui/imgui_tables.cpp
    src/ThirdParty/imgui/imgui_widgets.cpp)
  target_include_directories(avaris_imgui PUBLIC src/ThirdParty/imgui)
  target_link_libraries(avaris_imgui PUBLIC SDL3::SDL3)

  add_executable(AvarisEditor
    src/Editor/App/Src/AnimationDetails.cpp
    src/Editor/App/Src/AssetDetails.cpp
    src/Editor/App/Src/AssetLists.cpp
    src/Editor/App/Src/AssetPictures.cpp
    src/Editor/App/Src/CharacterAssets.cpp src/Editor/App/Src/HelpWindow.cpp
    src/Editor/App/Src/AssetWindow.cpp
    src/Editor/App/Src/DebugPanel.cpp
    src/Editor/App/Src/EditorLog.cpp
    src/Editor/App/Src/EditorMain.cpp
    src/Editor/App/Src/EditorMenus.cpp
    src/Editor/App/Src/EditorWindow.cpp
    src/Editor/App/Src/FileDialog.cpp
    src/Editor/App/Src/GuiDrawing.cpp
    src/Editor/App/Src/BuildWindow.cpp
    src/Editor/App/Src/LogPanel.cpp
    src/Editor/App/Src/MainMenu.cpp
    src/Editor/App/Src/ClassDialog.cpp
    src/Editor/App/Src/MapViews.cpp
    src/Editor/App/Src/MapWindows.cpp
    src/Editor/App/Src/PropertyPanel.cpp
    src/Editor/App/Src/PropertyWindows.cpp
    src/Editor/App/Src/ScriptLanguage.cpp
    src/Editor/App/Src/ScriptWindow.cpp
    src/Editor/App/Src/SplashWindow.cpp
    src/Editor/App/Src/ShapeWindow.cpp
    src/Editor/App/Src/SurfaceWindow.cpp
    src/Editor/App/Src/TerrainWindow.cpp
    src/Editor/App/Src/MatineeWindow.cpp
    src/Editor/App/Src/MaterialWindow.cpp
    src/Editor/App/Src/ParticleCurves.cpp
    src/Editor/App/Src/ParticleWindow.cpp
    src/Editor/App/Src/SideView.cpp
    src/Editor/App/Src/TextEditor.cpp
    src/Editor/App/Src/Theme.cpp
    src/Editor/App/Src/ToolBars.cpp
    src/Commons/Src/OutlineFont.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/generated/Michroma.h ${CMAKE_CURRENT_BINARY_DIR}/generated/Tektur.h
    ${CMAKE_CURRENT_BINARY_DIR}/generated/TablerIcons.h ${CMAKE_CURRENT_BINARY_DIR}/generated/Logo.h
    ${CMAKE_CURRENT_BINARY_DIR}/generated/JetBrainsMono.h)
  target_include_directories(AvarisEditor PRIVATE src/Commons/Inc ${CMAKE_CURRENT_BINARY_DIR}/generated)
  target_link_libraries(AvarisEditor PRIVATE avaris_build_flags avaris_debuglink avaris_imgui UnrealEd SDLDrv SDL3::SDL3)
  set_target_properties(AvarisEditor PROPERTIES BUILD_RPATH "\$ORIGIN" INSTALL_RPATH "\$ORIGIN")
endif()

add_executable(UCC src/Editor/UCC/Src/UCC.cpp)
target_link_libraries(UCC PRIVATE avaris_build_flags ScriptCompiler Engine)
set_target_properties(UCC PROPERTIES BUILD_RPATH "\$ORIGIN" INSTALL_RPATH "\$ORIGIN")

include(CTest)
if(BUILD_TESTING)
  add_executable(EngineDataTests tests/EngineDataTests.cpp)
  target_link_libraries(EngineDataTests PRIVATE avaris_build_flags Engine)
  add_test(NAME EngineDataTests COMMAND EngineDataTests)

  add_executable(ScriptFixTests tests/ScriptFixTests.cpp)
  target_link_libraries(ScriptFixTests PRIVATE avaris_build_flags Engine)
  add_test(NAME ScriptFixTests COMMAND ScriptFixTests)

  add_executable(ProfileTests tests/ProfileTests.cpp)
  target_link_libraries(ProfileTests PRIVATE avaris_build_flags Engine)
  add_test(NAME ProfileTests COMMAND ProfileTests)

  add_executable(CinematicTests tests/CinematicTests.cpp)
  target_link_libraries(CinematicTests PRIVATE avaris_build_flags Engine)
  add_test(NAME CinematicTests COMMAND CinematicTests)

  add_executable(RenderResourceTests tests/RenderResourceTests.cpp)
  target_link_libraries(RenderResourceTests PRIVATE avaris_build_flags Engine)
  add_test(NAME RenderResourceTests COMMAND RenderResourceTests)
  add_executable(BspTests tests/BspTests.cpp)
  target_include_directories(BspTests PRIVATE src/Engine/Bsp/Src)
  target_link_libraries(BspTests PRIVATE avaris_build_flags Engine)
  add_test(NAME BspTests COMMAND BspTests)
  add_executable(ProjectorTests tests/ProjectorTests.cpp)
  target_link_libraries(ProjectorTests PRIVATE avaris_build_flags Engine)
  add_test(NAME ProjectorTests COMMAND ProjectorTests)
  add_executable(ParticleTests tests/ParticleTests.cpp)
  target_include_directories(ParticleTests PRIVATE src/Engine/Particles/Src)
  target_link_libraries(ParticleTests PRIVATE avaris_build_flags Engine)
  add_test(NAME ParticleTests COMMAND ParticleTests)
  add_executable(WaterTests tests/WaterTests.cpp)
  target_link_libraries(WaterTests PRIVATE avaris_build_flags Engine)
  add_test(NAME WaterTests COMMAND WaterTests)
  add_executable(MaterialTests tests/MaterialTests.cpp)
  target_link_libraries(MaterialTests PRIVATE avaris_build_flags Engine)
  add_test(NAME MaterialTests COMMAND MaterialTests)
  add_executable(CanvasTests tests/CanvasTests.cpp)
  target_link_libraries(CanvasTests PRIVATE avaris_build_flags Engine)
  add_test(NAME CanvasTests COMMAND CanvasTests)
  add_executable(UrlTests tests/UrlTests.cpp)
  target_link_libraries(UrlTests PRIVATE avaris_build_flags Engine)
  add_test(NAME UrlTests COMMAND UrlTests)
  add_executable(CounterTests tests/CounterTests.cpp)
  target_link_libraries(CounterTests PRIVATE avaris_build_flags Engine)
  add_test(NAME CounterTests COMMAND CounterTests)
  add_executable(TerrainTests tests/TerrainTests.cpp)
  target_link_libraries(TerrainTests PRIVATE avaris_build_flags Engine)
  add_test(NAME TerrainTests COMMAND TerrainTests)
  add_executable(PhysicsTests tests/PhysicsTests.cpp)
  target_link_libraries(PhysicsTests PRIVATE avaris_build_flags Engine)
  add_test(NAME PhysicsTests COMMAND PhysicsTests)
  add_executable(CollisionTests tests/CollisionTests.cpp)
  target_link_libraries(CollisionTests PRIVATE avaris_build_flags Engine)
  add_test(NAME CollisionTests COMMAND CollisionTests)
  add_executable(ActorTests tests/ActorTests.cpp)
  target_link_libraries(ActorTests PRIVATE avaris_build_flags Engine)
  add_test(NAME ActorTests COMMAND ActorTests)
  add_executable(PawnTests tests/PawnTests.cpp)
  target_link_libraries(PawnTests PRIVATE avaris_build_flags Engine)
  add_test(NAME PawnTests COMMAND PawnTests)
  add_executable(LevelTests tests/LevelTests.cpp)
  target_link_libraries(LevelTests PRIVATE avaris_build_flags Engine)
  add_test(NAME LevelTests COMMAND LevelTests)

  add_executable(NavigationTests tests/NavigationTests.cpp)
  target_link_libraries(NavigationTests PRIVATE avaris_build_flags Engine)
  add_test(NAME NavigationTests COMMAND NavigationTests)

  if(AVARIS_BULLET)
    add_executable(RigidBodyTests tests/RigidBodyTests.cpp)
    target_link_libraries(RigidBodyTests PRIVATE avaris_bullet)
    add_test(NAME RigidBodyTests COMMAND RigidBodyTests)
  endif()

  add_executable(GuidTests tests/GuidTests.cpp)
  target_link_libraries(GuidTests PRIVATE avaris_build_flags Core)
  add_test(NAME GuidTests COMMAND GuidTests)

  add_executable(NativeBindingTests tests/NativeBindingTests.cpp)
  target_link_libraries(NativeBindingTests PRIVATE avaris_build_flags avaris_zlib Core)
  add_test(NAME NativeBindingTests COMMAND NativeBindingTests)

  add_executable(ContainerTests tests/ContainerTests.cpp)
  target_link_libraries(ContainerTests PRIVATE avaris_build_flags avaris_zlib Core)
  add_test(NAME ContainerTests COMMAND ContainerTests)

  add_executable(MathTests tests/MathTests.cpp)
  target_link_libraries(MathTests PRIVATE avaris_build_flags avaris_zlib Core)
  add_test(NAME MathTests COMMAND MathTests)

  add_executable(MemoryTests tests/MemoryTests.cpp)
  target_link_libraries(MemoryTests PRIVATE avaris_build_flags avaris_zlib Core)
  add_test(NAME MemoryTests COMMAND MemoryTests)

  add_executable(PackageMapTests tests/PackageMapTests.cpp)
  target_link_libraries(PackageMapTests PRIVATE avaris_build_flags avaris_zlib Core)
  add_test(NAME PackageMapTests COMMAND PackageMapTests)

  add_executable(FileManagerTests tests/FileManagerTests.cpp)
  target_link_libraries(FileManagerTests PRIVATE avaris_build_flags avaris_zlib Core)
  add_test(NAME FileManagerTests COMMAND FileManagerTests)
  add_executable(ConfigFileTests tests/ConfigFileTests.cpp)
  target_link_libraries(ConfigFileTests PRIVATE avaris_build_flags avaris_zlib Core)
  add_test(NAME ConfigFileTests COMMAND ConfigFileTests)
  add_executable(MessageTests tests/MessageTests.cpp)
  target_link_libraries(MessageTests PRIVATE avaris_build_flags avaris_zlib Core)
  add_test(NAME MessageTests COMMAND MessageTests)
  add_executable(TextParsingTests tests/TextParsingTests.cpp)
  target_link_libraries(TextParsingTests PRIVATE avaris_build_flags avaris_zlib Core)
  add_test(NAME TextParsingTests COMMAND TextParsingTests)
  add_executable(FileUtilityTests tests/FileUtilityTests.cpp)
  target_link_libraries(FileUtilityTests PRIVATE avaris_build_flags avaris_zlib Core)
  add_test(NAME FileUtilityTests COMMAND FileUtilityTests)
  add_executable(PlatformTests tests/PlatformTests.cpp)
  target_link_libraries(PlatformTests PRIVATE avaris_build_flags avaris_zlib Core)
  add_test(NAME PlatformTests COMMAND PlatformTests)

  add_executable(AssetInstallProbe tests/AssetInstallProbe.cpp)
  target_link_libraries(AssetInstallProbe PRIVATE avaris_build_flags avaris_setup)

  add_executable(ModTests tests/ModTests.cpp)
  target_link_libraries(ModTests PRIVATE avaris_build_flags avaris_zlib Core)
  add_test(NAME ModTests COMMAND ModTests)

  add_executable(GameSpyTests tests/GameSpyTests.cpp)
  target_include_directories(GameSpyTests PRIVATE src/Drivers/Network/IpDrv/Inc)
  target_link_libraries(GameSpyTests PRIVATE avaris_build_flags IpDrv)
  add_test(NAME GameSpyTests COMMAND GameSpyTests)

  add_executable(NetworkTests tests/NetworkTests.cpp)
  target_include_directories(NetworkTests PRIVATE src/Drivers/Network/IpDrv/Inc)
  target_link_libraries(NetworkTests PRIVATE avaris_build_flags IpDrv avaris_zlib)
  add_test(NAME NetworkTests COMMAND NetworkTests)

  add_executable(ConnectionTests tests/ConnectionTests.cpp)
  target_link_libraries(ConnectionTests PRIVATE avaris_build_flags Engine avaris_zlib)
  add_test(NAME ConnectionTests COMMAND ConnectionTests)

  add_executable(PeerLinkTests tests/PeerLinkTests.cpp src/Drivers/Network/IpDrv/Src/PeerLink.cpp)
  target_include_directories(PeerLinkTests PRIVATE src/Drivers/Network/IpDrv/Inc src/Rendezvous/Inc)
  target_compile_features(PeerLinkTests PRIVATE cxx_std_17)
  target_compile_options(PeerLinkTests PRIVATE $<$<BOOL:${AVARIS_32BIT}>:-m32>)
  target_link_libraries(PeerLinkTests PRIVATE avaris_datachannel)
  add_test(NAME PeerLinkTests COMMAND PeerLinkTests ${CMAKE_CURRENT_BINARY_DIR}/PeerLinkTests.pem)
  add_test(NAME RendezvousTests COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/rendezvous.py $<TARGET_FILE:Avaris>)

  set(content ${CMAKE_CURRENT_SOURCE_DIR}/assets/content)
  if(NOT EXISTS ${content}/System/Engine.u)
    set(content ${CMAKE_CURRENT_SOURCE_DIR}/../Avaris-UC2004)
  endif()
  set(AVARIS_TEST_ASSETS ${content} CACHE PATH "Original assets for the script package test")
  if(EXISTS "${AVARIS_TEST_ASSETS}/System/Engine.u")
    add_test(NAME ScriptPackageTests COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/build-scripts.sh ${AVARIS_TEST_ASSETS})
    set_tests_properties(ScriptPackageTests PROPERTIES ENVIRONMENT "AVARIS_BUILD_DIR=${CMAKE_CURRENT_BINARY_DIR}")
  endif()

  add_executable(OutlineFontTests tests/OutlineFontTests.cpp src/Commons/Src/OutlineFont.cpp)
  target_include_directories(OutlineFontTests PRIVATE src/Commons/Inc)
  # It reads damaged files, so accesses outside of the memory have to be seen, where the compiler can do that.
  include(CheckCXXSourceCompiles)
  set(CMAKE_REQUIRED_FLAGS "-fsanitize=address,undefined")
  check_cxx_source_compiles("int main() { return 0; }" AVARIS_HAS_SANITIZERS)
  unset(CMAKE_REQUIRED_FLAGS)
  if(AVARIS_HAS_SANITIZERS)
    target_compile_options(OutlineFontTests PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=undefined)
    target_link_options(OutlineFontTests PRIVATE -fsanitize=address,undefined)
  endif()
  add_test(NAME OutlineFontTests COMMAND OutlineFontTests ${CMAKE_CURRENT_SOURCE_DIR}/src/Assets/Michroma-Regular.ttf)

  add_executable(OutlineShapeTests tests/OutlineShapeTests.cpp)
  target_include_directories(OutlineShapeTests PRIVATE src/Engine/Render/Src)
  target_link_libraries(OutlineShapeTests PRIVATE avaris_build_flags Engine avaris_zlib)
  set(menu_pictures "${AVARIS_TEST_ASSETS}/Textures/T_UI_2.utx")
  if(NOT EXISTS "${menu_pictures}")
    set(menu_pictures)
  endif()
  add_test(NAME OutlineShapeTests COMMAND OutlineShapeTests ${CMAKE_CURRENT_SOURCE_DIR}/src/Game/Config/Shapes.ini ${menu_pictures})

  add_executable(BitmapTests tests/BitmapTests.cpp)
  target_link_libraries(BitmapTests PRIVATE avaris_build_flags Core avaris_zlib)
  add_test(NAME BitmapTests COMMAND BitmapTests ${CMAKE_CURRENT_BINARY_DIR}/BitmapTest.bmp)

  add_executable(NameTests tests/NameTests.cpp)
  target_link_libraries(NameTests PRIVATE avaris_build_flags avaris_zlib Core)
  add_test(NAME NameTests COMMAND NameTests)

  add_executable(BasicTests tests/BasicTests.cpp)
  target_link_libraries(BasicTests PRIVATE avaris_build_flags Core)
  add_test(NAME BasicTests COMMAND BasicTests)

  add_executable(ObjectTests tests/ObjectTests.cpp)
  target_link_libraries(ObjectTests PRIVATE avaris_build_flags Core)
  add_test(NAME ObjectTests COMMAND ObjectTests)

  add_executable(ObjectTableTests tests/ObjectTableTests.cpp)
  target_link_libraries(ObjectTableTests PRIVATE avaris_build_flags Core)
  add_test(NAME ObjectTableTests COMMAND ObjectTableTests)

  add_executable(PropertyTests tests/PropertyTests.cpp)
  target_link_libraries(PropertyTests PRIVATE avaris_build_flags Core)
  add_test(NAME PropertyTests COMMAND PropertyTests)

  add_executable(PackageTests tests/PackageTests.cpp)
  target_link_libraries(PackageTests PRIVATE avaris_build_flags Core)
  add_test(NAME PackageTests COMMAND PackageTests)

  add_executable(CompilerTests tests/CompilerTests.cpp)
  target_link_libraries(CompilerTests PRIVATE avaris_build_flags ScriptCompiler Engine)
  add_test(NAME CompilerTests COMMAND CompilerTests)

  add_executable(ScriptMachineTests tests/ScriptMachineTests.cpp)
  target_link_libraries(ScriptMachineTests PRIVATE avaris_build_flags Core)
  add_test(NAME ScriptMachineTests COMMAND ScriptMachineTests)

  add_executable(ScriptClassTests tests/ScriptClassTests.cpp)
  target_link_libraries(ScriptClassTests PRIVATE avaris_build_flags Core)
  add_test(NAME ScriptClassTests COMMAND ScriptClassTests)

  add_executable(HandleTests tests/HandleTests.cpp)
  target_link_libraries(HandleTests PRIVATE avaris_build_flags Core)
  add_test(NAME HandleTests COMMAND HandleTests)

  add_executable(LayoutTests tests/LayoutTests.cpp)
  target_link_libraries(LayoutTests PRIVATE avaris_build_flags SDLDrv avaris_zlib)
  add_test(NAME LayoutTests COMMAND LayoutTests)

  add_executable(LightTests tests/LightTests.cpp)
  target_link_libraries(LightTests PRIVATE avaris_build_flags SDLDrv)
  add_test(NAME LightTests COMMAND LightTests)
  add_executable(SurfaceDrawingTests tests/SurfaceDrawingTests.cpp)
  target_link_libraries(SurfaceDrawingTests PRIVATE avaris_build_flags SDLDrv)
  add_test(NAME SurfaceDrawingTests COMMAND SurfaceDrawingTests)
  add_executable(SceneTests tests/SceneTests.cpp)
  target_link_libraries(SceneTests PRIVATE avaris_build_flags SDLDrv)
  add_test(NAME SceneTests COMMAND SceneTests)
  add_executable(VisibilityTests tests/VisibilityTests.cpp)
  target_link_libraries(VisibilityTests PRIVATE avaris_build_flags SDLDrv)
  add_test(NAME VisibilityTests COMMAND VisibilityTests)
  add_executable(ViewTests tests/ViewTests.cpp)
  target_link_libraries(ViewTests PRIVATE avaris_build_flags SDLDrv avaris_upscale)
  add_test(NAME ViewTests COMMAND ViewTests)
  add_executable(StaticMeshTests tests/StaticMeshTests.cpp)
  target_link_libraries(StaticMeshTests PRIVATE avaris_build_flags Engine)
  add_test(NAME StaticMeshTests COMMAND StaticMeshTests)
  add_executable(VertexMeshTests tests/VertexMeshTests.cpp)
  target_link_libraries(VertexMeshTests PRIVATE avaris_build_flags SDLDrv)
  add_test(NAME VertexMeshTests COMMAND VertexMeshTests)
  add_executable(SkeletalMeshTests tests/SkeletalMeshTests.cpp)
  target_link_libraries(SkeletalMeshTests PRIVATE avaris_build_flags Engine)
  add_test(NAME SkeletalMeshTests COMMAND SkeletalMeshTests)

  add_executable(RenderTraceTests tests/RenderTraceTests.cpp)
  target_link_libraries(RenderTraceTests PRIVATE avaris_build_flags Engine)
  add_test(NAME RenderTraceTests COMMAND RenderTraceTests ${CMAKE_CURRENT_BINARY_DIR}/RenderTraceTest.jsonl)

  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  add_test(NAME AssetInstallTests COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/asset_install.py $<TARGET_FILE:AssetInstallProbe> ${CMAKE_CURRENT_BINARY_DIR}/AssetInstallTests)
  if(EXISTS "${AVARIS_TEST_ASSETS}/GUI/Classes")
    add_test(NAME ScriptHeaderTests COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tools/script_header.py --check)
    set_tests_properties(ScriptHeaderTests PROPERTIES ENVIRONMENT "AVARIS_SCRIPTS=${AVARIS_TEST_ASSETS}")
  endif()
  add_test(NAME RenderTraceCompareTests COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_render_traces.py --self-test)
  add_test(NAME FramebufferCompareTests COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_framebuffers.py --self-test)
  add_test(NAME WindowsCoreCompileTests COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/compile_windows_core.py ${CMAKE_CURRENT_BINARY_DIR}/windows-core-smoke)
  set_tests_properties(WindowsCoreCompileTests PROPERTIES SKIP_RETURN_CODE 77)
  add_test(NAME WindowsCoreDllTests COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/windows_core_dll.py ${CMAKE_CURRENT_BINARY_DIR}/windows-core-dll)
  set_tests_properties(WindowsCoreDllTests PROPERTIES SKIP_RETURN_CODE 77)

  add_executable(XactAudioTests tests/XactAudioTests.cpp)
  target_link_libraries(XactAudioTests PRIVATE avaris_build_flags avaris_xact)
  add_test(NAME XactAudioTests COMMAND XactAudioTests --cue-fixture ${CMAKE_CURRENT_BINARY_DIR}/XactCueFixture.xsb)

  add_executable(VoiceShapesTests tests/VoiceShapesTests.cpp)
  target_link_libraries(VoiceShapesTests PRIVATE avaris_build_flags avaris_voice)
  add_test(NAME VoiceShapesTests COMMAND VoiceShapesTests $<$<BOOL:${AVARIS_SPEECH}>:${CMAKE_BINARY_DIR}/System/Speech>)

  add_executable(AudioAttenuationTests tests/AudioAttenuationTests.cpp)
  target_link_libraries(AudioAttenuationTests PRIVATE avaris_build_flags avaris_alcuedistance avaris_xact OpenAL::OpenAL)
  add_test(NAME AudioAttenuationTests COMMAND AudioAttenuationTests)

  add_executable(RoomSoundTests tests/RoomSoundTests.cpp)
  target_link_libraries(RoomSoundTests PRIVATE avaris_build_flags avaris_alcuedistance OpenAL::OpenAL)
  add_test(NAME RoomSoundTests COMMAND RoomSoundTests)
  set_tests_properties(RoomSoundTests PROPERTIES SKIP_RETURN_CODE 77)

  add_executable(InputTests tests/InputTests.cpp)
  target_link_libraries(InputTests PRIVATE avaris_build_flags SDLDrv avaris_zlib)
  add_test(NAME InputTests COMMAND InputTests)
  set_tests_properties(InputTests PROPERTIES SKIP_RETURN_CODE 77)

  add_executable(ALAudioTests tests/ALAudioTests.cpp)
  target_include_directories(ALAudioTests PRIVATE src/Drivers/Audio/OpenAL/Inc)
  target_link_libraries(ALAudioTests PRIVATE avaris_build_flags SDLDrv avaris_zlib avaris_xact avaris_voice)
  add_dependencies(ALAudioTests ALAudio)
  add_test(NAME ALAudioTests COMMAND ALAudioTests $<TARGET_FILE:ALAudio> ${CMAKE_CURRENT_BINARY_DIR}/ALAudioFixture)
  set_tests_properties(ALAudioTests PROPERTIES ENVIRONMENT "ALSOFT_DRIVERS=null")

  add_executable(VulkanTests tests/VulkanTests.cpp)
  target_link_libraries(VulkanTests PRIVATE avaris_build_flags avaris_vulkan)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_program(XVFB_RUN xvfb-run)
    if(XVFB_RUN)
      # Separate display numbers, tests running in parallel would otherwise race for the same one.
      set(Display 201)
      foreach(Test VulkanTests VulkanLifecycleTests AntiAliasingTests OpenGLTests OpenGLAntiAliasingTests TextureFilterTests OpenGLTextureFilterTests)
        add_test(NAME ${Test} COMMAND ${XVFB_RUN} -a -n ${Display} -s "-screen 0 1280x720x24 -nolisten tcp" env SDL_VIDEODRIVER=x11 $<TARGET_FILE:${Test}>)
        math(EXPR Display "${Display} + 20")
      endforeach()
    else()
      message(WARNING "VulkanTests and VulkanLifecycleTests are disabled because xvfb-run is unavailable")
    endif()
  else()
    add_test(NAME VulkanTests COMMAND VulkanTests)
    add_test(NAME VulkanLifecycleTests COMMAND VulkanLifecycleTests)
  endif()

  add_executable(AntiAliasingTests tests/AntiAliasingTests.cpp)
  target_link_libraries(AntiAliasingTests PRIVATE avaris_build_flags avaris_vulkan)
  add_executable(TextureFilterTests tests/TextureFilterTests.cpp)
  target_link_libraries(TextureFilterTests PRIVATE avaris_build_flags avaris_vulkan avaris_upscale)

  # The same frames and expected pixels on the OpenGL ES renderer.
  add_executable(OpenGLTests tests/VulkanTests.cpp)
  add_executable(OpenGLAntiAliasingTests tests/AntiAliasingTests.cpp)
  add_executable(OpenGLTextureFilterTests tests/TextureFilterTests.cpp)
  target_link_libraries(OpenGLTextureFilterTests PRIVATE avaris_upscale)
  foreach(Test OpenGLTests OpenGLAntiAliasingTests OpenGLTextureFilterTests)
    target_compile_definitions(${Test} PRIVATE AVARIS_TEST_GLES=1)
    target_link_libraries(${Test} PRIVATE avaris_build_flags avaris_opengl)
  endforeach()

  add_executable(VulkanLifecycleTests tests/VulkanLifecycleTests.cpp)
  target_link_libraries(VulkanLifecycleTests PRIVATE avaris_build_flags SDLDrv VulkanDrv avaris_vulkan)

  add_executable(VulkanVertexTests tests/VulkanVertexTests.cpp)
  target_link_libraries(VulkanVertexTests PRIVATE avaris_build_flags VulkanDrv)
  add_test(NAME VulkanVertexTests COMMAND VulkanVertexTests)

  add_executable(MovieTests tests/MovieTests.cpp)
  target_include_directories(MovieTests PRIVATE src/Drivers/Video/Movie/Inc)
  target_link_libraries(MovieTests PRIVATE avaris_build_flags avaris_movie)
  find_program(FFMPEG_EXECUTABLE ffmpeg)
  if(FFMPEG_EXECUTABLE)
    add_test(NAME MovieFixtureGenerate COMMAND ${FFMPEG_EXECUTABLE} -v error -y
      -f lavfi -i testsrc2=size=64x48:rate=5 -t 1 -c:v rawvideo -pix_fmt bgr24
      ${CMAKE_CURRENT_BINARY_DIR}/MovieTest.avi)
    add_test(NAME SoundTracksGenerate COMMAND ${FFMPEG_EXECUTABLE} -v error -y
      -f lavfi -i sine=440:r=8000:d=0.2 -f lavfi -i sine=880:r=16000:d=0.2 -map 0 -map 1 -c:a pcm_s16le
      ${CMAKE_CURRENT_BINARY_DIR}/SoundTracks.avi)
    add_test(NAME SoundTracksTests COMMAND XactAudioTests --sound-tracks ${CMAKE_CURRENT_BINARY_DIR}/SoundTracks.avi)
    set_tests_properties(SoundTracksGenerate PROPERTIES FIXTURES_SETUP SoundTracksFixture)
    set_tests_properties(SoundTracksTests PROPERTIES FIXTURES_REQUIRED SoundTracksFixture)
    add_test(NAME MovieTests COMMAND MovieTests ${CMAKE_CURRENT_BINARY_DIR}/MovieTest.avi)
    set_tests_properties(MovieFixtureGenerate PROPERTIES FIXTURES_SETUP MovieFixture)
    set_tests_properties(MovieTests PROPERTIES FIXTURES_REQUIRED MovieFixture)
    add_executable(MovieLifecycleTests tests/MovieLifecycleTests.cpp)
    target_include_directories(MovieLifecycleTests PRIVATE src/Drivers/Video/Vulkan/Inc)
    target_link_libraries(MovieLifecycleTests PRIVATE avaris_build_flags Engine VulkanDrv avaris_vulkan avaris_movie avaris_zlib SDL3::SDL3)
    add_test(NAME MovieLifecycleTests COMMAND MovieLifecycleTests ${CMAKE_CURRENT_BINARY_DIR}/MovieTest.avi)
    set_tests_properties(MovieLifecycleTests PROPERTIES FIXTURES_REQUIRED MovieFixture)
  endif()
endif()
