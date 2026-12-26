# Beams in the air: volumetric light, fog and dust (researched 26 December 2026)

How to read this:
- **[measured]** = printed in the source. **[estimate]** = my scaling to the RTX 4050 Laptop; no source measured this feature on that card.
- **"excerpt only"** = I saw the statement in a search excerpt but could not open the full document (the file was over the tool's 10 MB limit, or the site refused). Treat as weaker.
- **Froxel** = a small box of a 3D grid that follows the camera's view. The fog is lit once per froxel, then summed up front to back, and every surface looks up "how much fog is between me and the camera".

**Scaling used for all estimates** (rough, plus or minus 40%):
- RTX 4050 Laptop is about 1.3x a desktop GTX 980 (combined score 36.28 against 27.93) — [Technical City](https://technical.city/en/video/GeForce-GTX-980-vs-GeForce-RTX-4050-mobile) (excerpt only). Notebookcheck's wording says 60 to 80% faster than a GTX 980 (excerpt only), so 1.3x is the careful end.
- About 1.5x a GTX 970 (assuming a GTX 980 is 1.15 to 1.2x a GTX 970, from general knowledge).
- About 4x a base PS4. Derived: Unreal quotes 1 ms on PS4 and 3 ms on a GTX 970 for 8x more voxels, so a GTX 970 is about 2.7x a PS4 per voxel; times 1.5. — input numbers from [Unreal docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/volumetric-fog-in-unreal-engine)
- About 5x a base Xbox One (own guess, that console is weaker than a PS4).

## 1. How do the methods compare, and what does each cost?

### Takeaway
A froxel volume is the only method that handles many lamps, sprites, glass and MSAA edges with one lookup, but it is soft: fine shapes such as a window's cross blur away. Per-pixel ray marching at half resolution, or lit-volume meshes, give crisp beams but cost per lamp and don't work with see-through things. The best picture comes from combining a froxel volume for everything with a per-pixel pass for the 1 to 3 lamps whose beams matter.

### Comparison table

| Method | Picture | Published cost | RTX 4050 Laptop, 1080p [estimate] | Main faults | Needs temporal? |
|---|---|---|---|---|---|
| Froxels, small (160x90x64) | Soft, stable, all lamps, all surfaces | 1.1 ms Xbox One; 1.6 ms at double resolution | 0.2 to 0.3 ms | Blurry beams, no fine shapes | No (shipped without) |
| Froxels, medium (8 px, 64 slices) | Beams clear, bars soft | 2.95 ms PS4 at 900p | ~1.0 ms at 1080p | Trails behind moving lamps if accumulated | Used it (0.4 ms of the 2.95) |
| Froxels, Unreal "Epic" (8x the voxels of "High") | As above, finer in depth | 3 ms GTX 970 | ~2.0 ms | Trails from torches and muzzle flashes | Yes, "heavy" |
| Froxels, very fine (4 px, 64 slices, 8.3 M cells) | Sharp god rays | No ms published | 3 ms or more | 63 MB per RGBA16F volume, moiré, leaks | Yes |
| Tiny grid + good filter (128x64x64, tricubic) | Very smooth haze, no thin beams | ~0.5 ms PS4 + 0.67 ms filter | 0.15 + 0.2 ms | No crisp beams | Yes |
| Ray march, half resolution, interleaved, blur, upsample | Crisp beams, some grain | 0.71 ms (GTX 700 series), 0.86 ms PS4, lamp count not stated | 0.2 to 0.5 ms per lamp that fills the view | Grain, edge halos, no transparency | No |
| Lit-volume mesh (NVIDIA) | Crispest, no grain | Half res: 1.21 ms GTX 980 Ti, 1.80 ms GTX 970. Quarter + 4x MSAA: 0.84 / 1.22 ms | ~1.2 ms / ~0.8 ms | Even fog only, no noise, one mesh per shadow map | No |
| Prefiltered (moment shadow maps) | Smooth, no grain | 0.71 ms (1.1 ms filtered) GTX 980, 1024² map | 0.55 / 0.85 ms | **Light leaks into dark rooms**, sun only, even fog only | No |
| Epipolar sampling | Good for sun outdoors | No usable ms found | unknown | One light at a time, even fog | No |
| Analytic point light (no shadow) | Pretty halo, no beams | A few instructions per lamp | ~0.01 to 0.05 ms per lamp | Glows through walls | No |
| Cones, billboards | Old look, hand made | Not published | ~0 | Doesn't react to light or shadow | No |
| Screen-space god rays | Fine when sun is on screen | Not published | 0.1 to 0.3 ms | Vanishes when sun is off screen | No |
| Reservoirs / rays per froxel | Correct with many lights | No ms found | Rays alone likely over budget | Noise, needs long history | **Yes, really** |

### Cited Findings

**Froxels**
- Assassin's Creed 4 (2014): grids of 160x90x64 or 160x90x128, exponential depth slices, range 50 to 128 m, full four-way filtering on lookup. Shipped **without** temporal accumulation; that came later. — [Wronski, SIGGRAPH 2014](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf)
- Its cost on Xbox One [measured]: total 1.1 ms = shadow downsample 0.163 + shadow blur 0.177 + lighting 0.43 + summing 0.116 + applying 0.247. — [Wronski 2014, slide 47](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf)
- The author says plainly that the result is very soft and misses fine geometric detail, and that this suited the art style. — [Wronski 2014](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf)
- Frostbite (2015), PS4 at 900p, 64 slices [measured]: 8x8 px tiles 2.95 ms (material 0.45, light 2.00, summing 0.40, applying 0.1); 16x16 px tiles 0.83 ms. The 2.00 ms of light = local lamps 1.1 + sun 0.5 + temporal 0.4. — [Hillaire, SIGGRAPH 2015](https://www.slideshare.net/DICEStudio/physically-based-and-unified-volumetric-rendering-in-frostbite)
- Frostbite blends 5% of the new frame into the history. Moving lamps and moving fog leave trails; suggested fixes were neighbour clamping and velocity, given as open problems. — [Hillaire 2015](https://www.slideshare.net/DICEStudio/physically-based-and-unified-volumetric-rendering-in-frostbite)
- Unreal: ~1 ms PS4 (High), ~3 ms GTX 970 (Epic, 8x more voxels). Shadowed point and spot lamps cost about 3x unshadowed ones. Uses a heavy temporal filter; fast-changing lamps leave trails and the advised fix is to switch such lamps off in the fog. — [Unreal docs, read Dec 2026](https://dev.epicgames.com/documentation/en-us/unreal-engine/volumetric-fog-in-unreal-engine)
- Unity HDRP offers four denoisers: none, reprojection, Gaussian, both. Its manual says reprojection can ghost badly with very dynamic light, and that **Gaussian handles dynamic light better**. — [Unity HDRP 17 manual](https://docs.unity3d.com/Packages/com.unity.render-pipelines.high-definition@17.0/manual/fog-volume-override-reference.html)
- Godot 4: default 64x64x64 (2022). Higher reprojection = smoother but more ghosting; moving lamps can trail; banding at high density; its spatial filter blurs a lot but calms aliasing. — [Godot blog, Jul 2022](https://godotengine.org/article/fog-volumes-arrive-in-godot-4), [Godot docs](https://docs.godotengine.org/en/stable/tutorials/3d/volumetric_fog.html)
- The Last of Us Part II (2020): 64 slices, from 10x10 px per froxel (1.3 M cells) to 4x4 px (8.3 M cells), range 480 m, picked per scene for the sharpness needed. Sharp god rays were hard; narrow rays gave moiré patterns; long froxels leaked light from behind walls. Froxels behind walls were skipped with indirect dispatch. — [Kovalovs, SIGGRAPH 2020](https://history.siggraph.org/wp-content/uploads/2022/08/2020-Talks-Kovalovs_Volumetric-Effects-of-The-Last-of-Us-Part-Two.pdf)
- Same source, most important for a swinging lamp or torch: **runtime lights were not accumulated over time; their light had to be finished in one frame.** They integrated the light along each froxel with lookup textures, building on NVIDIA's 2016 work. Only the *shadows* of those lamps were accumulated. — [Kovalovs 2020](https://history.siggraph.org/wp-content/uploads/2022/08/2020-Talks-Kovalovs_Volumetric-Effects-of-The-Last-of-Us-Part-Two.pdf)
- Ghost of Tsushima (2021): only 128x64x64 froxels from 10 cm to 100 km, each slice about 1.2x thicker than the last, ~0.5 ms on base PS4 as async compute. Tricubic filter on lookup: 667 µs base PS4 (trilinear 363). — [Patry, SIGGRAPH 2021](https://advances.realtimerendering.com/s2021/jpatry_advances2021/index.html)

**Per-pixel ray marching**
- Lords of the Fallen (2014): half- or quarter-resolution buffer; 128 samples per ray spread over an 8x8 pixel tile, so **each pixel takes only 16**; 15-tap depth-aware blur in two directions; nearest-depth upsampling. Half-res cost [measured]: accumulate 0.362 + blur 0.223 + upscale 0.127 = 0.712 ms on a "GTX 700 series" PC; 0.857 ms on PS4. Lamp count not stated. — [Glatzel, Deck13 2014](https://www.slideshare.net/slideshow/volumetric-lighting-for-many-lights-in-lords-of-the-fallen/34507223)
- Killzone Shadow Fall (2014): plain view-space ray march per lamp at half resolution, start of the ray shifted at random, blur to remove the pattern, depth-aware upscale. — [Valient, GDC 2014](https://www.guerrilla-games.com/media/News/Files/GDC2014_Valient_Killzone_Graphics.pdf) (excerpt only)
- Full-HD ray march of one sun shadow map on a GTX 980, whole frame including the scene [measured]: 32 samples 1.48 ms (moderate grain), 128 samples 2.44 ms in a harder, unshaded scene (still strong grain, no blur used). — [Peters et al., I3D 2016](https://faculty.digipen.edu/~gherron/references/References/ShadowAlgorithms/FilteredShadowMaps/MSMBeyondHardShadows.pdf)
- Bevy also marches per pixel: 64 steps by default, plus start jitter "intended for use with temporal antialiasing". — [Bevy docs](https://docs.rs/bevy/latest/bevy/light/struct.VolumetricFog.html)
- Warning from a 2026 game: for thick smoke close to the camera, 007 First Light tried 1/2 and 1/4 resolution and **dropped it** because of upsampling loss and ghosting with its anti-aliasing. It kept full-resolution marching and computed light less often instead (about 50% cheaper for some heavy smoke). — [CGWORLD on Mueller's SIGGRAPH 2026 talk, Dec 2026](https://cgworld.jp/flashnews/01-202612-Mueller-Smolder.html)

**Lit-volume meshes**
- NVIDIA (2016): builds a mesh from the shadow map that fills the lit space, then adds front faces and subtracts back faces of an exact integral. Edges are crisp with no grain. Cost depends on covered pixels, not on lamp count. In a forward renderer it needs scene depth. Needs one even fog. — [Hoobler, GDC 2016](https://developer.download.nvidia.com/gameworks/events/GDC2016/Fast%20Flexible%20Physically-Based%20Volumetric%20Light%20Scattering%20-%20Notes.pdf)
- Its timings at 1080p [measured]: half resolution 1.209 ms (GTX 980 Ti), 1.802 (GTX 970), 2.924 (Fury X). Quarter resolution with 4x MSAA 0.844 / 1.224 / 1.751 ms. — [Hoobler 2016, slides 60-61](https://developer.download.nvidia.com/gameworks/events/GDC2016/Fast%20Flexible%20Physically-Based%20Volumetric%20Light%20Scattering%20-%20Notes.pdf)
- Now a legacy, unsupported DirectX 11 library; source only for registered members; no licence text on the page. — [NVIDIA](https://developer.nvidia.com/VolumetricLighting)

**Prefiltered ("convolved") shadow maps**
- One lookup per pixel, 0.71 ms for a 1024² map at 1080p on a GTX 980, 1.1 ms with filtering. Only for directional light and even fog. — [Peters et al. 2016](https://faculty.digipen.edu/~gherron/references/References/ShadowAlgorithms/FilteredShadowMaps/MSMBeyondHardShadows.pdf)
- Same source: in their own test a **window into a fully dark room looks brighter than it should**, and light leaks strongly near the direction of the light, showing as a bright dot through walls. That is exactly the hallway case.

**Epipolar sampling**
- Every light needs its own sampling pattern, and it can't handle changing fog density or several lights well. — [Wronski 2014](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf)
- A ready version exists, based on Intel's sample; its code takes one light with a cascaded shadow map; too few samples give moiré. — [DiligentFX](https://github.com/DiligentGraphics/DiligentFX/tree/master/PostProcess/EpipolarLightScattering)

**Analytic, cones, screen space**
- Point light in even fog, no shadow: the integral of 1/(h² + x²) from a to b is (atan(b/h) − atan(a/h)) / h, with h the closest distance of the view ray to the lamp. — [Dykeman, Apr 2020](https://ijdykeman.github.io/graphics/simple_fog_shader). The fuller model with fade-out through fog is [Sun et al., SIGGRAPH 2005](https://www.cs.columbia.edu/%7ebosun/sig05.htm).
- Billboards need hand work, don't react to light and shadow, and can look wrong when the camera turns. Screen-space rays disappear completely when the light is off screen. — [Wronski 2014](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf)
- Screen-space rays also flicker when things cross the picture's edge, and bright textures cause false streaks. — [GPU Gems 3, ch. 13, 2007](https://developer.nvidia.com/gpugems/gpugems3/part-ii-light-and-shadows/chapter-13-volumetric-light-scattering-post-process)

**Newest: rays and reservoirs**
- RTX Remix lights froxels with reservoirs: grid at 1/16 of the resolution, 48 slices, 8 candidate lights, one visibility ray per froxel per frame, up to 254 frames of history and 200 reused samples, plus a Gaussian filter of radius 2 to 4. — [NVIDIA Remix docs 1.4](https://docs.omniverse.nvidia.com/kit/docs/rtx_remix/1.4.0-0/docs/runtimeinterface/renderingtab/remix-runtimeinterface-rendering-volumetrics.html)
- Unreal's MegaLights also light the fog volume. — [Unreal docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/volumetric-fog-in-unreal-engine)
- 007 First Light (2026): its older froxel fog was not good enough for its smoke, and shadow rays through volumes for every lamp were ruled out as too many. — [Mueller, SIGGRAPH 2026](https://advances.realtimerendering.com/s2026/content/AlexanderMueller_Smolder_Siggraph26.pdf) (excerpt only)

### Inferences
- The published froxel numbers agree with each other after scaling: about 0.5 ns per froxel on this laptop for a full pass with typical lamps and one shadow test each (from Frostbite), so 2 M froxels cost about 1 ms.
- The half-res march estimate comes from Peters' 128-sample figure: at half resolution and 48 to 64 samples, one sun-type light is about 0.2 to 0.25 ms for shadow tests on this card. A point lamp with falloff and phase function is perhaps double that.
- Reservoir and stochastic methods get their quality from long history, so they are the group that really needs temporal accumulation. Not suitable now.

### Gaps
- Red Dead Redemption 2: the slides (232 MB) could not be opened. I could **not** confirm its grid size, march or cost. It has separate "near" and "far" volumetric settings ([Shacknews](https://www.shacknews.com/article/115067/red-dead-redemption-2-pc-graphics-settings-guide), excerpt only).
- No published ms for The Last of Us Part II grid, Remix volumetrics, or MegaLights in fog.
- A 2023 paper combines a shared world grid of ray-traced shadows with froxels ([HPG 2023](https://diglib.eg.org/handle/10.2312/hpg20231136)), but the site refused access, so no numbers.
- No reliable source for neural volumetric light in a shipping real-time renderer was found (not searched in depth).
- Epipolar timings and Killzone timings not found.

## 2. What works well without temporal accumulation?

### Takeaway
Quite a lot. The first shipped froxel fog had none, and the best documented fix for moving lamps is to finish their light in one frame. The recipe is: filtered or several shadow tests per froxel, exact integration along the froxel's depth, a spatial blur, and smooth filtering on lookup. Also important: **froxel history needs no motion vectors and no temporal anti-aliasing**, only last frame's camera matrix, so it can be added later for lamps that stand still.

### Cited Findings
- Without history, Assassin's Creed 4 calmed flicker by shrinking and blurring its shadow maps (exponential shadow maps, 4 cascades into one 1024x256 texture, plus a two-step box blur). Wide PCF was slow and still flickered. Light leaking of this shadow type was not noticeable in fog. — [Wronski 2014](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf)
- Reprojection is much easier in the 3D volume than on the 2D picture: data behind a moving object stays valid, only cells outside the old view are lost. — [Wronski 2014](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf)
- Jitter turns stair-step patterns into grain, which small blurs remove easily; jitter can be done in space as well as in time. — [Wronski 2014](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf)
- Lords of the Fallen needed only 16 samples per pixel thanks to the 8x8 tile plus a depth-aware blur. A repeating pattern showed, so they shuffled the order. — [Glatzel 2014](https://www.slideshare.net/slideshow/volumetric-lighting-for-many-lights-in-lords-of-the-fallen/34507223)
- NVIDIA found plain bilinear upsampling looked better than a hard depth-aware edge at half resolution; at quarter resolution depth-aware wins. — [Hoobler 2016](https://developer.download.nvidia.com/gameworks/events/GDC2016/Fast%20Flexible%20Physically-Based%20Volumetric%20Light%20Scattering%20-%20Notes.pdf)
- Depth-aware upsampling for half-res fog with an early exit where there are no edges is described with shader code; its noisy third variant is meant for temporal anti-aliasing. — [Gjoel](https://pixelmager.github.io/depth_aware_upsampling/upsampling)
- Tsushima's trick against stair-steps in thin haze: store light **divided by opacity** in the grid, then multiply by exact per-pixel opacity when applying. That value is much smoother. Tricubic filtering then removes the rest. — [Patry 2021](https://advances.realtimerendering.com/s2021/jpatry_advances2021/index.html)
- A 2025 web project got less noise by integrating each slice with a curve instead of a plain sum, but in the end still added temporal filtering for distant noise. — [three.js forum, Nov 2025](https://discourse.threejs.org/t/volumetric-lighting-in-webgpu/87959.md)
- A plain Gaussian blur of half-res fog bleeds into nearby columns. — [Arm, May 2017](https://developer.arm.com/community/arm-community-blogs/b/mobile-graphics-and-gaming-blog/posts/clustered-volumetric-fog)

### Inferences
- **Keep the noise fixed on screen (don't animate it)** while there is no temporal accumulation. Animated noise without accumulation reads as crawling grain.
- Works without history: froxels with 4 shadow tests + blur; half-res march with 8x8 or 4x4 interleaving + blur; mesh volumes; analytic halos.
- Really needs history: one shadow test per froxel at coarse grids, narrow rays through leaves, stochastic lights, reservoirs.
- If history is added later: two volumes. Moon, sun and standing lamps go into the accumulated one (blend 5 to 10% new). Swinging lamp, torch and flickering lamps never do. This copies the split of The Last of Us Part II.

### Gaps
- No source compares "4 to 8 samples in one frame plus blur" with "1 sample plus history" in ms and quality. Test it in the look lab.

## 3. Crisp beams with the window's cross, for many lamps

### Takeaway
A bar of 5 cm is only about 1.5 froxels wide at 3 m on a 10-pixel grid, so froxels alone can't hold it. Give the 1 to 3 lamps that make visible shapes their own half-resolution ray march through the shadow maps that already exist, and put all other lamps in the froxel volume through the clustered light grid.

### Cited Findings
- To save work, clip the ray to the lamp's shape: spot lamps to their cone, point and box lamps to their range. — [Glatzel 2014](https://www.slideshare.net/slideshow/volumetric-lighting-for-many-lights-in-lords-of-the-fallen/34507223)
- Looping over all lamps per froxel is unnecessary when a clustered or tiled light list exists. — [Wronski 2014](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf). Frostbite aligns its volume tiles to its light tiles. — [Hillaire 2015](https://www.slideshare.net/DICEStudio/physically-based-and-unified-volumetric-rendering-in-frostbite)
- For haze, flat bit masks of lamps were much faster on the GPU than sorted index lists. — [Patry 2021](https://advances.realtimerendering.com/s2021/jpatry_advances2021/index.html)
- Alan Wake 2's engine draws one additive call per lamp and ray marches volumetrics in the pixel shader **only for selected lamps**. — [Remedy, REAC 2024](https://enginearchitecture.org/downloads/REAC_2024_Remedy.pdf) (excerpt only)
- NVIDIA's mesh method captured fine details around a roof opening that ray marchers struggle with. — [Hoobler 2016](https://developer.download.nvidia.com/gameworks/events/GDC2016/Fast%20Flexible%20Physically-Based%20Volumetric%20Light%20Scattering%20-%20Notes.pdf)
- Narrow god rays against a froxel grid give moiré; special sampling and jitter were needed. — [Kovalovs 2020](https://history.siggraph.org/wp-content/uploads/2022/08/2020-Talks-Kovalovs_Volumetric-Effects-of-The-Last-of-Us-Part-Two.pdf)
- Volumetric shadows (fog that shades itself and others) in Frostbite: 32³ volume per lamp, 0.04 ms spot and 0.14 ms point on PS4. — [Hillaire 2015](https://www.slideshare.net/DICEStudio/physically-based-and-unified-volumetric-rendering-in-frostbite)

### Inferences
**Why froxels blur the cross** (1080p, 60° vertical view angle): a 5 cm bar covers ~16 px at 3 m and ~8 px at 6 m.

| Sampling | Cells across the bar at 3 m | at 6 m |
|---|---|---|
| Froxel 10 px | 1.6 | 0.8 (gone) |
| Froxel 8 px | 2 | 1 (barely) |
| Froxel 4 px | 4 | 2 |
| Half-resolution march | 8 | 4 |

**How the hero-lamp march works**
1. Per pixel at half resolution, find where the view ray enters and leaves the lamp's volume: sphere, cone, or for moonlight the box that a window's opening makes along the light direction. Spending 48 steps on 3 m instead of on 50 m gives 6 cm steps, which is what makes a cross crisp.
2. At each step test the existing shadow map once with hardware 2x2 filtering. A box of six maps needs one face choice per step, not six tests.
3. Move the lookup inside the lamp's radius with fixed blue noise. This softens the beam with distance for free and matches the soft surface shadows.
4. Multiply by the density and by the "fog so far" value from the froxel volume, so noise, height fog and fade-out agree.
5. Blur (depth-aware, 9 to 15 taps per direction), upsample, add.

**Cost with 6 to 30 lamps [estimate, RTX 4050 Laptop, 1080p]**

| Lamps with shadows in view | All in froxels, 192x108x64, 4 shadow tests | All marched at half res | Mix: 2 marched, rest froxels |
|---|---|---|---|
| 6 | 0.6 to 0.9 ms | 1 to 2.5 ms | 1.2 to 1.7 ms |
| 15 | 0.8 to 1.3 ms | 2 to 5 ms | 1.4 to 2.1 ms |
| 30 | 1.0 to 1.8 ms | 4 to 8 ms | 1.6 to 2.5 ms |

What counts is how many lamps overlap one point, not the total. Street lamps barely overlap, a hall with 24 lamps does. In the hall, give small lamps an unshadowed or single-test version.

**Clustered grid:** make the froxel grid a multiple of the 32x18 light tiles: 160x90 (5x5 per tile), 192x108 (6x6) or 256x144 (8x8, 7.5 px). Then a compute group inside one tile and slice reads its lamp list once. The depth slices of both grids should follow the same curve, or simply look up the cluster at each froxel's centre.

**Ray queries instead of shadow maps?** Technically yes: one ray per lamp per froxel. But 1.3 M froxels x 2 lamps x 1 ray is 2.6 M rays a frame for *one* hard sample, and it exists only on Vulkan. Shadow maps already exist, are cached and are cheaper per test. Use rays only as an option for a lamp without a shadow map, or at quarter grid. When ray shadows are switched on for surfaces, the shadow maps should still be drawn for hero lamps and the fog.

**Exact integration along the froxel:** near a bulb, brightness changes hugely within one froxel, so a moving lamp flickers. Use the atan formula from section 1 for the 1/d² part across the froxel's depth, times the average shadow of the 4 tests.

### Gaps
- No source gives froxel or march cost for box-shaped (six-map) shadows and 6 to 30 lamps. A 2017 paper on exactly cube maps plus soft bilateral filtering exists ([PMC5478108](https://pmc.ncbi.nlm.nih.gov/articles/PMC5478108/)) but the site's browser check blocked reading.
- Ray-query cost per froxel on this card: not published. Measure.

## 4. Putting it on fog, glass, sky, sprites and MSAA edges in a forward renderer

### Takeaway
Froxels fit a forward renderer with MSAA perfectly: each surface looks up the 3D texture at its own depth in its normal shader, so there are no edge halos, and glass and sprites do the same. The half-res hero pass is the awkward part: it needs scene depth after drawing and must be added before tone mapping.

### Cited Findings
- The finished volume holds, for every depth, the light added and the light lost. In a forward renderer it is applied directly while drawing each object: one lookup plus one multiply-add, any number of see-through layers. — [Wronski 2014](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf)
- There are no artefacts at depth edges, since each pixel uses its own full-resolution depth. It needs no scene depth, so it can run as soon as shadow maps are ready. — [Wronski 2014](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf)
- Correct mixing with glass and particles was the main reason for The Last of Us Part II to switch from its older 2D fog. Lighting its particles from the lit fog also cut particle cost drastically. — [Kovalovs 2020](https://history.siggraph.org/wp-content/uploads/2022/08/2020-Talks-Kovalovs_Volumetric-Effects-of-The-Last-of-Us-Part-Two.pdf)
- Tsushima keeps a second mode that stores the light arriving at each cell, so sprites can use it with their own opacity. — [Patry 2021](https://advances.realtimerendering.com/s2021/jpatry_advances2021/index.html)
- DOOM: The Dark Ages (2025) stores bounced light in a froxel volume (2-band spherical harmonics, 50 MB, 25 MB on weaker machines) and shares it between fog, particles and glass. — [Sousa, SIGGRAPH 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- Marching a post-process ray fails for see-through surfaces, which write no depth. — [three.js forum, Nov 2025](https://discourse.threejs.org/t/volumetric-lighting-in-webgpu/87959.md)
- NVIDIA's mesh method needs scene depth and suggests adding the light after blended objects. — [Hoobler 2016](https://developer.download.nvidia.com/gameworks/events/GDC2016/Fast%20Flexible%20Physically-Based%20Volumetric%20Light%20Scattering%20-%20Notes.pdf)

### Inferences
Suggested order in a frame:
1. Shadow maps, light clusters.
2. Compute: fog density, then lighting, then blur, then summing. No scene depth needed, so no depth prepass needed.
3. Forward pass: every opaque, glass and sprite shader ends with `colour = colour * fog.a + fog.rgb`, looked up at its own depth. MSAA edges come out right on their own.
4. Sky: look up the last slice, then add the present analytic distance and height fog beyond the grid's range. Use the same density function for both, or a seam shows at the border.
5. Hero beams: resolve depth to half resolution keeping **nearest and farthest** of each 2x2 (all MSAA samples), march both only where they differ much, blur.
6. Add the hero light **inside the present MSAA resolve shader**, before per-sample tone mapping: each sample picks near or far by its own depth. That avoids dark or bright rims around foreground edges.

- Avoid counting hero lamps twice: opaque surfaces use the volume without them. Glass and sprites need them, so keep a second small volume with only hero lamps (160x90x64, 7 MB), or accept missing beams on glass at first.
- Memory: 192x108x64 in RGBA16F is ~10 MB per volume; three volumes ~30 MB. Fine for 6 GB.
- Light leaking from behind walls: look up half a slice nearer to the camera than the surface.

### Gaps
- No source describes this exact mix with 4x MSAA and per-sample tone mapping; steps 5 and 6 are my design.

## 5. What makes it look good and not fake

### Takeaway
Four things matter most: never let shadowed fog go black (give it bounced light), use a phase function with a forward lobe **plus** a flat part, correct energy maths per slice, and restraint in density. Drifting noise should be faint. Visible motes are ordinary small sprites lit by the same beams, only near the camera.

### Cited Findings
**Bounced light**
- Without sky or bounced light in the fog, shadowed areas get far too dark, which looks wrong. — [Wronski 2014](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf)
- The Last of Us Part II lit its fog from up to 192 light probes per froxel, stored at lower resolution since bounced light changes slowly. — [Kovalovs 2020](https://history.siggraph.org/wp-content/uploads/2022/08/2020-Talks-Kovalovs_Volumetric-Effects-of-The-Last-of-Us-Part-Two.pdf)
- Remedy listed volumetric light as a main reason for choosing volumes of bounced light over light maps in Quantum Break. — [Silvennoinen & Timonen, SIGGRAPH 2015](https://www.advances.realtimerendering.com/s2015/SIGGRAPH_2015_Remedy_Notes.pdf) (excerpt only)
- Since only one bounce in the fog is simulated, some glow of its own is often needed to soften harsh shadows. — [Godot docs](https://docs.godotengine.org/en/stable/tutorials/3d/volumetric_fog.html)

**Phase function (which way fog throws light)**
- Henyey-Greenstein is cheap, and mixes of several are common. — [Wronski 2014](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf). The Schlick version avoids the power function with k = 1.55g − 0.55g³. — [Glatzel 2014](https://www.slideshare.net/slideshow/volumetric-lighting-for-many-lights-in-lords-of-the-fallen/34507223)
- Real fog droplets (5 to 50 µm): a mix of Henyey-Greenstein and Draine matches 95% of the exact answer, with one input, droplet size d in µm. — [Jendersie & d'Eon, SIGGRAPH 2023](https://research.nvidia.com/labs/rtr/approximate-mie/publications/approximate-mie.pdf)

```
Draine(a,g,u) = 1/(4 pi) * (1-g*g) / (1+g*g-2*g*u)^1.5 * (1+a*u*u) / (1 + a*(1+2*g*g)/3)
fog(u) = (1-wD) * Draine(0, gHG, u) + wD * Draine(alpha, gD, u)      // u = cos of the angle, 1 = straight on
gHG   = exp(-0.0990567 / (d - 1.67154))
gD    = exp(-2.20679   / (d + 3.91029) - 0.428934)
alpha = exp( 3.62489 - 8.29288 / (d + 5.52825))
wD    = exp(-0.599085  / (d - 0.641583) - 0.665888)
```

- Godot's default forwardness is a mild 0.2. — [Godot PR 53353, 2021](https://github.com/godotengine/godot/pull/53353)

**Energy**
- Multiplying light by one fade value per slice is wrong. For constant light S and thickness σ over depth D use S * (1 − exp(−σD)) / σ. This also reduced light leaking. — [Hillaire 2015](https://www.slideshare.net/DICEStudio/physically-based-and-unified-volumetric-rendering-in-frostbite)

**Many bounces inside the fog**
- Real fog softens beams because light bounces many times. — [Wronski 2014](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf)
- A screen-space blur that grows with fog depth copies the look of lamps and edges smearing in thick fog; cost depends only on resolution. — [Charles University paper, extending Elek et al.](https://cgg.mff.cuni.cz/~tomas/publications/pub-cescg-real-time-scattering/paper.pdf) (excerpt only). A Unity version exists since 2016: [forum](https://discussions.unity.com/t/screen-space-multiple-scattering/649273.md) (licence not checked).
- Unity HDRP 17 has a "multiple scattering intensity" that grows with distance. — [Unity manual](https://docs.unity3d.com/Packages/com.unity.render-pipelines.high-definition@17.0/manual/fog-volume-override-reference.html)

**Noise, height, lamp cores**
- One octave of Perlin noise moved by wind plus exponential height falloff. More octaves cost more for a barely visible gain. — [Wronski 2014](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf)
- Keep 3D noise textures at 64³ or below. — [Godot docs](https://docs.godotengine.org/en/stable/tutorials/3d/volumetric_fog.html)
- Tsushima uses exponential and S-shaped height falloff that can be integrated exactly, and particles for local variation. — [Patry 2021](https://advances.realtimerendering.com/s2021/jpatry_advances2021/index.html)
- Give every lamp a non-zero emission radius, which softens the hot core. — [Unity manual](https://docs.unity3d.com/Packages/com.unity.render-pipelines.high-definition@17.0/manual/fog-volume-override-reference.html)

### Inferences
**The exact fog formula can't go into a grid as it is.** Computed values, relative to light thrown evenly (= 1):

| Phase function | Towards the lamp 0° | 15° | 45° | from the side 90° | lamp behind you 180° |
|---|---|---|---|---|---|
| Fog, d = 10 µm (gHG 0.988, gD 0.556, α 22, wD 0.48) | 7375 | 5.6 | 0.85 | **0.02** | 0.16 |
| HG g = 0.2 | 1.9 | 1.8 | 1.5 | 0.91 | 0.56 |
| HG g = 0.5 | 6.0 | 5.0 | 1.9 | 0.54 | 0.22 |
| HG g = 0.7 | 19 | 10 | 1.4 | 0.28 | 0.10 |

- The forward spike is narrower than any froxel and would sparkle. Leave the HG part out and treat that light as passing straight through.
- From the side, true single-bounce fog is almost dark, so a window beam seen from the side would vanish. In reality more bounces fill it in. **Use 60 to 70% of a forward lobe + 30 to 40% even light.** Start: dust indoors HG 0.5 at 0.65 + even 0.35; street fog Draine (gD 0.55, α 20) at 0.6 + even 0.4; plain haze HG 0.7 at 0.6 + even 0.4.
- This also gives natural drama: walking towards a lamp in fog, its halo grows.

**Density start values** (σ = light lost per metre; visibility ≈ 3.9 / σ is the standard formula, from general knowledge): hallway dust 0.01 to 0.03; street in thick fog 0.06 to 0.12 (visibility 30 to 65 m); plain 0.0005 to 0.001 with height falloff 1/200 m. Share of light thrown on rather than swallowed: 0.99 for water fog, 0.9 for dust.

**Bounced light now:** the engine has one flat ambient colour. Use it for the fog straight away. Once probes exist, look them up at quarter grid (48x27x32) and add. In the hallway this must be blocked by walls, or dark rooms glow.

**Fake many-bounce:** add a second pass of each lamp with half the density, half the forwardness and half the strength, without shadow sharpness (blurred volume). Cheap in froxels, and it fills beam shadows softly.

**Motes (own proposal, no source found):** 300 to 800 tiny sprites in a wrapping 6 x 4 x 6 m box around the camera; drift 1 to 5 cm/s plus slow swirl; never under 1.5 px, fade the opacity instead; lit by the hero lamp's shadow map test at their centre and the forward lobe, so they appear only inside beams; fade out beyond 5 m and closer than 0.3 m. Likely under 0.1 ms.

**Noise:** strength ±20 to 30% of density, size 1 to 4 m, drift 0.1 to 0.3 m/s indoors, 0.5 to 1 m/s in the street. More looks like smoke.

**Exposure and tone:** exposure is fixed, so fog brightness directly shifts the picture. Keep density low, use the lamp's real brightness for its fog, and allow one "fog strength" per lamp (0 to 2) for the artist. A little bloom helps lamps in fog, but the halo should come from the volume first.

### Gaps
- No good technical source on visible dust motes.
- No perceptual study comparing phase mixes in games; start values above are for tuning in the look lab.

## 6. Which games are praised, and what did their developers say?

### Takeaway
Since about 2014 most documented ones use a view-aligned grid as the base. Those that need sharp shafts pay for a very fine grid, march lamps per pixel, or (Fallout 4) use lit-volume meshes.

### Cited Findings
| Game | What the developers say |
|---|---|
| Assassin's Creed 4 (2014) | First froxel fog, soft on purpose — [Wronski](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf) |
| Lords of the Fallen (2014) | Half-res march, 8x8 interleaving, depth-aware blur; chose it over billboards and screen-space shafts, which were too inflexible — [Glatzel](https://www.slideshare.net/slideshow/volumetric-lighting-for-many-lights-in-lords-of-the-fallen/34507223) |
| Fallout 4 (2015) | NVIDIA's lit-volume mesh; about 5% slower at low, about 40% at ultra — [Tom's Hardware](https://www.tomshardware.com/uk/news/gameworks-3-1-lighting-physx-techniques,31403.html) (excerpt only) |
| INSIDE (2016) | Local shadowed volumetrics; careful dithering against banding — [Playdead talk page](https://80.lv/articles/the-rendering-of-inside-low-complexity-high-fidelity) (excerpt only) |
| The Last of Us Part II (2020) | Froxels up to 4x4 px, probe-lit, moving lamps finished within one frame — [Kovalovs](https://history.siggraph.org/wp-content/uploads/2022/08/2020-Talks-Kovalovs_Volumetric-Effects-of-The-Last-of-Us-Part-Two.pdf) |
| Ghost of Tsushima (2021) | Tiny grid, excellent filtering, exact haze maths — [Patry](https://advances.realtimerendering.com/s2021/jpatry_advances2021/index.html) |
| Alan Wake 2 (2023) | Selected lamps marched in the pixel shader — [REAC 2024](https://enginearchitecture.org/downloads/REAC_2024_Remedy.pdf); fog, particles and water blended in three resolutions — [Remedy](https://remedygames.com/article/how-northlight-makes-alan-wake-2-shine) (both excerpt only) |
| DOOM: The Dark Ages (2025) | Froxel fog after Wronski, sharing bounced light with glass and particles — [Sousa](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf) |
| 007 First Light (2026) | Froxel fog kept for haze, plus full-res marched smoke — [CGWORLD](https://cgworld.jp/flashnews/01-202612-Mueller-Smolder.html), [slides](https://advances.realtimerendering.com/s2026/content/AlexanderMueller_Smolder_Siggraph26.pdf) (slides excerpt only; "kept for haze" is my reading) |

### Inferences
- The Last of Us Part II (moving torch) and Alan Wake 2 (selected lamps) support the "froxels for all, special care for hero lamps" plan.

### Gaps
- Red Dead Redemption 2 and INSIDE slides could not be opened, so their inner workings are unconfirmed here.

## 7. Ranked recommendation with parameters

### Takeaway
Build the froxel volume first, without history: it alone gives most of the gain in every test place. Then add a half-resolution march for up to 2 (at most 3) hero lamps for crisp beams. Together roughly 1.5 to 2 ms on the target card [estimate].

### Cited Findings (licences of usable code)
- [diharaw/volumetric-fog](https://github.com/diharaw/volumetric-fog): OpenGL compute froxel sample, **MIT** (2021). Best starting reference.
- [DiligentFX epipolar scattering](https://github.com/DiligentGraphics/DiligentFX/tree/master/PostProcess/EpipolarLightScattering): **[Apache 2.0](https://raw.githubusercontent.com/DiligentGraphics/DiligentFX/master/License.txt)**.
- [NVIDIA Volumetric Lighting](https://developer.nvidia.com/VolumetricLighting): members only, DirectX 11, licence not shown. **Don't use.**
- AMD GPUOpen: no volumetric fog sample found ([search result: SDK sample list](https://gpuopen.com/manuals/fidelityfx_sdk/getting-started/)).

### Inferences: the ranking

**1. Froxels + hero-lamp march (best picture).** The final target.
**2. Froxels alone, no history.** Step one, and the fallback setting. Best value.
**3. Half-res march for all lamps.** Crisp but costs per lamp, and sprites and glass stay unlit. Only if places have 1 to 4 lamps.
**4. Froxels + history.** Add later for moon, sun and standing lamps only. Needs last frame's camera matrix, not motion vectors. Cleaner thin rays, less work per frame.
**5. Lit-volume mesh.** Crispest without grain, but own code needed, no fog noise, and awkward with six maps per lamp.
**6. Analytic halo.** Not a rival but a helper: far street lamps without shadows, nearly free.
**7. Screen-space rays.** Only a cheap extra for the open plain.
**8. Epipolar, moment shadow maps.** Sun only, even fog; the latter leaks into dark rooms.
**9. Rays and reservoirs per froxel.** Revisit if temporal accumulation is ever built.

**Step 1: froxel volume**

| Setting | Start value |
|---|---|
| Grid | 192 x 108 x 64 (10 px, 6x6 per light tile). Low 160x90x64, high 256x144x96 |
| Range | Hall and hallway 32 m, street 96 m, plain 128 m + analytic fog beyond |
| Slices | z(i) = near * (far/near)^(i/N), near 0.25 m. With 64 slices to 64 m a slice is 27 cm thick at 3 m, 90 cm at 10 m |
| Format | RGBA16F; light stored divided by opacity |
| Shadow tests | 4 per lamp and froxel, spread in all three directions with a fixed blue-noise offset; 1 for lamps under 5% of the brightness |
| Shadow source | Existing maps with hardware 2x2 filter. For sun or moon through leaves, a 4x smaller blurred copy |
| Falloff | atan integral across the slice, lamp radius at least 5 cm |
| Blur | 3x3 Gaussian across, none in depth, before summing |
| Summing | S * (1 − exp(−σD)) / σ, front to back, one pass |
| Lookup | Trilinear first; tricubic as "high" |
| Cost | 0.8 to 1.3 ms [estimate]; low grid 0.4 to 0.7 ms |

**Step 2: hero lamps**

| Setting | Start value |
|---|---|
| Which | Lamp flag in the editor, or the brightest in view that has something sharp in front of it; at most 2, "high" 3. Fade over 0.5 s when the choice changes |
| Resolution | Half (960x540), near and far depth |
| Steps | 48 per ray, clipped to the lamp's cone, sphere or the window's beam; spread over 4x4 pixels: 12 per pixel "low", 24 "medium", 48 "high" |
| Noise | Blue noise 64x64, **not animated** |
| Blur | Depth-aware, 9 taps each way; 15 with 12 samples |
| Upsample | Bilinear, depth-aware only where a depth edge is found |
| Where added | In the MSAA resolve, before tone mapping |
| Cost | 0.2 to 0.45 ms per lamp + 0.2 to 0.3 ms blur and upsample [estimate] |

**Per test place**

| Place | Setup |
|---|---|
| Hallway | Hero: moonlight through the window, swinging lamp. Motes on. σ 0.015 |
| White chamber | Volume off or σ 0.002; clean air suits it |
| Foggy street | Froxels for all lamps, analytic halos beyond 60 m, hero: nearest lamp. σ 0.08, fog hugging the ground |
| Mansion hall | Froxels, 1 shadow test for small lamps, hero: none or the chandelier. σ 0.006 |
| Plain | Sun in froxels to 128 m, analytic haze beyond with the same formula. No hero |

**Order of work and how to judge it:** (a) froxels with ambient and sun, (b) lamps through clusters, (c) 4 tests and blur, (d) apply to glass, sprites and sky, (e) phase mix, noise, height, (f) hero march, (g) motes, (h) optional history, (i) bounced light once probes exist. For each: a switch, a before/after view, and a "reference" mode with 512 steps per full-res pixel and no blur, so faults can be seen against the truth.

**Known traps:** trails if the swinging lamp is ever accumulated; glow through walls from range spheres without shadow tests; a visible seam where grid and analytic fog meet; counting hero lamps twice; grain that crawls if noise is animated; both APIs differ in depth and Y direction when froxel positions are rebuilt.

### Gaps
- All costs for this card are scaled, none measured. Largest uncertainty: 4 shadow tests per froxel in a 4096² sheet (cache misses) and many overlapping lamps in the hall.
- Whether 24 samples per pixel plus blur is clean enough for the window's cross must be judged by eye; published examples used 16 with an 8x8 pattern and a 15-tap blur.
