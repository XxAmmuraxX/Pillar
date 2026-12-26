# Real-time reflections: which method gives the best picture

Researched 26 December 2026. "Estimate" marks a number I worked out myself; everything else is from the linked source.

**How published times are scaled to the RTX 4050 Laptop.** I use 3DMark Time Spy graphics scores. RTX 4050 Laptop at 95 W: 8,891 ([LaptopMedia](https://laptopmedia.com/video-card/nvidia-geforce-rtx-4050-laptop-95w/)). RTX 2070 Super 10,265, RTX 2080 11,061, RTX 2080 Ti 13,832, RTX 4080 27,724, RX 7900 XTX 28,910 ([ComputerBase, list 2024-2025](https://www.computerbase.de/2024-07/3dmark-time-spy-benchmark/)). So a time gets multiplied by about 1.15 (2070 Super), 1.25 (2080), 1.55 (2080 Ti), 3.1 (4080), 3.25 (7900 XTX). This is a raster score, not a ray tracing score. Treat every scaled number as plus or minus 40 %, and measure in the engine.

## Ranked recommendation per surface type

### Takeaway
Three building blocks cover everything, and none of them needs temporal anti-aliasing or a denoiser: (1) runtime-captured, box-projected probes with a correct split-sum as the base everywhere, (2) planar reflections for real mirrors, (3) on ray query cards, one "trace perfect mirror rays, then blur by roughness and distance" pass for floors, wet ground and glossy things. Screen-space reflections are not worth being an early step in this engine.

### Ranking

| Surface | 1st choice, ray query card | Fallback without ray queries | Next best | Avoid |
|---|---|---|---|---|
| **Flat mirror** | **Planar** for the one or two largest visible mirror planes. Ray query for further mirrors and for mirrors seen in mirrors | **Planar** (same code), probe image for mirrors in mirrors | One ray query per fragment, no denoiser | SSR, stochastic rays plus denoiser |
| **Smooth floor** (polished wood, marble) | **Blurred mirror rays**: trace at full width and half height, blur into mip levels, read in the forward shader | **Planar** for the one main floor plane, half resolution, blurred by roughness and distance | Box-projected probe alone | SSR alone |
| **Wet rough ground** | **The same blurred mirror rays**, blurred more vertically than sideways, plus analytic lamp streaks from the normal GGX lamp shading | **Box-projected probe plus analytic lamp streaks**; planar only for puddles | Stochastic rays with denoiser (later, if temporal data exists) | Planar for the rough part |
| **Everything else** | Blurred mirror rays up to roughness about 0.4, fading to **probes**; above about 0.6 only diffuse probes | **Box-projected probes**, split-sum, specular occlusion | AMD hybrid SSR + rays (MIT) once motion vectors exist | ReSTIR reflections |

The evidence for each cell is in the sections below. The ranking itself is my judgement (inference), not a quoted result.

### Expected cost on the target card, 1080p (all estimates)

| Block | Estimate | Based on |
|---|---|---|
| Probe lookup, split-sum, occlusion in the forward shader | 0.1 to 0.4 ms | No direct source; two texture reads and little arithmetic per pixel |
| Filtering one captured 128 x 128 cube | under 0.16 to 0.73 ms, only in frames with a refresh | GTX 980 times, a slower card |
| Planar, one mirror on 10 to 20 % of the screen, full resolution, scissored | 0.5 to 2 ms | 10 to 20 % of the engine's own 4 to 10 ms, plus the vertex cost again |
| Planar floor, half resolution | 1 to 3 ms, depends on the scene | Same reasoning; geometry cost does not shrink with resolution |
| Mirror rays, full resolution, on 20 % of the screen | 0.7 to 1.0 ms | 2080 Ti: 1.04 million rays in 1.1 ms. 2070 Super: about 0.52 million rays in 1.08 ms |
| Blurred mirror ray pass, whole screen, half height | 1.6 to 3.1 ms, simple scenes 1.7 ms, optimised about 0.8 ms | 2080 Ti: 1 to 2 ms, 1.1 ms and 0.5 ms |
| Stochastic half-resolution rays plus SVGF denoiser | 2.5 ms | 2070 Super: 2.13 ms |

### Suggested build order
1. **Probes, split-sum, multi-scattering, specular occlusion, specular anti-aliasing.** Works in OpenGL and Vulkan. It replaces the flat ambient mirror colour, which is the cause of black mirrors and grey floors today.
2. **Planar reflections** for objects marked as a mirror. Works in OpenGL and Vulkan, gives the cleanest mirror and is the floor fallback.
3. **Material and texture lookup at ray hits.** Global illumination needs it too.
4. **Blurred mirror ray pass** for everything glossy.
5. Only later, and only if motion vectors arrive for other reasons: temporal accumulation or AMD's hybrid reflections.

### Gaps
- No source measures any of these methods on an RTX 4050 Laptop. Steps 2 and 4 should get GPU timers from day one.

## Question 1: How do the methods compare?

### Takeaway
Planar gives the cleanest flat mirror but draws the scene again. Probes are nearly free and stable but show the wrong place and no moving things. SSR misses everything off screen. Ray tracing is the only general answer, and the version without a denoiser (mirror rays, then blur) is documented at 1 to 2 ms on an RTX 2080 Ti at 1080p.

### Overview

| Method | Picture | Published cost | Typical faults | Needs |
|---|---|---|---|---|
| Planar | Exact, full material and lamp quality, works with MSAA | Unreal: 1.67 ms (light scene) to 23 ms (heavy scene), hardware not stated | One flat plane each; whole scene again; poor for rough or wavy surfaces | Second camera, culling and light grid; clip plane. No G-buffer, no temporal data |
| Box-projected probes | Good for rough, plausible for semi-gloss, wrong for mirrors | Filtering a 128 cube: 0.16 to 0.73 ms, GTX 980 | Wrong parallax, stale content, leaks through walls | Capture path, blending. No G-buffer |
| SSR (stochastic) | Sharp where data exists | 2.19 ms, PS4, 1600 x 900 | Off-screen and hidden things missing, noise without temporal filter | Depth, normals, roughness, last frame's colour, motion vectors |
| Hybrid SSR + rays | Near full ray tracing | Battlefield V: 6.29 ms (hardware not stated) | Seams between both sources, noise | All of SSR plus ray hits and denoiser |
| Mirror rays + blur | Exact when smooth, soft when rough, stable | 1 to 2 ms, 2080 Ti, 1080p; 1.1 ms in a simple demo | Slightly wrong lobe shape on very rough surfaces | Ray hits with shading; depth, normal, roughness of the glossy surfaces. **No temporal data** |
| Stochastic rays + denoiser | Most correct lobe | 2.13 ms, 2070 Super, 1080p, half resolution; denoising alone 0.46 to 0.96 ms, 7900 XTX | Lag, smearing, boiling | Motion vectors, history, denoiser |
| ReSTIR-type | Best noisy signal | 12.6 ms in one scene (whole path tracing; reportedly a workstation card near a 4080 Super, 1080p) | Correlated noise; still needs a denoiser | Everything above and more |
| Diffuse probes (DDGI / SH) for rough reflections | Right for roughness above about 0.4 to 0.6 | Nearly free if the probes exist | No shadows or shapes in reflections | Probe system |

### Cited Findings

**Planar**
- Unreal's documentation says the scene is drawn a second time and advises to plan about half the frame for it. The Kite demo spent about 23 ms, the simple Elven Ruins scene about 1.67 ms. Cost follows scene complexity, not resolution; triangles and draw calls do not get cheaper at a lower screen percentage. — [Epic, planar reflections](https://dev.epicgames.com/documentation/en-us/unreal-engine/planar-reflections-in-unreal-engine) (living document, hardware not given)
- Its cost limits: lower screen percentage, lower detail levels, a shorter view distance (named as useful in hallways), culling when the mirror is not visible, no capture every frame. Roughness is handled by pre-blurring the image. — [Epic](https://dev.epicgames.com/documentation/en-us/unreal-engine/planar-reflections-in-unreal-engine)
- Clip plane: moving the camera's near plane onto the mirror (oblique near plane) avoids extra clip planes and extra shaders. The price is a broken far plane and changed depth precision. — [Lengyel, Oblique View Frustum](https://terathon.com/lengyel/Lengyel-Oblique.pdf)
- Mirrors in mirrors: the basic stencil method does not do it, or several mirrors that see each other; recursion needs more stencil bits and passes. — [Duke University course notes, 2015](https://courses.cs.duke.edu/spring15/compsci344/classwork/14_buffers/rendering_wisc.pdf), [SIGGRAPH 99 OpenGL notes](https://ii.uni.wroc.pl/~anl/cgfiles/Sig99AdvOpenGLnotes/node160.html)
- A real-game example of planar failing on rough water: Insomniac tried planar for water in Spider-Man 2; it was expensive and "didn't translate well" to the roughness. — [Digital Foundry interview, forum copy, 2023](https://icon-era.com/threads/inside-marvels-spider-man-2-the-digital-foundry-tech-interview.6815)

**Probes**
- Box projection intersects the reflected ray with a box around the room. It breaks where the room is not box-shaped. Typical sizes are 64 to 128 per face, 256 to 512 for mirrors. — [Lagarde, 2012](https://seblagarde.wordpress.com/2012/09/29/image-based-lighting-approaches-and-parallax-corrected-cubemap/)
- Filtering a 128 x 128 cube for all roughness levels takes 160 to 730 microseconds on a GTX 980, fast enough for refresh at runtime. Shader excerpts are published. — [Manson & Sloan, Activision, 2016](https://research.activision.com/publications/archives/fast-filtering-of-reflection-probes)
- Godot: capture "once" is much faster than "always"; shadows in an always-updated probe are very expensive; up to four probes blend; SSR adds small moving detail on top. — [Godot docs](https://docs.godotengine.org/en/stable/tutorials/3d/global_illumination/reflection_probes.html)
- Relighting (store surface data in the cube, recompute only light) updates more probes at low cost, but Unity lists it only as under consideration. — [Unity roadmap](https://activation.unity3d.com/roadmap/1888-reflection-probes-relighting)

**Screen-space**
- Stochastic SSR on PS4 at 1600 x 900, all pixels reflective: 2.19 ms with one ray per half-resolution pixel, 3.34 ms with two. — [Stachowiak & Uludag, SIGGRAPH 2015](https://www.slideshare.net/slideshow/stochastic-screenspace-reflections/51840375)
- AMD's SSSR needs colour, depth, normals, roughness, **motion vectors**, an environment cube and a BRDF table. It traces from every pixel down to a quarter of them, and includes a denoiser. — [AMD manual](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/stochastic-screen-space-reflections/)
- Far Cry 6 found the Hi-Z trace unstable with few steps. It switched to 64 linear steps plus 8 refining steps with a random start, at the same cost. — [Ubisoft and AMD, GDC March 2022](https://gpuopen.com/download/GDC_Performant_Reflective_Beauty_Hybrid_Ray_Traced_Reflections_In_Far_Cry_6.pdf)
- Unreal's forward renderer does **not** support SSR at all, but supports planar reflections and blended, parallax-corrected probes. — [Epic, forward renderer](https://dev.epicgames.com/documentation/en-us/unreal-engine/forward-shading-renderer-in-unreal-engine)

**Hybrid and full ray tracing**
- Battlefield V, per step: choosing the ray count 0.37, ray generation 0.19, sorting rays 0.15, screen-space part 0.36, **intersection and materials 1.98**, packing 0.08, lighting 0.46, spatial filter 1.45, temporal filter 0.24, image filter 1.00; total 6.29 ms. So filtering takes 2.69 ms, more than tracing. — [DICE, GTC March 2019](https://developer.download.nvidia.com/video/gputechconf/gtc/2019/presentation/s91023-it-just-works-ray-traced-reflections-in-battlefield-v.pdf) (card and resolution are not on the slides)
- Far Cry 6: SSR for the far range, rays near the player, whichever is more certain in between, environment cubes where both fail. Only objects within 100 units are in the acceleration structure, at a constant lower detail level. — [GDC 2022](https://gpuopen.com/download/GDC_Performant_Reflective_Beauty_Hybrid_Ray_Traced_Reflections_In_Far_Cry_6.pdf)
- **Mirror rays then blur:** NVIDIA's McGuire traces perfect mirror rays at full width and half height, shades the hits with the normal shader, blurs into mip levels with an edge-aware filter, and reads the level from roughness plus both distances. 1.1 ms on an RTX 2080 Ti at 1080p including the acceleration structure update; the mip levels take about 0.1 ms of it. The slides say it can go down to about 0.5 ms. — [GTC March 2019 slides](https://developer.download.nvidia.com/video/gputechconf/gtc/2019/presentation/s9900-irradiance-fields-rtx-diffuse-global-illumination-for-local-and-cloud-graphics.pdf)
- The same author gives 1 to 2 ms for scenes with a few million triangles (2080 Ti, 1080p). He chose it over stochastic rays because flicker is easier to avoid; the cost is being slightly less physically correct. — [McGuire, May 2019](https://morgan3d.github.io/articles/2019-04-01-ddgi/overview.html). The slides state it plainly: blurred mirror reflections are more stable than blurred stochastic ones. — [GTC 2019](https://developer.download.nvidia.com/video/gputechconf/gtc/2019/presentation/s9900-irradiance-fields-rtx-diffuse-global-illumination-for-local-and-cloud-graphics.pdf)
- A one-person Vulkan project, half-resolution stochastic rays plus SVGF: trace 1.08, accumulation 0.57, filter 0.25, total 2.13 ms on an RTX 2070 Super at 1080p in Sponza. Below roughness 0.05 it traces a pure mirror ray and **skips denoising**. Above a second threshold it reads DDGI probes with no ray. — [Adventures in Hybrid Rendering](https://diharaw.github.io/post/adventures_in_hybrid_rendering) (undated)
- AMD research: half-resolution rays 0.18 to 0.28 ms plus denoising and upscaling 0.46 to 0.96 ms, RX 7900 XTX, 1080p. Rays only below roughness 0.2, screen probes from 0.2 to 0.6, diffuse light above 0.6. — [Eto et al., SIGGRAPH Asia, December 2023](https://gpuopen.com/download/SA2023_RealTimeReflection.pdf)
- Unreal's Lumen traces rays below roughness 0.4 by default and uses its diffuse solution above. Lumen in total (indirect light, reflections, fog) aims at 4 ms for 60 pictures a second at 1080p on consoles. Its "medium" level replaces ray reflections by SSR. — [Epic, Lumen performance guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-performance-guide-for-unreal-engine)

**Denoisers and licences**
- NVIDIA NRD 4.18.1 (2026), RTX 4080, 2560 x 1440: ReBLUR diffuse + specular 2.55 ms, ReLAX 3.25 ms. Needs normals, roughness, motion vectors, view depth and hit distance; about 150 to 170 MB at 1080p. — [NRD repository](https://github.com/NVIDIA-RTX/NRD)
- **NRD's licence is not permissive.** It is the "NVIDIA RTX SDKs LICENSE": object code inside an application only, and no use that would put the SDK under an open source licence. — [NRD LICENSE.txt](https://raw.githubusercontent.com/NVIDIA-RTX/NRD/master/LICENSE.txt). RTXDI (NVIDIA's ReSTIR kit) has the same licence. — [RTXDI LICENSE.txt](https://raw.githubusercontent.com/NVIDIA-RTX/RTXDI/main/LICENSE.txt)
- AMD SSSR is MIT. — [FidelityFX-SSSR](https://github.com/GPUOpen-Effects/FidelityFX-SSSR). AMD's Hybrid Reflections sample (last version 1.1.4, May 2025) runs on DirectX 12 and Vulkan and uses AMD's reflection denoiser. — [GPUOpen](https://gpuopen.com/learn/hybrid-reflections/). Its source is MIT according to the [GDC 2022 slides](https://gpuopen.com/download/GDC_Performant_Reflective_Beauty_Hybrid_Ray_Traced_Reflections_In_Far_Cry_6.pdf). The current SDK (2.4.0) lists a machine-learned denoiser and no longer mentions SSSR on its page. — [FidelityFX SDK](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK)

**ReSTIR**
- NVIDIA's improved ReSTIR PT (May 2026) is 2 to 3 times faster than the first version. — [NVIDIA](https://research.nvidia.com/labs/rtr/publication/lin2026restirptenhanced/). The paper itself puts the first version at 40 to 80 ms on an RTX 3090 and shows one scene going from 37.1 to 12.6 ms. — [paper](https://research.nvidia.com/labs/rtr/publication/lin2026restirptenhanced/lin2026restirptenhanced.pdf) (search extracts; too large to load). Press reports name an RTX 5880 workstation card, 1080p and about 35 to 15 ms; I could not confirm that in a page I could open.

**Diffuse probes for rough reflections**
- DDGI's authors reuse the probes for the second and later glossy bounces at almost no extra cost, forcing those bounces to full roughness. — [Majercik et al., 2020](https://ar5iv.labs.arxiv.org/html/2009.10796)

### Inferences
- NRD ReBLUR at 1080p on the target would be about 4.5 ms for diffuse plus specular (estimate). It is too slow for this budget **and** has the wrong licence, so it drops out twice.
- ReSTIR drops out: roughly 40 ms or more on the target (weak estimate, from the 12.6 to 15 ms above), plus the licence of NVIDIA's kit.
- AMD's half-resolution rays plus denoiser would be about 2 to 3.7 ms (estimate, weak: AMD and NVIDIA differ in ray speed). It fits, but only after motion vectors and history exist.
- A mirror in a hallway mostly shows things behind the camera. SSR has none of that data, so it can't help the engine's most important test place.

### Gaps
- No official SSSR timing found. Godot 4.6 (January 2026) rewrote its SSR with half and full resolution, but I found only an unverified blog claim about speed.
- No measured cost per frame for refreshing one probe face in a shipped game.
- AMD's reflection denoiser has no published timing that I could find.

## Question 2: What works inside a forward shader with 4x MSAA, without denoiser or temporal data?

### Takeaway
Two things work well: planar reflections, and mirror-direction ray queries (either directly in the fragment shader for perfect mirrors, or in a small pass with blur for glossy surfaces). Random rays per pixel do not work without a denoiser.

### Cited Findings
- Arm and Khronos both show reflections as a ray query in the **fragment shader**. A mirror needs one ray; rough surfaces need many and possibly a denoiser. — [Arm learning path](https://learn.arm.com/learning-paths/mobile-graphics-and-gaming/ray_tracing/rt06_reflections/), [Khronos Vulkan tutorial](https://docs.vulkan.org/tutorial/latest/courses/18_Ray_tracing/06_Reflections.html)
- NVIDIA warns that inline queries hold traversal state in registers and do all shading in the calling shader, so shading there should not diverge. Mark geometry opaque, and use ray flags known at compile time. — [NVIDIA best practices, July 2022](https://developer.nvidia.com/blog/best-practices-for-using-nvidia-rtx-ray-tracing-updated/)
- AMD: use only one ray query object at a time; the best speed comes from compute shaders. — [RDNA performance guide](https://gpuopen.com/learn/rdna-performance-guide/)
- Rougher surfaces make neighbouring rays diverge, which costs more and gives more noise. Control shortens reflection rays with rising roughness. — [Ray Tracing Gems II, chapter 46, 2021](https://developer.download.nvidia.com/ray-tracing-gems/rtg2-chapter46-preprint.pdf) (read through search extracts only)
- Half height is enough, because floor reflections are smeared vertically on screen anyway. — [McGuire, 2019](https://morgan3d.github.io/articles/2019-04-01-ddgi/overview.html). Insomniac does it the other way round and traces water at a quarter of the **horizontal** resolution. — [Digital Foundry interview, 2023](https://icon-era.com/threads/inside-marvels-spider-man-2-the-digital-foundry-tech-interview.6815)
- Wicked Engine, a forward renderer, creates normals and roughness only when an effect such as SSR or ray traced reflections is on. — [Wicked Engine, December 2024](https://wickedengine.net/2024/12/wicked-engines-graphics-in-2024) (search extract; the page itself did not load)

### Inferences
- **Direct ray query per fragment:** with MSAA the fragment shader runs once per pixel and triangle, so a mirror costs one ray per pixel and a few more on edges. Draw mirrors after all other solid things, so that hidden mirror pixels are thrown away before any ray starts. Then no depth prepass is needed.
- The mirror's own edge stays smooth through MSAA, but **edges inside the mirror picture are jagged**, because there is only one ray per pixel. Shading per sample would fix that at four times the cost. A planar pass gets MSAA inside the mirror cheaply. This is the main reason planar ranks first for mirrors.
- **Blurred mirror ray pass without a G-buffer:** draw only the glossy objects once more, without MSAA, into a small target with depth, normal and roughness. Trace and shade in compute, blur into mips, then read it in the normal forward pass. There are no motion vectors and no history. At object edges, weight the four nearest pixels by depth and normal, or thin halos appear.
- The blur should only spread by roughness and distance to the reflected thing, so contact points stay sharp (chair legs on a floor).
- Without temporal data, remaining flicker comes from thin bright things. Clamp the brightness of hits; the [GTC 2019 slides](https://developer.download.nvidia.com/video/gputechconf/gtc/2019/presentation/s9900-irradiance-fields-rtx-diffuse-global-illumination-for-local-and-cloud-graphics.pdf) advise the same for indirect rays.

### Gaps
- I found no published timing of a ray query per fragment in an MSAA forward pass. The 0.7 to 1.0 ms above is derived.

## Question 3: What does a ray hit need to be shaded well, and how do games keep it cheap?

### Takeaway
A hit needs: which object and triangle, its vertex data, one simple material, a texture level, the lamps near that point, and their shadows. Games use **one** simple shader for all hits, light lists stored in world space, and stored shadow maps or far fewer lamps. The engine already has the acceleration structure and cached shadow maps; the missing parts are the material lookup and a world-space lamp grid.

### Cited Findings
- **One shading model:** Control uses many material types on screen but a single unified one at hits. — [RTG II chapter 46](https://developer.download.nvidia.com/ray-tracing-gems/rtg2-chapter46-preprint.pdf) (search extracts)
- **Extreme version:** Far Cry 6 stores albedo, smoothness, normal, metalness and reflectance per vertex (24 bytes per triangle in total) and reads **no textures** at a hit. One hit shader, and only sun, indirect light and shadows; moving lamps are listed as future work. — [GDC 2022](https://gpuopen.com/download/GDC_Performant_Reflective_Beauty_Hybrid_Ray_Traced_Reflections_In_Far_Cry_6.pdf)
- **Lamps:** Battlefield V walked over all lamps at first, then moved to a light list per cell; its improved lighting step takes 0.46 ms. — [GTC 2019](https://developer.download.nvidia.com/video/gputechconf/gtc/2019/presentation/s91023-it-just-works-ray-traced-reflections-in-battlefield-v.pdf). Control does the same with a grid of light lists, for levels with several thousand lamps. — [RTG II chapter 46](https://developer.download.nvidia.com/ray-tracing-gems/rtg2-chapter46-preprint.pdf) (search extracts)
- **Shadows at hits:** McGuire reads the stored shadow maps, and advises shadow rays only for engines that throw their maps away. — [McGuire, 2019](https://morgan3d.github.io/articles/2019-04-01-ddgi/overview.html). His slides also say: no shadow filtering, a simpler BRDF, no volumetric fog on indirect rays. — [GTC 2019](https://developer.download.nvidia.com/video/gputechconf/gtc/2019/presentation/s9900-irradiance-fields-rtx-diffuse-global-illumination-for-local-and-cloud-graphics.pdf)
- **Indirect light at hits:** taken from diffuse probes. In McGuire's bathroom example the mirror picture is visible only because the reflected surfaces get probe light. — [McGuire, 2019](https://morgan3d.github.io/articles/2019-04-01-ddgi/overview.html)
- **Texture level:** automatic derivatives do not exist at a hit; level 0 is a usable start. — [NVIDIA blog](https://developer.nvidia.com/blog/effectively-integrating-rtx-ray-tracing-real-time-rendering-engine). Ray cones need one lookup and little storage, and choosing levels well cut the time per picture by around 10 % in a path tracer. — [Akenine-Möller et al., JCGT 2021](https://research.nvidia.com/publication/2021-04_improved-shader-and-texture-level-detail-using-ray-cones.md)
- **Bindless:** the Khronos tutorial maps the instance number to a material, then to a texture in one large array. — [Khronos](https://docs.vulkan.org/tutorial/latest/courses/18_Ray_tracing/06_Reflections.html)
- **Mirrors need real materials:** Unreal's simplified surface cache may not be enough for mirrors; the more expensive "hit lighting" evaluates the material. — [NVIDIA UE 5.4 ray tracing guide, July 2024](https://dlss.download.nvidia.com/uebinarypackages/Documentation/UE5+Raytracing+Guideline+v5.4.pdf)
- **Checking correctness:** DICE shot rays from the camera and compared the hit materials with the normal picture; any difference is a bug. — [GTC 2019](https://developer.download.nvidia.com/video/gputechconf/gtc/2019/presentation/s91023-it-just-works-ray-traced-reflections-in-battlefield-v.pdf)

### Inferences: shopping list for this engine
1. A table per instance: vertex and index buffer address, material number. Skinned meshes point at the already bent vertices.
2. All material textures in one descriptor array with non-uniform indexing (Vulkan only, so OpenGL is not touched).
3. A **world-space lamp grid**. The existing 32 x 18 x 64 grid follows the camera view, so a hit behind the camera finds no lamps in it. This is easy to overlook and would make mirrors dark in the hallway. A planar pass has the same need: its mirrored camera wants its own light grid.
4. Shadows from the shared 4096 sheet with one simple lookup, no soft shadow search. That is the cheapest good option because the maps are cached. Check that lamps lighting only off-screen places keep their map.
5. Shading: base colour, normal (vertex normal is enough beyond a few metres), roughness, glow; at most about 4 to 8 lamps per hit; a diffuse probe or the ambient colour; fog by ray length.
6. Second bounce: read the box-projected probe. For mirrors in mirrors, loop one more ray only where the hit is itself a mirror.
7. Far Cry 6's trick of leaving lamps out is **not** an option here, because lamps are the only light in most of the test places.

### Gaps
- Control's times in milliseconds: the chapter was too large to load and Springer's site was down. PC Gamer (2019) reports about 9 to 11 % of the frame rate for its opaque reflections and about 5 % for transparent ones — [PC Gamer](https://www.pcgamer.com/au/control-is-the-best-most-complex-implementation-of-ray-tracing-in-a-game-so-far).
- Absolute cost of ray cones in milliseconds: not found.

## Question 4: How do praised games handle mirrors and wet streets?

### Takeaway
For real mirrors, praised games still use planar reflections, even in 2026 and even when ray tracing is on. Wet streets use SSR plus probes, or rays at reduced resolution. Alan Wake 2's blurry mirrors drew complaints, and planar was named as the better way.

### Cited Findings
- **Hitman 3 (ray tracing patch 2022):** mirrors stay render-to-texture, which processes the scene twice; rays replace only SSR and cube maps. Reflections cost an RTX 3090 at 4K about 60 % (low) to 72 % (high) of its speed. — [repost of the Digital Foundry article](https://counterthreats.netlify.app/9j3riac). Contradicted in part by PC Games Hardware, which says many former planar reflections do get replaced. — [PCGH](https://www.pcgameshardware.de/Hitman-3-Spiel-72804/Specials/Hitman-3-Raytracing-Nvidia-Geforce-AMD-Intel-Benchmarks-Review-1396024/)
- ComputerBase on the wet night streets of Chongqing: the version without rays already looks so good that rays add little beyond more realistic wet floors. — [ComputerBase, May 2022](https://www.computerbase.de/2022-05/hitman-3-raytracing-dlss-test/)
- **007 First Light (2026, same engine):** planar mirrors again, carried over from Hitman and extended with motion vectors. — [Aftermath, 4 June 2026](https://aftermath.site/bond-007-first-light-mirrors-reflections-interview/) (subscriber article; details from search extracts). PCGH confirms planar on some mirrors, with cube maps for many other reflections. — [PCGH, 28 May 2026](https://www.pcgameshardware.de/007-First-Light-Spiel-75274/Specials/Release-Test-Benchmarks-Review-1537195/2/). A settings guide puts the high level at about 5 to 7 % of the frame rate and says mirrors fall back to baked images far away. — [PC Optimized Settings](https://pcoptimizedsettings.com/?p=64465) (search extract, secondary source)
- **The Last of Us Part II:** planar for mirrors, SSR for characters, static cube maps for the rest, no ray tracing. — [PCGH, 3 April 2025](https://www.pcgameshardware.de/The-Last-of-Us-Part-2-Remastered-Spiel-74482/Specials/PC-Release-Review-Steam-Test-Benchmarks-1469049/2/)
- **Control:** ray traced opaque and transparent reflections with denoising. — [RTG II chapter 46](https://developer.download.nvidia.com/ray-tracing-gems/rtg2-chapter46-preprint.pdf)
- **Alan Wake 2:** players complained at launch about blurry, grainy mirrors. The writer blames savings for consoles and says planar, as in Control's mirror room, would have been clearer. — [80.lv, 25 October 2024](https://80.lv/articles/metal-surface-reflections-in-alan-wake-2-s-the-lake-house/) (opinion, not Remedy's statement; it does not say which quality level was meant)
- **Cyberpunk 2077:** the player character is missing from ray traced reflections. On an RTX 3080 at 1440p, reflections alone cost about 29 %. — [TechSpot](https://www.techspot.com/article/2165-cyberpunk-dlss-ray-tracing-performance/)
- **Spider-Man 2 (PS5, 2023):** rays in all modes; water at a quarter of the horizontal resolution with sorted rays; very rough surfaces and reflections in reflections use a plain probe. — [Digital Foundry interview](https://icon-era.com/threads/inside-marvels-spider-man-2-the-digital-foundry-tech-interview.6815)
- **Silent Hill 2 remake (2024):** Unreal's Lumen for reflections and indirect light on PS5. — [Digital Foundry review, forum copy](https://icon-era.com/threads/digital-foundry-silent-hill-2-remake-ps5-tech-review-an-authentic-ue5-recreation-but-what-about-performance.14347). Flickering reflections are a known complaint. — [Notebookcheck, 2025](https://www.notebookcheck.net/Silent-Hill-f-PS5-Pro-enhanced-version-produces-artifacts-making-some-gamers-prefer-PS5-performance.1121047.0.html)
- **Resident Evil (RE Engine):** the fourth part's remake has ray traced reflections only, of limited reach. — [Wccftech](https://wccftech.com/resident-evil-4-pc-analysis-image-quality-ray-tracing-issues-modded-dlss-beats-fsr/). The 2026 path tracing uses Capcom's own ReSTIR GI and DLSS Ray Reconstruction as denoiser. — [NVIDIA interview, 16 July 2026](https://developer.nvidia.com/blog/qa-how-capcom-brought-path-tracing-to-re-engine-across-pragmata-and-resident-evil-requiem/)
- **Half-Life: Alyx:** forward renderer. — [Valve wiki, deferred renderer page](https://developer.valvesoftware.com/wiki/Deferred_renderer) (search extract). Source 2 uses parallax-corrected box cube maps for reflections. — [Valve wiki](https://developer.valvesoftware.com/wiki/Cubemaps_(Source_2)). Valve's reason for forward: MSAA "just works". — [Vlachos, GDC March 2015](https://media.steampowered.com/apps/valve/2015/Alex_Vlachos_Advanced_VR_Rendering_GDC2015.pdf)
- **DOOM Eternal (2021 patch)**, a fully forward renderer, added ray traced reflections mixed with SSR. — [NVIDIA](https://www.nvidia.com/en-us/geforce/news/doom-eternal-ray-tracing-nvidia-dlss-upgrade-available-now)

### Inferences
- Half-Life: Alyx is the closest relative of this engine, and its answer was good probes plus careful specular anti-aliasing. That supports doing probes first.
- DOOM Eternal shows that ray traced reflections fit a forward renderer.

### Gaps
- How Silent Hill 2's and Cyberpunk's staged mirrors are drawn: only forum guesses found, no developer source.
- How Alyx draws its real mirrors, if any: nothing found.

## Question 5: Which extras matter for believable wet asphalt and polished wood?

### Takeaway
In this order: a correct split-sum with real probe content, the wetness recipe (darker and smoother, flat normals in puddles), specular anti-aliasing, distance-based blur, specular occlusion, clear coat for varnished wood, area light highlights. All are cheap and none needs temporal data.

### Priority table

| Extra | Why it matters | Cost | For |
|---|---|---|---|
| Split-sum with BRDF table | Right brightness, strong mirror at flat angles | One small texture read | Everything |
| Wetness recipe | Turns grey asphalt into wet asphalt | A few instructions | Street |
| Specular anti-aliasing | No sparkle, no TAA needed | About 0.1 ms at **8K** on an RTX 2080 | Street, floors |
| Blur by distance | Sharp at contact, soft further away | Part of the blur | Floors, street |
| Specular occlusion | Stops glowing corners from probes | A few instructions | Everything with probes |
| Multi-scattering | Rough metal no longer too dark | One multiplication | Metal |
| Clear coat | Sharp varnish layer over soft wood grain | A second lobe | Wood |
| Area light highlights (LTC) | Tubes and flat panels show their shape | About 0.16 ms (see below) | White test chamber |
| Anisotropy | Brushed metal, some wood | Tangents needed | Low priority |

### Cited Findings
- **Streaks of lamps:** long streaks on wet ground also exist on dry ground but are too dim to see. They get rounder when seen from above, dimmer on rougher ground. Smooth water mirrors everything. — [Lagarde, December 2012](https://seblagarde.wordpress.com/2012/12/10/observe-rainy-world/). All reflected objects get stretched, not only lamps. — [Lagarde, September 2013](https://seblagarde.wordpress.com/2013/09/08/water-drop-4a-reflecting-wet-world/)
- This stretch belongs to microfacet BRDFs at flat angles; a plain round blur gets it wrong. Stachowiak and Uludag list it as a requirement and fit their cone to the narrow direction. — [SIGGRAPH 2015](https://www.slideshare.net/slideshow/stochastic-screenspace-reflections/51840375)
- **Wetness recipe:** guess porosity from roughness, darken the diffuse colour down to 0.2 for fully porous ground, raise smoothness with half that weight, blend the normal towards flat with the water amount. The changed F0 of water (0.02) is not visible enough to matter. — [Lagarde, April 2013](https://seblagarde.wordpress.com/2013/04/14/water-drop-3b-physically-based-wet-surfaces/)
- **Specular anti-aliasing:** averaged normal map mips lose roughness. Valve stores the spread of normals in the roughness mips and adds a term from the change of the vertex normal across the pixel (code on the slides). — [Vlachos, GDC 2015](https://media.steampowered.com/apps/valve/2015/Alex_Vlachos_Advanced_VR_Rendering_GDC2015.pdf). A better formula with listed code adds about 0.1 ms at 7680 x 4320 on an RTX 2080, works for lamps, area lights and probes, and is meant for forward shading. — [Tokuyoshi & Kaplanyan, JCGT 2021](https://www.jcgt.org/published/0010/02/02/paper-lowres.pdf)
- **Split-sum, multi-scattering, specular occlusion, clear coat, anisotropy:** all documented with code in Filament. Multi-scattering is a multiplication by `1 + f0 * (1 / dfg.y - 1)`; the clear coat is a second lobe with a fixed F0 of 0.04; anisotropy bends the reflected ray. — [Filament documentation](https://google.github.io/filament/Filament.md.html), licence [Apache 2.0](https://raw.githubusercontent.com/google/filament/main/LICENSE)
- **Area lights:** the isotropic LTC method takes 0.160 ms and the anisotropic one 0.610 ms for a full-screen surface at 1080p (RTX 2080; the paper states the card only for the second number). — [KT et al., 2022](https://ar5iv.labs.arxiv.org/html/2203.11904). The original sample code has a BSD-style licence. — [LTC licence, mirrored by SideFX](https://www.sidefx.com/docs/houdini/licenses/ltc.html)

### Inferences
- The engine's lamp streaks on wet asphalt come **for free** from the lamp shading, if it uses GGX and the ground is smooth enough. The missing part is everything else: lit walls, windows, fog glow and the lamp housings, which probes and rays add.
- **Watch for double lamps:** if a lamp's glowing bulb is seen by a reflection ray and the lamp also makes a normal highlight, the light is counted twice. Leave bulbs out of the ray pass on rough ground, and leave out the highlight on near-perfect mirrors. AMD's [hybrid reflection slides](https://gpuopen.com/download/GPUOpen_Hybrid_Reflections.pdf) show a related "duplicated specular highlight" with SSR.
- For the wet ground, blur the mirror ray result roughly three to four times wider vertically than sideways at flat angles. That ratio is a starting guess to tune by eye.
- Fog between the ground and the reflected thing must be applied by the full path length, or lamps far away look too crisp in puddles.
- Bloom isn't a reflection feature, but wet street pictures rely on it. The engine has none yet.

### Gaps
- I found no measured comparison of how much each extra improves the perceived picture. The order is my judgement.
