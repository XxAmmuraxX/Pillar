# Shared groundwork, the whole frame, and the order to build it in

Research date: 26 December 2026. Dates of sources are given in brackets.

How to read the numbers:
- **Published** = printed in the source. **Estimate** = scaled by me to the RTX 4050 Laptop ("4050L"). Estimates are rough: they assume cost follows arithmetic speed, and the laptop's clock depends on its power limit.
- Scaling used. 4050L: 2560 cores, 20 ray cores, 192 GB/s, boost 1605 to 2370 MHz, so about 8.2 to 12.1 TFLOPS (my arithmetic). RTX 4080: 9728 cores, 76 ray cores, 716.8 GB/s, 48.7 TFLOPS. RTX 4070: 5888 cores, 504 GB/s, 29.2 TFLOPS — [Wikipedia, RTX 40 series](https://en.wikipedia.org/wiki/GeForce_RTX_40_series). RTX 3060: 360 GB/s, 12.7 TFLOPS. RTX 3080: 760 GB/s, 29.8 TFLOPS — [Wikipedia, RTX 30 series](https://en.wikipedia.org/wiki/GeForce_RTX_30_series).
- So a time on the 4050L is about **4 to 6 x a 4080**, **2.4 to 3.5 x a 4070**, **2.5 to 3.6 x a 3080**, **1 to 1.6 x a 3060** (up to 1.9 x where memory speed is the limit).
- "(search excerpt)" = I saw the text only as an excerpt in a search result, not the full page.

---

## 1. Which shared parts should be built first, and what does the whole frame look like?

### Takeaway
Build five shared parts: (1) an HDR end-of-frame chain, (2) a depth + normal + roughness prepass that is resolved to one sample per pixel, (3) one table of all materials/meshes plus **one** function that shades a ray hit, (4) a world-space lamp grid and a world-space store of bounced light (probes), (5) motion vectors plus one small reusable denoise/upsample filter. The two closest shipped models are Indiana Jones (Forward+ with a mini G-buffer) and Doom: The Dark Ages (one chain of light caches that feeds bounced light, fog and glass).

### Cited Findings
**Indiana Jones and the Great Circle: a Forward+ game with ray-traced bounced light at 60 Hz (talk 2025)**
- Order of the frame: culling and skinning; shadow atlas with a cached static part, while acceleration structures are built at the same time; full depth pass that also writes motion vectors "for objects that needs it"; probe rays at the same time; light tiles; opaque pass with full Forward+ lighting that **also writes a mini G-buffer (normal, albedo, smoothness)**; final gather for bounced light at half or quarter resolution; a deferred composite that adds denoised bounced light, screen-space reflections and skin scattering; transparents; post-processing — [MachineGames, REAC 2025](https://www.enginearchitecture.org/downloads/REAC_2025_Indy.pdf)
- Why they stayed forward: several different BRDFs and shaders with custom light code made deferred awkward, and Forward+ was "the safe option" — [same talk](https://www.enginearchitecture.org/downloads/REAC_2025_Indy.pdf)
- The final gather traces a short ray in screen space first, then a hardware ray; the hit gets diffuse shading from the probes only, and the result is stored as spherical harmonics per pixel and denoised — [same talk](https://www.enginearchitecture.org/downloads/REAC_2025_Indy.pdf)

**Doom: The Dark Ages: the shared chain (talk August 2025)** — all from [Sousa, id Software, SIGGRAPH Advances 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- Chain: world-space light grid -> rays that only find *what* is hit -> shade those hits once and store them in a "world radiance cache" -> update irradiance volumes (probes) -> fog froxels -> final gather (one ray per pixel, no shading, only cache look-ups) -> denoise -> upscale.
- Light grid: the normal screen clusters cannot be used for ray hits because they are tied to the camera's view. They use 16x16x16 cells x 8 cascades, at most 64 items per cell, 30 MB, about 0.1 ms on PC.
- Probes: 16x16x16 x 6 cascades plus small local volumes. Each frame updates only 1 cascade + 1 volume, with 64, 32 or 16 rays per probe by quality level.
- Each ray stores a 128-bit hit record (mesh, instance, triangle, barycentrics, distance). Shading happens later in compute, one indirect dispatch per shader type (fewer than 10), using "mostly same code" as the raster lighting loop. Last frame's probes give multiple bounces.
- Radiance cache: spatial hash with 25 cm cells and levels of detail, 14 MB, about 20,000 entries shaded per frame.
- Probe store: 64 MB (30 MB on low spec), 0.08 ms to update. Froxel irradiance volume: 50 MB, shared by fog, particles and glass, so transparents need no lookup of their own.
- Reflections: screen space where possible, then rays, then cube-map probes. Rays only for very smooth surfaces. Cube maps are re-scaled by the live bounced light so they match the scene.
- They add screen-space directional occlusion and contact shadows at the end, because small geometry is missing in the ray-tracing scene.

**Published cost of that whole bounced-light chain** — [same slides](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)

| | Series S (900p) | PS5 (1440p) | PC, RTX 4080 (4K) |
|---|---|---|---|
| World rays | 0.38 | 0.45 | 0.091 |
| Radiance cache | 0.20 | 0.109 | 0.109 |
| Irradiance volumes | 0.08 | 0.046 | 0.07 |
| Final gather | 0.60 | 0.489 | 0.50 |
| Denoise | 0.208 | 0.266 | 0.52 |
| Upscale | 0.65 | 0.69 | 0.445 |
| **Total (ms)** | **~2.11** | **~2.05** | **~1.7** |

### Inferences
- **Estimate for the 4050L at 1080p: about 2.5 to 4 ms for the full Doom-style chain.** The per-pixel part at 4K on a 4080 (1.47 ms) becomes 0.37 ms at 1080p, then x4 to 6 = 1.5 to 2.2 ms. The world part (0.27 ms) x4 to 6 = 1.1 to 1.6 ms. The Series S figure (2.1 ms at 900p, a much weaker machine) suggests the low end is plausible.
- **Suggested frame for this engine** (what is new is marked *):
  1. Skin meshes in compute (*keep last frame's positions), update the acceleration structure, draw cached shadow maps.
  2. *Prepass with 4x MSAA: depth, normal + roughness, motion for moving things only.
  3. *Compute resolve to one sample per pixel, plus a depth pyramid and a half-resolution copy.
  4. *Compute: world lamp grid, probe update, AO, reflections, optional final gather, fog froxels.
  5. Forward opaque pass with 4x MSAA. It reads AO, bounced light and reflections, choosing the neighbour whose depth and normal fit best.
  6. Sky, then transparents (*lit by the probes / fog volume).
  7. *Resolve to HDR (see next point), bloom, exposure, tone mapping, grading, dithering.
- **One change is needed before bloom:** today tone mapping happens per MSAA sample inside the resolve, so there is no resolved HDR picture for bloom, exposure or screen-space reflections to read. The usual fix is a resolve that weights each sample by roughly 1/(1 + brightness), undoes that weight, and leaves an HDR picture. That keeps smooth edges on bright lamps. (Common practice; I did not look up a source.)
- In a forward MSAA engine, feeding light **into** the forward pass (Godot's way, section 2) is safer than Indiana Jones' composite **after** it. A per-pixel composite cannot tell apart the two surfaces inside an edge pixel.

### Gaps
- Indiana Jones' talk gives no milliseconds for these passes.
- The Doom slides do not say which quality level (half or quarter resolution) belongs to the PC column.

---

## 2. Stay forward with 4x MSAA, or move to a thin G-buffer, deferred or visibility buffer?

### Takeaway
**Stay forward with 4x MSAA and add a thin G-buffer from a prepass.** This is what Godot does today and close to what Indiana Jones shipped. Full deferred or visibility buffer pays off with very dense geometry and very large scenes, not here, and it makes MSAA hard.

### Cited Findings
**Who does what**

| Engine / game | Way of drawing | Source |
|---|---|---|
| Indiana Jones (2024) | Forward+, mini G-buffer written in the opaque pass | [REAC 2025](https://www.enginearchitecture.org/downloads/REAC_2025_Indy.pdf) |
| Doom Eternal (2020) | forward | [Microsoft, April 2026](https://developer.microsoft.com/en-us/games/articles/2026/04/variable-rate-compute-shaders-doom-the-dark-ages/) |
| Doom: The Dark Ages (2025) | visibility buffer + deferred texturing + deferred lighting in compute | [Microsoft, April 2026](https://developer.microsoft.com/en-us/games/articles/2026/04/variable-rate-compute-shaders-doom-the-dark-ages/); a GDC session calls it a hybrid that grew out of clustered Forward+ — [GDC](https://schedule.gdconf.com/session/rip-tear-breaking-down-the-renderingofdoom-the-dark-ages/915274) (search excerpt) |
| Call of Duty | mix of Forward+ and visibility buffer | [Activision, Drobot, 2021](https://research.activision.com/publications/2021/09/geometry-rendering-pipeline-architecture) |
| Half-Life: Alyx, Counter-Strike 2 | forward. (Deadlock and Dota 2 are deferred) | [Valve wiki](https://developer.valvesoftware.com/wiki/Source_2) (search excerpt) |
| Forza Horizon 5 (2021) | "Forward-Plus", 2x/4x/8x MSAA, no TAA at launch | [PC Games Hardware, 6 Nov 2021](https://www.pcgameshardware.de/Forza-Horizon-5-Spiel-73350/Specials/PC-Release-Benchmark-Test-Steam-Systemanforderungen-1382783/3/) |
| Unity URP (6.6) | Forward and Forward+ allow MSAA, Deferred does not | [Unity manual](https://docs.unity3d.com/Manual/urp/rendering-paths-comparison.html) (search excerpt) |
| Filament | clustered forward with MSAA, TAA, FXAA, SSAO, SSR, specular anti-aliasing; Apache-2.0 | [GitHub](https://github.com/google/filament) |
| Wicked Engine | mainly forward, plus a visibility buffer written by the depth prepass; MIT | [post of Dec 2024](https://wickedengine.net/2024/12/wicked-engines-graphics-in-2024) (search excerpt), [GitHub](https://github.com/turanszkij/WickedEngine) |
| Bevy | SSAO adds a depth and a normal prepass by itself; SSR "currently require[s] deferred rendering" | [SSAO docs](https://docs.rs/bevy/latest/bevy/pbr/struct.ScreenSpaceAmbientOcclusion.html), [SSR docs](https://docs.rs/bevy/latest/bevy/pbr/struct.ScreenSpaceReflections.html) |
| Unreal, forward mode | SSR, SSAO and contact shadows **not** supported in it; TAA is preferred in most cases | [Epic docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/forward-shading-renderer-in-unreal-engine) (search excerpt) |

**How forward engines feed these effects**
- **Godot Forward+ (master branch, read Dec 2026)** is the best open example. When SSAO, screen-space bounced light, SSR or its distance-field GI is on, the depth prepass also writes normal + roughness (RGBA8, with an MSAA version). With MSAA on, a compute step `resolve_gi()` reduces depth and normal-roughness to one sample. The effects then run **before** the opaque pass, which reads the results. Motion vectors are only made when TAA, an upscaler or a custom effect needs them, and the MSAA velocity buffer is resolved separately — [Godot source](https://raw.githubusercontent.com/godotengine/godot/master/servers/rendering/renderer_rd/forward_clustered/render_forward_clustered.cpp)
- **Wicked Engine**: the prepass writes only a triangle ID per pixel. This costs a bit more than depth alone but less than several G-buffer textures. A compute pass builds a G-buffer from it only when an effect needs one. It replaced an older thin G-buffer written in the prepass — [Wicked Engine, Dec 2024](https://wickedengine.net/2024/12/wicked-engines-graphics-in-2024) (search excerpt)
- Doom lost some of the gain of hardware variable-rate shading when it moved from forward to deferred, and had to build a software replacement — [Microsoft, April 2026](https://developer.microsoft.com/en-us/games/articles/2026/04/variable-rate-compute-shaders-doom-the-dark-ages/)
- Valve's advice: "Forward renderers win for antialiasing because MSAA just works"; 4x is their minimum — [Vlachos, GDC 2015](https://media.steampowered.com/apps/valve/2015/Alex_Vlachos_Advanced_VR_Rendering_GDC2015.pdf)

### Inferences
- **Cost of the prepass, estimate: 0.4 to 1.0 ms before savings.** One full write of depth (4 bytes) + normal/roughness (4 bytes) x 4 samples at 1080p is 66 MB, or about 0.35 ms at 192 GB/s without compression. Vertex work and the resolve come on top. Part or all of it comes back, because the heavy lamp shader then runs only for visible surfaces.
- **Memory:** 4x MSAA normals add about 33 MB. The one-sample copies add about 17 MB.
- **Rule for the resolve:** pick one real sample, never average. An averaged depth or normal belongs to no surface and makes halos. Take the normal from the same sample as the depth.
- Tracing rays straight in the material shader (as the shadow rays do today) needs no G-buffer and keeps perfect MSAA edges. But the result cannot be denoised, half-resolution or shared. Good for sharp shadows and mirrors, poor for noisy effects.
- OpenGL 4.5 can do all of this: MSAA textures can be read per sample in compute.

### Gaps
- No published timing found for a depth + normal prepass with 4x MSAA at 1080p. Measure it.
- **Northlight, Decima and RE Engine: no source found in this search**, so nothing is claimed about them.
- I found no frame breakdown of Half-Life: Alyx.

---

## 3. Do the best-looking results really need temporal accumulation?

### Takeaway
**Yes inside the light itself, no for the final picture.** Every shipped ray-traced stack I found gathers light over several frames. But that can stay in world-space probes and in soft, low-detail light buffers, where trails are hard to see. The engine can keep MSAA and does not need TAA or DLSS. They can be an optional switch later.

### Cited Findings
**Light over time**
- Doom: probes blend with the previous frame, the bounced light has a temporal filter in its upscale step, directional occlusion has one too, and TAA at the end acts as one more filter — [Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- Indiana Jones: the gather is "accumulative", and probes "converge over time" — [REAC 2025](https://www.enginearchitecture.org/downloads/REAC_2025_Indy.pdf)
- Overwatch 2: temporal upsampling is a "good fit because diffuse GI is low frequency", "hard to spot any ghosting". They reproject **static objects from camera motion only**, with no motion vectors, and light moving objects from one probe sample at their centre. On strong hardware they evaluate probes at full resolution and skip the temporal step completely — [Blizzard, REAC 2025](https://www.enginearchitecture.org/downloads/REAC_2025_Overwatch.pdf)
- Call of Duty: Modern Warfare 4 (2026) spreads rays unevenly over the pixels, below one per pixel on average, and relies on temporal reconstruction — [SIGGRAPH Advances 2026](https://advances.realtimerendering.com/s2026/index.html)
- Counter-example: EA SEED's ORCA radiance cache "does not depend on temporal history" (July 2026) — [same page](https://advances.realtimerendering.com/s2026/index.html)
- Counter-example: a one-person renderer shows probe light with no denoiser at all — [Wijetunga](https://diharaw.github.io/post/adventures_in_hybrid_rendering)

**Complaints**
- Forza Horizon 6 (2026): the reviewer finds ray-traced GI "scrubs out details" on some surfaces and does not recommend it even on an RTX 5090 — [PC Gamer](https://www.pcgamer.com/au/hardware/graphics-cards/even-if-you-have-an-rtx-5090-i-dont-recommend-using-ray-tracing-in-forza-horizon-6-not-because-of-the-performance-hit-simply-because-its-just-not-worth-using/) (search excerpt)
- TAA is criticised for blur and ghosting, because it mixes in old frames — [forum discussion](https://forums.blurbusters.com/viewtopic.php?p=99979) (search excerpt, opinion)
- MSAA has gaps too: in Forza Horizon 5 it cleaned up polygon edges well, but detail inside textures, plants and shiny reflections still flickered — [PC Games Hardware, 2021](https://www.pcgameshardware.de/Forza-Horizon-5-Spiel-73350/Specials/PC-Release-Benchmark-Test-Steam-Systemanforderungen-1382783/3/)
- Path-traced quality with DLSS 4.5 Ray Reconstruction is "still not a 100% solved issue" (25 Aug 2026) — [PC Gamer](https://www.pcgamer.com/hardware/graphics-cards/dlss-4-5-ray-reconstruction-is-a-definite-improvement-but-path-traced-fidelity-is-still-not-a-100-percent-solved-issue/)

**Upscalers next to MSAA**
- DLSS needs each frame: raw colour, depth, accurate motion vectors, exposure, camera jitter with at least 16 positions, and a texture sharpness bias. It runs on DirectX 11/12 and Vulkan. The guide does not mention MSAA at all — [DLSS Programming Guide, 31 March 2026](https://raw.githubusercontent.com/NVIDIA/DLSS/main/doc/DLSS_Programming_Guide_Release.pdf)
- Godot allows MSAA and TAA/FSR2 together: it resolves colour, depth and velocity first, then runs the temporal step — [Godot source](https://raw.githubusercontent.com/godotengine/godot/master/servers/rendering/renderer_rd/forward_clustered/render_forward_clustered.cpp)

**Published cost at 1920x1080 output, from 960x540 input (ms)** — [DLSS guide](https://raw.githubusercontent.com/NVIDIA/DLSS/main/doc/DLSS_Programming_Guide_Release.pdf), [DLSS Ray Reconstruction guide, Aug 2026](https://raw.githubusercontent.com/NVIDIA/DLSS/main/doc/DLSS-RR%20Integration%20Guide.pdf)

| | RTX 3060 | RTX 4070 | RTX 4080 | 4050L (estimate) |
|---|---|---|---|---|
| DLSS preset E/F | 0.60 | - | 0.20 | 0.6 to 1.2 |
| DLSS preset J/K | 1.45 | - | 0.47 | 1.5 to 2.8 |
| DLSS preset M | 2.81 | - | 0.54 | 2.2 to 3.2 |
| Ray Reconstruction (default/F) | 5.83 | 1.33 | 1.06 | **3.2 to 4.7** |

- Video memory at 1080p: DLSS J/K 86 MB, Ray Reconstruction 154 MB (RTX 40) — same guides.

### Inferences
- Motion vectors are cheap here. Static things need only the camera's old and new matrix. Moving things need last frame's matrix. Skinned meshes are already bent in compute, so keep last frame's output. Write them only for things that moved.
- Overwatch's trick means a first temporal filter can work **without** motion vectors: static pixels use camera motion, moving pixels drop their history.
- MSAA + DLSS/DLAA together is mostly wasted money, since both solve edges. If DLSS is ever added, make it a different mode with MSAA off.
- Ray Reconstruction would eat about half of the 6 to 10 ms and needs an NVIDIA card. The table's input is only 960x540; native 1080p input would cost more (no figure published).

### Gaps
- No controlled test found that compares "MSAA + temporal light buffers" against "TAA/DLSS on everything" in picture quality.
- The PC Gamer Ray Reconstruction article was cut off, so its detailed complaints are missing.

---

## 4. Licences: what may an open-source engine use?

### Takeaway
**NVIDIA's NRD, SHaRC and DLSS are not permissive.** Their licence forbids using them in a way that would put them under an open-source licence. AMD's older FidelityFX SDK 1.1.4 is MIT, works with Vulkan and GLSL, and is the safe source of ready-made parts.

### Cited Findings

| Part | Licence | Notes | Source |
|---|---|---|---|
| NRD (ReBLUR, ReLAX, SIGMA) | NVIDIA RTX SDKs License, 12 Apr 2021 | §4(e): may not be used in a way that puts it under an open-source licence; only sample source may be modified; no standalone redistribution | [licence](https://raw.githubusercontent.com/NVIDIA-RTX/NRD/master/LICENSE.txt) |
| SHaRC (hash radiance cache) | same family, 23 Feb 2024 | §4(e): "You may not use the SDK in any manner that would cause it to become subject to an open source software license." | [licence](https://raw.githubusercontent.com/NVIDIA-RTX/SHARC/main/License.md) |
| DLSS / Ray Reconstruction | same family, 14 Mar 2024 | also NVIDIA logo on splash screen and credits, and notice before commercial release | [licence](https://raw.githubusercontent.com/NVIDIA/DLSS/main/LICENSE.txt) |
| Streamline (wrapper) | MIT-style | except two Nsight Perf files. The DLSS files it loads keep their own licence | [licence](https://raw.githubusercontent.com/NVIDIA-RTX/Streamline/main/license.txt) |
| FidelityFX SDK 1.1.4 | **MIT** | includes stochastic SSR and shadow/reflection denoisers | [licence](https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/v1.1.4/docs/license.md), [contents](https://gpuopen.com/manuals/fidelityfx_sdk/) (search excerpt) |
| AMD FSR SDK 2.4 "Redstone" | samples MIT; licence of the libraries not confirmed | Vulkan since 29 Oct 2026; ML upscaler 4.1.2 for Radeon RX 6000 and newer; **Ray Regeneration and Radiance Caching not on Vulkan** | [Khronos](https://www.khronos.org/news/permalink/amd-fsr-sdk-2.4-brings-fsr-4-upscaling-and-frame-generation-to-vulkan), [AMD manual](https://gpuopen.com/manuals/fsr_sdk/) |
| Intel XeSS 3 | Intel Simplified Software License | closed, Windows binaries only; Vulkan for upscaling only | [Phoronix](https://phoronix.com/news/intel-xess-3-sdk-github), [Tom's Hardware](https://www.tomshardware.com/pc-components/gpu-drivers/intel-shares-xess-3-0-sdk-for-game-devs-with-3x-and-4x-mfg-modes-but-it-still-hasnt-followed-through-on-its-open-source-promise) (search excerpts) |
| hybrid-rendering (one-person Vulkan sample: shadows, AO, reflections, probe GI) | **MIT**, 2021 | needs ray tracing pipeline + descriptor indexing | [GitHub](https://github.com/diharaw/hybrid-rendering) |
| kajiya (GI renderer) | **MIT or Apache-2.0** | hobby-grade by its own account, no longer maintained | [README](https://raw.githubusercontent.com/EmbarkStudios/kajiya/main/README.md) |

- How an open-source project handles DLSS: Bevy's wrapper does not ship the SDK. Whoever builds it downloads it from NVIDIA and sets an environment variable. Finished apps ship the DLL and NVIDIA's notices — [dlss_wgpu README](https://raw.githubusercontent.com/bevyengine/dlss_wgpu/main/README.md)
- A developer asked NVIDIA on 12 Nov 2026 what an open-source engine may include. No answer so far — [NVIDIA forum](https://forums.developer.nvidia.com/t/licensing-questions-about-open-sourcing-an-rtx-based-game-engine/388888)
- Whether FSR 4's source is open is disputed: it was published once under MIT, apparently by mistake — [Tom's Hardware](https://www.tomshardware.com/uk/pc-components/gpus/amd-accidentally-marks-fsr-4-open-source-source-code-reveals-potential-support-for-older-radeon-gpus) (search excerpt)

### Inferences
- Under the "permissive only" rule: **do not copy NRD or SHaRC code into the repository.** The ideas behind them (spatial hashing, recurrent blur) are published and can be written anew.
- If DLSS is wanted later, follow Bevy: optional, off by default, never in the repository.
- FSR 4 does not help here (no AMD card, and its denoiser is not on Vulkan).
- This is a reading of licence texts, not legal advice.

### Gaps
- No official NVIDIA statement about open-source engines found.

---

## 5. Which denoiser?

### Takeaway
Write one small filter yourself and reuse it: a blur that respects depth, normal and ray length, plus a simple temporal blend with a frame counter. That is what Doom shipped. NRD is better on hard, noisy signals, but it is too costly for this laptop at full resolution and its licence does not fit.

### Cited Findings
- **NRD v4.18.1, published on an RTX 4080 at 1440p:** ReBLUR diffuse + specular 2.55 ms (3.40 with SH), ReLAX 3.25 ms (4.80), SIGMA shadow 0.40 ms. Memory at 1080p: 148 MB, 169 MB, 32 MB — [NRD README](https://raw.githubusercontent.com/NVIDIA-RTX/NRD/master/README.md)
- NRD inputs: world normal + roughness, view depth, motion vectors without jitter, and ray hit distance. APIs: Direct3D 11/12 and Vulkan; OpenGL is not mentioned. Not designed for volumetrics or transparency — [same](https://raw.githubusercontent.com/NVIDIA-RTX/NRD/master/README.md)
- **Doom's denoiser:** separable Gaussian weighted by normal, depth and hit distance, at the gather's low resolution; then a 4-tap upscale with a temporal filter. Light is stored as 2-band SH so normal maps keep their detail — [Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- **One person's Vulkan renderer, published on an RTX 2070 SUPER at 1080p, Sponza** (before -> after optimising) — [Wijetunga](https://diharaw.github.io/post/adventures_in_hybrid_rendering) (undated; the code is from 2021)

| Effect | Rays | Filter | Total |
|---|---|---|---|
| Soft shadows, full resolution (SVGF) | 0.52 -> 0.30 | 1.85 -> 0.91 | 2.39 -> 1.23 ms |
| AO, half resolution per side (temporal + Gaussian) | 0.093 -> 0.09 | 0.21 -> 0.15 | 0.53 -> **0.46 ms** |
| Reflections, half resolution (SVGF) | 1.41 -> 1.08 | 0.98 -> 0.82 | 2.61 -> **2.13 ms** |
| Probe GI (3960 probes x 256 rays, all every frame) | 3.47 -> 3.34 | probe update 2.29 -> 1.39; reading probes 0.88 | 6.66 -> **5.65 ms** |

- His lessons: blue noise makes filtering cleaner; sort the screen into tiles and filter only where needed; compare distance to the surface plane rather than raw depth; mirrors and very rough surfaces can skip the filter — [same](https://diharaw.github.io/post/adventures_in_hybrid_rendering)
- FidelityFX denoisers (MIT code, HLSL and GLSL): the shadow one packs 8x4 pixels into one number and runs three à-trous passes; the reflection one does reprojection, a 15-sample spatial filter and a temporal clip. Both need motion vectors, depth and normals. No timings given — [AMD manual](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/denoiser/)

### Inferences
- **Estimate, 4050L at 1080p:** ReBLUR diffuse + specular **5.7 to 8.5 ms**, ReLAX 7 to 11 ms, SIGMA 0.9 to 1.3 ms. At half resolution per side ReBLUR would be about 1.4 to 2.1 ms.
- Own compute shaders in GLSL work in OpenGL too, so the same filter can serve screen-space AO there.
- AO and diffuse light need the least filtering. Rough reflections need the most. That is one more reason to start with probes, AO and near-mirror reflections.

### Gaps
- No ms figures found for AMD's denoisers, for A-SVGF, or for any denoiser measured on an RTX 4050.

---

## 6. One shared function that shades a ray hit

### Takeaway
Give every mesh and material an index in one big table (bindless), and write **one** GLSL function "what light leaves this hit point?". Probes, reflections and a reference picture all use it. Ray queries are fine for this engine; the ray tracing pipeline is only worth it with many different material shaders.

### Cited Findings
- With ray queries all shading sits in the calling shader. If several shading models are needed, the ray tracing pipeline is the better choice. Good compute group size is 16 x 8. For scattered rays, simplify shading, more so with distance — [NVIDIA best practices, July 2022](https://developer.nvidia.com/blog/best-practices-for-using-nvidia-rtx-ray-tracing-updated/)
- Mark geometry as opaque wherever possible. Compact static structures (up to about 50% smaller) — [same](https://developer.nvidia.com/blog/best-practices-for-using-nvidia-rtx-ray-tracing-updated/)
- Doom avoids the problem of mixed shaders with ray queries: first trace and store, then shade in compute, sorted by shader type — [Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- Arm recommends ray queries for most simple effects as usually faster (advice for mobile chips) — [Arm](https://learn.arm.com/learning-paths/mobile-graphics-and-gaming/ray_tracing/rt03_ray_traversal/) (search excerpt)
- Khronos' tutorial (SIGGRAPH 2025) shows exactly the steps needed: ray query in a fragment shader -> instance index -> lookup table -> material and UV -> texture from a bindless array at the sharpest level. With alpha-tested triangles the ray cannot stop at the first hit, so it costs more than a shadow ray — [Khronos, reflections](https://docs.vulkan.org/tutorial/latest/courses/18_Ray_tracing/06_Reflections.html)
- Bevy's Solari uses only ray queries, over bindless textures. Its triangle lookup function uses most of the shader's registers — [Solari 0.17, Sept 2025](https://jms55.github.io/posts/2025-09-20-solari-bevy-0-17)
- Shader reordering for Vulkan (`VK_EXT_ray_tracing_invocation_reorder`, Nov 2025) is defined for ray-generation shaders — [Vulkan docs](https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_ray_tracing_invocation_reorder.html) (search excerpt)

### Inferences
- What the function should do: get the material, use the geometric normal, use a coarse texture level chosen from ray length, apply emission, pick lamps from a **world-space** lamp grid with cached shadow maps (cheap) or one shadow ray, add bounced light from last frame's probes, skip shiny highlights. Return light and distance.
- With at most 128 lamps, a simple first version can loop over lamps in the cell of a small world grid. The existing 32 x 18 x 64 clusters do not cover points outside the view.
- With one metallic-roughness material plus skin, one shared shader is enough. No pipeline or shader table needed.
- **Build a slow "reference" view from the same function** (many rays per pixel, kept while the camera stands still). It shows what the fast methods should look like and finds errors in the hit function. kajiya and Filament both check against a reference (section 8).

### Gaps
- No published head-to-head test of ray query against pipeline on NVIDIA cards found.

---

## 7. A light store shared by bounced light, rough reflections and fog

### Takeaway
**Start with cascaded probes** (small cube-shaped sets of light samples around the camera). They feed walls, moving things, fog, glass, rough reflections and the shading of mirror hits. A hash-based radiance cache is a second step that sharpens the result.

### Cited Findings
- Doom uses its probes for bounces, fog, particles, glass, as the last fallback of the final gather and to correct cube-map reflections — [Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- Indiana Jones shades hits of its final gather with probes only — [REAC 2025](https://www.enginearchitecture.org/downloads/REAC_2025_Indy.pdf)
- Overwatch 2 moved from lightmaps to probes with stored visibility (DDGI). It bakes them on the CPU, because its weakest machines have no ray tracing — [REAC 2025](https://www.enginearchitecture.org/downloads/REAC_2025_Overwatch.pdf)
- Memory: Doom 14 MB cache + 64 MB probes + 30 MB lamp grid + 50 MB fog volume — [Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf). SHaRC: about 160 MB at its suggested size (2^22 entries x 40 bytes) — [SHaRC guide](https://raw.githubusercontent.com/NVIDIA-RTX/SHARC/main/docs/Integration.md)
- SHaRC's rules, useful for an own version: do not read the cache if the ray is shorter than one cell; for shiny surfaces read it only when the reflection cone is wider than a cell; update from about 4% of the pixels per frame — [same](https://raw.githubusercontent.com/NVIDIA-RTX/SHARC/main/docs/Integration.md)
- Trouble with a hash cache: Solari's author reports light leaks and visible jumps between detail levels and is "not super happy" with it. Updating only 40,000 random cells per frame cut the cost from 2.65 to 0.47 ms (card not named) — [Solari 0.19, April 2026](https://jms55.github.io/posts/2026-04-12-solari-bevy-0-19)

### Inferences
- **OpenGL fallback:** let the Vulkan path compute the probes once per level and save them to a small file, which OpenGL loads. That is a bake of seconds, not hours. Lamps that move or switch would then only change direct light there.
- Moving lamps: probes lag a little. Rays from one cascade per frame (Doom) keep the cost flat and accept a short delay. For the swinging lamp in the hallway, update the nearest cascade every frame.
- Probes leak through thin walls. Storing visibility per probe (DDGI) is needed in the hallway and mansion.

### Gaps
- No measured lag times for Doom's probes found.

---

## 8. How fast is this class of card at rays, and what budget follows?

### Takeaway
A ray that only asks "is something there?" is roughly 8 to 15 times cheaper than a ray that also shades what it hits. So trace AO and visibility freely at half resolution, but shade few hits and reuse them. A sum of about **6 to 7 ms** for all new light looks reachable at 1080p, or about 8 to 9 ms with a per-pixel gather.

### Cited Findings
- Published ray times on an RTX 2070 SUPER at 1080p: section 5 — [Wijetunga](https://diharaw.github.io/post/adventures_in_hybrid_rendering)
- 3DMark's ray tracing test shoots 12 rays per pixel at 2560x1440. RTX 3070 and 2080 Ti just pass 30 pictures a second — [Guru3D](https://www.guru3d.com/articles-summary/3dmark-directx-raytracing-feature-test-benchmarks.html)
- Bevy Solari on an RTX 3080, 1600x900 input: simple scene 8.22 ms, of which Ray Reconstruction 5.75. Large street scene 14.55 ms. Up to four rays per pixel plus a light cache — [Solari 0.17, Sept 2025](https://jms55.github.io/posts/2025-09-20-solari-bevy-0-17)
- Doom's ray reflections cost "~2ms" and were switched off on consoles for speed — [Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- Forza Horizon 6: going from High to Medium ray-traced GI gives 33% more speed — [Wccftech](https://wccftech.com/how-to/forza-horizon-6-pc-performance-analysis-tuning-guide/) (search excerpt)

### Inferences
**Rays per second, worked out from the numbers above (my arithmetic):**

| Kind of ray | Source card | Rays per second |
|---|---|---|
| Shadow, full resolution, Sponza | 2070 SUPER | ~4 billion |
| Short AO rays, half resolution | 2070 SUPER | ~5.6 billion |
| Reflection incl. shading, half resolution | 2070 SUPER | ~0.4 to 0.5 billion |
| Probe rays incl. shading | 2070 SUPER | ~0.3 billion |
| Primary-like rays incl. shading, 3DMark | 3070 / 2080 Ti | ~1.3 billion |
| Doom probe visibility rays in a heavy scene (if 64 rays per probe) | 4080 | ~3.6 billion |

- **Estimate, 4050L, one ray per pixel at 1080p (2.07 million rays):** visibility only 0.5 ms (simple room) to 3.5 ms (heavy scene); with shading about 4 to 8 ms. Half resolution per side is a quarter of that. The 2070 SUPER has as many cores but twice the (older) ray units and over twice the memory speed (from memory, not looked up), so treat it as "similar, perhaps up to 1.5 x slower here".
- ReSTIR-style lighting as in Solari, estimate at 1080p on the 4050L: 9 to 13 ms in a simple scene **before** denoising. Out of reach.

**Proposed budget at 1080p (my proposal; low / high quality):**

| Part | Low | High | Based on |
|---|---|---|---|
| Prepass + resolve + depth pyramid | 0.5 | 1.0 | estimate, partly paid back |
| AO, half resolution + filter | 0.5 | 0.8 | 0.46 ms on 2070 SUPER |
| World lamp grid + probes (one cascade per frame, 32 to 64 rays) | 0.8 | 1.6 | Doom, scaled |
| Reading probes in the picture | 0.5 | 0.9 | 0.88 ms on 2070 SUPER |
| Reflections, half resolution, smooth surfaces only | 1.0 | 2.0 | 2.13 ms on 2070 SUPER for all pixels |
| Volumetric light | 0.6 | 1.0 | see the note on volumetrics |
| Bloom, exposure, grading | 0.3 | 0.6 | see the note on bloom |
| **Sum** | **~4.2** | **~7.9** | |
| Optional: per-pixel final gather + filter (replaces reading probes) | | +1.5 to 2.2 | Doom, scaled |

- The middle of the range, about 6 to 7 ms, is a sensible aim. All high settings plus the gather come to about 9 ms and will only fit in light scenes.
- **Before building anything on these guesses, run a one-hour test:** the engine already has the acceleration structure and ray queries. Time 1 AO ray per pixel at half and full resolution in all five places, with no other program using the card.

### Gaps
- **No per-effect ray tracing times measured on an RTX 4050, 3050 or 3060 were found.** All 4050L figures are scaled.
- No Digital Foundry per-effect milliseconds found.
- Not confirmed, page not opened: a Tom's Hardware test of a 105 W RTX 4050 laptop is said to reach about 70 FPS in Cyberpunk 2077 at 1080p Ultra ray tracing, but only with DLSS and frame generation on.
- The speaker notes of Call of Duty's 2026 ray budget talk were too large to open.

---

## 9. In what order, what gives the most per effort, and what are the traps?

### Takeaway
Order: **timers -> HDR chain with bloom and exposure -> material fixes -> prepass and AO -> hit shading and reference view -> probes -> reflections -> volumetric light -> per-pixel gather -> optional DLSS.** The first three steps improve every scene in both APIs without any rays. Probes are the biggest single change in look.

### Cited Findings
- Doom's order of dependence: lamp grid, then rays, then cache, then probes, then fog and gather. Reflections came last, and they "ran out of time" for rough surfaces — [Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- Overwatch's advice: "Crawl -> Walk -> Run": start small, move up slowly, react to failures. A map uses either the old light or the new, never a mix — [REAC 2025](https://www.enginearchitecture.org/downloads/REAC_2025_Overwatch.pdf)
- Baking pain: Doom Eternal's levels took 4 to 10 hours each to bake and about 500 MB each on disk. The same method for the new game would have needed 44 to 110 GB — [Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- kajiya has a reference path tracer on one key and aims to match it — [README](https://raw.githubusercontent.com/EmbarkStudios/kajiya/main/README.md)
- Filament tests its materials in a white furnace (an evenly lit white room where nothing may gain or lose light) — [Filament guide](https://google.github.io/filament/Filament.md.html)

### Inferences

| # | Step | Why here | APIs | Gain / effort (my judgement) |
|---|---|---|---|---|
| 0 | GPU timer per pass; ray speed test | every later choice needs it | both | small / tiny |
| 1 | HDR resolve, auto exposure, bloom, dithering | stands alone; lamps at once look bright | both | **large / small** |
| 2 | Specular anti-aliasing, energy compensation, better ambient highlight term, lamp-size highlights | makes later reflections look right and calm | both | medium / small |
| 3 | Prepass, resolve, depth pyramid, then AO | AO is the first user and a good test | both | **large / medium** |
| 4 | Bindless table, one hit-shading function, reference view | base for 5, 6 and 9 | Vulkan | none by itself / medium |
| 5 | World lamp grid + probes with visibility, several bounces | replaces the flat ambient colour | Vulkan; OpenGL loads saved probes | **largest / large** |
| 6 | Reflections: rays for smooth surfaces, probes or cube map for rough ones | mirrors, wet asphalt, polished floor. Hits need step 5, or they look black | Vulkan; screen space + cube map in OpenGL | **large / medium** |
| 7 | Fog volume lit by lamps and probes | street and hallway; uses 5 for its base light | both | large / medium |
| 8 | Motion vectors, shared temporal filter | needed for noisier effects | both | small / medium |
| 9 | Per-pixel final gather over the caches | adds contact detail that probes miss | Vulkan | medium / large |
| 10 | Optional DLSS mode | last, because of licence and NVIDIA only | Vulkan | extra |

- Steps 6 and 7 can swap. If the street scene matters most, volumetric light may come first, since its lamp part needs only the existing shadow maps.

**Traps:**
1. **Rewriting to deferred first.** Months of work with no new light on screen, and MSAA becomes a problem.
2. **ReSTIR, full-resolution ReBLUR or Ray Reconstruction on this laptop.** Each takes most or all of the budget (sections 3, 5, 8).
3. **Copying NVIDIA SDK code** into an open repository (section 4).
4. **Separate ray shading for each effect.** They will disagree in brightness and double the work.
5. **Using the camera's lamp clusters for ray hits.** They end at the edge of the view (Doom says so outright).
6. **Averaging depth and normals** when resolving MSAA.
7. **Reflections before bounced light.** Mirrors would show rooms lit by a flat colour.
8. **AO multiplied over everything.** It should darken only indirect light, or lamps look dirty.
9. **Tuning brightness while exposure is still a fixed number.** Do step 1 before tuning lamps, or tune twice.

### Gaps
- No survey or data on "improvement per effort" exists that I could find. The ranking is my judgement from the frame designs above.
- No talk by a one-person team on build order was found.

---

## 10. What else makes a picture look best?

### Takeaway
Calm highlights, correct material energy and good end-of-frame colour cost almost nothing and are seen in every frame. In an MSAA engine **specular anti-aliasing is the most important one**, because MSAA does not smooth shiny sparkle.

### Cited Findings
- Valve: averaging normal maps in smaller mip levels loses roughness, so far surfaces look too shiny and sparkle. Store the lost variation as roughness per mip level — [Vlachos, GDC 2015](https://media.steampowered.com/apps/valve/2015/Alex_Vlachos_Advanced_VR_Rendering_GDC2015.pdf)
- Valve: dense meshes sparkle even without normal maps. Fix: raise roughness where the vertex normal changes fast across the pixel (a few shader lines with `ddx`/`ddy`). With MSAA also pass the normal twice, normal and `centroid`, and take the centroid one when the normal's squared length is 1.01 or more — [same](https://media.steampowered.com/apps/valve/2015/Alex_Vlachos_Advanced_VR_Rendering_GDC2015.pdf)
- A steadier version for forward and deferred: Tokuyoshi and Kaplanyan, JCGT 2021 — [paper](https://www.jcgt.org/published/0010/02/02/paper-lowres.pdf) (search excerpt)
- Valve uses 8x anisotropic filtering by default for colour and normal maps, and dithers the output against banding — [Vlachos, GDC 2015](https://media.steampowered.com/apps/valve/2015/Alex_Vlachos_Advanced_VR_Rendering_GDC2015.pdf)
- Rough metals come out too dark with the simple formula. A correction from the usual lookup table costs next to nothing — [Filament guide](https://google.github.io/filament/Filament.md.html)
- Real light units (lux, lumen, candela) and a camera with exposure let lamps be reused across scenes — [Filament guide](https://google.github.io/filament/Filament.md.html)
- Filament's list of colour tools is a good model: exposure, white balance, shadows/mid-tones/highlights, contrast, saturation, and several tone mappers including PBR Neutral, AgX, ACES and GT7 — [Filament GitHub](https://github.com/google/filament)
- Store light in RGB9E5 or RGBA16F. R11G11B10F shifts colours to green/yellow and shows bands — [Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- Contact shadows and small-scale occlusion bring back detail that rays miss — [same](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)

### Inferences
- Lamp-size highlights: soft shadows already treat lamps as having a size, but a point-like highlight on polished wood gives that away. A simple sphere/tube approximation, or LTC for flat panels (the white test chamber), would match. (General knowledge, not researched here.)
- Khronos PBR Neutral keeps product colours true. For dark, moody scenes with bright lamps and bloom, compare AgX and GT7 in the lab, since only an eye test decides.
- Write roughness **after** the anti-aliasing step into the prepass target, so reflections and highlights agree.

### Gaps
- Area-light methods and tone mapper comparisons were not researched in depth here.
