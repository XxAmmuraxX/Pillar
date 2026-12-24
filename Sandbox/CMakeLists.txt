# Added this line for clarity about file location
# This is sandbox cmake
# ==============================
# Sandbox Application (Executable)
# ==============================
add_executable(Sandbox src/Source.cpp)

# Set output directory
set_target_properties(Sandbox PROPERTIES
    PROJECT_LABEL "SandboxApp"  # This sets the VS project name
    OUTPUT_NAME "SandboxApp"    # This sets the executable name
    RUNTIME_OUTPUT_DIRECTORY ${EXECUTABLE_OUTPUT_DIR}
)

# Create assets directory structure in the Sandbox source folder (for development)
add_custom_command(TARGET Sandbox POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets/textures
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:OpenAL>" "$<TARGET_FILE_DIR:Sandbox>"
    COMMENT "Creating Sandbox/assets directory structure"
)

# Link libraries - static linking, no DLL copy needed
target_link_libraries(Sandbox PRIVATE Pillar)

target_compile_definitions(Sandbox PRIVATE PIL_STATIC_LIB)
if(MSVC)
    target_compile_options(Sandbox PRIVATE /bigobj) # All demos are one file, with more sections than the usual format can number.
endif()

pillar_copy_vulkan_runtime(Sandbox)
