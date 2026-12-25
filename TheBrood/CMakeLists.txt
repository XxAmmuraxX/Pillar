# The Brood: a demo of two kinds of creatures and of everything that moves them. See README.md.
# Everything but the program itself is a library, so that the tests can use it as well.
add_library(BroodParts STATIC
    src/Anchors.cpp
    src/Birth.cpp
    src/BroodBody.cpp
    src/BroodVoices.cpp
    src/Copycat.cpp
    src/ChapterStreet.cpp
    src/ChildBody.cpp
    src/ChildMind.cpp
    src/ChildWill.cpp
    src/Fences.cpp
    src/Film.cpp
    src/Finale.cpp
    src/Grip.cpp
    src/HouseBody.cpp
    src/HouseWays.cpp
    src/MeshPieces.cpp
    src/MotherBody.cpp
    src/MotherMind.cpp
    src/MotherWill.cpp
    src/Player.cpp
    src/Senses.cpp
    src/Stage.cpp
    src/Standing.cpp
    src/Voices.cpp
    src/XRay.cpp
)
target_link_libraries(BroodParts PUBLIC Pillar)
target_compile_definitions(BroodParts PUBLIC PIL_STATIC_LIB)
# The street, its sky and the free camera are shared with the demos.
target_include_directories(BroodParts PUBLIC src ../Sandbox/src)
if(MSVC)
    target_compile_options(BroodParts PRIVATE /bigobj)
endif()

add_executable(TheBrood src/Main.cpp)
set_target_properties(TheBrood PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${BINARY_OUTPUT_DIR}/TheBrood")
target_link_libraries(TheBrood PRIVATE BroodParts)
if(MSVC)
    target_compile_options(TheBrood PRIVATE /bigobj)
endif()
add_custom_command(TARGET TheBrood POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:OpenAL>" "$<TARGET_FILE_DIR:TheBrood>")
pillar_copy_vulkan_runtime(TheBrood)
