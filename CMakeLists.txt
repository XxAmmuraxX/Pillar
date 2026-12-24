# Added this line for clarity about file location
# This is root cmake
cmake_minimum_required(VERSION 3.21)
project(Pillar)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Platform macro
if (WIN32)
    add_definitions(-DPIL_WINDOWS)
endif()

# Set output structure based on build configuration
# For single-config generators (Ninja), use CMAKE_BUILD_TYPE
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()
set(BINARY_OUTPUT_DIR ${CMAKE_SOURCE_DIR}/bin/${CMAKE_BUILD_TYPE}-x64)
set(LIBRARY_OUTPUT_DIR ${BINARY_OUTPUT_DIR}/Pillar)
set(EXECUTABLE_OUTPUT_DIR ${BINARY_OUTPUT_DIR}/Sandbox)

# Note: Don't set global output directories here - it breaks FetchContent dependencies
# Output directories are set per-target in subdirectories

# Check for Python and jinja2 (required by GLAD2)
find_package(Python3 COMPONENTS Interpreter REQUIRED)
if(Python3_FOUND)
    message(STATUS "Found Python: ${Python3_EXECUTABLE}")
    
    # Check if jinja2 is installed
    execute_process(
        COMMAND ${Python3_EXECUTABLE} -c "import jinja2"
        RESULT_VARIABLE JINJA2_CHECK
        OUTPUT_QUIET
        ERROR_QUIET
    )
    
    if(NOT JINJA2_CHECK EQUAL 0)
        message(FATAL_ERROR 
            "Python package 'jinja2' is required but not found!\n"
            "Please install it using:\n"
            "  ${Python3_EXECUTABLE} -m pip install jinja2\n"
            "Or on Windows:\n"
            "  python -m pip install jinja2"
        )
    else()
        message(STATUS "Found jinja2 (required for GLAD2)")
    endif()
else()
    message(FATAL_ERROR "Python 3 is required to build this project (needed for GLAD2 code generation)")
endif()

# Fetch external dependencies
include(FetchContent)

# spdlog
FetchContent_Declare(
  spdlog
  GIT_REPOSITORY https://github.com/gabime/spdlog.git
  GIT_TAG 6fa36017cfd5731d617e1a934f0e5ea9c4445b13 # v1.15.3
)

# GLFW
FetchContent_Declare(
  glfw
  GIT_REPOSITORY https://github.com/glfw/glfw.git
  GIT_TAG 7b6aead9fb88b3623e3b3725ebb42670cbe4c579 # 3.4
)

# GLAD2 - Fetch the generator
FetchContent_Declare(
  glad
  GIT_REPOSITORY https://github.com/Dav1dde/glad.git
  GIT_TAG 73db193f853e2ee079bf3ca8a64aa2eaf6459043 # v2.0.8
  SOURCE_SUBDIR cmake
)

# GLM 
FetchContent_Declare(
  glm
  GIT_REPOSITORY https://github.com/g-truc/glm.git
  GIT_TAG 0af55ccecd98d4e5a8d1fad7de25ba429d60e863 # 1.0.1
)

# stb_image (single header library for image loading)
FetchContent_Declare(
  stb
  GIT_REPOSITORY https://github.com/nothings/stb.git
  GIT_TAG 21866938dc8288aec83f31bb02e655a0d3847cd7
)

# EnTT (Entity-Component-System library)
FetchContent_Declare(
  entt
  GIT_REPOSITORY https://github.com/skypjack/entt.git
  GIT_TAG 78213075654a688e9da6bc49f7f873d25c26d12c # v3.13.2
)

# Box2D (2D physics engine)
FetchContent_Declare(
  box2d
  GIT_REPOSITORY https://github.com/erincatto/box2d.git
  GIT_TAG 411acc32eb6d4f2e96fc70ddbdf01fe5f9b16230 # v2.4.2
)

# OpenAL-Soft (cross-platform audio library)
FetchContent_Declare(
  openal
  GIT_REPOSITORY https://github.com/kcat/openal-soft.git
  GIT_TAG dc7d7054a5b4f3bec1dc23a42fd616a0847af948 # 1.24.3
)
# nlohmann/json (for scene serialization)
FetchContent_Declare(
  nlohmann_json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG 55f93686c01528224f448c19128836e7df245f72 # v3.12.0
)

# cgltf (single header library that reads glTF models)
FetchContent_Declare(
  cgltf
  GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
  GIT_TAG 360db1a95480fe102ae9c69b27c5d101167ff5ba # v1.15
)

# meshoptimizer (triangle order and detail levels for imported meshes). Pillar compiles the
# files it needs itself (see Pillar/CMakeLists.txt), so its own CMakeLists.txt is not used.
FetchContent_Declare(
  meshoptimizer
  GIT_REPOSITORY https://github.com/zeux/meshoptimizer.git
  GIT_TAG 9e1f07b159d3cb777f1c67ed31fc11fd117986f4 # v1.3
  SOURCE_SUBDIR src
)

# Configure GLFW options before making it available
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)

# Configure GLM options
set(GLM_TEST_ENABLE OFF CACHE BOOL "" FORCE)

# Configure Box2D options
set(BOX2D_BUILD_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(BOX2D_BUILD_TESTBED OFF CACHE BOOL "" FORCE)
set(BOX2D_BUILD_DOCS OFF CACHE BOOL "" FORCE)

# Configure OpenAL-Soft options
set(ALSOFT_UTILS OFF CACHE BOOL "" FORCE)
set(ALSOFT_EXAMPLES OFF CACHE BOOL "" FORCE)
set(ALSOFT_INSTALL OFF CACHE BOOL "" FORCE)
set(ALSOFT_INSTALL_CONFIG OFF CACHE BOOL "" FORCE)
set(ALSOFT_INSTALL_HRTF_DATA OFF CACHE BOOL "" FORCE)
set(ALSOFT_INSTALL_AMBDEC_PRESETS OFF CACHE BOOL "" FORCE)
set(LIBTYPE "SHARED" CACHE STRING "" FORCE)

# Configure nlohmann_json options
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)

# Dear ImGui (docking)
FetchContent_Declare(
  imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG 59cd7cafc206d694cc0564d440778af9940ab4be # docking snapshot
)

# ImGuizmo (for transform gizmos)
FetchContent_Declare(
  imguizmo
  GIT_REPOSITORY https://github.com/CedricGuillemet/ImGuizmo.git
  GIT_TAG 5b473bc30438dc128520b90b688745bca85c4a91 # pinned upstream commit
  SOURCE_SUBDIR src # Without a CMakeLists.txt, so that its own imguizmo target is not added.
)

# Make dependencies available (except glad - we'll handle it specially)
FetchContent_MakeAvailable(spdlog glfw glm stb imgui imguizmo entt box2d openal nlohmann_json cgltf meshoptimizer)

# Now make GLAD available and generate the loader
FetchContent_MakeAvailable(glad)

# Generate GLAD loader for OpenGL 4.6 Core
# with the Python checked above. GLAD would search again, and could find another one without jinja2.
set(Python_EXECUTABLE "${Python3_EXECUTABLE}")
glad_add_library(glad_gl_core_46 REPRODUCIBLE API gl:core=4.6)

# Create imgui library from sources
set(IMGUI_DIR ${imgui_SOURCE_DIR})
add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_demo.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)

target_include_directories(imgui PUBLIC
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
)

target_link_libraries(imgui PUBLIC glfw glad_gl_core_46)

# Create ImGuizmo library
set(IMGUIZMO_DIR ${imguizmo_SOURCE_DIR}/src)
if(NOT EXISTS "${IMGUIZMO_DIR}/ImGuizmo.cpp")
    set(IMGUIZMO_DIR ${imguizmo_SOURCE_DIR}) # FETCHCONTENT_SOURCE_DIR_IMGUIZMO names the folder itself.
endif()
add_library(imguizmo STATIC
    ${IMGUIZMO_DIR}/ImGuizmo.cpp
)

target_include_directories(imguizmo PUBLIC
    ${IMGUIZMO_DIR}
)

target_link_libraries(imguizmo PUBLIC imgui)

# Vulkan is opt-in. The existing OpenGL build has no SDK or loader dependency.
option(PILLAR_ENABLE_VULKAN "Build the Vulkan 1.3 backend" OFF)
if(PILLAR_ENABLE_VULKAN)
    set(PILLAR_VULKAN_SDK "$ENV{VULKAN_SDK}" CACHE PATH "Vulkan SDK with shaderc and SPIRV-Reflect")
    set(ENV{VULKAN_SDK} "${PILLAR_VULKAN_SDK}")
    find_package(Vulkan REQUIRED)
    # Only the Vulkan implementation needs the allocator's single header.
    FetchContent_Declare(vma
        GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
        GIT_TAG 1d8f600fd424278486eade7ed3e877c99f0846b1 # v3.3.0
        SOURCE_SUBDIR include
    )
    FetchContent_MakeAvailable(vma)
    find_library(PILLAR_SHADERC shaderc_shared HINTS "${PILLAR_VULKAN_SDK}/Lib" REQUIRED)
    find_file(PILLAR_SHADERC_DLL shaderc_shared.dll HINTS "${PILLAR_VULKAN_SDK}/Bin" REQUIRED)
    find_path(PILLAR_REFLECT_DIR spirv_reflect.c HINTS "${PILLAR_VULKAN_SDK}/Source/SPIRV-Reflect" REQUIRED)
    target_sources(imgui PRIVATE "${IMGUI_DIR}/backends/imgui_impl_vulkan.cpp")
    target_link_libraries(imgui PRIVATE Vulkan::Vulkan)
endif()

include(cmake/Jolt.cmake)

function(pillar_copy_vulkan_runtime target)
    if(PILLAR_ENABLE_VULKAN)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${PILLAR_SHADERC_DLL}" "$<TARGET_FILE_DIR:${target}>"
            VERBATIM)
    endif()
endfunction()

if(MINGW)
    # The usual object format can number 32,767 sections. A file full of components has more.
    add_compile_options(-Wa,-mbig-obj)
endif()

# Add subdirectories
add_subdirectory(Pillar)
add_subdirectory(Sandbox)
add_subdirectory(PillarEditor)
add_subdirectory(templates/GemRun)

# Only include tests in the build (users can disable tests for faster SDK builds)
option(PILLAR_BUILD_TESTS "Build the test suite" ON)
if(PILLAR_BUILD_TESTS)
  enable_testing()
  add_subdirectory(Tests)
endif()


# ==============================
# SDK Install & Packaging
# ==============================
option(PILLAR_ENABLE_SDK_INSTALL "Enable SDK-style install/export targets" ON)

if(PILLAR_ENABLE_SDK_INSTALL)
  include(GNUInstallDirs)
  include(CMakePackageConfigHelpers)

  # Keep this independent from project() VERSION to avoid forcing a repo-wide version policy.
  set(PILLAR_PACKAGE_VERSION "0.1.0")
  set(PILLAR_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/Pillar")

  # --- Install binaries/libraries ---
  if(TARGET Pillar)
    install(TARGETS Pillar
      ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}/$<CONFIG>"
      LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/$<CONFIG>"
      RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}/$<CONFIG>"
    )
  endif()

  # Install third-party libraries that Pillar depends on.
  # We intentionally do NOT export these CMake targets (their include dirs often point to build-machine paths).
  # Note: GoogleTest is excluded via INSTALL_GTEST=OFF in Tests/CMakeLists.txt
  set(_PILLAR_SDK_DEP_LIB_TARGETS "")
  foreach(_t IN ITEMS glfw glad_gl_core_46 imgui imguizmo box2d OpenAL spdlog)
    if(TARGET ${_t})
      list(APPEND _PILLAR_SDK_DEP_LIB_TARGETS ${_t})
    endif()
  endforeach()
  
  if(_PILLAR_SDK_DEP_LIB_TARGETS)
    install(TARGETS ${_PILLAR_SDK_DEP_LIB_TARGETS}
      ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}/$<CONFIG>"
      LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/$<CONFIG>"
      RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}/$<CONFIG>"
    )
  endif()

  # So that games made with the SDK need no Vulkan SDK.
  if(PILLAR_ENABLE_VULKAN)
    install(FILES "${Vulkan_LIBRARY}" "${PILLAR_SHADERC}" DESTINATION "${CMAKE_INSTALL_LIBDIR}")
    install(FILES "${PILLAR_SHADERC_DLL}" DESTINATION "${CMAKE_INSTALL_BINDIR}")
  endif()

  if(TARGET PillarEditor)
    install(FILES "$<TARGET_FILE:OpenAL>" DESTINATION "editor")
    if(PILLAR_ENABLE_VULKAN)
      install(FILES "${PILLAR_SHADERC_DLL}" DESTINATION "editor")
    endif()
    install(TARGETS PillarEditor
      RUNTIME DESTINATION "editor"
    )

    if(EXISTS "${CMAKE_SOURCE_DIR}/PillarEditor/assets")
      install(DIRECTORY "${CMAKE_SOURCE_DIR}/PillarEditor/assets/"
        DESTINATION "editor/assets"
      )
    endif()
  endif()

  # --- Install engine headers ---
  install(DIRECTORY "${CMAKE_SOURCE_DIR}/Pillar/src/Pillar/"
    DESTINATION "include/Pillar"
    FILES_MATCHING PATTERN "*.h"
  )
  install(FILES "${CMAKE_SOURCE_DIR}/Pillar/src/Pillar.h"
    DESTINATION "include"
  )
  
  # --- Install shader files (needed at runtime) ---
  install(DIRECTORY "${CMAKE_SOURCE_DIR}/Pillar/src/Pillar/Renderer/Shaders/"
    DESTINATION "assets/shaders"
    FILES_MATCHING 
      PATTERN "*.vert"
      PATTERN "*.frag"
      PATTERN "*.glsl"
  )

  # --- Install third-party headers required by public API ---
  # Note: these are FetchContent source dirs; they exist after FetchContent_MakeAvailable().
  if(DEFINED glm_SOURCE_DIR)
    install(DIRECTORY "${glm_SOURCE_DIR}/glm/"
      DESTINATION "include/thirdparty/glm"
    )
  endif()
  if(DEFINED entt_SOURCE_DIR)
    install(DIRECTORY "${entt_SOURCE_DIR}/src/entt/"
      DESTINATION "include/thirdparty/entt"
    )
  endif()
  if(DEFINED spdlog_SOURCE_DIR)
    install(DIRECTORY "${spdlog_SOURCE_DIR}/include/"
      DESTINATION "include/thirdparty"
    )
  endif()
  if(DEFINED nlohmann_json_SOURCE_DIR)
    install(DIRECTORY "${nlohmann_json_SOURCE_DIR}/include/nlohmann/"
      DESTINATION "include/thirdparty/nlohmann"
    )
  endif()
  if(DEFINED box2d_SOURCE_DIR)
    if(EXISTS "${box2d_SOURCE_DIR}/include/box2d")
      install(DIRECTORY "${box2d_SOURCE_DIR}/include/box2d/"
        DESTINATION "include/thirdparty/box2d"
      )
    endif()
  endif()
  
  # ImGui headers (required for OnImGuiRender() in game projects)
  if(DEFINED imgui_SOURCE_DIR)
    # Install core ImGui headers
    install(FILES
      "${imgui_SOURCE_DIR}/imgui.h"
      "${imgui_SOURCE_DIR}/imconfig.h"
      "${imgui_SOURCE_DIR}/imgui_internal.h"
      "${imgui_SOURCE_DIR}/imstb_rectpack.h"
      "${imgui_SOURCE_DIR}/imstb_textedit.h"
      "${imgui_SOURCE_DIR}/imstb_truetype.h"
      DESTINATION "include/thirdparty/imgui"
    )
    # Install backend headers (GLFW + OpenGL3)
    install(FILES
      "${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.h"
      "${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.h"
      "${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3_loader.h"
      DESTINATION "include/thirdparty/imgui/backends"
    )
  endif()
  
  # ImGuizmo headers (for transform gizmos in editor/game)
  if(DEFINED imguizmo_SOURCE_DIR)
    install(FILES
      "${IMGUIZMO_DIR}/ImGuizmo.h"
      DESTINATION "include/thirdparty/imguizmo"
    )
  endif()

  # --- Install templates/docs/license (added in later steps) ---
  if(EXISTS "${CMAKE_SOURCE_DIR}/templates")
    install(DIRECTORY "${CMAKE_SOURCE_DIR}/templates/"
      DESTINATION "templates"
    )
  endif()

  if(EXISTS "${CMAKE_SOURCE_DIR}/docs")
    install(DIRECTORY "${CMAKE_SOURCE_DIR}/docs/"
      DESTINATION "docs"
    )
  endif()

  if(EXISTS "${CMAKE_SOURCE_DIR}/LICENSE.txt")
    install(FILES "${CMAKE_SOURCE_DIR}/LICENSE.txt" DESTINATION ".")
  endif()

  # Ship unmodified upstream license texts with the SDK.
  if(PILLAR_ENABLE_VULKAN)
    install(FILES "${vma_SOURCE_DIR}/LICENSE.txt" DESTINATION "licenses/third-party/vma")
  endif()
  install(FILES "${box2d_SOURCE_DIR}/LICENSE" DESTINATION "licenses/third-party/box2d")
  install(FILES "${cgltf_SOURCE_DIR}/LICENSE" DESTINATION "licenses/third-party/cgltf")
  install(FILES "${entt_SOURCE_DIR}/LICENSE" DESTINATION "licenses/third-party/entt")
  install(FILES "${glad_SOURCE_DIR}/LICENSE" DESTINATION "licenses/third-party/glad")
  install(FILES "${glfw_SOURCE_DIR}/LICENSE.md" DESTINATION "licenses/third-party/glfw")
  install(FILES "${glm_SOURCE_DIR}/copying.txt" DESTINATION "licenses/third-party/glm")
  install(FILES "${imgui_SOURCE_DIR}/LICENSE.txt" DESTINATION "licenses/third-party/imgui")
  install(FILES "${IMGUIZMO_DIR}/../LICENSE" DESTINATION "licenses/third-party/imguizmo")
  install(FILES "${jolt_SOURCE_DIR}/LICENSE" DESTINATION "licenses/third-party/jolt")
  install(FILES "${meshoptimizer_SOURCE_DIR}/LICENSE.md" DESTINATION "licenses/third-party/meshoptimizer")
  install(FILES "${nlohmann_json_SOURCE_DIR}/LICENSE.MIT" DESTINATION "licenses/third-party/nlohmann-json")
  install(FILES "${openal_SOURCE_DIR}/COPYING" "${openal_SOURCE_DIR}/LICENSE-pffft"
    DESTINATION "licenses/third-party/openal-soft")
  install(DIRECTORY "${openal_SOURCE_DIR}/"
    DESTINATION "licenses/third-party/openal-soft/source"
    PATTERN ".git" EXCLUDE)
  install(FILES "${spdlog_SOURCE_DIR}/LICENSE" DESTINATION "licenses/third-party/spdlog")
  install(FILES "${stb_SOURCE_DIR}/LICENSE" DESTINATION "licenses/third-party/stb")
  if(DEFINED googletest_SOURCE_DIR)
    install(FILES "${googletest_SOURCE_DIR}/LICENSE" DESTINATION "licenses/third-party/googletest")
  endif()

  # --- CMake package config for find_package(Pillar CONFIG) ---
  configure_package_config_file(
    "${CMAKE_SOURCE_DIR}/cmake/PillarConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/PillarConfig.cmake"
    INSTALL_DESTINATION "${PILLAR_INSTALL_CMAKEDIR}"
  )

  write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/PillarConfigVersion.cmake"
    VERSION "${PILLAR_PACKAGE_VERSION}"
    COMPATIBILITY SameMajorVersion
  )

  install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/PillarConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/PillarConfigVersion.cmake"
    DESTINATION "${PILLAR_INSTALL_CMAKEDIR}"
  )

  # --- CPack ZIP generator (creates an SDK-style ZIP from install rules) ---
  set(CPACK_GENERATOR "ZIP")
  set(CPACK_PACKAGE_NAME "PillarSDK")  # <-- EDIT HERE to change the SDK/template name (e.g., "MyGameSDK")
  set(CPACK_PACKAGE_VENDOR "Pillar")
  set(CPACK_PACKAGE_VERSION "${PILLAR_PACKAGE_VERSION}")
  set(CPACK_PACKAGE_FILE_NAME "${CPACK_PACKAGE_NAME}-${CPACK_PACKAGE_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
  include(CPack)
endif()
