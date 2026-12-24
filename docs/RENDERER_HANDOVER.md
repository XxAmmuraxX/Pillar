# Pillar renderer handover

**23 December 2026 · Steps 1–6 and phases 0–8 of the [3D roadmap](3D_ROADMAP.md) complete · Windows x64**

Pillar draws 2D and 3D scenes on OpenGL or Vulkan from one set of shaders. Scenes hold meshes, materials, a sun, cameras and sprites. The editor has a 3D view and imports glTF models. What was measured, what was not and what comes next is in the [roadmap](3D_ROADMAP.md).

This document covers the layer below that: devices, pipelines, command lists and frames. For using the engine, read the [API reference](API_REFERENCE.md).

> **Workspace warning.** This handover describes the working tree on `master` at base commit `2bd7fa9`. The renderer changes are uncommitted. Several essential files, including the Vulkan directory, shared renderer headers and tests, are untracked. A clone of that commit or a plain `git diff` will omit them. Review `git status --short --untracked-files=all` alongside `git diff HEAD` before transferring the work. Preserve unrelated edits in this checkout. The local SDK and build outputs under `build/` are ignored.

## Current goals

1. Keep game, editor and scene code independent of the graphics API. Choose a backend before creating the window. Changing it requires recreating the window and renderer.
2. Build 3D rendering on the shared device, pipeline, descriptor and command APIs. Keep existing 2D scenes, sprite batching, lighting, post-processing and the editor working.
3. Keep OpenGL as the default and Vulkan as an optional build feature. Use rendered pixels and Vulkan validation to catch differences between backends.

## What changed

| Step | Delivered | Start reading here |
|---|---|---|
| 1. Remove legacy OpenGL APIs | Retired the old `RenderAPI`, `RenderCommand`, `GraphicsContext` and public `VertexArray` paths. Vertex layouts and fixed rendering state belong to pipelines. Native graphics calls live in platform code. | [Pipeline](../Pillar/src/Pillar/Renderer/Pipeline.h) · [OpenGL backend](../Pillar/src/Platform/OpenGL/) |
| 2. Centralize resource creation | The renderer owns one `GraphicsDevice`. Static factories delegate buffer, texture, framebuffer, shader, pipeline, descriptor and command-list creation to the active device. | [Device interface](../Pillar/src/Pillar/Renderer/GraphicsDevice.h) · [Backend selection](../Pillar/src/Platform/GraphicsDevice.cpp) |
| 3. Separate windowing and presentation | The selected backend supplies window configuration, a swapchain and ImGui integration. The renderer owns frame acquisition, ordered submission, presentation and abort handling. | [Application loop](../Pillar/src/Pillar/Application.cpp) · [Renderer](../Pillar/src/Pillar/Renderer/Renderer.cpp) · [Swapchain](../Pillar/src/Pillar/Renderer/Swapchain.h) |
| 4. Make bindings explicit | Pipeline layouts declare what shaders read. A descriptor set supplies the actual buffers and images. Shared GLSL macros, shader reflection and draw-time checks keep those declarations consistent. | [Descriptor sets](../Pillar/src/Pillar/Renderer/DescriptorSet.h) · [Shader interface](../Pillar/src/Pillar/Renderer/ShaderSource.h) · [Command validation](../Pillar/src/Pillar/Renderer/CommandList.cpp) |
| 5. Add Vulkan | Implemented Vulkan 1.3 device selection, presentation, dynamic rendering, offscreen targets, shaderc compilation to SPIR-V, reflection, resource binding, draws and ImGui. | [Vulkan backend](../Pillar/src/Platform/Vulkan/) · [Pipeline creation](../Pillar/src/Platform/Vulkan/VulkanPipeline.cpp) · [Swapchain](../Pillar/src/Platform/Vulkan/VulkanSwapchain.cpp) |
| 6. Overlap CPU and GPU work | Added Vulkan Memory Allocator 3.3.0, batched GPU transfers, two frames in flight and delayed destruction. Dynamic vertex and uniform data get separate ranges for each frame. | [Memory and uploads](../Pillar/src/Platform/Vulkan/VulkanResources.cpp) · [Frame scheduling](../Pillar/src/Platform/Vulkan/VulkanDevice.cpp) · [Binding offsets](../Pillar/src/Platform/Vulkan/VulkanCommandList.cpp) |

## How a frame works

`Application::Run()` handles the frame loop for layers. A standalone client owns the same sequence.

1. `Renderer::BeginFrame()` opens a frame only on `Success`. A window frame acquires a swapchain image. An explicit framebuffer skips acquisition and presentation. On `Skipped`, continue polling events and try again. A minimized window can produce this result.
2. Record a render pass, bind a compatible pipeline and its resources, then draw. End each command list and call `Renderer::Submit()` in recording order. An unsubmitted list causes `EndFrame()` to abort the frame.
3. `Renderer::EndFrame()` closes the frame and presents window output. OpenGL executes commands as they are recorded. Vulkan submits queued work and can return before the GPU finishes.

### Why two frames can overlap

While the GPU draws frame 1 using slot A, the CPU prepares frame 2 using slot B. When frame 3 needs A, the CPU checks A's fence, the GPU's completion signal. Only then can it reuse A's command buffers and dynamic buffer ranges or destroy resources still needed by frame 1. The window system can return images in a different order, so presentation semaphores and depth targets follow swapchain images.

Vulkan Memory Allocator packs compatible resources into larger blocks. `Texture2D::SetData()` copies the caller's pixels into temporary CPU-accessible memory before returning. Small transfers share a 4 MiB staging page. At submission the graphics queue copies the data before drawing with it. An update after an earlier binding in the same frame uses a replacement image so the earlier draw keeps its original pixels.

`AssetRegistry::Preload` reads and decodes textures and meshes on other threads. Everything else about the renderer belongs to one thread, including creating GPU objects. Uploads share the graphics queue. Swapchain rebuilds, explicit readback, shutdown and some recovery paths can still wait for GPU completion. Calling `WaitIdle()` every frame would remove the overlap. See the [frame-by-frame example](../Pillar/docs/Rendering_System_Guide.md#how-vulkan-frames-overlap).

## Rules for new rendering code

- **Resource lifetime.** Create the window before initializing the renderer. Keep the main target alive through `EndFrame()`. Release application-owned GPU objects before `Renderer::Shutdown()`, then destroy the window. Treat `Renderer::GetDevice()` as a borrowed pointer.
- **Dynamic data.** Write every range a frame reads. Append within a frame to avoid overwriting earlier draws. Uniform offsets use `UniformBuffer::OffsetAlignment` (256 bytes). Between-frame writes can wait for prior work. [FrameVertexStream](../Pillar/src/Pillar/Renderer/FrameVertexStream.h) can grow, so fetch its buffer after uploading.
- **Binding.** Bind the pipeline inside a pass. Its attachment formats must match the target. Rebind all required sets and push constants on pipeline changes. Never sample the active output attachment. The shared layout supports four descriptor sets and up to 128 bytes of push constants.
- **Coordinates.** Use X right, Y up, reversed depth (1 is nearest, 0 is farthest), and bottom-left texture and scissor origins. The backends handle native differences. Display a framebuffer upright in ImGui with UVs `(0, 1)` to `(1, 0)`. See [CommandList.h](../Pillar/src/Pillar/Renderer/CommandList.h).
- **Shaders.** Use explicit input and output locations and the `PIL_UNIFORM_BUFFER`, `PIL_TEXTURE`, `PIL_PUSH_CONSTANTS`, `PIL_NONUNIFORM` and `PIL_VERTEX_INDEX` macros. Keep [embedded shader strings](../Pillar/src/Pillar/Renderer/EmbeddedShaders.h) and matching [SDK shader files](../Pillar/src/Pillar/Renderer/Shaders/) in sync.

## Build, run and verify

Use an x64 Visual Studio Developer PowerShell from the repository root. See the [setup instructions](../README.md#prerequisites) and [CMake presets](../CMakePresets.json). The current checkout uses `build/windows-debug` and a custom Release directory, `build/graphics-release`. The standard Release preset below uses `build/windows-release` on a fresh checkout.

OpenGL requires a 4.5 or newer context. Vulkan builds need an x64 Vulkan SDK with shaderc and SPIRV-Reflect sources. CMake fetches VMA when Vulkan is enabled. On this machine the SDK was extracted to `build/vulkan-sdk`. On another machine set `VULKAN_SDK` to the installed SDK root. Check [Vulkan device requirements](API_REFERENCE.md#vulkan-backend) before investigating a startup failure.

```powershell
# Prefer the installed SDK, with a fallback for this checkout.
if (-not $env:VULKAN_SDK) {
    $env:VULKAN_SDK = (Resolve-Path .\build\vulkan-sdk).Path
}
Remove-Item Env:PILLAR_RENDERER -ErrorAction SilentlyContinue
cmake --preset windows-debug -DPILLAR_ENABLE_VULKAN=ON "-DPILLAR_VULKAN_SDK=$env:VULKAN_SDK"
cmake --build --preset windows-debug --parallel 2

# Enable these checks when the SDK includes the Khronos validation layer.
$env:VK_LAYER_PATH = "$env:VULKAN_SDK\Bin"
$env:PILLAR_VULKAN_VALIDATION = "1"
$env:VK_LAYER_VALIDATE_SYNC = "1"
ctest --preset windows-debug -R Vulkan --output-on-failure
ctest --preset windows-debug --output-on-failure

cmake --preset windows-release -DPILLAR_ENABLE_VULKAN=ON "-DPILLAR_VULKAN_SDK=$env:VULKAN_SDK"
cmake --build --preset windows-release --parallel 2
ctest --preset windows-release --output-on-failure
```

To reuse the existing Release build here, run `cmake --build build/graphics-release --parallel 2` and `ctest --test-dir build/graphics-release --output-on-failure`. To verify an OpenGL-only build, configure with `-DPILLAR_ENABLE_VULKAN=OFF` and rebuild. CMake caches this setting.

```powershell
# Launch the default-constructed editor and sandbox on Vulkan in this shell.
$env:PILLAR_RENDERER = "vulkan"
.\bin\Debug-x64\PillarEditor\PillarEditor.exe
.\bin\Debug-x64\Sandbox\SandboxApp.exe
Remove-Item Env:PILLAR_RENDERER
```

For a client that supplies its own `WindowProps`, set `props.API = Pillar::RendererAPI::Vulkan` explicitly. Explicit window properties take precedence over the environment variable. `GraphicsDevice::IsBackendBuilt()` reports compile-time availability. Startup still requires a compatible driver.

### Last verified results

The following results came from the step 6 working tree with Vulkan enabled. The full suite includes OpenGL tests. The Intel run covered the Vulkan subset.

| Check | Result |
|---|---|
| Debug and Release builds | Engine, editor, sandbox and tests built successfully |
| Full GoogleTest runs | 765 of 765 passed in each configuration across 108 suites |
| Debug CTest discovery and execution | 765 of 765 passed |
| Vulkan integration tests | 11 of 11 passed on NVIDIA RTX 4050 Laptop GPU and Intel UHD Graphics 770 |
| Vulkan validation including synchronization | Zero warnings or errors in the checked runs |
| Runtime and SDK checks | Editor and sandbox launched and closed cleanly. Installed Debug and Release templates built, and a separate client rendered using each SDK. |

After phases 1 and 2 of the [3D roadmap](3D_ROADMAP.md) and the first parts of phases 3 and 4 (22 December 2026), all 983 tests ran in Debug and Release on the RTX 4050, and the GPU tests also ran on the UHD 770, with Vulkan synchronization validation on. 982 passed, one Vulkan-only test skipped itself on OpenGL, and there were no validation messages.

After phases 3 to 8 (23 December 2026), every test ran in Debug and in Release: the 300 tests that draw on both the RTX 4050 and the UHD 770, the other 874 once, with Vulkan synchronization validation on. All passed, except one test that skips itself on OpenGL and one more that does so on the Intel chip. There were no validation messages. An SDK installed from the Release build built the template game, which ran on both backends. The OpenGL-only build passed all of its 1,042 tests.

**Known validation messages in the editor.** When ImGui opens a window of its own on Vulkan (a floating panel, or a tooltip that leaves the main window), validation reports `VUID-VkImageMemoryBarrier-oldLayout-01197` and `VUID-vkQueueSubmit-pSignalSemaphores-00067`. Both come from the pinned Dear ImGui snapshot (`ImGui_ImplVulkan_RenderWindow` in `imgui_impl_vulkan.cpp`), not from Pillar. That code expects new window images to be prepared, and the library stopped doing so on 10 November 2026. Check this when updating ImGui.

For local evidence, see `build/windows-debug/step6-ctest.log`, `Tests/step6-unittests.xml` under each verified build directory and `build/graphics-release/Tests/step6-intel.xml`. These files are local artifacts. A fresh checkout must regenerate them.

Start with [VulkanBackendTests.cpp](../Tests/src/Renderer/VulkanBackendTests.cpp) for GPU pixel readback, frame reuse, memory reclamation, texture replacement and abort recovery. [RenderBackendTests.cpp](../Tests/src/Renderer/RenderBackendTests.cpp) covers OpenGL behavior and shared contracts. [ShaderSourceTests.cpp](../Tests/src/Renderer/ShaderSourceTests.cpp) checks portable shader declarations.

## Remaining work in recommended order

**Superseded on 22 December 2026 by the [3D roadmap](3D_ROADMAP.md), which is the current plan.** The proposals below are kept for background. All three are done, except that nobody has tried an AMD card.

These were proposed milestones, written before the team chose a 3D scene format. A performance target is still open.

### 1. Prove the shared API with a small 3D scene

- Add a perspective camera and an indexed cube with positions, normals and UVs. Start with procedural geometry so asset import can follow separately.
- Put camera data in a uniform buffer, the material texture in a descriptor set and the model matrix in push constants. Enable depth testing, depth writes and back-face culling.
- Draw two overlapping, differently textured cubes to the window and an offscreen framebuffer. Resize the viewport and move the camera. Exercise the same scene on both backends.

**Acceptance check.** Verify occlusion in either draw order, visible front faces, upright textures and correct aspect ratio after a resize. Add pixel checks at stable interior locations on both backends. Run the existing 2D suite and Vulkan validation.

### 2. Integrate 3D assets, scenes and editor tools

- Define mesh and material ownership, loading and caching around the working draw path. Choose an import format after the prototype proves the data requirements.
- Done: one 3D [`TransformComponent`](../Pillar/src/Pillar/ECS/Components/Core/TransformComponent.h) serves 2D and 3D objects. Scenes and prefabs saved by older versions still load, and Box2D changes only the flat part.
- Add camera and mesh components, scene serialization, editor viewport navigation and inspector controls. Round-trip a 3D scene and reopen an existing 2D scene before expanding into 3D lighting or shadows.

### 3. Measure performance and strengthen regression coverage

- Capture CPU frame time, GPU time, time spent waiting on fences, upload volume and peak memory during scene loads and texture churn. Step 6 verified correctness. Its performance gains remain unmeasured.
- If loading stalls come from disk or decoding, move that work to background jobs and hand completed pixels to the renderer. Evaluate a separate transfer queue only if measurements show graphics-queue contention.
- Add sustained resize, minimize/restore, repeated asset replacement and memory-pressure tests. Keep GPU readback outside the frame loop when testing overlap.
- Add a Vulkan-capable CI job with validation and retain the OpenGL-only build. The [current Windows workflow](../.github/workflows/build.yml) uses the default configuration, so a green CI build alone does not establish Vulkan coverage.
