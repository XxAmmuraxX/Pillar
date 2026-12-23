# New real-time rendering research, 2024 to December 2026

Research date: 22 December 2026. Scope: what is new and what a small OpenGL 4.5 / Vulkan 1.3 engine could use. Basic vertex packing, basic GPU culling, API best practice, classic lighting, texture formats and CPU work are covered by other notes.

**Source tags used on findings**
- [studio] = measured by a game studio on its own shipped or shipping engine.
- [vendor] = published by a GPU or platform vendor about its own technology. Treat as marketing until reproduced.
- [academic] = peer-reviewed paper or preprint, authors' own measurement.
- [independent] = no GPU-vendor or platform stake. Where the author is measuring their own tool, the line says so.
- [standards] = Khronos or Microsoft specification or status page.
- [secondary] = press or summary. The original could not be opened.

**Verdict words** (all verdicts are this researcher's inference, not a source's claim)
- USE NOW = low risk, runs on both dev GPUs, matches the planned engine.
- PLAN FOR = design so it can be added later.
- WATCH = promising, but not ready or not portable.
- IGNORE = wrong scale, wrong hardware, or shown not to pay off.

**Dev GPUs:** RTX 4050 Laptop 6 GB and Intel UHD 770. Statements about what these two GPUs support come from the project's own `engine_context.md` (vulkaninfo, 22 December 2026).

## 1. What did SIGGRAPH "Advances" 2024-2026 and HPG 2024-2026 contain that is about performance?

### Takeaway
The most useful results for a small engine are the cheap, fixed-cost ones: tile-based stochastic lights without ray tracing (HypeHype, 2025), voxel-based order-independent transparency (Activision, 2025), compute tessellation done once per frame (Meta, 2026), and software variable-rate shading (id Software, 2026). Most of the rest of 2025-2026 is ray tracing at a scale and hardware level this engine does not target.

### Cited Findings

**SIGGRAPH Advances 2024 (30 July 2024)** — [course page](https://advances.realtimerendering.com/s2024/index.html)
- Talks about performance: Tencent's adaptive LOD pipeline for GPU-driven mobile rendering; John Hable's variable-rate shading with a visibility buffer; EA Frostbite's GIBS surfel GI, targeting 60 fps on current consoles; Intel's concurrent binary trees (CBT) for large geometry. — [course page](https://advances.realtimerendering.com/s2024/index.html)
- [vendor] Intel's CBT talk (Benyoub, Dupuy) says its triangulation evaluates in under 0.2 ms on PlayStation 5-level hardware. — [course page](https://advances.realtimerendering.com/s2024/index.html)
- Activision released the Caldera production map as an OpenUSD data set for academic and non-commercial use. It is a possible stress-test scene, but not for a commercial product. — [course page](https://advances.realtimerendering.com/s2024/index.html)

**SIGGRAPH Advances 2025 (12 August 2025)** — [course page](https://advances.realtimerendering.com/s2025/index.html)
- [studio] **Stochastic tile-based lighting, HypeHype (Jarkko Lempiäinen).** Picks a few lights per screen tile instead of per pixel, then shades with a fixed number of samples. Shadows come from shadow maps, not ray tracing. The passes are pixel shaders today. Scene with 50 local lights in view, direct lighting cost only — [slides with notes](https://www.advances.realtimerendering.com/s2025/content/s2025_stb_lighting_v1.1_notes.pdf):

| | Adreno 610, $99 phone (745x360) | Adreno 830 (2256x1080) | RTX 4070 Laptop (3840x2259) |
|---|---|---|---|
| Sun only | 1.76 ms | 0.17 ms | 0.12 ms |
| 50 lights, 1 sample per pixel | 3.25 ms | 0.68 ms | 0.58 ms |
| 50 lights, 4 samples per pixel | 7.71 ms | 1.34 ms | 1.08 ms |

- With 500 lights the first (big-tile) sampling pass still cost only 0.02 ms on all three devices. Stated limits: opaque G-buffer surfaces only, needs temporal anti-aliasing to hide noise, noise grows with the number of overlapping lights, and it was still work in progress. — [slides with notes](https://www.advances.realtimerendering.com/s2025/content/s2025_stb_lighting_v1.1_notes.pdf)
- [studio] **Adaptive voxel-based order-independent transparency, AVBOIT (Michal Drobot, Activision).** Transparent layers no longer need sorting. Extinction is splatted into a low-resolution volume, integrated, then used during normal drawing. Heavy smoke scene, total ms — [slides](https://advances.realtimerendering.com/s2025/content/AVBOIT_SIG2025_MDROBOT-final.pdf):

| Platform | No OIT | Weighted blended (WBOIT) | Moment-based (MBOIT) | AVBOIT | AVBOIT + culling |
|---|---|---|---|---|---|
| PS5, 4K | 4.4 | 5.908 | 5.705 | 5.667 | 4.967 |
| PS4, 1080p | 4.5 | 6.16 | 6.65 | 5.03 | not listed |
| GTX 1060, 1080p, cinematic test | 11.2 | not listed | not listed | 12.2 (RGB version) | not listed |

- [studio] The same talk rates the previous A-buffer approach in the engine at more than 2.5x the cost of no OIT, and calls 4K RGB "memory / performance prohibitive" for it. — [slides](https://advances.realtimerendering.com/s2025/content/AVBOIT_SIG2025_MDROBOT-final.pdf)
- [studio] **idTech 8 global illumination (Tiago Sousa, id Software).** Fully real-time GI in DOOM: The Dark Ages, using hardware ray tracing, a radiance cache and irradiance volumes. Whole GI cost in a heavy scene: Xbox Series S at 900p about 2.11 ms, Series X at 1440p about 1.9 ms, PS5 at 1440p about 2.05 ms, PS5 Pro at 1800p about 1.92 ms, PC with an RTX 4080 at 4K about 1.7 ms. Async compute cut Series X to about 1.4 ms and PS5 to about 1.55 ms. — [slides](https://advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- [studio] The upscale and denoise steps are about 40-57% of that cost, depending on platform, for example 0.65 + 0.208 ms out of 2.11 ms on Series S. — computed from the [slides](https://advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- Other 2025 talks: ray-traced GI in Assassin's Creed Shadows (Ubisoft), strand hair at 60 Hz in Indiana Jones (MachineGames), hybrid ReSTIR subsurface scattering (NVIDIA), MegaLights (Epic, see section 4). — [course page](https://advances.realtimerendering.com/s2025/index.html)

**SIGGRAPH Advances 2026 (21 July 2026)** — [course page](https://advances.realtimerendering.com/s2026/index.html)
- Talk list: ORCA, a radiance cache that lives only within one frame (EA SEED); the redesigned PSSR upscaler (Sony); variable-rate ray tracing in Call of Duty: Modern Warfare 4 (Infinity Ward); Smolder volumetrics in 007 First Light (IO Interactive); SLIM cloud-generated lightweight worlds (Roblox); adaptive tessellation and subdivision (John Hable, Meta). — [course page](https://advances.realtimerendering.com/s2026/index.html)
- [studio] **Adaptive compute tessellation (Hable, Meta).** Tessellates once in compute, then every pass draws the stored result. RTX 3070, per 1M triangles: one lit pass 0.36 ms against 0.50 ms for OpenSubdiv with hardware tessellation; lit pass plus four shadow passes 0.81 ms against 2.51 ms, about 3x. Adaptive mode used 30,526 triangles where fixed used 61,952 with no visible difference in solid shading. Geometry buffers take about 704 MB at the 16M-vertex/16M-triangle cap. — [slides](https://advances.realtimerendering.com/s2026/content/Adaptive%20Tessellation%20and%20Subdivision_7.pdf)
- [studio] The same talk could not test NVIDIA's RTX Mega Geometry SDK on that RTX 3070: "Not enough RAM (10GB minimum)". — [slides](https://advances.realtimerendering.com/s2026/content/Adaptive%20Tessellation%20and%20Subdivision_7.pdf)
- [vendor] Sony's PSSR rewrite went the other way from "more neural": closed-form steps were put back wherever possible and the network now only does pattern recognition. Sony reports lower runtime, memory and training cost, without figures. — [course page](https://advances.realtimerendering.com/s2026/index.html)
- [studio] The Modern Warfare 4 system keeps the total ray count constant per frame so GPU cost is stable, and moves rays to pixels that need them. No timings were found in readable form. — [course page](https://advances.realtimerendering.com/s2026/index.html)

**Source code and hardware for the course items.** The course pages link slides only; no source release was seen there for the HypeHype, AVBOIT, idTech 8 or Hable work. HypeHype's method and AVBOIT need no ray tracing. idTech 8 GI does. — [2025 page](https://advances.realtimerendering.com/s2025/index.html), [2026 page](https://advances.realtimerendering.com/s2026/index.html)

**Related studio result outside the course**
- [studio] **Variable-rate compute shaders in DOOM: The Dark Ages (Microsoft/id, 9 April 2026).** A software copy of variable-rate shading for compute passes. Saves about 1-2 ms in a 60 Hz title at about 85% dynamic resolution: deferred texturing up to 1 ms, G-buffer update about 0.4 ms, lighting about 0.8 ms. The heaviest passes commonly drop about 30%. The GPU is not named. — [Microsoft Game Dev](https://developer.microsoft.com/en-us/games/articles/2026/04/variable-rate-compute-shaders-doom-the-dark-ages/)

**High-Performance Graphics**
- **HPG 2024** (21 papers): best paper was AMD/Coburg's procedural generation with work graphs; second was AMD's H-PLOC BVH builder; third was Levien and Uguray's GPU stroke expansion. AMD's DGF format was also here. — [programme](https://www.highperformancegraphics.org/2024/program/), [awards](https://www.highperformancegraphics.org/2026/awards/)
- **HPG 2025** (19 papers): best paper Activision's spherical harmonic exponentials for glossy reflections; second real-time GPU tree generation; third Intel's neural block texture compression. Also collaborative texture filtering (NVIDIA) and "No More Shading Languages: Compiling C++ to Vulkan SPIR-V". — [paper list](https://kesen.realtimerendering.com/hpg2025Papers.htm), [awards](https://www.highperformancegraphics.org/2026/awards/)
- **HPG 2026** (17-19 July 2026, Los Angeles, 14 papers): best paper Compatibility-Guided Neighbor Selection for ReSTIR; second Memory-Efficient BVHs with Merged Nodes; tied third AMD's animated-geometry ray tracing and NVIDIA's path-traced foliage. Rasterisation had one session: Warnock vector graphics, software-rasterised hair, neural cloud shading. — [schedule](https://www.highperformancegraphics.org/2026/schedule/), [awards](https://www.highperformancegraphics.org/2026/awards/)

### Inferences

| Item | Verdict | Why |
|---|---|---|
| HypeHype stochastic tile lights | PLAN FOR | Needs no ray tracing and runs on a $99 phone GPU, so it suits UHD 770 class hardware. It does need a G-buffer and temporal anti-aliasing, which the engine lacks. Pick this over ReSTIR or MegaLights if many lights are ever wanted. |
| AVBOIT | PLAN FOR | Best published cost/quality for unsorted transparency, with a GTX 1060 number. The algorithm is only in slides. Needs compute and storage images. Until then, sorted blending stays cheapest. |
| Tessellate or skin once in compute, draw many times | PLAN FOR | The 3x saving comes from not repeating work in every shadow pass. The same rule applies to skinning. |
| Software variable-rate shading | WATCH | Only pays off after the engine has compute-based deferred shading. |
| idTech 8 GI | WATCH | Shows what good engineering achieves, but needs ray tracing, so never on UHD 770. |
| CBT terrain | IGNORE for now | For planet-scale terrain. |

### Gaps
- No timings could be read for the ORCA, Variable Rate Ray Tracing, Smolder, SLIM, MegaLights or Assassin's Creed Shadows decks. The files are over the 10 MB reading limit or rely on video.
- HPG papers whose results were not checked individually: merged-node BVHs, subtree-merged opacity micromaps, U-Net dispatch scheduling, implicit hair, neural clouds.
- No complete EGSR 2025 or 2026 programme was reviewed. I3D 2026 was checked by title only ([list](https://kesen.realtimerendering.com/i3d2026Papers.htm)).
- SIGGRAPH Asia 2026 (1-4 December 2026) papers exist, but no performance figures from it were found.

## 2. Geometry: Nanite, Mega Geometry, dense geometry formats, work graphs, procedural geometry

### Takeaway
Cluster-based level of detail is now a free, MIT-licensed, vendor-neutral building block (meshoptimizer's `clusterlod.h`). Independent tests show it only beats good instanced LODs at very high instance counts. Work graphs, the headline geometry idea of 2024, were frozen by Microsoft in late 2026.

### Cited Findings

**Nanite and its reality checks**
- [vendor] Unreal 5.7 introduced Nanite Foliage as Experimental: voxels for distant foliage, assemblies for storage, and skinning for wind. The 60 fps claim is Epic's goal, not a benchmark. — [Unreal news](https://www.unrealengine.com/news/unreal-engine-5-7-is-now-available), [80.lv](https://80.lv/articles/check-out-new-features-arriving-with-unreal-engine-5-7)
- [vendor] Unreal 5.8 (2026) lists "significantly improved" Nanite rasterisation and culling on handhelds, with no figures. — [UE 5.8 release notes](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-5-8-release-notes)
- [independent] **Nanite vs LOD on a Radeon 680M integrated GPU, UE 5.8.4, 1280x800 (2026).** Nanite has a fixed cost of about 1 ms GPU. With one object, LODs are faster (Nanite runs at 0.84-0.89x). With 8,192 separate actors Nanite is 1.46-3.06x faster, but the LOD path there is limited by CPU draw cost. When the same objects are drawn as one instanced component with an aggressive LOD chain (down to 64 triangles), **LODs beat Nanite in 38 of 40 cases, by up to 1.35x**, and tie in the other two. LOD popping was not measured. Single tester, single GPU. — [nanite-lod-bench](https://github.com/windystrife/nanite-lod-bench)

**Open cluster-LOD building blocks**
- [independent] meshoptimizer 1.0 (December 2025) added `clusterlod.h`, a single-header library that builds a Nanite-like cluster hierarchy. v1.1 (April 2026) added a meshlet codec and opacity micromap generation, v1.2 (June 2026) a BVH over the hierarchy, v1.3 (September 2026) voxel remeshing and border dilation for foliage. The page shows no years; they are inferred from surrounding posts. — [releases](https://github.com/zeux/meshoptimizer/releases)
- The meshlet codec decodes at 7-10 GB/s on modern desktop CPUs and over 150 GB/s on an RTX 5070 with the sample compute shader. — [releases](https://github.com/zeux/meshoptimizer/releases)
- [independent, author's own library] Arseny Kapoulkine (30 September 2025) processed NVIDIA's 1.64-billion-triangle Zorah scene with it in about 2.5-3 minutes on a Ryzen 7950X. The result ran in NVIDIA's `vk_lod_clusters` sample on a **GeForce RTX 3050 8 GB at 16 ms rasterised and 26 ms ray traced**, with about a 2 GB geometry pool. — [zeux.io](https://zeux.io/2025/09/30/billions-of-triangles-in-minutes/)
- meshoptimizer is MIT licensed. — [Khronos deck, Dec 2026](https://www.khronos.org/assets/uploads/developers/presentations/Khronos_Fast_Forward_SIGGRAPH_Asia_Kuala_Lumpur_Dec26.pdf)

**Ray tracing of dense geometry**
- [standards] **DirectX clustered geometry and partitioned TLAS**, preview 28 October 2026. This is the cross-vendor form of NVIDIA's Mega Geometry: clusters of up to 256 triangles that are built once and reused. Supported on all RTX GPUs, Radeon RX 9000, and Intel Arc B-series/recent Core Ultra. — [DirectX blog](https://devblogs.microsoft.com/directx/clas-ptlas-preview/)
- [vendor] Microsoft's sample on an RX 9070: structure build 788 ms down to 3.11 ms, memory 7,519 MiB down to 774 MiB. Microsoft itself warns that games should not expect these gains, and that tracing can be slower. — [DirectX blog](https://devblogs.microsoft.com/directx/clas-ptlas-preview/)
- [independent] The same sample on an RTX 5080 (November 2026): rebuild 720 ms to 1.0 ms, memory 4,716 MB to 267 MB, but ray dispatch rose from 1.8 to 2.0 ms. The gain is in building, not tracing. — [Wccftech reporting O. Doederlein](https://wccftech.com/nvidia-rtx-5080-sees-over-220x-fps-boost-with-new-directx-raytracing-technology-outpaces-rx-9070-xt-by-3-4x/)
- Vulkan has only vendor extensions for this: `VK_NV_cluster_acceleration_structure` and, new in December 2026, `VK_AMDX_multi_level_acceleration_structure`. No KHR or EXT version was found. — [NVIDIA](https://developer.nvidia.com/blog/nvidia-rtx-mega-geometry-now-available-with-new-vulkan-samples), [SDK 1.4.370 notes](https://vulkan.lunarg.com/doc/view/latest/windows/release_notes.html)
- [vendor] **AMD tetrahedral cages (HPG 2026).** Only a coarse cage around each plant is animated; the detailed mesh and its ray tracing data never change. About 500 million animated triangles per frame at over 60 fps, 1080p, RX 9070 XT, 25,000 plants. The 80 GB and 300 ms figures for the conventional method are AMD estimates. DXR samples and a C++ library were "in progress". — [GPUOpen, 22 July 2026](https://gpuopen.com/learn/ray-tracing-massive-amounts-animated-geometry/)
- Jon Peddie Research gives AMD's before/after as 80 GB to 1.7 GB and 300 ms to 3.3 ms. — [JPR](https://www.jonpeddie.com/news/amd-nvidia-rework-foliage-rendering/)
- [vendor] **NVIDIA path-traced forest (HPG 2026).** 60 million animated plants over 25 square km at 60 fps on an RTX 4090, rendered at 2560x1440 and upscaled to 4K. LOD preparation took about 70 s of CPU for 230 plant models. — [JPR](https://www.jonpeddie.com/news/amd-nvidia-rework-foliage-rendering/)

**Compressed geometry in hardware**
- [vendor] AMD's Dense Geometry Format packs up to 64 triangles in 128 bytes, about 5 bits per triangle for topology. Exploding-dragon test: 5.6 bytes per triangle static against 21.2 uncompressed; 7.0-15.0 when animated. — [GPUOpen, 23 Sept 2025](https://gpuopen.com/learn/animating-geometry-with-amd-dgf/)
- The Vulkan extension `VK_AMDX_dense_geometry_format` is provisional and not ratified. Samsung says it will implement it. — [GPUOpen](https://gpuopen.com/learn/dense-geometry-format-amd-vulkan-extension/)

**Work graphs and procedural geometry**
- [academic/vendor] **GPU tree generation (HPG 2025, Coburg and AMD).** Unique trees generated and drawn to the G-buffer every frame in 3.13 ms on an RX 7900 XTX. Needs D3D12 work graphs with mesh nodes. A scratch buffer of up to 1.5 GB is allocated. — [Eurographics library](https://diglib.eg.org/handle/10.2312/hpg20251168), [TechPowerUp](https://www.techpowerup.com/338260/amd-research-unveils-real-time-gpu-only-pipeline-for-fully-procedural-trees)
- [standards] **Microsoft removed work graph support from Shader Model 6.10**, in the compiler release of 30 November to 2 December 2026. — [DXC 1.10.2611 release notes](https://www.nuget.org/packages/Microsoft.Direct3D.DXC)
- [secondary] Existing work graphs still run, but are frozen at Shader Model 6.9. The reported reason is low game adoption. — [VideoCardz](https://videocardz.com/newz/microsoft-disables-work-graphs-in-shader-model-6-10-after-limited-game-adoption), [HardForum quoting the DirectX Discord](https://hardforum.com/threads/work-graphs-coming-to-a-directx-update-near-us-soon.2034080/)
- [standards] Microsoft's newer GPU-driven proposal is **Work Lists**: an extended ExecuteIndirect that can switch pipelines on the GPU. Spec v0.862 is dated 17 December 2026, and a preview "might be available sometime in 2027". — [Work Lists spec](https://microsoft.github.io/DirectX-Specs/d3d/WorkLists.html)
- [independent] MJP (7 September 2025): on RDNA 3, simple work graphs were easily beaten by an ExecuteIndirect equivalent; AMD's complex cases modestly won with less memory. — [Ten Years of D3D12](https://therealmjp.github.io/posts/ten-years-of-d3d12/)

**Mesh shaders on OpenGL**
- A cross-vendor `GL_EXT_mesh_shader` was added to the OpenGL registry in October 2025. Mesa supports it. No evidence was found that NVIDIA's driver does. — [Phoronix](https://www.phoronix.com/news/OpenGL-Mesh-Shader-Added), [NVIDIA forum](https://forums.developer.nvidia.com/t/gl-ext-mesh-shader-support/350412)

### Inferences

| Item | Verdict | Why |
|---|---|---|
| Instancing plus an aggressive discrete LOD chain | USE NOW | The best independent low-end test shows this beats Nanite on an integrated GPU. meshoptimizer builds the LODs. |
| meshoptimizer in the import step | USE NOW | MIT, active, covers LODs, meshlets, codec and OMM data. |
| `clusterlod.h` cluster LOD | PLAN FOR | Store meshlet-friendly data in the asset format. Build the runtime only if scenes reach thousands of dense meshes. |
| RTX Mega Geometry / NV cluster structures | IGNORE for now | Vendor-only in Vulkan and aimed at path tracing. Hable's 10 GB SDK minimum is above the RTX 4050's 6 GB. |
| Work graphs, mesh nodes, GPU tree generation | IGNORE | Not exposed on either dev GPU in Vulkan, and Microsoft has frozen the feature. |
| Dense Geometry Format | WATCH | Interesting for future AMD hardware only. |
| `GL_EXT_mesh_shader` | IGNORE | Keep advanced geometry Vulkan-only. |

### Gaps
- No RTX 4050 or UHD 770 measurement of any cluster-LOD renderer was found.
- The two sources disagree on memory for the GPU tree paper: "51 KB" and "55 KB" both appear in press.
- Tom's Hardware tested Mega Geometry in Alan Wake 2. The article body could not be read, and a search summary of it reported a cost rather than a saving, so no figure is given here.

## 3. Neural rendering: what is realistic without lock-in?

### Takeaway
December 2026 is when small in-shader networks became cross-vendor on paper: Shader Model 6.10 LinAlg went retail and Vulkan got a ratified `VK_EXT_cooperative_vector`. For this engine it is still a "watch" item, because UHD 770 has no such hardware and neural textures cost frame time to save memory the engine is not short of yet.

### Cited Findings

**Standards**
- [standards] `VK_EXT_cooperative_vector` is ratified, revision 1 dated 30 November 2026. Contributors are NVIDIA, Qualcomm, Imagination, Google and AMD. It needs Vulkan 1.2, or 1.1 plus the memory model extension. — [Vulkan reference](https://docs.vulkan.org/refpages/latest/refpages/source/VK_EXT_cooperative_vector.html)
- It is in the Vulkan SDK 1.4.370.0 of 15 December 2026, listed as optional and possibly not implemented by drivers. — [LunarG](https://vulkan.lunarg.com/doc/view/latest/windows/release_notes.html)
- [standards] Shader Model 6.10 with LinAlg shipped in Agility SDK 1.621 on 2 December 2026. AMD supports LinAlg only on RX 9000 and its workstation equivalents. — [GPUOpen](https://gpuopen.com/learn/amd-directx12-agility-sdk-december-2026/)
- `neural.slang`, a module for small networks in shaders, ships with the Slang compiler but is marked experimental. — [Khronos deck, Dec 2026](https://www.khronos.org/assets/uploads/developers/presentations/Khronos_Fast_Forward_SIGGRAPH_Asia_Kuala_Lumpur_Dec26.pdf)

**Neural texture compression**
- [vendor] NVIDIA RTXNTC is still v0.10.1 BETA. A 2K material goes from 12 MB as BCn to 2.5 MB. Sampling directly is "functional but very slow" on any Shader Model 6 GPU, and RTX 4000 or newer is recommended. A second mode decodes to BCn at load time, which works on much more hardware but saves only disk and transfer size. NVIDIA RTX SDKs licence, not open source. — [GitHub](https://github.com/NVIDIA-RTX/RTXNTC)
- [academic] On an RTX 4090, neural textures with stochastic filtering cost 1.15-1.92 ms against 0.49 ms for BC7 with trilinear filtering. — [Collaborative Texture Filtering, HPG 2025](https://arxiv.org/html/2506.17770v1)
- [secondary] A press test of the beta SDK put sampling at about 0.70-0.85 ms per frame at 1080p on an RTX 4060 (reported as a laptop part). — [inkl republishing a benchmark](https://www.inkl.com/news/benchmarking-nvidia-s-rtx-neural-texture-compression-tech-that-can-reduce-vram-usage-by-over-80)
- [vendor] Intel's TSNC SDK 1.0 was released under MIT on 11 December 2026. Three 4K textures: 40 MB as BCn becomes 20 MB (High) or 10.6 MB (Low). It has a plain-math fallback for Shader Model 6.2 GPUs. — [Intel](https://www.intel.com/content/www/us/en/developer/topic-technology/gamedev/tsnc.html), [Hardware Busters](https://hwbusters.com/news/intel-open-sources-tsnc-neural-texture-compression-and-it-runs-on-geforce-and-radeon-too/)
- [vendor] TSNC on a Panther Lake Arc B390 integrated GPU: 0.661 ns per pixel with plain math, 0.194 ns with matrix hardware. Quality loss is about 5% FLIP error (High) or 6-7% with visible artefacts in normal maps (Low). Scripts target Windows and D3D12; no Vulkan path is documented. — [Hardware Busters](https://hwbusters.com/news/intel-open-sources-tsnc-neural-texture-compression-and-it-runs-on-geforce-and-radeon-too/)
- [academic] Intel's earlier paper shows why matrix hardware matters: about 13 ms with plain math against 0.55 ms with cooperative vectors on an Arc B580 at 1080p. — [arXiv 2506.06040](https://arxiv.org/html/2506.06040v1)

**Upscalers**
- [vendor] **AMD FSR SDK 2.4** (28 October 2026) added Vulkan at parity with D3D12 for upscaling and frame generation. The machine-learning upscaler (4.1.2) runs only on Radeon RX 6000 or newer and recent Ryzen AI chips. Other GPUs get the older analytical FSR 3.1. — [GPUOpen](https://gpuopen.com/learn/amd-fsr-sdk-2-4-rx-6000-ryzen-apus/)
- [vendor] **DLSS 5** launched in September 2026 as "3D-guided neural rendering", for GeForce RTX 50 series only. — [NVIDIA](https://nvidia.com/en-us/geforce/news/dlss-5-3d-guided-neural-rendering/)
- [secondary] It lowers frame rate rather than raising it: NVIDIA's own figure is reported as a 50-60% average penalty. — attributed to [TechSpot](https://www.techspot.com/article/3169-nvidia-dlss-5-release/), page not readable
- [standards] Khronos is developing `VK_EXT_super_resolution`, one Vulkan interface in front of all vendors' upscalers. It is "coming soon", with no date. — [Khronos deck, Dec 2026](https://www.khronos.org/assets/uploads/developers/presentations/Khronos_Fast_Forward_SIGGRAPH_Asia_Kuala_Lumpur_Dec26.pdf)

### Inferences

| Item | Verdict | Why |
|---|---|---|
| Motion vectors, jitter and separate UI pass | PLAN FOR | Every upscaler needs these. Reserving them in the frame layout is cheap and vendor-neutral. |
| FSR 3.1 analytical upscaler (Vulkan) | PLAN FOR | The only route that covers both dev GPUs. Neither gets the ML version. |
| `VK_EXT_super_resolution` | WATCH | Would remove the need to integrate three SDKs. |
| Neural texture compression | WATCH | Ordinary BCn first: the engine is at uncompressed RGBA8, so BCn already gives 4-8x with no shader cost. Revisit after a Vulkan path and driver support exist. |
| Cooperative vectors, neural materials | WATCH | RTX 4050 only, and only through the NV extension until EXT drivers are confirmed. |
| DLSS 5 | IGNORE | Neither dev GPU can run it, and it costs performance. |

### Gaps
- No driver was confirmed to expose `VK_EXT_cooperative_vector` yet.
- The licence of FSR SDK 2.4 was not confirmed from a primary page.
- XeSS 3 status was not researched successfully.
- No independent full review of DLSS 5 was readable.

## 4. Many lights, global illumination and hardware ray tracing

### Takeaway
Good real-time GI now costs about 2 ms on consoles with ray tracing. Nothing found gives comparable 3D GI at that price without it. For 2D, holographic radiance cascades give full 2D GI at a fixed, scene-independent cost and are the most relevant GI result for this engine.

### Cited Findings

**2D and 3D radiance cascades**
- [academic] **Holographic radiance cascades (Freeman, Sannikov, Margel, 4 May 2025).** 2D GI that the authors call visually indistinguishable from the reference: 1.85 ms at 512x512 and 7.67 ms at 1024x1024 on an RTX 3080 Laptop. Cost is constant for a given resolution and does not depend on scene complexity. — [arXiv 2505.02041](https://arxiv.org/abs/2505.02041)
- [academic, via summary] **Split radiance cascades (Freeman, Sannikov, 22 July 2026)** extends this to true 3D: 11.5 ms on an RTX 3080 Laptop for one bounce in San Miguel, excluding G-buffer and shadow rays. Known faults: light leaks, blurred hard shadows, no sharp reflections. — [alphaXiv 2607.20384](https://www.alphaxiv.org/abs/2607.20384)

**Many lights**
- [vendor] MegaLights became production ready in Unreal 5.8. Skipping repeated rays to the same light saves about 0.3-1 ms on console. "Lumen Lite" (Beta) runs about twice as fast as Lumen High. — [Tom Looman, updated 27 Aug 2026](https://tomlooman.com/unreal-engine-5-8-performance-highlights/)
- [vendor] MegaLights requires hardware ray tracing. Its cost is roughly constant, and quality drops as lights per pixel rise. Heavy forward-shaded translucency can double the lighting cost. — [Epic docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/megalights-in-unreal-engine)
- [vendor] Arm (10 June 2026): about 195 shadowed lights on a 12-core Mali-G1 run at about 41 fps with MegaLights and about 8 fps with deferred shading. Arm changed engine source to do this; Epic's docs list mobile as unsupported. — [Arm](https://developer.arm.com/community/arm-community-blogs/b/mobile-graphics-and-gaming-blog/posts/lighting-at-scale-bringing-hundreds-of-dynamic-lights-to-mobile-with-unreal-megalights)

**ReSTIR**
- [vendor/academic] ReSTIR PT Enhanced (I3D 2026) is 2-3x faster than ReSTIR PT with lower error. — [NVIDIA Research](https://research.nvidia.com/labs/rtr/publication/lin2026restirptenhanced/)
- [vendor/academic] Compatibility-guided neighbour selection (HPG 2026 best paper) cuts error by 6-29% for 2-5% extra cost and is a drop-in change. — [NVIDIA Research](https://research.nvidia.com/labs/rtr/publication/junkins2026compatibility/)
- [independent] **Bevy 0.20 (8 October 2026) turned ReSTIR off by default** in its path-traced renderer, noting that enabling it "reduces performance". — [Bevy](https://bevy.org/news/bevy-0-20/)
- [independent] In Bevy 0.19, updating the whole world radiance cache cost 2.65 ms, and updating 40,000 random cells per frame cost 0.47 ms. The trade is slower reaction to light changes. GPU not stated. — [JMS55, 12 April 2026](https://jms55.github.io/posts/2026-04-12-solari-bevy-0-19)

**Ray tracing accelerators**
- [vendor] **Opacity micromaps** in Indiana Jones, RTX 5080, path tracing at 1080p internal: main trace pass 7.90 to 3.58 ms, sun shadows only 0.83 to 0.71 ms. Hardware-accelerated on RTX 40 and 50 through `VK_EXT_opacity_micromap`. Some micromaps took over 30 minutes to bake. — [NVIDIA, 15 May 2025](https://developer.nvidia.com/blog/path-tracing-optimizations-in-indiana-jones-opacity-micromaps-and-compaction-of-dynamic-blass)
- [standards] **Shader execution reordering** is now a multi-vendor, ratified Vulkan extension, `VK_EXT_ray_tracing_invocation_reorder`, dated 12 November 2025. — [Vulkan docs](https://docs.vulkan.org/refpages/latest/refpages/source/VK_EXT_ray_tracing_invocation_reorder.html)
- **SHaRC**, NVIDIA's spatial hash radiance cache, ships as shader source with an integration guide. — [integration guide](https://github.com/NVIDIAGameWorks/Spatial-Hash-Radiance-Cache/blob/main/docs/Integration.md)
- [vendor/academic] **Stochastic texture filtering with sample reuse (I3D 2025)** adds 0.04-0.14 ms per frame at 4K on an RTX 4090 and gives over 10 dB better quality when magnified. It needs wave operations, and is mainly useful for neural or procedural textures. — [arXiv 2504.05562](https://arxiv.org/html/2504.05562v1)

### Inferences

| Item | Verdict | Why |
|---|---|---|
| Holographic radiance cascades for the 2D lighting system | PLAN FOR | Fixed cost suits a 2D game. Half-resolution on an RTX 4050 looks feasible. UHD 770 probably needs 256x256 to 512x512 or the existing lights as a fallback. Must be measured. |
| Baked or probe-based GI for 3D | PLAN FOR | The only GI that works on UHD 770. |
| Ray-traced shadows or GI | WATCH | Optional RTX 4050 extra through ray query. Never a requirement. |
| MegaLights, ReSTIR, SHaRC, SER, OMM | IGNORE for now | All assume a ray-traced renderer. ReSTIR adds complexity that even Bevy now leaves off. |
| 3D radiance cascades | WATCH | 11.5 ms on a faster GPU than the RTX 4050 is too slow. |

### Gaps
- No per-effect ray tracing timings for an RTX 4050 were found. This has to be measured on the dev machine.
- A figure of 5.5 ms for 941 area lights on PS5 (MegaLights) appears in a [GitHub issue](https://github.com/Far-Beyond-Pulsar/Helio/issues/48) and could not be confirmed from Epic's slides.
- No new timings were found for DDGI, GI-1.x/Capsaicin or SHaRC. The SHaRC licence was not confirmed.
- No independent speed measurement of the EXT version of shader execution reordering was found.

## 5. Gaussian splatting: should a game engine care?

### Takeaway
The file format is now standard, so importing splats later is safe. Rendering them needs a strong GPU even at about half a million splats, so a small engine should not build this now.

### Cited Findings
- [standards] `KHR_gaussian_splatting` is listed as Ratified in the glTF registry. — [Khronos registry](https://github.com/KhronosGroup/glTF/blob/main/extensions/README.md)
- The date is reported as 3 September 2026, with no press release. — [radiancefields.com](https://radiancefields.com/platforms/the-khronos-group)
- [standards] Compression is separate and unfinished; several proposals compete. meshoptimizer's codec gives 4-8x on splats, and lossy formats 5-10x or more. glTF 2.1 is at Review Draft. — [Khronos deck, Dec 2026](https://www.khronos.org/assets/uploads/developers/presentations/Khronos_Fast_Forward_SIGGRAPH_Asia_Kuala_Lumpur_Dec26.pdf)
- [academic] Emulated GPU tiers at 1080p (April 2026): an RTX 3070 class GPU stays above 60 fps only below roughly 0.6-1 million splats, and an RTX 3050 class GPU reaches about 46 fps at 0.5 million. The authors say lower-tier results are optimistic, because the emulation left too much memory bandwidth. — [arXiv 2604.07177](https://arxiv.org/pdf/2604.07177)
- [academic] Rasterising took about 60% of frame time and sorting nearly 20% on a large city scene. — [FlashGS, arXiv 2408.07967](https://arxiv.org/pdf/2408.07967)
- [vendor] NVIDIA publishes an open Vulkan sample with GPU radix sort, CPU sort and per-stage timing. — [NVIDIA](https://developer.nvidia.com/blog/real-time-gpu-accelerated-gaussian-splatting-with-nvidia-designworks-sample-vk_gaussian_splatting/?ref=voxeldigest.com)

### Inferences
- **IGNORE as an engine feature. WATCH the glTF extension.** Splats have baked lighting, no simple collision and heavy overdraw, which fits scanned scenes and not a small game engine. UHD 770 is well below the weakest tier tested.
- A useful side effect: splats need a fast GPU sort and unsorted transparency, the same tools particles need.

### Gaps
- No measurement on an RTX 4050 Laptop or any Intel integrated GPU was found.
- Speed-ups for the 2026 papers "Warp-Level Culling" and "GRay" could not be read.

## 6. APIs: Vulkan, Slang, DirectX and the push for simpler graphics APIs

### Takeaway
There is no Vulkan 1.5 as of 22 December 2026. The next core version is aimed at usability and is meant to include descriptor heaps and shader objects. The engine's per-bind descriptor sets are exactly what the whole industry is moving away from.

### Cited Findings

**Vulkan**
- [standards] The current specification is 1.4.371, dated 10 December 2026. — [Vulkan spec](https://registry.khronos.org/vulkan/specs/latest/html/vkspec.html)
- [standards] Khronos describes the "Next Core" as usability-focused and "aiming to include" descriptor heaps and shader objects. No version number or date is given. — [Khronos deck, Dec 2026](https://www.khronos.org/assets/uploads/developers/presentations/Khronos_Fast_Forward_SIGGRAPH_Asia_Kuala_Lumpur_Dec26.pdf)
- [standards] **Roadmap 2026** (23 January 2026) makes variable-rate shading, host image copies, compute derivatives and shader clock mandatory for higher-end devices, and raises descriptor limits. — [Khronos](https://www.khronos.org/blog/vulkan-introduces-roadmap-2026-and-new-descriptor-heap-extension)
- [standards] **`VK_EXT_descriptor_heap`** is meant to fully replace descriptor sets. A KHR version is targeted for early 2027, including Android. — [Khronos blog](https://www.khronos.org/blog/vulkan-introduces-roadmap-2026-and-new-descriptor-heap-extension), [Khronos deck](https://www.khronos.org/assets/uploads/developers/presentations/Khronos_Fast_Forward_SIGGRAPH_Asia_Kuala_Lumpur_Dec26.pdf)
- [vendor] NVIDIA supports it from driver 610. Binding a new heap can be expensive, so keep one for the whole run. No benchmark is given. — [NVIDIA, 25 June 2026](https://developer.nvidia.com/blog/streamlining-resource-binding-with-end-to-end-support-for-vulkan-descriptor-heaps/)
- On Linux, both the Intel and AMD Mesa drivers now enable it by default. — [Phoronix, Intel](https://www.phoronix.com/news/Intel-ANV-Descriptor-Heaps-On), [Phoronix, AMD](https://www.phoronix.com/news/RADV-Descriptor-Heap-Default)
- [standards] **`VK_KHR_shader_object`** is in development. It replaces pipeline objects, uses descriptor heaps by default, and limits API changes to object creation. — [Khronos deck](https://www.khronos.org/assets/uploads/developers/presentations/Khronos_Fast_Forward_SIGGRAPH_Asia_Kuala_Lumpur_Dec26.pdf)
- [standards] **`VK_KHR_unified_image_layouts`** lets nearly all images stay in one layout, removing most layout transitions. — [Khronos](https://www.khronos.org/blog/so-long-image-layouts-simplifying-vulkan-synchronisation)
- [standards] New debugging extensions from March 2026 (`VK_KHR_shader_abort`, `VK_KHR_device_fault`, `VK_KHR_shader_constant_data`) allow real asserts in shaders with a readable message. — [Khronos deck](https://www.khronos.org/assets/uploads/developers/presentations/Khronos_Fast_Forward_SIGGRAPH_Asia_Kuala_Lumpur_Dec26.pdf)

**Simpler APIs**
- [independent] Sebastian Aaltonen's essay "No Graphics API" (December 2025) argues that DirectX 12, Vulkan and Metal carry complexity that current GPUs no longer need. It proposes GPU pointers, one texture heap and far fewer pipeline objects. — [mirror](https://tlttp.pages.dev/no_graphics_API-Sebastian_Aaltonen)
- [independent] His open implementation needs Vulkan 1.4, `VK_EXT_descriptor_heap` (or descriptor buffer as fallback) and mesh shaders. It publishes no benchmarks. — [requirements](https://raw.githubusercontent.com/sebbbi/NoGraphicsAPI/master/docs/vulkan-support.md), [comparison](https://raw.githubusercontent.com/sebbbi/NoGraphicsAPI/master/docs/no-graphics-api-comparison.md)
- [independent] MJP names bindless as the clearest success of ten years of D3D12. — [Ten Years of D3D12](https://therealmjp.github.io/posts/ten-years-of-d3d12/)

**Slang**
- [standards] Khronos has hosted Slang since November 2024. It compiles to SPIR-V, GLSL, HLSL, Metal and WGSL, and is included in the Vulkan SDK. — [Khronos](https://www.khronos.org/news/permalink/khronos-group-launches-slang-initiative-hosting-open-source-compiler-contributed-by-nvidia)
- [standards] As of December 2026 it releases about every two weeks. Pointers with address spaces are "not yet stable" on Vulkan, and one-source ray tracing is still in development. — [Khronos deck](https://www.khronos.org/assets/uploads/developers/presentations/Khronos_Fast_Forward_SIGGRAPH_Asia_Kuala_Lumpur_Dec26.pdf)

**DirectX as a hint of where hardware goes**
- [standards] **Advanced Shader Delivery** (stores ship precompiled shaders) became broadly available on 21 October 2026 on AMD, Intel, NVIDIA and Qualcomm. Epic and Steam stores are "coming soon". Modern Warfare 4's first-launch compile falls from several minutes to a few seconds. — [DirectX blog](https://devblogs.microsoft.com/directx/advanced-shader-delivery-is-available-now-across-hardware)

### Inferences

| Item | Verdict | Why |
|---|---|---|
| One global texture array with indices in per-object data | USE NOW | Works today with core descriptor indexing on **both** dev GPUs. It fixes the "new descriptor set per bind" cost and maps directly onto heaps later. |
| Vertex and object data through buffers or addresses | PLAN FOR | Matches every "next API" design. OpenGL 4.5 can use storage buffers. |
| `VK_EXT_descriptor_heap` | WATCH | The RTX 4050 has it and UHD 770 on Windows does not. Wait for the KHR version. |
| `VK_KHR_shader_object` | WATCH | Do not build a large pipeline-permutation system now. Do add a pipeline cache. |
| Slang | WATCH | Attractive for one source on two backends, but the current GLSL setup already works. Reconsider if ray tracing or neural shaders are added. |
| Device generated commands | IGNORE for now | RTX 4050 only. Multi-draw-indirect covers the need on both GPUs. |

### Gaps
- No independent benchmark of descriptor heaps, shader objects or unified layouts was found.
- The release date of descriptor heap differs between Khronos sources: 23 January 2026 on the blog, "February 2026" in the December deck.
- Whether UHD 770 can meet Roadmap 2026 was not checked.

## 7. CPU and engine-level research: sorting, sprites, text, transparency, 2D

### Takeaway
The clearest "use now" result in this whole survey is Slug-style GPU text: patent-free since March 2026, MIT licensed, and available as OpenGL 3.3 shaders. There is no trustworthy published benchmark for million-sprite rendering, so the engine must measure its own.

### Cited Findings

**Text and vector graphics**
- [independent] **Slug.** Eric Lengyel "permanently and irrevocably" dedicated U.S. patent 10,373,352 to the public domain on 17 March 2026. Without this it would have run to 2038. Reference shaders are MIT licensed. Slug draws glyph curves directly in the pixel shader, so text is sharp at any size with no glyph atlas. — [Terathon](https://terathon.com/blog/decade-slug.html)
- **HarfBuzz 14.0** (1 April 2026) added a GPU text library based on Slug. — [Phoronix](https://phoronix.com/news/harfbuzz-14.0-released)
- It provides GLSL for OpenGL 3.3, plus HLSL, MSL and WGSL. It needs a texture buffer, or a 2D-texture fallback, and supports colour fonts through a slower path. — [HarfBuzz docs](https://harfbuzz.github.io/harfbuzz-hb-gpu.html)
- [academic] **Warnock (Kilgard and Barran, HPG 2026)** fills and strokes vector paths from one compact GPU buffer. It runs on tessellation hardware and is fastest with mesh shaders. — [listing](https://www.citedrive.com/en/discovery/warnock-harnessing-gpu-geometry-amplification-for-vector-graphics-57/)
- **Vello** is moving to a "sparse strips" design that splits work between CPU and GPU and can run without compute shaders. The repository describes it as under active development. — [Vello sparse strips](https://skia.googlesource.com/external/github.com/linebender/vello/+/refs/heads/main/sparse_strips)

**Sorting**
- [vendor/academic] OneSweep sorts 256M random 32-bit keys at 29.4 billion keys/s on an NVIDIA A100, about 1.5x faster than the previous best. This is a CUDA result from 2022. — [arXiv 2206.01784](https://arxiv.org/abs/2206.01784v1)
- [independent] The GPUSorting library warns that OneSweep relies on forward-progress guarantees that not all GPUs give, and recommends its DeviceRadixSort where portability matters. — [GPUSorting](https://www.github.com/b0nes164/GPUSorting)

**Sprites and 2D**
- [independent] Bevy 0.20 moved its sprite renderer onto its 3D rendering infrastructure and reports better performance "in many cases", without figures. — [Bevy](https://bevy.org/news/bevy-0-20/)
- [vendor] NVIDIA notes that objects under about 500 triangles can become front-end bound even when instanced. — [NVIDIA](https://developer.nvidia.com/blog/using-mesh-shaders-for-professional-graphics)

**Transparency:** see AVBOIT in section 1. It was the main advance found.

**Software rasterisation**
- [academic] **CuRast (Schütz et al., Computer Graphics Forum 2026)**: 3.1 billion instanced triangles take 17.3 ms against 142 ms for Vulkan indexed draws on an RTX 4090. For ordinary low-polygon scenes Vulkan is far faster: Sponza takes 0.068 ms against 0.580 ms on an RTX 4070. No transparency and no cluster LOD. — [arXiv 2604.21749](https://arxiv.org/html/2604.21749v1)

### Inferences

| Item | Verdict | Why |
|---|---|---|
| Slug-style text through hb-gpu or the reference shaders | USE NOW | Fits OpenGL 4.5, Vulkan and UHD 770. Best for large, scaled or in-world text. An atlas remains fine for small static UI. |
| Sprites as instances sharing the 3D instance path | USE NOW | One compact record per sprite instead of four 40-byte vertices, and one code path to optimise. Compare instanced quads with vertex pulling, because very small instances can be slow on some GPUs. |
| GPU radix sort | PLAN FOR | Only when particles live on the GPU. Choose the portable reduce-then-scan type, not OneSweep. |
| Vello, Warnock | WATCH | Only if the engine needs general vector art. |
| Software rasterisation | IGNORE | Loses badly at the triangle counts this engine will have. |

### Gaps
- No controlled 2024-2026 benchmark comparing quads, instancing, vertex pulling and mesh shaders for sprites was found.
- No timings were found for hb-gpu, Warnock or Vello's new design.
- No 2025-2026 comparison of GPU sorts on Vulkan was found. FidelityFX Parallel Sort was not re-checked.

## 8. Reality checks: which hyped techniques proved slower or impractical?

### Takeaway
The pattern is consistent: techniques built for billions of triangles or path tracing have a fixed cost that small scenes never earn back.

### Cited Findings
- **Work graphs (2024 hype):** removed from Shader Model 6.10 in late 2026. — [DXC release notes](https://www.nuget.org/packages/Microsoft.Direct3D.DXC)
- **Work graphs, speed:** simple graphs lost to ExecuteIndirect on RDNA 3. — [MJP](https://therealmjp.github.io/posts/ten-years-of-d3d12/)
- **Nanite-style geometry:** about 1 ms fixed cost on an integrated GPU, and beaten by instanced LODs in 38 of 40 cases. — [nanite-lod-bench](https://github.com/windystrife/nanite-lod-bench)
- **ReSTIR:** off by default in Bevy 0.20 because enabling it reduces performance. — [Bevy](https://bevy.org/news/bevy-0-20/)
- **Clustered ray tracing structures:** the "220x faster" headline measures rebuilds in a sample with no LOD. Tracing itself got slightly slower, and Microsoft warns against expecting such gains. — [Wccftech](https://wccftech.com/nvidia-rtx-5080-sees-over-220x-fps-boost-with-new-directx-raytracing-technology-outpaces-rx-9070-xt-by-3-4x/), [DirectX blog](https://devblogs.microsoft.com/directx/clas-ptlas-preview/)
- **Neural textures:** 2.3-3.9x the cost of BC7 sampling on an RTX 4090 (1.15-1.92 ms against 0.49 ms). — [arXiv 2506.17770](https://arxiv.org/html/2506.17770v1)
- **"18x smaller" neural textures:** the gain over ordinary block compression is about 2-4x. — [Hardware Busters](https://hwbusters.com/news/intel-open-sources-tsnc-neural-texture-compression-and-it-runs-on-geforce-and-radeon-too/)
- **All-neural upscaling:** Sony put closed-form maths back into PSSR and reports better quality at lower cost. — [Advances 2026](https://advances.realtimerendering.com/s2026/index.html)
- **Software rasterisation:** about 8.5x slower than the hardware rasteriser on Sponza (0.580 against 0.068 ms, RTX 4070). — [arXiv 2604.21749](https://arxiv.org/html/2604.21749v1)

### Inferences
- **Low-risk list for this engine, newest ideas only:**
  1. Instanced sprites and meshes through one shared path, with aggressive LODs built by meshoptimizer.
  2. One global texture array with indices instead of per-draw descriptor sets.
  3. Slug-style text.
- **Reserve space for, but do not build yet:** motion vectors and jitter for upscalers, meshlet data in the asset format, a G-buffer option for tile-based stochastic lights, and AVBOIT.
- **Best 2D-specific experiment:** holographic radiance cascades, measured at 512x512 on both dev GPUs.
- **Hardware rule:** every feature that needs ray tracing, mesh shaders, descriptor heaps or matrix units excludes UHD 770, so each must be an optional Vulkan-only path.
- Almost no 2024-2026 publication reports numbers for a 6 GB laptop GPU or a UHD-class integrated GPU. The planned measurement phase has more value than any figure in these notes.

### Gaps
- No public postmortem was found of a shipped game that adopted and then removed mesh shaders or a visibility buffer.
- Several "Nanite is slow" articles were found and rejected, because they gave no method or hardware.
