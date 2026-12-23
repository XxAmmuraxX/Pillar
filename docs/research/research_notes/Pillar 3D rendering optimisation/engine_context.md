# Engine and machine facts (read from code and vulkaninfo, 22 December 2026)

These are first-hand facts about the engine. They are not web research.

## Engine
- C++ engine for Windows. OpenGL 4.5 is the default backend; Vulkan 1.3 is opt-in. One GLSL source per shader for both backends.
- Small team, student-scale project. Existing 2D renderer, 2D lighting, post-processing, editor. 3D is planned, not built, except for a textured cube prototype.
- Planned (docs/3D_ROADMAP.md): one 3D transform (vec3, quaternion, vec3), full parenting, asset registry with IDs, meshes and materials, sorted draws, glTF import, object-ID picking, measurement phase, then instancing. EnTT for entities.
- Shared API: GraphicsDevice, Pipeline, CommandList, DescriptorSet. `DrawIndexed(indexCount, firstIndex, vertexOffset)` only. No instancing, indirect draws, compute, storage buffers or pixel readback in the shared API.
- Vertex attribute types: 32-bit float/int only (Float..Float4, Int..Int4, Mat3/4, Bool). No packed or normalized 8/16-bit types. Buffer elements have a Normalized flag.
- Push constants up to 128 bytes. Up to 4 descriptor sets. Uniform offset alignment 256.
- Render formats: RGBA8, RGBA16F, Depth24Stencil8 only. Depth is standard [0,1] on both backends (OpenGL uses glClipControl ZERO_TO_ONE). Not reversed-Z.
- Textures: RGBA8 only, 1 mip level, min linear, mag nearest, loaded with stb_image on the main thread. No compression.
- Vulkan: one graphics+present queue; two frames in flight; dynamic rendering; Vulkan Memory Allocator 3.3.0; staging pages of 4 MiB; `vkCreate*Pipelines` with no pipeline cache; shaders compiled from GLSL at startup with shaderc and no optimisation level set; a new native descriptor set is allocated and written for every bind. Features enabled at device creation: dynamicRendering, shaderSampledImageArrayNonUniformIndexing, shaderSampledImageArrayDynamicIndexing only.
- OpenGL: direct state access, one VAO per pipeline, glNamedBufferSubData for dynamic data (no persistent mapping), many glGet* calls to save and restore state around every command list.
- Single-threaded apart from library internals. No frustum culling.
- Sprites: 4 vertices x 40 bytes (vec3 position 12, vec4 float colour 16, vec2 UV 8, float texture slot 4), corners computed on the CPU, one ordered batch, up to 32 texture slots in one draw. Cube prototype vertex: 32 bytes (vec3 position, vec3 normal, vec2 UV).
- No frame timings have been taken yet.

## Development machine
- CPU: Intel Core i5-12450HX, 8 cores / 12 threads.
- GPU 1: NVIDIA GeForce RTX 4050 Laptop, 6 GB. Whole VRAM is host-visible (Resizable BAR on). Has: mesh shaders, descriptor buffer, descriptor heap, device generated commands (EXT), shader object, graphics pipeline library, pipeline binary, fragment shading rate, ray query, ray tracing pipeline, host image copy, memory budget, push descriptor, maintenance5/6, cooperative vector (NV), cooperative matrix, barycentrics, opacity micromap, present wait, low latency 2, 64-bit image atomics, unified image layouts, cluster acceleration structure (NV). Lacks AMDX_shader_enqueue (work graphs).
- GPU 2: Intel UHD Graphics 770 (integrated, shared memory). Has: graphics pipeline library, fragment shading rate, host image copy, memory budget, push descriptor, maintenance5/6, dynamic rendering local read. Lacks: mesh shaders, descriptor buffer/heap, device generated commands, shader object, any ray tracing, cooperative vector/matrix, 64-bit image atomics.
- Both have: multiDrawIndirect, drawIndirectCount, bufferDeviceAddress, runtimeDescriptorArray, descriptorIndexing, samplerFilterMinmax, shaderFloat16, 8/16-bit storage buffers, shaderDrawParameters, synchronization2, timelineSemaphore, BC texture compression, 256-byte push constants, timestamps.
- Both also have drawIndirectFirstInstance, maxDrawIndirectCount 4294967295, scalarBlockLayout, shaderInt64, hostQueryReset, maintenance4 and subgroupSizeControl (vulkaninfo). Not enabled by the engine yet.
- CONFIRMED from saved run logs (22 December 2026): on this laptop the OpenGL backend runs on the Intel UHD 770 and the Vulkan backend runs on the RTX 4050. The engine exports neither NvOptimusEnablement nor AmdPowerXpressRequestHighPerformance. Any OpenGL vs Vulkan timing here compares two different GPUs unless this is fixed first.
- CONFIRMED from code: VulkanDevice.cpp skips any GPU whose driver lacks VK_FORMAT_D24_UNORM_S8_UINT as a depth-stencil attachment. Together with verification.md claim 15 (2 of 387 listed AMD Windows devices support it, neither through AMD's own driver) this means the Vulkan backend should reject AMD GPUs on Windows with "No compatible Vulkan 1.3 graphics and presentation device". Not tested on an AMD machine.
- CONFIRMED from code: new native descriptor set allocated and written per bind (VulkanCommandList.cpp ApplyDescriptors); VK_NULL_HANDLE pipeline cache (VulkanPipeline.cpp:336); ALL_COMMANDS to ALL_COMMANDS barriers one image at a time (VulkanResources.cpp Transition); acquire waits at ALL_COMMANDS (VulkanDevice.cpp:348); depth and stencil always stored; Scene::FindEntityByUUID is a linear scan.
- Machine note: 110 of 171 processes on the dev laptop were limited to logical processors 0-2 of 12 (affinity 0x7) when checked on 22 December 2026, cause unknown. Any CPU timing or thread-scaling test must check this first.
