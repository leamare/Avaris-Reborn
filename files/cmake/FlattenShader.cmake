# cmake -DCLANG= -DINPUT= -DOUTPUT= "-DOPTIONS=" -P FlattenShader.cmake: HLSL in one piece and without comments, because
# the program gives its shaders to the compiler as text.
separate_arguments(OPTIONS UNIX_COMMAND "${OPTIONS}")
execute_process(COMMAND ${CLANG} -E -P -x c -undef -Wno-everything ${OPTIONS} ${INPUT} OUTPUT_VARIABLE Text COMMAND_ERROR_IS_FATAL ANY)
# The compiler for shader model 5 takes parameters that are filled in part for an error.
foreach(Variable "AccumulationPassCommonParams params" "AccumulationPassData data")
  string(REGEX REPLACE " .*" "" Type ${Variable})
  string(REPLACE "    ${Variable};" "    ${Variable} = (${Type})0;" Text "${Text}")
endforeach()
# It also takes seconds for the sixteen copies that these make of the rest of the shader, and much less for a loop.
string(REPLACE "    float4 v0 = SpdLoadSourceImage(FfxInt32x2(i0), slice);
    float4 v1 = SpdLoadSourceImage(FfxInt32x2(i1), slice);
    float4 v2 = SpdLoadSourceImage(FfxInt32x2(i2), slice);
    float4 v3 = SpdLoadSourceImage(FfxInt32x2(i3), slice);
    return SpdReduce4(v0, v1, v2, v3);" "    FfxUInt32x2 Places[4] = {i0, i1, i2, i3};
    float4 v[4];
    [loop] for (uint i = 0; i < 4; ++i)
        v[i] = SpdLoadSourceImage(FfxInt32x2(Places[i]), slice);
    return SpdReduce4(v[0], v[1], v[2], v[3]);" Text "${Text}")
string(FIND "${Text}" "void SpdDownsampleMips_0_1_LDS(" Function)
if(NOT Function EQUAL -1)
  string(SUBSTRING "${Text}" 0 ${Function} Before)
  string(SUBSTRING "${Text}" ${Function} -1 Text)
  string(FIND "${Text}" "    FfxInt32x2 tex = " Start)
  string(FIND "${Text}" "    if (mip <= 1)" End)
  if(Start EQUAL -1 OR End LESS Start)
    message(FATAL_ERROR "${INPUT}: SpdDownsampleMips_0_1_LDS is not as expected")
  endif()
  string(SUBSTRING "${Text}" 0 ${Start} Head)
  string(SUBSTRING "${Text}" ${End} -1 Tail)
  set(Text "${Before}${Head}    [loop] for (uint Quarter = 0; Quarter < 4; ++Quarter)
    {
        const FfxInt32x2 Side = FfxInt32x2(Quarter & 1, Quarter >> 1);
        v[Quarter] = SpdReduceLoadSourceImage(FfxInt32x2(workGroupID.xy * 64) + FfxInt32x2(x * 2, y * 2) + Side * 32, slice);
        SpdStore(FfxInt32x2(workGroupID.xy * 32) + FfxInt32x2(x, y) + Side * 16, v[Quarter], 0, slice);
    }
${Tail}")
endif()
file(WRITE ${OUTPUT} "${Text}")
