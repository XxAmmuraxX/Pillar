# Turns a .glb or .gltf file into assets, without the editor. See main.cpp.
add_executable(ImportModel main.cpp)
set_target_properties(ImportModel PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin/${CMAKE_BUILD_TYPE}-x64/ImportModel
)
target_link_libraries(ImportModel PRIVATE Pillar)
target_compile_definitions(ImportModel PRIVATE PIL_STATIC_LIB)
add_custom_command(TARGET ImportModel POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:OpenAL>" "$<TARGET_FILE_DIR:ImportModel>"
)
pillar_copy_vulkan_runtime(ImportModel)
