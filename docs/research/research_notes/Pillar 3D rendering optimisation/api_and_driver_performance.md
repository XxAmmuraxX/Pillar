# Low-level graphics API performance: Vulkan 1.3/1.4 and OpenGL 4.5

Research date: 22 December 2026.

How to read the evidence labels used below:

- **[local]** = read first-hand on the development laptop on 22 Dec 2026: `vulkaninfo` (Intel UHD 770 driver 101.7088, NVIDIA RTX 4050 Laptop driver 617.71), a small WGL extension query, or the engine source. Not web research.
- **[vendor]** = advice from a GPU vendor or Khronos. Often correct, rarely measured in public.
- **[measured]** = a published number with some description of the test. Hardware and date are given. Most public numbers are old, mobile, or synthetic.
- **[excerpt]** = seen only as a search-result excerpt; the page itself was not opened or refused access. Treat as weaker.

Nothing here was benchmarked in this engine. No frame timings exist yet, so every "gain" is from someone else's hardware.

---

## Which current engine behaviours are known anti-patterns, and what replaces them?

### Takeaway
Six behaviours match patterns that published guidance warns against: a new descriptor set per bind, no pipeline cache, `ALL_COMMANDS` to `ALL_COMMANDS` barriers issued one at a time, always storing depth, `glNamedBufferSubData` per push-constant update, and `glGet*` state capture. The first four are Vulkan, and all but the first are cheap to fix. The biggest OpenGL cost is the per-draw buffer update plus state queries.

### Cited Findings

**Summary table** (code facts are [local]; sources for the advice are cited in the sections below)

| # | Current behaviour | Where | Known anti-pattern? | Replacement |
|---|---|---|---|---|
| 1 | Allocate and write a new `VkDescriptorSet` on every `BindDescriptorSet`, with three heap-allocated `std::vector`s each time | `VulkanCommandList.cpp` `ApplyDescriptors`, `VulkanDevice.cpp` `AllocateSet` | Yes. Khronos: do not allocate sets on performance-critical paths, do not rewrite identical data | Short term: cache sets by contents. Target: one global texture array set bound once, plus indices or buffer addresses in push constants |
| 2 | `vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, ...)` | `VulkanPipeline.cpp:336` | Yes. NVIDIA, AMD, Khronos all say use a pipeline cache | One `VkPipelineCache`, saved to disk, created off the render path |
| 3 | GLSL compiled with shaderc at startup, no optimisation level | `VulkanPipeline.cpp:38-43` | Not a GPU-cost anti-pattern as far as evidence shows; it is a start-up cost and a shipping dependency | Compile to SPIR-V in the build (CMake) |
| 4 | Every image barrier uses `ALL_COMMANDS` to `ALL_COMMANDS` with `MEMORY_READ or MEMORY_WRITE`, one `vkCmdPipelineBarrier` call per image; each pass issues 2 at begin (colour, depth) and 1 at end | `VulkanResources.cpp:35-47`, `VulkanCommandList.cpp` `BeginPass`/`EndPass` | Yes. Khronos names `ALL_COMMANDS` to `ALL_COMMANDS` as a pairing to avoid; NVIDIA, AMD and Intel say batch | `vkCmdPipelineBarrier2` with one array per pass boundary and narrow stage masks |
| 5 | Acquire semaphore waits at `ALL_COMMANDS` | `VulkanDevice.cpp:348` | Same family of problem: blocks vertex work that does not touch the swapchain image | Wait at `COLOR_ATTACHMENT_OUTPUT` |
| 6 | When a colour target will be cleared, the old layout is still given as `SHADER_READ_ONLY_OPTIMAL` | `VulkanCommandList.cpp` `BeginPass` | Yes. NVIDIA: use `UNDEFINED` when contents are not needed | `oldLayout = UNDEFINED` if `loadOp` is `CLEAR` or `DONT_CARE` |
| 7 | Depth and stencil `storeOp` is always `STORE`, including the window depth buffer nobody reads | `VulkanCommandList.cpp:68` | Yes on tile-based GPUs; on desktop mainly a bandwidth/compression hint | `DONT_CARE` unless a later pass samples it |
| 8 | One depth image per swapchain image (3 at present) | `VulkanSwapchain.cpp` | Memory waste rather than a driver anti-pattern | One shared depth image with a barrier |
| 9 | Upload command buffer allocated and freed each time | `VulkanDevice.cpp` `UploadCommands`/`FinishUploads` | Yes. Khronos sample measured allocate/free as the slowest strategy | Pool per frame, reset the pool |
| 10 | Each static buffer upload issues its own barrier | `VulkanResources.cpp:131` | Yes, unbatched barriers | Collect copies, then one global memory barrier |
| 11 | OpenGL push constants: `glNamedBufferSubData` into the **same** small buffer, then draw, repeated | `OpenGLCommandList.cpp` `ApplyPushConstants` | Yes. This is the "ubosub" pattern NVIDIA rates below range binds | Write all per-draw blocks to a persistently mapped ring, then `glBindBufferRange` per draw, or a per-draw index with multi-draw |
| 12 | 26 `glGet*` calls in `CaptureState`, plus more per texture unit and uniform slot, around every command list | `OpenGLCommandList.cpp:230-290` | Yes in principle (each query needs an answer from the driver thread) | Track state in the engine; restore only around third-party GL code |
| 13 | No `glFenceSync` anywhere; dynamic GL buffers use `GL_DYNAMIC_STORAGE_BIT` without mapping | `OpenGLBuffer.cpp:20` | Leaves all hazard handling to the driver | `GL_MAP_PERSISTENT_BIT`, 3 regions, one fence per region |
| 14 | 32-bit indices only | `VulkanCommandList.cpp` `BindIndexBuffer`, `OpenGLCommandList.cpp` | Outside this topic; noted because it is a cheap memory win | 16-bit where a mesh fits |

**Things the engine already does correctly** [local]
- Command pools are reset per frame instead of resetting individual buffers (`VulkanDevice.cpp` `BeginFrame`). This is the fastest option in the Khronos measurement — [Khronos command buffer sample](https://docs.vulkan.org/samples/latest/samples/performance/command_buffer_usage/README.html)
- One batched `vkQueueSubmit` per frame, VMA suballocation, optimal tiling, dynamic rendering, `loadOp = CLEAR` for clears, `FIFO` default, 3 swapchain images, no `MUTABLE_FORMAT` and no `STORAGE` usage on render targets.
- Vulkan dynamic buffers are persistently mapped with one region per frame. With the flags in use (`VMA_MEMORY_USAGE_AUTO` + `HOST_ACCESS_SEQUENTIAL_WRITE` + `MAPPED`) the VMA 3.3 source adds a *preference* for `DEVICE_LOCAL` when the buffer has GPU usage. On the RTX 4050 there is a memory type that is `DEVICE_LOCAL | HOST_VISIBLE | HOST_COHERENT` on the 5.78 GiB VRAM heap, so dynamic vertex and uniform data should already be written straight to video memory. Staging pages (transfer-only usage) go to system memory, which is also right.

**A trap specific to this laptop** [local]
- A plain WGL context created by a process with no hints runs on the **Intel UHD 770**, not the RTX 4050. The engine source contains no `NvOptimusEnablement` export, while the Vulkan backend scores discrete GPUs higher. Unless Windows or the NVIDIA control panel overrides it, an "OpenGL versus Vulkan" timing on this machine compares two different GPUs.
- NVIDIA's documented fix is an exported `DWORD NvOptimusEnablement = 1` — [NVIDIA Optimus docs](https://docs.nvidia.com/gameworks/content/technologies/desktop/optimus.htm) [excerpt]. Developers report it does not always work, and that it must be exported from the right module — [NVIDIA forum](https://forums.developer.nvidia.com/t/nvoptimusenablement-is-not-working-in-our-opengl-application/41299) [excerpt]. Check by logging `GL_RENDERER`, which the engine already prints.

### Inferences
- Suggested order by benefit per hour of work: (a) log and force the GPU so measurements mean something, (b) pipeline cache, (c) barrier batching and masks with `storeOp` and `UNDEFINED` fixes, (d) build-time SPIR-V, (e) OpenGL state shadowing and ring buffer, (f) global texture array and index-based binding. Item (f) should be designed *before* the 3D mesh/material API is frozen, because it changes what a "material" is.
- At today's 2D workload (one ordered batch, few draws) none of these will show up strongly. They matter when draw count rises with 3D.
- Confidence is high on what vendors advise and on what the two local GPUs support. It is low on how many milliseconds any one change will save here: most public before/after numbers in this file come from 2018-2019 phones or from old NVIDIA CAD stress tests with very few triangles per draw.
- Before any of this work, add GPU timestamps and a CPU timer around command recording. A timestamp tick is 52.08 ns on the UHD 770 and 1 ns on the RTX 4050 [local]. A synthetic scene of 1,000, 10,000 and 50,000 cubes with 1 and 64 materials would replace nearly every borrowed number here with a real one.

### Gaps
- No profile of the engine exists, so the relative weight of each item here is unknown.
- I did not check whether per-app GPU preferences are set for the engine executables on this machine.
- No source covers Intel UHD-class graphics on Windows with current drivers for binding, barriers or uploads.
- The AMD and Intel guides both date from March 2023 and do not cover the 2025-2026 extensions.

---

## Resource binding: what is recommended in 2026, and what works on both NVIDIA and Intel integrated?

### Takeaway
Khronos is replacing descriptor sets with `VK_EXT_descriptor_heap`, but Intel's Windows driver does not have it, so it cannot be the engine's only path. What works on both GPUs today is core Vulkan: one big texture array (descriptor indexing) bound once, and buffers reached by buffer device address or by index, passed in a few push-constant bytes. Shaders written that way port to heaps later with little change.

### Cited Findings

**Direction of travel**
- `VK_EXT_descriptor_heap` "fully replaces" the descriptor set subsystem and does not interact with set layouts, push descriptors or descriptor buffers. Published 5 Feb 2026 by the Vulkan strategy officer. The EXT will not change, so shipping it is safe — [Khronos blog, Feb 2026](https://www.khronos.org/blog/simplifying-vulkan-one-subsystem-at-a-time)
- The earlier `VK_EXT_descriptor_buffer` had limited industry backing and cross-vendor portability problems — [Khronos blog, Feb 2026](https://www.khronos.org/blog/simplifying-vulkan-one-subsystem-at-a-time). The Vulkan working group chair's slides say "Descriptor buffers are deprecated" — [Potter, Vulkanised, Feb 2026](https://vulkan.org/user/pages/09.events/vulkanised-2026/1430-RalphPotter-Vulkanised2026SoU.pptx.pdf)
- A KHR version was "targeting end of 2026, including Android". The next core version aims to include heaps and shader objects, and "there will be no Vulkan 1.5 this year". These were stated as goals, not commitments — [Khronos SIGGRAPH BOF slides, July 2026](https://www.khronos.org/developers/linkto/state-of-vulkan-updates-tools-and-developer-resources-SIGG26-slides)
- As of driver 617.71 the RTX 4050 lists `VK_EXT_descriptor_heap` but no KHR version [local].

**Who supports descriptor heaps**
- Khronos course, SIGGRAPH, July 2026: NVIDIA Windows full support, AMD Windows full support, **Intel Windows "future support planned"**, Mesa 26.2 on AMD and Intel (Linux). The course recommends the new feature set for non-commercial projects and says commercial projects should check their target hardware — [How to write a Vulkan application in 2026](https://docs.vulkan.org/tutorial/latest/_attachments/How_to_write_a_Vulkan_application_in_2026.pdf)
- The UHD 770 on Windows driver 101.7088 has neither heap nor descriptor buffer [local]. On Linux, Intel's Mesa driver enabled heaps by default for 26.2 — [Phoronix, June 2026](https://phoronix.com/news/Intel-ANV-Descriptor-Heaps-On) [excerpt]
- Maturity warning: VKD3D-Proton merged heap support in May 2026 but kept it behind a config flag because of NVIDIA driver bugs — [Phoronix, May 2026](https://phoronix.com/news/vkd3d-proton-descriptor-heaps) [excerpt]. A device-lost bug on driver 610 was reported — [NVIDIA forum, 2026](https://forums.developer.nvidia.com/t/vkd3d-proton-descriptor-heap-path-causes-vk-error-device-lost-on-driver-610-in-the-first-descendant/374747) [excerpt]

**The options compared**

| Method | What it is | RTX 4050 | UHD 770 (Windows) | Verdict for this engine |
|---|---|---|---|---|
| Fresh set per draw | Current behaviour | yes | yes | Replace |
| Cached sets | Hash the bindings, reuse the set | yes | yes | Good stop-gap |
| Dynamic uniform offsets | One set, change an offset | yes | yes | Good for per-draw uniforms if staying with sets |
| Push descriptors | Write descriptors into the command buffer, no pool or set; core in 1.4 | yes, max 32 | yes, max 32 | Simple, good for post-processing passes with few draws |
| Descriptor indexing ("bindless") | One large array, index in shader; core in 1.2 | yes, 1,048,576 update-after-bind sampled images | yes, same limit | **Main path for textures** |
| Buffer device address (BDA) | 64-bit pointers to buffers; core in 1.2 | yes | yes | **Main path for buffers** |
| Descriptor buffer | Descriptors as bytes, still with layouts | yes | no | Skip, superseded |
| Descriptor heap | Descriptors as bytes, no layouts or pools | yes | no | Optional later backend |

(Support columns and limits are [local].)

**Measured cost of per-draw sets**
- Khronos sample, 2019 high-end phone, draw-heavy scene: allocating and updating sets each frame 44 ms per frame, caching sets 27 ms, a 38% cut. One large uniform buffer per frame with dynamic offsets gives a similar gain. The page says `vkUpdateDescriptorSets` can rival draw-call time in the worst case — [Khronos descriptor sample](https://docs.vulkan.org/samples/latest/samples/performance/descriptor_management/README.html) [measured, mobile]
- The Forge, Android: caching bind calls saved about 1.1 ms CPU and halved time in `vkCmdBindDescriptorSets` — [Android developers case study](https://developer.android.com/android-performance-analyzer/case-study/the-forge) [excerpt, mobile]
- NVIDIA CAD sample, five ways to feed per-draw uniforms (Quadro M6000 era, about 44,000 draws). Best on both CPU and GPU: a few sets with **dynamic offsets**. One pre-made static set per object was slower because of CPU cache misses. Pushing raw matrices as push constants was slower on CPU and GPU with tiny draws. Pushing only an index was "very fast" on CPU with a small GPU indirection cost — [nvpro uniform notes](https://raw.githubusercontent.com/nvpro-samples/gl_vk_threaded_cadscene/master/doc/vulkan_uniforms.md) [vendor, old, no numbers in this file]
- Newer NVIDIA sample (RTX 6000 Ada, Ryzen 9 7950X): with state-sorted draws, passing GPU pointers by push constant (`pushaddress`) was the fastest binding method for most renderers. For extremely small unsorted draws, an index in an instanced vertex attribute was fastest — [vk_device_generated_cmds](https://raw.githubusercontent.com/nvpro-samples/vk_device_generated_cmds/master/README.md) [measured, vendor]

**Vendor advice**
- NVIDIA, Oct 2023: prefer a bindless design; upload textures and per-draw/per-frame constants up front and reach them through arrays; push constants are the fastest option for per-draw constants; keep bindings packed; give `buffer_reference_align` so the GPU can use wider loads; stay under 1M descriptors and 2K samplers. On Pascal prefer uniform buffers to storage buffers for constants; from Volta on they perform the same — [NVIDIA descriptors post](https://developer.nvidia.com/blog/advanced-api-performance-descriptors)
- AMD, March 2023: keep push constants plus set pointers under about 13 dwords (52 bytes) or they spill to memory. A set costs 1 dword, a dynamic buffer 2 (4 with robust access). Only per-draw constants belong there. Consider bindless — [RDNA guide](https://gpuopen.com/performance/)
- Intel, Xe-LP, updated March 2023: prefer push constants to descriptor-based constants because they are preloaded into registers; put rarely used bindings last; only 1M update-after-bind descriptors — [Intel Xe-LP guide](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html)
- "No Graphics API", Dec 2025, reaches the same design from hardware history: 32-bit texture indices, one 64-bit root pointer, no per-draw binding — [Aaltonen](https://www.sebastianaaltonen.com/blog/no-graphics-api). An opinion essay by an experienced engine programmer, not a benchmark

**How to do it correctly**
- Heap facts if a second backend is added: only one resource heap and one sampler heap bound at a time; rebinding is costly; part of each heap is reserved for the driver; image and buffer descriptors differ in size; existing set/binding shaders can be mapped without recompiling — [Vulkan guide, descriptor heap](https://docs.vulkan.org/guide/latest/descriptor_heap.html), [NVIDIA blog, June 2026](https://developer.nvidia.com/blog/streamlining-resource-binding-with-end-to-end-support-for-vulkan-descriptor-heaps/)
- On discrete GPUs, descriptors read from system memory can be slower. Write to a scratch buffer and copy to a device-local heap for best speed — [Khronos BOF slides, July 2026](https://www.khronos.org/developers/linkto/state-of-vulkan-updates-tools-and-developer-resources-SIGG26-slides)
- RTX 4050 values: 32-byte image and sampler descriptors, 16-byte buffer descriptors, reserved range 0x17a00 bytes (96,768) for resources and 512 bytes for samplers, 256 bytes of push data [local]
- Robust access does not apply to raw device addresses, so out-of-bounds reads are invalid — [heap proposal](https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_descriptor_heap.html)

### Inferences
- Recommended shape: set 0 is a global array of sampled images plus a small sampler array, created with update-after-bind and partially-bound flags. Push constants hold at most two pointers and two indices (about 24 bytes), which also satisfies AMD's 13-dword guide. The present 128-byte push limit in the shared API is enough and does not need raising.
- In the shared API, replace "bind this texture" with "get a 32-bit index for this texture". That single change makes descriptor indexing, descriptor heap and OpenGL bindless interchangeable behind one interface.
- Features to turn on at device creation for this, all present on both GPUs per the context file: `runtimeDescriptorArray`, partially-bound and update-after-bind descriptor flags, `bufferDeviceAddress`, `shaderDrawParameters`, `synchronization2`, `timelineSemaphore`.

### Gaps
- I found **no trustworthy desktop benchmark** of bindless versus per-draw sets in milliseconds. The clean numbers are from phones.
- A secondary site claims +6.3% (RTX 4090) and +7.7% (Arc A770) from descriptor heaps. It cites driver versions that do not match the extension's release, so it should not be used.
- Whether Intel's Windows driver for older Xe-LP parts such as UHD 770 will ever get heaps is not stated anywhere I found.

---

## Pipelines and shaders: caching, dynamic state, shader objects, SPIR-V, Slang

### Takeaway
Add a pipeline cache and compile SPIR-V at build time now. Use dynamic state that both GPUs support to cut duplicate pipelines. Shader objects are the stated future of Vulkan but Intel's Windows driver lacks them, so keep `VkPipeline` as the base. Do not expect a visible GPU gain from SPIR-V optimisation.

### Cited Findings

**Pipeline cache**
- Recreating the Sponza pipelines: 50.4 ms without a cache, 24.4 ms with one, on a Mali G76 phone — [Khronos pipeline cache sample](https://docs.vulkan.org/samples/latest/samples/performance/pipeline_cache/README.html) [measured, mobile]
- NVIDIA: create pipelines asynchronously and use a cache; do not expect gains from pipeline derivatives; use specialisation constants; keep don't-care state at the same defaults to improve reuse; use few dynamic states (post from June 2019, updated 14 Jan 2025) — [NVIDIA dos and don'ts](https://developer.nvidia.com/blog/vulkan-dos-donts)
- AMD: share one cache across runs; compile on several threads because the driver will not; avoid compiling during a frame; do not mark state dynamic if it never changes — [RDNA guide, 2023](https://gpuopen.com/performance/)
- Intel: the driver no longer spreads compilation across threads, so the application must; compile similar pipelines on the same thread so the driver can share work — [Intel Xe-LP guide, 2023](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html)

**Pipeline binary (`VK_KHR_pipeline_binary`)**
- Gives the application the compiled blobs and keys directly, so it can run its own cache, remove duplicates and create pipelines without SPIR-V. It exists mainly for engines that had built a cache on top of the driver's cache — [proposal](https://docs.vulkan.org/features/latest/features/proposals/VK_KHR_pipeline_binary.html)
- RTX 4050 supports it and reports an internal driver cache; UHD 770 does not list it [local]

**Graphics pipeline library (GPL)**
- Splits a pipeline into vertex input, pre-raster shaders, fragment shader and output parts that are linked later. With `graphicsPipelineLibraryFastLinking`, linking costs about as much as recording a command. Vendors estimated up to roughly 50% slower GPU execution for fast-linked pipelines, with worse outliers, so an optimised build should follow on another thread. Unoptimised pipelines should do under about 10% of a frame's work — [proposal](https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_graphics_pipeline_library.html)
- Fast linking is reported true on both GPUs [local]

**Shader objects (`VK_EXT_shader_object`)**
- Binds compiled shader stages directly, with all other state dynamic. The July 2026 Khronos course calls them "the recommended future looking option", says to always link shaders in most projects for better GPU speed, and lists the drawbacks as "limited support" and "limited optimization opportunities, specially if shaders are not linked". The same slide credits `VkPipeline` with "universal support" and "easy for driver to optimize" — [How to write a Vulkan application in 2026](https://docs.vulkan.org/tutorial/latest/_attachments/How_to_write_a_Vulkan_application_in_2026.pdf)
- A KHR version with heap support by default is in development — [Khronos BOF, July 2026](https://www.khronos.org/developers/linkto/state-of-vulkan-updates-tools-and-developer-resources-SIGG26-slides)
- Permitted overhead: shader-object draws must not exceed 150% of the CPU time of fully static pipelines, or 120% of fully dynamic ones. These are limits, not measurements, and I could only confirm them through a news report — [Wccftech quoting Khronos, April 2023](https://wccftech.com/khronos-group-unveils-new-open-ended-vulkan-extension-to-eliminate-the-need-for-pipelines/)
- Measured on RTX 6000 Ada, 547,000 tiny draws, about 70,000 shader binds, 16 recording threads: pipelines 2.4 ms CPU and 7.1 ms GPU; shader objects 2.2 ms CPU and 6.1 ms GPU. After sorting by state both take 1.2 ms CPU and 1.8 ms GPU — [vk_device_generated_cmds](https://raw.githubusercontent.com/nvpro-samples/vk_device_generated_cmds/master/README.md) [measured, vendor, stress test]
- Qualcomm's porting report from Vulkan 1.1 to 1.4: "performance is comparable. No obvious or easy gains (desktop)". The benefit was less code — [Kakkar and Maurer, Vulkanised, Feb 2026](https://vulkan.org/user/pages/09.events/vulkanised-2026/1345-Preetish-Kakkar-Qualcomm.pptx.pdf)

**Dynamic state**
- Dynamic state works with ordinary pipelines and reduces their number, but has "GPU overhead on some implementations" — [Khronos course, July 2026](https://docs.vulkan.org/tutorial/latest/_attachments/How_to_write_a_Vulkan_application_in_2026.pdf)
- Both GPUs expose `VK_EXT_extended_dynamic_state3` and `VK_EXT_vertex_input_dynamic_state` [local]. The engine uses only viewport, scissor and stencil reference, and keeps two pipelines (`WindowOutput`, `Offscreen`) per material [local]

**SPIR-V optimisation**
- glslang does not optimise; optimisation is a separate tool, `spirv-opt` — [Goldmints-Orlov, LunarG, Feb 2026](https://www.lunarg.com/wp-content/uploads/2026/02/Arcady-Goldmints-Orlov-LunarG-SLS-2026.pdf)
- A media-player project that switched shaderc to the performance level saw no difference except 2 to 3% on one heavy shader, "might just be measurement error" — [libplacebo commit](https://code.videolan.org/videolan/libplacebo/blob/bcb73f3ae243f515d5c60b5d72db5e386987ef8e/src/spirv_shaderc.c) [excerpt]
- A 2018 study with a source-level optimiser found driver compilers miss some optimisations and that effects vary strongly by GPU and can be negative — [Crawford and O'Boyle, IEEE 2018](https://ieeexplore.ieee.org/document/8366956) [excerpt, old]
- Optimisation can break shader interfaces by removing unused inputs; one game turned it off for that reason — [Veloren merge request](https://gitlab.com/veloren/veloren/-/merge_requests/4335) [excerpt]

**Precompiled SPIR-V or compile at startup?**
- The Khronos course compiles shaders as a CMake build step and warns that "Shader compilation to SPIR-V can be costly" — [Khronos course, July 2026](https://docs.vulkan.org/tutorial/latest/_attachments/How_to_write_a_Vulkan_application_in_2026.pdf)

**Slang, 2025 to 2026**
- Slang is hosted by Khronos and is the language used in the 2026 course and updated Vulkan tutorial. Khronos says it is "only an option: HLSL and GLSL support SPIR-V" — [Khronos course, July 2026](https://docs.vulkan.org/tutorial/latest/_attachments/How_to_write_a_Vulkan_application_in_2026.pdf)
- NVIDIA's sample team moved from GLSL to Slang and says run-time speed stays as good. In their benchmark of a 161 KB path tracer, **Slang compiled faster than DXC but both were "much slower" than shaderc and glslang**. Module caching cut hot-reload time by about 39%. In a second project a full build went from 673 ms to 597 ms with one module per file — [Bickford, NVIDIA, Shading Language Symposium, Feb 2026](https://developer.download.nvidia.com/ProGraphics/nvpro-samples/slides/SLS26-nvpro-samples.pdf) [measured, vendor]
- GLSL has had no new version since 2017 and its core development "has stalled", but glslang is maintained and GLSL with glslang was the most popular option in the ecosystem survey. Slang's GLSL compatibility mode is incomplete and does not support `buffer_reference` — [Goldmints-Orlov, LunarG, Feb 2026](https://www.lunarg.com/wp-content/uploads/2026/02/Arcady-Goldmints-Orlov-LunarG-SLS-2026.pdf)
- shaderc is still released in 2026 and is deprecating its HLSL input — [shaderc change log](https://chromium.googlesource.com/external/github.com/google/shaderc/+/HEAD%5E) [excerpt]

### Inferences
- Stay with GLSL and glslang for now. One GLSL source already feeds both backends, GLSL supports `buffer_reference`, and glslang compiles fastest. Revisit Slang if OpenGL is dropped or shader variants multiply.
- Moving compilation to the build removes shaderc from the shipped program and cuts start-up time. Keep run-time compilation as an editor feature for hot reload. OpenGL can keep reading GLSL text, since both local drivers also accept SPIR-V but gain nothing proven from it.
- The two-pipelines-per-material split could be removed if only output format and winding differ: front face is dynamic state in core 1.3, and rendering to one internal format before a final blit removes the rest.
- A pipeline cache file may show a small gain on NVIDIA because the driver reports its own internal cache. It still protects against slow first runs on other drivers.

### Gaps
- No public desktop figures for pipeline cache benefit, GPL or shader-object GPU cost on Intel or AMD.
- No published numeric table for the Slang/DXC/shaderc comparison; the slide shows a bar chart only.

---

## Memory and uploads

### Takeaway
On this laptop write per-frame data straight to VRAM through Resizable BAR (already happening in Vulkan) and never read it back. Keep staging copies for textures and static meshes. On Intel there is one shared memory pool and no separate transfer queue, so staging is a wasted copy for buffers. Host image copy is available on both GPUs and worth a try only after measuring.

### Cited Findings

**Resizable BAR (ReBAR)**
- NVIDIA, Watch Dogs: Legion prerelease on RTX 3080: moving one vertex buffer from system memory to CPU-visible VRAM cut that workload from 0.2 ms to under 0.01 ms; whole-frame GPU time fell 0.9%. Only move heaps the CPU never reads; an accidental read call took 2.6 ms — [NVIDIA, Aug 2021, updated May 2023](https://developer.nvidia.com/blog/optimizing-dx12-resource-uploads-to-the-gpu-using-cpu-visible-vram) [measured, vendor, D3D12]
- AMD: use it for CPU-written, GPU-read buffers. Write with `memcpy` or in order, never read. Watch for hidden reads such as `ptr[i] += v`. Read directly from it when each byte is used at most once; otherwise copy. Profile first — [RDNA guide, 2023](https://gpuopen.com/performance/)
- NVIDIA: use host-visible device-local memory for direct CPU writes; check BAR1 traffic in Nsight Systems — [NVIDIA dos and don'ts, updated Jan 2025](https://developer.nvidia.com/blog/vulkan-dos-donts)
- Without ReBAR only about 256 MB of VRAM is CPU-visible on a typical card — [VMA usage patterns](https://gpuopen-librariesandsdks.github.io/VulkanMemoryAllocator/html/usage_patterns.html)

**VMA recipe**
- GPU-only images: `AUTO`, plus `DEDICATED_MEMORY` and `priority = 1.0` for render targets, created before other resources. Staging: `AUTO` + `SEQUENTIAL_WRITE` + `MAPPED`. Readback: `HOST_ACCESS_RANDOM` + `MAPPED`. Frequently updated data: add `HOST_ACCESS_ALLOW_TRANSFER_INSTEAD`, then check whether the result is host-visible and fall back to a staging copy if not — [VMA usage patterns](https://gpuopen-librariesandsdks.github.io/VulkanMemoryAllocator/html/usage_patterns.html)
- NVIDIA advises `VK_EXT_memory_budget` to avoid stutter from allocations being pushed out of VRAM, and `VK_EXT_pageable_device_local_memory` to rank resources — [NVIDIA dos and don'ts](https://developer.nvidia.com/blog/vulkan-dos-donts). AMD says plan for about 80% of VRAM — [RDNA guide](https://gpuopen.com/performance/). Both extensions exist on both GPUs, but the engine creates its allocator without the budget or priority flags [local]

**Transfer queue**
- AMD: the copy queue is the right place for PCIe transfers; it is slightly faster and does not block graphics. Use the graphics queue for GPU-to-GPU copies needed at once — [RDNA guide](https://gpuopen.com/performance/)
- RTX 4050 has a dedicated transfer family with 2 queues. UHD 770 has **one** graphics/compute/transfer queue, plus video decode, and no transfer family [local]
- NVIDIA says its driver ignores image sharing mode, so concurrent sharing adds no overhead there — [NVIDIA dos and don'ts](https://developer.nvidia.com/blog/vulkan-dos-donts)

**Host image copy (`VK_EXT_host_image_copy`, optional in 1.4 core)**
- The CPU writes pixels straight into an optimal-tiling image. This removes the staging buffer, which can otherwise double peak memory while loading. The CPU does the re-ordering work, so it **can be slower than two copies**. Query `optimalDeviceAccess` first; block-compressed formats must report it as true. The authors do not recommend routing all uploads through it — [proposal](https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_host_image_copy.html)
- `hostImageCopy` is true on both GPUs [local]

**Aliasing and lazily allocated memory**
- Neither GPU offers a lazily allocated memory type, so that feature is for phones only here [local]
- Intel and AMD both require a clear, discard or full copy the first time an aliased or placed resource is used — [Intel](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html), [AMD](https://gpuopen.com/performance/)

### Inferences
- The engine's 4 MiB staging pages are fine for the present, but a mesh or texture bigger than 4 MiB gets its own temporary buffer. A 32 to 64 MiB ring sized to the streaming budget will churn less once glTF scenes load.
- On the UHD 770, all three memory types are device-local and two are host-visible [local]. Static vertex and index buffers could be written directly with no copy. The VMA "allow transfer instead" pattern handles both GPUs with one code path. VMA's fallback order differs for integrated GPUs, so confirm the resulting memory flags in a log.
- A transfer queue is useful only for background streaming. It needs ownership transfers or concurrent sharing plus a timeline semaphore, and does nothing on Intel. Leave it until streaming causes measurable hitches.

### Gaps
- No Intel source found that says how much a staging copy costs on an integrated GPU.
- ReBAR gains are title-specific; the 0.9% figure is one game.

---

## Synchronisation, async compute and render graphs

### Takeaway
Move to `synchronization2`, one batched call per pass boundary, narrow stages. Unneeded barriers cost about 0.6 µs CPU and 3 µs GPU each on a current NVIDIA card, so a few per frame is harmless and hundreds are not. Async compute and split barriers are not worth the effort for this engine yet.

### Cited Findings

**Measured**
- Cross-vendor study, July 2026 (RTX 5070, RX 7900 XT, two AMD integrated, Intel integrated on Mesa, Apple M3). Removing redundant barriers from independent render passes cut GPU time 32.4% on RTX 5070, 7.3% on RX 7900 XT and 1.1% on one AMD integrated GPU, but **made a Radeon 780M about 42% slower**. A redundant graphics-pass barrier costs about 0.58 µs CPU and 2.94 µs GPU on RTX 5070. Narrowing stage masks saved up to 5.0% (RTX 5070) and 6.7% (RX 7900 XT compute). The engine tested uses only global barriers and the `GENERAL` layout, with no per-resource tracking — [Blade barrier study](https://huggingface.co/papers/2607.26506.md) [measured, synthetic microsecond-long passes; authors say real frames show smaller effects; the page shows no author names]
- Khronos sample: changing `BOTTOM_OF_PIPE`→`TOP_OF_PIPE` to `COLOR_ATTACHMENT_OUTPUT`→`FRAGMENT_SHADER` improved frame time 13%. It lists `ALL_COMMANDS`→`ALL_COMMANDS` among the pairings to avoid — [Khronos barrier sample](https://docs.vulkan.org/samples/latest/samples/performance/pipeline_barriers/README.html) [measured, tile-based context, device not named]

**Vendor rules**
- NVIDIA: group barriers into one `vkCmdPipelineBarrier2`; narrowest stages; `UNDEFINED` when old contents do not matter; never read-to-read; use set/wait events for split barriers. It prefers buffer/image barriers to global ones unless many are being merged — [NVIDIA dos and don'ts, Jan 2025](https://developer.nvidia.com/blog/vulkan-dos-donts)
- AMD: batch; transition once to the right combined read state; keep queue synchronisation rare — [RDNA guide, 2023](https://gpuopen.com/performance/)
- Intel Xe-LP: each barrier generally causes a flush or stall; batch; avoid command buffers that hold only barriers — [Intel guide, 2023](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html)

**Unified image layouts (`VK_KHR_unified_image_layouts`, June 2025)**
- With the feature on, `GENERAL` is as efficient as the specific layouts almost everywhere. `UNDEFINED` for first use or discard and `PRESENT_SRC` for presenting remain. Some hardware still wants image barriers instead of global ones for best speed — [proposal](https://docs.vulkan.org/features/latest/features/proposals/VK_KHR_unified_image_layouts.html), [Khronos blog, 26 June 2025](https://www.khronos.org/blog/so-long-image-layouts-simplifying-vulkan-synchronisation)
- **Conflict to resolve per GPU:** the 2023 AMD and Intel guides say avoid `GENERAL`. That advice still applies wherever the extension is missing. RTX 4050 has it, UHD 770 on Windows does not [local]

**Timeline semaphores**
- One counter replaces many fences and semaphores. Acquire and present still need binary semaphores — [Khronos course, July 2026](https://docs.vulkan.org/tutorial/latest/_attachments/How_to_write_a_Vulkan_application_in_2026.pdf)

**Async compute**
- Khronos sample: 22.9 ms without, 21.8 ms with a second queue, "does not scale immensely"; advice is specific to tile-based GPUs — [async compute sample](https://docs.vulkan.org/samples/latest/samples/performance/async_compute/README.html) [measured, mobile]
- NVIDIA: look for idle shader slots in GPU Trace first; pair work that uses different units; check every GPU tier — [NVIDIA, Oct 2021](https://developer.nvidia.com/blog/advanced-api-performance-async-compute-and-overlap). Do not overlap graphics-queue compute with async compute on GPUs before Ampere — [NVIDIA dos and don'ts](https://developer.nvidia.com/blog/vulkan-dos-donts)
- AMD: good partners are depth pre-pass and shadows; small dispatches do better as ordinary compute without barriers — [RDNA guide](https://gpuopen.com/performance/)
- UHD 770 has no second compute queue [local]

**Render graph**
- It solves pass order, resource lifetime and automatic barriers. It does **not** reduce draw submission cost, descriptor cost or per-object CPU work — [Tuncer, Vulkanised, Feb 2026](https://vulkan.org/user/pages/09.events/vulkanised-2026/1715-Kerem-Tuncer-UniversityOfVienna-1.pdf)

### Inferences
- A short list of passes with declared inputs and outputs, walked once per frame to emit one batched barrier call per boundary, gives most of the value. A full graph with aliasing and async scheduling is too much for the planned scope.
- Write one `ImageUse` helper (sampled, colour target, depth target, copy) that returns stage, access and layout. With unified layouts on, it returns `GENERAL`; otherwise the optimal layout. Both GPUs are then handled in one place.
- With about 10 passes per frame, going from 3 calls per pass to 1 saves tens of microseconds at most, judging by the RTX 5070 figures. The bigger risk of `ALL_COMMANDS` is losing overlap between vertex work of one pass and pixel work of the previous.

### Gaps
- No Windows Intel barrier measurements found.
- No reliable figure found for render-graph memory savings on desktop. The often-quoted Frostbite 2017 talk claims "tons" without a number in the text I could reach.

---

## Multithreaded command recording

### Takeaway
Do not do this yet. Reduce API calls first. Threads help only when recording is a proven CPU bottleneck, which means thousands of draws after sorting and batching.

### Cited Findings
- Khronos sample, about 1,800 draws, 8 threads with 8 secondary buffers: about 15% better — [command buffer sample](https://docs.vulkan.org/samples/latest/samples/performance/command_buffer_usage/README.html) [measured, Android]
- Same page, time spent managing command buffers: pool reset 0.45% of capture, individual reset 1.16%, allocate and free 28.8% [measured, Android]
- Two threads with one command buffer per pass: debug-build frame time 531.1 ms to 337.7 ms, 1.57 times faster — [multithreading sample](https://docs.vulkan.org/samples/latest/samples/performance/multithreading_render_passes/README.html) [measured, debug build, so unrepresentative]
- 44,000 draws on an i7-860: 1.8 ms on one thread, 1.0 ms on two — [NVIDIA CAD sample](https://raw.githubusercontent.com/nvpro-samples/gl_vk_threaded_cadscene/master/README.md) [measured, about 2016, "preliminary"]
- 547,000 draws on a 7950X with 16 threads: 1.2 ms sorted, 2.4 ms unsorted — [vk_device_generated_cmds](https://raw.githubusercontent.com/nvpro-samples/vk_device_generated_cmds/master/README.md) [measured, vendor]
- **Secondary command buffers:** AMD says avoid, they likely hurt GPU performance; if used, at least 10 draws each — [RDNA guide](https://gpuopen.com/performance/). Intel says minimise, less efficient and poor with depth clears — [Intel guide](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html). NVIDIA says only if they help — [NVIDIA](https://developer.nvidia.com/blog/vulkan-dos-donts). About 10,000 tiny re-used secondaries raised GPU time from 1.0 to 3.6 ms in NVIDIA's CAD test — [NVIDIA CAD sample](https://raw.githubusercontent.com/nvpro-samples/gl_vk_threaded_cadscene/master/README.md)
- Budgets: under 10 submits and under 100 command buffers per frame; at least 0.5 ms GPU work per submit and 0.1 ms per buffer; record passes with fewer than 100 draws on one thread — [Kapoulkine, Feb 2020](https://zeux.io/2020/02/27/writing-an-efficient-vulkan-renderer/). NVIDIA suggests 5 to 10 submissions, because the OS takes 50 to 80 µs to schedule each — [NVIDIA, Oct 2021, D3D12](https://developer.nvidia.com/blog/advanced-api-performance-command-buffers)
- Pools needed: frames in flight × recording threads, plus extra for secondaries — [NVIDIA](https://developer.nvidia.com/blog/vulkan-dos-donts)

### Inferences
- When threads are needed, record **one primary command buffer per pass** (shadows, main, post) on different threads and submit them together. That avoids secondaries and fits a pass list.
- At 1.8 ms for 44,000 draws on a 2009 CPU, one thread on the i5-12450HX should cope with well over 10,000 simple draws. Threading asset loading and pipeline creation will help sooner.

### Gaps
- No recent desktop test at 1,000 to 10,000 draws, the range this engine would sit in.

---

## Render pass rules, clears, compression and MSAA

### Takeaway
Clear through `loadOp`, drop what is not read later, keep render-target usage flags minimal, and avoid mutable formats. The engine already follows most of this; the exceptions are `storeOp` on depth and the preserved layout on cleared targets.

### Cited Findings
- Khronos sample on a phone: `CLEAR` instead of `LOAD` cut external reads from 1533.9 to 933.7 MiB/s; depth `storeOp = DONT_CARE` cut writes from 986.3 to 431.5 MiB/s — [render pass sample](https://docs.vulkan.org/samples/latest/samples/performance/render_passes/README.html) [measured, mobile]
- NVIDIA: clear with `VK_ATTACHMENT_LOAD_OP_CLEAR`; use no more than 30 distinct clear values per application (15 on Turing) or fast clears are lost — [NVIDIA, July 2022](https://developer.nvidia.com/blog/advanced-api-performance-vulkan-clearing-and-presenting)
- AMD: fast clears are about 100 times faster than normal ones. They need a full-image clear and RGBA of (0,0,0,0), (0,0,0,1), (1,1,1,0) or (1,1,1,1); depth 1.0 or 0.0 with stencil 0 — [RDNA guide, 2023](https://gpuopen.com/performance/)
- Intel Xe-LP: use `loadOp = CLEAR`, avoid `vkCmdClearColorImage` — [Intel guide, 2023](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html). NVIDIA says the opposite for images **outside** a render pass: `vkCmdClearColorImage` beats a compute clear — [NVIDIA, July 2022](https://developer.nvidia.com/blog/advanced-api-performance-vulkan-clearing-and-presenting)
- Compression pitfalls, AMD: storage usage on render targets, mutable/typeless formats, partial colour writes, shared queue access and mipmapped render-target arrays all weaken or disable it — [RDNA guide](https://gpuopen.com/performance/). Intel: unneeded storage usage can disable compression; set the multiple-format flag only when required — [Intel guide](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html). If a mutable format is needed (for example sRGB and linear views), list the formats with `VkImageFormatListCreateInfo` — [Vulkan guide](https://docs.vulkan.org/guide/latest/extensions/VK_KHR_image_format_list.html)
- Depth format: NVIDIA prefers `D24_UNORM_S8` or `D32_SFLOAT` to `D32_SFLOAT_S8` — [NVIDIA](https://developer.nvidia.com/blog/vulkan-dos-donts). AMD: 24-bit costs the same as 32-bit, so use 32 and reversed depth — [RDNA guide](https://gpuopen.com/performance/). Intel: use a depth-only format if stencil is unused — [Intel guide](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html)
- Flipping the depth comparison direction during a frame disables NVIDIA's early depth rejection — [NVIDIA](https://developer.nvidia.com/blog/vulkan-dos-donts)
- Dynamic rendering has similar performance to a single-pass render pass object — [Khronos blog](https://www.khronos.org/blog/streamlining-render-passes) [excerpt]
- MSAA: use a resolve attachment, not a separate `vkCmdResolveImage`, on tile-based GPUs — [Kapoulkine, 2020](https://zeux.io/2020/02/27/writing-an-efficient-vulkan-renderer/). AMD advises 4x or less — [RDNA guide](https://gpuopen.com/performance/)

### Inferences
- For 3D, use `D32_SFLOAT` without stencil and reversed depth for the main scene. This agrees with all three vendors. Keep `D24S8` for 2D passes that use stencil.
- The engine should add `storeOp` and "contents needed" to its pass description, so callers can say "discard". Dynamic rendering takes a resolve image directly in `VkRenderingAttachmentInfo`, so MSAA needs no extra pass.

### Gaps
- No NVIDIA document found that states which flags disable its colour compression.
- Desktop benefit of `storeOp = DONT_CARE` is not quantified in any source found.

---

## OpenGL 4.5: approaching zero driver overhead, and is it still a sensible default?

### Takeaway
OpenGL can be made several times cheaper on the CPU with persistent mapping, index-based data and multi-draw indirect, and all needed extensions work on both local GPUs. But the wider industry moved its defaults to Vulkan during 2026. Keep OpenGL as a compatibility backend, plan for Vulkan to be the default for 3D, and do not build new 3D features around OpenGL-only tricks.

### Cited Findings

**Persistent mapped buffers**
- 160,000 point sprites updated six vertices at a time (NVIDIA, Jan 2014, synthetic): unsynchronised map 1.369 FPS; `BufferSubData` 17.65 FPS; D3D11 no-overwrite map 20.25 FPS; persistent coherent map **79.9 FPS**, or 4.5 times `BufferSubData` — [Everitt and McDonald, Beyond Porting](https://www.ozone3d.net/dl/201401/NVIDIA_OpenGL_beyond_porting.pdf) [measured, vendor, old]
- Correct use from the same talk: create with `glBufferStorage` and `WRITE | PERSISTENT | COHERENT`, map once, size it for **3 times** one frame (GPU reading, driver queueing, CPU writing), place a `glFenceSync` after each region, and call `glClientWaitSync` before re-using it. Log any wait
- Independent hobby benchmark, 2015 (GTX 460, HD 5500, GTX 770, GTX 850M): triple-buffered persistent mapping was fastest in most cases and never waited. Buffer orphaning was "comparable". Unsynchronised single buffering was slow on NVIDIA when made safe — [cppstories](https://www.cppstories.com/2015/01/persistent-mapped-buffers-benchmark) [measured, old]

**Feeding per-draw data: the engine's pattern against the alternatives**

NVIDIA sample, Quadro K5000 with i7-860, about 2014, solid shading — [gl_cadscene_rendertechniques](https://raw.githubusercontent.com/nvpro-samples/gl_cadscene_rendertechniques/master/README.md) [measured, vendor, old]:

| Method | ~10,000 draws, CPU / GPU µs | ~70,000 draws, CPU / GPU µs |
|---|---|---|
| `glBufferSubData` per change (what the engine does) | 1870 / 1550 | 7420 / 6000 |
| Data in one big buffer, `glBindBufferRange` per change | 1890 / 1010 | 7660 / 3720 |
| Index per draw + multi-draw indirect | 1200 / 1120 | **1100 / 2080** |

- NVIDIA recommends range binds for general use and calls multi-draw with indices "quite good", especially for matrix indices (same source)
- Note that range binds did not lower CPU time here; they lowered GPU time. The CPU win comes from multi-draw

**State changes, cheapest last**
- NVIDIA's 2014 order, most expensive first: render target (about 60 thousand per second), program (about 300 thousand), blend state, texture bindings (about 1.5 million), vertex format, uniform buffer bindings, vertex buffer bindings, uniform updates (about 10 million). Not to scale — [Beyond Porting](https://www.ozone3d.net/dl/201401/NVIDIA_OpenGL_beyond_porting.pdf) [vendor, old]. The 10 million label sits beside the uniform buffer line in the slide text, so read the last three as one group
- "Validation is the biggest bucket (by far)" in draw-call cost. Sparse bindless texture arrays plus multi-draw gave 5 to 30 times more distinct objects per second, with some GPU cost (same source)

**`glGet*` and driver threads**
- Drivers that run GL on a worker thread must make the application wait whenever a call returns a result. A 2014 prototype talk calls synchronisation the main cost — [Monakov, XDC 2014](https://www.x.org/wiki/Events/XDC2014/XDC2014MonakovLibrary/tangl_mangl.pdf) [excerpt]. In 2017 Borderlands 2 still had 170 such waits per frame under Mesa — [mesa-dev](https://lists.freedesktop.org/archives/mesa-dev/2017-July/162388.html) [excerpt]
- No source found measures `glGet*` on current Windows NVIDIA or Intel drivers

**Direct state access (DSA)**
- One 2018 report: `glNamedBufferSubData` took about 87 ms for 440,000 vertices on Windows driver 398 where the non-DSA call did not — [NVIDIA forum](https://forums.developer.nvidia.com/t/strange-poor-performances-using-glnamedbuffersubdata/62441) [excerpt, single anecdote]. No general DSA penalty is documented

**Extension status on the two local GPUs** [local]

| Feature | UHD 770, GL 4.6, 101.7088 | RTX 4050, GL 4.6, 617.71 |
|---|---|---|
| `ARB_buffer_storage`, `ARB_direct_state_access`, `ARB_multi_draw_indirect` | yes | yes |
| `ARB_indirect_parameters`, `ARB_shader_draw_parameters` | yes | yes |
| `ARB_bindless_texture` | **yes**; creating a handle and making it resident returned no error | yes |
| `ARB_gl_spirv` | yes | yes |
| `ARB_sparse_texture` | no | yes |
| `KHR_parallel_shader_compile` | no | yes |
| Mesh shaders in GL | no | NV version only |

- The "Intel has no bindless textures" belief is therefore out of date for this GPU. It is still risky on older ones: a UHD 630 owner reported that the extension was listed but `glUniformHandleui64ARB` always failed — [Intel community](https://community.intel.com/t5/GPU-Compute-Software/Do-UHD-Graphics-630-supports-bindless-texture-in-OnenGL/td-p/1722612) [excerpt]. Bindless textures were never made core OpenGL, so a fallback is always needed

**Performance gap against Vulkan**

| Test | OpenGL | Vulkan | Hardware, date |
|---|---|---|---|
| CAD, 44,000 draws, one shader, CPU ms | 7.8 | 1.8 (1 thread), 1.0 (2 threads), 0.03 (re-used buffer) | Quadro M6000, i7-860, ~2016 |
| CAD, 44,000 draws, shader toggled per object, CPU ms | 45.0 | 1.8 | same |
| Blender 5.3 `blender291-autumn`, FPS | ~193 | ~282 | RTX 6000 Ada, Ryzen 9 7950X, Linux, Nov 2026 |
| Blender 5.3 `shader_balls`, FPS | ~140 | ~226 | same |

- CAD source: [NVIDIA sample](https://raw.githubusercontent.com/nvpro-samples/gl_vk_threaded_cadscene/master/README.md) [vendor, "preliminary"]. The OpenGL there is plain core GL without multi-draw
- Blender source: [Linux Journal, Nov 2026](https://www.linuxjournal.com/content/blender-53-released-vulkan-rendering-enabled-default), reporting Blender's own tests; other workloads show smaller gains or run about the same or slightly **better** under OpenGL. The official release page refused automated access, so this is second-hand
- With NVIDIA's command-list extension, OpenGL matched Vulkan in the CAD test (0.05 ms re-used). It is NVIDIA-only and absent on Intel [local]

**Where the industry went in 2026**
- Blender 5.3 (10 Nov 2026) made Vulkan the default on Linux and Windows except Windows on ARM, keeping OpenGL as a fallback — [Linux Journal](https://www.linuxjournal.com/content/blender-53-released-vulkan-rendering-enabled-default). A module meeting on 5 Oct 2026 proposed removing OpenGL in Blender 6.0 (planned Nov 2027), not decided — [Hardware Busters, Oct 2026](https://hwbusters.com/news/blender-6-0-opengl-removal-is-on-the-table-with-virtual-texturing-as-the-blocker/)
- Minecraft Java announced a move from OpenGL to Vulkan in Feb 2026 — [GamingOnLinux](https://gamingonlinux.com/2026/02/minecraft-java-is-switching-from-opengl-to-vulkan-for-the-vibrant-visuals-update) [excerpt]; one guide says Vulkan became the default in 26.4 on 8 Dec 2026 — [games.gg](https://games.gg/minecraft/guides/minecraft-vulkan-vs-opengl-how-to-switch-graphics-api/) [excerpt, single source]
- GLSL has had no new version since 2017 — [LunarG, Feb 2026](https://www.lunarg.com/wp-content/uploads/2026/02/Arcady-Goldmints-Orlov-LunarG-SLS-2026.pdf)
- Intel's guide says Xe-LP supports OpenGL but DirectX 12 and Vulkan offer greater benefits, and gives no OpenGL advice at all — [Intel guide, 2023](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html)

### Inferences
- OpenGL is not dead: 2026 drivers from both vendors expose 4.6 and it is far quicker to debug and learn with. But it has no path to mesh shaders on Intel, ray tracing, or modern synchronisation, and the big OpenGL holdouts are leaving.
- Practical plan: flip the default to Vulkan once the 3D path is stable on both local GPUs, keep OpenGL for 2D and for machines with poor Vulkan drivers, and stop requiring feature parity for 3D.
- Smallest useful OpenGL work if it stays the default meanwhile: (1) engine-side state tracking in place of `CaptureState`, (2) one persistently mapped ring with 3 regions and fences for push constants, uniforms and dynamic vertices, (3) an index per draw plus `glMultiDrawElementsIndirect`. The same data layout then serves Vulkan.
- One vertex array object per pipeline with only buffer bindings changed is sensible, because vertex format changes rank above buffer bindings in NVIDIA's list. `PrepareDraw` re-attaches both buffers on every draw, which is an easy redundant-call filter.

### Gaps
- No 2025-2026 benchmark compares *well-written* OpenGL (persistent mapping, multi-draw) with Vulkan. The gaps above are against ordinary OpenGL.
- No vendor statement found on future Windows OpenGL driver support.
- The Khronos OpenGL wiki pages on buffer streaming and common mistakes refused automated access.

---

## Vulkan 1.4: what is in it, and does raising the minimum help?

### Takeaway
Vulkan 1.4 makes useful features guaranteed; it does not make anything faster by itself. Both local GPUs already report 1.4, so raising the minimum costs nothing here and removes capability checks. It does not bring descriptor heaps, shader objects or unified layouts. For wider reach, keep 1.3 plus checked extensions.

### Cited Findings
- Now required: push descriptors, `maintenance5` and `maintenance6`, 256 bytes of push constants (was 128), 7 bound descriptor sets, 8 colour attachments, scalar block layout, 8-bit and 16-bit integers and storage, 8-bit indices, vertex attribute divisor, load/store op `NONE`, global priority, pipeline robustness, `map_memory2`, timestamps on graphics and compute, dynamic-rendering local read for storage and single-sampled colour — [Vulkan 1.4 proposal](https://docs.vulkan.org/features/latest/features/proposals/VK_VERSION_1_4.html)
- Streaming rule: a 1.4 device must offer **either** host image copy **or** an extra transfer-capable queue (same source). The two local GPUs show both forms: Intel has host image copy and one general queue; NVIDIA has both [local]
- Still optional: host image copy, multisampled and depth/stencil local read (same source). Both local GPUs support the last two [local]
- Local versions: UHD 770 reports 1.4.323, RTX 4050 reports 1.4.351 [local]
- NVIDIA shipped 1.4 for Maxwell (2014) and newer at launch in Dec 2024 — [The FPS Review](https://www.thefpsreview.com/2024/12/02/vulkan-1-4-graphics-api-support-coming-to-amd-and-intel-gpus-early-next-year-as-nvidia-begins-shipping-conformant-drivers/) [excerpt]
- Counter-example on reach: Blender *lowered* its minimum to Vulkan 1.1 when it made Vulkan the default — [Linux Journal, Nov 2026](https://www.linuxjournal.com/content/blender-53-released-vulkan-rendering-enabled-default)
- Khronos's 2026 course uses 1.4 as its baseline, plus heaps, shader objects and unified layouts as extensions — [Khronos course, July 2026](https://docs.vulkan.org/tutorial/latest/_attachments/How_to_write_a_Vulkan_application_in_2026.pdf)

### Inferences
- What this engine lacks is not version but **enabled features**. It turns on only three at device creation. `synchronization2`, `timelineSemaphore`, `bufferDeviceAddress`, multi-draw indirect and the descriptor indexing set are all available under 1.3 on both GPUs per the context file.
- Reasonable policy: request 1.4 if available and treat 1.3 as the floor. For a student-scale project whose test machines are both 1.4, making 1.4 the floor is also defensible and simplifies code.

### Gaps
- The gpuinfo coverage pages did not return usable data, so I have no share of Windows machines limited to 1.3.

---

## Frame pacing and latency

### Takeaway
`FIFO`, two frames in flight and three swapchain images is the right default. For "VSync off", vendors recommend `IMMEDIATE`, while the engine picks `MAILBOX` first. Better pacing extensions work only on the NVIDIA GPU here, so they must be optional.

### Cited Findings
- **Present modes.** NVIDIA: VSync on → `FIFO`; `MAILBOX` is a VSync-on choice that may lower latency but drops frames; `FIFO_RELAXED` for occasional misses; VSync off → `IMMEDIATE` — [NVIDIA, July 2022](https://developer.nvidia.com/blog/advanced-api-performance-vulkan-clearing-and-presenting). AMD agrees on `IMMEDIATE` for VSync off — [RDNA guide](https://gpuopen.com/performance/). Khronos sample: `MAILBOX` keeps CPU and GPU busy when not needed; use only when required — [swapchain sample](https://docs.vulkan.org/samples/latest/samples/performance/swapchain_images/README.html)
- **On this machine.** Intel offers only `IMMEDIATE` and `FIFO`. NVIDIA offers `FIFO`, `FIFO_RELAXED`, `MAILBOX`, `IMMEDIATE` and `FIFO_LATEST_READY` [local]. The engine prefers `MAILBOX`, so "VSync off" behaves differently on the two GPUs [local]
- **Swapchain images.** Mali G72 phone: three images held 60 FPS, two dropped to 30 — [swapchain sample](https://docs.vulkan.org/samples/latest/samples/performance/swapchain_images/README.html) [measured, mobile]
- **Frames in flight.** "Two frames in flight is a common starting point" — [Khronos course, July 2026](https://docs.vulkan.org/tutorial/latest/_attachments/How_to_write_a_Vulkan_application_in_2026.pdf). It means overlapping CPU and GPU work, not several frames on the GPU at once, and is separate from swapchain image count — [Giessen, LunarG, Feb 2026](https://vulkan.org/user/pages/09.events/vulkanised-2026/0930-Charles-Giessen-LunarG.pptx.pdf)
- **Idle waits.** `vkDeviceWaitIdle` each frame 72 ms, fences 56 ms on Mali G76 — [wait idle sample](https://docs.vulkan.org/samples/latest/samples/performance/wait_idle/README.html) [measured, mobile]. The engine waits idle only on resize, abort with pending work, and shutdown [local]
- **`FIFO_LATEST_READY`.** At each refresh the display takes the newest ready frame, without tearing. Without a target present time it has no advantage over `MAILBOX` — [proposal](https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_present_mode_fifo_latest_ready.html)
- **Present timing (`VK_EXT_present_timing`, Dec 2025).** Reports when frames were really shown and lets the application request a display time. Main advice: step animation by the predicted display time, not by measured CPU frame time. Present wait was an earlier, less precise tool — [Khronos blog, 4 Dec 2025](https://www.khronos.org/blog/vk-ext-present-timing-the-journey-to-state-of-the-art-frame-pacing-in-vulkan). In July 2026 it worked on Windows with NVIDIA only — [Khronos BOF slides](https://www.khronos.org/developers/linkto/state-of-vulkan-updates-tools-and-developer-resources-SIGG26-slides)
- **Low latency (`VK_NV_low_latency2`).** `vkLatencySleepNV` delays the start of CPU work so input is sampled later. Needs present IDs and timeline semaphores — [reference page](https://docs.vulkan.org/refpages/latest/refpages/source/VK_NV_low_latency2.html)
- Support: RTX 4050 has present timing, present wait 1 and 2, swapchain maintenance and low latency 2. UHD 770 has none of these on driver 101.7088 [local]

### Inferences
- Make the setting three-way: VSync (`FIFO`), Low-latency VSync (`MAILBOX` where offered), Off (`IMMEDIATE`). For benchmarking always use `IMMEDIATE`; `MAILBOX` can hide or distort frame cost.
- For latency, reduce queued work first: sample input as late as possible, just after the frame-fence wait. A one-frame-in-flight option is a cheap experiment.
- Fixed-timestep physics with interpolated rendering gives more visible smoothness than any extension at this stage.

### Gaps
- No controlled latency measurements found comparing one, two and three frames in flight on desktop.
- No Intel low-latency Vulkan extension is exposed on this GPU; I did not research Intel's separate SDK.
