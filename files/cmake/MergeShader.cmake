# cmake -DINPUT= -DOUTPUT= -P MergeShader.cmake: replaces each line //!include "File" by that file from
# src/Drivers/Video/Common/Shaders. GLSL ES has no #include and both renderers share these parts.
file(READ ${INPUT} Text)
foreach(Part TextureFilter Upscale Occlusion OcclusionBlur ScreenEffect)
  file(READ ${CMAKE_CURRENT_LIST_DIR}/../src/Drivers/Video/Common/Shaders/${Part}.glsl PartText)
  string(REPLACE "//!include \"${Part}.glsl\"\n" "${PartText}" Text "${Text}")
endforeach()
file(WRITE ${OUTPUT} "${Text}")
