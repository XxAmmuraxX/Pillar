cmake_minimum_required(VERSION 3.16)
project(GemRun LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(TARGET Pillar)
  # Built together with the engine, so that this example can't go stale.
  add_executable(GemRun src/main.cpp)
  target_link_libraries(GemRun PRIVATE Pillar)
  target_compile_definitions(GemRun PRIVATE PIL_STATIC_LIB)
  set_target_properties(GemRun PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${BINARY_OUTPUT_DIR}/GemRun")
  add_custom_command(TARGET GemRun POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:OpenAL>" "$<TARGET_FILE_DIR:GemRun>")
  pillar_copy_vulkan_runtime(GemRun)
  return()
endif()

# A copy of this folder, built with an installed SDK. Set PILLAR_SDK_DIR to the SDK's folder.
if(NOT MSVC)
  message(FATAL_ERROR "Pillar needs the Microsoft compiler. Start CMake from \"Developer PowerShell for VS\".")
endif()
if(NOT DEFINED PILLAR_SDK_DIR AND DEFINED ENV{PILLAR_SDK_DIR})
  set(PILLAR_SDK_DIR "$ENV{PILLAR_SDK_DIR}")
endif()
if(DEFINED PILLAR_SDK_DIR)
  list(PREPEND CMAKE_PREFIX_PATH "${PILLAR_SDK_DIR}")
endif()
find_package(Pillar CONFIG REQUIRED)

add_executable(GemRun src/main.cpp)
target_link_libraries(GemRun PRIVATE Pillar::Pillar)
pillar_copy_runtime_dependencies(GemRun)

# Put pictures, sounds and models into a folder called assets, and they travel with the game.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets")
  add_custom_command(TARGET GemRun POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:GemRun>/assets")
endif()
