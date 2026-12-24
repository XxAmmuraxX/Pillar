# Jolt Physics (3D physics engine), with Pillar's changes from patches/jolt.
#
# To update it: change the tag and the commit, then build. If a patch no longer fits, the build
# says which one. Read Docs/APIChanges.md of the new version, and run the physics tests.
set(PILLAR_JOLT_COMMIT cf16769bb0ede9c45d57d06068ff0689e9702f5c) # v5.7.0

# A function, so that Jolt's settings, which have names like USE_AVX2, stay in here.
function(pillar_add_jolt)
    # Part of the patch command, because CMake only patches again when the command changes.
    file(GLOB patches CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/patches/jolt/*.patch")
    set(fingerprint "")
    foreach(patch IN LISTS patches)
        file(SHA256 "${patch}" hash)
        string(APPEND fingerprint "${hash}")
    endforeach()
    string(SHA256 fingerprint "${fingerprint}")
    set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${patches})

    FetchContent_Declare(
      jolt
      GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
      GIT_TAG ${PILLAR_JOLT_COMMIT}
      PATCH_COMMAND "${CMAKE_COMMAND}" "-DPATCHES=${CMAKE_SOURCE_DIR}/patches/jolt" -DCOMMIT=${PILLAR_JOLT_COMMIT}
        -DFINGERPRINT=${fingerprint} -P "${CMAKE_SOURCE_DIR}/cmake/ApplyPatches.cmake"
      SOURCE_SUBDIR Build
    )

    set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF)
    set(INTERPROCEDURAL_OPTIMIZATION OFF) # Every game that links Pillar would have to use it too.
    set(GENERATE_DEBUG_SYMBOLS OFF)       # CMake adds them to debug builds.
    set(ENABLE_ALL_WARNINGS OFF)
    set(ENABLE_INSTALL OFF)
    set(ENABLE_OBJECT_STREAM OFF)
    set(CPP_RTTI_ENABLED ON)              # Pillar derives from Jolt's classes, and is built with it.
    set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF)
    set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF)
    set(PROFILER_IN_DEBUG_AND_RELEASE OFF)
    foreach(api IN ITEMS DX12 VK MTL CPU_COMPUTE)
        set(JPH_USE_${api} OFF) # Only its hair needs the graphics card.
    endforeach()
    set(CMAKE_POLICY_DEFAULT_CMP0126 NEW) # Or Jolt's own value would replace the next one.
    set(OBJECT_LAYER_BITS 32) # See JoltLayers.h.

    # SSE4.2 runs on practically every 64-bit processor. AVX2 made physics only 2 to 3% faster in
    # Physics3DSpeed, and would shut out computers that are still in use.
    foreach(instructions IN ITEMS AVX AVX2 AVX512 F16C FMADD LZCNT TZCNT)
        set(USE_${instructions} OFF)
    endforeach()

    FetchContent_MakeAvailable(jolt)
    set(jolt_SOURCE_DIR "${jolt_SOURCE_DIR}" PARENT_SCOPE)

    if(MSVC)
        # Jolt's script only does this for Visual Studio projects. With Ninja it would quietly fall
        # back to older and slower instructions.
        target_compile_definitions(Jolt PUBLIC JPH_USE_SSE4_1 JPH_USE_SSE4_2)
    endif()
endfunction()

pillar_add_jolt()
