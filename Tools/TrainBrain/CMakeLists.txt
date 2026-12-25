# Teaches a creature to walk, without a window. See main.cpp.
add_executable(TrainBrain main.cpp)
set_target_properties(TrainBrain PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin/${CMAKE_BUILD_TYPE}-x64/TrainBrain
)
target_link_libraries(TrainBrain PRIVATE Pillar)
target_compile_definitions(TrainBrain PRIVATE PIL_STATIC_LIB)
add_custom_command(TARGET TrainBrain POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:OpenAL>" "$<TARGET_FILE_DIR:TrainBrain>"
)
pillar_copy_vulkan_runtime(TrainBrain)
