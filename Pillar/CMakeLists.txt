# Added this line for clarity about file location
# This is pillar cmake
# ==============================
# Pillar Engine (Static Library)
# ==============================
add_library(Pillar STATIC
    src/Pillar/Application.cpp
    src/Pillar/Time.cpp
    src/Pillar/Logger.cpp
    src/Pillar/Events/ApplicationEvent.cpp
    src/Pillar/Window.cpp
    src/Pillar/Layer.cpp
    src/Pillar/LayerStack.cpp
    src/Pillar/ImGuiLayer.cpp
    src/Pillar/Input.cpp
    src/Pillar/KeyCodes.h
    # Assets
    src/Pillar/Assets/AssetFiles.cpp
    src/Pillar/Assets/AssetID.cpp
    src/Pillar/Assets/AssetMeta.cpp
    src/Pillar/Assets/AssetRegistry.cpp
    src/Pillar/Assets/CookedCache.cpp
    src/Pillar/Assets/BlockCompression.cpp
    src/Pillar/Assets/ImportFolder.cpp
    src/Pillar/Assets/MaterialFile.cpp
    src/Pillar/Assets/MeshFile.cpp
    src/Pillar/Assets/MotionFile.cpp
    src/Pillar/Assets/MotionFile.h
    src/Pillar/Assets/MeshOptimizer.cpp
    src/Pillar/Assets/ModelAssets.cpp
    src/Pillar/Assets/ModelImporter.cpp
    src/Pillar/Assets/BackgroundLoader.cpp
    src/Pillar/Assets/JsonAssets.cpp
    src/Pillar/Assets/ParallelFor.cpp
    src/Pillar/Assets/TextureCooker.cpp
    # Utils
    src/Pillar/Utils/AssetManager.cpp
    src/Pillar/Utils/Random.cpp
    src/Pillar/Utils/Random.h
    src/Pillar/Utils/Math2D.h
    # Audio
    src/Pillar/Audio/AudioEngine.cpp
    src/Pillar/Audio/AudioBuffer.cpp
    src/Pillar/Audio/AudioSource.cpp
    src/Pillar/Audio/AudioClip.cpp
    src/Pillar/Audio/AudioListener.cpp
    src/Pillar/Audio/WavLoader.cpp
    # Platform - OpenAL
    src/Platform/OpenAL/OpenALContext.cpp
    src/Platform/OpenAL/OpenALBuffer.cpp
    src/Platform/OpenAL/OpenALSource.cpp
    # Renderer
    src/Platform/GraphicsDevice.cpp
    src/Pillar/Renderer/Renderer.cpp
    src/Pillar/Renderer/Renderer2D.cpp
    src/Pillar/Renderer/Renderer3D.cpp
    src/Pillar/Renderer/SortKeys.cpp
    src/Pillar/Renderer/ViewVolume.cpp
    src/Pillar/Renderer/Eye.cpp
    src/Pillar/Renderer/BounceLight.cpp
    src/Pillar/Renderer/CornerShadePainter.cpp
    src/Pillar/Renderer/ReflectionPainter.cpp
    src/Pillar/Renderer/BeamPainter.cpp
    src/Pillar/Renderer/TextureColors.cpp
    src/Pillar/Renderer/LightXrayPainter.cpp
    src/Pillar/Renderer/LampGrid.cpp
    src/Pillar/Renderer/SunShadows.cpp
    src/Pillar/Renderer/LampShadows.cpp
    src/Pillar/Renderer/ShadowSheet.cpp
    src/Pillar/Renderer/RayScene.cpp
    src/Pillar/Renderer/Renderer3D.h
    src/Pillar/Renderer/Shader.cpp
    src/Pillar/Renderer/ShaderSource.cpp
    src/Pillar/Renderer/FrameVertexStream.cpp
    src/Pillar/Renderer/ShaderLibrary.cpp
    src/Pillar/Renderer/LiveShaders.cpp
    src/Pillar/Renderer/LiveShaders.h
    src/Pillar/Renderer/Buffer.cpp
    src/Pillar/Renderer/Material.cpp
    src/Pillar/Renderer/Material.h
    src/Pillar/Renderer/Mesh.cpp
    src/Pillar/Renderer/Texture.cpp
    src/Pillar/Renderer/TextureAtlas.cpp
    src/Pillar/Renderer/Framebuffer.cpp
    src/Pillar/Renderer/Pipeline.cpp
    src/Pillar/Renderer/UniformBuffer.cpp
    src/Pillar/Renderer/CommandList.cpp
    src/Pillar/Renderer/FrameProfiler.cpp
    src/Pillar/Renderer/DescriptorSet.cpp
    src/Pillar/Renderer/Lighting2D.cpp
    src/Pillar/Renderer/Lighting2DGeometry.cpp
    src/Pillar/Renderer/PostProcessing.cpp
    src/Pillar/Renderer/RenderQueue.cpp
    src/Pillar/Renderer/OrthographicCamera.cpp
    src/Pillar/Renderer/OrthographicCameraController.cpp
    src/Pillar/Renderer/PerspectiveCamera.cpp
    src/Pillar/Renderer/BatchRenderer2D.cpp
    # Platform - OpenGL
    src/Platform/OpenGL/OpenGLGraphicsDevice.cpp
    src/Platform/OpenGL/OpenGLSwapchain.cpp
    src/Platform/OpenGL/OpenGLShader.cpp
    src/Platform/OpenGL/OpenGLBuffer.cpp
    src/Platform/OpenGL/OpenGLTexture.cpp
    src/Platform/OpenGL/OpenGLFramebuffer.cpp
    src/Platform/OpenGL/OpenGLPipeline.cpp
    src/Platform/OpenGL/OpenGLUniformBuffer.cpp
    src/Platform/OpenGL/OpenGLDynamicBuffer.cpp
    src/Platform/OpenGL/OpenGLState.cpp
    src/Platform/OpenGL/OpenGLCommandList.cpp
    src/Platform/OpenGL/OpenGLTimestamps.cpp
    src/Platform/OpenGL/OpenGLPixelReads.cpp
    src/Platform/OpenGL/OpenGLImGuiRenderer.cpp
    src/Platform/ImGuiBackend.cpp
    # ECS - Entity Component System
    src/Pillar/ECS/Scene.cpp
    src/Pillar/ECS/SceneManager.cpp
    src/Pillar/ECS/SceneSerializer.cpp
    src/Pillar/ECS/PrefabSerializer.cpp
    src/Pillar/ECS/ComponentRegistry.cpp
    src/Pillar/ECS/BuiltinComponentRegistrations.cpp
    src/Pillar/ECS/ObjectPool.cpp
    src/Pillar/ECS/SpecializedPools.cpp
    src/Pillar/ECS/Components/Core/TagComponent.h
    src/Pillar/ECS/Components/Core/TransformComponent.h
    src/Pillar/ECS/Components/Core/UUIDComponent.h
    src/Pillar/ECS/Components/Core/HierarchyComponent.h
    # ECS - Physics Components
    src/Pillar/ECS/Components/Physics/BodyType.h
    src/Pillar/ECS/Components/Physics/RigidbodyComponent.h
    src/Pillar/ECS/Components/Physics/ColliderComponent.h
    src/Pillar/ECS/Components/Physics/VelocityComponent.h
    src/Pillar/ECS/Components/Physics/Rigidbody3DComponent.h
    src/Pillar/ECS/Components/Physics/Collider3DComponent.h
    src/Pillar/ECS/Components/Physics/TouchComponent.h
    src/Pillar/ECS/Components/Physics/JointComponent.h
    # Trained brains
    src/Pillar/Brains/Brain.cpp
    src/Pillar/Brains/Brain.h
    src/Pillar/Brains/BrainMath.cpp
    src/Pillar/Brains/BrainMath.h
    src/Pillar/Brains/BrainMath.inl
    src/Pillar/Brains/BrainMathAvx2.cpp
    src/Pillar/Brains/BrainTrainer.cpp
    src/Pillar/Brains/BrainTrainer.h

    # Bones and motions
    src/Pillar/Motions/Motion.cpp
    src/Pillar/Motions/Motion.h
    src/Pillar/ECS/Components/Motion/AnimatorComponent.h
    src/Pillar/ECS/Components/Motion/FeetComponent.h
    src/Pillar/ECS/Components/Rendering/MeshBonesComponent.h
    src/Pillar/ECS/Systems/MotionSystem.cpp
    src/Pillar/ECS/Systems/MotionSystem.h

    # ECS - Creatures
    src/Pillar/ECS/Components/Creatures/BodyPartComponents.h
    src/Pillar/ECS/Components/Creatures/CreatureComponent.h
    src/Pillar/ECS/Components/Creatures/PersonComponent.h
    src/Pillar/Creatures/CreatureLegs.cpp
    src/Pillar/Creatures/CreatureMaker.cpp
    src/Pillar/Creatures/CreatureLegs.h
    src/Pillar/Creatures/Fingers.cpp
    src/Pillar/Creatures/Fingers.h
    src/Pillar/Creatures/Glide.h
    src/Pillar/Creatures/Grip.h
    src/Pillar/Creatures/Handover.h
    src/Pillar/Creatures/LegSolver.cpp
    src/Pillar/Creatures/LegSolver.h
    src/Pillar/Creatures/Muscles.cpp
    src/Pillar/Creatures/Muscles.h
    src/Pillar/Creatures/NeckSolver.cpp
    src/Pillar/Creatures/NeckSolver.h
    src/Pillar/Creatures/PersonBody.cpp
    src/Pillar/Creatures/PersonBody.h
    src/Pillar/Creatures/PersonMuscles.cpp
    src/Pillar/Creatures/PersonMuscles.h
    src/Pillar/Creatures/PersonSchool.cpp
    src/Pillar/Creatures/PersonSchool.h
    src/Pillar/Creatures/WalkingSchool.cpp
    src/Pillar/Ways/WayMap.cpp
    src/Pillar/Creatures/WalkingSchool.h
    src/Pillar/Creatures/WalkPlan.cpp
    src/Pillar/Creatures/WalkPlan.h
    src/Pillar/Creatures/WeightShift.cpp
    src/Pillar/Creatures/WeightShift.h
    src/Pillar/ECS/Systems/BodySystem.cpp
    src/Pillar/ECS/Systems/BodySystem.h
    src/Pillar/ECS/Systems/CreatureSystem.cpp
    src/Pillar/ECS/Systems/CreatureSystem.h
    src/Pillar/ECS/Systems/PersonSystem.cpp
    src/Pillar/ECS/Systems/PersonSystem.h
    # ECS - Gameplay Components
    src/Pillar/ECS/Components/Gameplay/BulletComponent.h
    src/Pillar/ECS/Components/Gameplay/XPGemComponent.h
    src/Pillar/ECS/Components/Gameplay/ParticleComponent.h
    src/Pillar/ECS/Components/Gameplay/ParticleAnimationCurves.h
    src/Pillar/ECS/Components/Gameplay/ParticleEmitterComponent.h
    # ECS - Audio Components
    src/Pillar/ECS/Components/Audio/AudioSourceComponent.h
    src/Pillar/ECS/Components/Audio/AudioListenerComponent.h
    # ECS - Physics
    src/Pillar/ECS/Physics/SpatialHashGrid.cpp
    src/Pillar/ECS/Physics/SolidShapes.cpp
    # ECS - Systems
    src/Pillar/ECS/Systems/System.h
    src/Pillar/ECS/BoneFinder.cpp
    src/Pillar/ECS/BoneFinder.h
    src/Pillar/ECS/SceneRenderer.cpp
    src/Pillar/ECS/SceneRenderer.h
    src/Pillar/ECS/Systems/WorldTransformSystem.cpp
    src/Pillar/ECS/Systems/WorldTransformSystem.h
    src/Pillar/ECS/Systems/VelocityIntegrationSystem.cpp
    src/Pillar/ECS/Systems/BulletCollisionSystem.cpp
    src/Pillar/ECS/Systems/XPCollectionSystem.cpp
    src/Pillar/ECS/Systems/AudioSystem.cpp
    src/Pillar/ECS/Systems/SpriteRenderSystem.cpp
    src/Pillar/ECS/Systems/SpriteRenderSystem.h
    src/Pillar/ECS/Systems/Lighting2DSystem.cpp
    src/Pillar/ECS/Systems/Lighting2DSystem.h
    src/Pillar/ECS/Systems/ParticleSystem.cpp
    src/Pillar/ECS/Systems/ParticleSystem.h
    src/Pillar/ECS/Systems/ParticleEmitterSystem.cpp
    src/Pillar/ECS/Systems/ParticleEmitterSystem.h
    # ECS - Components (Rendering)
    src/Pillar/ECS/Components/Rendering/SpriteComponent.cpp
    src/Pillar/ECS/Components/Rendering/DirectionalLightComponent.h
    src/Pillar/ECS/Components/Rendering/MeshRendererComponent.h
    src/Pillar/ECS/Components/Rendering/SpriteComponent.h
    src/Pillar/ECS/Components/Rendering/Light2DComponent.h
    src/Pillar/ECS/Components/Rendering/ShadowCaster2DComponent.h
    src/Pillar/ECS/Components/Rendering/AnimationFrame.h
    src/Pillar/ECS/Components/Rendering/AnimationClip.h
    src/Pillar/ECS/Components/Rendering/AnimationClipBuilder.h
    src/Pillar/ECS/Components/Rendering/AnimationComponent.h
    # Animation System
    src/Pillar/ECS/Systems/AnimationSystem.cpp
    src/Pillar/ECS/Systems/AnimationSystem.h
    src/Pillar/Utils/AnimationLoader.cpp
    src/Pillar/Utils/AnimationLoader.h
)

# Platform backends: only Windows is implemented. Add a branch per new platform.
if(WIN32)
    target_sources(Pillar PRIVATE
        src/Platform/Windows/WindowsWindow.cpp
        src/Platform/Windows/WindowsInput.cpp
    )
else()
    message(FATAL_ERROR "Pillar currently only provides a Windows platform backend.")
endif()

# The parts of meshoptimizer that mesh import uses. Compiled into the engine's own library, so
# the SDK has no extra library to ship or link.
target_sources(Pillar PRIVATE
    ${meshoptimizer_SOURCE_DIR}/src/allocator.cpp
    ${meshoptimizer_SOURCE_DIR}/src/indexgenerator.cpp
    ${meshoptimizer_SOURCE_DIR}/src/overdrawoptimizer.cpp
    ${meshoptimizer_SOURCE_DIR}/src/simplifier.cpp
    ${meshoptimizer_SOURCE_DIR}/src/vcacheoptimizer.cpp
    ${meshoptimizer_SOURCE_DIR}/src/vfetchoptimizer.cpp
)

# Physics. The files that use Jolt are built on their own, because Jolt wants its own compiler
# settings. They and Jolt itself then go into the engine's library, for the same reason as above.
add_library(PillarPhysics OBJECT
    src/Pillar/ECS/Systems/PhysicsSystem.cpp
    src/Platform/Jolt/JoltHull.cpp
    src/Platform/Jolt/JoltWalker.cpp
    src/Platform/Jolt/JoltJoints.cpp
    src/Platform/Jolt/JoltRuntime.cpp
    src/Platform/Jolt/JoltShapes.cpp
    src/Platform/Jolt/JoltTouches.cpp
    src/Platform/Jolt/JoltTouchLog.cpp
)
target_include_directories(PillarPhysics PRIVATE src)
target_compile_definitions(PillarPhysics PRIVATE PIL_STATIC_LIB GLM_ENABLE_EXPERIMENTAL GLM_FORCE_DEPTH_ZERO_TO_ONE $<$<CONFIG:Debug>:PIL_ENABLE_ASSERTS>)
target_link_libraries(PillarPhysics PRIVATE Jolt spdlog::spdlog glm::glm EnTT::EnTT nlohmann_json::nlohmann_json)
if(MSVC)
    target_compile_options(PillarPhysics PRIVATE /utf-8)
endif()
target_sources(Pillar PRIVATE $<TARGET_OBJECTS:PillarPhysics> $<TARGET_OBJECTS:Jolt>)

if(PILLAR_ENABLE_VULKAN)
    # Compiles the shaders of EngineShaders.h into a source file of the engine. That header is part
    # of the tool, so changing a shader rebuilds the tool and then the file.
    add_executable(PillarShaderCompiler
        tools/CompileEngineShaders.cpp
        src/Platform/Vulkan/VulkanShaderCompiler.cpp
        src/Pillar/Renderer/ShaderSource.cpp
    )
    target_include_directories(PillarShaderCompiler PRIVATE src)
    target_compile_definitions(PillarShaderCompiler PRIVATE PIL_STATIC_LIB)
    target_link_libraries(PillarShaderCompiler PRIVATE Vulkan::Headers "${PILLAR_SHADERC}")
    if(MSVC)
        target_compile_options(PillarShaderCompiler PRIVATE /utf-8)
    endif()
    pillar_copy_vulkan_runtime(PillarShaderCompiler)
    set(PILLAR_PRECOMPILED_SHADERS "${CMAKE_CURRENT_BINARY_DIR}/PrecompiledShaders.cpp")
    add_custom_command(OUTPUT "${PILLAR_PRECOMPILED_SHADERS}"
        COMMAND PillarShaderCompiler "${PILLAR_PRECOMPILED_SHADERS}"
        DEPENDS PillarShaderCompiler
        COMMENT "Compiling the engine's shaders to SPIR-V"
        VERBATIM
    )

    target_sources(Pillar PRIVATE
        "${PILLAR_PRECOMPILED_SHADERS}"
        src/Platform/Vulkan/VulkanDevice.cpp
        src/Platform/Vulkan/VulkanSwapchain.cpp
        src/Platform/Vulkan/VulkanResources.cpp
        src/Platform/Vulkan/VulkanRays.cpp
        src/Platform/Vulkan/VulkanPipeline.cpp
        src/Platform/Vulkan/VulkanPipelineCache.cpp
        src/Platform/Vulkan/VulkanShaderCompiler.cpp
        src/Platform/Vulkan/VulkanDescriptorCache.cpp
        src/Platform/Vulkan/VulkanCommandList.cpp
        src/Platform/Vulkan/VulkanImGuiRenderer.cpp
        "${PILLAR_REFLECT_DIR}/spirv_reflect.c"
    )
    set_source_files_properties(src/Platform/Vulkan/VulkanResources.cpp PROPERTIES
        INCLUDE_DIRECTORIES "${vma_SOURCE_DIR}/include")
    target_include_directories(Pillar PRIVATE "${PILLAR_REFLECT_DIR}")
    target_compile_definitions(Pillar PRIVATE PIL_VULKAN)
    target_link_libraries(Pillar PRIVATE Vulkan::Vulkan "${PILLAR_SHADERC}")
endif()

# The sums of trained brains may be added up in any order, which is what makes them quick. One of the
# two files is for newer processors, and is only used on those.
if(MSVC)
    set_source_files_properties(src/Pillar/Brains/BrainMath.cpp PROPERTIES COMPILE_OPTIONS "/fp:fast")
    set_source_files_properties(src/Pillar/Brains/BrainMathAvx2.cpp PROPERTIES COMPILE_OPTIONS "/fp:fast;/arch:AVX2")
else()
    set(PILLAR_BRAIN_OPTIONS -O3 -fno-math-errno -fno-trapping-math -fno-signed-zeros -fassociative-math)
    set_source_files_properties(src/Pillar/Brains/BrainMath.cpp PROPERTIES COMPILE_OPTIONS "${PILLAR_BRAIN_OPTIONS}")
    set_source_files_properties(src/Pillar/Brains/BrainMathAvx2.cpp PROPERTIES COMPILE_OPTIONS "${PILLAR_BRAIN_OPTIONS};-mavx2;-mfma")
endif()

# Set output directories
set_target_properties(Pillar PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY ${LIBRARY_OUTPUT_DIR}
)

# Include directories
target_include_directories(Pillar
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
        $<INSTALL_INTERFACE:include>
        $<INSTALL_INTERFACE:include/thirdparty>
    PRIVATE
        ${IMGUI_DIR}
        ${IMGUI_DIR}/backends
        ${stb_SOURCE_DIR}
        ${cgltf_SOURCE_DIR}
        ${meshoptimizer_SOURCE_DIR}/src
)

# Link libraries - all PUBLIC for static linking
target_link_libraries(Pillar 
    PUBLIC 
        spdlog::spdlog
        glfw
        glad_gl_core_46
        glm::glm
        imgui
        EnTT::EnTT
        OpenAL::OpenAL
        nlohmann_json::nlohmann_json
)

# For Windows, link additional system libraries that GLFW needs
if(WIN32)
    target_link_libraries(Pillar PUBLIC
        opengl32
    )

    # Propagate platform define to SDK consumers (required by EntryPoint.h)
    target_compile_definitions(Pillar PUBLIC PIL_WINDOWS)

    if(MSVC)
        target_compile_options(Pillar PUBLIC /utf-8)
    endif()
endif()

# No longer need PIL_EXPORT for static library
# Remove DLL export definitions
target_compile_definitions(Pillar PUBLIC PIL_STATIC_LIB)
target_compile_definitions(Pillar PUBLIC
    $<$<CONFIG:Debug>:PIL_ENABLE_ASSERTS>
    GLM_ENABLE_EXPERIMENTAL
    # Clip-space depth is [0, 1] on every backend (OpenGL uses glClipControl).
    GLM_FORCE_DEPTH_ZERO_TO_ONE
)







