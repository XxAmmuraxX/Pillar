# Submission, culling and level of detail for many-object 3D scenes

Research date: 22 December 2026. Evidence labels used below:
- **[vendor]** a GPU or API vendor measuring its own product or idea.
- **[author]** the engine or library author measuring their own work. No commercial stake in a GPU, but not independent.
- **[independent]** third party.
- **[search summary]** I only saw this through a search-result summary, not the page itself. Treat as weaker.
- **[inference]** my reasoning, not a sourced fact.

Most pages were read through a summarising fetch tool, not as raw text. The SIGGRAPH 2015 and Vulkanised 2026 slides were read as extracted raw text.

## 1. Submission: instancing, multi-draw indirect, indirect count, merged/ID-based drawing. How many draws are realistic?

### Takeaway
The GPU can start hundreds of millions of tiny draws per second, so the limit is CPU work and state changes between draws, not the draw itself. Instancing gives most of the gain where meshes repeat; multi-draw indirect (MDI) extends it to different meshes once geometry, materials and transforms live in shared buffers. OpenGL 4.5 has MDI in core, but `gl_DrawID`, `gl_BaseInstance` and indirect count need 4.6 or two ARB extensions.

### Cited Findings

**What each technique is**
- **Hardware instancing**: one call draws N copies of one mesh, and the vertex shader uses the instance number to look up each copy's data. `glDrawElementsInstancedBaseInstance` is core from OpenGL 4.2, and the base instance does not change `gl_InstanceID` — [Khronos wiki](https://wikis.khronos.org/opengl/GlDrawElementsInstancedBaseInstance) [search summary]
- **Multi-draw indirect**: draw arguments sit in a GPU buffer, and one call executes the whole array. Each command carries its own index count, first index and vertex offset, so different meshes work if they share one vertex and one index buffer. Culling can be done by writing instance count 0 or 1 — [Khronos Vulkan sample](https://docs.vulkan.org/samples/latest/samples/performance/multi_draw_indirect/README.html)
- **Indirect count**: the *number* of draws also comes from a GPU buffer. Core in Vulkan 1.2, optional feature bit `drawIndirectCount` — [Vulkan Guide](https://docs.vulkan.org/guide/latest/extensions/VK_KHR_draw_indirect_count.html)
- **Merged / ID-based drawing**: the 2015 "single draw call" design. Every mesh is split into fixed 64-vertex clusters, the GPU outputs a list of cluster IDs, and the vertex shader fetches vertices itself from a shared buffer. An arbitrary number of meshes go in one draw — [SIGGRAPH 2015, Haar and Aaltonen](https://advances.realtimerendering.com/s2015/aaltonenhaar_siggraph2015_combined_final_footer_220dpi.pdf)
- A variant writes a culled index buffer in compute and issues one indirect draw per pipeline. A Quest game shipped this in 2026 because Adreno 600 is slow at MDI — [Vulkanised 2026, Devsh](https://vulkan.org/user/pages/09.events/vulkanised-2026/1415-Lucas-Silva-DevshGraphicsProgramming.pptx.pdf) [independent]

**GPU front-end limits (one triangle per draw, no state changes)**
- vkperf sample output, Quadro RTX 3000 laptop, driver 536.45, Windows 10, i7-10875H — [vkperf](https://github.com/pc-john/vkperf/blob/master/SampleOutput.md); test definitions in [ListOfTests](https://raw.githubusercontent.com/pc-john/vkperf/master/ListOfTests.md) [independent]:

| Method | Throughput |
|---|---|
| One indexed draw, many triangles | 4.10 G triangles/s |
| One draw, one-triangle instances | 1.63 G instances/s |
| Separate `vkCmdDrawIndexed`, one triangle each | 252 M draws/s |
| Indexed indirect commands in one MDI call | 164 M commands/s |
| Same, stride 32 instead of packed | 126 M commands/s |

- That means indirect commands were *slower* than plain draws on the GPU side in this test. The MDI gain is on the CPU.

**CPU-side cost and draw counts**
- 3DMark API overhead, about 2017: GTX 1060 at 26.4 M Vulkan draws/s; GTX 1080 Ti 32.4 M vs 31.3 M between Vulkan and DX12. The article contradicts itself on which API wins for the 1060. AnandTech notes these rates exceed anything usable in a real application — [AnandTech](https://www.anandtech.com/show/11223) [independent, old, search summary; the page now redirects]
- 10,000 separate mesh draws, no culling: 2.4 ms CPU and 5.8 ms GPU per frame — [bruop](https://bruop.github.io/frustum_culling) [independent; API and CPU not stated]
- NVIDIA/AMD/Intel "AZDO" talk, GDC 2014: persistent-mapped buffers plus MDI "can be 6-10x less overhead" than dynamic buffers. The chart is normalised, with no absolute draw counts — [Everitt et al.](https://fr2.slideshare.net/CassEveritt/approaching-zero-driver-overhead) [vendor, 12 years old, search summary]
- NVIDIA says of MDI that it may not always raise frame rate directly but generally lowers CPU load — [NVIDIA MultiDrawIndirect sample](https://docs.nvidia.com/gameworks/content/gameworkslibrary/graphicssamples/opengl_samples/multidrawindirectsample.htm) [vendor, search summary]
- A 2022 developer thread at about 2,000 draws per frame found OpenGL frame time about 4x longer than D3D11 on an AMD GPU and 2x on an NVIDIA GPU — [GameDev.net](https://gamedev.net/forums/topic/713103-opengl-vs-d3d11-performance-in-2022/5451296/) [independent anecdote, search summary; page returned 403]

**Measured gain from going GPU-driven**
- Bevy 0.16 (April 2025): Caldera hotel scene on a laptop RTX 4090, Vulkan/Linux: 33.55 ms to 10.16 ms. This includes *all* optimisations between 0.15 and 0.16. Bevy says CPU overhead falls 3x or more for scenes with tens of thousands of objects, and that scenes rarely need more than about 15 draw lists — [Bevy 0.16](https://bevy.org/news/bevy-0-16/) [author]
- Bevy enables multi-draw and GPU culling only on Vulkan (Windows/Linux). Its OpenGL path gets GPU transforms but no multi-draw or bindless — [Bevy 0.16](https://bevy.org/news/bevy-0-16/)
- vkguide (legacy chapter, undated): 125,000 objects culled and drawn across main and shadow views at 290 FPS on an RTX 2080, over 40 M triangles, CPU under 0.5 ms on a Ryzen 1700. Its engine ran 250,000 draws on Nintendo Switch above 60 fps — [vkguide](https://vkguide.dev/docs/gpudriven/gpu_driven_engines/) [author]
- Assassin's Creed Unity (2014-15): 1 to 2 orders of magnitude fewer draw calls; CPU at about 75% of the previous game with about 10x the objects — [SIGGRAPH 2015](https://advances.realtimerendering.com/s2015/aaltonenhaar_siggraph2015_combined_final_footer_220dpi.pdf) [author, old]
- **Counter-evidence**: on Quest, GPU-driven drawing *without* culling cost 18% on Quest 2 and 3% on Quest 3, blamed mainly on entity IDs becoming non-uniform. With culling, Quest 3 netted +5% on a hard outdoor scene — [Vulkanised 2026, Devsh](https://vulkan.org/user/pages/09.events/vulkanised-2026/1415-Lucas-Silva-DevshGraphicsProgramming.pptx.pdf) [independent]

**Pitfalls**
- Unity's rule: do not use GPU instancing for meshes under 256 vertices; put many copies into one buffer instead. The threshold varies by GPU — [Unity](https://docs.unity.com/en-us/engine/current/manual/analysis/graphics-performance-profiling/reduce-draw-calls/gpuinstancing/gpu-instancing-troubleshoot)
- Zero-instance draws still cost time, so compact them — [vkguide](https://vkguide.dev/docs/gpudriven/draw_indirect/)
- Mesh and material cannot be rebound inside one MDI call, so fewer unique buffer/descriptor/pipeline combinations mean bigger batches — [vkguide](https://vkguide.dev/docs/gpudriven/draw_indirect/)

**OpenGL 4.5 specifics**
- `glMultiDrawElementsIndirect`: core since 4.3. `baseInstance` in the command is defined from 4.2 — [OpenGL reference](https://registry.khronos.org/OpenGL-Refpages/gl4/html/glMultiDrawElementsIndirect.xhtml)
- OpenGL 4.6 (31 July 2017) moved `GL_ARB_indirect_parameters` (indirect count) and `GL_ARB_shader_draw_parameters` (`gl_DrawID`, `gl_BaseVertex`, `gl_BaseInstance`) into core — [Khronos press release](https://www.khronos.org/news/press/khronos-releases-opengl-4.6-with-spir-v-support)
- On a 4.5 context both are extensions: `glMultiDrawElementsIndirectCountARB` with buffer target `GL_PARAMETER_BUFFER_ARB` — [ARB_indirect_parameters](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_indirect_parameters.txt) — and `gl_DrawIDARB`, defined as dynamically uniform so it can index resources — [ARB_shader_draw_parameters](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_shader_draw_parameters.txt)
- Intel's support table lists UHD Graphics 770 with OpenGL 4.6 — [Intel](https://www.intel.com/content/www/us/en/support/articles/000005524/graphics-drivers.html) [search summary]

### Inferences
- **Draw budgets [inference, not measured on this engine]**. From vkperf, 100,000 minimal draws cost about 0.4 ms of GPU front-end time on that Quadro, and 100,000 indirect commands about 0.6 ms. bruop's figure works out at about 240 ns of CPU per draw. Working budgets for a single recording thread at 60 fps:

| Path | Comfortable | Needs care | Change approach |
|---|---|---|---|
| OpenGL, per-draw state/uniform changes | up to ~1,000-2,000 | ~2,000-5,000 | above ~5,000 |
| Vulkan, per-draw push constants, few binds | up to ~10,000 | ~10,000-50,000 | above ~50,000 |
| MDI, either API | ~100,000 commands | GPU front-end shows | ~1,000,000 |

- **This engine will hit the wall earlier than those numbers.** The context file says each bind allocates and writes a native descriptor set on Vulkan, and every OpenGL command list saves and restores state with many `glGet*` calls. Fixing those comes before instancing or MDI. The later rungs are partly a way of not needing binds at all.
- **OpenGL 4.5 fallback without `gl_DrawID`**: write a unique `baseInstance` per command and read it through an integer vertex attribute with divisor 1. Attribute fetch honours base instance although `gl_InstanceID` does not. This works in core 4.3+ and is the portable choice for one GLSL source. (Standard API behaviour; no page fetched for the divisor formula.)
- **OpenGL 4.5 fallback without indirect count**: use a fixed maximum and zeroed instance counts, or group by mesh so the number of commands equals the number of unique meshes and is known on the CPU.
- **Vulkan features to switch on**: `multiDrawIndirect`, `drawIndirectFirstInstance`, `shaderDrawParameters`, and `drawIndirectCount` for GPU culling. The context file confirms the others on both GPUs but does **not** list `drawIndirectFirstInstance`; check it. Without it, `firstInstance` in an indirect command must be 0.
- Shared API changes needed: `instanceCount`/`firstInstance` on `DrawIndexed`, storage buffers, integer vertex attributes, then `DrawIndexedIndirect`.
- Downsides of MDI: one pipeline per call, materials must be indexed rather than bound, transparent draws still need order, and debugging is harder because capture tools show one big call.

### Gaps
- No current (2023-2026) controlled benchmark of OpenGL draws per second on NVIDIA, AMD or Intel desktop drivers. The budgets above need checking with a stress test in the engine. vkperf could supply real Vulkan numbers for both GPUs.
- No measured desktop comparison of `vkCmdDrawIndexedIndirectCount` against zero-instance draws.

---

## 2. Culling: which kinds are cheapest for the gain?

### Takeaway
CPU frustum culling over a flat array is the best first step: about 0.3 ms for 10,000 objects with SIMD on a 2015 CPU, and no GPU features needed. After that, LOD beats every finer form of culling. Two-pass depth-pyramid occlusion is cheap (well under 1 ms) but only pays off in scenes that really hide things. Per-triangle culling is a small, late gain.

### Cited Findings

**CPU frustum culling (skip objects outside the camera's view volume)**
- 10,000 objects: scalar about 1.1-1.2 ms, SSE about 0.3 ms. 128-bit and 256-bit versions ran at the same speed. Total frame went from 8.2 ms with no culling to 4.2 ms (scalar) and 3.3 ms (SIMD). A naive multithreaded attempt was about 10x slower than the naive single-threaded version — [bruop](https://bruop.github.io/frustum_culling) [independent]
- A stricter SAT test on an i5-6600K, 10,000 objects: about 0.85 ms in C++, about 0.3 ms with ISPC — [bruop, improved](https://bruop.github.io/improved_frustum_culling) [independent]
- AABB/frustum test: 102.5 cycles per box in C++, 63.9 with SSE — [GameDev.net](https://gamedev.net/tutorials/programming/general-and-gameplay-programming/useless-snippet-2-aabbfrustum-test-r3342) [independent, old, search summary; CPU not stated]

**GPU compute frustum culling (a compute shader tests each object and writes draw commands)**
- 250,000 separate moving objects, 1 GB of mesh data, Xbox One, 1080p: object culling + LOD 0.28 ms, cluster culling 0.09 ms, whole two-phase G-buffer pass 2.3 ms GPU and 0.2 ms CPU on one Jaguar core — [SIGGRAPH 2015](https://advances.realtimerendering.com/s2015/aaltonenhaar_siggraph2015_combined_final_footer_220dpi.pdf) [author, old console]
- "Over a million objects in under half a millisecond" — [vkguide](https://vkguide.dev/docs/gpudriven/gpu_driven_engines/) [author, general claim with no test described]
- The Quest team kept frustum culling on the CPU because they had "not enough instances for compute" — [Vulkanised 2026, Devsh](https://vulkan.org/user/pages/09.events/vulkanised-2026/1415-Lucas-Silva-DevshGraphicsProgramming.pptx.pdf) [independent]
- Atomic appends make output order change every frame, so transparent objects cannot use this path directly — [vkguide](https://vkguide.dev/docs/gpudriven/compute_culling/)

**Hierarchical-Z occlusion culling (skip objects hidden behind others)**
- How it works: shrink the depth buffer into a pyramid where each texel holds the farthest depth of its area. Project an object's bounds to the screen, pick the level where it covers about one texel, compare depths — [vkguide](https://vkguide.dev/docs/gpudriven/compute_culling/)
- Using only last frame's depth causes objects to pop in late when revealed. Enlarging the bounds hides some of it — [vkguide](https://vkguide.dev/docs/gpudriven/compute_culling/)
- **Two-pass (two-phase)** fixes that: draw what last frame's pyramid says is visible, rebuild the pyramid, re-test the rejects, draw the newly visible — [SIGGRAPH 2015](https://advances.realtimerendering.com/s2015/aaltonenhaar_siggraph2015_combined_final_footer_220dpi.pdf)
- Cost on Xbox One at 250,000 objects: second phase object test 0.26 ms, cluster test 0.04 ms, pyramid 0.06 ms, extra draw under 0.01 ms — same source
- The efficient form records a reject list in pass one and tests only that in pass two, as Nanite does. The saving grows with instance count — [NVIDIA vk_lod_clusters](https://raw.githubusercontent.com/nvpro-samples/vk_lod_clusters/main/docs/raster_twopass_culling.md) [vendor, no timings]
- Benefit depends on the scene. WebGPU in VTK, Bistro scene copies, 1280x720, RTX A6000 + i9-12900KF, average frame against OpenGL with CPU frustum culling — [Kitware](https://kitware.com/webgpu-occlusion-culling-in-vtk) [independent; page date not captured]:

| Triangles | OpenGL + CPU frustum | GPU occlusion + frustum |
|---|---|---|
| 10 M | 1.7 ms | 2.1 ms (slower) |
| 39 M | 2.6 ms | 3.4 ms (slower) |
| 74 M | 5.4 ms | 5.3 ms (even) |
| 155 M | 13.0 ms | 9.0 ms (1.44x) |
| 624 M | 55.9 ms | 30.5 ms (1.83x) |

- Bevy 0.16 calls its two-phase culling experimental: precision bugs can hide visible meshes, and it can be slower on small scenes or cheap shading — [Bevy 0.16](https://bevy.org/news/bevy-0-16/). It cut drawn meshes from 1,591 to 585 in a zoomed-out Bistro but did not reduce per-mesh CPU cost. The non-power-of-two depth downsample is the source of rare errors — [Bevy PR 17413](https://github.com/bevyengine/bevy/pull/17413) [author]
- On tile-based mobile GPUs the split render pass alone costs over 0.5 ms — [Vulkanised 2026, Devsh](https://vulkan.org/user/pages/09.events/vulkanised-2026/1415-Lucas-Silva-DevshGraphicsProgramming.pptx.pdf)

**Shadow passes gain most**
- AC Unity culled 20-40% of triangles in the main view for under 10% of geometry time, but 30-80% of *shadow* triangles — [SIGGRAPH 2015](https://advances.realtimerendering.com/s2015/aaltonenhaar_siggraph2015_combined_final_footer_220dpi.pdf) [author, old]

**Backface cone culling (drop a whole cluster when all its triangles face away)**
- Triangles removed by one cone per 124-triangle cluster: 25-28% on dense smooth meshes, only 7.7% on Sponza and 4.2% on Lumberyard Interior — [zeux 2023](https://zeux.io/2023/04/28/triangle-backface-culling/) [independent]
- RTX 4070 Ti, "kitten" scene, 64-triangle meshlets, mesh shaders — same source:

| Method | With LOD (106.1 M tris) | No LOD (729.8 M tris) |
|---|---|---|
| No culling | 8.38 ms | 55.20 ms |
| Cone only | 7.25 ms | 45.88 ms |
| Per-triangle only | 7.63 ms | 46.32 ms |
| Cone + per-triangle | 6.96 ms | 40.07 ms |

**Per-triangle and small-primitive culling (drop triangles that face away or miss every pixel centre)**
- GDC 2016, 443,429 triangles at 1080p, 78% culled overall. Inclusive share by test: backface 46%, depth 20%, small 8%, frustum 4% — [Wihlidal, Frostbite](https://www.slideshare.net/slideshow/optimizing-the-graphics-pipeline-with-compute-gdc-2016/59747720) [author, old]
- Timing, no tessellation, base to culled total: PS4 4.56 to 3.89 ms (3.80 async); Xbox One 5.47 to 4.78 ms (4.56 async); Fury X 0.79 to 0.53 ms (0.47 async) — same source
- It is counterproductive on tile-based mobile GPUs because it repeats the binning work — [Vulkanised 2026, Devsh](https://vulkan.org/user/pages/09.events/vulkanised-2026/1415-Lucas-Silva-DevshGraphicsProgramming.pptx.pdf)

**Software occlusion (rasterise a few big occluders on the CPU)**
- Intel's Masked Occlusion Culling (HPG 2016) claims 3x faster than previous work while culling 98% of what a full-resolution depth buffer would. Its published code may not match the paper's speed — [Intel](https://intel.com/content/www/us/en/developer/articles/technical/masked-software-occlusion-culling.html) [vendor, 2016]
- Godot uses hand-placed or baked occluder nodes and notes the gain depends on level design — [Godot 4.6 docs](https://docs.godotengine.org/en/4.6/tutorials/performance/optimizing_3d_performance.html) [search summary]

### Inferences
- **LOD outranks fine culling.** In zeux's table, LOD took the scene from 55.2 to 8.38 ms (6.6x). The best culling on top gained only another 17% with LOD, or 27% without.
- **Ranking by gain per unit of effort for this engine:**

| Rank | Technique | Cost to build | Pays off from (estimate) |
|---|---|---|---|
| 1 | CPU frustum culling, flat array, SIMD | days | any scene bigger than the view |
| 2 | Same culling per shadow cascade | hours after 1 | first shadow map |
| 3 | GPU compute frustum culling | 1-2 weeks incl. compute and storage buffers | ~50,000+ objects, or when CPU time is tight |
| 4 | Two-pass depth-pyramid occlusion | 1-2 weeks after 3 | dense interiors/cities, costly shading |
| 5 | Cluster cone + frustum + occlusion | with meshlets | tens of millions of triangles in view |
| 6 | Per-triangle/small-primitive | small once in a mesh shader | last few percent |
| - | CPU software occlusion | library integration | fallback when compute is unavailable |

- **Flat array before BVH.** At about 30 ns per object, 10,000 objects cost 0.3 ms and 100,000 about 3 ms single-threaded (linear extrapolation). A tidy structure-of-arrays loop or a few threads should cover this project. A BVH earns its upkeep when most objects are static or when other systems need spatial queries.
- **Depth convention matters.** This engine uses standard [0,1] depth, so the pyramid must keep the *maximum* (farthest) value: `VK_SAMPLER_REDUCTION_MODE_MAX`. vkguide's code uses MIN; copying it unchanged would cull wrongly. If the engine moves to reversed-Z, MIN becomes right.
- **Format gap.** The pyramid needs an R32F storage image, which the engine lacks (RGBA8, RGBA16F, D24S8 only). `samplerFilterMinmax` is on both GPUs. OpenGL can take the four-texel maximum in the shader.
- Two-pass occlusion needs the previous frame's visibility bits and camera matrices, and two draw passes into the same targets.

### Gaps
- No clean modern benchmark of flat SIMD against BVH against octree for frustum queries at 100,000 to 1,000,000 objects.
- No desktop Vulkan before/after figure for two-pass occlusion alone. The best data is Xbox One (2015) and WebGPU.
- The HPG 2016 paper's absolute timings were not retrievable (403 and timeout).
- Small-primitive culling has no isolated timing on current GPUs. The 2016 absolute saving on Fury X was only 0.26 ms, so I would not assume it transfers.

---

## 3. Mesh and task shaders

### Takeaway
Mesh shaders replace the fixed vertex/index stage with a compute-like shader that outputs small triangle groups (meshlets). Alone they give a few percent up to about 2x; the real win is cheap cluster culling and LOD. They pay off with dense geometry. By my count from the November 2026 Steam survey, roughly 75% or more of users have capable GPUs, but this engine's second GPU (UHD 770) does not, so a vertex path must stay.

### Cited Findings

**Results**
- RTX 3090, 27 M-triangle scan, no rasterisation and no culling: vertex shader 1.8 ms, mesh shader 0.9 ms. Splitting the vertex version into 16-bit index chunks narrowed it to 1.1 against 0.8 ms — [NVIDIA, December 2020](https://developer.nvidia.com/blog/using-mesh-shaders-for-professional-graphics) [vendor, preliminary]
- Quadro RTX 6000, Rungholt scene: plain mesh shaders only 4-5% faster than vertex shaders; per-triangle culling added 0% at 4.5-pixel triangles and up to 31% at 0.26-pixel triangles — same source [vendor]
- NVIDIA says the traditional pipeline is already well optimised, so large wins are not guaranteed — same source
- A skinned-mesh test on an RTX 3050 Laptop: 27.1 to 32.8 FPS (+21%). Porting tessellation to task/mesh shaders *lost* about 76% — [Unterguggenberger](https://johannesugb.github.io/gpu-programming/mesh-shaders-for-tessellation) [independent, search summary]
- Alan Wake 2 (2023) uses a fully GPU-driven pipeline with occlusion down to a single pixel, and Remedy says it adds geometry without giving up performance, but publishes no timings — [Remedy](https://remedygames.com/article/how-northlight-makes-alan-wake-2-shine) [author, search summary]
- Uplift figures of 250-700% for mesh over vertex circulate from a [TechPowerUp forum post](https://techpowerup.com/forums/goto/post?id=5130942). I could not trace a method. **Do not use them.**

**Meshlet size advice**

| Source | Vertices / triangles | Note |
|---|---|---|
| [NVIDIA](https://developer.nvidia.com/blog/advanced-api-performance-mesh-shaders/) | 64 / 126, or 40 / 84 | task payload under 108 bytes, at most 236 |
| [AMD](https://gpuopen.com/learn/mesh_shaders/mesh_shaders-optimization_and_best_practices/) | 128 / 256; 64 / 126 similar | thread group 128; 32-64 meshlets per task group |
| [zeux 2023](https://zeux.io/2023/01/16/meshlet-size-tradeoffs/) | 64 / 84 default, 64 / 126 fine | 64/84 may be suboptimal on AMD |
| [meshoptimizer README](https://raw.githubusercontent.com/zeux/meshoptimizer/master/README.md) | 64 / 126 NVIDIA; 64 / 96 as practical; 64/64 or 128/128 on older AMD | cone weight about 0.25 if cone culling is used |

- Trade-off: occlusion culling efficiency fell from about 80% at 64 triangles to about 66% at 256; backface from 14% to 3% — [zeux 2023](https://zeux.io/2023/01/16/meshlet-size-tradeoffs/) [independent, artificial scene]
- Vertex duplication on a 70k-triangle bunny: 4.13x unoptimised, 1.40x cache-optimised, 1.24x with 128/256 meshlets — [AMD](https://gpuopen.com/learn/mesh_shaders/mesh_shaders-optimization_and_best_practices/) [vendor]

**When they lose**
- Draws of only a few meshlets: task shader overhead is not worth it — [NVIDIA 2020](https://developer.nvidia.com/blog/using-mesh-shaders-for-professional-graphics)
- Many vertex attributes, large groupshared memory, or task shaders that launch little work — [AMD](https://gpuopen.com/learn/mesh_shaders/mesh_shaders-optimization_and_best_practices/)
- Emulating the fixed pipeline, or rebuilding meshlets each frame; bake them offline — [NVIDIA](https://developer.nvidia.com/blog/advanced-api-performance-mesh-shaders/)
- In NVIDIA's own sample, double-sided materials are much slower with `VK_EXT_mesh_shader` than with the NV extension — [vk_lod_clusters](https://github.com/nvpro-samples/vk_lod_clusters)

**Coverage, 2026**
- Steam survey, November 2026, lists GPUs by name but not mesh-shader support — [Steam](https://store.steampowered.com/hwsurvey/videocard/)
- Vulkan hardware database: `VK_EXT_mesh_shader` on 48.42% of Windows and 47.36% of Linux devices, 6.1% Android, 22.67% macOS — [gpuinfo, December 2026](https://vulkan.gpuinfo.org/displayextensiondetail.php?extension=VK_EXT_mesh_shader). This counts distinct device entries, old ones included, not users — [Willems](https://saschawillems.de/blog/2024/02/25/improving-filtering-for-the-vulkan-hardware-database/) [search summary]
- OpenGL: `GL_EXT_mesh_shader` entered the registry in October 2025, led by an AMD engineer. Mesa ships it (Zink, then RadeonSI for GFX10.3+ in Mesa 26.0) — [Phoronix](https://phoronix.com/news/llvmpipe-mesh-shaders) [search summary]

### Inferences
- **Steam estimate.** I summed the named GPUs in the November 2026 table. NVIDIA RTX and GTX 16-series, Radeon RX 6000/7000/9000, Radeon 780M and Intel Arc total **74.8%** of users. Clearly incapable named GPUs total 12.9%; unnamed "AMD Radeon Graphics"/"Intel Graphics" 3.8%; "Other" 8.5%. So 74.8% is a lower bound. Without GTX 16-series it is 69.1%. The capability mapping is mine.
- For this engine, meshlets are useful before mesh shaders: the same meshlet data can feed a compute pass that writes a culled index buffer, which works on UHD 770 and in OpenGL 4.5.
- Vulkan needs `VK_EXT_mesh_shader` with `meshShader` and `taskShader`. It is not core in 1.3. Treat OpenGL mesh shaders as unavailable on Windows; I found no confirmation of driver support there.
- Rough complexity: 2-4 weeks on top of a working indirect + storage-buffer renderer, including offline meshlet building with meshoptimizer.

### Gaps
- No controlled comparison across NVIDIA, AMD and Intel Arc of mesh against vertex pipelines in 2024-2026.
- No published before/after timing from Remedy.

---

## 4. Level of detail: discrete, cross-fade, impostors, continuous cluster LOD, software rasterisation

### Takeaway
Automatic discrete LODs from meshoptimizer, chosen by screen-space error, are the best geometry gain available to this project. Continuous cluster LOD (Nanite-style) is now reachable through open code, but it only wins with very dense source meshes, tens to hundreds of millions of triangles in view, and it is still experimental in Bevy after two years.

### Cited Findings

**Discrete LOD (several simplified copies; pick one by size on screen)**
- meshoptimizer simplification reports its error, which can be converted to object space and projected to pixels for selection. Building each LOD from the previous one gives smoother transitions; accumulate the errors. All LODs can share one vertex buffer, ordered coarse to fine — [meshoptimizer README](https://raw.githubusercontent.com/zeux/meshoptimizer/master/README.md)
- Quality options: attribute-aware mode (normals weight about 1, UVs 10-100); permissive mode collapses across UV/normal seams; `simplifyWithUpdate` moves vertices; "sloppy" ignores topology and looks worse — same source
- meshoptimizer 1.0 shipped December 2025 — [zeux](https://zeux.io/2025/12/09/meshoptimizer-v1/)
- Godot does this automatically on import with the same library. Default threshold is 1 pixel, "tuned to look perceptually lossless". Selection accounts for FOV and resolution. Skinned meshes can break, and all instances in one MultiMesh share a LOD — [Godot 4.8 docs](https://docs.godotengine.org/en/4.8/tutorials/3d/mesh_lod.html)
- Measured effect of LOD: 729.8 M to 106.1 M triangles and 55.2 to 8.38 ms on an RTX 4070 Ti — [zeux 2023](https://zeux.io/2023/04/28/triangle-backface-culling/) [independent; very dense scene]

**Cross-fade / dithering (blend two LODs by discarding alternate pixels)**
- Bevy 0.14 visibility ranges fade between LODs with dithering, per view — [Bevy 0.14](https://bevy.org/news/bevy-0-14/)
- `discard` weakens early depth rejection when depth writes are on: about 582,000 shader invocations in one test where plain opaque took 440,640 — [Pettineo, April 2025](https://therealmjp.github.io/posts/to-earlyz-or-not-to-earlyz) [independent]

**Impostors (replace a distant object by a textured quad)**
- Octahedral impostors store views from many directions in one atlas. A hemisphere of views suits foliage better than a full sphere — [Godot Octahedral Impostors](https://github.com/SIsilicon/Godot-Octahedral-Impostors) [search summary]
- An academic paper reports a significant speedup and *less* temporal aliasing than the original mesh; parallax correction adds pixel cost — [ACM 2021](https://dx.doi.org/10.1145%2F3489849.3489865) [independent, search summary; no numbers seen]

**Continuous cluster LOD (Nanite-style)**
- How it works: split a mesh into clusters of up to 128 triangles, group neighbours, simplify each group, repeat into a graph. At run time the GPU picks clusters whose error is under one pixel, so detail varies *within* a mesh without cracks — [zeux 2025](https://zeux.io/2025/09/30/billions-of-triangles-in-minutes/)
- Build cost: 1.64 B unique triangles in 2 m 35 s on Linux (2 m 38 s Windows) on a 16-core Ryzen 7950X, down from about 9 minutes — same source [author]
- Run time: that scene (18.9 B with instancing) at **16 ms rasterised on a GeForce 3050**, about 2 GB geometry pool, using NVIDIA's sample. The cache file was 62 GB — same source [author; resolution not captured]
- Bevy 0.17 (2025), RTX 4070: 130,000 dragons (115 B triangles) in 3.5 ms; over 1 M instances in 4.5 ms; a small 1,300-instance scene fell from 2.2 to 1.3 ms — [Bevy 0.17](https://bevy.org/news/bevy-0-17/) [author; resolution not given]
- Bevy 0.15 on an RTX 3080 at 2240x1260: 3,375 bunnies in 0.93 ms (4.97 ms before software raster and better LODs); 847 cliffs in 2.32 ms with 1.27 ms of that in culling — [jms55, November 2024](https://jms55.github.io/posts/2024-11-14-virtual-geometry-bevy-0-15) [author]

**Costs and limits**
- Bevy's docs (0.20.1): much higher base overhead; *slower and more memory* than the normal renderer with little geometry; needs 64-bit texture atomics; Vulkan and Metal only; no MSAA — [bevy_pbr](https://docs.rs/bevy_pbr/latest/src/bevy_pbr/meshlet/mod.rs.html)
- First shipped in Bevy 0.14 (2024). Still experimental in September 2025, with no streaming and known culling bugs — [jms55](https://jms55.github.io/posts/2025-09-03-bevy-fifth-birthday). The current docs still list it under an `experimental` module path — [docs.rs](https://docs.rs/bevy/latest/bevy/pbr/experimental/meshlet/graph/index.html) [seen as a URL in search results only]
- Nanite: opaque and masked materials only; no morph targets, forward rendering, MSAA or VR stereo; limit of 16 M instances — [Epic docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-virtualized-geometry-in-unreal-engine)
- **Disagreement**: Epic says to enable Nanite "wherever possible" (same page, [vendor], no timings). Forum tests on an RTX 3060 at 1080p report 5.5 ms with Nanite against 3.4 ms without for a 6 M-triangle scene, and a base cost near 0.54 ms — [Unreal forum thread](https://forums.unrealengine.com/t/nanite-performance-is-not-better-than-overdraw-focused-lods-test-results-epics-documentation-is-dangering-optimization/1263218/404) [independent anecdotes, search summary, partly editor builds]

**Software rasterisation (draw tiny triangles in compute)**
- Why: hardware shades in 2x2 pixel blocks and handles few tiny triangles per clock, so pixel-sized triangles waste work. In the 2021 UE5 demo frame, over 90% of geometry went through compute — [Lopez, A Macro View of Nanite](https://www.elopezr.com/a-macro-view-of-nanite/) [independent]
- Nanite's reported gain is about 3x over hardware, as cited by [CuRast, April 2026](https://arxiv.org/html/2604.21749v1). Bevy's author notes other projects see only 10-20% over *mesh shaders* in most scenes — [jms55 2024](https://jms55.github.io/posts/2024-11-14-virtual-geometry-bevy-0-15)
- CuRast (TU Wien, CUDA, RTX 4070/4090/5090): 2-5x faster than Vulkan hardware for unique dense geometry, up to 12x instanced. But hardware is **7-13x faster on Sponza (262k triangles)** and about 4x faster on a 1 M-triangle mesh — [arXiv 2604.21749](https://arxiv.org/html/2604.21749v1) [independent]

**Open implementations**

| Project | State | Useful for |
|---|---|---|
| [meshoptimizer `clusterlod.h`](https://raw.githubusercontent.com/zeux/meshoptimizer/master/demo/clusterlod.h) | single header; lacks the run-time hierarchy and streaming | building the cluster graph |
| [niagara](https://github.com/zeux/niagara) | Vulkan 1.4 teaching renderer; draw count, depth pyramid, task/mesh shading, LOD | the closest model for this engine |
| [vk_lod_clusters](https://github.com/nvpro-samples/vk_lod_clusters) | NVIDIA sample; streaming, software raster, two-pass culling | full reference; ray tracing part is NVIDIA-only |
| [Bevy meshlet](https://docs.rs/bevy_pbr/latest/src/bevy_pbr/meshlet/mod.rs.html) | experimental, in engine | readable compute-only version |

### Inferences
- **When cluster LOD is worthwhile [inference]**: source meshes above roughly 0.5-1 M triangles each, *and* more than about 50-100 M triangles left in view after discrete LOD and culling, *and* mostly opaque static geometry. Kitware's crossover (about 75-100 M), CuRast's Sponza result and Bevy's own warning all point this way. glTF assets of 5k-100k triangles are the wrong case.
- UHD 770 lacks 64-bit image atomics, so the usual one-pass software rasteriser will not run there.
- Dithered cross-fade costs twice during the fade: both LODs are drawn, and `discard` hurts early depth. Keep fade bands short, add hysteresis, and use a separate pipeline so ordinary opaque draws stay discard-free. With a 1-pixel error threshold, plain switching may be enough, which is what Godot's docs describe.
- Impostors suit vegetation beyond roughly 50-100 m or a few dozen pixels in height, where simplification destroys leaves. They need capture tooling and an atlas, so defer them.
- Complexity: discrete LOD about a week, since the meshes just get extra index ranges. Cluster LOD: months to production quality.

### Gaps
- Nanite's own per-pass timings (SIGGRAPH 2021) were not retrievable; the PDF exceeds the tool's size limit. I do not quote any.
- No measured cost for dithered cross-fade or octahedral impostors.
- The Unreal forum figures could not be verified; the post I opened had its numbers in images.

---

## 5. Work graphs, mesh nodes and device-generated commands

### Takeaway
Neither belongs in this engine now. Work graphs have no cross-vendor Vulkan extension, and mesh nodes are still "proposed" in Microsoft's own spec dated February 2026. `VK_EXT_device_generated_commands` is real and shipping, but it solves a problem (GPU-chosen pipelines) this engine does not have.

### Cited Findings

**Work graphs (shaders that launch other shaders on the GPU, no CPU round trip)**
- AMD demo: ExecuteIndirect took **1.64x** as long as work graphs with mesh nodes. RX 7900 XTX, pre-release driver, 15 March 2024, 13 M triangles and 6,600 draws per frame. AMD labels it "super early numbers" — [AMD GPUOpen](https://gpuopen.com/learn/gdc-2024-workgraphs-drawcalls/) [vendor, one procedural demo]
- Press reported this as "64% faster". That is the same number read the other way: 1.64x means about 39% less time — [Tom's Hardware](https://www.tomshardware.com/pc-components/gpus/amd-shows-off-dx12-related-rendering-advances-that-make-game-engines-more-efficient-and-less-dependent-on-the-cpu) [search summary]
- NVIDIA case study, deferred lighting, RTX 4090, 1080p: 0.80-0.95 ms with a work graph against 0.98 ms with an uber shader. Overhead can cancel the gain — [NVIDIA](https://developer.nvidia.com/blog/work-graphs-in-direct3d-12-a-case-study-of-deferred-shading/) [vendor]
- Vulkan: only AMD's experimental `VK_AMDX_shader_enqueue`, with mesh nodes added October 2024. AMD hopes for an EXT/KHR version, no date — [AMD GPUOpen](https://gpuopen.com/learn/gpu-workgraphs-mesh-nodes-vulkan/) [vendor]
- D3D12 spec v1.012, 4 February 2026: graphics nodes "aren't supported yet"; draw nodes were cut in favour of trying mesh nodes only. It says ExecuteIndirect may remain the better fit for some work — [Microsoft DirectX-Specs](https://microsoft.github.io/DirectX-Specs/d3d/WorkGraphs.html)
- The Vulkan Roadmap 2026 milestone does not mention work graphs — [Phoronix, January 2026](https://phoronix.com/news/vulkan-roadmap-2026) [search summary]

**Device-generated commands (the GPU writes a command stream that can also change shaders, buffers and push constants)**
- Each sequence can switch shaders from a set, change push constants, vertex and index buffers, then draw, dispatch or launch mesh tasks. Other pipeline state cannot change, and a preprocess buffer may be needed — [Khronos proposal](https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_device_generated_commands.html)
- Released with Vulkan 1.3.296 (2024) — [Phoronix](https://phoronix.com/news/Vulkan-1.3.296-Released). RADV supports AMD GFX8 and newer — [Phoronix](https://phoronix.com/news/RADV-VK-EXT-DGC). AMD's Windows driver added it in 25.8.1, August 2025 — [AMD](https://www.amd.com/en/support/kb/release-notes/rn-rad-win-vulkan) [all search summaries]
- Coverage in the Vulkan database: 42.67% Windows, 57.01% Linux, 0.2% Android — [gpuinfo, December 2026](https://vulkan.gpuinfo.org/displayextensiondetail.php?extension=VK_EXT_device_generated_commands) (device entries, not users)

### Inferences
- The RTX 4050 exposes device-generated commands; UHD 770 does not. Neither development GPU exposes the work graphs extension, so it cannot even be tried here.
- With bindless materials and few pipelines, one indirect-count draw per pipeline does the same job without the extension. It becomes interesting only with hundreds of pipelines and GPU-decided visibility for each.

### Gaps
- No independent benchmark of either feature, and no performance figures at all for `VK_EXT_device_generated_commands`.
- Whether the industry is moving away from work graphs is unclear. A [vulkan.org news item](https://vulkan.org/news) (9 September, year not shown) points to a Khronos president interview about "what the industry have decided around Work Graphs and work lists", but its text does not give the decision.

---

## 6. Sorting for state changes against front-to-back, and draw compaction

### Takeaway
Sort opaque draws by pipeline, then material, then coarse depth buckets front to back; sort transparent draws strictly back to front. Once materials are indexed instead of bound, state sorting mostly disappears and depth order (or a depth prepass) becomes the better use of the key.

### Cited Findings
- Reversing draw order in a test scene cut pixel shader runs from 648,000 to 440,640 (32%) — [Pettineo, April 2025](https://therealmjp.github.io/posts/to-earlyz-or-not-to-earlyz) [independent, small synthetic scene]
- `discard`, writing depth from the shader, and storage writes weaken or disable early depth rejection. Draw non-alpha-tested opaques first, or do a depth prepass then an EQUAL-depth pass — same source
- Sorting whole *clusters* by depth on the GPU gave a gain similar to a depth prepass — [SIGGRAPH 2015](https://advances.realtimerendering.com/s2015/aaltonenhaar_siggraph2015_combined_final_footer_220dpi.pdf) [author, old]
- A depth prepass avoids shading hidden pixels but still pays full vertex cost for hidden objects — [Bevy 0.16](https://bevy.org/news/bevy-0-16/)
- Object-level sorting cannot fix an object overlapping itself; developers in older threads call the gain from front-to-back usually small — [Khronos forum](https://community.khronos.org/t/state-changes-vs-front-to-back-and-other-stuff/40400) [independent opinion, old, search summary]
- **Compaction**: group objects into contiguous runs sharing mesh and material, one indirect command per run; culling then only raises the instance count of the run — [vkguide](https://vkguide.dev/docs/gpudriven/draw_indirect/)
- Compaction with one atomic: pack instance count and running triangle count into a single 32-bit counter, then binary-search it when writing the index buffer. A naive search took up to 10 ms for about 12,000 triangles on Quest and about 0.115 ms after subgroup optimisation — [Vulkanised 2026, Devsh](https://vulkan.org/user/pages/09.events/vulkanised-2026/1415-Lucas-Silva-DevshGraphicsProgramming.pptx.pdf) [independent; the unit symbol was lost in text extraction, read as microseconds]

### Inferences
- Suggested 64-bit key for the first renderer: pass (4 bits), pipeline (12), material (16), mesh (16), depth bucket (16). Mesh *before* depth makes equal meshes adjacent, so the instancing rung falls out of the same sort. Put depth first when shading is expensive and overdraw is measured above about 2-3x.
- Radix-sorting 10,000-100,000 such keys should be a fraction of a millisecond to a few milliseconds on the i5-12450HX. Unmeasured.
- Vulkan state changes are cheap only if descriptors are cached. In this engine today, every bind allocates and writes a set, so material sorting would show an unusually large gain until that is fixed.

### Gaps
- No modern controlled comparison of state sort, depth sort and depth prepass on the same scene.

---

## 7. A ladder for this engine: from one draw per object to fully GPU-driven

### Takeaway
Rungs 0 to 3 are clearly right for a student-scale engine and work on both backends and both GPUs. Rung 4 (GPU culling) is a sensible stretch goal. Rungs 5 to 7 are learning projects: justify them with measurements, not expectation.

### Cited Findings
- The strongest evidence that two-draw, GPU-culled submission scales is 250,000 moving objects in 2.3 ms GPU and 0.2 ms CPU on an Xbox One, in DirectX 11, without MDI or mesh shaders — [SIGGRAPH 2015](https://advances.realtimerendering.com/s2015/aaltonenhaar_siggraph2015_combined_final_footer_220dpi.pdf)
- The strongest evidence against starting there: GPU culling lost to OpenGL with CPU culling below about 75 M triangles — [Kitware](https://kitware.com/webgpu-occlusion-culling-in-vtk) — and GPU-driven submission cost 3-18% before culling paid it back on Quest — [Devsh 2026](https://vulkan.org/user/pages/09.events/vulkanised-2026/1415-Lucas-Silva-DevshGraphicsProgramming.pptx.pdf)
- Bevy keeps GPU-driven drawing Vulkan-only and leaves OpenGL on a simpler path — [Bevy 0.16](https://bevy.org/news/bevy-0-16/)

### Inferences
All thresholds are estimates from the evidence above, not measurements of this engine.

| Rung | What | Starts to pay at | Vulkan 1.3 needs | OpenGL 4.5 needs | Effort |
|---|---|---|---|---|---|
| 0 | One draw per object, sorted; transforms in one buffer; cached descriptor sets; no `glGet*` per list; pipeline cache | always | nothing new | nothing new | days |
| 1 | CPU frustum culling (camera and each shadow cascade) + discrete LOD from meshoptimizer | ~500 objects, or ~1 M triangles on UHD 770 | nothing new | nothing new | 1-2 weeks |
| 2 | Instancing from the sorted list | ~10+ visible copies of a mesh, ~1,000+ draws; meshes over ~256 vertices | storage buffer or per-instance attributes | base instance (4.2), SSBO (4.3) | ~1 week |
| 3 | Shared vertex/index buffers, indexed materials, MDI with CPU-written commands | ~5,000+ visible draws of different meshes on OpenGL, ~20,000+ on Vulkan | `multiDrawIndirect`, `drawIndirectFirstInstance`, `shaderDrawParameters`, descriptor indexing | MDI (4.3), persistent mapping (4.4), base-instance attribute for the ID; texture arrays | 2-4 weeks |
| 4 | Compute frustum culling + LOD choice, indirect count | ~50,000+ objects | compute, `drawIndirectCount` | compute and SSBO (4.3); count needs the ARB extension or 4.6, else zero instances | 2-3 weeks |
| 5 | Two-pass depth-pyramid occlusion | rung 4 *and* over half the scene usually hidden | `samplerFilterMinmax`, R32F storage image | compute; manual 4-texel max | 1-2 weeks |
| 6 | Meshlets: cluster culling through mesh shaders, or compute-written index buffer as fallback | ~20-50 M+ triangles in view after LOD | `VK_EXT_mesh_shader`; not on UHD 770 | compute fallback only | 3-6 weeks |
| 7 | Continuous cluster LOD, software raster, streaming | source meshes ~0.5-1 M+ triangles, 50-100 M+ in view | 64-bit atomics; not on UHD 770 | no | months |
| 8 | Work graphs / device-generated commands | not justified | not portable | no | skip |

- **Triangle budget sanity check.** The Quadro RTX 3000 in vkperf managed about 4.1 G simple triangles/s, or 16 M triangles in a 4 ms geometry budget. zeux's RTX 4070 Ti ran about 12.7 G/s. An RTX 4050 Laptop should sit between; UHD 770 far below. Below about 10 M visible triangles on the RTX 4050, rungs 6-7 have little to win.
- **Order of value**: descriptor caching, frustum culling, LOD, instancing, then MDI. The roadmap's "measurement phase, then instancing" order is right; put LOD and frustum culling before or beside instancing.
- **Keep OpenGL at rung 3.** Past that, let Vulkan lead. This matches Bevy's split and avoids writing two versions of the hard parts.
- **Prepare now, cheaply**: 32-bit indices into global transform and material arrays instead of per-draw bindings; one large vertex and index buffer per vertex format; bounding sphere and AABB stored per mesh at import; LOD ranges and errors in the mesh asset. These make rungs 2-6 additions, not rewrites.
- **Object-ID picking** fits this design: the per-object index that instancing and MDI already need is the picking ID.

### Gaps
- None of these thresholds have been measured on the RTX 4050 Laptop or UHD 770. A stress scene (1k/10k/100k cubes, then one 100k-triangle mesh repeated) with CPU and GPU timestamps should come before rung 2.
- OpenGL 4.4 persistent mapping and the 4.3 SSBO/compute versions in the table are from general API knowledge, not from a page fetched for these notes.
