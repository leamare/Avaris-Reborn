cmake_minimum_required(VERSION 3.26)
project(Avaris LANGUAGES C CXX)

option(AVARIS_32BIT "Build the original 32-bit x86 compatibility engine" OFF)
option(AVARIS_BULLET "Rigid bodies for actors with PHYS_Karma, made with Bullet (fetched when it is missing)" OFF)

set(AVARIS_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(AVARIS_SYSTEM_DIR ${CMAKE_BINARY_DIR}/System)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${AVARIS_SYSTEM_DIR})
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${AVARIS_SYSTEM_DIR})

# The modules find each other and the libraries beside them wherever the game is.
set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
set(CMAKE_BUILD_RPATH "\$ORIGIN")
add_library(avaris_build_flags INTERFACE)
target_compile_features(avaris_build_flags INTERFACE cxx_std_17)
target_compile_definitions(avaris_build_flags INTERFACE
  __LINUX__=1 __UNIX__=1 __FILE_NOCASE=1
  _FILE_OFFSET_BITS=64 NO_UNICODE_OS_SUPPORT=1)
target_compile_options(avaris_build_flags INTERFACE
  -fshort-wchar -fsigned-char -fno-strict-aliasing -fno-delete-null-pointer-checks
  -fpermissive -w
  # The names of source files in messages, without the place on the computer that built them.
  -fmacro-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}/=
  $<$<CXX_COMPILER_ID:Clang>:-fdelayed-template-parsing>)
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

add_library(avaris_ffmpeg STATIC src/Movie/Src/FFmpegLoader.cpp)
target_include_directories(avaris_ffmpeg PUBLIC src/Movie/Inc ${FFMPEG_INCLUDE_DIRS})
target_link_libraries(avaris_ffmpeg PRIVATE avaris_build_flags ${CMAKE_DL_LIBS})

add_library(avaris_xact STATIC src/Core/Src/XactAudio.cpp src/Core/Src/XactFFmpeg.cpp src/Core/Src/XactSoundBank.cpp)
target_include_directories(avaris_xact PUBLIC src/Core/Inc)
target_link_libraries(avaris_xact PRIVATE avaris_build_flags PUBLIC avaris_ffmpeg)

# 2x textures, for both renderers.
add_library(avaris_upscale STATIC src/VulkanDrv/Src/TextureUpscale.cpp)
target_include_directories(avaris_upscale PUBLIC src/VulkanDrv/Inc)
target_link_libraries(avaris_upscale PRIVATE avaris_build_flags)

add_library(avaris_fsr STATIC src/FidelityFX/src/components/fsr3upscaler/ffx_fsr3upscaler.cpp
  src/FidelityFX/src/shared/ffx_assert.cpp src/FidelityFX/src/shared/ffx_message.cpp src/FidelityFX/src/shared/ffx_object_management.cpp)
target_include_directories(avaris_fsr PUBLIC src/FidelityFX/include PRIVATE src/FidelityFX/src/shared src/FidelityFX/src/components/fsr3upscaler)
target_compile_options(avaris_fsr PRIVATE -include ${AVARIS_FSR_DIR}/Portability.h)
target_link_libraries(avaris_fsr PRIVATE avaris_build_flags)

add_library(avaris_vulkan STATIC src/VulkanDrv/Src/VulkanContext.cpp src/VulkanDrv/Src/VulkanFSR.cpp src/VulkanDrv/Src/VulkanMotion.cpp
  src/VulkanDrv/Src/VulkanScene.cpp)
add_dependencies(avaris_vulkan avaris_shaders)
target_include_directories(avaris_vulkan PUBLIC src/VulkanDrv/Inc src/Engine/Inc PRIVATE ${AVARIS_SHADER_DIR})
target_link_libraries(avaris_vulkan PUBLIC SDL3::SDL3 Vulkan::Vulkan PRIVATE avaris_build_flags avaris_fsr)

add_library(avaris_movie STATIC src/Movie/Src/FFmpegMoviePlayer.cpp)
target_include_directories(avaris_movie PUBLIC src/Movie/Inc src/Core/Inc ${FFMPEG_INCLUDE_DIRS})
target_link_libraries(avaris_movie PUBLIC avaris_build_flags avaris_ffmpeg ${CMAKE_DL_LIBS})

add_library(avaris_alcuedistance STATIC src/ALAudio/Src/ALCueDistance.cpp)
target_include_directories(avaris_alcuedistance PUBLIC src/ALAudio/Inc)
target_link_libraries(avaris_alcuedistance PRIVATE avaris_build_flags PUBLIC avaris_xact OpenAL::OpenAL)

add_library(ALAudio SHARED src/ALAudio/Src/ALAudio.cpp)
target_include_directories(ALAudio PUBLIC src/ALAudio/Inc)
target_compile_definitions(ALAudio PRIVATE GPackage=GPackageALAudio ThisPackage=ALAudio)
target_link_libraries(ALAudio PRIVATE avaris_build_flags PUBLIC Engine avaris_xact avaris_alcuedistance OpenAL::OpenAL)
set_target_properties(ALAudio PROPERTIES PREFIX "")

add_library(VulkanDrv SHARED src/VulkanDrv/Src/VulkanDrv.cpp src/VulkanDrv/Src/VulkanRenderInterface.cpp src/Movie/Src/MoviePlayback.cpp)
target_include_directories(VulkanDrv PUBLIC src/VulkanDrv/Inc src/SDLDrv/Inc PRIVATE src/Engine/Src)
target_compile_definitions(VulkanDrv PRIVATE GPackage=GPackageVulkanDrv ThisPackage=VulkanDrv)
target_link_libraries(VulkanDrv PRIVATE avaris_build_flags PUBLIC Engine avaris_vulkan avaris_upscale avaris_movie SDL3::SDL3 Vulkan::Vulkan)
set_target_properties(VulkanDrv PROPERTIES PREFIX "")

find_library(GLESV2_LIBRARY GLESv2 REQUIRED)
add_library(avaris_opengl STATIC src/OpenGLDrv/Src/OpenGLContext.cpp)
add_dependencies(avaris_opengl avaris_es_shaders)
target_include_directories(avaris_opengl PUBLIC src/OpenGLDrv/Inc src/Engine/Inc PRIVATE ${AVARIS_SHADER_DIR})
target_link_libraries(avaris_opengl PUBLIC SDL3::SDL3 ${GLESV2_LIBRARY} PRIVATE avaris_build_flags)

add_library(OpenGLDrv SHARED src/OpenGLDrv/Src/OpenGLDrv.cpp src/OpenGLDrv/Src/OpenGLRenderInterface.cpp src/Movie/Src/MoviePlayback.cpp)
target_include_directories(OpenGLDrv PUBLIC src/OpenGLDrv/Inc src/SDLDrv/Inc PRIVATE src/Engine/Src)
target_compile_definitions(OpenGLDrv PRIVATE GPackage=GPackageOpenGLDrv ThisPackage=OpenGLDrv)
target_link_libraries(OpenGLDrv PRIVATE avaris_build_flags PUBLIC Engine avaris_opengl avaris_upscale avaris_movie SDL3::SDL3)
set_target_properties(OpenGLDrv PROPERTIES PREFIX "")

add_library(SDLDrv SHARED
  src/SDLDrv/Src/SDLClient.cpp
  src/SDLDrv/Src/SDLDrv.cpp
  src/SDLDrv/Src/SDLInput.cpp
  src/SDLDrv/Src/SDLStartupScreens.cpp
  src/SDLDrv/Src/SDLViewport.cpp)
target_include_directories(SDLDrv PUBLIC src/SDLDrv/Inc)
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
  src/Core/Src/Core.cpp
  src/Core/Src/Guid.cpp
  src/Core/Src/UExporter.cpp
  src/Core/Src/UFactory.cpp
  src/Core/Src/UnAnsi.cpp
  src/Core/Src/UnBits.cpp
  src/Core/Src/UnCache.cpp
  src/Core/Src/UnClass.cpp
  src/Core/Src/UnCoreNative.cpp
  src/Core/Src/UnCoreNet.cpp
  src/Core/Src/UnCorSc.cpp
  src/Core/Src/UnLinker.cpp
  src/Core/Src/UnMath.cpp
  src/Core/Src/UnMem.cpp
  src/Core/Src/UnMisc.cpp
  src/Core/Src/UnMods.cpp
  src/Core/Src/UnName.cpp
  src/Core/Src/UnObj.cpp
  src/Core/Src/UnProp.cpp
  src/Core/Src/UnUnix.cpp
  src/Core/Src/UnThreadingUnix.cpp)
target_include_directories(Core PUBLIC src/Core/Inc)
target_compile_definitions(Core PRIVATE GPackage=GPackageCore)
target_link_libraries(Core PRIVATE avaris_build_flags avaris_zlib Threads::Threads ${CMAKE_DL_LIBS})
set_target_properties(Core PROPERTIES PREFIX "")

add_library(Engine SHARED
  src/Engine/Src/AFileLog.cpp
  src/Engine/Src/RenderTrace.cpp
  src/Engine/Src/AUCComboSceneManager.cpp
  src/Engine/Src/AxWeatherEffect.cpp
  src/Engine/Src/Engine.cpp
  src/Engine/Src/FContentManager.cpp
  src/Engine/Src/LineBreaking.cpp
  src/Engine/Src/MeshIndices.cpp
  src/Engine/Src/NullDrv.cpp
  src/Engine/Src/TextureBlocks.cpp
  src/Engine/Src/ULoadSaveManager.cpp
  src/Engine/Src/ULodMesh.cpp
  src/Engine/Src/UnActCol.cpp
  src/Engine/Src/UnActor.cpp
  src/Engine/Src/UnAudio.cpp
  src/Engine/Src/UnBeamEmitter.cpp
  src/Engine/Src/UnButtonGlyphs.cpp
  src/Engine/Src/UnCamera.cpp
  src/Engine/Src/UnCameraEffects.cpp
  src/Engine/Src/UnCamMgr.cpp
  src/Engine/Src/UnCanvas.cpp
  src/Engine/Src/UnController.cpp
  src/Engine/Src/UnConvexVolume.cpp
  src/Engine/Src/UnEngine.cpp
  src/Engine/Src/UnErrorChecking.cpp
  src/Engine/Src/UnFluidSurface.cpp
  src/Engine/Src/UnFont.cpp
  src/Engine/Src/UnForceFeedbackWaveform.cpp
  src/Engine/Src/UnFPoly.cpp
  src/Engine/Src/UnGame.cpp
  src/Engine/Src/UnGameUtilities.cpp
  src/Engine/Src/UnIn.cpp
  src/Engine/Src/UnInteraction.cpp
  src/Engine/Src/UnInteractionMaster.cpp
  src/Engine/Src/UnkDOP.cpp
  src/Engine/Src/UnLevAct.cpp
  src/Engine/Src/UnLevel.cpp
  src/Engine/Src/UnLevTic.cpp
  src/Engine/Src/UnLodMesh.cpp
  src/Engine/Src/UnMaterial.cpp
  src/Engine/Src/UnMatineeTools.cpp
  src/Engine/Src/UnMesh.cpp
  src/Engine/Src/UnMeshEmitter.cpp
  src/Engine/Src/UnMovieScreen.cpp
  src/Engine/Src/UnScreenEffect.cpp
  src/Engine/Src/UnModel.cpp
  src/Engine/Src/UnModelLight.cpp
  src/Engine/Src/UnMover.cpp
  src/Engine/Src/UnNavigationPoint.cpp
  src/Engine/Src/UnOctree.cpp
  src/Engine/Src/UnParams.cpp
  src/Engine/Src/UnParticleEmitter.cpp
  src/Engine/Src/UnParticleSystem.cpp
  src/Engine/Src/UnPath.cpp
  src/Engine/Src/UnPawn.cpp
  src/Engine/Src/UnPhysic.cpp
  src/Engine/Src/UnPixelShaderMaterial.cpp
  src/Engine/Src/UnPlayer.cpp
  src/Engine/Src/UnPlayerProfile.cpp
  src/Engine/Src/UnPlayerStats.cpp
  src/Engine/Src/UnPrim.cpp
  src/Engine/Src/UnProjector.cpp
  src/Engine/Src/UnReach.cpp
  src/Engine/Src/UnRebuildTools.cpp
  src/Engine/Src/UnRender.cpp
  src/Engine/Src/UnRenderActorLighting.cpp
  src/Engine/Src/UnRenderBatch.cpp
  src/Engine/Src/UnRenderBSP.cpp
  src/Engine/Src/UnRenderEditorActor.cpp
  src/Engine/Src/UnRenderLight.cpp
  src/Engine/Src/UnRenderPool.cpp
  src/Engine/Src/UnRenderResource.cpp
  src/Engine/Src/UnRenderStaticMesh.cpp
  src/Engine/Src/UnRenderUtil.cpp
  src/Engine/Src/UnRenderVisibility.cpp
  src/Engine/Src/UnRoute.cpp
  src/Engine/Src/UnSceneManager.cpp
  src/Engine/Src/UnScript.cpp
  src/Engine/Src/UnScriptPatcher.cpp
  src/Engine/Src/UnScriptedTexture.cpp
  src/Engine/Src/UnShadowProjector.cpp
  src/Engine/Src/UnSkeletalMesh.cpp
  src/Engine/Src/UnSkeletalMeshCollision.cpp
  src/Engine/Src/UnSkeletalTools.cpp
  src/Engine/Src/UnSparkEmitter.cpp
  src/Engine/Src/UnSplitScreenMgr.cpp
  src/Engine/Src/UnSpriteEmitter.cpp
  src/Engine/Src/UnStatGraph.cpp
  src/Engine/Src/UnStaticMesh.cpp
  src/Engine/Src/UnStaticMeshBuild.cpp
  src/Engine/Src/UnStaticMeshCollision.cpp
  src/Engine/Src/UnStats.cpp
  src/Engine/Src/UnTerrain.cpp
  src/Engine/Src/UnTerrainTools.cpp
  src/Engine/Src/UnTex.cpp
  src/Engine/Src/UnXboxData.cpp
  src/Engine/Src/UnTrace.cpp
  src/Engine/Src/UnUCRibbonEmitter.cpp
  src/Engine/Src/UnUCTrailEmitter.cpp
  src/Engine/Src/UnURL.cpp
  src/Engine/Src/UnVertexShaderConfigs.cpp
  src/Engine/Src/UnVertMesh.cpp
  src/Engine/Src/UnViewportMgr.cpp
  src/Engine/Src/UnBunch.cpp
  src/Engine/Src/UnChan.cpp
  src/Engine/Src/UnConn.cpp
  src/Engine/Src/UnDemoPenLev.cpp
  src/Engine/Src/UnDemoRec.cpp
  src/Engine/Src/UnDownload.cpp
  src/Engine/Src/UnNetDrv.cpp
  src/Engine/Src/UnPenLev.cpp)
target_include_directories(Engine PUBLIC src/Engine/Inc PRIVATE src/Engine/Src)
target_compile_definitions(Engine PRIVATE GPackage=GPackageEngine ThisPackage=Engine)
target_link_libraries(Engine PRIVATE avaris_build_flags avaris_meshoptimizer avaris_unibreak PUBLIC Core)
set_target_properties(Engine PROPERTIES PREFIX "")
if(AVARIS_BULLET)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  execute_process(COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/fetch_bullet.py ${CMAKE_CURRENT_SOURCE_DIR}/build/dependencies
    OUTPUT_VARIABLE AVARIS_BULLET_DIR OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
  add_library(avaris_bullet STATIC
    src/Physics/Src/BulletWorld.cpp
    ${AVARIS_BULLET_DIR}/btLinearMathAll.cpp
    ${AVARIS_BULLET_DIR}/btBulletCollisionAll.cpp
    ${AVARIS_BULLET_DIR}/btBulletDynamicsAll.cpp)
  target_include_directories(avaris_bullet PUBLIC src/Physics/Inc PRIVATE ${AVARIS_BULLET_DIR})
  target_compile_features(avaris_bullet PRIVATE cxx_std_17)
  target_compile_options(avaris_bullet PRIVATE -w -fvisibility=hidden $<$<BOOL:${AVARIS_32BIT}>:-m32>)
  target_sources(Engine PRIVATE src/Physics/Src/RigidPhysics.cpp)
  target_compile_definitions(Engine PRIVATE WITH_BULLET=1)
  target_link_libraries(Engine PRIVATE avaris_bullet)
endif()

add_library(IpDrv SHARED
  src/IpDrv/Src/CompressFiles.cpp
  src/IpDrv/Src/GameSpy.cpp
  src/IpDrv/Src/HttpDownload.cpp
  src/IpDrv/Src/NetDriver.cpp
  src/IpDrv/Src/NetLinks.cpp
  src/IpDrv/Src/ScriptLinks.cpp
  src/IpDrv/Src/ServerQuery.cpp
  src/IpDrv/Src/ServerUplink.cpp
  src/IpDrv/Src/Sockets.cpp)
target_include_directories(IpDrv PUBLIC src/IpDrv/Inc PRIVATE src/IpDrv/Src)
target_compile_definitions(IpDrv PRIVATE GPackage=GPackageIpDrv ThisPackage=IpDrv)
target_link_libraries(IpDrv PRIVATE avaris_build_flags PUBLIC Engine)
set_target_properties(IpDrv PROPERTIES PREFIX "")

add_library(UnrealGame SHARED src/UnrealGame/Src/UnrealGame.cpp)
target_include_directories(UnrealGame PUBLIC src/UnrealGame/Inc PRIVATE src/UnrealGame/Src)
target_compile_definitions(UnrealGame PRIVATE GPackage=GPackageUnrealGame ThisPackage=UnrealGame)
target_link_libraries(UnrealGame PRIVATE avaris_build_flags PUBLIC Engine)
set_target_properties(UnrealGame PROPERTIES PREFIX "")

add_library(UCGameplay SHARED
  src/UCGameplay/Src/UCCamera.cpp
  src/UCGameplay/Src/UCCameraEffects.cpp
  src/UCGameplay/Src/UCGameplay.cpp
  src/UCGameplay/Src/UCHUD.cpp
  src/UCGameplay/Src/UCHUDSides.cpp
  src/UCGameplay/Src/UCLadder.cpp
  src/UCGameplay/Src/UCManualJumpPad.cpp
  src/UCGameplay/Src/UCPawn.cpp
  src/UCGameplay/Src/UCReplication.cpp
  src/UCGameplay/Src/UCWeapons.cpp)
target_include_directories(UCGameplay PUBLIC src/UCGameplay/Inc
  PRIVATE src/UCGameplay/Src src/UnrealGame/Inc)
target_compile_definitions(UCGameplay PRIVATE GPackage=GPackageUCGameplay ThisPackage=UCGameplay)
target_link_libraries(UCGameplay PRIVATE avaris_build_flags PUBLIC UnrealGame)
set_target_properties(UCGameplay PROPERTIES PREFIX "")

add_library(UCElements SHARED src/UCElements/Src/UCElements.cpp)
target_include_directories(UCElements PUBLIC src/UCElements/Inc PRIVATE src/UCElements/Src)
target_compile_definitions(UCElements PRIVATE GPackage=GPackageUCElements ThisPackage=UCElements)
target_link_libraries(UCElements PRIVATE avaris_build_flags PUBLIC Engine)
set_target_properties(UCElements PROPERTIES PREFIX "")

add_library(GUI SHARED
  src/GUI/Src/Component.cpp
  src/GUI/Src/ComponentObjects.cpp
  src/GUI/Src/Controls.cpp
  src/GUI/Src/GUI.cpp
  src/GUI/Src/Lists.cpp
  src/GUI/Src/MenuController.cpp
  src/GUI/Src/MenuDesigner.cpp
  src/GUI/Src/MenuInput.cpp
  src/GUI/Src/MenuPointer.cpp
  src/GUI/Src/Pages.cpp
  src/GUI/Src/Styles.cpp
  src/GUI/Src/UIXInteraction.cpp)
target_include_directories(GUI PUBLIC src/GUI/Inc
  PRIVATE src/GUI/Src src/IpDrv/Inc)
target_compile_definitions(GUI PRIVATE GPackage=GPackageGUI ThisPackage=GUI)
target_link_libraries(GUI PRIVATE avaris_build_flags PUBLIC IpDrv UCGameplay)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_options(GUI PRIVATE "LINKER:-z,defs")
endif()
set_target_properties(GUI PROPERTIES PREFIX "")

# Installs the original content and opens before the game.
foreach(picture SetupFont Logo)
  add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/${picture}.h
    COMMAND ${XXD} -i -n ${picture}Png ${CMAKE_CURRENT_SOURCE_DIR}/src/SDLLaunch/Res/${picture}.png ${CMAKE_CURRENT_BINARY_DIR}/generated/${picture}.h
    DEPENDS src/SDLLaunch/Res/${picture}.png)
endforeach()
add_library(avaris_setup STATIC src/SDLLaunch/Src/AssetInstall.cpp src/SDLLaunch/Src/DiscSource.cpp src/SDLLaunch/Src/SetupWindow.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/generated/SetupFont.h ${CMAKE_CURRENT_BINARY_DIR}/generated/Logo.h)
target_include_directories(avaris_setup PUBLIC src/SDLLaunch/Src PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(avaris_setup PRIVATE avaris_build_flags PUBLIC avaris_zlib SDL3::SDL3)

add_executable(Avaris src/SDLLaunch/Src/SDLLaunch.cpp)
target_include_directories(Avaris PRIVATE src/SDLLaunch/Src)
target_link_libraries(Avaris PRIVATE avaris_build_flags avaris_setup avaris_zlib Engine)
set_target_properties(Avaris PROPERTIES BUILD_RPATH "\$ORIGIN" INSTALL_RPATH "\$ORIGIN")

# For the root of an installed game.
add_executable(AvarisStarter src/SDLLaunch/Src/Starter.cpp)

# For unpack-disc.sh.
add_executable(AvarisUnpack src/SDLLaunch/Src/Unpack.cpp)
target_link_libraries(AvarisUnpack PRIVATE avaris_build_flags avaris_setup)

add_library(UWeb SHARED src/UWeb/Src/WebServer.cpp)
target_include_directories(UWeb PUBLIC src/UWeb/Inc PRIVATE src/Engine/Src)
target_compile_definitions(UWeb PRIVATE GPackage=GPackageUWeb ThisPackage=UWeb)
target_link_libraries(UWeb PRIVATE avaris_build_flags PUBLIC Engine IpDrv)
set_target_properties(UWeb PROPERTIES PREFIX "")

# Editor holds the UnrealScript compiler and the content commandlets of UCC.
add_library(Editor SHARED
  src/Editor/Src/Editor.cpp
  src/Editor/Src/FTextFilter.cpp
  src/Editor/Src/TTFontImport.cpp
  src/Editor/Src/UAnalyzeContentCommandlet.cpp
  src/Editor/Src/UAnalyzeMeshesCommandlet.cpp
  src/Editor/Src/UAnalyzeScriptCommandlet.cpp
  src/Editor/Src/UBatchExportCommandlet.cpp
  src/Editor/Src/UBrushBuilder.cpp
  src/Editor/Src/UCheckLODActorsCommandlet.cpp
  src/Editor/Src/UCompileWeaponsCommandlet.cpp
  src/Editor/Src/UConformCommandlet.cpp
  src/Editor/Src/UContentCommandlets.cpp
  src/Editor/Src/UConvertMaterialCommandlet.cpp
  src/Editor/Src/UCutdownContentCommandlet.cpp
  src/Editor/Src/UDXTConvertCommandlet.cpp
  src/Editor/Src/UDumpIntCommandlet.cpp
  src/Editor/Src/UFindInstancesCommandlet.cpp
  src/Editor/Src/UFindRefCommandlet.cpp
  src/Editor/Src/UFontKerningCommandlet.cpp
  src/Editor/Src/UFontUpdateCommandlet.cpp
  src/Editor/Src/UInvalidMaterialsCommandlet.cpp
  src/Editor/Src/UListAmbientSoundsCommandlet.cpp
  src/Editor/Src/UListBrokenDistortionCommandlet.cpp
  src/Editor/Src/UListDuplicateEmittersCommandlet.cpp
  src/Editor/Src/UMakeCommandlet.cpp
  src/Editor/Src/UMapConvertCommandlet.cpp
  src/Editor/Src/UMasterCommandlet.cpp
  src/Editor/Src/UPkgCommandlet.cpp
  src/Editor/Src/URebuildPathsCommandlet.cpp
  src/Editor/Src/URedigestAnimationsCommandlet.cpp
  src/Editor/Src/UReferenceCountCommandlet.cpp
  src/Editor/Src/URemoveDuplicatesCommandlet.cpp
  src/Editor/Src/URemoveTwoSidedCommandlet.cpp
  src/Editor/Src/UResavePackageCommandlet.cpp
  src/Editor/Src/UStaticMeshCacheEfficiency.cpp
  src/Editor/Src/UStripSourceCommandlet.cpp
  src/Editor/Src/UnBsp.cpp
  src/Editor/Src/UnEdCnst.cpp
  src/Editor/Src/UnEdCsg.cpp
  src/Editor/Src/UnEdExp.cpp
  src/Editor/Src/UnEdFact.cpp
  src/Editor/Src/UnEdLevelStat.cpp
  src/Editor/Src/UnEdSrv.cpp
  src/Editor/Src/UnEdTran.cpp
  src/Editor/Src/UnEditor.cpp
  src/Editor/Src/UnLightwaveImporter.cpp
  src/Editor/Src/UnMeshEd.cpp
  src/Editor/Src/UnMeshLP.cpp
  src/Editor/Src/UnParams.cpp
  src/Editor/Src/UnPrefab.cpp
  src/Editor/Src/UnScrCom.cpp
  src/Editor/Src/UnShadow.cpp
  src/Editor/Src/UnStaticMesh.cpp
  src/Editor/Src/UnTopics.cpp
  src/Editor/Src/UnVisi.cpp
  src/Editor/Src/xObjExporters.cpp)
target_include_directories(Editor PUBLIC src/Editor/Inc PRIVATE src/Editor/Src src/Engine/Src)
target_compile_definitions(Editor PRIVATE GPackage=GPackageEditor ThisPackage=Editor)
target_link_libraries(Editor PRIVATE avaris_build_flags PUBLIC Engine)
set_target_properties(Editor PROPERTIES PREFIX "")

add_executable(UCC src/UCC/Src/UCC.cpp)
target_include_directories(UCC PRIVATE src/Core/Src)
target_link_libraries(UCC PRIVATE avaris_build_flags avaris_zlib Engine)
set_target_properties(UCC PROPERTIES BUILD_RPATH "\$ORIGIN" INSTALL_RPATH "\$ORIGIN")

include(CTest)
if(BUILD_TESTING)
  add_executable(EngineDataTests tests/EngineDataTests.cpp)
  target_link_libraries(EngineDataTests PRIVATE avaris_build_flags avaris_zlib Engine)
  add_test(NAME EngineDataTests COMMAND EngineDataTests)

  if(AVARIS_BULLET)
    add_executable(RigidBodyTests tests/RigidBodyTests.cpp)
    target_link_libraries(RigidBodyTests PRIVATE avaris_bullet)
    add_test(NAME RigidBodyTests COMMAND RigidBodyTests)
  endif()

  add_executable(GuidTests tests/GuidTests.cpp)
  target_include_directories(GuidTests PRIVATE src/Core/Src)
  target_link_libraries(GuidTests PRIVATE avaris_build_flags Core)
  add_test(NAME GuidTests COMMAND GuidTests)

  add_executable(NativeBindingTests tests/NativeBindingTests.cpp)
  target_include_directories(NativeBindingTests PRIVATE src/Core/Src)
  target_link_libraries(NativeBindingTests PRIVATE avaris_build_flags avaris_zlib Core)
  add_test(NAME NativeBindingTests COMMAND NativeBindingTests)

  add_executable(FileManagerTests tests/FileManagerTests.cpp)
  target_include_directories(FileManagerTests PRIVATE src/Core/Src)
  target_link_libraries(FileManagerTests PRIVATE avaris_build_flags avaris_zlib Core)
  add_test(NAME FileManagerTests COMMAND FileManagerTests)

  add_executable(AssetInstallProbe tests/AssetInstallProbe.cpp)
  target_link_libraries(AssetInstallProbe PRIVATE avaris_build_flags avaris_setup)

  add_executable(ModTests tests/ModTests.cpp)
  target_include_directories(ModTests PRIVATE src/Core/Src)
  target_link_libraries(ModTests PRIVATE avaris_build_flags avaris_zlib Core)
  add_test(NAME ModTests COMMAND ModTests)

  add_executable(GameSpyTests tests/GameSpyTests.cpp)
  target_include_directories(GameSpyTests PRIVATE src/Core/Src src/IpDrv/Inc)
  target_link_libraries(GameSpyTests PRIVATE avaris_build_flags IpDrv)
  add_test(NAME GameSpyTests COMMAND GameSpyTests)

  add_executable(NetworkTests tests/NetworkTests.cpp)
  target_include_directories(NetworkTests PRIVATE src/Core/Src src/IpDrv/Inc)
  target_link_libraries(NetworkTests PRIVATE avaris_build_flags IpDrv avaris_zlib)
  add_test(NAME NetworkTests COMMAND NetworkTests)

  set(content ${CMAKE_CURRENT_SOURCE_DIR}/assets/content)
  if(NOT EXISTS ${content}/System/Engine.u)
    set(content ${CMAKE_CURRENT_SOURCE_DIR}/../Avaris-UC2004)
  endif()
  set(AVARIS_TEST_ASSETS ${content} CACHE PATH "Original assets for the script package test")
  if(EXISTS "${AVARIS_TEST_ASSETS}/System/Engine.u")
    add_test(NAME ScriptPackageTests COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/build-scripts.sh ${AVARIS_TEST_ASSETS})
    set_tests_properties(ScriptPackageTests PROPERTIES ENVIRONMENT "AVARIS_BUILD_DIR=${CMAKE_CURRENT_BINARY_DIR}")
  endif()

  add_executable(BitmapTests tests/BitmapTests.cpp)
  target_link_libraries(BitmapTests PRIVATE avaris_build_flags Core avaris_zlib)
  add_test(NAME BitmapTests COMMAND BitmapTests ${CMAKE_CURRENT_BINARY_DIR}/BitmapTest.bmp)

  add_executable(ThreadingTests tests/ThreadingTests.cpp)
  target_include_directories(ThreadingTests PRIVATE src/Core/Src)
  target_link_libraries(ThreadingTests PRIVATE avaris_build_flags Core)
  add_test(NAME ThreadingTests COMMAND ThreadingTests)

  add_executable(ThreadRaceTests tests/ThreadRaceTests.cpp)
  target_include_directories(ThreadRaceTests PRIVATE src/Core/Src)
  target_link_libraries(ThreadRaceTests PRIVATE avaris_build_flags Core)
  add_test(NAME ThreadRaceTests COMMAND ThreadRaceTests)

  add_executable(LayoutTests tests/LayoutTests.cpp)
  target_include_directories(LayoutTests PRIVATE src/Engine/Src)
  target_link_libraries(LayoutTests PRIVATE avaris_build_flags SDLDrv avaris_zlib)
  add_test(NAME LayoutTests COMMAND LayoutTests)

  add_executable(RenderTraceTests tests/RenderTraceTests.cpp)
  target_include_directories(RenderTraceTests PRIVATE src/Engine/Src)
  target_link_libraries(RenderTraceTests PRIVATE avaris_build_flags Engine)
  add_test(NAME RenderTraceTests COMMAND RenderTraceTests ${CMAKE_CURRENT_BINARY_DIR}/RenderTraceTest.jsonl)

  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  add_test(NAME AssetInstallTests COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/asset_install.py $<TARGET_FILE:AssetInstallProbe> ${CMAKE_CURRENT_BINARY_DIR}/AssetInstallTests)
  add_test(NAME ScriptHeaderTests COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tools/script_header.py --check)
  add_test(NAME RenderTraceCompareTests COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_render_traces.py --self-test)
  add_test(NAME FramebufferCompareTests COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_framebuffers.py --self-test)
  add_test(NAME WindowsCoreCompileTests COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/compile_windows_core.py ${CMAKE_CURRENT_BINARY_DIR}/windows-core-smoke)
  set_tests_properties(WindowsCoreCompileTests PROPERTIES SKIP_RETURN_CODE 77)
  add_test(NAME WindowsCoreDllTests COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/windows_core_dll.py ${CMAKE_CURRENT_BINARY_DIR}/windows-core-dll)
  set_tests_properties(WindowsCoreDllTests PROPERTIES SKIP_RETURN_CODE 77)

  add_executable(XactAudioTests tests/XactAudioTests.cpp)
  target_link_libraries(XactAudioTests PRIVATE avaris_build_flags avaris_xact)
  add_test(NAME XactAudioTests COMMAND XactAudioTests --cue-fixture ${CMAKE_CURRENT_BINARY_DIR}/XactCueFixture.xsb)

  add_executable(AudioAttenuationTests tests/AudioAttenuationTests.cpp)
  target_link_libraries(AudioAttenuationTests PRIVATE avaris_build_flags avaris_alcuedistance avaris_xact OpenAL::OpenAL)
  add_test(NAME AudioAttenuationTests COMMAND AudioAttenuationTests)

  add_executable(InputTests tests/InputTests.cpp)
  target_include_directories(InputTests PRIVATE src/Engine/Src)
  target_link_libraries(InputTests PRIVATE avaris_build_flags SDLDrv avaris_zlib)
  add_test(NAME InputTests COMMAND InputTests)
  set_tests_properties(InputTests PROPERTIES SKIP_RETURN_CODE 77)

  add_executable(ALAudioTests tests/ALAudioTests.cpp)
  target_include_directories(ALAudioTests PRIVATE src/Engine/Src src/ALAudio/Inc)
  target_link_libraries(ALAudioTests PRIVATE avaris_build_flags SDLDrv avaris_zlib avaris_xact)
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
  target_include_directories(VulkanLifecycleTests PRIVATE src/Engine/Src)
  target_link_libraries(VulkanLifecycleTests PRIVATE avaris_build_flags SDLDrv VulkanDrv avaris_vulkan)

  add_executable(VulkanVertexTests tests/VulkanVertexTests.cpp)
  target_include_directories(VulkanVertexTests PRIVATE src/Engine/Src)
  target_link_libraries(VulkanVertexTests PRIVATE avaris_build_flags VulkanDrv)
  add_test(NAME VulkanVertexTests COMMAND VulkanVertexTests)

  add_executable(MovieTests tests/MovieTests.cpp)
  target_include_directories(MovieTests PRIVATE src/Movie/Inc)
  target_link_libraries(MovieTests PRIVATE avaris_build_flags avaris_movie)
  find_program(FFMPEG_EXECUTABLE ffmpeg)
  if(FFMPEG_EXECUTABLE)
    add_test(NAME MovieFixtureGenerate COMMAND ${FFMPEG_EXECUTABLE} -v error -y
      -f lavfi -i testsrc2=size=64x48:rate=5 -t 1 -c:v rawvideo -pix_fmt bgr24
      ${CMAKE_CURRENT_BINARY_DIR}/MovieTest.avi)
    add_test(NAME MovieTests COMMAND MovieTests ${CMAKE_CURRENT_BINARY_DIR}/MovieTest.avi)
    set_tests_properties(MovieFixtureGenerate PROPERTIES FIXTURES_SETUP MovieFixture)
    set_tests_properties(MovieTests PROPERTIES FIXTURES_REQUIRED MovieFixture)
    add_executable(MovieLifecycleTests tests/MovieLifecycleTests.cpp)
    target_include_directories(MovieLifecycleTests PRIVATE src/Engine/Src src/VulkanDrv/Inc)
    target_link_libraries(MovieLifecycleTests PRIVATE avaris_build_flags Engine VulkanDrv avaris_vulkan avaris_movie avaris_zlib SDL3::SDL3)
    add_test(NAME MovieLifecycleTests COMMAND MovieLifecycleTests ${CMAKE_CURRENT_BINARY_DIR}/MovieTest.avi)
    set_tests_properties(MovieLifecycleTests PROPERTIES FIXTURES_REQUIRED MovieFixture)
  endif()
endif()
