# The Brood: a horror game made with Pillar. See README.md.
add_executable(TheBrood
    src/Main.cpp
    src/Birth.cpp
    src/BroodBody.cpp
    src/BroodVoices.cpp
    src/Copycat.cpp
    src/ChapterGame.cpp
    src/ChildBody.cpp
    src/ChildMind.cpp
    src/ChildWill.cpp
    src/Fences.cpp
    src/Film.cpp
    src/Finale.cpp
    src/HouseBody.cpp
    src/MotherBody.cpp
    src/MotherMind.cpp
    src/MotherWill.cpp
    src/Player.cpp
    src/Senses.cpp
    src/Stage.cpp
    src/Standing.cpp
    src/Voices.cpp
)
set_target_properties(TheBrood PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${BINARY_OUTPUT_DIR}/TheBrood")
target_link_libraries(TheBrood PRIVATE Pillar)
target_compile_definitions(TheBrood PRIVATE PIL_STATIC_LIB)
# The street, its sky and the free camera are shared with the demos.
target_include_directories(TheBrood PRIVATE src ../Sandbox/src)
if(MSVC)
    target_compile_options(TheBrood PRIVATE /bigobj)
endif()
add_custom_command(TARGET TheBrood POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:OpenAL>" "$<TARGET_FILE_DIR:TheBrood>")
pillar_copy_vulkan_runtime(TheBrood)
