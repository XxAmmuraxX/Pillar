# Build one light store that feeds everything

**The best picture this laptop can afford comes from one shared idea: keep the light of a room in a grid of small light samples ("probes"), light every ray hit with one shared function, and feed the results into the forward renderer that exists today.** Bounced light should come from probes first and later from one extra ray per pixel. Corners should come from one screen-space effect, whose radius shrinks as the bounced light gets finer. Real mirrors should draw the scene a second time. Polished floors and wet asphalt should trace mirror rays and blur them afterwards. Lamps should glow through a bloom that has no threshold, and beams should come from a fog volume plus a sharp pass for one or two important lamps. All of this keeps 4x MSAA (four samples per pixel, for smooth edges), and none of it needs NVIDIA's closed libraries. A "balanced" setting adds an estimated **4.4 to 7.4 ms** and mostly fits the 6 to 10 ms available. The "best picture" setting adds **6.9 to 12.0 ms**, so it will not hold 60 pictures a second everywhere at full resolution. Every millisecond figure for the RTX 4050 Laptop is an estimate scaled from other cards, so the first job is a proper ray speed test. A rough one, added below, found nothing that speaks against them.

## How to read this report

| Mark | Meaning |
|---|---|
| (est.) | Scaled to the RTX 4050 Laptop from another card, or reasoned. Never measured there. Expect errors of about ±40 % |
| (excerpt) | The researchers saw this only in a search result, not on the full page. Weaker |
| (own calc.) | Computed from published formulas, not measured in the engine |
| (code) | Read in the engine's source on 26 December 2026 |
| (judgement) | A conclusion of this report or its notes, not a quoted result |

The six research notes scaled published times in different ways. To get from an RTX 4080 to this laptop, one multiplies by 3.1, one by 3.4 and one by 4 to 6. That is why the ranges below are wide. No source measured any of these methods on an RTX 4050 Laptop.

## The answer in one table

| Feature | Best choice with ray queries | Without ray queries, or in OpenGL | Added cost at 1080p (est.) | Closest rival, and why it lost |
|---|---|---|---|---|
| **1. Light that bounces** | **Light probes updated by rays**, later with a half-resolution gather of one ray per pixel on top | The same probes, first loaded from a file, later traced in a compute shader | 1.3 to 1.8 ms, or 2.5 to 3.8 ms with the gather | ReSTIR GI has the finest detail, but costs about 7 ms even in small scenes |
| **2. Dark corners and creases** | **VBAO**, a screen-space effect, applied only to indirect light | The same | 0.3 to 0.6 ms | Ray-traced AO looks better alone, but the gather above does the same work with the same rays |
| **3. Reflections** | **Planar** for real mirrors. **Mirror rays, then blur** for floors and wet asphalt. Room cube maps and probes for rough things | Planar for mirrors and one main floor, room cube maps for the rest | 1.0 to 3.1 ms, plus 0.5 to 2 ms while a mirror is in view | Screen-space reflections can't show what is behind the camera |
| **4. Glow, eyes, tone mapping** | **Bloom without a threshold**, exposure that adapts about 60 %, tone mapping per MSAA sample as today, AgX as the curve to try | The same | 0.35 to 0.6 ms | Resolving to one HDR picture first loses most of a small lamp's glow |
| **5. Beams in the air** | **A froxel volume** for all lamps, plus a **sharp march** for 1 or 2 hero lamps | The same | 0.8 to 2.5 ms | Marching every lamp per pixel is crisp, but costs up to 8 ms with 30 lamps |

**A few words used throughout.** A *forward renderer* lights each object while it draws it. A *ray query* lets a shader ask what a ray hits. *Indirect light* is light that arrives after hitting something else first. A *froxel* is a small box in a 3D grid that follows the camera's view. A *cube map* is a picture of a room in all six directions. A *hero lamp* is one of the few lamps whose beam really matters in a place. *HDR* means brightness values above what a screen can show, and *tone mapping* squeezes them into what it can. *Resolving* turns the four MSAA samples of a pixel into one.

## Six facts in the engine's code that change the notes' advice

The notes worked from a short description of the engine. I checked their assumptions against the source. Six things differ, and some of them matter a lot.

| What the notes assumed | What the code does | What changes |
|---|---|---|
| Tone mapping is Khronos PBR Neutral, which crushes dark greys | Only its **bright half** is used. Everything up to 0.8 stays as it is ([shader](../../../Pillar/src/Pillar/Renderer/EmbeddedShaders.h)) | The main argument for replacing it falls away. See the section on glow |
| Exposure must be moved into the material shader | It is there already (`u_LightColor.w`) | Automatic exposure only has to supply that number |
| Compute shaders work in both APIs, and meshes bend in them | They run **only inside the Vulkan ray code**. Visible meshes bend in the vertex shader | Compute passes must be added to both backends. Motion vectors cost more work than the notes say |
| A ray hit knows nothing about materials | For materials with holes, it already finds the triangle, its texture coordinates and the texture (16 textures at most) | The hit table is an extension of something that works |
| The shadow maps can be used everywhere | With ray shadows switched on, **no lamp maps are drawn**. The lamp list also leaves out lamps whose light the camera can't see | Ray hits, fog and beams all need the maps and a complete lamp list. Both must be kept in every mode |
| Two formulas must be written: one keeps bright corners from getting too dark, one darkens reflections in creases | Both exist, but only for skin and for materials with painted occlusion | Reuse them for everything |

The graphics layer also has gaps that no note mentions: a pass can write only **one** colour image, shaders can't write into images, and there are no 3D textures and no 10-bit colour format (code). Each is needed by some step below, and the build order names where.

One measurement from this very laptop supports the plan. Finding lamp shadows with rays added **3 to 4 times** as much time as cached maps with hard edges, and 1.3 to 2.4 times as much with soft edges ([roadmap, phase 18](../../3D_ROADMAP.md)). Another program was using the card, so only the ratio counts. It means that ray hits and fog should read the cached maps and not send shadow rays of their own.

A first ray speed test followed after this report was written, on 26 December 2026: one lamp in the entrance hall, Vulkan, 1920 x 1080. **One shadow ray per pixel took about 0.8 to 1.0 ms** (2 rays per pixel added 1.6 ms, 5 added 5.0 to 5.5 ms). Another program kept the card about two thirds busy, so alone it should be faster. Rays towards a lamp are also the easy kind, because neighbours fly side by side; scattered ones, as for the gather, take longer. A gather sends a quarter of a ray per pixel and mirror rays send half of one, so nothing here speaks against the estimates below. Step 0 is still needed for scattered rays, in all five places.

## 1. Bounced light: probes first, one ray per pixel later

**Pick: a grid of probes that rays refresh every frame.** A probe is a point in the room that stores how much light arrives from each direction. A surface blends the probes around it in place of the flat ambient colour. NVIDIA describes this method (DDGI) as fit for forward renderers and free of any denoiser, a filter that removes grain ([NVIDIA, March 2020](https://developer.download.nvidia.com/rtx/rtxgi/NVIDIA-RTXGI-03-23-2020-v2.pdf)). It is the one strong method that needs no new images from the renderer. MSAA edges come out right on their own, because each surface looks up its own light.

**Then add a "final gather" on top.** Each pixel of a half-resolution picture sends one ray, and the light at the hit is read from the probes. This adds what probes are too coarse for, such as the soft shadow of a chair leg in bounced light. Store the direction of the light with it, as id does, or bumps from normal maps look flat. The same pair shipped in *DOOM: The Dark Ages*, and an early version in *Indiana Jones and the Great Circle*, both at 60 Hz ([Sousa, id Software, August 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)). *Metro Exodus Enhanced* and *Assassin's Creed Shadows* also keep probes as the base and trace finer rays on top ([NVIDIA, 2021](https://www.nvidia.com/en-us/geforce/news/metro-exodus-pc-enhanced-edition-ray-tracing-dlss/), [Ubisoft, 2025, excerpt](https://www.realtimerendering.com/advances/s2025/content/Advances%202025%20-%20Raytracing%20the%20world%20of%20Assassin's%20Creed%20Shadows.pdf)).

**Cost.** A stress test with 16,384 probes and 144 rays each took 6.08 ms on an RTX 2060 ([NVIDIA, 2020](https://developer.download.nvidia.com/rtx/rtxgi/NVIDIA-RTXGI-03-23-2020-v2.pdf)), a card about as fast as this laptop's in 3DMark. A quarter of the probes would cost 1.7 to 2.2 ms (est.), of which 0.75 to 0.93 ms is only the reading of probes in the picture. For id's full chain, the notes disagree: 1.3 to 2.2 ms in one, 2.5 to 4 ms in the other (both est.). Plan with the higher one, because a first version won't be as tuned as id's.

### Why the others lost

| Method | Picture | Cost here (est.) | Why not |
|---|---|---|---|
| ReSTIR GI (reuses good rays between pixels and frames) | Finest detail | About 7 ms in small scenes, with its denoiser | In practice it needs NVIDIA's closed denoiser. Bevy switched ReSTIR off by default in version 0.20 ([Bevy](https://bevy.org/news/bevy-0-20/)) |
| Surfels and probes (EA) | Very good | 2 to 3 ms | More than 50 compute shaders a frame ([EA, 2024](https://advances.realtimerendering.com/s2024/content/EA-GIBS2/Apers_Advances-s2024_Shipping-Dynamic-GI.pdf)). Too much for one person |
| AMD GI-1.x | Very good | 4 to 7.5 ms | Dearer, and written for DirectX 12 |
| Lumen (Unreal) | Very good | 7 to 10 ms with reflections | Epic says it doesn't work with forward shading ([Epic](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-technical-details-in-unreal-engine)) |
| 3D radiance cascades | Promising | Above 11.5 ms | Published in July 2026. Too slow, too young ([paper](https://www.alphaxiv.org/abs/2607.20384)) |
| Voxel cone tracing | Fair | About 9 ms | Leaks light through thin walls |
| Baked lightmaps | Cleanest for still rooms | About 0 | A swinging lamp can't be baked. *DOOM Eternal* needed 4 to 10 hours per level ([Sousa, 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)) |

### Weaknesses, and what to do about them

**Leaks through thin walls.** Each probe must also store how far it can see, so a surface can tell which probes are hidden from it. Resolution matters more for this distance than for the light: EA uses 14 x 14 values for distance and 6 x 6 for light ([EA, 2024](https://advances.realtimerendering.com/s2024/content/EA-GIBS2/Apers_Advances-s2024_Shipping-Dynamic-GI.pdf)). Probes that see mostly the backs of walls get moved or switched off ([Majercik et al., 2021](https://ar5iv.labs.arxiv.org/html/2009.10796)).

**Slow reaction.** Probes blend new light into old. If 97 % of the old light is kept each frame, 90 % of a change takes 76 frames to arrive, or 1.3 seconds. At 90 % it takes 22 frames, and at 80 % it takes 10 (own calc.). The engine knows which lamp moved, so it can lower that share only for the probes in that lamp's reach.

**Coarseness.** Probes stand 1 to 2 m apart indoors (judgement; NVIDIA advises [2 to 3 m](https://raw.githubusercontent.com/NVIDIAGameWorks/RTXGI-DDGI/main/docs/DDGIVolume.md)). Anything smaller needs the gather and the corner effect.

**One simplification.** Doom also stores hits in a "radiance cache", a table of small cells in the world. Leave it out at first. *Indiana Jones* lit the hits of its gather from the probes alone ([MachineGames, 2025](https://www.enginearchitecture.org/downloads/REAC_2025_Indy.pdf)), and the author of Bevy's ray tracer reports leaks and visible jumps from such a cache ([April 2026](https://jms55.github.io/posts/2026-04-12-solari-bevy-0-19)).

## 2. Dark corners: one effect whose radius shrinks

**Pick: VBAO.** *Ambient occlusion* (AO) estimates how much of the surrounding light a nearby shape blocks. Screen-space AO reads this from the depth image. Older kinds treat every object as endlessly thick, so a chandelier or a window bar leaves a dark smear on the wall behind. VBAO stores 32 small yes-or-no sectors per direction, so light can pass behind thin things. It costs only 0.01 to 0.02 ms more than the older GTAO on an RTX 2080 ([Therrien et al., January 2023](https://ar5iv.labs.arxiv.org/html/2301.11376)). Bevy replaced GTAO with it outright ([November 2024](https://bevy.org/news/bevy-0-15/)). At full resolution it should take **0.45 to 0.6 ms** (est.), scaled from Intel's XeGTAO, which takes 0.56 ms on an RTX 2060 ([XeGTAO](https://github.com/GameTechDev/XeGTAO)).

**The rival is ray-traced AO, and alone it looks better.** In the one measured comparison it scored 0.935 (2 rays) to 0.977 (8 rays) for similarity to an offline picture, against 0.911 for GTAO. With 2 rays it cost 2.25 ms, against 0.39 ms for GTAO, on an RTX 3070 ([Waldner, June 2021](https://kth.diva-portal.org/smash/get/diva2:1574351/FULLTEXT01.pdf)). Its real advantage is seeing what the camera can't, such as the wall beside you in a narrow hallway.

### The one consistent plan

The notes seem to disagree here. The corner notes want ray-traced AO if light comes from probes, and VBAO if there is a gather. The bounce notes want probes first and a gather later. Followed literally, that means building ray-traced AO and then throwing it away. **So don't build ray-traced AO as a feature of its own.** It needs the same half-resolution rays, blur, temporal filter and motion vectors as the gather. The gather only differs in what a hit returns: colour, not black.

| Stage | Bounced light | Corner effect | Starting radius (judgement) |
|---|---|---|---|
| A, soon | Flat ambient colour | VBAO | 1 to 2 m |
| B, after probes | Probes | The same VBAO | 0.5 to 1 m, about half the probe distance |
| C, after the gather | Probes and gather | The same VBAO | 0.1 to 0.3 m, only for details the rays blur away |

Between stages only one number changes. When the gather arrives, this happens to each part:

| Part | What happens to it |
|---|---|
| VBAO | Stays, with the small radius. *DOOM: The Dark Ages* and Unreal 5 both keep a screen-space effect on top of ray-traced light ([Sousa, 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf), [NVIDIA on UE 5.4, July 2024](https://dlss.download.nvidia.com/uebinarypackages/Documentation/UE5+Raytracing+Guideline+v5.4.pdf)) |
| Probes | Stay. They light the gather's hits, and still serve fog, glass, mirrors and OpenGL |
| Reading probes directly in the material shader | Stays for glass, for the balanced setting and for OpenGL. In the best setting, solid surfaces read the gather instead |
| Prepass | Stays, and gains motion vectors |
| Ray-traced AO | Never built separately. It is the gather's first working day: short rays, and every hit counts as black. After that, hits return their light, and then the rays get longer |

**Nothing is thrown away.** If the gather proves too expensive, its short-ray version stays as a cheaper setting. That is ray-traced AO in all but name, at about 1.1 to 1.4 ms with two rays (est.).

### Three rules that keep corners from looking dirty

**Darken only indirect light.** Lamps, sun and glowing things stay untouched ([Filament guide](https://google.github.io/filament/Filament.md.html)). **Never darken twice.** Where a material has painted occlusion, use the smaller of the two values, not their product ([Filament shader](https://raw.githubusercontent.com/google/filament/main/shaders/src/surface_light_indirect.fs)). **Leave mirrors and very smooth floors alone** once they show real reflections, because those already contain the darkening (judgement).

MSAA needs care as well. Bevy refuses to run AO with it, and Unreal's forward mode has none ([Bevy source](https://github.com/bevyengine/bevy/blob/main/crates/bevy_pbr/src/ssao/mod.rs), [Epic](https://dev.epicgames.com/documentation/en-us/unreal-engine/forward-shading-renderer-in-unreal-engine)). Filament shows the way out: the material shader picks the AO values whose depth matches the surface being drawn ([Filament shader](https://raw.githubusercontent.com/google/filament/main/shaders/src/surface_ambient_occlusion.fs)). Keep the noise pattern still, too. A pattern that changes every frame flickers unless several frames are blended.

## 3. Reflections: draw mirrors twice, blur rays for floors

**No single method wins on every surface.**

| Surface | Pick | Why |
|---|---|---|
| Flat mirror | **Planar**: draw the scene again from the mirrored camera | The cleanest picture, with MSAA inside the mirror. A ray gives one sample per pixel, so edges in the mirror would be jagged |
| Polished floor | **Mirror rays, then blur** | Sharp where a chair leg touches the floor, softer further away. Also shows what is off screen |
| Wet asphalt | The same pass, blurred more vertically than sideways | Rough wet ground stretches reflections towards the viewer ([Lagarde, 2012](https://seblagarde.wordpress.com/2012/12/10/observe-rainy-world/)) |
| Everything rougher than about 0.4 to 0.6 | Room cube maps, then probes | The reflection is too blurred there to show shapes, so rays add little (judgement) |

**Planar is not old-fashioned.** *007 First Light* (2026) uses it for mirrors, carried over from *Hitman* ([Aftermath, June 2026, excerpt](https://aftermath.site/bond-007-first-light-mirrors-reflections-interview/), [PCGH, May 2026](https://www.pcgameshardware.de/007-First-Light-Spiel-75274/Specials/Release-Test-Benchmarks-Review-1537195/2/)). Players complained about the blurry mirrors of *Alan Wake 2*, and one writer named planar as the better way ([80.lv, October 2024](https://80.lv/articles/metal-surface-reflections-in-alan-wake-2-s-the-lake-house/), opinion). The price is drawing the scene again: 0.5 to 2 ms for a mirror that fills 10 to 20 % of the screen (est.).

**"Mirror rays, then blur" is the key trick for floors.** Usually each pixel sends a random ray, and a heavy filter removes the grain. Here every ray goes in the exact mirror direction, so there is no grain. The clean picture is then blurred by roughness and distance. Its author measured 1.1 ms on an RTX 2080 Ti in a simple demo, and gives 1 to 2 ms for larger scenes ([McGuire, NVIDIA, March 2019](https://developer.download.nvidia.com/video/gputechconf/gtc/2019/presentation/s9900-irradiance-fields-rtx-diffuse-global-illumination-for-local-and-cloud-graphics.pdf), [May 2019](https://morgan3d.github.io/articles/2019-04-01-ddgi/overview.html)). That is **1.6 to 3.1 ms** here (est.). It needs no motion vectors and no history, so it can be built before both exist.

### Why the others lost

| Method | Why not |
|---|---|
| Screen-space reflections | A mirror in a hallway mostly shows what is behind the camera, and the screen doesn't have that. They also need last frame's picture and motion vectors ([AMD manual](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/stochastic-screen-space-reflections/)) |
| Random rays with a denoiser | Physically more correct, about 2.5 ms (est.). Needs motion vectors and history, and can smear or boil |
| NVIDIA's NRD denoiser | About 4.5 to 8.5 ms (est.), and its licence doesn't fit |
| One mirror ray in the material shader | Fine for a second or third mirror, and for mirrors seen in mirrors. Jagged inside |

### What surprises people about reflections

**A ray hit needs its own lamps.** The engine's lamp grid follows the camera, so a hit behind the camera would find no lamps and look black. Doom's slides give the same reason for a separate grid in world space ([Sousa, 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)).

**Mirrors miss some effects.** VBAO, fog froxels and the gather belong to the main camera. A planar mirror will have probe light, shadows and simple fog, but no moonbeam. A small second fog volume for the mirror camera would fix that for about 0.4 to 0.7 ms (est., judgement).

**Lamps can count twice.** A glowing bulb seen by a ray and the lamp's own highlight are the same light. Leave bulbs out of the rays on rough ground, and leave the highlight out on near-perfect mirrors (judgement).

**Small material fixes matter as much as rays.** The most important is specular anti-aliasing: raising the roughness slightly where the surface direction changes fast, so wet ground doesn't sparkle. MSAA can't fix that sparkle. It costs about 0.1 ms at *8K* on an RTX 2080 ([Tokuyoshi and Kaplanyan, 2021](https://www.jcgt.org/published/0010/02/02/paper-lowres.pdf)). Wet ground also needs to be darker and smoother, with flat puddles ([Lagarde, 2013](https://seblagarde.wordpress.com/2013/04/14/water-drop-3b-physically-based-wet-surfaces/)).

## 4. Glow, eyes and tone mapping: keep today's resolve and add a second one

**Pick: the bloom of the Call of Duty games, without a threshold** ([recipe with code, 2022](https://learnopengl.com/Guest-Articles/2022/Phys.-Based-Bloom))**.** *Bloom* is the soft glow around bright things, as light scatters in the eye. The picture is halved in size about six times, enlarged again step by step, and 5 % of the result is mixed into the scene. No threshold means nothing pops when it crosses a limit. Estimated cost: 0.2 to 0.35 ms, scaled from 0.72 ms for a longer chain with lens flares on an RX 5600 XT ([Froyok, December 2021](https://www.froyok.fr/blog/2021-12-ue4-custom-bloom/)). Star-shaped glow through a Fourier transform looks richer for streaks, but Epic aims it at cinematics and high-end hardware ([Epic](https://dev.epicgames.com/documentation/en-us/unreal-engine/bloom-in-unreal-engine)).

### Which way to resolve HDR

Both notes agree that the resolve must change before bloom, but not how. One wants the usual fix: weight each sample by 1/(1 + brightness), average them, undo the weight, and continue with one HDR picture. The other keeps today's way and adds a second, plain average only for bloom and exposure.

**Do the second one.** The numbers are clear:

| Way | Lamp edge on a dark wall, 0 to 4 of 4 samples covered (screen values) | Share of a 1-pixel lamp's light that reaches the glow | Flicker of that glow as the lamp moves |
|---|---|---|---|
| Plain average, then tone map | 59, 249, 250, 250, 250: jagged | 1.00 | 5 % |
| Weighted resolve | 59, 155, 198, 230, 250: good | **0.09** | **272 %** |
| **Tone map each sample, with bloom from a plain average** | 59, 142, 187, 222, 250: best | 1.00 | 5 % |

These are calculations from the notes, not measurements. I recomputed the light loss with my own script and got nearly the same result (0.10, 0.41 and 0.67 for lamps of 1, 2 and 4 pixels). The weighted resolve removes the very light that bloom needs. The extra plain resolve costs an estimated 0.03 to 0.06 ms, and the engine already tone maps per sample, so nothing good is given up. The one drawback: an effect that changes the HDR picture *after* the resolve, such as depth of field, has no place to go. If one is ever added, look at this choice again.

### Eyes that adjust

**Pick: a histogram that adapts only about 60 %.** The histogram counts how many pixels have each brightness. Ignore the darkest half and the brightest 5 %, and average the rest. Full adaptation makes every place equally bright, which kills a dark hallway. With partial adaptation, dark places stay darker. Unity's older defaults cut at the same points, and adapt at speed 2 towards bright and 1 towards dark ([Unity source](https://raw.githubusercontent.com/Unity-Technologies/PostProcessing/v2/PostProcessing/Runtime/Effects/AutoExposure.cs)). Give every place its own limits, about ±1.5 stops (a stop doubles or halves the light), and about ±0.5 in the hallway, or the swinging lamp will make the picture pump (judgement).

Being dazzled when stepping outside comes free with this. *Ghost of Tsushima* mostly measured the light that *falls on* things, so dark or bright materials change the exposure less ([Patry, 2021](https://www.advances.realtimerendering.com/s2021/jpatry_advances2021/index.html)). That is a good later upgrade.

### The tone curve: a smaller question than the notes say

The notes want to replace Khronos PBR Neutral with AgX, mainly because Neutral crushes dark greys. **The engine doesn't have that problem, because it leaves out Neutral's dark half.** I recomputed the table with the engine's real curve:

| Brightness in the scene | 0.005 | 0.01 | 0.02 | 0.05 | 0.18 | 0.5 | 1 | 2 | 4 | 8 | 16 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| **Engine today** | 16 | 25 | 39 | 63 | 118 | 188 | 243 | 252 | 254 | 254 | 255 |
| Full PBR Neutral | 1 | 3 | 12 | 42 | 118 | 199 | 245 | 252 | 254 | 254 | 255 |
| AgX, contrast 1.15, saturation 1.2 | 12 | 22 | 36 | 62 | 118 | 170 | 200 | 223 | 238 | 248 | 255 |

*Screen values from 0 to 255 (own calc.). All curves show middle grey, 0.18, as 118.*

So dark corners are not black because of the tone curve. The flat ambient light is the cause. AgX still has two real advantages, both in bright areas. It spreads everything from 1 to 16 over 55 steps where today's curve has 12, so a lampshade, its bulb and a window stay apart. And a very bright orange lamp turns slightly yellow (`#fad59d`), where today's curve turns it slightly pink (`#fec39c`). The price is duller colour and darker middle tones: 0.5 shows as 170, not 188.

**Pick: AgX as a switch next to today's curve, and let the lab decide.** I expect it to win in the lamp-lit places and today's curve to stay right for the white chamber. This is the least certain pick in the report. Gran Turismo 7's curve is worth a third switch: it keeps lamp colours strongest but is pure white from 1.47 on (own calc.). Both have MIT code ([AgX curve, May 2025](https://allenwp.com/blog/2025/05/29/allenwp-tonemapping-curve/), [GT7, 2025](https://blog.selfshadow.com/publications/s2025-shading-course/pdi/supplemental/gt7_tone_mapping.cpp)).

Two details decide whether the result looks clean. Add a little noise (*dither*) as the very last step, or dark walls show bands. And keep every image between tone mapping and that dither at 10 or 16 bits per channel, because the engine's default 8-bit format would bring the bands back.

## 5. Beams in the air: soft for all lamps, sharp for two

**Pick: a froxel volume first.** Each cell of the 3D grid works out how much lamp light its dust scatters towards the camera. The cells are added up from front to back, and every surface looks up the fog at its own depth. That suits this engine very well: MSAA edges, glass and sprites all work without extra effort ([Wronski, 2014](https://www.advances.realtimerendering.com/s2014/wronski/bwronski_volumetric_fog_siggraph2014.pdf)). The lookup goes exactly where the fog calculation sits in the material shader today (code). Estimated cost: 0.4 to 0.7 ms for a small grid and 0.8 to 1.3 ms for a finer one.

**Then a sharp pass for one or two hero lamps.** A froxel is about 10 pixels wide. A 5 cm window bar covers about 16 pixels at 3 m, so it is only 1.6 cells wide and blurs away. A hero lamp gets its own march instead: at half resolution, each pixel steps along its view ray through that lamp's light and tests the shadow map. *Alan Wake 2* also marches only selected lamps ([Remedy, 2024, excerpt](https://enginearchitecture.org/downloads/REAC_2024_Remedy.pdf)). Estimated cost: 0.2 to 0.45 ms per lamp, plus 0.2 to 0.3 ms for blur and enlarging.

**One change to the notes' design.** They add the hero beams in the final resolve, because the depth image only exists after drawing. Once the prepass from step 3 exists, depth is known *before* drawing. The beams can then be marched early and added in the material shader, with the same depth-matching lookup as AO. Bloom and exposure then see the beams without special handling (judgement).

### Why the others lost

| Method | Why not |
|---|---|
| Marching all lamps per pixel | Crisp, but 2 to 5 ms with 15 lamps and 4 to 8 ms with 30 (est.). Glass and sprites stay without beams |
| NVIDIA's lit-volume meshes | The crispest edges, but only even fog, and one mesh per shadow map. The library is closed and no longer supported ([NVIDIA](https://developer.nvidia.com/VolumetricLighting)) |
| Pre-filtered shadow maps | Sun only. In the authors' own test, a window into a fully dark room looks too bright, which is exactly the hallway ([Peters et al., 2016](https://faculty.digipen.edu/~gherron/references/References/ShadowAlgorithms/FilteredShadowMaps/MSMBeyondHardShadows.pdf)) |
| Screen-space rays | Vanish when the lamp leaves the screen |
| Random rays per froxel | Need a long history to look calm |

**What makes beams look real.** Shadowed fog must never go black, so give it ambient light now and probe light later. Fog scatters light mostly forwards, but a pure forward lobe makes a beam seen from the side disappear. Mix 60 to 70 % forward with 30 to 40 % even light (judgement). Never blend a swinging lamp over several frames, or it leaves a trail. *The Last of Us Part II* computed the light of moving lamps in full every frame for that reason ([Kovalovs, 2020](https://history.siggraph.org/wp-content/uploads/2022/08/2020-Talks-Kovalovs_Volumetric-Effects-of-The-Last-of-Us-Part-Two.pdf)). Unreal's own advice for fast-changing lamps is to switch them off in the fog ([Epic](https://dev.epicgames.com/documentation/en-us/unreal-engine/volumetric-fog-in-unreal-engine)).

## What the five features share

Building each feature alone would repeat a lot of work. Seven parts carry everything:

| Shared part | What it is | Who uses it |
|---|---|---|
| **Thin prepass** | A first quick drawing that stores depth, surface direction and roughness. Reduced to one sample per pixel by **picking** a real sample, never by averaging | VBAO, mirror rays, hero beams, gather |
| **Depth-matching lookup** | A few shader lines: of the nearest pixels in a smaller image, take the one on the same surface | The same four |
| **One hit function** | "What light leaves this point?" Average material colour, glow, lamps through cached shadow maps, last frame's probes | Probes, mirror rays, gather, reference view |
| **World lamp list** | All lamps, also behind the camera. The engine's bit masks per tile can be reused per box of the world | The hit function |
| **Shadow maps in every mode** | Also when surfaces use ray shadows | Hit function, fog, hero beams |
| **Second camera** | Drawing from another place, with its own lamp grid and culling | Planar mirrors, room cube maps |
| **Blur that respects edges** | One filter that doesn't cross from one surface to another | VBAO, mirror rays, hero beams, gather |

**Stay with forward rendering and MSAA.** Godot's Forward+ renderer feeds its effects from such a prepass today, and *Indiana Jones* shipped a close relative ([Godot source](https://raw.githubusercontent.com/godotengine/godot/master/servers/rendering/renderer_rd/forward_clustered/render_forward_clustered.cpp), [MachineGames, 2025](https://www.enginearchitecture.org/downloads/REAC_2025_Indy.pdf)). Deferred rendering stores surface data first and lights it later. Moving to it would cost months without any new light on screen, and make MSAA hard (judgement).

**Is blending over several frames needed?** Inside the light, yes: every shipped ray-traced system in the notes does it. For the final picture, no. The engine needs neither TAA nor DLSS, which blend whole pictures over time and can blur or smear them.

**Two rules for stored light.** Store it without exposure in probes, fog and history, or a change of exposure shows up in old data (judgement). And store probe and gather light in RGBA16F, because the smaller R11G11B10F shifts colours and shows bands ([Sousa, 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)). For bloom the small format is fine, since only 5 % of it is visible.

### One frame from start to end

| # | Pass | New? |
|---|---|---|
| 1 | Bend meshes for rays, update the ray scene, draw changed shadow maps | Exists |
| 2 | Prepass with 4x MSAA, then pick one sample per pixel | New |
| 3 | Update probes. VBAO. Mirror rays and blur. Fog volume. Hero beams. Later the gather | New |
| 4 | Planar mirror, only if one is in view | New |
| 5 | Main drawing with 4x MSAA. It reads everything from 3 and 4 | Changed |
| 6 | Sky, glass and sprites, lit by probes and fog | Changed |
| 7 | Plain average for bloom and the histogram | New |
| 8 | Final resolve: for each sample mix in bloom, correct exposure, apply the tone curve. Then average | Changed |
| 9 | Sharpen, full-screen effects, grain, dither, then the user interface | Dither is new |

## The build order: one test, then ten steps

The notes gave two orders, which fit together once their dependencies are written down. The reflection notes are right that the mirror-ray pass needs no history, motion vectors or denoiser. It does need depth, direction and roughness, and the prepass delivers those. So there is no need to draw the glossy objects a second time, as they suggested.

| # | Step | What becomes visible | Depends on | Cost per frame (est.) | Work |
|---|---|---|---|---|---|
| 0 | **Ray speed test.** One short ray per pixel at half and full resolution, in all five places, with no other program running. Timers per pass exist already | Nothing | – | 0 | Tiny |
| 1 | **End of the frame.** Plain resolve, bloom, histogram, tone curve switch, dither | Lamps glow, eyes adjust, dark walls have no bands | Compute passes in both backends, 10-bit format | 0.35 to 0.6 ms | Small to medium |
| 2 | **Calm highlights, and something to mirror.** Specular anti-aliasing, wet ground, lamp-sized highlights. Then the second camera: planar mirrors and room cube maps | **Mirrors stop being black.** Floors mirror their room. No sparkle | Second camera | 0.1 to 0.4 ms, plus 0.5 to 2 ms while a mirror is in view | Medium |
| 3 | **Prepass and VBAO** | Corners, creases, contact under feet and furniture | Shaders that write into images | 0.8 to 1.6 ms, partly earned back | Medium |
| 4 | **Hit table, hit function, world lamp list, reference view** (Vulkan) | A slow but correct picture to compare everything with | Extends today's table for holes | 0 in normal use | Medium |
| 5 | **Probes** (Vulkan). OpenGL loads saved ones | **The biggest change of all.** Walls light each other, and shadows get colour | 4 | 1.3 to 1.8 ms | Large |
| 6 | **Fog volume** lit by lamps, sun and probes | Halos in the street, soft beams in the hall | 3D textures, shadow maps in every mode. Better after 5 | 0.4 to 1.3 ms | Medium |
| 7 | **Mirror rays with blur** (Vulkan) | Polished floors and wet asphalt show the real room, sharp at contact | 3, 4, 5 | 1.0 to 3.1 ms | Medium |
| 8 | **Hero beams and dust motes** | The window's cross stands in the air | 3, 6 | 0.4 to 1.2 ms | Medium |
| 9 | **Motion vectors, temporal filter, gather** (Vulkan) | Soft contact shadows in bounced light | 3, 4, 5, and two colour images per pass | 1.5 to 2.2 ms, saves 0.5 to 0.8 ms | Large |
| 10 | **Live probes in OpenGL**, then extras: local exposure, HDR screens | Moving lamps change the bounce in OpenGL too | 5 | About 1.5 ms, OpenGL only | Medium to large |

**Why the end of the frame comes first.** All later light is judged through exposure and tone curve. Tuning lamps while exposure is a fixed number means tuning them twice.

**Why ray reflections wait for the probes.** Without them, the surfaces that rays hit are lit by a flat colour, and so is the reflection. Planar mirrors may come earlier, because they always match the room they show.

**What can move.** Step 6 can follow step 1 directly if the foggy street matters most, because its lamp part needs only the shadow maps. Steps 4 and 5 can come before 3, because probes don't need the prepass. Step 9 is the one to question at the end. Compare the result of step 8 with the reference view, and if the gap is small, stop there.

**Motion vectors belong in step 9 and not earlier.** They say how far each pixel moved since the last frame. The notes call them cheap because meshes bend in compute, but in this engine visible meshes bend in the vertex shader (code). Moving characters would have to be bent twice, once with last frame's bones. A shortcut is known from *Overwatch 2*: it reuses old light only for things that stand still, which needs just the camera's old position ([Blizzard, 2025](https://www.enginearchitecture.org/downloads/REAC_2025_Overwatch.pdf)). Try that first.

### Start values for the lab

All are starting points to tune by eye, from the [research notes](../research_notes/Best%20real%20time%20lighting%20methods/).

| Setting | Start |
|---|---|
| Probes | 1 to 2 m apart indoors, 64 rays each, light and distance stored |
| VBAO | 3 directions x 6 samples, 5 x 5 blur, radius from the stage table |
| Mirror rays | Full width, half height, up to roughness 0.4, then fade to cube map |
| Bloom | 6 levels at 1080p, amount 0.05, width 0.7 |
| Exposure | The part of the histogram from 50 to 95 %, 60 % adaptation, speed 3 towards bright and 1 towards dark |
| Fog grid | 160 x 90 x 64 (balanced), 192 x 108 x 64 (best). Both fit the 32 x 18 lamp tiles |
| Hero march | Half resolution, 48 steps, still noise |
| Fog density per metre | Hallway 0.015, street 0.08, hall 0.006 |

A lamp glows as strongly as it is bright. Its visible bulb should be about 10 to 200 times as bright as the lit wall, and never thinner than about one pixel, or it flickers with every method (own calc.).

## The budget: balanced fits, best picture only sometimes

**All numbers are estimates scaled from other cards.**

| Part | Balanced | Best picture | Based on |
|---|---|---|---|
| Prepass, picking samples, smaller copies | 0.5 to 1.0 | 0.5 to 1.0 | Memory arithmetic. No published timing found |
| VBAO | 0.3 to 0.4 | 0.45 to 0.6 | [XeGTAO](https://github.com/GameTechDev/XeGTAO), RTX 2060. Its medium level costs two thirds of high |
| World lamp list and probe update | 0.8 to 1.0 | 1.0 to 1.6 | [NVIDIA, 2020](https://developer.download.nvidia.com/rtx/rtxgi/NVIDIA-RTXGI-03-23-2020-v2.pdf), [Sousa, 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf) |
| Reading probes in the picture | 0.5 to 0.8 | – (the gather replaces it) | NVIDIA 2020, and [Wijetunga](https://diharaw.github.io/post/adventures_in_hybrid_rendering), RTX 2070 Super |
| Gather with its filter | – | 1.5 to 2.2 | Sousa 2025, RTX 4080 |
| Room cube maps and highlight fixes | 0.1 to 0.4 | 0.1 to 0.4 | No direct source |
| Mirror rays and blur | 1.0 to 1.7 | 1.6 to 3.1 | [McGuire, 2019](https://morgan3d.github.io/articles/2019-04-01-ddgi/overview.html), RTX 2080 Ti |
| Fog volume | 0.4 to 0.7 | 0.8 to 1.3 | [Hillaire, 2015](https://www.slideshare.net/DICEStudio/physically-based-and-unified-volumetric-rendering-in-frostbite), PS4 |
| Hero beams | 0.4 to 0.75 (1 lamp) | 0.6 to 1.2 (2 lamps) | [Peters et al., 2016](https://faculty.digipen.edu/~gherron/references/References/ShadowAlgorithms/FilteredShadowMaps/MSMBeyondHardShadows.pdf), GTX 980 |
| Bloom, exposure, tone curve, dither | 0.35 to 0.6 | 0.35 to 0.6 | [Froyok, 2021](https://www.froyok.fr/blog/2021-12-ue4-custom-bloom/), RX 5600 XT |
| **Sum** | **4.4 to 7.4 ms** | **6.9 to 12.0 ms** | |
| Planar mirror, only while in view | + 0.5 to 2.0 | + 0.5 to 2.0 | Share of today's frame time |
| **Sum with a mirror in view** | **4.9 to 9.4 ms** | **7.4 to 14.0 ms** | |

**Against the 6 to 10 ms available:** balanced fits, unless every part lands at its upper end while only 6 ms are free. Best picture has its middle at about 9.5 ms. It fits only in lighter views, and not with a mirror at the upper end. Together with today's estimated 4 to 10 ms, a whole frame would take 8 to 17 ms on balanced and 11 to 22 ms on best, without a mirror. Sixty pictures a second allow 16.6 ms.

**What to give up first.** Switching the gather off saves about 1 to 1.4 ms, and its absence is the hardest to notice. After that come the second hero lamp and the finer fog grid. The strongest lever is the existing resolution scale. At 80 % per side only 64 % of the pixels remain, and the best setting would drop to roughly **5.1 to 8.7 ms** (est., if per-pixel work shrinks with the pixels). Best light at 80 % resolution, sharpened up, may well look better than balanced light at 100 %. The lab should compare the two.

No place needs every row at once, either. The white chamber has clean air, and the plain has no mirror and no hero lamp.

**The prepass earns some time back**, because hidden surfaces no longer run the lamp shader. How much is unknown. An old test found no gain at all ([McGuire, 2013](https://casual-effects.blogspot.com/2013/08/z-prepass-considered-irrelevant.html)), so nothing is subtracted here. On Vulkan, running compute next to drawing may help later: id's chain fell from 1.9 to 1.4 ms on an Xbox Series X that way ([Sousa, 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)).

**Memory is no problem.** With stores as large as id's, everything new adds up to about 190 MB of 6 GB (est.).

## Without ray queries, and in OpenGL

Three of the five features need no rays at all. The other two have stand-ins.

| Feature | Fallback | What looks worse |
|---|---|---|
| Bounced light | **First:** the Vulkan version computes the probes once per level and saves them, and OpenGL loads the file. **Later:** a compute shader traces rays through its own search tree (a BVH) and updates the same probes live | With saved probes, a moving or switched lamp doesn't change the bounce. Live ones only react more slowly. No gather |
| Dark corners | The same VBAO, radius 0.5 to 1 m | Nothing |
| Mirrors | The same planar mirrors. The room cube map for mirrors seen in mirrors | Mirrors in mirrors are only roughly right |
| Polished floor | Planar for the one main floor, at half resolution and blurred | Only one flat floor at a time |
| Wet asphalt | Room cube map, plus the streaks that lamps make through normal shading | Moving things don't show in the wet ground |
| Glow, eyes, tone curve | The same | Nothing. HDR screens would be Vulkan only |
| Beams | The same | Nothing |

**The notes disagree on the probe fallback, and both are right at different times.** Saved probes are a small step once probes exist. But they need a card with ray queries to make them, so a level made without one would have none. The live version removes that limit. The MIT library [tinybvh](https://github.com/jbikker/tinybvh) has examples for OpenGL compute. From published GTX 1080 Ti figures, 1.5 ms should buy 300,000 to 400,000 rays per frame, enough to refresh the hallway every frame (est.).

I follow the reflection notes over the groundwork notes on one point: no screen-space reflections as a fallback. Planar mirrors and cube maps exist by then, and screen-space ones fail in the hallway.

## Licence traps

The engine is open source, so copied code needs a permissive licence. Ideas from papers can be written anew. This is a reading of licence texts, not legal advice, and patents were not checked.

| Code | Licence | Use it? |
|---|---|---|
| **NVIDIA RTXGI (DDGI), SHaRC, NRD, RTXDI, DLSS** | NVIDIA RTX SDKs licence. It forbids any use that would put the SDK under an open-source licence ([SHaRC](https://raw.githubusercontent.com/NVIDIA-RTX/SHARC/main/License.md), [NRD](https://raw.githubusercontent.com/NVIDIA-RTX/NRD/master/LICENSE.txt), [DLSS](https://raw.githubusercontent.com/NVIDIA/DLSS/main/LICENSE.txt)) | **No.** Read the papers only |
| NVIDIA HBAO+ | NVIDIA source licence, read in a [third-party copy](https://gitee.com/Jeffwolfman/HBAOPlus) | **No** |
| NVIDIA Volumetric Lighting | Members only, licence not shown | **No** |
| VBAO code in [Therrien's blog post](https://cdrinmatane.github.io/posts/ssaovb-code), Bend Studio's [contact shadows](https://bendstudio.com/blog/inside-bend-screen-space-shadows) | **None stated**, which means not allowed | **No.** Write it from the paper |
| [Intel XeGTAO](https://github.com/GameTechDev/XeGTAO) | MIT. Archived in April 2024 | Yes, as the base for VBAO |
| [Filament](https://raw.githubusercontent.com/google/filament/main/LICENSE) | Apache 2.0 | Yes. Best model for VBAO with MSAA, and for materials |
| [Wicked Engine](https://github.com/turanszkij/WickedEngine) | MIT | Yes. Best model for probes, also without ray hardware |
| [hybrid-rendering](https://github.com/diharaw/hybrid-rendering) and [volumetric-fog](https://github.com/diharaw/volumetric-fog) by the same author | MIT | Yes. Small, readable samples |
| [AMD FidelityFX SDK 1.1.4](https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/v1.1.4/docs/license.md) | MIT | Yes. Take this version: newer ones contain parts whose licence is unclear |
| Bevy, kajiya | MIT or Apache 2.0 | Yes, as reference |
| AgX curve by allenwp, Gran Turismo 7 curve, tinybvh | MIT | Yes |

List every copied piece in `docs/THIRD_PARTY_NOTICES.md`. Apache 2.0 also asks for a note in changed files. If DLSS is ever wanted, Bevy's way is the model: the repository never contains it, and whoever builds the engine downloads it from NVIDIA ([Bevy's wrapper](https://raw.githubusercontent.com/bevyengine/dlss_wgpu/main/README.md)). In November 2026 a developer asked NVIDIA what an open-source engine may include, and the notes found no answer yet ([forum](https://forums.developer.nvidia.com/t/licensing-questions-about-open-sourcing-an-rtx-based-game-engine/388888)).

## Risks, and what is still open

| Risk | How it shows | What to do |
|---|---|---|
| The estimates are wrong | A step costs twice as much as planned | Step 0, and a timer on every pass from its first day |
| Light leaks through thin walls | A glow at the foot of a wall | Store distances in probes. Make walls thick in the level where possible |
| Leaves and grass slow down rays | The plain gets expensive, because rays must check each hole in a texture | Leave grass out of probe and mirror rays (judgement) |
| Holes at the edges of leaves | The prepass and the main drawing disagree about which samples a leaf covers | Use exactly the same cut-out code in both |
| Ray paths disagree in brightness | The mirror shows a brighter room than the eye does | One hit function for everything, and the reference view |
| Beams counted twice | A hero lamp's beam is too bright | Leave hero lamps out of the fog volume for solid surfaces |
| Glow changes with the resolution scale | Lamps look different at 50 % | Choose the number of bloom levels from the image height |

These questions stayed open. Only tests in the engine can answer most of them.

| Question | How to find out |
|---|---|
| How fast is this card at rays in these five places? | Step 0 |
| Is an average colour per material enough at a hit for bounced light? No published test was found | A switch: average against the real texture. Mirror rays need the texture anyway |
| Is VBAO calm enough without blending frames? | Move slowly past the chandelier and the window bars |
| Are 12, 24 or 48 samples per pixel needed for the window's cross? | Compare with a 512-step reference |
| AgX, Gran Turismo 7 or today's curve? | The before-and-after view, once bloom and exposure work |
| Is the gather worth its cost? | Compare step 8 with the reference view |
| Can this laptop's screen show HDR? | Ask Vulkan for the supported formats |

Some sources could not be opened. The *Red Dead Redemption 2* fog slides, Lumen's 2022 slides and the notes to Call of Duty's 2026 talk on ray budgets are missing here. Nothing above depends on them.

## Conclusion

The five features look like five projects, but they are really two: a store of light in the world, and a thin description of the visible surfaces. Once both exist, each feature is a fairly small shader that reads them. That is why the order matters more than any single choice of method, and why ray-traced AO, a tempting feature of its own, turns out to be just the first day of the gather.

The estimates also shift the question for this laptop. It is not which effects fit, but at which resolution. The best light at 80 % resolution costs only a little more than balanced light at 100 %, and the look lab is the right place to find out which one looks better.
