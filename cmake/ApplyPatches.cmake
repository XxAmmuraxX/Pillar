# Puts Pillar's changes into a library that FetchContent has just downloaded. Run by CMake itself:
#
#   PATCH_COMMAND ${CMAKE_COMMAND} -DPATCHES=<folder> -DCOMMIT=<commit> -P ApplyPatches.cmake
#
# It starts from the library's own files each time, so a patch can be added, changed or removed.
# The build stops with the name of the patch if one no longer fits.
execute_process(COMMAND git rev-parse HEAD OUTPUT_VARIABLE head OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
if(NOT head STREQUAL COMMIT)
    message(FATAL_ERROR "The patches in ${PATCHES} are for ${COMMIT}, but ${head} was downloaded")
endif()
execute_process(COMMAND git checkout --quiet --force HEAD -- . COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND git clean --quiet --force -d COMMAND_ERROR_IS_FATAL ANY) # Files that a patch added

file(GLOB patches "${PATCHES}/*.patch")
list(SORT patches)
foreach(patch IN LISTS patches)
    get_filename_component(name "${patch}" NAME)
    execute_process(COMMAND git apply --ignore-whitespace --whitespace=nowarn "${patch}" RESULT_VARIABLE failed ERROR_VARIABLE why)
    if(failed)
        message(FATAL_ERROR "${name} no longer fits this version of the library:\n${why}")
    endif()
    message(STATUS "Applied ${name}")
endforeach()
