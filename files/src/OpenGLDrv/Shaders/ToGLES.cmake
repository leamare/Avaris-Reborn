# Translates the Vulkan renderer's GLSL to GLSL ES 3.00 and writes it as a C++ string, so both
# renderers use one copy of the material formulas.
# cmake -DINPUT=file -DOUTPUT=header -DNAME=symbol -P ToGLES.cmake
file(READ "${INPUT}" Source)
string(REPLACE "#version 450\n" "" Source "${Source}")

# Push constants become plain uniforms.
set(Samplers Texture Texture2 MaskTexture LightmapTexture SpecularTexture SelfIlluminationTexture SpecularMaskTexture OpacityTexture ReflectionCubeTexture)
if(NAME STREQUAL "PrimitiveFragES")
  string(REGEX REPLACE "layout\\(push_constant\\) uniform Material\n{[^}]*};\n" "" Source "${Source}")
  set(Constants "uniform vec4 MaterialConstants[8];\nuniform uint FogColorBits;\nuniform float LodBias[9];\n")
  set(Index 0)
  foreach(Constant Tint Options Options2 Options3 Options4 Options5 Options6 Options7)
    string(APPEND Constants "#define ${Constant} MaterialConstants[${Index}]\n")
    math(EXPR Index "${Index} + 1")
  endforeach()
  # A color's bits may be a NaN, which need not survive a float uniform.
  string(REPLACE "floatBitsToUint(Options2.y)" "FogColorBits" Source "${Source}")
  # ES samplers have no LOD bias; it goes into the texture calls.
  set(Index 0)
  foreach(Sampler ${Samplers})
    if(Sampler STREQUAL "ReflectionCubeTexture")
      set(Type samplerCube)
      set(Coordinate vec3)
    else()
      set(Type sampler2D)
      set(Coordinate vec2)
    endif()
    string(REPLACE "texture(${Sampler}," "Sample_${Sampler}(" Source "${Source}")
    string(APPEND Constants "uniform ${Type} ${Sampler};\nvec4 Sample_${Sampler}(${Coordinate} UV) { return texture(${Sampler}, UV, LodBias[${Index}]); }\n")
    math(EXPR Index "${Index} + 1")
  endforeach()
  string(REGEX REPLACE "layout\\(set = 0, binding = [0-9]+\\) uniform sampler[2DCube]+ [A-Za-z0-9]+;\n" "" Source "${Source}")
  # ES matches varyings by name.
  string(REGEX REPLACE "layout\\(location = [0-9]+\\) in float FogDepth;" "in float FogDepthOut;\n#define FogDepth FogDepthOut" Source "${Source}")
  set(Source "${Constants}${Source}")
endif()
string(REGEX REPLACE "layout\\(push_constant\\) uniform Parameters\n{([^}]*)} Params;" "uniform struct FParameters\n{\\1} Params;" Source "${Source}")
string(REGEX REPLACE "layout\\((set = 0, )?binding = [0-9]+\\) " "" Source "${Source}")

if(INPUT MATCHES "\\.vert$")
  string(REGEX REPLACE "layout\\(location = [0-9]+\\) out " "out " Source "${Source}")
  string(REPLACE "gl_VertexIndex" "gl_VertexID" Source "${Source}")
  # Vertex colors are BGRA in memory. Clip space depth runs from -w to w. Y stays flipped like in
  # Vulkan, so every framebuffer keeps the top row first until Present.
  string(REPLACE "VertexColor = Color;" "VertexColor = Color.bgra;" Source "${Source}")
  string(REGEX REPLACE "\n}[ \n]*$" "\n    gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;\n}\n" Source "${Source}")
else()
  string(REGEX REPLACE "layout\\(location = [0-9]+\\) in " "in " Source "${Source}")
endif()
set(Source "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp samplerCube;\n${Source}")
file(WRITE "${OUTPUT}.glsl" "${Source}")
file(WRITE "${OUTPUT}" "static const char ${NAME}[] = R\"GLSL(${Source})GLSL\";\n")
