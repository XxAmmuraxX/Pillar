# ==============================
# Tests Project (Unit Tests)
# ==============================

# Fetch Google Test
include(FetchContent)
FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG 063de7e9578f82b369302001269680b4b1553359 # v1.18.0
)

# For Windows: Prevent overriding the parent project's compiler/linker settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)

# Exclude GoogleTest from installation (SDK should not include test frameworks)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(INSTALL_GMOCK OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(googletest)

# Enable testing
enable_testing()

# Create test executable
add_executable(PillarTests
    # The parts of The Brood
    src/Brood/ChildrenTests.cpp
    src/Brood/HouseTests.cpp
    src/Brood/MatriarchTests.cpp
    src/Brood/MeshPiecesTests.cpp
    src/Brood/SensesTests.cpp
    src/Brood/StandingTests.cpp
    src/Brood/XRayTests.cpp

    # ===================
    # Core Engine Tests
    # ===================
    src/Core/EventTests.cpp
    src/Core/LayerTests.cpp
    src/Core/LoggerTests.cpp
    src/Core/ApplicationTests.cpp
    src/Core/ApplicationEventTests.cpp
    src/Core/InputTests.cpp
    src/Core/WindowTests.cpp
    src/Core/AssetManagerTests.cpp
    src/Core/Math2DTests.cpp
    src/Core/RandomTests.cpp
    src/Core/TimeTests.cpp

    # ===================
    # Asset Tests
    # ===================
    src/Assets/AssetIDTests.cpp
    src/Assets/AssetMetaTests.cpp
    src/Assets/AssetRegistryTests.cpp
    src/Assets/AssetLoadingTests.cpp
    src/Assets/AssetReferenceTests.cpp
    src/Assets/CookedCacheTests.cpp
    src/Assets/ImportFolderTests.cpp
    src/Assets/MeshFileTests.cpp
    src/Assets/MeshOptimizerTests.cpp
    src/Assets/MaterialFileTests.cpp
    src/Assets/ModelAssetsTests.cpp
    src/Assets/ModelImporterTests.cpp
    src/Assets/TextureCookerTests.cpp
    src/Assets/ParallelForTests.cpp

    # ===================
    # ECS Tests
    # ===================
    src/ECS/SceneTests.cpp
    src/ECS/EntityTests.cpp
    src/ECS/ComponentTests.cpp
    src/ECS/TransformComponentExtendedTests.cpp
    src/ECS/HierarchyTests.cpp
    src/ECS/Transform3DTests.cpp
    src/ECS/ComponentRegistryTests.cpp
    src/ECS/SceneSerializerTests.cpp
    src/ECS/LightingComponentTests.cpp
    src/ECS/ObjectPoolTests.cpp
    src/ECS/SpecializedPoolsTests.cpp

    # ===================
    # Renderer Tests
    # ===================
    src/Renderer/CameraTests.cpp
    src/Renderer/Renderer2DTests.cpp
    src/Renderer/Renderer2DPerformanceTests.cpp
    src/Renderer/Lighting2DAPITests.cpp
    src/Renderer/Lighting2DGeometryTests.cpp
    src/Renderer/RenderBackendTests.cpp
    src/Renderer/ShaderSourceTests.cpp
    src/Renderer/CubeSceneTests.cpp
    src/Renderer/ScreenEffectTests.cpp
    src/Renderer/DepthTests.cpp
    src/Renderer/FrameStatsTests.cpp
    src/Renderer/VertexInputTests.cpp
    src/Renderer/SpriteTests.cpp
    src/Renderer/MeshTests.cpp
    src/Renderer/TextureFilterTests.cpp
    src/Renderer/RenderPassTests.cpp
    src/Renderer/AttachmentTests.cpp
    src/Renderer/Renderer3DTests.cpp
    src/Renderer/SceneFinishTests.cpp
    src/Renderer/BounceLightTests.cpp
    src/Renderer/CornerShadeTests.cpp
    src/Renderer/ReflectionTests.cpp
    src/Renderer/WetGroundTests.cpp
    src/Renderer/BeamTests.cpp
    src/Renderer/LampTests.cpp
    src/Renderer/SkinLightTests.cpp
    src/Renderer/PrintEffectTests.cpp
    src/Renderer/LampShadowTests.cpp
    src/Renderer/LiveShaderTests.cpp
    src/Renderer/SkyFogTests.cpp
    src/Renderer/SunShadowTests.cpp
    src/Renderer/MeshSpeed.cpp
    src/Renderer/DrawOrderTests.cpp
    src/Renderer/SceneRendererTests.cpp
    src/Renderer/PixelReadbackTests.cpp
    src/Renderer/RendererOptionsTests.cpp
    src/Renderer/PresentModeTests.cpp
    src/Renderer/VideoMemoryTests.cpp

    # ===================
    # Audio Tests
    # ===================
    src/Audio/AudioTests.cpp
    src/Audio/AudioExtendedTests.cpp

    # ===================
    # Gameplay System Tests
    # ===================
    src/Gameplay/VelocityIntegrationTests.cpp
    src/Gameplay/BulletCollisionTests.cpp
    src/Gameplay/SpatialHashGridTests.cpp
    src/Gameplay/XPCollectionTests.cpp
    src/Gameplay/ParticleSystemTests.cpp
    src/Gameplay/AnimationTests.cpp

    # ===================
    # Physics Tests
    # ===================
    src/Physics/Physics2DTests.cpp
    src/Physics/Physics3DTests.cpp
    src/Physics/TouchTests.cpp
    src/Physics/SmallStepsTests.cpp
    src/Physics/AlongsideTests.cpp
    src/Physics/JointTests.cpp
    src/Physics/PersonMuscleTests.cpp
    src/Physics/SolidShapeTests.cpp
    src/Physics/CharacterTests.cpp
    src/Physics/BrainTests.cpp
    src/Physics/BodyFixture.h
    src/Physics/CreatureFixture.h
    src/Physics/LegSolverTests.cpp
    src/Physics/CreatureTests.cpp
    src/Physics/WalkingSchoolTests.cpp
    src/Physics/WayMapTests.cpp
    src/Physics/NeckSolverTests.cpp
    src/Physics/NeckTests.cpp
    src/Physics/ArmTests.cpp
    src/Physics/SoftTests.cpp
    src/Physics/BodyMeshTests.cpp
    src/Physics/WholeBodyTests.cpp
    src/Physics/BodyLegTests.cpp
    src/Physics/ClearanceTests.cpp
    src/Physics/LimbTests.cpp
    src/Physics/SpreadTests.cpp
    src/Physics/StepTests.cpp
    src/Physics/HoldTests.cpp
    src/Physics/WeightShiftTests.cpp
    src/Physics/TwinTests.cpp
    src/Physics/BodySpeed.cpp
    src/Physics/Physics3DSpeed.cpp

    # ===================
    # Motion Tests
    # ===================
    src/Motions/BendingBar.h
    src/Motions/BoneMeshTests.cpp
    src/Motions/BoneImportTests.cpp
    src/Motions/MotionTests.cpp
    src/Motions/MotionSystemTests.cpp
    src/Motions/BentMeshTests.cpp
    src/Motions/PersonTests.cpp
    src/Motions/MotionSpeed.cpp
    
    # ===================
    # Integration Tests
    # ===================
    src/Integration/ECSIntegrationTests.cpp
    src/Integration/PerformanceTests.cpp
    src/Integration/AudioIntegrationTests.cpp
    src/LookLab/LookTests.cpp
    src/Integration/GameplayScenarioTests.cpp
    src/Integration/EndToEndSceneTests.cpp
    src/Integration/RenderingIntegrationTests.cpp
    src/Integration/AssetPipelineE2ETests.cpp
    src/Integration/GameFrameE2ETests.cpp
    src/Integration/ComponentSerializationTests.cpp
    src/Integration/PrefabSerializationTests.cpp
)

# Render the Sandbox scenes on each backend.
target_include_directories(PillarTests PRIVATE ${PROJECT_SOURCE_DIR}/Sandbox/src ${PROJECT_SOURCE_DIR}/TheBrood/src)

# Set output directory
set_target_properties(PillarTests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${BINARY_OUTPUT_DIR}/Tests
)

add_custom_command(TARGET PillarTests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:OpenAL>" "$<TARGET_FILE_DIR:PillarTests>"
    COMMENT "Copying OpenAL runtime for tests"
)

# Link libraries
target_link_libraries(PillarTests
    PRIVATE
        LabParts
        BroodParts
        Pillar
        GTest::gtest_main
        GTest::gmock
)

target_compile_definitions(PillarTests PRIVATE PILLAR_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data"
    PIL_SHADER_HEADER="${CMAKE_SOURCE_DIR}/Pillar/src/Pillar/Renderer/EmbeddedShaders.h")

# Discover tests for CTest integration
include(GoogleTest)
gtest_discover_tests(PillarTests
    DISCOVERY_MODE PRE_TEST
)

if(PILLAR_ENABLE_VULKAN)
    target_sources(PillarTests PRIVATE
        src/Renderer/VulkanBackendTests.cpp
        src/Renderer/VulkanCacheTests.cpp
    )
    target_link_libraries(PillarTests PRIVATE Vulkan::Vulkan)
    target_compile_definitions(PillarTests PRIVATE PIL_VULKAN)
endif()

pillar_copy_vulkan_runtime(PillarTests)
