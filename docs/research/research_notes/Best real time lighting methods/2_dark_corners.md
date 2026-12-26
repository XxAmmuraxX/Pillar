# Dark corners and creases: ambient occlusion and small-scale contact darkening

Research date: 26 December 2026. Target: 1920 x 1080 on a laptop RTX 4050, 0.5 to 1.5 ms for this feature, forward renderer with 4x MSAA, OpenGL 4.5 and Vulkan 1.3.

**Words used.** AO = ambient occlusion, "how much of the surrounding light is blocked here". GTAO = ground-truth AO (screen-space). VBAO = GTAO with a visibility bitmask instead of two angles. RTAO = ray-traced AO. SSIM = similarity to a reference image, 1.0 is identical.

**How numbers were scaled to the RTX 4050 Laptop (all such numbers are estimates, marked "est.").** Notebookcheck's 3DMark Time Spy graphics medians are 12,958 for a desktop RTX 3070 and 8,152 for the RTX 4050 Laptop, so compute work is multiplied by about 1.6 ([Notebookcheck, read through a search summary, not the page itself](https://www.notebookcheck.net/NVIDIA-GeForce-RTX-3070-vs-NVIDIA-GeForce-RTX-4050-Laptop-GPU_10559_11457.247598.0.html)). For ray work a range of 1.6 to 2.0 is used, because no ray-tracing score for both cards was found. The RTX 3060 Laptop is about as fast as the 4050 Laptop, slightly faster ([Notebookcheck, through a search summary](https://www.notebookcheck.net/NVIDIA-GeForce-RTX-4050-Laptop-GPU-vs-GeForce-RTX-2060-Mobile_11457_9581.247598.0.html)), so its numbers are used almost unscaled.

## Which method gives the best final picture? (ranked recommendation)

### Takeaway
Best with ray queries: **short-range ray-traced AO**, half resolution, 2 rays per pixel (4 on "high"), temporal accumulation plus a depth- and normal-aware blur, about 1.1 to 1.4 ms (est.). Best without: **GTAO with a visibility bitmask (VBAO)**, full resolution, built on Intel's MIT-licensed XeGTAO, about 0.45 to 0.6 ms (est.). Build VBAO first: it runs everywhere, needs no motion vectors, and is still useful whichever bounced-light method wins. Ray-traced AO is only worth adding if bounced light comes from a probe grid; per-pixel ray-traced bounced light already contains it.

### Cited Findings
- The only direct measured comparison found: RTAO is "a substantial improvement over GTAO, being close to offline rendering quality", but costs far more. At 1080p on an RTX 3070, full-resolution GTAO took 0.388 ms and RTAO with 2 rays took 2.253 ms (June 2021) — [Waldner, KTH master's thesis](https://kth.diva-portal.org/smash/get/diva2:1574351/FULLTEXT01.pdf)
- id Software's DOOM: The Dark Ages ships per-pixel ray-traced bounced light **and** screen-space directional occlusion on top, "used for high frequency details", because not all geometry is in the acceleration structure (August 2025) — [Sousa, SIGGRAPH 2025, slide 29](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- Unreal 5 does the same: with Lumen on, ray-traced AO can't be used and "Short Range AO" replaces it, which is "basically screen space directional occlusion", useful for "micro details around small areas" (July 2024) — [NVIDIA UE 5.4 Raytracing Guide](https://dlss.download.nvidia.com/uebinarypackages/Documentation/UE5+Raytracing+Guideline+v5.4.pdf)
- Bevy replaced GTAO by VBAO outright because the quality gain was large enough, most of all on thin geometry such as chair legs (29 November 2024) — [Bevy 0.15 release notes](https://bevy.org/news/bevy-0-15/)

### Inferences
Ranking for this engine (picture first, then cost and work):

| Rank | Method | Why | Cost at 1080p, RTX 4050 Laptop (est.) |
|---|---|---|---|
| **1, with ray queries, if bounced light is a probe grid** | Short-range RTAO, half resolution, 2 rays, ~1 m, faded out | Only method that sees off-screen and hidden occluders; no halos | 1.1 to 1.4 ms with denoiser |
| **1, without ray queries (and first to build)** | VBAO, full resolution, 3 slices x 6 samples, 5x5 denoise | Best screen-space picture for almost no extra cost over GTAO; no motion vectors needed | 0.45 to 0.6 ms |
| 2 | VBAO with a small radius on top of per-pixel ray-traced bounced light | What the two leading engines ship. This becomes the best choice **with** ray queries if per-pixel bounced light is built | 0.3 to 0.6 ms |
| 3 | GTAO with bent normals (XeGTAO as it is) | Bent normals give better occlusion of reflections; worse halos than VBAO | 0.55 to 0.75 ms |
| 4 | AO painted or baked in material textures | Free, sharp, no flicker; only the object's own creases | ~0 |
| 5 | Screen-space contact shadows | Darkens direct light only; largely covered by the existing ray-queried shadows | 0.2 to 1 ms, weak estimate |
| 6 | Capsule AO for characters | Soft blob under characters that doesn't depend on the screen | well below 0.3 ms |
| 7 | HBAO+, CACAO, plain SSAO | Older look, no advantage left | no usable numbers |
| 8 | Distance-field AO | Needs a distance field per mesh, a big system for a soft result | about 1 ms, weak (3.7 ms on PS4) |

- Suggested build order: (1) depth prepass, (2) VBAO with MSAA-safe lookup in the material shader, applied only to indirect light, (3) motion vectors, (4) RTAO as a second producer of the **same** AO texture. Steps 1 and 2 are not wasted if RTAO is dropped later.
- Expected visible gain in the test places: large in the hallway, the mansion hall and the white chamber, where light is mostly indirect. Small on the sunlit plain, where direct sun dominates. AO multiplies only the flat ambient colour today, so its effect is limited until bounced light exists.

### Gaps
- No published measurement was found on an RTX 4050 Laptop for any method. All numbers for it are scaled.
- No independent image comparison of VBAO against RTAO was found, only VBAO against GTAO and RTAO against GTAO.

## How do the methods compare (quality, cost, artefacts, needs)?

### Takeaway
Screen-space methods cost 0.2 to 1 ms and all share one flaw: they can't see what the camera can't see. The bitmask version fixes the worst visible one (halos and dirt behind thin objects) for about 0.02 ms. Ray tracing fixes all of them, but costs roughly 6 times as much at full resolution (2 rays, denoiser included) and always needs a denoiser.

### Cited Findings

**Overview table.** "Measured" is from the linked source, "est." is scaled as described at the top.

| Method | Measured | RTX 4050 Laptop 1080p (est.) | Quality against ground truth | Typical artefacts | Needs |
|---|---|---|---|---|---|
| Classic HBAO / cache-aware HBAO | 2.43 / 1.26 ms, Quadro M6000, 1080p, no MSAA ([gl_ssao](https://github.com/nvpro-samples/gl_ssao)) | not scaled | Not radiometrically correct ([Jimenez 2016, search summary](https://www.activision.com/cdn/research/Practical_Real_Time_Strategies_for_Accurate_Indirect_Occlusion_NEW%20VERSION_COLOR.pdf)) | Halos, dither pattern that needs a blur | Depth; normals optional |
| HBAO+ | no ms found | - | Between HBAO and GTAO (judgement) | Halos behind foreground objects, reduced by an optional second depth layer ([HBAO+ readme copy](https://gitee.com/Jeffwolfman/HBAOPlus)) | Depth; normals optional |
| AMD CACAO | no ms found | - | AMD calls it highly optimised, gives no reference comparison ([AMD, v1.1.4 May 2025](https://gpuopen.com/fidelityfx-cacao/)) | Lowest preset has "noticeable degradation" ([manual](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/combined-adaptive-compute-ambient-occlusion/)) | Depth; normals optional |
| GTAO, original | 0.5 ms, PS4, 1080p, half resolution ([Jimenez 2016](https://www.iryoku.com/downloads/Practical-Realtime-Strategies-for-Accurate-Indirect-Occlusion.pdf)) | - | Matches ray-traced reference under its own assumptions | Thin objects too dark, off-screen occluders missing | Depth, normals, **temporal reprojection** |
| XeGTAO High | 0.56 ms RTX 2060 1080p; 1.4 ms RTX 3070 4K ([XeGTAO](https://github.com/GameTechDev/XeGTAO)) | **0.45 to 0.6 ms**, +25% with bent normals | Auto-tuned to a 512-ray reference | Halos and over-darkening, worse with larger radius | Depth; normals recommended; TAA optional |
| VBAO (bitmask) | GTAO + 0.01 to 0.02 ms, RTX 2080 1080p ([Therrien 2023](https://ar5iv.labs.arxiv.org/html/2301.11376)) | **0.45 to 0.6 ms** on an XeGTAO base | Closer than GTAO by eye; no error numbers published | Small light leaks at depth steps; off-screen still missing | As GTAO, plus one thickness value |
| VBAO with bounced colour (SSILVB) | 1.07 ms half to 4.33 ms full resolution, 1080p, GPU not stated ([same](https://ar5iv.labs.arxiv.org/html/2301.11376)) | not scaled | Adds near-field colour bounce | Light vanishes when its source leaves the screen; more flicker at half resolution | Also a lit colour buffer |
| RTAO full resolution, 2 rays | 2.25 ms RTX 3070 ([Waldner 2021](https://kth.diva-portal.org/smash/get/diva2:1574351/FULLTEXT01.pdf)) | 3.6 to 4.5 ms | Best | Noise around moving outlines, lag ("ghosting") | Acceleration structure, normals, **motion vectors, temporal filter, blur** |
| RTAO quarter of the pixels, 4 rays | 1.5 ms RTX 3060 Laptop 6 GB ([HTrace docs, vendor's own](https://ipgames.gitbook.io/htrace-ao/comparisons-with-unitys-ao/htrace-rtao-vs.-hdrp-rtao)) | about 1.5 to 1.7 ms; **1.1 to 1.4 ms with 2 rays** | "Minimal visual compromises" (vendor claim) | As above | As above, plus depth-aware upsample |
| Distance-field AO | 3.7 ms, PS4, full game scene ([Epic docs, search summary](https://dev.epicgames.com/documentation/en-us/unreal-engine/distance-field-ambient-occlusion-in-unreal-engine)) | - | Soft, large-scale only (judgement) | Loses thin and small shapes (judgement) | Distance field for every mesh |
| Capsule shadows / AO | 0.29 ms first character, +0.05 ms each further one, Radeon 7870, 1080p ([Epic docs](https://dev.epicgames.com/documentation/unreal-engine/capsule-shadows-overview-in-unreal-engine)) | well below 0.3 ms | Soft blob | Self-shadowing errors on odd shapes | Capsules on the skeleton, half resolution + depth-aware upsample |
| Screen-space contact shadows | 0.5 to 1.3 ms, base PS4 1080p ([Unity HDRP docs, search summary](https://docs.unity3d.com/Packages/hdrp/manual/Override-Contact-Shadows)); 1.5 to 2 ms, RX 480 1080p ([Keijiro, search summary](https://github.com/keijiro/ContactShadows)) | 0.2 to 1 ms, weak | Fine detail that shadow maps miss | Off-screen casters missing | Depth, one march per light |

**Measured picture quality, RTAO against GTAO** (SSIM against an offline Arnold render, RTX 3070, Unity, ray length 1 unit, June 2021) — [Waldner](https://kth.diva-portal.org/smash/get/diva2:1574351/FULLTEXT01.pdf)

| Scene | GTAO half / full res, high | RTAO 2 rays | RTAO 4 rays | RTAO 8 rays |
|---|---|---|---|---|
| Temple, moving rigid objects | 0.909 / 0.911 | 0.935 | 0.965 | 0.977 |
| Temple, skinned characters | 0.900 / 0.906 | 0.930 | 0.963 | 0.974 |
| Close-up of a face | 0.985 / 0.985 | 0.962 | 0.981 | 0.988 |

- More GTAO samples barely helped (0.9087 to 0.9089 from low to high); full resolution helped more. The remaining error is missing information, not noise — [same](https://kth.diva-portal.org/smash/get/diva2:1574351/FULLTEXT01.pdf)
- GTAO's visible faults there: edges too soft, no occlusion from objects off camera, dark halos, bright halos behind moving foreground objects. RTAO's: noise around outlines of moving objects, and lag, for example around moving eyelids and teeth — [same](https://kth.diva-portal.org/smash/get/diva2:1574351/FULLTEXT01.pdf)
- On the face, GTAO scored higher than RTAO with 2 rays, yet the author judged that the face looked "much more natural" with RTAO — [same](https://kth.diva-portal.org/smash/get/diva2:1574351/FULLTEXT01.pdf)

**Where the RTAO time goes** (RTX 3070, 1080p) — [same](https://kth.diva-portal.org/smash/get/diva2:1574351/FULLTEXT01.pdf)

| Rays per pixel | Rays | Temporal filter | Blur | Compose | Total |
|---|---|---|---|---|---|
| 2 | 1.05 | 0.31 | 0.81 | 0.08 | 2.25 ms |
| 4 | 2.00 | 0.31 | 0.81 | 0.08 | 3.20 ms |
| 8 | 3.88 | 0.30 | 0.80 | 0.08 | 5.05 ms |

- Short rays are cheaper: with 4 rays, tracing took 2.0 ms at length 2 and 3.9 ms at length 32 and above — [same](https://kth.diva-portal.org/smash/get/diva2:1574351/FULLTEXT01.pdf)
- Resolution (4 rays, total): 0.63 ms at 360p, 1.51 ms at 720p, 3.20 ms at 1080p — [same](https://kth.diva-portal.org/smash/get/diva2:1574351/FULLTEXT01.pdf)
- One ray per pixel is fine for far occlusion, "but for near field contact, we need to get to at least 2spp"; 2 rays plus denoising were "strikingly close" to ground truth (July 2018) — [NVIDIA](https://developer.nvidia.com/blog/rtx-coffee-break-ray-traced-ambient-occlusion-417-minutes/)
- Same laptop-class card, 1080p: Unity's own RTAO about 9.0 ms; HTrace with 4 rays: 4.5 ms with inline rays at full resolution, 2.8 ms with adaptive and 1.5 ms with quarter resolution. Vendor's own test — [HTrace docs](https://ipgames.gitbook.io/htrace-ao/comparisons-with-unitys-ao/htrace-rtao-vs.-hdrp-rtao)
- The acceleration structure must also hold objects outside the view. The Riftbreaker used the camera's view plus a 4 m margin (February 2021) — [Exor Studios article, read only through a search summary of a mirror](https://www.jikguard.com/news/implementing-raytraced-ambient-occlusion-in-the-riftbreaker)

**XeGTAO details** — [GameTechDev/XeGTAO](https://github.com/GameTechDev/XeGTAO) (2021, archived by Intel on 22 April 2024, so no more fixes)
- Three compute passes: depth to view space with a mip chain, main pass, 5x5 depth-aware denoise.
- High = 3 slices x 6 samples (18 per pixel) at full resolution. Medium costs about two thirds of High, Low two thirds of Medium.
- TAA is optional: the denoiser works alone, TAA only adds a temporal part.
- HLSL and DirectX only, no Vulkan or GLSL version. Normals can be made from depth if there are none.

**Visibility bitmask details** — [Therrien, Levesque, Gilet, January 2023](https://ar5iv.labs.arxiv.org/html/2301.11376)
- 32 sectors stored in one 32-bit integer per slice. Each sample blocks only the sectors between its front and an assumed back, so light can pass behind thin things.
- Sampling pass, RTX 2080, 1080p, 16 samples, radius 2: GTAO 1.12 ms, bitmask 1.13 ms, plus 0.3 ms denoise.
- Thickness is one constant for the whole scene, optionally growing with distance. Bevy's default is 0.25 ([Bevy source](https://github.com/bevyengine/bevy/blob/main/crates/bevy_pbr/src/ssao/mod.rs)), Filament's 0.5 m ([Filament Options.h](https://raw.githubusercontent.com/google/filament/main/filament/include/filament/Options.h)).
- The author publishes the changed inner loop and says an existing GTAO needs "only a few modifications". The page has **no licence statement** (11 May 2023) — [author's post](https://cdrinmatane.github.io/posts/ssaovb-code)

**Bent normals and occlusion of reflections**
- A bent normal is the average direction that is still open. XeGTAO computes it for about 25% more — [XeGTAO](https://github.com/GameTechDev/XeGTAO)
- In Filament, bent normals don't work together with the bitmask mode — [Options.h](https://raw.githubusercontent.com/google/filament/main/filament/include/filament/Options.h)
- Reflections can be darkened cheaply from the plain AO value, roughness and view angle (Lagarde's formula), or better with a cone around the bent normal — [Filament guide](https://google.github.io/filament/Filament.md.html), [Filament shader](https://raw.githubusercontent.com/google/filament/main/shaders/src/surface_ambient_occlusion.fs)
- Filament fades this out for very smooth surfaces, because otherwise it "can remove all reflections, which looks bad on metals" — [same shader](https://raw.githubusercontent.com/google/filament/main/shaders/src/surface_ambient_occlusion.fs)

### Inferences
- Half-resolution RTAO estimate: the thesis's numbers interpolated to 960 x 540 with 2 rays give about 0.3 ms for rays, 0.36 ms for filters and 0.05 ms for upsampling on the RTX 3070. Times 1.6 to 2.0 this is 1.1 to 1.4 ms. HTrace's 1.5 ms with twice the rays on a very similar laptop card supports it.
- One ray per pixel at full resolution would be about 0.6 ms of rays on the RTX 3070 and 0.9 to 1.2 ms on the 4050 Laptop, before the denoiser. Half resolution with 2 rays is the better use of the budget.
- The thesis is somewhat unfair to GTAO: it uses Unity's version, limited to 24 to 36 pixels of screen radius, not XeGTAO or VBAO.
- The bitmask matters for this engine's content: chandelier, lamp cords, window bars, columns and railings are exactly the thin shapes where plain GTAO makes dark smears.
- The missing off-screen occluders matter most in the narrow hallway: walls beside and behind the camera are never in the depth buffer. This is the strongest argument for rays there.
- Alternative to a bent normal with VBAO: average the directions of the open sectors. Not found in a shipped source, so treat it as an experiment.
- Mirrors and very smooth floors must not be multiplied by AO once they show real reflections, because the reflection ray or screen trace already contains the occlusion.

### Gaps
- No ms numbers for HBAO+ or CACAO on named hardware were found in primary sources.
- The Riftbreaker article's timings couldn't be opened.
- A July 2026 paper reuses hit points between neighbours for better RTAO at similar cost ([Jin et al., arXiv 2607.23122](https://arxiv.org/abs/2607.23122)). Only the abstract was readable: no timings, and no code licence seen.
- AMD's and Bend Studio's contact shadow costs were not found. Bend's page names no licence for its published code ([Bend Studio](https://bendstudio.com/blog/inside-bend-screen-space-shadows)).

## How do forward renderers with 4x MSAA do it well?

### Takeaway
Most engines avoid the problem: Bevy refuses to run it, Unreal's forward path has none, Unity warns about edges. Filament shows the good way: compute AO on a plain single-sample depth image, then let **each fragment in the material shader** pick AO texels that match its own depth. That fits MSAA and applies AO to indirect light only.

### Cited Findings
- Bevy (forward by default): AO requires MSAA off, otherwise it logs an error and skips the camera. It requires a depth and a normal prepass, and strongly recommends TAA, which "greatly reduces" noise (source read December 2026) — [Bevy ssao/mod.rs](https://github.com/bevyengine/bevy/blob/main/crates/bevy_pbr/src/ssao/mod.rs)
- Unreal forward renderer: "Screen Space Techniques (SSR, SSAO, Contact Shadows)" are listed as unsupported — [Epic docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/forward-shading-renderer-in-unreal-engine)
- Unity HDRP keeps AO on with MSAA "but instead uses non-MSAA depth", which can cause issues on edges. Its ray tracing doesn't support MSAA at all, and MSAA doesn't support its motion vectors (version 13.1) — [Unity HDRP docs](https://docs.unity3d.com/Packages/com.unity.render-pipelines.high-definition@13.1/manual/Anti-Aliasing.html)
- HBAO+: with MSAA input "only sample 0 is used", and one value per pixel is written to all samples — [HBAO+ readme copy](https://gitee.com/Jeffwolfman/HBAOPlus)
- NVIDIA's OpenGL sample does it exactly: it runs the whole effect once per sample with a sample mask, so 4x MSAA means 4 times the cost — [gl_ssao](https://github.com/nvpro-samples/gl_ssao), Apache 2.0
- Filament's material shader gathers 4 AO texels with their depths, compares them with **the fragment's own view-space depth**, and weights them ("in high quality mode we use a custom bilinear filter") — [surface_ambient_occlusion.fs](https://raw.githubusercontent.com/google/filament/main/shaders/src/surface_ambient_occlusion.fs)
- Filament's AO runs at half resolution by default (full is an option), with an edge threshold of 0.05. It offers GTAO with 4 slices x 3 steps and the bitmask, and recommends its strongest blur with GTAO — [Options.h](https://raw.githubusercontent.com/google/filament/main/filament/include/filament/Options.h)
- "The ambient occlusion term is only applied to indirect lighting" — [Filament guide](https://google.github.io/filament/Filament.md.html)
- Painted AO and screen-space AO are combined with the **smaller of the two**, not multiplied: `min(material.ambientOcclusion, ssao)` — [Filament surface_light_indirect.fs](https://raw.githubusercontent.com/google/filament/main/shaders/src/surface_light_indirect.fs)
- Godot resolves MSAA normals by **picking one real sample**, never averaging them. It does average depth — [Godot resolve.glsl](https://raw.githubusercontent.com/godotengine/godot/master/servers/rendering/renderer_rd/shaders/effects/resolve.glsl)
- The original GTAO also ran at half resolution and upsampled. It combined a 4x4 neighbourhood with 6 frames for 96 effective directions — [Jimenez 2016](https://www.iryoku.com/downloads/Practical-Realtime-Strategies-for-Accurate-Indirect-Occlusion.pdf)

### Inferences
Recommended recipe for this engine:

1. **Depth prepass with 4x MSAA**, same vertex results as the main pass (mark positions `invariant`). It also saves shading in the main pass, which is worth having with 24 lamps.
2. **Reduce depth to one sample per pixel by picking, not averaging.** An average at an edge is a surface that exists nowhere, and AO then draws an outline there. Sample 0 is simplest. In both APIs a compute shader can read the multisampled depth directly, so one code path is enough.
3. **Normals:** start by deriving them from depth in the AO shader (XeGTAO and CACAO both can). That needs no new target. Add a normal target to the prepass later if flat-shaded facets show up in the AO, or when RTAO's denoiser needs it. Use the geometric normal, not the normal-mapped one, for ray origins.
4. **Compute AO at full resolution**, one value and a view-space depth per pixel. VBAO is cheap enough that half resolution isn't needed.
5. **Look it up in the material shader with the fragment's own depth**, as Filament does. With MSAA the shader runs once per triangle in an edge pixel, so foreground and background each find their own AO. If no texel matches, take the one with the nearest depth.
6. **Multiply only indirect light.** Lamps, sun and glowing surfaces stay untouched. A full-screen multiply after shading is wrong here: it darkens direct light, and after tone mapping it also darkens fog.
7. Transparent surfaces aren't in the prepass and should skip the lookup.

- Without TAA, the noise pattern must **stay the same every frame**. A pattern that changes per frame only makes sense with temporal accumulation, otherwise it flickers.
- What works without TAA: VBAO/GTAO with 18 samples and a spatial denoiser, painted AO, capsules, contact shadows with fixed noise.
- What really needs temporal accumulation (its own, not full TAA): RTAO with 1 to 4 rays, and GTAO with only one slice. This needs motion vectors. A per-effect history is enough, and it doesn't conflict with MSAA because it works on single-sample images.
- Motion vectors are cheap to add in the prepass, as skinning already happens in compute: keep last frame's positions.
- The dynamic resolution (0.25 to 1) needs the AO radius in world units and history buffers that are reset or rescaled when the resolution changes.

### Gaps
- No source measures the cost or quality of the per-fragment lookup on a desktop card. Filament only gives "about 2.0 ms at 250 MHz on Pixel 4".
- No published 4x MSAA depth prepass cost for comparable scenes was found. It has to be measured here.
- Point 2's claim about outlines and point 5's MSAA advantage are reasoning from how MSAA works, not statements from a source.

## If real bounced light exists, is separate AO still needed? How is double darkening avoided?

### Takeaway
Yes, but with a small radius. A probe grid is too coarse for corners and contact, so it needs near-field AO. Per-pixel ray-traced light contains the large-scale darkening already, and shipped engines add only a screen-space detail layer to it. They never run two AO effects of the same scale together.

### Cited Findings
- DDGI (probe grid): "High frequency radiometric and geometric details are not reproduced", and it "combines effectively with complimentary rendering techniques such as Ray Traced Ambient Occlusion" — [NVIDIA RTXGI docs](https://github.com/NVIDIAGameWorks/RTXGI-DDGI/blob/main/docs/Algorithms.md)
- id Tech 8 (per-pixel rays, August 2025): 1 cosine-weighted ray per pixel at reduced resolution, light looked up in caches at the hit, stored as directional light. On top a screen-space march over the hemisphere stores the **average open direction**, used for fine occlusion, occlusion of reflections, and "contact shadows for every light" — [Sousa, slides 21 to 29](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- id Tech 8 whole bounced-light cost: about 2.05 ms on PS5 at 1440p, and about 1.7 ms on an RTX 4080 at 4K. The directional occlusion isn't listed in that table — [same, slide 31](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- Unreal's Lumen has a short-range, full-resolution AO "to add high frequency occlusion (contact shadows) which Screen Probes lack due to downsampling". The code uses the ordinary screen-space AO **only if** short-range AO is off, so they never stack (UE 5.4 era) — [UE cvar wiki](https://indxzero.github.io/ue544cvarwiki/articles/r.lumen.screenprobegather.shortrangeao)
- Unreal allows ray-traced AO only with Lumen disabled (July 2024) — [NVIDIA UE 5.4 guide](https://dlss.download.nvidia.com/uebinarypackages/Documentation/UE5+Raytracing+Guideline+v5.4.pdf)
- The GTAO paper gives the basic rule: keep occlusion exact near the point and **fade it to zero with distance**, because far occlusion is already in the (baked) indirect light — [Jimenez 2016](https://www.iryoku.com/downloads/Practical-Realtime-Strategies-for-Accurate-Indirect-Occlusion.pdf)
- The same paper shows that plain AO darkens corners too much, because light also bounces inside them. Its fix is a small formula that raises AO depending on the surface colour (white corners stay lighter). Filament ships it in three lines as `gtaoMultiBounce` — [Jimenez 2016](https://www.iryoku.com/downloads/Practical-Realtime-Strategies-for-Accurate-Indirect-Occlusion.pdf), [Filament shader](https://raw.githubusercontent.com/google/filament/main/shaders/src/surface_ambient_occlusion.fs)
- When rays carry bounced light, their hit distance makes AO essentially free in the same denoiser, as used in Watch Dogs: Legion — [NVIDIA blog, through a search summary](https://developer.nvidia.com/blog/nVIDIA-real-time-denoiser-delivers-best-in-class-denoising-in-watch-dogs-legion)
- Metro Exodus (2019) used both: screen-space AO for nearby detail, ray-traced AO for enclosed spaces — [GDC 2019 slides, through a search summary](https://developer.download.nvidia.com/video/gputechconf/gtc/2019/presentation/s9985-exploring-ray-traced-future-in-metro-exodus.pdf)
- Dissenting anecdote: one Unreal user finds that Lumen matches the path tracer better with short-range AO **off** — [Epic forum](https://forums.unrealengine.com/t/weird-ambient-occlusion-in-corners-in-ue5-lumen/1305381?page=2). So the effect can still over-darken in practice.

### Inferences
Rules against darkening twice, for this engine:

| Bounced light in use | What AO to add | Radius |
|---|---|---|
| Flat ambient (today) | VBAO or RTAO, large radius, colour-aware correction | 1 to 2 m |
| Probe grid | VBAO or RTAO, faded to zero at about half the probe distance | 0.5 to 1 m |
| Per-pixel rays | Only VBAO, for detail the rays blur away | 0.1 to 0.3 m |

- Always: multiply only the diffuse indirect part, use the smaller of painted and computed AO, use the colour-aware correction. These radii are starting values to tune, not sourced numbers.
- What near-field rays add over probes: dark contact under furniture and feet, creases, and less light leaking through thin walls, all without halos and also for off-screen objects.
- A natural next step after RTAO, once hits can look up a material: instead of counting a hit as black, return "probe light at the hit point times its surface colour". This is short-range bounced light. It replaces the blocked light by the right light, so it can't darken twice, and the same rays pay for it. Id Tech 8's final gather is the full-length version of this idea.
- So the choice between a probe grid and per-pixel rays decides whether RTAO is worth building. VBAO is safe in both cases.

### Gaps
- No talk was found that gives exact blend formulas and radii for probe grid plus AO in a shipped game.
- Lumen's SIGGRAPH 2022 slides and the Assassin's Creed Shadows 2025 slides were too large to open. They probably hold more detail on short-range AO and its cost.
- Whether Lumen's short-range AO traces the screen or real rays by default is contradictory in the sources: the cvar wiki was read as both 0 and 1. NVIDIA's guide describes it as screen-space.

## Which denoisers fit, and what are their licences and costs?

### Takeaway
XeGTAO's own 5x5 filter is enough for VBAO. For RTAO, write a small temporal filter plus a separable depth/normal-aware blur, following Microsoft's MIT-licensed sample and id Tech 8's design. **NRD is not permissively licensed**, needs a lot of inputs and memory, and is too expensive for AO alone.

### Cited Findings

| Denoiser | Licence | Cost | Needs | Fits? |
|---|---|---|---|---|
| XeGTAO 5x5 depth-aware | MIT ([repo](https://github.com/GameTechDev/XeGTAO)) | Included in the 0.56 ms (RTX 2060) | Depth edges from the main pass | **Yes, for VBAO** |
| Microsoft real-time denoised RTAO sample (based on SVGF) | MIT ([licence](https://raw.githubusercontent.com/microsoft/DirectX-Graphics-Samples/master/LICENSE)) | Not stated | Motion vectors, normals, depth | **Yes, as the model for RTAO** |
| Hybrid-rendering sample (Vulkan, 2021) | MIT ([repo](https://github.com/diharaw/hybrid-rendering)) | Not stated for AO | Motion vectors, normals, depth | **Yes, simplest example in Vulkan** |
| id Tech 8 design (no code) | - | Denoise 0.27 + upscale 0.69 ms, PS5 1440p; 0.52 + 0.45 ms, RTX 4080 4K, for coloured light ([slide 31](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)) | Normals, depth, hit distance | Good pattern |
| NVIDIA NRD, ReBLUR | **NVIDIA RTX SDKs licence, not open source** ([licence](https://raw.githubusercontent.com/NVIDIA-RTX/NRD/master/LICENSE.txt)) | 2.55 ms diffuse + specular, RTX 4080, 1440p; 148 MB at 1080p ([readme v4.18.1](https://github.com/NVIDIA-RTX/NRD)) | Motion vectors, normal + roughness, view depth | **No** |
| NVIDIA NRD, SIGMA | Same | 0.40 ms, RTX 4080, 1440p | Same | For shadows, not AO |
| AMD FidelityFX Denoiser | Part of the MIT FidelityFX SDK ([AMD, search summary](https://gpuopen.com/manuals/fidelityfx_sdk/license/)) | Not stated | Motion vectors, normals, depth | Only shadow and reflection versions documented ([manual](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/denoiser/)) |

- NRD's licence allows distribution of components "in object code form" and forbids using the SDK in a way that would make it "subject to an open source software license" — [NRD LICENSE.txt](https://raw.githubusercontent.com/NVIDIA-RTX/NRD/master/LICENSE.txt)
- NRD has AO-only variants ("OCCLUSION", "DIRECTIONAL_OCCLUSION") but publishes no timings for them. It supports D3D11, D3D12 and Vulkan; OpenGL isn't mentioned — [NRD readme](https://github.com/NVIDIA-RTX/NRD)
- Microsoft's sample: 1 ray per pixel (or half by checkerboard), full or quarter resolution with bilateral upsampling. Steps: reproject by motion vectors with depth/normal checks; clamp history to the local 9x9 average and spread; one 3x3 depth/normal-aware blur with changing width; extra blur only where history is short — [sample readme](https://github.com/microsoft/DirectX-Graphics-Samples/blob/master/Samples/Desktop/D3D12Raytracing/src/D3D12RaytracingRealTimeDenoisedAmbientOcclusion/readme.md)
- Hybrid-rendering sample: 1 ray at reduced resolution, 8x4 pixels packed in one 32-bit integer, history clamp over 17x17 pixels, then a plain separable Gaussian, only in screen tiles that have any occlusion. Slight moving noise remains — [author's article](https://diharaw.github.io/post/adventures_in_hybrid_rendering)
- id Tech 8: separable "bilateral" Gaussian weighted by normal, depth and hit distance at trace resolution, 4-tap depth/normal-aware upscale, then a temporal filter with a per-pixel frame counter — [Sousa, slide 22](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- Unity's RTAO in the thesis: temporal 0.31 ms + blur 0.81 ms at 1080p on an RTX 3070 — [Waldner 2021](https://kth.diva-portal.org/smash/get/diva2:1574351/FULLTEXT01.pdf)

**Licences of AO code worth porting**

| Code | Licence |
|---|---|
| Intel XeGTAO (HLSL) | [MIT](https://github.com/GameTechDev/XeGTAO) |
| AMD CACAO (HLSL and GLSL) | [MIT](https://gpuopen.com/fidelityfx-cacao/) |
| NVIDIA gl_ssao (OpenGL, HBAO) | [Apache 2.0](https://github.com/nvpro-samples/gl_ssao) |
| NVIDIA HBAO+ | [NVIDIA Source Code License (1-Way Commercial)](https://gitee.com/Jeffwolfman/HBAOPlus), read from a third-party copy |
| Filament (GTAO with bitmask, material-shader lookup) | [Apache 2.0](https://raw.githubusercontent.com/google/filament/main/LICENSE) |
| Bevy (VBAO, WGSL) | [MIT or Apache 2.0, your choice, except where a file says otherwise](https://raw.githubusercontent.com/bevyengine/bevy/main/README.md) |
| Therrien's bitmask snippets | [None stated](https://cdrinmatane.github.io/posts/ssaovb-code), so write from the paper |

### Inferences
- A single AO value is much easier to denoise than coloured light: one channel, no bright outliers. A full SVGF with five blur passes isn't needed.
- At half resolution the two RTAO filters should cost about 0.6 to 0.7 ms on the 4050 Laptop (est. from the thesis numbers). A tighter blur than Unity's can lower this.
- Fixing noise around moving outlines: shoot more rays only where history is short (Microsoft's sample blurs more there instead), and use VBAO's value there as a first guess.
- Without motion vectors, 8 rays at half resolution with a blur only would be the fallback. It would cost about 2.2 to 2.8 ms (est.) and still show some blotches, so motion vectors are the better investment.
- Filament's and Bevy's bitmask AO shaders are the best permissively licensed references for the bitmask part. Filament's are the closer match, since they are GLSL-like and run on OpenGL and Vulkan (general knowledge, not checked here). Check each file's header before copying.

### Gaps
- No timings were found for SVGF/A-trous on AO alone, for Microsoft's sample, or for ReBLUR's occlusion variants.
- AMD's newer "FSR Ray Regeneration" lists an AO signal ([AMD manual, search summary](https://gpuopen.com/manuals/fsr_sdk/techniques/denoising/)). Its hardware needs and licence weren't checked.
