# The look lab: places for judging and adjusting the light of the engine. See README.md.
# Everything but the program itself is a library, so that the tests can use it as well. The creatures come from The Brood.
add_library(LabParts STATIC
    src/Lab.cpp
    src/LiveWork.cpp
    src/Look.cpp
    src/Panel.cpp
    src/Pictures.cpp
    src/Place.cpp
    src/Things.cpp
    src/Visitor.cpp
)
target_link_libraries(LabParts PUBLIC BroodParts)
target_include_directories(LabParts PUBLIC src PRIVATE ${stb_SOURCE_DIR})
# It works on the files of this project, wherever the program itself is.
target_compile_definitions(LabParts PUBLIC
    LOOKLAB_FOLDER="${CMAKE_CURRENT_SOURCE_DIR}"
    PIL_SHADER_HEADER="${CMAKE_SOURCE_DIR}/Pillar/src/Pillar/Renderer/EmbeddedShaders.h")
if(MSVC)
    target_compile_options(LabParts PRIVATE /bigobj)
endif()

add_executable(LookLab src/Main.cpp)
set_target_properties(LookLab PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${BINARY_OUTPUT_DIR}/LookLab")
target_link_libraries(LookLab PRIVATE LabParts)
if(MSVC)
    target_compile_options(LookLab PRIVATE /bigobj)
endif()
add_custom_command(TARGET LookLab POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:OpenAL>" "$<TARGET_FILE_DIR:LookLab>")
pillar_copy_vulkan_runtime(LookLab)
