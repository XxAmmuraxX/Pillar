# ==============================
# Pillar Editor Application
# ==============================
add_executable(PillarEditor
    src/EditorApp.cpp
    src/EditorLayer.cpp
    src/SelectionContext.cpp
    src/EditorCamera.cpp
    src/EditorGrid.cpp
    src/EditorSettings.cpp
    src/TemplateManager.cpp
    src/SpriteSheetMetadata.cpp
    src/TexturePackerImporter.cpp
    src/AsepriteImporter.cpp
    src/Panels/SceneHierarchyPanel.cpp
    src/Panels/InspectorPanel.cpp
    src/Panels/InspectorPanel3D.cpp
    src/Panels/InspectorPanelCreatures.cpp
    src/Panels/InspectorPanelMotions.cpp
    src/Panels/CreaturePanel.cpp
    src/Panels/ViewportPanel.cpp
    src/Panels/ViewportPanel3D.cpp
    src/Panels/ContentBrowserPanel.cpp
    src/Panels/ConsolePanel.cpp
    src/Panels/TemplateLibraryPanel.cpp
    src/Panels/AnimationManagerPanel.cpp
    src/Panels/AnimationEditorPanel.cpp
    src/Panels/SpriteSheetEditorPanel.cpp
    src/Panels/LayerEditorPanel.cpp
    src/Utils/AssetField.cpp
    src/Utils/ModelImport.cpp
    src/Utils/FileDialog.cpp
    src/Utils/AnimationLibraryManager.cpp
)

# Set output directory based on build configuration
set_target_properties(PillarEditor PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin/${CMAKE_BUILD_TYPE}-x64/PillarEditor
    OUTPUT_NAME "PillarEditor"
)

# Link to Pillar engine (gets all dependencies transitively)
target_link_libraries(PillarEditor PRIVATE Pillar imguizmo nlohmann_json::nlohmann_json)

# Include directories
target_include_directories(PillarEditor PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# Define static lib for Pillar
target_compile_definitions(PillarEditor PRIVATE PIL_STATIC_LIB)

# Add /FS flag for parallel compilation on Windows
if(MSVC)
    target_compile_options(PillarEditor PRIVATE /FS)
endif()

# Create assets directory for editor icons
add_custom_command(TARGET PillarEditor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:OpenAL>" "$<TARGET_FILE_DIR:PillarEditor>"
)

pillar_copy_vulkan_runtime(PillarEditor)
