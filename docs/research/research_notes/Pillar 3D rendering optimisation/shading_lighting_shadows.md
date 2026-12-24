# Per-pixel cost: rendering paths, depth, overdraw, shading, lighting, shadows, anti-aliasing, upscaling, HDR formats

Notes compiled 22 December 2026.

**How to read the evidence labels**
- **[M-ind]** measured by an independent developer or researcher.
- **[M-ven]** measured or published by a hardware or engine vendor about its own product. Treat as marketing-adjacent.
- **[Doc]** documentation or guidance, no measurement.
- **[Local]** read on 22 Dec 2026 with `vulkaninfo` on the development machine (GPU 1 = RTX 4050 Laptop, GPU 0 = UHD 770). No web source exists for these.
- **[Snippet]** seen only in a search result excerpt, page not opened. Lower confidence.
- Tables for DLSS, HypeHype, Arm bloom, Call of Duty z-binning, idTech 8 and ray traced shadows were checked against the original PDF text or page image. Most other web pages were read through a page summariser, so re-open the page before quoting a sentence word for word.
- Nothing here was measured in this engine. No source gave numbers for an RTX 4050 Laptop or a UHD 770, except where stated.

**Shortlist for this engine (my judgement, reasons in the sections below)**

| Order | Do | Why | Effort |
|---|---|---|---|
| 1 | Add GPU timestamps around every pass | No timings exist yet; most gains below are content-dependent | Low |
| 2 | Reversed-Z + `D32_SFLOAT`, infinite far plane | Free precision; far cheaper to do before 3D shaders and content exist | Low |
| 3 | Clustered/tiled **forward** (start: plain forward, ≤8–16 lights) | Fits MSAA, transparency, sprites, both APIs | Medium |
| 4 | Separate opaque / alpha-tested / transparent pipelines; sort opaque front to back | Keeps early depth rejection working | Low |
| 5 | HDR scene target `B10G11R11` option instead of `RGBA16F` | Half the bytes; matters most on shared-memory Intel | Low |
| 6 | Half-chain bloom (dual filter or 13-tap) | Large measured win over Gaussian blur | Low |
| 7 | 3–4 shadow cascades, cache static / far ones | Avoids redrawing static scenery | Medium |
| 8 | AA setting: 4x MSAA (NVIDIA), CMAA2 / FXAA / off (Intel) | No blur on pixel-art textures | Low–medium |
| 9 | Dynamic 3D resolution, UI and sprites at native | Largest single lever on an integrated GPU | Medium |
| 10 | FP16 in hot fragment shaders, Vulkan only at first | Double-rate on the Intel GPU; about neutral on recent NVIDIA | Medium |
| Later | DLSS / FSR temporal upscaling, ray-query sun shadow | Need motion vectors, jitter, acceleration structures | High |
| Skip | Visibility buffer, ReSTIR, MegaLights-style lighting, virtual shadow maps, frame generation | Cost or hardware needs do not match a student-scale engine with an Intel target | – |

---

## 1. Which rendering path suits this engine, and what do recent engines use?

### Takeaway
Forward shading with per-tile or per-cluster light lists ("Forward+" / "clustered forward") is the best fit: it keeps MSAA and transparency and scales to hundreds of lights. Deferred and visibility-buffer paths win only when triangles are small and dense; at large triangles forward was the fastest in the best like-for-like test found.

### Cited Findings

**Like-for-like test, forward vs deferred vs visibility buffer** [M-ind] — John Hable, RTX 3070, 1080p, 5 July 2021. Milliseconds, relevant passes summed (prepass + material + lighting + visibility utilities) — [Filmic Worlds](http://filmicworlds.com/blog/visibility-buffer-rendering-with-material-graphs/)

| Triangle density | Forward | Deferred | Visibility buffer |
|---|---|---|---|
| Low (two large triangles per mesh; full frame total) | 2.38 | 2.57 | 3.01 |
| Medium (about 8–10 px per triangle) | 4.05 | 3.85 | 2.96 |
| High (about 1 px per triangle) | 10.27 | 6.43 | 4.34 |

- Same source: forward and deferred material shaders ran about 4 times per visible pixel with 1-pixel triangles and about 2 times with 10-pixel triangles; the visibility-buffer material pass ran once — [Filmic Worlds](http://filmicworlds.com/blog/visibility-buffer-rendering-with-material-graphs/)
- The result can reverse with alpha-tested foliage. A May 2026 hobby test on an M-series Mac at about 1080p: at 50,000 grass instances visibility buffer 4.13 ms vs forward 5.51 ms; at 200,000 instances forward 5.44 ms vs visibility buffer 7.80 ms [Snippet, M-ind] — [Cinevva blog](https://app.cinevva.com/blog/2026-05-11-foliage-overdraw)
- Deferred bandwidth: Filament puts a default PBR G-buffer at roughly 160–192 bits per pixel. It chose clustered forward for low bandwidth, several dynamic lights per pixel, and easy MSAA, transparency and multiple material models [Doc] — [Filament](https://google.github.io/filament/Filament.md.html)

**What engines use**

| Engine | Path | Stated reason / notes | Source |
|---|---|---|---|
| Godot 4 | Forward+ = clustered forward (desktop, Vulkan/D3D12/Metal). Mobile and Compatibility (OpenGL) = single-pass forward | Forward+ has the highest base cost but low scaling cost. Limits: 512 lights per cluster (adjustable); 8 per mesh in the other two. No compute shaders in Compatibility | [Godot docs](https://docs.godotengine.org/en/stable/tutorials/rendering/renderers.html) (read Dec 2026) |
| Bevy | Clustered forward default; deferred optional per material since 0.12 (2023) | "Forward has the fewest surprises and will work better on more devices"; deferred needs prepasses, more bandwidth, no MSAA, harder transparency | [Bevy 0.12](https://bevy.org/news/bevy-0-12/) |
| Bevy virtual geometry | Visibility buffer for meshlets only | 1.85 ± 0.33 ms raster pass, RTX 3080 at base clock, 2240x1260, June 2024 | [JMS55](https://jms55.github.io/posts/2024-06-09-virtual-geometry-bevy-0-14) |
| Unity URP | Forward, Forward+, Deferred, Deferred+ all offered | Forward: 9 lights per object. Forward+: no per-object limit, 256 per camera. Deferred: no MSAA; transparent objects still drawn forward | [Unity 6.7 docs](https://docs.unity.com/en-us/engine/current/manual/render-pipelines/universal-render-pipeline/introduction/urp-concepts/rendering-paths/comparison) |
| Unity URP deferred on OpenGL | Not supported (needs shader model 4.5) [Snippet] | Shows the cost of keeping deferred on an OpenGL backend | [Unity 6.6 docs](https://docs.unity3d.com/Manual/urp/rendering-paths-introduction-urp.html) |
| Unreal 5 | Deferred is the main path; MegaLights is incompatible with the Forward Renderer | Deferred GPU cost rises with light count; MegaLights cost is roughly constant but quality falls | [Epic docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/megalights-in-unreal-engine) |
| idTech 8 (DOOM: The Dark Ages) | Moved from clustered Forward+ to a hybrid: visibility buffer, compute material dispatch, deferred texturing, tile classification, deferred lighting [Snippet] | New geometry pipeline was the talk's focus | [GDC session](https://schedule.gdconf.com/session/rip-tear-breaking-down-the-renderingofdoom-the-dark-ages/915274) |
| Decima (Horizon Forbidden West) | Visibility buffer pre-pass plus compute shading, used **for foliage and alpha-tested geometry** ("loosely tiled deferred texturing") [Snippet] | Accelerate foliage | [GDC Vault](https://gdcvault.com/play/1028035/Adventures-with-Deferred-Texturing-in) |
| Wicked Engine | Described as mainly a forward renderer in 2024 [Snippet] | – | [Wicked Engine blog](https://wickedengine.net/2024/12/wicked-engines-graphics-in-2024) |

- After idTech 8 went compute-heavy, hardware variable rate shading stopped helping, so the team wrote a compute version ("variable rate compute shaders"). It saved about 1–2 ms in a 60 Hz title: up to ~1 ms in deferred texturing, ~0.4 ms G-buffer update, ~0.8 ms deferred lighting, at about 85% dynamic resolution, April 2026 [M-ven, Xbox/id] — [Microsoft](https://developer.microsoft.com/en-us/games/articles/2026/04/variable-rate-compute-shaders-doom-the-dark-ages/)

### Inferences

| Path | Plain description | Complexity here | Vulkan 1.3 / OpenGL 4.5 needs | Verdict |
|---|---|---|---|---|
| Forward | Shade each object once, looping over a short light list | Low; works with today's API | Nothing new | Start here |
| Tiled / clustered forward | Split the view into screen tiles (and depth slices). Record which lights touch each cell. Each pixel loops over its own cell's lights | Medium | Best with storage buffers + compute (core in Vulkan; core in GL since 4.3). Can be filled on the CPU instead | **Target** |
| Deferred | Write surface properties to several textures, then light the screen once | Medium–high; needs multiple render targets, a second forward path for transparency and sprites, and post-process AA | Multiple attachments on both | Poor fit: MSAA loss, bandwidth on Intel |
| Visibility buffer | Write only a triangle ID per pixel, then fetch vertices and shade in a later pass | High: storage buffers, bindless, manual derivatives, material sorting | Both APIs possible, but really wants compute + descriptor indexing | Skip until triangles average under ~10 px |

- Sprites and transparent objects draw in the same forward pass using the same light lists. Under deferred they would need a second lighting path anyway, which is what Unity does.
- A low-poly or pixel-art style means large triangles, where forward measured fastest.

### Gaps
- No like-for-like test on an RTX 40-series laptop part or Intel Xe-LP. The Hable test is one 2021 GPU with one synthetic scene.
- No opened source for Unity HDRP's current defaults. The full idTech 8 frame breakdown was not available as text.

---

## 2. Depth: reversed-Z, infinite far plane, prepass, early-Z, sorting, D24 on AMD

### Takeaway
Switch to reversed-Z with a 32-bit float depth buffer now: it removes measurable depth errors at no reported cost. `D24_UNORM_S8` is not portable: Mesa's AMD Vulkan driver declined to expose it, so a `D32` fallback is needed anyway. A depth prepass should be an optional toggle, not a default.

### Cited Findings

**Reversed-Z evidence** (near 0.1, far 10,000; 10,000 depths; share of depth pairs that become indistinguishable / swap order) [M-ven, numerical experiment] — [NVIDIA, Nathan Reed](https://developer.nvidia.com/blog/visualizing-depth-precision/) (page dated Oct 2021)

| Setup (precomposed matrix) | 32-bit float | 24-bit integer |
|---|---|---|
| Standard Z in [0,1] | 45% / 18% | 45% / 18% |
| Reversed-Z | **0% / 0%** | 76% / 0% |
| Reversed-Z + infinite far plane | **0% / 0%** | 76% / 0% |
| OpenGL-style [-1,1] | 56% / 12% | 56% / 12% |

- So a float buffer alone gives nothing, and reversing a 24-bit buffer gives nothing in this test. Both together fix it. The infinite far plane made a negligible difference by itself — [NVIDIA](https://developer.nvidia.com/blog/visualizing-depth-precision/)
- Godot adopted reversed-Z in 4.3 (April 2024) "at no performance or memory cost". Shaders that broke: ones writing clip-space position directly, writing hard-coded depth values, or comparing raw depth. Doing maths in view space avoided the problem [Doc] — [Godot](https://godotengine.org/article/introducing-reverse-z/)
- AMD: 24-bit and 32-bit depth cost the same on GCN and RDNA, so 32-bit is free precision. AMD also recommends reversed depth, because values clumped in a small range "can reduce depth test performance" [Doc, vendor] — [GPUOpen RDNA guide](https://gpuopen.com/learn/rdna-performance-guide/)
- AMD: 16-bit depth does not necessarily compress better than 32-bit — [GPUOpen RDNA guide](https://gpuopen.com/learn/rdna-performance-guide/)
- Intel Xe-LP: use depth-only formats such as D32 if stencil is unused (June 2021, updated March 2023) [Doc] — [Intel](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html)
- OpenGL steps: `glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE)`, `GL_DEPTH_COMPONENT32F`, `glClearDepth(0)`, `glDepthFunc(GL_GREATER)`, reversed (infinite) projection (Dec 2016) — [N. Guillemot](https://nlguillemot.wordpress.com/2016/12/07/reversed-z-in-opengl/)

**D24 support**
- The Mesa AMD Vulkan driver (RADV) closed the request for `D24_UNORM_S8_UINT` as WONTFIX in 2018: no compressed depth metadata, same memory as the 32-bit format, and AMD's own AMDVLK driver also lacked it [Snippet] — [freedesktop bug 106528](https://bugs.freedesktop.org/show_bug.cgi?id=106528)
- The usual remedy is a runtime format query with `D32_SFLOAT_S8_UINT` as fallback, as Wine's vkd3d does [Snippet] — [Wine](https://www.winehq.org/pipermail/wine-devel/2019-May/145242.html)
- [Local] Both development GPUs accept D16, X8_D24, D24_S8, D32F and D32F_S8 as depth attachments with linear and min/max filtering. The current format choice therefore works here and could fail on an AMD machine.

**Early depth test and what breaks it** — [MJP, "To Early-Z, or Not To Early-Z"](https://therealmjp.github.io/posts/to-earlyz-or-not-to-earlyz/) (April 2025)

| Shader does | Effect |
|---|---|
| Plain opaque | Test and write both early |
| `discard` with depth writes | Early rejection may still occur, but the depth write waits for the shader. The mere presence of `discard` counts, even if never executed |
| `discard` without depth writes | Fully compatible with early-Z |
| Writes `gl_FragDepth` | Always late |
| Writes storage images / buffers | Always late unless early tests are forced |
| Conservative depth | Early only if the declared direction opposes the depth test |

- Measured pixel-shader runs on an RX 7900 XT in MJP's test app [M-ind]: opaque back-to-front 648,000; front-to-back 440,640 (32% fewer); front-to-back with an unused `discard` about 582,000 — [MJP](https://therealmjp.github.io/posts/to-earlyz-or-not-to-earlyz/)
- MJP advice: draw non-alpha-tested opaque first. For heavy alpha test, do the `discard` in a depth prepass, then shade with an EQUAL test. AMD gives the same advice — [MJP](https://therealmjp.github.io/posts/to-earlyz-or-not-to-earlyz/), [GPUOpen](https://gpuopen.com/learn/rdna-performance-guide/)

**Depth prepass: mixed evidence**
- No meaningful change in a Forward+ renderer: Sponza 16 ms, Minecraft scene 38 ms with vs 37 ms without. GeForce 650M, 720p, August 2013 [M-ind, old] — [Morgan McGuire](https://casual-effects.blogspot.com/2013/08/z-prepass-considered-irrelevant.html)
- Slower in Blender's EEVEE Next: 2.24 ms with vs 1.36 ms without, RTX 3060 Ti [Snippet, M-ind] — [Blender issue 117246](https://projects.blender.org/blender/blender/issues/117246)
- Counter-view: forward renderers "almost always benefit" but it depends on content; costs CPU time for drawing twice (December 2020, no timings) — [Interplay of Light](https://interplayoflight.wordpress.com/2020/12/21/to-z-prepass-or-not-to-z-prepass/)

### Inferences
- **How to do reversed-Z in this engine.** `glClipControl` with [0,1] is already set, so half the work is done.
  1. Add `D32_SFLOAT` (and `D32_SFLOAT_S8_UINT`) to the format enum. Choose by format query.
  2. Clear depth to 0. Use `GREATER` or `GREATER_OR_EQUAL`.
  3. Infinite reversed right-handed projection: `m00 = f/aspect`, `m11 = f`, `m22 = 0`, `m23 = near`, `m32 = -1`. Keep the existing Vulkan Y flip.
  4. On OpenGL, render 3D to an off-screen framebuffer, because the window's own depth buffer is normally not float.
  5. Flip anything that assumes 1 = far: sky, depth comparisons in post, depth-bias sign, and max-depth pyramids become min-depth.
- **2D sprites** using depth for ordering flip too. Do it before 3D content exists.
- **Prepass rule for this engine:** leave off by default. Turn on when fragment shaders are expensive and overdraw is high, or when alpha-tested foliage dominates. A prepass also helps when SSAO or tight light culling needs depth.
- **Sorting:** sort opaque by pipeline first, then coarse depth buckets front to back. Perfect sorting costs batching. Transparent stays back to front.
- **Pixel-art sprites with cut-out edges** use `discard` or blending. Keep a separate pipeline so that opaque meshes never carry `discard`.
- Needs: nothing beyond core on either API. Conservative depth is core GLSL.

### Gaps
- No modern desktop prepass timing for a forward renderer with a detailed description.
- AMD's proprietary Windows driver support for D24 was not verified for 2026. Treat it as "query, do not assume".

---

## 3. Quad overdraw and small triangles

### Takeaway
GPUs shade in 2x2 pixel blocks, so tiny triangles waste most of their shading. In the best test, forward material cost rose from 1.6 ms to 9.3 ms at 1080p as triangles shrank to one pixel. Level of detail is therefore a pixel-cost tool, not only a vertex-cost tool.

### Cited Findings
- Forward material + lighting, RTX 3070, 1080p, 2021 [M-ind]: 1.61 ms (large triangles), 3.92 ms (8–10 px), 9.27 ms (about 1 px). Deferred material: 1.06 → 2.95 → 4.64 ms — [Filmic Worlds](http://filmicworlds.com/blog/visibility-buffer-rendering-with-material-graphs/)
- Useful share of shader work: about 50% for 10-pixel triangles, 25% when a triangle covers one pixel of its block — [Filmic Worlds](http://filmicworlds.com/blog/visibility-buffer-rendering-with-material-graphs/)
- Older tests (June 2014, 1080p, Haswell / Kepler / Southern Islands): no effect above 16x16 pixel tiles; significant loss at 8x8; about 10x / 15x / 20x below optimum for very small ones. Suggested minimum about 8x8 pixels per triangle [M-ind, old] — [G-Truc](https://www.g-truc.net/post-0662.html)
- Intel Xe-LP: keep the primitive-to-pixel ratio below 1:4 [Doc] — [Intel](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html)
- Imagination (mobile): concern begins below 32 pixels per primitive [Snippet] — [Imagination](https://docs.imgtec.com/performance-guides/graphics-recommendations/html/topics/triangle-size.html)
- Variable rate shading does not rescue tiny triangles. High-density forward material pass: 8.958 ms off vs 8.975 ms with 2x2 rate; low density: 1.601 → 0.442 ms (July 2021; page does not restate the GPU) [M-ind] — [Filmic Worlds, VRS](http://filmicworlds.com/blog/software-vrs-with-visibility-buffer-rendering/)
- Use one large triangle rather than two for full-screen passes — [Intel](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html). AMD suggests compute instead, for "up to 2%" — [GPUOpen](https://gpuopen.com/learn/rdna-performance-guide/)

### Inferences
- LOD target: pick the level whose average triangle covers roughly 10 or more pixels (Hable's medium case), and avoid averages below 4. At 1080p (2.07 million pixels) with 2x overdraw, 10 px per triangle means about 400,000 visible triangles.
- Long thin triangles are as bad as small ones. Check imported glTF for slivers.
- 4x MSAA adds edge shading, so its cost also grows with triangle density.
- Debug view worth building: colour by triangle size (`gl_PrimitiveID` hash) or an overdraw heat map.

### Gaps
- No quad-overdraw figures on NVIDIA Ada or Intel Xe-LP.

---

## 4. Shader-level optimisation and myths

### Takeaway
Keep shaders simple, use fewer and smaller texture reads, and compile out unused features. FP16 (16-bit "half" floats) is worth it mainly on the Intel GPU. Replacing simple `if`/`?:` selections with `step()` arithmetic makes shaders slower, not faster.

### Cited Findings

**FP16 by vendor**

| Vendor | Position | Source |
|---|---|---|
| Intel Xe-LP | Double-rate FP16 maths; "Use lower precision when possible" | [Intel](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html) (2021/2023) |
| NVIDIA Turing | FP16 can issue at twice the FP32 rate | [NVIDIA](https://developer.nvidia.com/blog/advanced-api-performance-shaders/) (Sept 2023) |
| NVIDIA Ampere | FP16 and FP32 similar; conversions can cancel any gain | [NVIDIA](https://developer.nvidia.com/blog/advanced-api-performance-shaders/) |
| AMD Vega onward | Packed maths gives double rate; also fewer registers | [GPUOpen](https://gpuopen.com/learn/rdna-performance-guide/) |

- Only measured figure found: "around 10%" on RX Vega (April 2018) [M-ven, old] — [GPUOpen FP16](https://gpuopen.com/first-steps-implementing-fp16/)
- Good candidates: colour and normal-map blending, post effects, whole-shader FP16. Poor candidates: UV and temporal reprojection maths, anything mixing precisions, divisions and exponents — [GPUOpen FP16](https://gpuopen.com/first-steps-implementing-fp16/)
- "Relaxed precision" (GLSL `mediump` in Vulkan) is only a hint; the driver may still use FP32 and there is no capability query. Avoid 16-bit shader inputs, outputs and push constants for portability (Oct 2019) — [MJP](https://therealmjp.github.io/posts/shader-fp16/)
- [Local] `shaderFloat16` is true on both GPUs. `storageInputOutput16` is true on Intel and **false** on the RTX 4050, which matches MJP's warning.

**Branches, selections and divergence**
- Myth: `mix(b, c, step(y, x))` avoids a branch and is faster than `x > y ? c : b`. AMD and Microsoft compilers turn the simple selection into a conditional move, with no jump. The `step` version adds work. Undated page — [Inigo Quilez](https://iquilezles.org/articles/gpuconditionals/)
- Real branches still pay when they skip expensive work. Intel: extended maths and sampling "may be worth branching"; return early when the result is known — [Intel](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html)
- NVIDIA: a conditional branch can stop the compiler from moving slow texture fetches earlier, so test both — [NVIDIA](https://developer.nvidia.com/blog/advanced-api-performance-shaders/)

**Subgroup ("wave") operations** — instructions that let neighbouring shader threads share values
- Scalarised light loop in a shipped-engine Forward+ renderer: opaque pass 5.7 → 5.1 ms from scalarisation alone, → 4.6 ms with z-binning. PS4, 1080p, 2017 [M-ind, old AMD GCN; may not transfer to NVIDIA/Intel] — [Drobot, SIGGRAPH 2017](https://www.advances.realtimerendering.com/s2017/2017_Sig_Improved_Culling_final.pdf)
- Availability: core in Vulkan 1.1. OpenGL needs `GL_KHR_shader_subgroup` (GL 4.3+); only the compute stage is guaranteed — [Khronos](https://registry.khronos.org/OpenGL/extensions/KHR/KHR_shader_subgroup.txt)

**Texture sampling**
- Explicit gradients (`textureGrad`) drop Intel Xe-LP throughput to a quarter; avoid anisotropic filtering on sRGB textures; use BC formats on large textures; avoid dependent reads — [Intel](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html)
- NVIDIA: gather for single-channel 2x2 reads cuts expected latency by almost 4x; point filtering can take a path up to 2x faster — [NVIDIA](https://developer.nvidia.com/blog/advanced-api-performance-shaders/)

**Specialisation constants** — values fixed when the pipeline is created, so the compiler removes dead code
- 4.4% more performance than uniform-buffer switches in a deliberately simple test, Mali-G76 phone [M-ven] — [Khronos Vulkan Samples](https://docs.vulkan.org/samples/latest/samples/performance/specialization_constants/README.html)

**Compute vs pixel shader for full-screen work**
- AMD: compute for full-screen passes, up to 2%; 64-thread groups do best when run asynchronously — [GPUOpen](https://gpuopen.com/learn/rdna-performance-guide/). Intel: 8x8 groups; avoid 256 or more threads — [Intel](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html). NVIDIA: start with 8x8 or 16x16 — [NVIDIA](https://developer.nvidia.com/blog/advanced-api-performance-shaders/)

**Cheaper lighting maths (BRDF)** — [Filament](https://google.github.io/filament/Filament.md.html)
- Rewrites the GGX highlight term to survive half precision, using a cross product. Clamps roughness to 0.089 for FP16.
- Replaces the exact visibility term (two square roots) with an approximation described as "mathematically wrong" but good enough for real-time mobile use.
- Schlick Fresnel with a single `pow`. Plain Lambert diffuse, because Disney diffuse was judged not worth its cost.

### Inferences
- **RTX 4050 (Ada):** NVIDIA's statement names Ampere, not Ada. Expect similar behaviour, so FP16 there is a "do no harm" option.
- **UHD 770:** FP16 has the clearest upside. Start with bloom, tonemap, FXAA and colour grading.
- **OpenGL FP16** needs vendor-specific extensions. With one GLSL source for both backends, use a macro (`half` = `float16_t` on Vulkan, `float` on OpenGL).
- **Specialisation constants** exist on both paths: `VkSpecializationInfo` in Vulkan; `#define` injection is the simple OpenGL equivalent. Shaders are already compiled at startup, so `#define` variants work today. Keep the variant count small, since there is no pipeline cache.
- `shaderc` currently has no optimisation level set. Turning on its performance level is a one-line test. Gains are unproven, since drivers optimise too.
- **Moving work out of the pixel shader:** per-vertex fog, ambient (spherical harmonics) and view vectors are safe when triangles are small relative to the gradient. Do not move specular.
- **Other myths:** "`if` is always slow" and "compute is always faster than a full-screen triangle" are both unsupported by the sources above.

### Gaps
- No measured FP16 gain on Intel Xe-LP or Ada in a real renderer.
- No independent numbers for BRDF approximations on desktop GPUs. They are probably small next to texture reads and overdraw.

---

## 5. Variable rate shading, checkerboard, dynamic resolution, upscalers, frame generation

### Takeaway
Dynamic 3D resolution with native-resolution UI is the most portable lever and the best one for the Intel GPU. DLSS works on the RTX 4050 through Vulkan only. FSR 3.1 is the cross-vendor temporal option. FSR 4 machine-learning upscaling runs on recent AMD GPUs only. No vendor upscaler officially supports OpenGL.

### Cited Findings

**Variable rate shading (VRS)** — run the pixel shader once per 2x2 or larger block where detail is low

| Test | Result | Source |
|---|---|---|
| Gears 5 engine, Tier 2 (screen-space rate image), RX 6900 XT, 4K, Ultra, Jan 2021 [M-ven] | 13.3 → 12.3 ms Quality (8%); → 11.9 ms Performance (12%) | [Microsoft](https://devblogs.microsoft.com/directx/gears-vrs-tier2/) |
| Same, "Insane" + SSGI | 23.0 → 19.8 ms (14%); → 18.5 ms (20%) | same |
| Cost of making the rate image | Under 0.1 ms on Xbox Series X/S (Sobel edges on last frame's luminance) | same |
| Wicked Engine, RTX 2060, 4K, Sept 2020 [Snippet, M-ind] | Forward pass ~5.6 ms (still camera, full rate) vs ~1.8 ms (moving camera, VRS); 0.18 ms classification. Different camera states, so not a clean comparison | [Wicked Engine](https://wickedengine.net/2020/09/variable-rate-shading-first-impressions) |
| Forward, 2x2 rate, large triangles, 2021 [M-ind] | Material 1.601 → 0.442 ms | [Filmic Worlds](http://filmicworlds.com/blog/software-vrs-with-visibility-buffer-rendering/) |

- NVIDIA: limited use in deferred renderers, none in compute; blending still runs at full rate; 4x4 mode may be no faster than 4x2 (May 2022) — [NVIDIA](https://developer.nvidia.com/blog/advanced-api-performance-variable-rate-shading)
- [Local] **UHD 770: `pipelineFragmentShadingRate` only.** `attachmentFragmentShadingRate` and `primitiveFragmentShadingRate` are false, so there is no screen-space rate image; the rate is set per draw. **RTX 4050: all three**, 16x16 pixel rate tiles, up to 4x4.
- OpenGL: vendor extension `GL_NV_shading_rate_image` (requires GL 4.5) on NVIDIA only — [Khronos](https://registry.khronos.org/OpenGL/extensions/NV/NV_shading_rate_image.txt)

**Checkerboard rendering** — shade half the pixels each frame and rebuild the rest
- 1.18x speed-up vs native 1080p, about 5 ms per frame, on Intel graphics (Dec 2019; GPU not named) [M-ven] — [Intel](https://www.intel.com/content/www/us/en/developer/articles/guide/getting-started-with-variable-rate-shading-on-intel-processor-graphics.html)

**Upscalers, state at December 2026**

| | DLSS 4.5 (SDK 310.x) | FSR Upscaling 4.1.2 | FSR 3.1.6 | FSR 1 | XeSS-SR (3 SDK) | Snapdragon GSR 1 / 2 |
|---|---|---|---|---|---|---|
| Type | ML temporal | ML temporal | Analytical temporal | Spatial, one frame | ML temporal | Spatial / temporal |
| RTX 4050 | Yes | No (falls back to 3.1.6) | Yes | Yes | Yes (needs SM 6.4 / integer dot product) | Likely, tuned for Adreno |
| UHD 770 | No | No (falls back to 3.1.6) | Unclear: stated minimum is "RX 500 Series or newer" or equivalent; untested | Yes | Below the stated minimum ("Iris Xe or later") | Likely, untested |
| Vulkan | Yes, 1.1+ | Yes, since SDK 2.4 (28 Oct 2026) | Yes | Yes | Yes, 1.1 (SR only) | Yes |
| OpenGL | None documented | No | No (community FSR **2.2** port exists) | Plain shader, portable | Not mentioned | GSR 1 shipped GLSL for OpenGL [Snippet] |
| Source | Closed binary | Signed DLLs only | Older versions open under MIT; check the SDK licence file | MIT | Closed binary | BSD 3-clause |

  Sources: [DLSS guide, 31 Mar 2026](https://raw.githubusercontent.com/NVIDIA/DLSS/main/doc/DLSS_Programming_Guide_Release.pdf); [GPUOpen FSR Upscaling](https://gpuopen.com/amd-fsr-upscaling/); [FidelityFX SDK 2.4](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK); [GamingOnLinux, 28 Oct 2026](https://www.gamingonlinux.com/2026/10/amd-fsr-sdk-2-4-is-out-with-fsr-upscaling-4-1-2-for-older-hardware-and-vulkan-support/); [FSR 1](https://gpuopen.com/fidelityfx-superresolution/); [XeSS-SR guide, Mar 2025](https://www.intel.com/content/www/us/en/developer/articles/technical/xess-sr-developer-guide.html); [XeSS README](https://raw.githubusercontent.com/intel/xess/main/README.md); [XeSS 3 closed source](https://phoronix.com/news/intel-xess-3-sdk-github) [Snippet]; [FSR2 OpenGL fork](https://github.com/JuanDiegoMontoya/FidelityFX-FSR2-OpenGL); [Snapdragon GSR](https://github.com/SnapdragonStudios/snapdragon-gsr); [Qualcomm GSR 1](https://www.qualcomm.com/news/onq/2023/04/introducing-snapdragon-game-super-resolution)

**Execution time, Performance mode (quarter of the pixels in)** [M-ven]

| Upscaler | GPU | 1080p out | 1440p out | 4K out |
|---|---|---|---|---|
| DLSS presets E, F (older CNN) | RTX 3060 | 0.60 ms | 0.98 | 2.08 |
| DLSS presets J, K (transformer) | RTX 3060 | 1.45 | 2.39 | 5.05 |
| DLSS preset M | RTX 3060 | 2.81 | 5.05 | 11.10 |
| DLSS preset L | RTX 3060 | 3.96 | 6.53 | 13.81 |
| DLSS J, K | RTX 4070 Ti | 0.56 | 0.91 | 1.97 |
| DLSS M | RTX 4070 Ti | 0.68 | 1.18 | 2.74 |
| FSR 4.1.2 (lightweight model) | Radeon 890M (integrated) | ~2.4 | ~4.2 | – |
| FSR 4.1.2 | RX 7600 | ~2.0 | – | – |
| FSR 2.2, Quality mode | RX 590 | 1.3 | – | 5.4 |
| FSR 1 (all modes, upper bound) | RTX 2060 Super / RX 5700 XT | – | ≤0.50 | ≤1.0 |

  Sources: [DLSS guide](https://raw.githubusercontent.com/NVIDIA/DLSS/main/doc/DLSS_Programming_Guide_Release.pdf) (command-line test with no renderer; the RTX 4050 and 4060 are not listed); [GPUOpen](https://gpuopen.com/amd-fsr-upscaling/); [FSR2 README](https://github.com/JuanDiegoMontoya/FidelityFX-FSR2-OpenGL); [FSR 1](https://gpuopen.com/fidelityfx-superresolution/)

- Memory at 1080p output: DLSS J/K 86 MB, L 114 MB, M 116 MB — [DLSS guide](https://raw.githubusercontent.com/NVIDIA/DLSS/main/doc/DLSS_Programming_Guide_Release.pdf). FSR 3.1 Quality 75 MB — [GPUOpen](https://gpuopen.com/manuals/fsr_sdk/techniques/super-resolution-upscaler/)
- AMD: FSR 3.1 is slightly slower than 3.0 in exchange for quality — [GPUOpen](https://gpuopen.com/manuals/fsr_sdk/techniques/super-resolution-upscaler/)
- Independent warning about weak GPUs: XeSS ran **slower than native** on a Ryzen 5700G's integrated graphics (XeSS 1 era, about 2022) [Snippet, M-ind] — [PC Gamer](https://www.pcgamer.com/intel-xess-5700g-performance)
- Independent quality poll: ComputerBase blind test, 4K, six games, over 1,000 voters, Feb 2026: DLSS 4.5 48.2%, native 24.0%, FSR 4 15% [Snippet]. A community poll, not a controlled study; XeSS not included — [TechPowerUp](https://www.techpowerup.com/346494/blind-testing-shows-gamers-prefer-nvidia-dlss-4-5-over-native-resolution-rendering-and-amd-fsr-4)

**Frame generation** — inserts invented frames between real ones
- AMD: best from at least 60 fps before generation; avoid below 30 [Snippet] — [GPUOpen](https://gpuopen.com/amd-fsr-framegeneration/). Intel: minimum 40, recommends 60 [Snippet] — [Digital Citizen](https://www.digitalcitizen.life/how-to-use-frame-generation-properly-in-pc-games/)
- It raises displayed frame rate but not responsiveness; input still follows the real frame rate [Snippet] — [TechSpot](https://www.techspot.com/article/3121-frame-gen-wont-fix-performance/)
- XeSS frame generation is not available for Vulkan [Snippet] — [Intel](https://www.intel.com/content/www/us/en/developer/topic-technology/gamedev/xess.html)

### Inferences
- **Dynamic resolution:** draw the 3D scene to a smaller viewport of a fixed-size target, then upscale; draw sprites, text and editor UI afterwards at full size. 1080p → 720p is 44% of the pixels. No new API features; needs GPU timestamps to steer it. On the UHD 770 start with bilinear or an FSR 1-style single pass.
- **Temporal upscalers need** motion vectors, camera jitter, depth, exposure and negative mip bias. That is most of a TAA. Textures have one mip level today, so mipmaps come first.
- **RTX 4050 estimate:** DLSS preset K at 1080p is likely 1–2 ms. This is a guess bracketed by the 4070 Ti and 3060 rows. It pays off only if the 3D pass costs clearly more than that.
- **Pixel-art textures** suit upscalers poorly: temporal history softens hard texel edges.
- **Integration path if wanted:** the FSR SDK on Vulkan covers all vendors with one integration; add DLSS later. OpenGL keeps spatial scaling only.
- **VRS** is low priority: limited to per-draw on Intel, and pixel-art or low-poly scenes have cheap shaders.
- **Frame generation:** skip.

### Gaps
- No measured FSR 3.1 or XeSS cost on UHD 770, and no DLSS cost on RTX 4050 Laptop.
- XeSS licence text was not confirmed. TechSpot and HotHardware DLSS 4.5 tests could not be opened.

---

## 6. Anti-aliasing cost and fit for pixel-art textures

### Takeaway
MSAA is the cleanest match: it smooths geometry edges and leaves texture interiors sharp. On the Intel GPU use CMAA2 or FXAA, or nothing. TAA handles shimmer best but blurs, which works against pixel art.

### Cited Findings

**Post-process AA cost** (ms, averaged over 4,800 frames, Lumberyard Bistro scene, Sept 2018) [M-ven: Intel, author of CMAA2] — [Intel](https://www.intel.com/content/www/us/en/developer/articles/technical/conservative-morphological-anti-aliasing-20.html)

| | GTX 1080, 1080p | GTX 1080, 4K | Vega 64, 1080p | NUC8i7HVK, 1080p | NUC6i7KYK (Intel integrated), 1080p |
|---|---|---|---|---|---|
| FXAA | 0.11 | 0.37 | 0.09 | 0.24 | 0.94 |
| CMAA2 | 0.15 | 0.38 | 0.10 | 0.22 | **0.73** |
| SMAA | 0.30 | 0.98 | 0.23 | 0.64 | 2.20 |

**MSAA cost**
- Quest (tiled mobile GPU), 4x: 2.65 → 3.15 ms (19%) with normal shaders; 10.45 → 11.50 ms (10%) with heavy ones [Snippet, M-ven] — [Meta](https://developers.meta.com/horizon/documentation/native/android/mobile-msaa-analysis/)
- Mali-G76 phone, 2168x1080, 60 fps: resolving as a separate step needs about 3.9 GB/s, vs about 0.5 GB/s when resolved at the end of the pass. Clear or don't-care on load, don't-care on store, resolve inside the pass, avoid `vkCmdResolveImage` [M-ven] — [Khronos Vulkan Samples](https://docs.vulkan.org/samples/latest/samples/performance/msaa/README.html)
- AMD: 4x or less where possible — [GPUOpen](https://gpuopen.com/learn/rdna-performance-guide/). Intel Xe-LP: prefers TAA or CMAA2 over MSAA, and minimal blending with MSAA — [Intel](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html)

**What each method fixes** (Godot docs, read Dec 2026) [Doc] — [Godot 3D anti-aliasing](https://docs.godotengine.org/en/stable/tutorials/3d/3d_antialiasing.html)

| | Cost | Geometry edges | Shiny shimmer | Alpha-tested edges | Blur / ghosting |
|---|---|---|---|---|---|
| MSAA | Medium | Yes | Some | Poor unless alpha-to-coverage is on | None |
| TAA | Medium | Yes | Yes | Yes | Some / yes |
| FXAA | Very low | Yes | Some | Yes | Moderate / none |
| SMAA 1x | Low | Yes | Some | Yes | Low / none |

- Same page: MSAA suits cartoon or low-reflectivity styles. On integrated graphics FXAA is usually the only viable option; 2x MSAA may work.

**Pixel-art textures in 3D**
- Nearest sampling shimmers at non-integer scale and plain bilinear smudges. The usual fix samples with bilinear but blends only across the texel boundary inside the pixel, using `fwidth` (April 2021) — [Joren Joestar](https://jorenjoestar.github.io/post/pixel_art_filtering)

### Inferences
- The engine magnifies with nearest and has one mip level, so distant pixel textures will shimmer whatever AA is used. Fix order: mipmaps → sharp-bilinear shader → MSAA for edges.
- FXAA and SMAA detect contrast edges, so they also soften the texel edges that pixel art wants kept. MSAA does not.
- [Local] Both GPUs support 1/2/4/8 samples.
- Needs: MSAA colour + depth targets and a resolve attachment in the shared API (dynamic rendering `resolveMode`; `glBlitNamedFramebuffer` on OpenGL). HDR resolve of very bright edges needs tonemap-weighted resolve or acceptance of some aliasing.
- CMAA2 needs compute and storage images; FXAA needs only a fragment shader.

### Gaps
- No modern desktop MSAA timing at 1080p, and no independent TAA pass cost. The AA table is from 2018 hardware.

---

## 7. Lighting: light culling, many-light sampling, image-based lighting, baked light, radiance cascades

### Takeaway
Tiled or clustered culling is proven on hardware close to this engine's low end: an older Intel integrated GPU handled 1,024 lights at 1080p in about 5.5 ms total. ReSTIR and MegaLights need ray tracing and a denoiser, so they are out. For the 2D side, radiance cascades are promising but take milliseconds even on a strong laptop GPU.

### Cited Findings

**Clustered lighting on Intel integrated graphics** [M-ind, closest match to the UHD 770] — Comet Lake-H GT2, 1080p, OpenGL 4.3, compute shaders, 12x12x24 clusters, Sponza, clustered **deferred**, undated — [daveh355](https://github.com/daveh355/clustered-shading)

| Lights (radius) | Build clusters | Assign lights | Shade |
|---|---|---|---|
| 512 (13.0) | 0.28 ms | 0.95 | 5.23 |
| 1,024 (7.0) | 0.27 | 1.50 | 3.71 |
| 2,048 (3.0) | 0.42 | 2.61 | 2.84 |
| 4,096 (2.0) | 0.29 | 5.15 | 3.28 |

**Z-binning** — sort lights by depth, and store a light range per depth slice plus a light bit mask per screen tile (much smaller than full 3D clusters) — [Drobot, SIGGRAPH 2017](https://www.advances.realtimerendering.com/s2017/2017_Sig_Improved_Culling_final.pdf) [M-ind, PS4, old]
- Opaque pass 9.00 → 7.65 ms (15%) in one scene; 5.7 → 4.6 ms (20%) combined with scalarisation in another. 256-light bit array, 1080p.
- An unshipped experiment caching shadow visibility in world space: 128 shadowed lights, 13 → 7 ms.

**Others**
- Original clustered shading paper, 2012: 17 ms vs 26 ms for tiled in the same scene [Snippet, old] — [Olsson et al.](https://www.cse.chalmers.se/~uffe/clustered_shading_preprint.pdf)
- Filament: 16 depth slices with a special first slice from 0.1 to 5 m, because plain exponential slicing wastes about half the slices near the camera. Light assignment can run on the CPU or in compute — [Filament](https://google.github.io/filament/Filament.md.html)

**Stochastic many-light sampling** — shade a few randomly chosen lights per pixel, then denoise

| Technique | Evidence | Source |
|---|---|---|
| ReSTIR DI | 3.4 million emissive triangles in under 50 ms per frame, at most 8 rays per pixel, July 2020 [M-ven research] | [NVIDIA Research](https://research.nvidia.com/publication/2020-07_spatiotemporal-reservoir-resampling-real-time-ray-tracing-dynamic-direct) |
| MegaLights (UE 5.9 docs) | Hardware ray tracing required; not on forward renderer, mobile or last-gen; noise, blur and ghosting with many overlapping lights | [Epic](https://dev.epicgames.com/documentation/en-us/unreal-engine/megalights-in-unreal-engine) |
| Stochastic tile-based lighting (HypeHype, Aug 2025) | No ray tracing needed, pixel shaders only. Table below [M-ind] | [SIGGRAPH 2025 notes](https://www.advances.realtimerendering.com/s2025/content/s2025_stb_lighting_v1.1_notes.pdf) |

HypeHype direct-lighting cost with 50 local lights in view:

| | Adreno 610 (745x360) | Adreno 830 (2256x1080) | RTX 4070 Laptop (3840x2259) |
|---|---|---|---|
| Sun only | 1.76 ms | 0.17 | 0.12 |
| Stochastic, 1 sample | 3.25 | 0.68 | 0.58 |
| Stochastic, 4 samples | 7.71 | 1.34 | 1.08 |

- HypeHype rejected ReSTIR as too bandwidth-heavy and incoherent for low-end devices — [same notes](https://www.advances.realtimerendering.com/s2025/content/s2025_stb_lighting_v1.1_notes.pdf)

**Image-based lighting (IBL)** — light from a captured environment — [Filament](https://google.github.io/filament/Filament.md.html)
- Diffuse: 2 or 3 bands of spherical harmonics (4 or 9 coefficients) replace a texture read.
- Specular: one read from a blurred cubemap (example: 256x256 with 9 mips) plus one from a small lookup table (RG16F), or an analytic approximation instead of the table.

**Real-time global illumination (GI)**
- idTech 8 GI total, August 2025 [M-ind engine team]: about 2.1 ms Xbox Series S (900p), 1.9 ms Series X (1440p), 2.05 ms PS5, 1.7 ms RTX 4080 (4K), before async savings of 0.4–0.5 ms. "Low spec" in that talk still means ray-tracing hardware — [Sousa, SIGGRAPH 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)

**Radiance cascades** — many short rays near the surface, few long rays far away, merged level by level; no noise, and cost independent of light count
- Holographic Radiance Cascades, 2D, May 2025: **1.85 ms at 512x512 and 7.67 ms at 1024x1024 on an RTX 3080 Laptop**, constant for a given size; output close to a 2D reference [M-ind, authors] — [arXiv 2505.02041](https://arxiv.org/abs/2505.02041)
- Limits: checkerboard artefacts with lights smaller than about 8x the probe spacing; memory grows with resolution x levels; low angular resolution, so no sharp reflections (third-party summary) — [Emergent Mind](https://www.emergentmind.com/papers/2505.02041)
- Implementation used LuisaCompute (a CUDA abstraction), not a graphics API [Snippet] — [arXiv](https://arxiv.org/pdf/2505.02041)
- 3D version: Split Radiance Cascades, July 2026, revised Oct 2026, stores sparse world-space probes in a hash map and traces rays. The abstract gives no timings — [arXiv 2607.20384](https://arxiv.org/abs/2607.20384)
- An early community report of 0.3 ms per frame on a GTX 970 for a demo; scene and resolution not stated, low reliability [Snippet] — [80.lv](https://80.lv/articles/radiance-cascades-new-approach-to-calculating-global-illumination)
- SIGGRAPH 2026 "Advances" course topics were path-tracing caches, variable-rate ray tracing, console ML upscaling, volumetrics, and adaptive tessellation. The page lists no new low-end lighting technique — [course page](https://advances.realtimerendering.com/s2026/index.html)

### Inferences

| Technique | Complexity | Needs | Verdict |
|---|---|---|---|
| Fixed list, 8–16 lights per object or per scene | Low | Uniform buffer | First step |
| Tile bit masks + z-bins, filled on CPU | Medium | Uniform buffer only | **Good second step**; avoids compute |
| Clusters filled in compute | Medium–high | Storage buffers + compute in shared API | Only if lights exceed about 64–256 |
| Stochastic tile lighting | High | Temporal filter | Watch; not needed |
| ReSTIR / MegaLights | Very high | Ray query + denoiser; **impossible on UHD 770** | Skip |
| Baked lightmaps | Medium (tooling, second UV set) | BC6H/BC7 textures | Cheapest at runtime for static scenes; slow to author. An existing baker is better than writing one |
| Spherical-harmonic ambient + one reflection cubemap | Low–medium | Cubemap + mips | Good value |
| 2D radiance cascades | High | Compute, or many fragment passes | Optional high-quality mode for 2D |

- **Size check for CPU-filled tiles:** 1080p in 32-pixel tiles is 60 x 34 = 2,040 tiles. A 64-light mask is 8 bytes, so 16,320 bytes, which fits the 16 KB minimum uniform-buffer size. That means a many-light path without adding storage buffers.
- **2D cascade scaling:** extrapolating 7.67 ms for about 1 million pixels gives about 15 ms at 1080p and about 4 ms at half resolution on an RTX 3080 Laptop. A 4050 would be slower. Half resolution or lower is the only realistic setting; UHD 770 is not realistic. The existing 2D lights stay the default.

### Gaps
- No Forward+ (rather than deferred) numbers on Intel graphics. No MegaLights millisecond table could be read (file too large).
- No reliable OpenGL or integrated-GPU timing for 2D radiance cascades. The Chalmers thesis (2025) could not be opened.

---

## 8. Shadows: cascades, caching, atlases, virtual shadow maps, ray-query shadows

### Takeaway
Use 3–4 cascades for the sun and an atlas for local lights, and redraw static scenery only when something changes. Virtual shadow maps depend on very fine-grained geometry culling. Ray-query shadows can beat cascades on RTX parts in some scenes, but the Intel GPU has no ray tracing.

### Cited Findings

**Cascaded shadow maps (CSM) and caching** — several shadow textures, each covering a larger area around the camera
- Insomniac (SIGGRAPH 2012): keep static geometry in a cached map, scroll it as the camera moves, and draw only new edges. Claimed to avoid about 70% of static geometry in the cascades. No ms figures [Snippet, old] — [Acton](https://advances.realtimerendering.com/s2012/insomniac/Acton-CSM_Scrolling(Siggraph2012).pdf)
- Cyberpunk 2077 (SIGGRAPH 2021; no ms figures given): **local-light** shadow maps are split into static and dynamic slices, with a per-frame update limit that varies by platform. Rough "distant shadows" covering the whole map take several frames to render and refresh every few seconds. Sun cascades are chosen by distance interval, because map-based selection drew many objects needlessly — [CD Projekt Red](https://history.siggraph.org/wp-content/uploads/2022/06/2021-Talks-Dybisz_Shadows-Optimizations-in-Cyberpunk-2077.pdf)
- CryEngine 3: cached cascades cost no draw calls after setup, but moving objects do not update them [Snippet] — [CryEngine docs](https://cryengine.com/docs/static/engines/cryengine-3/categories/1114113/pages/21267738)
- HypeHype (2025): static shadow maps redrawn only when the light or resolution changes. Dynamic ones go through a priority queue, spread over frames. Shadow terms computed once per 2x2 pixels: 0.14–0.15 ms at 3840x2259 on RTX 4070 Laptop, 0.49–0.57 ms at 745x360 on Adreno 610 [M-ind] — [SIGGRAPH 2025 notes](https://www.advances.realtimerendering.com/s2025/content/s2025_stb_lighting_v1.1_notes.pdf)
- AMD: clear all slices of a depth array together, to exactly 0 or 1, to get fast clears ("~100x faster than normal") — [GPUOpen](https://gpuopen.com/learn/rdna-performance-guide/)

**Virtual shadow maps (VSM)** — one huge shadow map split into 128x128 pages, only visible pages drawn and cached
- Epic says VSMs are designed around Nanite and likely a poor fit without it [Snippet] — [Epic docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/virtual-shadow-maps-in-unreal-engine)
- Fortnite Chapter 4: moving foliage and a moving sun undercut caching, so uncached speed became the priority. Large non-Nanite objects were a major problem [Snippet] — [Epic tech blog](https://www.unrealengine.com/en-US/tech-blog/virtual-shadow-maps-in-fortnite-battle-royale-chapter-4)
- A hobby engine implemented the same idea as sparse clipmaps; no timings [Snippet] — [StratusGFX](https://ktstephano.github.io/rendering/stratusgfx/svsm)

**Ray-traced shadows** — trace a ray from each pixel to the light [M-ind, RTX 2080 Ti, 1080p, 2019, old] — [Ray Tracing Gems ch. 13](https://boksajak.github.io/files/RTG1_RayTracedShadows.pdf)
- With four lights, ray-traced hard shadows beat shadow maps by about 40% (triangle-heavy interior) and 60% (exterior needing all four cascades).
- With one point light in interiors, shadow maps were about twice as fast.
- Soft shadows cost 2–3x hard ones: 2.7 ms adaptive (0–5 samples), 3.6 ms naive, in the lead example. Moving casters were a known limitation.
- Vendor claim from 2015 (Imagination): about half the GPU cycles of cascades [M-ven, old] [Snippet] — [Imagination](https://blog.imaginationtech.com/implementing-fast-ray-traced-soft-shadows-in-a-game-engine/)

### Inferences

| Technique | Complexity | Needs (Vulkan / OpenGL) | Verdict |
|---|---|---|---|
| 3–4 cascades, 2048², 3x3 or 5x5 filter with hardware comparison | Medium | Depth array textures + comparison samplers; both APIs core | **Yes** |
| Static / dynamic split, far cascades every 2–4 frames | Medium | Depth copy | **Yes, second** |
| Atlas for spot and point lights with a per-frame update budget | Medium | One large depth texture + viewports | Yes, when local shadows arrive |
| Virtual shadow maps | Very high | Sparse images or indirection, GPU-driven culling, atomics | Skip |
| Ray-query sun shadow | High: acceleration structures, denoiser | `VK_KHR_ray_query`; no OpenGL; not on UHD 770 | Later, as an optional RTX setting |
| Blob shadow under characters | Low | None | Good Intel fallback |

- Snap cascades to whole texels to stop shimmer; caching requires this anyway.
- Shadow passes are vertex-heavy and pixel-light: use position-only vertex streams, no fragment shader for opaque casters, a coarser LOD, and per-cascade frustum culling. None of that culling exists yet, so culling comes first.
- Low-tier settings: 2 cascades at 1024² and a shorter shadow distance on Intel.
- Start with D32 or D16 for shadow maps and measure. AMD's note says D16 is not a guaranteed win. Local support is fine for both.

### Gaps
- No published milliseconds for cached vs uncached cascades. No ray-query shadow timing on an RTX 4050 Laptop.

---

## 9. HDR formats, tonemapping, compute vs pixel post, bloom

### Takeaway
`R11G11B10F` needs half the memory and bandwidth of `RGBA16F` and renders, blends and filters on both development GPUs. Its costs are slight colour shifts, some banding and no alpha channel. Bloom should use a downsample/upsample chain: Arm measured 2.8 ms for the dual filter against 23.5 ms for a 5x5 Gaussian chain on the same 1080p mobile test.

### Cited Findings

**Render-target format**

| | RGBA8 | R11G11B10F | RGB9E5 | RGBA16F |
|---|---|---|---|---|
| Bytes per pixel | 4 | 4 | 4 | 8 |
| Alpha | Yes | **No** | No | Yes |
| Negative values | No | No | No | Yes |
| Mantissa bits (R/G/B) | – | 6/6/5 | 9 shared exponent | 10 |
| [Local] render + blend, both GPUs | Yes | **Yes** (also storage image) | **No, sampling only** | Yes |

- Precision and halved bandwidth figures; yellow/blue hue shifts and banding visible on smooth gradients (April 2017) — [Bart Wronski](https://bartwronski.com/2017/04/02/small-float-formats-r11g11b10f-precision/)
- idTech 8 avoids R11G11B10F for its **GI upscale** because of green/yellow shift, banding and "no pure white". It uses RGB9E5 where hardware fully supports it, otherwise RGBA16F. Dither can hide banding (Aug 2025) — [Sousa, SIGGRAPH 2025](https://www.advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
- Godot ships three levels: RGBA8 (Compatibility), RGB10A2 (Mobile), RGBA16F (Forward+) — [Godot docs](https://docs.godotengine.org/en/stable/tutorials/rendering/renderers.html)
- AMD: write all colour channels (partial writes disable compression), minimise pixel output size, avoid storage usage and mutable formats on render targets — [GPUOpen](https://gpuopen.com/learn/rdna-performance-guide/)
- Intel: as few targets as possible, no unnecessary channels or precision, no storage flag on images never used that way — [Intel](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html)

**Bloom** — blur the bright parts and add them back
- Blur cost on Mali-T760 MP8, August 2015 [M-ven Arm, old, mobile] — [Bjørge, SIGGRAPH 2015](https://community.arm.com/cfs-file/__key/communityserver-blogs-components-weblogfiles/00-00-00-20-66/siggraph2015_2D00_mmg_2D00_marius_2D00_notes.pdf)

| | Gaussian | Box | 5x5 Gaussian, down/up chain | Kawase | **Dual filter** |
|---|---|---|---|---|---|
| 1080p | 41.9 ms | 21.4 | 23.5 | 4.5 | **2.8** |
| 720p | 19.2 | 9.9 | 7.0 | 2.8 | **1.7** |

- The dual filter used about 7% of the bandwidth of the linear-sampled Gaussian. Quality was close to the reference; a naive mip-chain blur was blocky and flickered on small bright points — [same notes](https://community.arm.com/cfs-file/__key/communityserver-blogs-components-weblogfiles/00-00-00-20-66/siggraph2015_2D00_mmg_2D00_marius_2D00_notes.pdf)
- The 13-tap downsample (Jimenez, SIGGRAPH 2014) is used by Unity and Blender EEVEE and is tuned for temporal stability. The dual filter uses fewer reads with similar looks [Snippet] — [FrostKiwi](https://blog.frost.kiwi/dual-kawase/)
- 2026 mobile comparison: mip-chain bloom 10.29 ms, Kawase + HDR 11.49 ms, separable Gaussian 14.12 ms mean **frame** time [Snippet, M-ind] — [ETASR](https://etasr.com/index.php/ETASR/article/download/19101/6940)
- One game studio saw little gain, because its Gaussian was already run at reduced size [Snippet] — [Arm](https://developer.arm.com/community/arm-community-blogs/b/mobile-graphics-and-gaming-blog/posts/post-processing-effects-on-mobile-optimization-and-alternatives)

### Inferences
- **Bandwidth arithmetic:** one full-screen write at 1080p, 60 fps is 0.50 GB/s at 4 bytes per pixel and 1.0 GB/s at 8. Blending adds a read. With 4x MSAA multiply by up to 4 before compression. The UHD 770 shares system memory with the CPU, so this matters far more there than on the 4050.
- **Recommendation:** scene colour `B10G11R11` by default, `RGBA16F` as the "high" option and wherever alpha is needed (editor viewport compositing, layered sprites). Dither (blue noise) in the final 8-bit write. Bloom chain in `B10G11R11` from half resolution down. Test sprite gradients for hue shift.
- RGB9E5 is ruled out as a render target on both machines.
- **Merge passes:** tonemap, colour grading, bloom composite, vignette and dither fit one full-screen shader. Each separate full-screen pass repeats the read and write.
- **Tonemapping** is a few arithmetic operations per pixel. An added full-screen pass costs more than the curve does.
- **Compute vs pixel:** keep pixel shaders for now. The shared API has no compute, the reported gain is about 2%, and pixel shaders keep render-target compression. Compute becomes attractive for wide blurs with shared memory and for async work.
- **Needs:** format enum additions only. `GL_R11F_G11F_B10F` is core in OpenGL.

### Gaps
- No direct R11G11B10F vs RGBA16F frame-time test was found on any GPU. The advantage is by byte count, so measure it on the UHD 770.
- No measured desktop cost for tonemapping. Bloom numbers are from old or mobile GPUs.
