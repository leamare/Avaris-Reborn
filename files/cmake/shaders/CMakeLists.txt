# Only the shader headers, for the Windows build (tests/windows_d3d_runtime.py). They go to the build directory.
cmake_minimum_required(VERSION 3.26)
project(AvarisShaders LANGUAGES NONE)

get_filename_component(AVARIS_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../.. ABSOLUTE)
set(AVARIS_SHADER_DIR ${CMAKE_CURRENT_BINARY_DIR})
find_program(AVARIS_CLANG clang REQUIRED)
include(${AVARIS_ROOT}/cmake/Shaders.cmake)
add_custom_target(shaders ALL DEPENDS avaris_shaders avaris_es_shaders avaris_hlsl_shaders)
