# The shaders of the renderers as C headers, and the targets avaris_shaders (Vulkan), avaris_es_shaders (OpenGL) and
# avaris_hlsl_shaders (Direct3D 11) that build them. AVARIS_ROOT is the root of the project, AVARIS_SHADER_DIR where they go.
find_program(GLSLANG_VALIDATOR glslangValidator REQUIRED)
find_program(XXD xxd REQUIRED)
file(MAKE_DIRECTORY ${AVARIS_SHADER_DIR}/es)
file(GLOB AVARIS_SHADER_PARTS CONFIGURE_DEPENDS ${AVARIS_ROOT}/src/Drivers/Video/Common/Shaders/*.glsl)
list(APPEND AVARIS_SHADER_PARTS ${AVARIS_ROOT}/cmake/MergeShader.cmake)
set(AVARIS_VULKAN_HEADERS)
foreach(Shader Primitive.vert Primitive.frag Post.vert FXAA.frag SSAA.frag MSAA.frag Upscale.frag UpscaleMSAA.frag Occlusion.frag OcclusionBlur.frag
    MotionCamera.frag Motion.vert Motion.frag)
  string(REPLACE ".vert" "Vert" Symbol ${Shader})
  string(REPLACE ".frag" "Frag" Symbol ${Symbol})
  set(Source ${AVARIS_ROOT}/src/Drivers/Video/Vulkan/Shaders/${Shader})
  add_custom_command(OUTPUT ${AVARIS_SHADER_DIR}/${Symbol}.h
    COMMAND ${CMAKE_COMMAND} -DINPUT=${Source} -DOUTPUT=${AVARIS_SHADER_DIR}/${Shader} -P ${AVARIS_ROOT}/cmake/MergeShader.cmake
    COMMAND ${GLSLANG_VALIDATOR} -V --target-env vulkan1.0 -o ${AVARIS_SHADER_DIR}/${Shader}.spv ${AVARIS_SHADER_DIR}/${Shader}
    COMMAND ${XXD} -i -n ${Symbol}Spv ${AVARIS_SHADER_DIR}/${Shader}.spv ${AVARIS_SHADER_DIR}/${Symbol}.h
    DEPENDS ${Source} ${AVARIS_SHADER_PARTS})
  list(APPEND AVARIS_VULKAN_HEADERS ${AVARIS_SHADER_DIR}/${Symbol}.h)
endforeach()
set(AVARIS_FSR_DIR ${AVARIS_ROOT}/src/ThirdParty/FidelityFX)
file(GLOB_RECURSE AVARIS_FSR_PARTS CONFIGURE_DEPENDS ${AVARIS_FSR_DIR}/include/FidelityFX/gpu/*)
set(AVARIS_FSR_OPTIONS -DFFX_GPU=1 -DFFX_HALF=0 -DFFX_SPD_NO_WAVE_OPERATIONS=1
  -DFFX_FSR3UPSCALER_OPTION_UPSAMPLE_SAMPLERS_USE_DATA_HALF=0 -DFFX_FSR3UPSCALER_OPTION_ACCUMULATE_SAMPLERS_USE_DATA_HALF=0
  -DFFX_FSR3UPSCALER_OPTION_REPROJECT_SAMPLERS_USE_DATA_HALF=1 -DFFX_FSR3UPSCALER_OPTION_POSTPROCESSLOCKSTATUS_SAMPLERS_USE_DATA_HALF=0
  -DFFX_FSR3UPSCALER_OPTION_UPSAMPLE_USE_LANCZOS_TYPE=2 -DFFX_FSR3UPSCALER_OPTION_REPROJECT_USE_LANCZOS_TYPE=0
  -DFFX_FSR3UPSCALER_OPTION_HDR_COLOR_INPUT=0 -DFFX_FSR3UPSCALER_OPTION_LOW_RESOLUTION_MOTION_VECTORS=1
  -DFFX_FSR3UPSCALER_OPTION_JITTERED_MOTION_VECTORS=0 -DFFX_FSR3UPSCALER_OPTION_INVERTED_DEPTH=0
  -DFFX_FSR3UPSCALER_OPTION_APPLY_SHARPENING=1)
set(AVARIS_FSR_PASSES Accumulate=accumulate LumaInstability=luma_instability LumaPyramid=luma_pyramid PrepareInputs=prepare_inputs
  PrepareReactivity=prepare_reactivity RCAS=rcas ShadingChange=shading_change ShadingChangePyramid=shading_change_pyramid)
foreach(Entry ${AVARIS_FSR_PASSES})
  string(REGEX REPLACE "=.*" "" Name ${Entry})
  string(REGEX REPLACE ".*=" "" Pass ${Entry})
  set(Source ${AVARIS_FSR_DIR}/src/backends/vk/shaders/fsr3upscaler/ffx_fsr3upscaler_${Pass}_pass.glsl)
  add_custom_command(OUTPUT ${AVARIS_SHADER_DIR}/FSR${Name}.h
    COMMAND ${GLSLANG_VALIDATOR} -V -S comp --target-env vulkan1.0 -DFFX_GLSL=1 ${AVARIS_FSR_OPTIONS} -I${AVARIS_FSR_DIR}/include/FidelityFX/gpu
      -o ${AVARIS_SHADER_DIR}/FSR${Name}.spv ${Source}
    COMMAND ${XXD} -i -n FSR${Name}Spv ${AVARIS_SHADER_DIR}/FSR${Name}.spv ${AVARIS_SHADER_DIR}/FSR${Name}.h
    DEPENDS ${Source} ${AVARIS_FSR_PARTS})
  list(APPEND AVARIS_VULKAN_HEADERS ${AVARIS_SHADER_DIR}/FSR${Name}.h)
endforeach()
add_custom_target(avaris_shaders DEPENDS ${AVARIS_VULKAN_HEADERS})

set(AVARIS_ES_HEADERS)
foreach(Shader Primitive.vert Primitive.frag Depth.frag Post.vert FXAA.frag SSAA.frag Upscale.frag Occlusion.frag OcclusionBlur.frag)
  string(REPLACE "." "" Symbol ES${Shader})
  set(Source ${AVARIS_ROOT}/src/Drivers/Video/OpenGL/Shaders/${Shader})
  set(Input ${AVARIS_SHADER_DIR}/es/${Shader})
  add_custom_command(OUTPUT ${AVARIS_SHADER_DIR}/${Symbol}.h
    COMMAND ${CMAKE_COMMAND} -DINPUT=${Source} -DOUTPUT=${Input} -P ${AVARIS_ROOT}/cmake/MergeShader.cmake
    COMMAND ${GLSLANG_VALIDATOR} ${Input}
    COMMAND ${XXD} -i -n ${Symbol} ${Input} ${AVARIS_SHADER_DIR}/${Symbol}.h
    DEPENDS ${Source} ${AVARIS_SHADER_PARTS})
  list(APPEND AVARIS_ES_HEADERS ${AVARIS_SHADER_DIR}/${Symbol}.h)
endforeach()
add_custom_target(avaris_es_shaders DEPENDS ${AVARIS_ES_HEADERS})

# HLSL is compiled on the computer of the player, only the Windows build has it.
set(AVARIS_HLSL_HEADERS)
function(avaris_hlsl Name Source Options)
  add_custom_command(OUTPUT ${AVARIS_SHADER_DIR}/${Name}.h
    COMMAND ${CMAKE_COMMAND} -DCLANG=${AVARIS_CLANG} -DINPUT=${Source} -DOUTPUT=${AVARIS_SHADER_DIR}/${Name}.hlsl "-DOPTIONS=${Options}"
      -P ${AVARIS_ROOT}/cmake/FlattenShader.cmake
    COMMAND ${XXD} -i -n ${Name} ${AVARIS_SHADER_DIR}/${Name}.hlsl ${AVARIS_SHADER_DIR}/${Name}.h
    DEPENDS ${Source} ${ARGN} ${AVARIS_ROOT}/cmake/FlattenShader.cmake VERBATIM)
  set(AVARIS_HLSL_HEADERS ${AVARIS_HLSL_HEADERS} ${AVARIS_SHADER_DIR}/${Name}.h PARENT_SCOPE)
endfunction()
if(AVARIS_CLANG)
  foreach(Shader Primitive Post Occlusion Motion)
    avaris_hlsl(HLSL${Shader} ${AVARIS_ROOT}/src/Drivers/Video/D3D11/Shaders/${Shader}.hlsl ""
      ${AVARIS_ROOT}/src/Drivers/Video/D3D11/Shaders/TextureFilter.hlsl ${AVARIS_ROOT}/src/Drivers/Video/D3D11/Shaders/ScreenEffect.hlsl)
  endforeach()
  list(JOIN AVARIS_FSR_OPTIONS " " Options)
  foreach(Entry ${AVARIS_FSR_PASSES})
    string(REGEX REPLACE "=.*" "" Name ${Entry})
    string(REGEX REPLACE ".*=" "" Pass ${Entry})
    avaris_hlsl(HLSLFSR${Name} ${AVARIS_FSR_DIR}/src/backends/dx12/shaders/fsr3upscaler/ffx_fsr3upscaler_${Pass}_pass.hlsl
      "-DFFX_HLSL=1 -DFFX_HLSL_SM=50 ${Options} -I${AVARIS_FSR_DIR}/include/FidelityFX/gpu" ${AVARIS_FSR_PARTS})
  endforeach()
  add_custom_target(avaris_hlsl_shaders DEPENDS ${AVARIS_HLSL_HEADERS})
endif()
