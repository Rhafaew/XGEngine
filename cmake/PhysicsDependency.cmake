# CharacterVirtual provides sweeps, slope limits, stair stepping and mesh edge handling.
# Pinned source/hash; static CPU build with SSE2 baseline, no GPU backend or tools.
foreach(option OVERRIDE_CXX_FLAGS INTERPROCEDURAL_OPTIMIZATION GENERATE_DEBUG_SYMBOLS
    ENABLE_ALL_WARNINGS ENABLE_INSTALL ENABLE_OBJECT_STREAM DEBUG_RENDERER_IN_DEBUG_AND_RELEASE
    PROFILER_IN_DEBUG_AND_RELEASE JPH_USE_DX12 JPH_USE_VK JPH_USE_MTL JPH_USE_CPU_COMPUTE
    USE_SSE4_1 USE_SSE4_2 USE_AVX USE_AVX2 USE_AVX512 USE_LZCNT USE_TZCNT USE_F16C USE_FMADD)
    set(${option} OFF CACHE BOOL "" FORCE)
endforeach()
FetchContent_Declare(jolt SYSTEM
    URL https://codeload.github.com/jrouwe/JoltPhysics/tar.gz/refs/tags/v5.7.0
    URL_HASH SHA256=9a0a405f2375dc4bd9f72486c56e1cbc7794c6a62e42fc48fadea45dfc93dacc
    SOURCE_SUBDIR Build
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(jolt)
