# Geometry data packing: vertex, index, colour, instance and transform data, plus mesh optimisation

Written 22 December 2026. How to read these notes:

- **[Web]** claims carry a link and a date. "Fetched" means the page or PDF text was read directly. "Excerpt only" means only a search excerpt was seen.
- **[Measured here]** marks a first-hand micro-benchmark run on the development machine on 22 December 2026 (RTX 4050 Laptop, driver 617.71; Intel UHD 770, driver 32.0.101.7088). It is not a web source. Method and limits are in the section "First-hand benchmark".
- **[Arithmetic]** marks numbers worked out from format definitions.
- Nothing was tested on AMD hardware, and nothing was tested through Vulkan.

## First-hand benchmark: what do these choices cost on the engine's own two GPUs?

### Takeaway
On both GPUs, instanced quads are no longer the disaster they were in 2014, and shrinking a well-ordered mesh's vertices from 48 to 16 bytes barely changed GPU time. The big, repeatable wins were CPU build and upload time for sprites (about 3.6 to 3.9 times less in total) and triangle/vertex ordering (up to about 4 times, worst case).

### Cited Findings

Method [Measured here]: OpenGL 4.5 core, hidden window, 1024x1024 RGBA8 target plus D32F depth, static buffers created with immutable storage, GPU timestamp queries with `glFinish` around each draw, modes interleaved over 15 to 25 rounds, 3 samples kept per round, median reported. Every mode in a group lit the same pixel count to within a few pixels. The source was a throwaway file in the session scratch folder (`geometry_packing_bench\quadmesh_gl.cpp`) and is not in the repository.

**Quads, about 1 pixel each, GPU milliseconds (run 1 / run 2)** [Measured here]

| Path | Bytes per quad | RTX 4050, 1M quads | UHD 770, 300k quads |
|---|---|---|---|
| A. CPU-expanded, 4 x 40 B, indexed (the engine's current layout) | 160 | 1.217 / 1.204 | 3.586 / 3.622 |
| B. CPU-expanded, 4 x 24 B, indexed | 96 | 1.026 / 1.029 | 3.586 / 3.623 |
| C. Instanced attributes, `DrawElementsInstanced(6)` | 32 | 1.269 / 1.285 | 3.600 / 3.603 |
| D. Instanced attributes, 4-vertex strip | 32 | 1.270 / 1.287 | 3.589 / 3.613 |
| E. Instanced attributes, 3x4 matrix + 2 vec4 (Bevy-like) | 80 | 1.203 / 1.222 | 3.871 / 3.886 |
| F. Storage-buffer pull by instance ID, instanced | 32 | 1.138 / 1.155 | 3.977 / 4.026 |
| G. Storage-buffer pull by vertex ID, one indexed draw | 32 | **0.866 / 0.883** | 4.428 / 4.444 |
| H. Storage-buffer pull, non-indexed, 6 vertices | 32 | 1.304 / 1.304 | 5.971 / 6.079 |

- With 16-pixel quads the eight paths were within about 1% of each other on the RTX 4050 (200k quads, 1.185 to 1.199 ms) and within about 3% on the UHD 770 (50k quads, 3.944 to 4.058 ms). [Measured here]
- CPU cost, single thread, RTX 4050 path, 1M sprites: 160 B layout took 60.2 ms to build and 28.9 ms to upload; 32 B layout took 16.8 ms and 6.1 ms (second run 67.2 + 33.8 against 19.9 + 7.2). UHD 770 path, 300k sprites: 16.0 + 3.8 ms against 4.6 + 0.7 ms (second run 15.6 + 3.4 against 4.6 + 0.7). Build plus upload fell by 3.6 to 3.9 times in all four runs. Upload includes a `glFinish`. [Measured here]

**Indexed grid mesh, 1.05M vertices, 2.09M triangles, colour and depth** [Measured here]

| Vertex layout | RTX 4050 median | UHD 770, 10th percentile (2 clean runs) |
|---|---|---|
| 48 B floats (position, normal, UV, tangent) | 0.655 ms | 3.84 / 4.00 ms |
| 32 B floats (position, normal, UV) | 0.655 ms | 3.12 / 3.11 ms |
| 16 B: snorm16x4, octahedral 16+16 decoded in shader, unorm16x2 | 0.650 ms | 3.65 / 3.65 ms |
| 16 B as above, pulled from a storage buffer | 0.643 ms | 3.94 / 3.66 ms |
| 16 B: snorm16x4, **10-10-10-2 normal decoded by hardware**, unorm16x2 | 0.654 ms | **3.08 / 3.19 ms** |

- The UHD 770 mesh timings were noisy: medians were 4.7 to 6.2 ms and the 90th percentile about twice the 10th. The 10th percentile is shown because it repeated well. Treat this column as indicative. [Measured here]
- On the RTX 4050 the draw ran at about 3.1 billion triangles per second whatever the vertex size, so it was limited by primitive rate, not by vertex fetch. [Measured here; the cause is inferred]

**Ordering, same mesh, median ms (run 1 / run 2)** [Measured here]

| Case | RTX 4050 | UHD 770 |
|---|---|---|
| Cache-friendly triangles, vertices in first-use order, 32 B | 0.721 / 0.683 | 3.11 / 3.11 |
| Same triangles, vertices shuffled, 32 B | 1.188 / 1.122 | 5.25 / 4.45 |
| Same, 16 B | 1.169 / 1.117 | 5.69 / 4.23 |
| Triangles shuffled, 32 B | 2.730 / 2.732 | 13.39 / 13.63 |
| Triangles shuffled, 16 B | 1.416 / 1.444 | 11.54 / 11.51 |

**Depth-only pass, median ms** [Measured here]

| Position source | RTX 4050 | UHD 770 (run 1 / run 2) |
|---|---|---|
| Inside a 48 B interleaved vertex | 0.593 | 2.518 / 2.485 |
| Inside a 32 B interleaved vertex | 0.592 | 2.454 / 2.446 |
| Separate 12 B float stream | 0.596 | 2.405 / 2.432 |
| Separate 8 B snorm16 stream | 0.591 | 2.404 / 2.391 |

### Inferences
- For sprites, GPU time per million quads is about 1 ms on the RTX 4050, while building and uploading them is tens of milliseconds. The reason to shrink the sprite record is the CPU and bus cost, not GPU time.
- Smaller vertices help the RTX 4050 only when vertex reuse is poor (triangles shuffled: 2.73 to 1.42 ms). Good ordering removes most of that benefit. Fix ordering first, then size.
- Shuffled ordering is a worst case. Exported meshes are usually somewhere in between, so do not quote "4x" as an expected gain.
- Octahedral decode cost about 0.5 ms per million vertices on the UHD 770 at the 10th percentile. A hardware-decoded 10-10-10-2 normal has the same 4-byte size and avoided it.

### Gaps
- Static buffers only. Dynamic data read across PCIe from system memory might make vertex size matter much more; not tested.
- No Vulkan, no AMD, no real scenes, no memory-bound GPU state (for example heavy texturing in parallel). Other processes were running, and clocks were not locked.

## Colour packing: 128-bit float, 32-bit RGBA8, 4-bit formats, 10-bit, half float, sRGB

### Takeaway
Going from 16-byte float colour to 4-byte RGBA8 is a safe 4x saving for ordinary tints. "4 bits" per channel for vertex or instance colour is not sensible: neither GPU accepts it as a vertex format and it only saves 2 bytes. "4 bits per pixel" is a real and useful thing, but for textures (BC1), not for vertex colour.

### Cited Findings

Sizes [Arithmetic unless linked]:

| Format | Bytes | What it can hold | Vertex-buffer support |
|---|---|---|---|
| RGBA32F (today) | 16 | Any float | Always |
| RGBA16F | 8 | HDR, about 3 significant decimal digits | Mandatory in Vulkan |
| RGBA8 unorm | 4 | 256 levels per channel, 0 to 1 only | Mandatory in Vulkan |
| RGB10A2 unorm | 4 | 1024 levels for RGB, only 4 alpha levels | Mandatory in Vulkan |
| R11G11B10F | 4 | HDR, no alpha, no negatives | Optional: RTX 4050 yes, UHD 770 **no** |
| RGBA8 sRGB | 4 | sRGB-coded, hardware decode | Optional: **neither** GPU |
| RGB9E5 | 4 | HDR, no alpha | **Neither** GPU |
| RGBA4 (4-4-4-4) | 2 | 16 levels per channel | **Neither** GPU (texture only) |

- The mandatory column comes from the required-format tables of the Vulkan specification source (fetched 22 December 2026) — [Vulkan formats chapter](https://github.com/KhronosGroup/Vulkan-Docs/blob/main/chapters/formats.adoc). The per-GPU column comes from `vulkaninfo` on this machine. [Measured here]
- OpenGL `glVertexAttribFormat` accepts half float, the signed and unsigned 2-10-10-10 packed types and 10F-11F-11F (fetched) — [Khronos OpenGL reference](https://registry.khronos.org/OpenGL-Refpages/gl4/html/glVertexAttribFormat.xhtml)
- BC1 stores a 4x4 pixel block in 8 bytes, with 5:6:5 colour endpoints and 0 or 1 bit of alpha; BC7 uses 4 to 7 bits per channel with 0 to 8 bits of alpha (fetched) — [Microsoft block compression documentation](https://learn.microsoft.com/en-us/windows/win32/direct3d11/texture-block-compression-in-direct3d-11)
- Storing linear colour in 8 bits per channel destroys dark colours; F16 or F32 storage avoids that at higher cost (2018, fetched) — [Demofox](https://blog.demofox.org/2018/03/10/dont-convert-srgb-u8-to-linear-u8/)
- Blender hit this with vertex colours: its Cycles fix says byte colours must be encoded in sRGB and converted to linear on lookup to avoid precision loss (excerpt only) — [Blender commit](https://developer.blender.org/rBec6a9322e8723b906089f02ff76b04a7bb7d136f)
- glTF defines `COLOR_0` as a linear multiplier on base colour, clamped to 0 to 1 (fetched) — [glTF 2.0 specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html)
- Bevy still stores sprite colour as four 32-bit floats (16 bytes) in its sprite instance record (main branch, fetched December 2026) — [Bevy sprite renderer](https://github.com/bevyengine/bevy/blob/main/crates/bevy_sprite_render/src/render/mod.rs)

### Inferences
- [Arithmetic] BC1 is 4 bits per pixel, 8 times smaller than the engine's RGBA8 textures. BC7 is 8 bits per pixel, 4 times smaller. That is where "4 bits" pays off. Both GPUs report BC texture support (engine context file).
- [Arithmetic] RGBA4 steps are 17/255, so fades and tints show clear stepping. It saves 2 bytes against RGBA8, and alignment to 4 bytes usually eats that. It would also need manual unpacking from an integer attribute. RGBA4 textures make sense only for deliberately low-colour art or very old hardware; BC1 is the same 4 bits per pixel or better value for opaque images, but blurs hard pixel-art edges.
- [Arithmetic] The smallest non-zero step in linear 8-bit (1/255) lands at about code 13 of 255 in sRGB, so the darkest dozen sRGB shades vanish. Best 4-byte option: store tints sRGB-encoded in RGBA8 and convert RGB (not alpha) to linear in the vertex shader. Vertex-shader conversion means interpolation happens in linear space, which is what you want.
- RGBA8 cannot hold tints above 1.0. If sprite colour is used to drive HDR bloom, either use RGBA16F (8 bytes) or keep RGBA8 plus a separate intensity value.
- For flat per-sprite tints, 256 levels are enough; banding comes from gradients, so 8-bit risk is mostly in smooth vertex-painted meshes and render targets, not sprite tints.

### Gaps
- No controlled visual study comparing 8, 10 and 16-bit vertex colour was found.

## Position, normal, tangent and UV quantisation, and what engines ship

### Takeaway
A 16-byte static vertex (position, normal or tangent frame, UV) is the well-supported target, against 32 bytes for the current cube vertex and 48 bytes for a full float vertex with tangents. Godot 4, Nanite, DOOM Eternal and (opt-in) Bevy all ship a version of this.

### Cited Findings

**Overall sizes**
- The ratified glTF extension `KHR_mesh_quantization` gives a worked example: position 12 + UV 8 + normal 12 + tangent 16 = 48 bytes becomes 20 bytes with 16-bit position and UV and 8-bit normal and tangent, "often negligible quality impact" (fetched) — [KHR_mesh_quantization](https://github.com/KhronosGroup/glTF/blob/main/extensions/2.0/Khronos/KHR_mesh_quantization/README.md)
- The same document warns that per-mesh ranges can quantise a shared vertex differently and open visible gaps; a shared scene range avoids the gaps but raises error (fetched) — same source.
- Android guidance, static scene of about 19 million vertices on a Pixel 4: 48 to 16 bytes per vertex cut binning-pass vertex read bandwidth from 27 to 9 GB/s and vertex fetch stalls from 50% to 0%. This is a tile-based mobile GPU from 2019 (page last updated 2026, fetched) — [Android vertex data management](https://developer.android.com/games/optimize/vertex-data-management)

**Positions**
- meshoptimizer's guidance: the two most common position formats are half floats and 16-bit normalised integers relative to the mesh bounds (v1.3, fetched December 2026) — [meshoptimizer README](https://github.com/zeux/meshoptimizer)
- Android guidance: half-float precision falls off away from the origin, so centre and scale to [-1, 1]; 16-bit snorm gives the same size without the uneven precision (fetched) — [Android](https://developer.android.com/games/optimize/vertex-data-management)
- Nanite quantises to an object-space grid with a power-of-two step, stores per-cluster offsets using the minimum bits per axis, and relies on matching step sizes to avoid cracks between modular pieces (2021, fetched) — [Nanite, SIGGRAPH 2021](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf)

**Normals: measured angular error in degrees** — [Cigolle et al., JCGT 2014](https://jcgt.org/published/0003/02/01/paper.pdf) (fetched)

| Encoding | Bits | Mean | Max |
|---|---|---|---|
| snorm8 x 3 | 24 | 0.170 | 0.386 |
| Octahedral 8+8 | 16 | 0.337 | 0.944 |
| Octahedral 8+8, precise rounding | 16 | 0.315 | 0.636 |
| Octahedral 10+10 | 20 | 0.084 | 0.235 |
| Octahedral 12+12 | 24 | 0.021 | 0.059 |
| Octahedral 16+16 | 32 | 0.0013 | 0.0037 |

- One practitioner found the error easy to see at 16 bits, harder at 18 and not noticeable at 20 (excerpt only) — [Liam Tyler](https://liamtyler.github.io/posts/octahedral_analysis)

**Full tangent frames (normal + tangent + handedness): degrees of error on a typical mesh** — [Kapoulkine, "Quantizing tangent frames", 30 April 2026](https://zeux.io/2026/04/30/quantizing-tangent-frames/) (fetched)

| Encoding | Bits | Normal avg / max | Tangent avg / max |
|---|---|---|---|
| Two 10-bit-per-axis vectors (baseline, 8 bytes) | 60 | 0.031 / 0.095 | 0.033 / 0.091 |
| Two octahedral 8+8 vectors | 32 | 0.285 / 0.911 | 0.288 / 0.912 |
| Quaternion, 8 bits x 4 | 32 | 0.321 / 0.874 | 0.330 / 0.902 |
| Quaternion, smallest three, 10 bits x 3 + 2 | 32 | 0.063 / 0.205 | 0.064 / 0.199 |
| Octahedral 11+11 + diamond angle 9 | 31 | 0.027 / 0.114 | 0.169 / 0.449 |
| Octahedral 10+10 signed + diamond angle 10 | 31 | 0.044 / 0.137 | 0.091 / 0.243 |

- The author picks octahedral 11+11 plus a 9-bit diamond angle, leaving 1 bit for handedness: a complete frame in 4 bytes. He estimates about 50 ALU operations to decode by eye, and advises measuring (same source).
- Encoder rule: build the tangent basis from the *decoded* normal, or error can be severe (same source).
- He advises against storing handedness per mesh or per meshlet, because real assets mix orientations (same source).

**What shipped engines use**

| Engine | Vertex format | Source |
|---|---|---|
| Godot 4 (compressed attributes, since the format change merged 5 October 2023) | Position in RGBA16 unorm scaled by bounds; normal + tangent as an octahedral axis in RG16 plus a 16-bit angle in the spare position channel; UV in 16-bit unorm. Positions are kept separate from the other attributes. | [Class docs](https://github.com/godotengine/godot/blob/master/doc/classes/RenderingServer.xml), [PR 81138](https://github.com/godotengine/godot/pull/81138) |
| Unreal Engine 5, Nanite | Per-cluster bit-packed positions and UVs, octahedral normals, about 17 bits per triangle in memory, tangents derived in the shader (0 bits) | [SIGGRAPH 2021](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf) |
| DOOM Eternal (id Tech 7) | 3-byte tangent frame: 2 bytes octahedral normal + 1 byte rotation; vertices read from one global pool | [SIGGRAPH 2020](https://advances.realtimerendering.com/s2020/RenderingDoomEternal.pdf) |
| CryEngine (2011, old) | Quaternion tangent frames cut a static vertex from 28 to 20 bytes (excerpt only) | [Crytek, SIGGRAPH 2011](https://ia600902.us.archive.org/25/items/crytek_presentations/izfrey_siggraph2011.pdf) |
| Bevy | Opt-in compressed vertices merged 2 June 2026: octahedral normal and tangent, 16-bit position, UV and colour, optional 16-bit indices | [PR 21926](https://github.com/bevyengine/bevy/pull/21926) |

- Godot's measured gain was modest: no difference in Forward+ and about 10% in the mobile renderer on an integrated GPU and an RTX 3050 laptop GPU in one test; about 17 to about 20 FPS on integrated graphics in another; no change on Pixel 7 or Pixel 1 (2023, author's own numbers, fetched) — [PR 81138](https://github.com/godotengine/godot/pull/81138)
- Nanite size: 5.6 bytes per Nanite triangle and 11.4 bytes per input triangle on disk (2021 talk). Epic's documentation still quotes 14.4 bytes per input triangle, from the older Valley of the Ancient sample (both fetched) — [talk](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf), [Epic documentation](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-technical-details)

**API support** (both GPUs, from `vulkaninfo`) [Measured here]
- RGBA16 snorm/unorm/float, RG16 snorm/unorm/float, RGBA8 snorm and RGB10A2 unorm all work as vertex formats and are mandatory in Vulkan.
- RGB10A2 **snorm** works on both GPUs but is not mandatory. Three-component RGB16 also works on both but is not mandatory; use the 4-component form.

### Inferences
- [Arithmetic] 16-bit position step size is extent / 65535: 0.015 mm for a 1 m object, 0.15 mm for 10 m, 1.5 mm for 100 m, 15 mm for 1 km. Fine for props, not for one huge terrain mesh.
- [Arithmetic] 10-bit positions step 1 mm on a 1 m object and 10 mm on a 10 m object. Suitable only per meshlet or for tiny props.
- [Arithmetic] Half-float UVs in 0.5 to 1.0 step by 1/2048: one texel at 2048 pixels, two texels at 4096. 16-bit unorm steps 1/16 texel at 4096 but only covers 0 to 1, so tiling UVs need a per-mesh scale and offset, or half floats.
- Suggested layouts for this engine: 
  - No normal map: snorm16x4 position (8) + RGB10A2 snorm normal (4) + unorm16x2 UV (4) = **16 B**, all decoded by hardware.
  - With normal map: add a second RGB10A2 tangent with handedness in the 2-bit field = **20 B**; or the 4-byte packed frame = **16 B** with shader decode.
- Scale-and-offset can be folded into the object matrix for positions, but normals must then use the original matrix.

### Gaps
- No primary source was found for current vertex formats in Horizon (Decima), Frostbite or Call of Duty. Do not state them.
- No published GPU timing was found for the cost of the 4-byte tangent-frame decode.

## Instance and transform data, and whether instancing quads is slow

### Takeaway
The claim that instancing 4-vertex quads is slow was true and well measured in 2014 (3.5 to 7 times slower). On the engine's own two GPUs it is now a small penalty at worst. For sprites, a 32-byte instance record replaces 160 bytes and suits both GPUs.

### Cited Findings

**Published evidence on small-mesh instancing**
- AMD at GDC 2014, 1 million point sprites, milliseconds: indexed vertex-ID expansion 1.02 (R9 290X) and 1.5 (GTX Titan); `DrawInstanced` 3.54 and 10.3. The slide says not to use `DrawInstanced` for sprites on either vendor (fetched) — [Bilodeau, "Vertex Shader Tricks"](https://www.slideshare.net/slideshow/vertex-shader-tricks-bill-bilodeau/33085509)
- A 2013 user report on GeForce cards from the GTX 295 to the GTX 680 measured 104 FPS with `glDrawArraysInstanced` and 11 FPS with `glDrawElementsInstanced` for 524,288 quads (fetched, anecdotal) — [NVIDIA forum](https://forums.developer.nvidia.com/t/performance-bug-in-gldrawelementsinstanced/29858)
- Unity's current manual still says not to use GPU instancing for meshes with fewer than 256 vertices as a general rule, because the GPU cannot distribute the work well, and that the threshold depends on the GPU. It gives no measurements (fetched December 2026) — [Unity manual](https://docs.unity3d.com/Manual/gpu-instancing-troubleshoot.html)
- Bevy moved sprites *to* instancing in September 2023 and measured a 37% lower median frame time on an Apple M1 Max against its older CPU-expanded path (fetched) — [Bevy PR 9597](https://github.com/bevyengine/bevy/pull/9597)

**Does it still hold?** [Measured here], see the first table
- RTX 4050: instanced quads were 4 to 7% slower than the expanded 160-byte path, and about 1.46 times the time of the fastest path (indexed storage-buffer pull).
- UHD 770: instanced quads equalled the expanded path and were the fastest path; the storage-buffer pull that wins on NVIDIA was 23% *slower* here.
- The 4-vertex strip and the 6-index list were the same on both GPUs.

**Transform sizes in shipped engines**

| Engine | Instance transform | Source |
|---|---|---|
| Unity DOTS instancing | 12 floats (48 B) instead of 16 | [Unity manual](https://docs.unity3d.com/Manual/dots-instancing-shaders-best-practice.html) |
| Bevy meshes | 3x4 (48 B), plus a previous-frame 3x4 and an inverse-transpose | [Bevy mesh.rs](https://github.com/bevyengine/bevy/blob/main/crates/bevy_pbr/src/render/mesh.rs) |
| Bevy sprites | 3x4 (48) + colour (16) + UV rect (16) = 80 B | [Bevy sprite renderer](https://github.com/bevyengine/bevy/blob/main/crates/bevy_sprite_render/src/render/mod.rs) |
| Godot MultiMesh | 3D: 12 floats (48 B); 2D: 8 floats (32 B); colour adds 4 floats in the API buffer | [Godot RenderingServer](https://github.com/godotengine/godot/blob/master/doc/classes/RenderingServer.xml) |
| glTF `EXT_mesh_gpu_instancing` | Float translation, float scale, quaternion as float, 16-bit or 8-bit normalised | [Extension](https://github.com/KhronosGroup/glTF/tree/main/extensions/2.0/Vendor/EXT_mesh_gpu_instancing) |

### Inferences
- [Arithmetic] Transform sizes: 4x4 matrix 64 B; 3x4 matrix 48 B (lossless, handles shear); translation + float quaternion + float3 scale 40 B; with a 16-bit quaternion 32 B; translation + 16-bit quaternion + uniform scale 24 B; translation + 32-bit smallest-three quaternion + half uniform scale 18 to 20 B.
- Use 3x4 as the general 3D object record. With full parenting and non-uniform scale, world transforms can contain shear, which position + quaternion + scale cannot hold. Compact forms suit foliage and debris.
- Suggested 32-byte sprite record: float3 position (12), half2 size (4), RGBA8 colour (4), unorm16x4 UV rectangle (8), snorm16 rotation (2), uint16 texture slot (2). This is the exact record measured above.
- If sprites can be sheared by parents, same 32 bytes: float2 xy (8), half z + uint16 slot (4), half 2x2 matrix (8), RGBA8 (4), unorm16x4 UV (8).
- 16 bytes is possible only with 16-bit camera-relative positions and a sprite-frame table for UVs. Not worth it at this scale: 100,000 sprites at 32 bytes is 3.2 MB per frame against 16 MB now.
- Recommended path: **instanced vertex attributes**. They were fastest or near-fastest on Intel, within 7% of today's path on NVIDIA, and need the smallest API change (per-instance input rate, instance count, packed formats), not storage buffers. Indexed vertex-ID pulling is a later NVIDIA-only optimisation.

### Gaps
- No modern AMD (RDNA) measurement of instanced quads was found or made. The 2014 AMD result was poor, so test before promising anything there.
- Unreal's compressed instance transform layout was not confirmed from source; the byte count is unknown.

## Vertex pulling, buffer device address and split streams

### Takeaway
Indexed vertex pulling now matches fixed-function attributes on recent NVIDIA desktop GPUs in one careful 2026 study, but was up to about 23% slower for quads on the engine's Intel GPU. No rigorous measurement of buffer device address against vertex attributes was found.

### Cited Findings
- Kitware, 11 June 2026, RTX A5000, OpenGL 4.6, driver 580: indexed pulling took 0.89 to 0.98 of the fixed-function time over four workloads. Non-indexed pulling took 0.31 ms against 0.18 ms indexed for 2 million triangles, because it loses vertex reuse. One machine, OpenGL texture buffers rather than storage buffers; the authors say AMD, Intel and Apple still need checking. They also disclose the benchmarks were written with AI help (fetched) — [Kitware](https://www.kitware.com/one-polydata-mapper-instead-of-two-measuring-vertex-pulling-on-the-desktop/)
- In the same study, going from 1 to 4 pulled attributes raised GPU time by about 4 to 6% (same source).
- Wicked Engine, 2017, DirectX 11: on an RX 470 (GCN) the input layout and custom fetch were nearly identical (old; excerpt only, the page no longer loads) — [Wicked Engine](https://wickedengine.net/2017/06/should-we-get-rid-of-vertex-buffers)
- AMD's RDNA guide (2023) lists storage-buffer fetch as an alternative to vertex streams without giving a speed claim, and recommends splitting vertex data into several streams, with positions in their own stream for depth-only passes (fetched) — [AMD RDNA performance guide](https://gpuopen.com/learn/rdna-performance-guide/)
- DOOM Eternal used buffer fetches instead of vertex attributes to merge up to 256 meshes into one indirect draw (2020, fetched) — [SIGGRAPH 2020](https://advances.realtimerendering.com/s2020/RenderingDoomEternal.pdf)
- Buffer device address: only anecdotes were found. One developer saw no difference on a few GPUs without rigorous testing; another saw storage-buffer vertex data run slower on NVIDIA (excerpts only) — [r/vulkan thread mirror](https://axebps-redlib.hf.space/r/vulkan/comments/194uo6a/performance_difference_between_vertex_buffer_and)
- Split streams on mobile: positions alone cut binning bandwidth from 27 to 6.5 GB/s on a Pixel 4; with compression, 25 to 4.5 GB/s (fetched) — [Android](https://developer.android.com/games/optimize/vertex-data-management)
- Split streams on this machine: no measurable change on the RTX 4050, about 4 to 5% faster depth-only drawing on the UHD 770. [Measured here]
- Godot ships positions first and all other attributes after, and calls this the recommended layout for mobile with no harm on desktop (2023, fetched) — [PR 81138](https://github.com/godotengine/godot/pull/81138)

### Inferences
- The main reason to adopt pulling is batching (different meshes in one indirect draw), not raw fetch speed. It becomes useful when multi-draw-indirect arrives, and not before.
- Always pull with an index buffer. Non-indexed pulling was the slowest or joint slowest quad path on both GPUs here, and 1.7 times slower in Kitware's test.
- API needs: storage buffers are core in OpenGL 4.3 and Vulkan 1.0; the engine's shared API has none yet. Buffer device address is Vulkan only, so it conflicts with "one GLSL source for both backends". (General API knowledge, not fetched.)
- Portability trap for shared GLSL: OpenGL's `gl_InstanceID` does not include the base instance, while Vulkan's `gl_InstanceIndex` does. OpenGL 4.5 needs `ARB_shader_draw_parameters` for `gl_BaseInstanceARB` and draw IDs. (General API knowledge, not fetched.)
- Design the mesh format with two streams from the start (position 8 B, other attributes 8 to 12 B). It is cheap now and expensive to retrofit; the desktop gain is small.

### Gaps
- No controlled buffer-device-address comparison for NVIDIA, AMD or Intel.
- No recent AMD pulling measurement.

## meshoptimizer and glTF compression

### Takeaway
meshoptimizer v1.3 (25 September 2026, MIT licence) covers everything this engine needs offline: ordering, simplification, compression, meshlets and cluster LOD. For glTF, support `KHR_mesh_quantization` first, then meshopt compression. Skip Draco unless a specific asset source needs it.

### Cited Findings

**Releases** (dates from the GitHub API, fetched) — [releases](https://github.com/zeux/meshoptimizer/releases)

| Version | Date | Relevant changes |
|---|---|---|
| 1.0 | 8 Dec 2025 | `clusterlod.h` (Nanite-like continuous LOD in one header); vertex codec v1 becomes default |
| 1.1 | 2 Apr 2026 | Meshlet codec: 7 to 10 GB/s decode on desktop CPUs, "150+ GB/s on RTX 5070" in compute; opacity micromap tools |
| 1.2 | 30 Jun 2026 | Vertex decode 20 to 45% faster on Intel/AMD; tangent generation; helper for DXR2 compressed positions |
| 1.3 | 25 Sep 2026 | Permissive simplification stable; experimental voxel remesher; index decode about 15% faster |

**What each step does** (v1.3, all from the [README](https://github.com/zeux/meshoptimizer), fetched)
- Recommended order: index, vertex cache, (optional) overdraw, vertex fetch, quantise, filter indices, (optional) shadow index buffer.
- Vertex cache quality is measured as cache misses per triangle: worst 3, about 0.5 ideal on grids, 0.5 to 1.5 on real meshes.
- Overdraw ordering uses a threshold; 1.05 allows cache efficiency to drop by up to 5%. It may not help, and does not on tile-deferred mobile GPUs, so measure it.
- Shadow index buffers merge vertices that differ only in normal or UV, so depth-only passes shade fewer vertices.
- Index codec: 1 to 1.2 bytes per triangle on real meshes, 3 to 6 GB/s decode. Vertex codec: typically 2 to 4 times smaller than already-quantised data, 3 to 6 GB/s.
- Meshlet sizes: 64 vertices with 96 or 126 triangles. Meshlet codec: 5 to 7 bits per triangle for triangles, 9 to 12 with vertex references.
- These speeds are the author's own figures; no independent benchmark was found.

**Measured gains**
- Reordering triangles within meshlets gave 10 to 15% in a purely rasteriser-bound NVIDIA test and 3 to 5% in a realistic scene (April 2024, fetched) — [Kapoulkine](https://zeux.io/2024/04/09/meshlet-triangle-locality/)
- On NVIDIA's Zorah scene (1.6 billion triangles), lossless compression took glTF geometry from 63.3 GB to 32.6 GB with the older codec and 31.3 GB with v1; indices shrank to 10.1% (September 2026, author's figures, fetched) — [Kapoulkine](https://zeux.io/2026/09/30/billions-of-triangles-redux/)
- Ordering on this machine: see the first section. [Measured here]

**glTF extensions**
- `KHR_mesh_quantization`: complete and ratified; lets files use 8 and 16-bit attributes directly (fetched) — [spec](https://github.com/KhronosGroup/glTF/blob/main/extensions/2.0/Khronos/KHR_mesh_quantization/README.md)
- `EXT_meshopt_compression`: listed among the ratified extensions; uses the older v0 vertex codec (fetched) — [glTF extension registry](https://github.com/KhronosGroup/glTF/blob/main/extensions/README.md)
- `KHR_meshopt_compression`: added to the repository on 23 January 2026; supports the v1 codec and a colour filter. **Sources conflict on status**: its own page still says "Release Candidate" and it is missing from the ratified list, while its lead author wrote in September 2026 that it was "standardized in early 2026" (fetched) — [spec](https://github.com/KhronosGroup/glTF/blob/main/extensions/2.0/Khronos/KHR_meshopt_compression/README.md), [author](https://zeux.io/2026/09/30/billions-of-triangles-redux/)
- `KHR_draco_mesh_compression`: complete and ratified; only for triangle lists and strips (fetched) — [spec](https://github.com/KhronosGroup/glTF/blob/main/extensions/2.0/Khronos/KHR_draco_mesh_compression/README.md)
- Draco position-only sizes were 0.48 to 0.95 bytes per triangle in AMD's 2024 test, against 18 for plain buffers and about 3 to 3.3 for DGF. The paper notes its sequential format is unsuitable for direct GPU use (fetched) — [DGF paper, HPG 2024](https://gpuopen.com/download/DGF.pdf)

### Inferences
- Draco files are the smallest but must be fully decoded on the CPU, which matters for web downloads and not for a desktop engine loading from an SSD. Meshopt data decodes straight into GPU-ready layouts.
- Run the ordering steps in the asset importer, once. They are free at runtime, need no API support, work on both backends, and had the largest GPU effect measured here.
- Order of value for this engine: indexing and vertex cache order, vertex fetch order, quantisation, simplified LODs, shadow indices. Meshlets and `clusterlod.h` only after mesh shaders or GPU culling exist; the UHD 770 has no mesh shaders.

### Gaps
- No independent decode-speed comparison of meshopt and Draco from 2025 to 2026 was found.

## Indices, strips and compressed meshlets

### Takeaway
Use 16-bit indices whenever a mesh has fewer than 65,536 vertices, and skip strips. Compressed meshlets and AMD's DGF are real progress, but they target mesh shaders, ray tracing or future hardware and are not for this engine now.

### Cited Findings
- Strips use about 50 to 60% of the indices of a triangle list, with about 5% worse vertex reuse; restart indices may hurt some GPUs (v1.3, fetched) — [meshoptimizer README](https://github.com/zeux/meshoptimizer)
- AMD advises avoiding primitive restart where possible, as it can reduce primitive rate on older generations (2023, fetched) — [RDNA guide](https://gpuopen.com/learn/rdna-performance-guide/)

**Connectivity cost per triangle**

| Representation | Bits per triangle | Source |
|---|---|---|
| 32-bit index list | 96 | [Kuth et al. 2024](https://arxiv.org/pdf/2404.06359) |
| 16-bit index list | 48 | [Arithmetic] |
| Plain meshlet, 8-bit local indices | 24 | Kuth et al. 2024 |
| Nanite in-memory | about 17 | [Nanite 2021](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf) |
| 6+5+5-bit deltas (no measured runtime cost) | 16 | [Liam Tyler 2024](https://liamtyler.github.io/posts/meshlet_compression) |
| Generalised strips | about 9.5 | Kuth et al. 2024 |
| Strips with vertex reuse | about 5.9 | Kuth et al. 2024 |

- Kuth et al. (August 2024): decompressing in the mesh shader was still faster than the classic vertex pipeline unless overdraw was the limit. 15.5 million triangles took 0.59 ms on an RX 7900 XTX; the slowest variant reached 22.7 to 26.7 billion triangles per second on an RTX 4090. Four of the seven authors have an AMD affiliation, so treat it as partly vendor research (fetched) — [arXiv 2404.06359](https://arxiv.org/pdf/2404.06359)
- The strip decoding adds 8 to 17% render time compared with uncompressed meshlets, as reported from AMD's blog by a third party (2024, fetched) — [Liam Tyler](https://liamtyler.github.io/posts/meshlet_compression)
- That same independent developer saved 63% of memory per model on average with equal or slightly better frame times on an RX 7900 XT at fixed clocks (December 2024, fetched) — same source.
- **DGF** (AMD, HPG 2024): 128-byte blocks of up to 64 triangles and 64 vertices, 24-bit anchor plus 1 to 16-bit offsets, about 2.9 to 3.3 bytes per triangle for positions and connectivity. The Vulkan extension `VK_AMDX_dense_geometry_format` is provisional (August 2025), first shipped in a preview driver, and AMD says "future GPU architectures" will support it directly (fetched) — [paper](https://gpuopen.com/download/DGF.pdf), [Vulkan extension post](https://gpuopen.com/learn/dense-geometry-format-amd-vulkan-extension/)
- **DGF SuperCompression** (AMD, 7 May 2026): storage and streaming layer, 17 to 31% smaller than raw DGF and "up to 22%" with GDeflate on disk. It must be decoded before hardware can use it, and no GPU decoder was benchmarked. Vendor figures (fetched) — [AMD GPUOpen](https://gpuopen.com/learn/introducing-amd-dgf-supercompression)
- **DXR 2 "Compressed1"** (Microsoft specification v0.42, 1 December 2026, features in preview): cluster positions as a 24-bit anchor, a shared power-of-two exponent and per-vertex offsets of up to 16 bits, the same idea as DGF and Nanite. DirectX only (fetched) — [DXR specification, part 2](https://github.com/microsoft/DirectX-Specs/blob/master/d3d/Raytracing2.md), [meshoptimizer README](https://github.com/zeux/meshoptimizer)

### Inferences
- [Arithmetic] 16-bit indices halve index memory: 1 million triangles take 6 MB instead of 12 MB. The engine's `DrawIndexed(indexCount, firstIndex, vertexOffset)` already has the vertex offset needed to pack many 16-bit meshes into one buffer.
- With 16-bit indices, keep 65535 unused if primitive restart is ever enabled.
- The industry is converging on "shared anchor + exponent + small offsets" for clusters. If the asset format ever stores meshlets, a power-of-two object-space grid will map onto all of these. Nothing else needs doing now.

### Gaps
- No published GPU timing of 16-bit against 32-bit indices on current hardware was found, and it was not tested here. Claim the memory saving only.
- No 2025 to 2026 peer-reviewed follow-up on meshlet compression was found in a limited search; it may exist.
- No GPU with native DGF support was confirmed as released by December 2026.

## What this means for the engine, in order

### Takeaway
Do the cheap, certain things first: packed vertex formats in the shared API, a 32-byte instanced sprite, import-time mesh ordering, and 16-bit indices. Leave pulling, meshlets and geometry decompression until the measurement phase shows a need.

### Cited Findings
- All supporting evidence is in the sections above; engine facts come from `engine_context.md`.

### Inferences

| Step | Change needed | Expected result | Confidence |
|---|---|---|---|
| 1. Packed attribute types (snorm16, unorm16, half, unorm8, 10-10-10-2) in the shared API | New attribute enum values and mappings for both backends; no new device features | Unlocks everything below | High |
| 2. RGBA8 sprite colour, unorm16 UV, integer slot, still 4 vertices per sprite | Vertex struct and shader inputs | 160 to 96 B per sprite; about 15% less GPU time on RTX 4050 at 1 pixel, none on UHD 770 | High for size |
| 3. Instanced 32-byte sprites | Per-instance input rate and instance count | 160 to 32 B; about 3.6 to 3.9x less CPU build plus upload time in the micro-benchmark | High for size, medium for time |
| 4. meshoptimizer at import | Add MIT library to the asset pipeline | Nothing lost; up to about 4x on badly ordered meshes, little on good ones | High |
| 5. 16-byte static vertex, two streams, 16-bit indices | Mesh asset format | Half the vertex memory of the 32 B layout, a third of 48 B; little GPU time change on these GPUs | High for memory, low for time |
| 6. 3x4 object transforms (48 B) | Uniform or instance layout | 25% smaller than mat4 | High |
| 7. Storage-buffer pulling | Storage buffers in shared API | Enables merged draws; mixed speed (faster on NVIDIA, slower on Intel) | Medium |
| 8. Meshlets, cluster LOD, geometry decompression | Mesh shaders or compute culling | Only for very dense scenes; not available on the UHD 770 through mesh shaders | Low priority |

- Honest summary for the user: packing will mainly save memory, bandwidth and CPU time. On well-ordered meshes it did not raise GPU speed on the RTX 4050 in this test. Anyone promising a frame-rate jump from 16-byte vertices alone on a desktop GPU should be asked for measurements.

### Gaps
- The engine itself has no frame timings yet, so none of these percentages can be converted into real frame-time savings.
