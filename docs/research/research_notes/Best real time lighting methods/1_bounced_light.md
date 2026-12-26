# Bounced light (diffuse global illumination) in real time, state of late 2026

Researched 26 December 2026. "Est. 4050L" always means **my estimate** for an RTX 4050 Laptop at 1920x1080, never a measurement. How the estimates are made is in the next section. Everything marked "Inference" is my reasoning, not a source.

## Which method should this engine pick? (ranked answer)

### Takeaway
**With ray queries: irradiance probe volumes updated by rays, whose hits are lit through a world-space cache, plus a half-resolution "one ray per pixel" final gather on top (the design shipped in DOOM: The Dark Ages, with an early version in Indiana Jones and the Great Circle). Build the probes first: they need no G-buffer, no denoiser and no motion vectors.** Without ray queries (OpenGL, older cards): **the same probe volumes, filled by a ray tracer written as a compute shader**, with fewer rays per frame and without the final gather.

### Ranking for cards with ray queries

| Rank | Method | Picture | Est. 4050L, 1080p | Fits forward + 4x MSAA today? | Main reason for the rank |
|---|---|---|---|---|---|
| **1** | Ray-updated probe volumes + world hash cache + half-res final gather (idTech 8 design) | Very good: bounce, colour bleeding and soft indirect shadows down to small objects | ~1.3 to 2.2 ms for id's tuned code; plan 2 to 4 ms for a first version | Probes: yes. Final gather: needs a depth + normal prepass, a denoiser, and motion vectors for its temporal filter | Best picture that fits the budget; can be built in stages that each look finished; proven at 60 Hz |
| 2 | Probe volumes only (DDGI family) | Good and very stable, but soft: no contact shadows from bounced light, leaks at thin walls | ~1.7 to 2.2 ms for 4,096 probes x 144 rays per frame | **Yes, as is** | It is stage 1 of rank 1 |
| 3 | Surfels + probes (EA GIBS) | Very good | ~2 to 3 ms | Needs a G-buffer to place surfels | Same class of picture, but over 50 compute shaders per frame; too much for one person |
| 4 | Screen probes + world hash cache (AMD GI-1.x) | Very good | ~4 to 7.5 ms | Needs depth, normals, motion vectors, denoiser | MIT code, but DirectX 12; dearer |
| 5 | ReSTIR GI + world cache | Best detail of all | ~7 ms in small scenes, far more in large ones, incl. a neural denoiser | Needs G-buffer, motion vectors, strong denoiser | Over budget; quality depends on DLSS Ray Reconstruction |
| 6 | Lumen-like | Very good | ~7 to 10 ms incl. reflections (Epic setting) | **No**: Epic says it isn't compatible with forward shading | Huge system |
| 7 | 3D radiance cascades (Split RC, July 2026) | Promising, reacts in one frame | above 11.5 ms | Needs G-buffer | Too slow and too young |
| 8 | ReSTIR PT | Reference-like | tens of ms | as 5 | For RTX 4080 to 5090 class cards |

### Ranking for OpenGL / cards without ray queries

| Rank | Method | Est. 4050L | Why |
|---|---|---|---|
| **1** | **Same probe volumes, rays traced in a compute shader through an own BVH** | ~1.5 ms buys roughly 300,000 to 400,000 rays per frame | Same data, same lookup shader, same look. Only the update is slower. Works in OpenGL 4.5. MIT code exists |
| 2 | Same probe volumes, filled once at level load (or in the editor) and then frozen or slowly refreshed | ~0.5 to 1 ms (lookup only) | For weak cards. Moving lamps then don't change the bounce |
| 3 | Distance-field GI (AMD Brixelizer GI, Godot SDFGI) | ~2.3 ms + field update | MIT, but Brixelizer is DX12/Vulkan only and needs a G-buffer; SDFGI ignores moving occluders |
| 4 | Screen-space bounce (SSILVB) | ~1.4 ms half-res, ~3.9 ms full-res | Good as an addition for small details, bad alone: light vanishes when its source leaves the screen |
| 5 | Voxel cone tracing | ~9 ms | Slowest of the old methods and leaks through thin walls |

### Cited Findings
- idTech 8's pipeline per frame: update light grid → sample world visibility with rays → shade into a world radiance cache → update irradiance volumes → final gather → denoise → upscale. Used in Indiana Jones (early version) and DOOM: The Dark Ages (final version), at 60 Hz or more on all platforms. Date: August 2025 — [Sousa, "Fast as Hell: idTech 8 Global Illumination", SIGGRAPH 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- NVIDIA describes DDGI probes as "for forward or deferred renderers", "no denoising necessary", "independent of screen resolution and framerate" — [Marrs, RTXGI talk, March 2020](https://developer.download.nvidia.com/rtx/rtxgi/NVIDIA-RTXGI-03-23-2020-v2.pdf)
- EA dispatches "over 50 compute shaders each frame" for GIBS, 6 of which trace rays — [Apers, SIGGRAPH 2024](https://advances.realtimerendering.com/s2024/content/EA-GIBS2/Apers_Advances-s2024_Shipping-Dynamic-GI.pdf)
- "Lumen is not compatible with Forward Shading." — [Epic docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-technical-details-in-unreal-engine)

### Inferences: build order
1. **Stage A, probes (Vulkan ray query).** One volume placed around the level or following the camera, about 1 to 2 m spacing indoors. Octahedral irradiance + distance per probe. Sample it in the existing forward shader in place of the flat ambient colour. No other pass changes, and every MSAA edge fragment gets the right light by itself. This alone removes the flat ambient look in all five test places.
2. **Stage B, hit lighting with infinite bounces.** At a hit: average material colour x (direct light with the cached shadow maps + last frame's probes). Then the hash cache, once the number of hits makes it worthwhile.
3. **Stage C, final gather.** Needs a depth + normal prepass. Half resolution, 1 ray per pixel, no lighting work at the hit, only cache reads. Store 2-band spherical harmonics, so normal maps still work in the forward shader. Spatial denoise first; temporal filter once motion vectors exist.
4. **Stage D, fallback.** Swap `rayQuery` for a compute BVH in the same probe update shader.
- The probe volumes can also feed two other weak spots: fog lit by the room, and a rough reflection colour in place of flat grey. idTech 8 does both from the same data (froxel irradiance volume; reflection probes re-fitted with frame irradiance), see the [same talk](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf).

### Gaps
- No source measured any of these methods on an RTX 4050 Laptop. The estimates must be replaced by own measurements at stage A.
- I found no published timing for probes or a final gather in a forward renderer with 4x MSAA.

---

## How do the methods compare in picture, cost, needs, reaction and artefacts?

### Takeaway
Methods that fit 2 to 5 ms on this card are probe volumes, the idTech 8 hybrid, surfels, distance-field GI at half resolution and screen-space methods. ReSTIR, Lumen at full quality, 3D radiance cascades and AMD GI-1.x are above or at the edge of the budget.

### Inferences: how numbers were scaled to the RTX 4050 Laptop
3DMark Time Spy **graphics** scores:

| Card | Score | Multiply its ms by |
|---|---|---|
| **RTX 4050 Laptop** | median ~8,150 to 8,330 (range 5,107 to 9,040) | 1 |
| RTX 2060 | 8,096 | ~1.0 |
| RTX 2080 | 11,061 | ~1.3 |
| RX 7600 XT | 11,206 | ~1.4 |
| RTX 2080 Ti | 13,832 | ~1.7 |
| RTX 3080 | 17,967 | ~2.2 |
| RX 6900 XT | 19,969 | ~2.4 |
| RTX 3090 | 20,041 | ~2.4 |
| RTX 4080 | 27,724 | ~3.4 |
| RTX 4090 | 36,676 | ~4.4 |

Sources: [ComputerBase, July 2024](https://www.computerbase.de/2024-07/3dmark-time-spy-benchmark/) for the desktop cards, [Notebookcheck](https://www.notebookcheck.net/NVIDIA-GeForce-RTX-4050-Laptop-GPU-Benchmarks-and-Specs.675695.0.html) for the 4050 Laptop (read through a search extract, the page itself refused access).
- **A desktop RTX 2060 is the best stand-in for this laptop card.** The 4050 has newer ray hardware, so its ray passes should be somewhat faster than a 2060's.
- Consoles: id says an RTX 4080 has roughly 4x the TFLOPS of the consoles ([Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)). With the table above, the 4050 Laptop is about as fast as a PS5 / Xbox Series X in shader work. It has less memory bandwidth, so I use a factor of 1.0 to 1.3.
- These factors ignore memory bandwidth, ray hardware generation and laptop power limits. Expect errors of ±40 %.

### Cited Findings: measured cost

| Method | Measured | Card, resolution | Est. 4050L at 1080p | Source, date |
|---|---|---|---|---|
| **DDGI probes**, stress test: 16,384 probes x 144 rays, all updated each frame | 2.71 ms (rays 1.05, update 1.22, lookup 0.44) | RTX 2080 Ti, 1080p | ~4.5 ms | [Marrs 2020](https://developer.download.nvidia.com/rtx/rtxgi/NVIDIA-RTXGI-03-23-2020-v2.pdf) |
| same | **6.08 ms** (2.34 / 2.81 / 0.93) | **RTX 2060**, 1080p | ~6 ms | same |
| same, no ray hardware | 11.64 ms (8.53 / 2.11 / 1.00) | GTX 1080 Ti, 1080p | see fallback section | same |
| DDGI, 22x14x32 probes, Sponza | 3.98 ms (update 3.28, lookup 0.70) | RTX 2080 Ti, 1080p | ~6.7 ms | [SDFDDGI paper, 2020](https://ar5iv.labs.arxiv.org/html/2007.14394) |
| **idTech 8 hybrid** | 1.9 ms one after another, 1.4 ms with async compute (world rays 0.27, cache 0.21, volumes 0.08, final gather 0.535, denoise 0.18, upscale 0.59) | Xbox Series X, 1440p | ~1.3 to 1.7 ms | [Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf) |
| same | ~2.05 / ~1.55 ms | PS5, 1440p | | same |
| same | ~2.11 / ~1.71 ms | Xbox Series S, 900p | | same |
| same | ~1.7 ms (0.091 / 0.109 / 0.07 / 0.5 / 0.52 / 0.445) | RTX 4080, 4K | ~2.1 ms | same |
| **EA GIBS** surfels + probes | 2.5 ms average, below 3 ms peak (3.2 ms before optimising; 6 ms in 2021 on PS5) | Xbox Series X, 1440p, ~100k surfels, ~25k probes, max 200k rays | ~2 to 3 ms | [Apers 2024](https://advances.realtimerendering.com/s2024/content/EA-GIBS2/Apers_Advances-s2024_Shipping-Dynamic-GI.pdf) |
| **AMD GI-1.0** | 1.91 to 3.43 ms, 1/4 ray per pixel | RTX 3080, 1080p | ~4.2 to 7.5 ms | [GI-1.0 paper](https://ar5iv.labs.arxiv.org/html/2310.19855) (tests Sept 2022) |
| same | 1.93 to 3.12 ms | RX 6900 XT, 1080p | ~4.7 to 7.6 ms | same |
| **Lumen**, software rays, indirect only | 2.6 ms, against 2.4 ms for GI-1.0 | card and size not clear for this figure | | same paper, fig. 21 |
| **Lumen**, Epic setting, GI + reflections | ~8 ms | current consoles, 1080p internal | ~7 to 10 ms | [Epic performance guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-performance-guide-for-unreal-engine) |
| **Assassin's Creed Shadows** ray-traced GI, quarter resolution | 4.30 / 5.00 ms | Xbox Series X / PS5, 1440p | ~3 to 5 ms | [Wccftech on the GDC 2025 talk](https://wccftech.com/assassins-creed-shadows-2tb-data-baked-lighting-rt-performance-strong-xbox-series-x/) (press, not checked in the slides) |
| **ReSTIR GI**, first paper | adds 8 to 18 ms, without denoiser | RTX 3090, 1080p | ~19 to 44 ms | [Ouyang et al. 2021](https://diglib.eg.org/bitstream/handle/10.1111/cgf14378/v40i8pp017-029.pdf) |
| **ReSTIR GI + world cache** (Bevy Solari 0.18) | GI passes 0.61 ms (small scene) to 3.65 ms (Bistro); world cache 0.11 to 0.78 ms; **DLSS Ray Reconstruction 6.1 ms** | RTX 3080 at base clocks, 1600x900 → 3200x1800 | GI ~1.9 to 11.5 ms + cache ~0.2 to 1.7 ms + denoiser ~5 ms | [Solari 0.18, Dec 2025](https://jms55.github.io/posts/2025-12-27-solari-bevy-0-18) |
| **ReSTIR PT Enhanced** | 37.1 → 12.6 ms in the paper's figure 1; press: average ~35 → 15 ms | press: RTX 5880 Ada, 1080p | tens of ms | [NVIDIA, May 2026](https://research.nvidia.com/labs/rtr/publication/lin2026restirptenhanced/), [TechSpot](https://techspot.com/news/112130-nvidia-research-promises-2x-3x-faster-path-tracing.html) |
| **Split Radiance Cascades** (3D) | 11.5 ms, single frame, one bounce, without G-buffer and shadow rays | RTX 3080 Laptop, San Miguel | above 11.5 ms | [Freeman & Sannikov, July 2026](https://www.alphaxiv.org/abs/2607.20384) |
| **Brixelizer GI** (distance fields, no ray hardware) | ~1.7 ms, half-res internally | RX 7600 XT, 1080p | ~2.3 ms | [AMD, GDC 2024](https://gpuopen.com/gdc-presentations/2024/GDC2024_GI_with_AMD_FidelityFX_Brixelizer.pdf) |
| same | ~2.2 ms | RTX 4080, 4K | | same |
| **SDF probes** (SDFDDGI) | 1.67 ms | RTX 2080 Ti, 1080p | ~2.8 ms | [SDFDDGI 2020](https://ar5iv.labs.arxiv.org/html/2007.14394) |
| **Voxel cone tracing** (64³) | 5.24 ms (voxelise 3.31, trace 1.93) | RTX 2080 Ti, 1080p | ~8.8 ms | same |
| Denoised per-pixel ray GI | 4.13 ms (rays 2.23, denoise 1.90) | RTX 2080 Ti, 1080p | ~6.9 ms | same |
| **SSILVB** screen-space bounce | half-res 1.07 ms; full-res 2.93 ms (16 samples, incl. denoise) | 1080p; the paper names RTX 2080 only for its AO table | ~1.4 / ~3.9 ms | [Therrien et al. 2023](https://ar5iv.labs.arxiv.org/html/2301.11376) |
| **Neural Irradiance Volume** | 0.19 to 1.35 ms; the largest model 5.16 ms on RTX 2080 Ti | RTX 4090, 1080p | up to ~8.7 ms full-res, ~2.2 ms half-res | [arXiv 2602.12949, Feb 2026](https://arxiv.org/html/2602.12949) |
| **Baked lightmaps** | near nothing at runtime; bake 4 to 10 hours per DOOM Eternal level; "usually below 1 minute" for a medium scene in Godot's GPU baker | | ~0 | [Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf), [Godot docs](https://docs.godotengine.org/en/stable/tutorials/3d/global_illumination/introduction_to_global_illumination.html) |

### Cited Findings: needs, reaction to light changes, artefacts

| Method | G-buffer? | Denoiser / history / motion vectors? | Reaction when a lamp moves or goes out | Typical artefacts |
|---|---|---|---|---|
| DDGI probes | No | No denoiser; history lives in the probes; no motion vectors | Lag by design; "a minimum latency when lighting changes" ([RTXGI docs](https://raw.githubusercontent.com/NVIDIAGameWorks/RTXGI-DDGI/main/docs/Algorithms.md)). Can be sped up, see below | Leaks at thin walls, missing small indirect shadows |
| idTech 8 hybrid | Depth + normal per pixel | Spatial denoise, 4-tap upscale, temporal filter; TAA "acts as another temporal filter" ([talk](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)) | One cascade + one local volume updated per frame, ~20,000 cache cells re-lit per frame | Softer directional detail at low settings; geometry missing from the ray world needs screen-space occlusion |
| GIBS | Yes, spawns surfels from it | Accumulates in surfels; half-res apply + cheap upscale | Amortised; probes give the first estimate in new places | Leaks from ray offsets and dark probes, both fixed in 2024 ([talk](https://advances.realtimerendering.com/s2024/content/EA-GIBS2/Apers_Advances-s2024_Shipping-Dynamic-GI.pdf)) |
| GI-1.0 | Depth + normals | Temporal + spatial denoiser, motion vector for every pixel | Built for low latency (single temporal reuse) | Leaks from cell size; loses bounce when the reflector is off screen; darkening bias ([paper](https://ar5iv.labs.arxiv.org/html/2310.19855)). GI-1.2 (Nov 2025) added a second bounce in the cache, still darker than path tracing ([AMD](https://gpuopen.com/learn/gi-1-2-multibounce-indirect-rendering/)) |
| Lumen | Yes; no forward shading | Heavy history | When a light is toggled, "the lighting in the scene changes too slowly causing it to fade" ([Epic](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-technical-details-in-unreal-engine)) | Walls thinner than 10 cm leak (same page) |
| ReSTIR GI + cache (Solari) | Yes | Needs DLSS Ray Reconstruction in practice; NVIDIA only | "Stable under static conditions, but reacts pretty fast under dynamic conditions" | Light leaks at object edges: "one of Solari's worst forms of artifacts" ([author, Dec 2025](https://jms55.github.io/posts/2025-12-27-solari-bevy-0-18)); pops when cache cell sizes change, still unsolved ([Apr 2026](https://jms55.github.io/posts/2026-04-12-solari-bevy-0-19)) |
| SHaRC | No (world cache) | It is a cache, not a full method; its own accumulation | Standard accumulation "may react too slowly" for flashlights; has an optional responsive mode ([guide](https://github.com/NVIDIAGameWorks/Spatial-Hash-Radiance-Cache/blob/main/docs/Integration.md)) | Bad when a ray is shorter than a cell |
| NRC (neural) | No | Trains while running; needs Tensor cores | not measured in sources | NVIDIA calls it "currently experimental" ([repo](https://github.com/NVIDIA-RTX/RTXGI)) |
| Split Radiance Cascades | Yes | Works in a single frame, history optional | Immediate in single-frame mode | Leaks that brighten shadows, lost detail ([alphaXiv extract](https://www.alphaxiv.org/abs/2607.20384)) |
| Brixelizer GI | Yes + motion vectors + history | Denoiser | "Changes to lighting/geometry take effect only when they are in view" ([AMD](https://gpuopen.com/gdc-presentations/2024/GDC2024_GI_with_AMD_FidelityFX_Brixelizer.pdf)) | Small details lost; bounce colour only from things already seen |
| Godot SDFGI | Depth + normals | ~30 frames to converge by default | Moving lights yes; moving occluders **no** ([docs](https://docs.godotengine.org/en/stable/tutorials/3d/global_illumination/using_sdfgi.html)) | Leaks, visible cascade shifts |
| Voxel cone tracing (Godot VoxelGI) | Depth + normals | No | Real time | Thin walls leak; surfaces should be a voxel thick ([docs](https://docs.godotengine.org/en/stable/tutorials/3d/global_illumination/introduction_to_global_illumination.html)) |
| SSILVB | Depth, normals, lit colour | Denoise pass | Immediate | "If direct light leaves the screen, the indirect lighting disappears"; halos ([paper](https://ar5iv.labs.arxiv.org/html/2301.11376)) |
| Neural Irradiance Volume | Position + normal | None | **Fixed light**: trained per static scene, ~5 min (Cornell box) to ~30 min (Sponza) on an RTX 4090 ([paper](https://arxiv.org/html/2602.12949)) | Moving objects don't affect the bounce |
| Lightmaps | No | No | **None**: "Baked, and therefore not real-time" ([Godot](https://docs.godotengine.org/en/stable/tutorials/3d/global_illumination/introduction_to_global_illumination.html)) | Leaks, seams, banding, compression blocks ([Sousa](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)); movers need a second system |

Cells without a link (mostly the G-buffer and denoiser columns for Lumen, Godot, Brixelizer and lightmaps) are general knowledge of these methods, not checked in a source today.

### Cited Findings: fixing probe problems
- **Leaks through walls**: each probe stores distances, and a statistical test decides whether a probe can see the surface. EA took this over for its own probes in 2024; without it, dark probes leaked through the stadium stands. EA found distance resolution matters more than light resolution: 14x14 texels for distance, 6x6 for irradiance, borders included — [Apers 2024](https://advances.realtimerendering.com/s2024/content/EA-GIBS2/Apers_Advances-s2024_Shipping-Dynamic-GI.pdf). The original recipe is 8x8 irradiance and 16x16 distance — [Majercik et al., "Scaling Probe-Based GI", 2021](https://ar5iv.labs.arxiv.org/html/2009.10796)
- **Surfaces shadowing themselves**: one bias value, default 0.3, "worked well for most scenes" — [same](https://ar5iv.labs.arxiv.org/html/2009.10796)
- **Probes inside walls**: rays that hit back faces count as black and shorten the stored distance by 80 %. With more than 25 % back faces the probe is moved (5 steps), or switched off if it stays inside — [same](https://ar5iv.labs.arxiv.org/html/2009.10796). In RTXGI a probe may move at most 45 % of the grid spacing — [RTXGI DDGIVolume docs](https://raw.githubusercontent.com/NVIDIAGameWorks/RTXGI-DDGI/main/docs/DDGIVolume.md)
- **Wasted probes**: 30 to 80 % of the probes can be switched off in many scenes — [Marrs 2020](https://developer.download.nvidia.com/rtx/rtxgi/NVIDIA-RTXGI-03-23-2020-v2.pdf); sleeping probes gave 30 to 50 % more speed — [Majercik 2021](https://ar5iv.labs.arxiv.org/html/2009.10796)
- **Spacing**: NVIDIA recommends one probe every 2 to 3 m and says sparse grids often look better than dense ones — [RTXGI docs](https://raw.githubusercontent.com/NVIDIAGameWorks/RTXGI-DDGI/main/docs/DDGIVolume.md)
- **Large levels**: id uses 6 nested volumes of 16x16x16 around the camera **plus hand-placed local volumes** of 10x10x10. Only one cascade and one local volume are updated per frame, with 16, 32 or 64 rays per probe. 64 MB, or 30 MB on weak machines — [Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- **Slow reaction**: when a texel changes by more than 25 %, history is reduced by 0.15; above 80 % it is thrown away. For a large light change, history is reduced by 50 % for 10 frames — [Majercik 2021](https://ar5iv.labs.arxiv.org/html/2009.10796)

### Inferences
- **Reaction time in numbers.** If a share *h* of the old value is kept each frame, 90 % of a change arrives after ln(0.1)/ln(h) frames: h = 0.97 → 76 frames (1.3 s at 60 fps), 0.90 → 22 frames (0.37 s), 0.80 → 10 frames (0.17 s). The engine knows on the CPU which lamp changed, so it can lower *h* only for probes in that lamp's reach. That suits the swinging lamp and a lamp being switched off.
- **Keep ray directions fixed per probe near moving lamps.** Random directions flicker when *h* is low; fixed ones give a small constant error, which the eye forgives. RTXGI already uses fixed rays, but only for probe placement.
- **Hallway sizes.** A 20 x 3 x 3 m hallway with 1 m spacing needs only a few hundred probes; the mansion hall perhaps 2,000 to 4,000. All can be updated every frame. With a cost proportional to ray count, 4,096 probes x 144 rays would cost about a quarter of the ray and update time of the stress test plus the full lookup: ~2.2 ms from the RTX 2060 numbers, ~1.7 ms from the RTX 2080 Ti numbers.
- **What probes can't do:** a chair leg's soft shadow in bounced light, or the darkening under a door. That detail is smaller than the probe spacing. The final gather adds it, which is why rank 1 is above rank 2.
- **Baked light, honestly:** for a static room with static lamps, lightmaps still give the cleanest result per millisecond. For this engine they fail on the main scene: the bounce of a swinging lamp can't be baked. "Baked sky and sun + live lamps" would need two systems and a rebake after each edit. id measured exactly this pain and dropped lightmaps.

### Gaps
- Brixelizer GI's 1.7 ms: the talk doesn't say whether the distance-field update is included.
- GI-1.1 and GI-1.2: no timings found.
- Snowdrop (The Division, Avatar) and Northlight (Alan Wake 2): I found no published timings I could open.
- Screen-space radiance cascades (Path of Exile 2): no primary source with ms found.
- SHaRC and NRC: no official ms figures found.
- ReSTIR PT Enhanced: the PDF was too large to open; the 1080p averages come from the press, which disagrees about the test card (RTX 5880 Ada or "5080-equivalent").
- SDFDDGI contradicts itself: "within 1 ms" in figure 1, 1.67 ms in its table.
- I did not check patents.

---

## Which praised games use what, especially dark interiors?

### Takeaway
The best-fitting role models are **Metro Exodus Enhanced Edition** (dark tunnels, ray-traced GI + DDGI for further bounces), **Indiana Jones** and **DOOM: The Dark Ages** (cached probe volumes + final gather at 60 Hz). Horror titles with top praise in 2026 (Resident Evil Requiem) use path tracing with ReSTIR GI, which is out of reach for this card.

### Cited Findings
- **Metro Exodus Enhanced (2021)**: caches rays each frame "into a world-space grid of light probes" (DDGI) for further bounces, which build up "in less than a second, rather than instantaneously" — [NVIDIA](https://www.nvidia.com/en-us/geforce/news/metro-exodus-pc-enhanced-edition-ray-tracing-dlss/)
- **Indiana Jones and the Great Circle (2024), DOOM: The Dark Ages (2025)**: the idTech 8 design above — [Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- **Assassin's Creed Shadows (2025)**: per-pixel rays, first a cheaper trace (the extract doesn't name it), then the ray world, with probe volumes as the cache for light at the hit; last frame's probes give more bounces. Baked GI remains as an option — [Ubisoft, SIGGRAPH 2025](https://www.realtimerendering.com/advances/s2025/content/Advances%202025%20-%20Raytracing%20the%20world%20of%20Assassin's%20Creed%20Shadows.pdf) (read through a search extract). Older cards get an own software ray tracer — [Ubisoft tech Q&A, March 2025](https://www.ubisoft.com/en-gb/game/assassins-creed/news/4XbPPtFyQEtIMWrA9xVDmZ/assassins-creed-shadows-tech-qa?pubDate=20250312)
- **Resident Evil Requiem, Pragmata (2026)**: ReSTIR GI for indirect light, DLSS Ray Reconstruction as denoiser; the renderer also still supports probe-based GI — [Capcom Q&A, NVIDIA](https://developer.nvidia.com/blog/qa-how-capcom-brought-path-tracing-to-re-engine-across-pragmata-and-resident-evil-requiem/). The test scene took 21 ms, cut to 13.3 ms, on an **RTX 5090** in 4K — [Wccftech on the GDC 2026 talk](https://wccftech.com/re-engine-path-tracing-ser-restir-gi-dlss-rr/)
- **Silent Hill 2 remake (2024)**: Unreal Lumen, software by default, hardware as an option (read through search extracts) — [TweakTown](https://www.tweaktown.com/news/89021/silent-hill-2-remake-uses-unreal-engine-5s-lumen-for-ultra-creepy-fog/), [TechPowerUp](https://techpowerup.com/review/silent-hill-2-fps-performance-benchmark/single-page.html)
- **College Football 25 (2024), Skate**: EA GIBS. College Football freezes the updates during 60 fps play and only applies the result, to stay below 2 ms — [Apers 2024](https://advances.realtimerendering.com/s2024/content/EA-GIBS2/Apers_Advances-s2024_Shipping-Dynamic-GI.pdf)

### Inferences
- Four independent teams (4A, id/MachineGames, Ubisoft, EA) ended up with the same shape: **probe volumes in the world as a safe base, something finer per pixel or per surface on top.** That is strong support for rank 1, and for starting with the probes.
- Small levels with few lamps are the easy case: all probes can be refreshed every frame, which these big games can't afford.

### Gaps
- I found no reliable source on how P.T. (2014) made its bounced light.
- Alan Wake 2: sources describe its ray tracing, but I found none on its base GI that I could verify.

---

## What must a ray hit return, and what is the simplest good way in Vulkan?

### Takeaway
A hit needs three things: **a colour, a normal, and the light arriving there.** The cheapest good version: average material colour + triangle normal + lamps through the existing cached shadow maps + last frame's probes. Real texture lookup is a later, optional step for diffuse light, but reflections will need it.

### Cited Findings
- **From the ray query itself** (`GL_EXT_ray_query`): instance custom index, geometry index, triangle index, barycentric coordinates. Custom index + geometry index leads to a table with mesh and material number; then indices, UVs and a bindless base-colour texture — [Arm learning path, with GLSL code](https://learn.arm.com/learning-paths/mobile-graphics-and-gaming/ray_tracing/rt05_bindless/)
- `nonuniformEXT` is required for these lookups; Arm suggests a fixed mip level for secondary rays — [same](https://learn.arm.com/learning-paths/mobile-graphics-and-gaming/ray_tracing/rt05_bindless/)
- `VK_KHR_ray_tracing_position_fetch` returns the three triangle corners straight from the acceleration structure, also in ray queries. It needs the build flag `ALLOW_DATA_ACCESS` — [Khronos](https://docs.vulkan.org/refpages/latest/refpages/source/VK_KHR_ray_tracing_position_fetch.html)
- **Direct light at the hit**: EA picks one lamp by reservoir sampling and **reads its shadow map in place of tracing a shadow ray** where one exists. That, with ray limiting, saved 0.33 ms, and probes traced 34 % faster — [Apers 2024](https://advances.realtimerendering.com/s2024/content/EA-GIBS2/Apers_Advances-s2024_Shipping-Dynamic-GI.pdf)
- **Finding the lamps**: a screen-space light grid doesn't work, since hits can be off screen. id uses a world-space grid, 16x16x16 cells x 8 cascades, ~0.1 ms on PC — [Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- **Endless bounces**: light the hit with last frame's probe volumes. Done by id, Ubisoft and in DDGI — [Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf), [Majercik 2021](https://ar5iv.labs.arxiv.org/html/2009.10796)
- **World radiance cache**: id stores hits in a hash table with 25 cm cells (larger with distance), 14 MB. Each cell is lit once and reused for several frames; the final gather then does "0 shading". Collisions are handled by searching the next few entries — [Sousa 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- For comparison, SHaRC needs 40 bytes per entry and recommends 2²² entries = 160 MiB — [NVIDIA guide](https://github.com/NVIDIAGameWorks/Spatial-Hash-Radiance-Cache/blob/main/docs/Integration.md)
- **Cache leaks**: they occur when the ray is shorter than a cell. Fixes: hash the normal and "ray shorter than cell", or use the finest cell size for short rays — [GI-1.0](https://ar5iv.labs.arxiv.org/html/2310.19855), [Solari 0.19](https://jms55.github.io/posts/2026-04-12-solari-bevy-0-19)

### Cited Findings: licences

| Code | Licence | Usable here? |
|---|---|---|
| NVIDIA RTXGI-DDGI, RTXGI 2 / SHaRC (its text also covers RTXDI and NRD) | NVIDIA RTX SDKs License, **not** permissive: may not be used "in any manner that would cause it to become subject to an open source software license" — [DDGI](https://raw.githubusercontent.com/NVIDIAGameWorks/RTXGI-DDGI/main/License.txt), [SHaRC](https://raw.githubusercontent.com/NVIDIA-RTX/SHARC/main/License.md) | **No.** Read the papers, write own code |
| Wicked Engine (DDGI and surfel GI, both also with a compute BVH) | MIT — [repo](https://github.com/turanszkij/WickedEngine), [docs](https://raw.githubusercontent.com/turanszkij/WickedEngine/master/Content/Documentation/WickedEngine-Documentation.md) | **Yes, best reference** (HLSL) |
| kajiya (irradiance cache + ReSTIR final gather, Vulkan) | MIT or Apache 2.0, no longer maintained — [readme](https://raw.githubusercontent.com/EmbarkStudios/kajiya/main/README.md) | Yes, as reference |
| AMD Capsaicin (GI-1.x) | MIT, Direct3D 12 — [repo](https://github.com/GPUOpen-LibrariesAndSDKs/Capsaicin) | Yes, needs porting |
| AMD FidelityFX Brixelizer GI | MIT, DX12 and Vulkan — [AMD](https://gpuopen.com/fidelityfx-brixelizer/) | Yes |
| tinybvh | MIT — [repo](https://github.com/jbikker/tinybvh) | Yes, for the fallback |

### Inferences: simplest good order
1. **Average colour per material**, computed once at load (the smallest mip of the base-colour texture x tint), in one buffer indexed by instance. No UVs, no bindless textures. A probe texel averages many hits, so texture detail is mostly lost anyway. Weak spot: large meshes with strongly varying textures.
2. **Normal** from the triangle corners (position fetch, or own vertex buffers). Flip or reject back faces, which the probe placement needs too.
3. **Direct light**: loop over the lamps in reach. With up to ~24 lamps and small rooms, a plain list or a coarse world grid is enough at first. Read the cached shadow sheet, no extra rays. Lamps without a cached map get one shadow ray.
4. **Emissive colour** of the material, so lampshades and windows light the room.
5. **Last frame's probes** x average colour, for all further bounces. Cap the colour at about 0.9, so light can't build up without end.
6. Later: bindless textures with UVs. **Mirrors and wet asphalt need this**, so it is shared work with the reflections topic.
- Skinned characters are already in the acceleration structure, so they darken and colour the bounce for free.

### Gaps
- I found no published test of "average colour" against "full texture" at diffuse hits in a game. That it is enough for diffuse light is my judgement; easy to verify with a switch.
- I didn't verify the driver support of `VK_KHR_ray_tracing_position_fetch` on this laptop.

---

## Which fallback without ray hardware comes closest?

### Takeaway
**The same probe volumes with rays traced in a compute shader.** Only the number of rays per frame falls, so the light reacts more slowly, but it looks the same. It needs nothing beyond OpenGL 4.5 compute shaders.

### Cited Findings
- **Measured proof**: DDGI on a GTX 1080 Ti (no ray hardware, rays emulated by the driver) traced 16,384 x 144 = 2.36 million rays in 8.53 ms. The RTX 2060 needed 2.34 ms for the same — [Marrs 2020](https://developer.download.nvidia.com/rtx/rtxgi/NVIDIA-RTXGI-03-23-2020-v2.pdf)
- tinybvh (MIT) has GPU examples for **OpenGL compute**, OpenCL, DX12 and Vulkan, supports a top level of moving instances and refitting. Its author claims "up to 5 billion rays per second" without ray hardware on an RTX 5080 Laptop in Sponza — [tinybvh](https://github.com/jbikker/tinybvh) (author's claim, ray type not stated)
- Wicked Engine lists DDGI and Surfel GI as effects that also run without ray hardware, on a BVH built and traced in compute ("so it has wide hardware support"); its per-pixel ray-traced diffuse doesn't — [Wicked Engine docs](https://raw.githubusercontent.com/turanszkij/WickedEngine/master/Content/Documentation/WickedEngine-Documentation.md)
- Ubisoft did the same for pre-RTX cards: an own software ray tracer — [Ubisoft tech Q&A](https://www.ubisoft.com/en-gb/game/assassins-creed/news/4XbPPtFyQEtIMWrA9xVDmZ/assassins-creed-shadows-tech-qa?pubDate=20250312)
- **Distance fields**: Brixelizer GI needs ~110 MB at 1080p plus 128 MB for the field atlas, G-buffer inputs, and only learns light from things that were on screen — [AMD GDC 2024](https://gpuopen.com/gdc-presentations/2024/GDC2024_GI_with_AMD_FidelityFX_Brixelizer.pdf). SDFDDGI needs hand-made distance shapes, "an enormous amount of work" for large scenes — [paper](https://ar5iv.labs.arxiv.org/html/2007.14394). Godot's SDFGI doesn't react to moving occluders such as doors — [Godot docs](https://docs.godotengine.org/en/stable/tutorials/3d/global_illumination/using_sdfgi.html)
- **Relightable baked probes** (The Division, 2016): store what each probe sees, relight it live; bounce from fully dynamic lights worked on consoles and PC — [Game Developer](https://gamedeveloper.com/business/video-globally-illuminating-i-tom-clancy-s-the-division-i-)

### Inferences
- The GTX 1080 Ti figure means ~277 million rays per second including lighting. Taking that speed for a 4050 without its ray cores, 1.5 ms buys ~400,000 rays per frame; I say 300,000 to 400,000 to be careful. At 64 rays per probe that refreshes ~4,700 to 6,250 probes per frame, enough for the hallway every frame and for the hall in one or two frames.
- **Practical design**: one BVH per static mesh, built at load on the CPU; a small top-level tree of moving objects rebuilt each frame. Characters as a few capsules or boxes, no skinned triangles. Everything after the hit is shared code.
- Because both paths write the same probe textures, OpenGL and Vulkan pictures can be compared side by side with the before/after switch, and most testing can happen on this one laptop.
- **Rasterised probes** (draw a tiny cube map per probe) are the plan B if the compute BVH disappoints. Six small views per probe limits it to a handful of probes per frame, so lamps would react slowly. Storing colour and normal per probe and only relighting them, as The Division did, fixes that for static walls.
- Voxels aren't worth building: slowest in the one direct comparison (5.24 ms on an RTX 2080 Ti) and leaky with thin walls, which is what a hallway is made of.
- A half-res SSILVB or plain ambient occlusion pass can later add contact detail on top of the fallback. It needs the same depth + normal prepass as the final gather.

### Gaps
- No timing found for DDGI in OpenGL compute with an own BVH.
- No ms figure found for The Division's method.
- The Division source is a news article about the talk; I couldn't open the slides.
