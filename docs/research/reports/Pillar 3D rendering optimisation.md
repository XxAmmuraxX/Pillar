# Lock Pillar's 3D data formats first

**The biggest wins come from old, proven ideas: skip what the camera cannot see, draw repeated objects together, use simpler models far away, and store everything in fewer bytes.** What is urgent is not a clever algorithm. It is choosing four data formats before Phases 1 to 4 build on them: depth, vertices, transforms and materials. Changing those later means touching every shader, pipeline and saved asset. "Turning the colour to 4 bits" is the right instinct with the wrong unit: sprites and vertices should use **4 bytes, not 4 bits**, per colour. Real 4-bits-per-pixel storage exists, but for textures on 3D models. Two faults need fixing first. On the dev laptop OpenGL runs on the Intel chip while Vulkan runs on the NVIDIA card, so any comparison between them is meaningless. And, judging from the code, the Vulkan backend rejects AMD cards on Windows. That has not been tried on an AMD PC. Most of the headline 2024–2026 research targets ray tracing or billions of triangles, so only a few pieces of it fit Pillar.

**Nothing has been timed inside Pillar yet.** Every gain below is a prediction, and most published figures come from other hardware.

## How to read the tables

**Evidence.** *Strong* means a specification fact, simple arithmetic, or a repeated test on this laptop. *Medium* means one good test on other hardware or in one scene. *Weak* means advice, old results or estimates.

**"Own test"** means a small throwaway program run on the dev laptop on 22 December 2026, outside the engine. The graphics tests used OpenGL only, and no AMD card. Other programs were running and clock speeds were not locked, so trust the ratios more than the milliseconds. The code is in the [bench folder](../research_notes/Pillar%203D%20rendering%20optimisation/bench/).

**Effort.** *Small* is a contained change. *Medium* changes the shared API or adds one new system. *Large* adds several systems.

**Works on** lists OpenGL / Vulkan / the Intel UHD 770 chip.

## Group A: decide now, because it is expensive to change later

Ranked by importance.

| # | What it is | What it gives | Evidence | Downside | Effort | Works on | Phase |
|---|---|---|---|---|---|---|---|
| 1 | **Know which GPU is running, and add timers.** Request the NVIDIA card for OpenGL, log the GPU name, time each frame. | Numbers you can trust. No speed by itself. | Strong. Saved run logs show the two backends on different GPUs ([engine facts](../research_notes/Pillar%203D%20rendering%20optimisation/engine_context.md)). | Windows can ignore the request, so check the log. | Small | Yes / Yes / Yes | New Phase 0 |
| 2 | **Reversed 32-bit depth.** The depth buffer stores how far away each pixel is. "Reversed" stores near as 1 and far as 0. | Image quality: stops distant surfaces flickering through each other. Also fixes AMD support. | Strong for precision. In a simulation, wrongly ordered or tied depth pairs fell from 63% to 0% ([NVIDIA](https://developer.nvidia.com/blog/visualizing-depth-precision/)). Godot reports no speed cost, without published measurements ([Godot](https://godotengine.org/article/introducing-reverse-z/)). | Every depth comparison and clear value flips, and the depth format is hard-coded in several Vulkan files. | Small to medium | Yes / Yes / Yes | New Phase 0 |
| 3 | **Small number types and per-object data in the shared API.** Let shaders read 8, 10 and 16-bit numbers, and one record per object instead of one per corner. | Memory and CPU. Unlocks rows 6 and 14. | Strong. Vulkan requires nearly all the formats needed ([Vulkan spec](https://github.com/KhronosGroup/Vulkan-Docs/blob/main/chapters/formats.adoc)). | Both backends change. | Medium | Yes / Yes / Yes | 4 (instancing part moved from 8) |
| 4 | **Split local and world transforms.** Local means "relative to my parent". World means "final place in the scene". | CPU. | Strong for the ratio. 10,500 objects took 0.30–0.36 ms, against 1.3–1.6 ms when parents are looked up by ID ([own test](../research_notes/Pillar%203D%20rendering%20optimisation/cpu_side_and_measurement.md)). | The parents-first order must be repaired after adds, deletes and re-parenting. | Medium | Yes / Yes / Yes | 1 and 2 |
| 5 | **Refer to objects and materials by number.** One 64-byte record per object, sorted by one 64-bit number. | CPU. Makes rows 14 and 25 additions instead of rewrites. | Medium. Vendors agree on it ([NVIDIA](https://developer.nvidia.com/blog/advanced-api-performance-descriptors)), but no trustworthy desktop timing was found. | A material can no longer assume a fixed texture slot. | Medium | Yes / Yes / Yes | 4 |
| 6 | **Compact mesh format.** 16 bytes per vertex (a vertex is one corner point of a model). | Memory: half of today's 32 bytes. | Strong for memory. GPU time did not change against 32-byte vertices on either GPU ([own test](../research_notes/Pillar%203D%20rendering%20optimisation/geometry_data_packing.md)). | Repeating textures need a scale and offset. Separate pieces that must meet can show cracks. | Medium | Yes / Yes / Yes | 4 and 6 |
| 7 | **Cooked assets and handles.** Cooking converts a source file once into the exact form the GPU wants. A handle is a small number that names a loaded asset. | Loading and CPU. | Weak to medium. About 370 ms against 14 ms of CPU work for one 4096×4096 texture, calculated from other machines' speeds ([stb_image rate](https://qoiformat.org/benchmark/), [Zstd rate](https://github.com/facebook/zstd)). | Needs a cache folder and rebuild rules. | Medium | Yes / Yes / Yes | 3 |
| 8 | **Forward rendering, in three groups.** Forward lights each object as it is drawn. (Deferred saves surface details first and lights them later. A visibility buffer first saves only which triangle covers each pixel.) Groups: solid, cut-out like leaves, see-through. | GPU. Also keeps sprites, transparency and clean edges simple. | Medium. With large triangles, forward took 1.63 ms, deferred 1.81, visibility buffer 2.19. With 1-pixel triangles the order reverses: 10.27, 6.43, 4.34 ([Filmic Worlds](https://filmicworlds.com/blog/visibility-buffer-rendering-with-material-graphs/), RTX 3070, one synthetic scene). | Tiny triangles become costly, so row 15 matters. | Small | Yes / Yes / Yes | 4 |
| 9 | **Passes say what they keep.** A pass is one stage of drawing. Each states its inputs, outputs and what can be thrown away. | GPU memory traffic. | Weak on desktop. Discarding depth cut writes from 986 to 432 MiB/s on a phone ([Khronos](https://docs.vulkan.org/samples/latest/samples/performance/render_passes/README.html)). | A wrong "discard" gives a corrupt image. | Small | Yes / Yes / Yes | 4 |

## Group B: build when its phase arrives

The ranking continues, roughly most valuable first.

| # | What it is | What it gives | Evidence | Downside | Effort | Works on | Phase |
|---|---|---|---|---|---|---|---|
| 10 | **Reuse descriptor sets.** A descriptor set tells a shader which textures and buffers to use. | CPU. | Medium. 44 to 27 ms per frame on a 2019 phone in a draw-heavy scene ([Khronos](https://docs.vulkan.org/samples/latest/samples/performance/descriptor_management/README.html)). | Saved sets must be dropped when a texture is deleted. | Small | Not needed / Yes / Yes | 4 |
| 11 | **Mipmaps and better filtering.** Mipmaps are pre-shrunk copies of a texture, used at a distance. | Quality and GPU. Stops distant textures shimmering. | Strong for quality ([Imagination](https://docs.imgtec.com/performance-guides/graphics-recommendations/html/topics/using-mipmapping-to-improve-quality-and-performance.html)). No desktop frame-time figure was found. | One third more texture memory. | Small | Yes / Yes / Yes | 4 (moved from 8) |
| 12 | **Pipeline cache and pre-built shaders.** A pipeline is a shader plus its fixed settings, compiled by the driver. The cache saves the result to disk. | Loading. Fewer first-use hitches. | Medium. 50.4 to 24.4 ms on a phone ([Khronos](https://docs.vulkan.org/samples/latest/samples/performance/pipeline_cache/README.html)). NVIDIA may gain little, because its driver has its own cache. | Pre-built shaders add a build step. | Small | Not needed / Yes / Yes | 4 (moved from 8) |
| 13 | **Skip off-screen objects** (frustum culling). Test each object's box against the camera's view. | CPU and GPU. | Strong for cost: 10,000 boxes in 0.018 ms ([own test](../research_notes/Pillar%203D%20rendering%20optimisation/cpu_side_and_measurement.md)). Medium for gain: one scene went from 8.2 to 3.3 ms per frame ([bruop](https://bruop.github.io/frustum_culling/)). | A wrong box makes objects vanish. | Small | Yes / Yes / Yes | 8, first |
| 14 | **Instancing.** Draw many copies with one command, giving each copy a small record. | CPU, mostly. | Strong. Building and uploading sprites took 3.6–3.9 times less time, using a 32-byte record ([own test](../research_notes/Pillar%203D%20rendering%20optimisation/geometry_data_packing.md)). | Drawing was 4–7% slower on the RTX 4050 and equal on Intel. No recent AMD card was tested. | Medium | Yes / Yes / Yes | 8, second |
| 15 | **Level of detail (LOD).** Simpler versions of a model for when it is far away. | GPU. | Medium. 55.2 to 8.38 ms in one very dense scene on an RTX 4070 Ti ([zeux](https://zeux.io/2023/04/28/triangle-backface-culling/)). | You can see the switch if it happens too early. | Medium | Yes / Yes / Yes | Make in 6, use in 8 |
| 16 | **Tidy meshes on import.** The meshoptimizer library reorders triangles so the GPU reuses its work. | GPU. | Strong. A shuffled mesh took about 4 times longer than an ordered one ([own test](../research_notes/Pillar%203D%20rendering%20optimisation/geometry_data_packing.md)). That is the worst case. | Little gain on models that are already tidy. | Small | Yes / Yes / Yes | 6 |
| 17 | **Compressed textures.** The GPU reads them while they stay compressed. | Memory: 4 to 8 times less. | Strong for memory, which the format fixes ([Microsoft](https://learn.microsoft.com/en-us/windows/win32/direct3d11/texture-block-compression-in-direct3d-11)). No speed test was found. | Damages small pixel art. | Medium | Yes / Yes / Yes | 6 |
| 18 | **Load in the background.** Read and decode files on other threads. | Loading. Removes freezes. | Weak. Sound reasoning, not measured here. | Threading bugs. Uploads still need a per-frame limit. | Medium | Yes / Yes / Yes | 7, if stalls show |
| 19 | **Cheaper OpenGL updates.** Keep one buffer permanently open for writing, and remember state in the engine. | CPU. | Weak, from 2014. In a synthetic sprite test an open buffer ran 4.5 times faster than today's update call ([NVIDIA talk](https://www.ozone3d.net/dl/201401/NVIDIA_OpenGL_beyond_porting.pdf)). | Needs fences, which are signals that the GPU has finished reading. | Medium | Yes / Not needed / Yes | 8 |
| 20 | **Tighter Vulkan barriers.** A barrier makes later GPU work wait for earlier work. | GPU. | Medium. Narrower waits saved up to 5% on an RTX 5070 in synthetic tests. Removing redundant barriers made one AMD chip about 42% slower ([study](https://huggingface.co/papers/2607.26506.md)). | Easy to get wrong. Keep validation on. | Small | Not needed / Yes / Yes | 4 (three quick fixes), 8 |
| 21 | **Lower-resolution 3D, sharp 2D.** Draw 3D smaller, enlarge it, then draw sprites and text at full size. | GPU. The largest single lever for the Intel chip. | Strong arithmetic: 1280×720 has 44% of the pixels of 1920×1080. The time saved is unmeasured. | 3D looks softer. | Medium | Yes / Yes / Yes | 8 |
| 22 | **Smaller HDR image format.** HDR means colours brighter than white. `R11G11B10F` is 4 bytes per pixel, against 8 for `RGBA16F`, the engine's only HDR format. | GPU memory traffic. | Strong for size, weak for time ([Wronski](https://bartwronski.com/2017/04/02/small-float-formats-r11g11b10f-precision/)). | No transparency channel, slight colour shifts and banding. | Small | Yes / Yes / Yes | 8 |
| 23 | **Many lights and sun shadows.** Split the screen into tiles and list the lights touching each. Then 3 to 4 shadow images for the sun, redrawn only when needed. | GPU. | Medium. An older Intel chip handled 1,024 lights at 1080p in about 5.5 ms ([daveh355](https://github.com/daveh355/clustered-shading)). It used deferred lighting. | Several new systems. | Large | Yes / Yes / Yes | After 8 |
| 24 | **Smooth edges that suit pixel art.** 4x MSAA smooths model edges and leaves texture interiors alone. | Quality. | Weak: documentation only ([Godot](https://docs.godotengine.org/en/stable/tutorials/3d/3d_antialiasing.html)). | More GPU memory. On Intel offer 2x, a cheap filter (FXAA), or none. | Medium | Yes / Yes / With care | After 8 |
| 25 | **Multi-draw indirect.** One command draws a whole list of different meshes from shared buffers. | CPU. | Medium, about 2014. CPU time was 1.10 ms against 7.42 for today's style of update, at 68,452 draws. At about 11,000 draws the gain was only 1.6 times ([NVIDIA](https://github.com/nvpro-samples/gl_cadscene_rendertechniques)). | Needs storage buffers (large shader-readable arrays) and one shared texture table. | Large | Yes / Yes / Yes | After 8 |
| 26 | **Slug text.** Draws letters from their curves, so text is sharp at any size. | Quality and texture memory. | Strong for the licence, none for speed ([Terathon](https://terathon.com/blog/decade-slug.html)). | You must credit the author. | Medium | Yes / Yes / Yes | Any time |

## Group C: skip or watch

| What | Verdict | Why |
|---|---|---|
| 4-bit-per-channel colour (`RGBA4444`) | Skip | Neither GPU accepts it for vertices. As a texture it is 16 bits per pixel, which is bigger and worse than BC7. |
| Mesh shaders (GPU programs that output small triangle groups) | Watch | The UHD 770 lacks them. NVIDIA says large wins are not guaranteed ([NVIDIA](https://developer.nvidia.com/blog/using-mesh-shaders-for-professional-graphics)). |
| Nanite-style geometry (detail varies inside one model) | Watch | It needs very dense models. See the research section. |
| Culling on the GPU | Watch | This laptop's CPU tested 100,000 boxes in about 0.2 ms, so the CPU is enough for a long time. |
| Hiding objects behind others (occlusion culling) | Watch | It pays off in cities and interiors. In one test it only tied at 74 million triangles, and its authors call it worthwhile above about 100 million ([Kitware](https://www.kitware.com/webgpu-occlusion-culling-in-vtk/)). That test compared two different renderers. |
| Deferred rendering, visibility buffer | Skip | They win only when triangles are tiny. Both make transparency and clean edges harder. |
| Drawing depth first (depth prepass) | Off by default | Test results disagree. Add a switch later if pixel shading proves costly. |
| Work graphs | Skip | Microsoft froze them at Shader Model 6.9 ([compiler change](https://github.com/microsoft/DirectXShaderCompiler/pull/8798)). They still run there, but neither dev GPU offers them in Vulkan. |
| ReSTIR, MegaLights (lighting by random sampling) | Skip | Built for ray-traced renderers, and the UHD 770 has no ray tracing. |
| Ray-traced shadows | Watch | A possible extra for RTX cards, never a requirement. |
| Virtual shadow maps | Skip | Epic designed them around Nanite ([Epic](https://dev.epicgames.com/documentation/en-us/unreal-engine/virtual-shadow-maps-in-unreal-engine)). |
| Neural texture compression | Watch | It saves memory Pillar is not short of, and costs frame time. |
| DLSS, FSR (rebuild a big image from a small one) | Watch | They need motion vectors, meaning how far each pixel moved. Leave room for them. FSR on the UHD 770 is unproven. |
| Frame generation | Skip | It raises the displayed frame rate, not how fast the game responds. |
| Descriptor heaps, shader objects (Vulkan's newer replacements) | Watch | Intel's Windows driver has neither yet. Row 5 makes a later move easy. |
| DirectStorage, GPU decompression | Skip | The desktop RTX 4060 lost speed in its slowest 1% of frames, in two games ([Tom's Hardware](https://www.tomshardware.com/pc-components/gpus/testing-directstorage-with-gpu-decompression-do-blackwell-gpus-have-the-upper-hand)). No RTX 4050 was tested. |
| Sparse textures | Skip | Developers report unpredictable stalls ([NVIDIA forum](https://forums.developer.nvidia.com/t/sparse-texture-binding-is-painfully-slow/259105)). |
| Gaussian splats | Skip | An RTX 3050 class GPU reached about 46 fps at half a million splats, and the authors call that optimistic ([paper](https://arxiv.org/pdf/2604.07177)). |
| Threads for transforms and culling | Wait | Both take well under 1 ms at 10,000 objects. Reconsider above about 0.5 ms. |
| EnTT 4.0 | Wait | It needs C++20 ([build file](https://github.com/skypjack/entt/blob/v4.0.0/CMakeLists.txt)). Pillar uses C++17. |
| Compiler speed switches | Mostly skip | Link-time optimisation averaged 0.9% in a Microsoft test ([Microsoft](https://devblogs.microsoft.com/cppblog/game-performance-and-compilation-time-improvements-in-visual-studio-2019/)). Turn it on for release builds only. |

## Use 4 bytes per colour, and 4 bits per pixel only in textures

Today a sprite colour is four 32-bit numbers: 16 bytes. **Eight bits per channel gives 256 levels each and takes 4 bytes in total.** That is a 4 times saving with no visible loss for ordinary tints.

Going down to 4 bits per channel would save only 2 more bytes. It leaves 16 levels per channel, so fades would show clear steps. Neither GPU can read it as a vertex format either.

Two limits come with 4-byte colour. It cannot hold values above 1.0, so if a tint is ever used to make something glow, add a separate brightness value. It also loses dark shades when it stores linear light, the form that lighting maths uses ([Demofox](https://blog.demofox.org/2018/03/10/dont-convert-srgb-u8-to-linear-u8/)). For lit 3D objects, store the tint in sRGB, the normal image encoding, and convert it in the vertex shader. Leave the existing 2D path as it is, so old scenes look the same.

**Four bits per pixel is real for compressed textures.** The GPU stores each 4×4 block of pixels in 8 or 16 bytes and decodes it as it reads ([Microsoft](https://learn.microsoft.com/en-us/windows/win32/direct3d11/texture-block-compression-in-direct3d-11)).

| Format | Bits per pixel | 2048×2048 texture with mipmaps | Use it for |
|---|---|---|---|
| RGBA8 (today) | 32 | 21.3 MiB | Pixel art, UI |
| BC7 | 8 | 5.3 MiB | Main colour on 3D models |
| BC5 | 8 | 5.3 MiB | Normal maps, which fake surface bumps |
| BC6H | 8 | 5.3 MiB | HDR skies |
| **BC1** | **4** | 2.7 MiB | Less important colour, distant props |
| **BC4** | **4** | 2.7 MiB | One channel, such as roughness |

BC1 shows banding and green tints on smooth gradients, while BC7 handles them well ([Nathan Reed](https://www.reedbeta.com/blog/understanding-bcn-texture-compression-formats/)). Use BC7 by default. A set of three 2048×2048 textures for one material drops from 64 MiB to 16 MiB.

**Do not compress the existing sprites.** All 158 of the smallest ones together use only about 1.6 MiB. A test with a simple BC1 encoder damaged them visibly ([own test](../research_notes/Pillar%203D%20rendering%20optimisation/textures_memory_loading.md)). A 4-bit palette would be exact, but only 6 of the project's 182 tested images have 16 colours or fewer.

## Recommended data layouts

| Data | Today | Recommended |
|---|---|---|
| One sprite | 160 bytes | **40 bytes** |
| One mesh vertex | 32 bytes | **16 bytes** |
| One index (which vertex comes next) | 4 bytes | **2 bytes** if the mesh has under 65,536 vertices |
| Local transform | About 88 bytes, including a cached matrix | **40 bytes** |
| World transform | Inside the above | **48 bytes** |
| Per-object GPU record | A 64-byte matrix alone | **64 bytes**, including material and object ID |
| Sort key | None | **8 bytes** |

### Sprite instance: 40 bytes

| Offset | Field | Format | Bytes |
|---|---|---|---|
| 0 | Centre position | 3 floats | 12 |
| 12 | Width direction (x, y, z) and height direction (x) | 4 half floats | 8 |
| 20 | Height direction (y, z) | 2 half floats | 4 |
| 24 | Texture rectangle | 4 × 16-bit, 0 to 1 | 8 |
| 32 | Colour | 4 × 8-bit | 4 |
| 36 | Texture number | 16-bit integer | 2 |
| 38 | Flags, spare | 16-bit integer | 2 |

A half float is a 16-bit decimal number.

**The research notes disagree here, and I chose 40 bytes.** They recommend 32 bytes with one rotation angle, and that is the version that was timed. It cannot hold a sprite that tilts in 3D or gets skewed by a stretched parent. Phases 1 and 2 allow both. The 40-byte version can hold them and needs no angle maths. A whole sprite then costs what one corner costs today. Its speed has not been measured. If sprites will never tilt or skew, use the 32-byte one.

At 100,000 sprites this is 4 MB per frame instead of 16 MB. Test very large sprites, because half floats lose precision with size. A 20-unit-wide sprite is stored in steps of 1/64 of a unit.

### Mesh vertex: 16 bytes, in two streams

| Stream | Field | Format | Bytes |
|---|---|---|---|
| A | Position, plus one spare value | 4 × 16-bit, −1 to 1 | 8 |
| B | Normal (which way the surface faces) | 10-10-10-2 bits, −1 to 1 | 4 |
| B | Texture coordinate | 2 × 16-bit, 0 to 1 | 4 |
| B, optional | Tangent, a second direction that normal maps need | 10-10-10-2 bits | +4 |
| B, optional | Painted colour | 4 × 8-bit | +4 |

Keeping positions apart lets shadow passes read only 8 bytes per vertex. In the own test it made depth-only drawing a few percent faster on Intel and changed nothing on the RTX 4050. Godot 4 uses the same split ([Godot](https://github.com/godotengine/godot/pull/81138)).

**The notes offer two ways to pack normals, and I chose 10-10-10-2.** The hardware decodes it for free. The alternative needs shader maths, which cost about 0.5 ms per million vertices on the Intel chip, in a noisy test. The signed 10-10-10-2 format works on both dev GPUs, but Vulkan does not require it. Check for it, and fall back to 4 × 8-bit.

Each mesh stores its centre and **one** scale for all three axes. Fold them into the world matrix. A single scale leaves normals pointing the right way, which three separate scales would not. On a 10-metre object, positions are then accurate to about 0.15 mm.

### Transforms: 40 bytes local, 48 bytes world

The local transform is position (12), a quaternion (a rotation stored as 4 numbers, 16) and scale (12). It is the only thing gameplay edits and scenes save.

The world transform is a matrix of 3 rows by 4 columns of floats. A full 4×4 matrix has a last row that never changes, so leave it out. Do not rebuild position, rotation and scale from the world matrix. A turned child under an unevenly stretched parent becomes skewed, and those three values cannot describe a skew.

### Per-object record: 64 bytes

| Field | Bytes |
|---|---|
| World matrix, 3×4 | 48 |
| Material number | 4 |
| Object ID, also used for click selection | 4 |
| Spare (LOD, flags) | 8 |

In Phase 4, send this record as push constants, a small block of data that travels with each draw. The engine allows 128 bytes. In Phase 8 the same 64 bytes become the instance record. Ten thousand objects need 0.64 MB per frame. Send all of them and do not track changes yet.

### Sort key: 64 bits

| Draws | Order of fields, most important first |
|---|---|
| Solid | Pass 4 bits, pipeline 12, material 16, mesh 16, rough distance 16 (near first) |
| See-through | Pass 4 bits, distance 32 (far first), pipeline 12, material 16 |

**The notes give 4/12/16/16/16 and 4/10/16/18/16. I chose the first.** Its fields line up with whole hexadecimal digits, so a key is easy to read in a debugger. Putting the mesh before distance places identical meshes side by side, which is exactly what instancing needs.

For 1,000 draws `std::sort` takes about 0.01 ms, so nothing smarter is needed yet. Keep the current submission order for 2D sprites.

## Draw less before drawing faster

**Smaller vertices alone will not raise the frame rate on these GPUs.** In the own test the RTX 4050 took 0.65 ms for the same mesh at 48, 32 and 16 bytes per vertex. Packing saves memory and CPU copying. GPU time falls when you draw fewer triangles and fewer pixels.

**Budgets.** The RTX 4050 drew about 3.1 billion triangles per second in that test, or about 12 million in 4 ms. The Intel chip managed very roughly 1.3 to 2.7 million in the same time. Both come from one simple OpenGL test, so treat them as upper limits.

**Triangle size matters as much as count.** GPUs shade pixels in 2×2 blocks, so tiny triangles waste work. On an RTX 3070 at 1080p, forward shading rose from 1.61 ms with large triangles to 9.27 ms with 1-pixel ones ([Filmic Worlds](https://filmicworlds.com/blog/visibility-buffer-rendering-with-material-graphs/)). Choose LODs so that triangles cover about 10 pixels or more.

**Instanced sprites were once a bad idea.** In 2014 instancing 4-corner sprites was 3.5 times slower than the best method on an AMD R9 290X, and 6.9 times slower on a GTX Titan ([AMD, GDC 2014](https://www.slideshare.net/slideshow/vertex-shader-tricks-bill-bilodeau/33085509)). Unity still advises against instancing meshes under 256 vertices, without giving numbers ([Unity](https://docs.unity3d.com/Manual/gpu-instancing-troubleshoot.html)). The test on Pillar's two GPUs disagrees for sprites. The CPU saving is tens of milliseconds per million sprites, and the GPU loss is under 0.1 ms. Test a recent AMD card before promising anything there.

**Send per-object data as instanced vertex attributes, not raw GPU addresses.** Some notes prefer addresses, but those exist only in Vulkan and would break the one-shader-source rule. Attributes were also the fastest or near-fastest option on Intel. They avoid a trap too: the two APIs count instances differently in shaders.

## Problems already in the engine

File names were checked against the code on 22 December 2026. Vulkan and OpenGL files are under `Pillar/src/Platform/`, the rest under `Pillar/src/Pillar/`.

| Problem | Where | Why it matters | Fix | When |
|---|---|---|---|---|
| **Two GPUs.** OpenGL uses Intel, Vulkan uses NVIDIA. | No request exists anywhere | Comparing the backends compares two GPUs. | Export `NvOptimusEnablement = 1` ([NVIDIA](https://docs.nvidia.com/gameworks/content/technologies/desktop/optimus.htm)) and `AmdPowerXpressRequestHighPerformance = 1` from the program itself. `EntryPoint.h` compiles into it, so it is a good place. | Phase 0 |
| **AMD cards rejected.** Any GPU without the `D24S8` depth format is skipped. | `VulkanDevice.cpp` line 91. The format is also hard-coded in `VulkanResources.cpp`, `VulkanSwapchain.cpp`, `VulkanImGuiRenderer.cpp` | Of 387 AMD entries for Windows, 2 support it, and neither uses AMD's own driver ([database](https://vulkan.gpuinfo.org/listoptimaltilingformats.php?platform=windows)). Not tested on an AMD PC. | Ask the driver what it supports. Use `D32_SFLOAT` for 3D. Where 2D lighting needs a stencil (a per-pixel mask), choose between `D32_SFLOAT_S8_UINT` and `D24S8`. | Phase 0 |
| **No pipeline cache.** | `VulkanPipeline.cpp` line 336 | Every start compiles every pipeline again. | One cache, saved to disk. | Phase 4 |
| Shaders compiled at every start | `VulkanPipeline.cpp` line 38 | Slower starts, and the compiler must ship with the game. | Compile in the build. Keep live compiling for the editor. | Phase 4 |
| New descriptor set for every bind | `VulkanCommandList.cpp` `ApplyDescriptors` | Cost grows with each material change. | Reuse sets with the same contents. | Phase 4 |
| Barriers wait for everything | `VulkanResources.cpp` `Transition`, `VulkanDevice.cpp` line 348 | Blocks work that could overlap. Khronos lists this pairing as one to avoid ([Khronos](https://docs.vulkan.org/samples/latest/samples/performance/pipeline_barriers/README.html)). | Wait only for the stages involved. Group barriers into one call. | Phases 4 and 8 |
| Depth always stored, and cleared images keep their old contents | `VulkanCommandList.cpp` `BeginPass` | Wasted memory traffic. | Discard what is not read later ([NVIDIA](https://developer.nvidia.com/blog/vulkan-dos-donts)). | Phase 4 |
| Per-draw data overwrites one small buffer | `OpenGLCommandList.cpp` `ApplyPushConstants` | The driver must protect every overwrite. | One large buffer, written in turn. | Phase 8 |
| OpenGL state is read back around every command list | `OpenGLCommandList.cpp` `CaptureState` | More than 20 questions to the driver each time. | Remember the state in the engine. | Phase 8 |
| Textures have one size and one format | `OpenGLTexture.cpp` line 11, and the Vulkan equivalent | Shimmer and high memory use in 3D. | Mipmaps, then compressed formats. | Phases 4 and 6 |
| Images decoded on the main thread | `Renderer/Texture.cpp` line 40 | Freezes while loading. | Cook, then load in the background. | Phases 3 and 7 |
| Finding an entity by ID checks every entity | `ECS/Scene.cpp` line 114 | Used for parenting, it took 3.2–3.9 ms at only 2,100 objects (own test). | A lookup table from ID to entity. | Phase 2 |
| "VSync off" differs per GPU | `VulkanSwapchain.cpp` line 95 | It prefers `MAILBOX`, which Intel lacks. That can hide the real frame cost. | Use `IMMEDIATE` when measuring. | Phase 7 |

Much is already right: grouped uploads, two overlapping frames, a proper memory allocator, and dynamic data that should already go straight to video memory.

Half of the reversed-depth work is done too. `OpenGLGraphicsDevice.cpp` already sets the 0-to-1 depth range. On OpenGL, draw 3D to an off-screen image, because the window's own depth buffer is normally not 32-bit float. Reversing a 24-bit buffer is not enough. Swapped pairs vanished, but tied pairs **rose from 45% to 76%** in the same simulation ([NVIDIA](https://developer.nvidia.com/blog/visualizing-depth-precision/)).

## What the 2024–2026 research means for Pillar

**The pattern is consistent.** Techniques built for billions of triangles or path tracing (full ray-traced lighting) carry a fixed cost that small scenes never earn back.

### Useful now

**meshoptimizer 1.3** (25 September 2026, MIT licence) covers triangle ordering, LODs and mesh compression ([releases](https://github.com/zeux/meshoptimizer/releases)). It is the best single library to add.

**Slug text** became free to use on 17 March 2026, when its patent was given to the public ([Terathon](https://terathon.com/blog/decade-slug.html)). The shaders are MIT or Apache 2.0 ([repository](https://github.com/EricLengyel/Slug)).

**Materials by number** is where the newer graphics APIs are heading. Khronos presents descriptor heaps as the replacement for descriptor sets ([Khronos](https://www.khronos.org/blog/simplifying-vulkan-one-subsystem-at-a-time)). The common version is a target for early 2027, not a promise ([Khronos slides](https://www.khronos.org/assets/uploads/developers/presentations/Khronos_Fast_Forward_SIGGRAPH_Asia_Kuala_Lumpur_Dec26.pdf)). Descriptor sets still work, so row 5 is the safe bridge.

### Worth an experiment later

**2D radiance cascades** give full bounced light in 2D at a cost that does not depend on the scene. They took 1.85 ms at 512×512 and 7.67 ms at 1024×1024 on an RTX 3080 Laptop ([paper](https://arxiv.org/abs/2505.02041)). This is the most relevant new idea for Pillar's 2D side. Only low resolutions look realistic on the RTX 4050, and the Intel chip would keep the current lights.

**Tile-based random lights** from the studio HypeHype need no ray tracing. At the fastest setting, lighting with 50 lights cost 0.58 ms on an RTX 4070 Laptop near 4K ([slides](https://www.advances.realtimerendering.com/s2025/content/s2025_stb_lighting_v1.1_notes.pdf)). They need extra images and a blend over several frames, neither of which Pillar has.

**Transparency without sorting** (AVBOIT, Activision) took a PS4 smoke scene from 4.5 to 5.03 ms, while an older method took 6.16 ([slides](https://advances.realtimerendering.com/s2025/content/AVBOIT_SIG2025_MDROBOT-final.pdf)). Ordinary sorting stays cheaper for now.

### Hype to be careful with

**Nanite-style geometry.** On a Radeon 680M integrated chip, Nanite carried a fixed cost of about 1 ms. Instanced LODs beat it in 38 of 40 cases, but **only** with an aggressive, hand-tuned set of LODs. With ordinary LODs they won 9 of 40 ([test](https://windystrife.github.io/nanite-lod-bench/)). It was one tester and one model, and visible popping was not judged. The lesson is that good LODs matter, not that Nanite is bad.

**Neural textures.** Reading them directly added 0.70–0.85 ms at 1080p on an RTX 4060 Laptop ([Tom's Hardware](https://www.tomshardware.com/pc-components/gpus/benchmarking-nvidias-rtx-neural-texture-compression-tech-that-can-reduce-vram-usage-by-over-80-percent)). Pillar still uses uncompressed textures, so ordinary BC formats give the first 4 to 8 times saving with no shader cost.

**Software rasterisation** (drawing triangles with general GPU code) wins in very dense scenes. On the small Sponza scene it took 0.580 ms against 0.068 for normal drawing ([paper](https://arxiv.org/html/2604.21749v1)).

**ReSTIR.** Bevy 0.20 switched it off by default in its ray-traced renderer. A newer denoiser (a noise-removing filter) is now good enough that ReSTIR often costs a lot without a clear quality gain ([Bevy](https://bevy.org/news/bevy-0-20/)).

**AI upscaling.** AMD's machine-learning FSR now supports Vulkan, but only on Radeon RX 6000 or newer and some recent Ryzen chips. Other GPUs get the older FSR 3.1 ([AMD](https://gpuopen.com/learn/amd-fsr-sdk-2-4-rx-6000-ryzen-apus/)). AMD promises nothing for NVIDIA or Intel.

**The hardware rule.** The UHD 770 has no mesh shaders, ray tracing or descriptor heaps. Any feature that needs them must be an optional, Vulkan-only extra.

## How to measure

**Nothing has been timed in this engine, and most published figures come from other hardware.** None of the outside tests behind this report's main claims used an RTX 4050 Laptop or a UHD 770. Pillar's own numbers will be worth more than any figure in this report.

**Set up fair conditions.**
- Make both backends use the same GPU, and write its name in every result.
- Use a Release build with Vulkan validation off, VSync (waiting for the screen's refresh) off, a fixed window size and the laptop plugged in.
- Check first that the engine may use all 12 logical processors, because many programs on this laptop were limited to 3.
- Try to hold the NVIDIA clock steady with `nvidia-smi --lock-gpu-clocks`, and reset it afterwards ([NVIDIA](https://developer.nvidia.com/blog/advanced-api-performance-setstablepowerstate)). It is not known whether this laptop allows it. An idle GPU can make a 2 ms scene read as 4 to 6 ms ([Ropert](https://mropert.github.io/2026/01/29/benchmarking_vulkan)).

**Use a few tools.** [Tracy](https://github.com/wolfpld/tracy/releases) shows CPU and GPU work on one timeline. [RenderDoc](https://github.com/baldurk/renderdoc/releases) shows what a frame draws. [PresentMon](https://github.com/GameTechDev/PresentMon/releases) measures frame times from outside. Also keep a small built-in timer: a GPU timestamp at the start and end of each pass, read two frames later.

**Use scenes that separate causes.**

| Scene | What it tests |
|---|---|
| 10,000 and 100,000 sprites | Sprite building and upload |
| 10,000 cubes, 1 material | Raw draw cost and instancing |
| 10,000 cubes, 500 materials | Sorting and binding |
| 10,000 objects in 3-level trees, with 0%, 10% and 100% moving | Transforms |
| Amazon Bistro exterior, 2.83 million triangles ([NVIDIA](https://developer.nvidia.com/orca/amazon-lumberyard-bistro)) | A real scene, once import works |

**Report honestly.** Use milliseconds, not frames per second. Give the median and the 99th percentile, the time that 99% of frames beat. Run old and new alternately, at least five times each. In the own tests, identical runs differed by up to about 25%, so ignore smaller differences than your own spread.

**Find the limit first.** Halve the resolution. If the frame time barely moves, pixels are not the problem.

**In automatic builds, check counts instead of time.** Draws, triangles, uploaded bytes and descriptor sets are exact and never flaky.

## Exact changes to `docs/3D_ROADMAP.md`

These are recommendations only. The roadmap has not been edited.

**Rules for every phase**
- Add: "Every timing states the GPU, driver and build type. Backends are compared only on the same GPU."
- Add: "Up to Phase 8, every feature works on both backends and on the Intel chip. Later features that need mesh shaders, ray tracing or descriptor heaps are optional and Vulkan-only."

**New Phase 0: Foundations** (before Phase 1)
- [ ] Request the high-performance GPU for OpenGL, log the GPU name on both backends, and allow a run to target either GPU.
- [ ] Add `D32_SFLOAT` and `D32_SFLOAT_S8_UINT` to `RenderFormat`. Choose by asking the driver. Stop rejecting GPUs that lack `D24S8`.
- [ ] Switch to reversed depth: clear to 0, compare with "greater", use a far plane at infinity.
- [ ] Add a CPU timer, GPU timestamps per pass, and counters for draws, triangles, uploaded bytes and descriptor sets.
- **Done when:** all current pixel tests pass, both backends log the same GPU, and Vulkan starts when `D24S8` is reported as missing.

**Phase 1: 3D transform**
- Change the first task to: "`TransformComponent` holds only a `vec3` position, a quaternion and a `vec3` scale (40 bytes). Remove the cached matrix and dirty flag."
- [ ] Add a `WorldTransformComponent`: a 3×4 matrix (48 bytes), written by one system and never saved.

**Phase 2: Parents and children**
- [ ] Add an ID-to-entity table to `Scene`, and use it in `FindEntityByUUID`.
- [ ] Keep the parent ID for saving only. On load, turn it into direct entity links plus a level number (how many parents are above).
- [ ] Update all world transforms once per frame, parents first, in one pass sorted by level. Recompute everything. Do not add change tracking yet.
- [ ] Re-sort after any add, delete or re-parent. EnTT visits the newest component first, and deleting can break the order ([EnTT source](https://github.com/skypjack/entt/blob/v3.13.2/src/entt/entity/sparse_set.hpp)). The loop must be led by the sorted component.
- [ ] Combine transforms as matrices, so skewed children stay correct.
- [ ] Add `ComputeWorldTransform(entity)` for code that needs an exact value mid-frame.

**Phase 3: Asset registry**
- [ ] Components store asset IDs or small handles, not `shared_ptr`.
- [ ] Add a cooked-file cache, keyed by asset ID plus a hash (a short fingerprint) of the source and its settings.
- [ ] Store import settings in `.meta`: colour or data, pixel art or smooth, compression on or off. Pixel art defaults to uncompressed.

**Phase 4: Meshes, materials, cameras and mesh rendering**
- [ ] Add packed attribute types to the shared API: 8-bit, 16-bit, half float and 10-10-10-2.
- [ ] Move here from Phase 8, API only: per-instance data, and an instance count on `DrawIndexed`.
- [ ] Switch the sprite colour to 4 bytes as the first use of packed types. Allow pixel tests a difference of 1 level in 255.
- [ ] Change the `Mesh` task to: "16-byte vertices in two streams, 16-bit indices where they fit, a bounding box and sphere, and room for several LODs."
- [ ] Change the sorting task to: "Sorts draws by one 64-bit key: pass 4, pipeline 12, material 16, mesh 16, distance 16. See-through draws sort far to near."
- [ ] Materials are referred to by number. Each object has one 64-byte record.
- [ ] Use separate pipelines for solid, cut-out and see-through. Solid shaders never use `discard`, the command that skips a pixel, because its mere presence weakens early depth rejection ([MJP](https://therealmjp.github.io/posts/to-earlyz-or-not-to-earlyz/)).
- [ ] Move here from Phase 8: mipmaps and the Vulkan pipeline cache. Add anisotropic filtering, which keeps floors sharp at shallow angles.
- [ ] Reuse descriptor sets with the same contents. Compile Vulkan shaders during the build.
- [ ] Passes state what they discard. On Vulkan, stop storing unused depth, stop keeping old contents before a clear, and narrow the wait after fetching the next window image.

**Phase 5: 3D editor**
- [ ] Click selection uses the object ID already in the 64-byte record. Read it back two frames later so nothing stalls.
- [ ] Show CPU and GPU milliseconds and the draw count in the viewport.

**Phase 6: glTF import**
- [ ] Add meshoptimizer 1.3, pinned, and list it in `THIRD_PARTY_NOTICES.md`. Run it in this order: index, vertex cache, vertex fetch, pack to 16 bytes.
- [ ] Generate LODs on import, with each one's error stored.
- [ ] Cook textures: make mipmaps first, then BC7 for colour, BC5 for normal maps, BC4 for single channels.
- [ ] Read `KHR_mesh_quantization` files. Leave mesh compression for later. If it is added, start with `EXT_meshopt_compression`, because the newer `KHR` version is still a release candidate ([Khronos](https://github.com/KhronosGroup/glTF/blob/main/extensions/2.0/Khronos/KHR_meshopt_compression/README.md)).

**Phase 7: Measure and widen test coverage**
- [ ] Add a `--benchmark` mode: load a scene, follow a fixed camera path, write a CSV, exit.
- [ ] Use the scenes in this report. Record the median, 99th percentile, CPU time and GPU time on both GPUs.
- [ ] Check counts, not times, in CI (the automatic builds).
- [ ] Test on one recent AMD card before claiming support.

**Phase 8: Instancing and other tuning**
- Replace the task list with this order, each step kept only if it shows a measured gain:
  1. Skip off-screen objects on the CPU.
  2. Instance sprites (40-byte record) and repeated meshes (64-byte record).
  3. Choose LODs by size on screen.
  4. OpenGL: one permanently mapped buffer with fences, and state remembered in the engine. Vulkan: grouped, narrower barriers.
  5. Lower-resolution 3D with full-size 2D, and the 4-byte HDR format.

**Not planned yet**
- Add, in this order: tiled light lists filled on the CPU, 3 to 4 sun shadow cascades with static parts reused, 4x MSAA with a sharp pixel-art shader ([method](https://jorenjoestar.github.io/post/pixel_art_filtering)), and multi-draw indirect. For that last one, switch on `multiDrawIndirect`, `drawIndirectFirstInstance` and `shaderDrawParameters` in Vulkan. Both dev GPUs have them. Slug text can be added at any time.
- Add: "If bloom is built, use a chain of half-size images." `BloomEffect` is only a stub today. On a 2015 phone chip that approach took 2.8 ms against 23.5 for a chain of ordinary 5×5 blurs ([Arm](https://community.arm.com/cfs-file/__key/communityserver-blogs-components-weblogfiles/00-00-00-20-66/siggraph2015_2D00_mmg_2D00_marius_2D00_notes.pdf)).
- Add a "Skip for now" list: everything marked Skip in Group C.

**Decision log: rows to add**

| Decision | Reason |
|---|---|
| Reversed 32-bit float depth on both backends | Precision, AMD support, cheaper to change before 3D exists |
| Colours are 4 bytes (`RGBA8`), not 4 bits | 4 times smaller with no visible loss; 4-bit channels show steps and no GPU here reads them |
| 40-byte sprite, 16-byte vertex, 48-byte world matrix, 64-byte object record | Saves memory and CPU copying, and allows instancing without a rewrite |
| Sort key 4/12/16/16/16 | Groups identical meshes; easy to debug |
| Forward rendering | Suits large triangles, sprites, transparency and MSAA |
| Instance API moves to Phase 4; mipmaps and pipeline cache move to Phase 4 | Shaders, pipelines and texture files depend on them |
| Pixel-art sprites stay uncompressed | Compression harms them and would save about 1 MiB |
