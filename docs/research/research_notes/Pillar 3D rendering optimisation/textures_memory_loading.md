# Textures, GPU memory and asset loading

Research date: 22 December 2026. Every claim carries its source date where one was given.

**Evidence tags**
- [S] = specification, registry or official documentation.
- [V] = vendor or author claim about their own product.
- [I] = independent measurement.
- [L] = measured or read locally on the development machine for these notes (no URL exists).
- [X] = taken from a search-engine extract; the page itself was not opened or blocked automated reading. Treat as weaker.

**Local measurement method [L].** A throw-away script (kept outside the repository) decoded the project's own PNG files and counted colours per 4x4 block. It covered 182 unique images and skipped 16 (large files, or PNG types the script could not read). BC1 error came from a *simple* encoder that tries pairs of colours present in the block. A production encoder will do somewhat better, so read the BC1 error figures as pessimistic.

---

## 1. Block compression: which format for what, and where does "4-bit colour" really apply?

### Takeaway
Block compression is the biggest texture win for 3D materials: BC7 or BC5 use a quarter of RGBA8's memory and BC1 or BC4 use an eighth. It is the wrong tool for the project's small pixel-art sprites, which would look visibly worse and total under 2 MB anyway. "4 bits per pixel" is real for BC1 and BC4 only; BC7 is 8 bits per pixel.

### Cited Findings

**What it is.** The GPU stores each 4x4 pixel block in a fixed 8 or 16 bytes and decodes it inside the texture unit. The texture stays compressed in GPU memory, unlike PNG or JPEG, which must be fully unpacked first.

**Format table** (bits per pixel, channels and uses from [Nathan Reed, "Understanding BCn"](https://www.reedbeta.com/blog/understanding-bcn-texture-compression-formats/) [I])

| Format | Bits per pixel | Versus RGBA8 | Channels | Use |
|---|---|---|---|---|
| RGBA8 | 32 | 1x | RGBA | Pixel art, UI |
| RGBA4444 / RGB565 | 16 | 2x smaller | RGBA / RGB | Rarely worth it (see below) |
| BC1 | **4** | 8x smaller | RGB, optional 1-bit alpha; 5:6:5 end colours | Low-priority colour, distant props |
| BC3 | 8 | 4x smaller | BC1 colour + BC4 alpha | Legacy colour + smooth alpha |
| BC4 | **4** | 8x smaller | One channel | Height, roughness, AO, masks |
| BC5 | 8 | 4x smaller | Two independent channels | Tangent-space normals (rebuild Z in the shader) |
| BC6H | 8 | 8x smaller than RGBA16F | RGB half float | HDR sky, reflection probes |
| BC7 | 8 | 4x smaller | RGB or RGBA | Main colour, packed masks |

- BC1 cannot represent smooth gradients well because its end colours are 5:6:5, giving banding and green tints. BC7 handled the same gradient "extremely well" — [Nathan Reed](https://www.reedbeta.com/blog/understanding-bcn-texture-compression-formats/)
- BC5 keeps more normal-map fidelity than BC1 because each channel has its own end points, but costs twice BC1's memory — [Nathan Reed](https://www.reedbeta.com/blog/understanding-bcn-texture-compression-formats/)
- BC6H is the only BCn format that stores HDR natively — [Nathan Reed](https://www.reedbeta.com/blog/understanding-bcn-texture-compression-formats/)
- Typical quality, December 2020 [I]: BC7 above 42 dB, BC1/BC3 in the 35–40 dB range (luma PSNR; higher is better) — [Aras Pranckevičius](https://aras-p.info/blog/2020/12/08/Texture-Compression-in-2020/). Formats are fixed, so the quality bands still hold; encoder rankings may not.
- The author of the newest fast BC7 encoder says BC1's remaining advantages are 4 bpp memory and better texture-cache use, and that BC3 still separates alpha more predictably than BC7 [V] — [Basis Universal wiki](https://github.com/BinomialLLC/basis_universal/wiki/Transcoder-Internals-Analytical-Real-Time-Encoders-and-Transcoders)

**Memory arithmetic** (calculated from bits per pixel; a full mip chain adds one third)

| Texture | RGBA8 | RGBA8 + mips | BC7/BC5/BC3/BC6H + mips | BC1/BC4 + mips | 16-bit + mips |
|---|---|---|---|---|---|
| 1024² | 4 MiB | 5.33 | 1.33 | 0.67 | 2.67 |
| 2048² | 16 MiB | 21.33 | 5.33 | 2.67 | 10.67 |
| 4096² | 64 MiB | 85.33 | 21.33 | 10.67 | 42.67 |

One 2K material (colour + normal + packed roughness/metal/AO, with mips):
- RGBA8 x3 = 64 MiB. A 2 GiB texture budget holds 32 of them.
- BC7 + BC5 + BC7 = 16 MiB. The same budget holds 128.
- BC1 + BC5 + BC1 = 10.67 MiB. The same budget holds 192.

**API support**

- OpenGL: BC7 and BC6H (BPTC) are core since 4.2; BC4 and BC5 (RGTC) are core since 3.0. BC1–BC3 (S3TC) are **still only an extension**, never core [S] — [Khronos gl.xml registry](https://raw.githubusercontent.com/KhronosGroup/OpenGL-Registry/main/xml/gl.xml)
- The S3TC extension text (v1.6, 2013) still carries an old patent warning [S] — [EXT_texture_compression_s3tc](https://registry.khronos.org/OpenGL/extensions/EXT/EXT_texture_compression_s3tc.txt). The patent expired on 16 March 2018 — [Godot, 2020](https://godotengine.org/article/betsy-gpu-texture-compressor/)
- sRGB versions of BC1–BC3 need a second extension, `EXT_texture_sRGB` [S] — [Khronos](https://raw.githubusercontent.com/KhronosGroup/OpenGL-Registry/main/extensions/EXT/EXT_texture_sRGB.txt)
- Vulkan: one feature flag, `textureCompressionBC`, covers all BC1–BC7 formats including sRGB, and guarantees sampling, linear filtering and use as a blit *source* [S] — [Vulkan features chapter](https://raw.githubusercontent.com/KhronosGroup/Vulkan-Docs/main/chapters/features.adoc)
- Both local GPUs report `textureCompressionBC = true`. BC1, BC6H and BC7 can be sampled, filtered and host-copied on both, but cannot be a blit destination or colour attachment on either [L]. So mips for BC textures must be made *before* compression.
- Desktop ASTC is not an option here: the Intel UHD 770 has it, the RTX 4050 does not [L].

**16-bit uncompressed colour (RGBA4444, RGB565)**

- 16 bpp is *larger* than BC7 (8 bpp) and BC1 (4 bpp).
- Vulkan does not guarantee `R4G4B4A4`; it guarantees `B4G4R4A4`, `R5G6B5` and `A1R5G5B5` for sampling [S] — [Vulkan formats chapter](https://raw.githubusercontent.com/KhronosGroup/Vulkan-Docs/main/chapters/formats.adoc). Both local GPUs do support sampling and filtering for `R4G4B4A4`, `B4G4R4A4`, `A4R4G4B4` and `R5G6B5` [L].
- OpenGL: `GL_RGBA4` is core since 1.1, `GL_RGB565` since 4.1 [S] — [gl.xml](https://raw.githubusercontent.com/KhronosGroup/OpenGL-Registry/main/xml/gl.xml)
- On the project's own sprites, median error without dithering: RGBA4444 = 36.0 dB, RGB565 = 43.1 dB [L].

**Pixel art: what happens to this project's own sprites [L]**

- 162 of the 182 images are 256x256 or smaller. 80 are 56x56 and 78 are 48x48.
- Those 158 sprites total about **1.6 MiB** as RGBA8. BC7 would save about 1.2 MiB in total.
- Simple BC1 on the 162 small sprites: median **26.7 dB**. A median of 57% of non-empty blocks had a channel error above 8/255, and 22% above 32/255. That is visible damage.
- The six largest images compress well (about 40 dB) because over 80% of their blocks are one flat colour. **Averaging all pixels together hides the sprite problem** (39.3 dB overall), so judge per image.
- Only 2 of 182 images use partial alpha, so 1-bit alpha would cover nearly all of them.
- 20 images have a size that is not a multiple of 4. BC blocks need padding there.
- Unique colours per image: 6 have 16 or fewer, 156 have 17–256, 20 have more than 256.

**Lossless options for pixel art**

| Option | GPU bits per pixel | Quality | Cost |
|---|---|---|---|
| RGBA8 (now) | 32 | Exact | None |
| 8-bit palette index + 256-entry palette | 8 + 1 KiB | Exact for up to 256 colours | One extra lookup; no hardware linear filtering or mipmaps |
| 4-bit palette index | 4 + 64 B | Exact for up to 16 colours | Same, plus unpacking two pixels per byte |

Another engine's documentation likewise tells users to leave pixel art uncompressed [X] — [Resonite wiki](https://wiki.resonite.com/Texture_Compression_Formats)

### Inferences
- Recommended defaults: colour = BC7 sRGB; normals = BC5; packed roughness/metal/AO = BC7 linear (or BC1 when memory is tight); single masks = BC4; HDR sky = BC6H; sprites and UI = RGBA8.
- The user's "turn colour to 4 bits" idea maps to BC1/BC4 on 3D materials. It should not become RGBA4444, which is both bigger than BC7 and lower quality.
- A palette is worth building only for a *feature* (recolouring characters), not for memory at this asset size.
- The engine needs new texture formats in the shared API, plus separate sRGB and linear versions. Today it has RGBA8 only.

### Gaps
- No BC7 encoder was run on the sprites, so BC7's error on this pixel art is unmeasured. No source for a lossless, palette-aware BC7 encoder was found.
- No published measurement of BC versus RGBA8 frame time on either local GPU was found. The memory saving is certain; the speed gain needs an in-engine test.

---

## 2. Containers, encoders, supercompression

### Takeaway
Cook PNG to BC7/BC5/BC4 once, offline, store it in KTX2 or a simple custom file with Zstd or LZ4, and upload it directly. For a Windows-only engine, Basis Universal's cross-device transcoding is unnecessary, though its open-source encoders are useful.

### Cited Findings

**Containers**
- KTX2: Khronos standard; specification revision 4 approved 19 February 2025. Supercompression schemes are BasisLZ, Zstandard and ZLIB, applied separately per mip level so levels can be streamed individually [S] — [KTX2 spec](https://registry.khronos.org/KTX/specs/2.0/ktxspec.v2.html)
- The same spec warns that Zstd is "generally ineffective" on block-compressed data unless it was conditioned first, for example by RDO [S] — [KTX2 spec](https://registry.khronos.org/KTX/specs/2.0/ktxspec.v2.html)
- KTX-Software: latest stable is v4.4.2 (4 October 2025). Version 5.0.0 is at release candidate 2 (17 August 2026), adds UASTC HDR and has a small incompatible API change [S] — [GitHub releases](https://github.com/KhronosGroup/KTX-Software/releases)
- Khronos has a tutorial that replaces PNG + stb_image with KTX2 in a Vulkan loader [S] — [Vulkan tutorial](https://docs.vulkan.org/tutorial/latest/15_GLTF_KTX2_Migration.html)

**Basis Universal** (Apache 2.0) — [README](https://github.com/BinomialLLC/basis_universal), [release notes](https://github.com/BinomialLLC/basis_universal/wiki/Release-Notes) [V]

| Mode | On disk | In GPU memory after transcoding |
|---|---|---|
| ETC1S | about 0.3–3 bpp, low/medium quality | BC1 = 4 bpp, BC7 = 8 bpp |
| UASTC LDR 4x4 | 8 bpp before Zstd | BC7, 8 bpp |
| XUASTC LDR (v2.0, 19 Jan 2026) | about 0.3–5.7 bpp; 4x4 typically about 2.25 | BC7, 8 bpp |
| XUBC7 (v2.5, 1 Jul 2026) | Lossless or lossy BC7 | BC7, 8 bpp |
| UASTC HDR 4x4 / 6x6 | 8 bpp / about 1.75–3 bpp intermediate | BC6H, 8 bpp |

- These save **disk and download size, not GPU memory**. After transcoding, memory is the normal BC size.
- XUASTC LDR and UASTC HDR 6x6i use new KTX2 scheme numbers 4 and 5 [V] — [release notes](https://github.com/BinomialLLC/basis_universal/wiki/Release-Notes). Published KTX2 revision 4 lists 4 and above as reserved [S] — [KTX2 spec](https://registry.khronos.org/KTX/specs/2.0/ktxspec.v2.html). So general KTX2 readers may not open them yet.

**Encoders**

| Encoder | Licence and status | Speed / quality evidence |
|---|---|---|
| bc7e (ISPC, CPU) | Apache 2.0 | "Clear winner" for BC7 in 2020 [I] — [Aras P.](https://aras-p.info/blog/2020/12/08/Texture-Compression-in-2020/). 2–3x faster than ispc_texcomp at equal quality [V] — [repo](https://github.com/BinomialLLC/bc7e) |
| bc7f (CPU, in Basis Universal) | Apache 2.0, January 2026 | Several times faster than bc7e level 1 without SIMD, slightly lower PSNR; no published Mpix/s [V] — [wiki](https://github.com/BinomialLLC/basis_universal/wiki/Transcoder-Internals-Analytical-Real-Time-Encoders-and-Transcoders) |
| bc7enc_rdo (CPU, BC1–7) | Open source | RDO shrinks compressed files 10–50% [V] — [repo](https://github.com/richgel999/bc7enc_rdo) |
| ISPCTextureCompressor (Intel) | MIT, **archived** (last push September 2024) | BC1/BC3 averaged 654 Mpix/s in 2020 [I] — [repo](https://github.com/GameTechDev/ISPCTextureCompressor), [Aras P.](https://aras-p.info/blog/2020/12/08/Texture-Compression-in-2020/) |
| Compressonator (AMD) | v4.6.0, 20 October 2026, mostly security hardening; previous release January 2024 | No current benchmark found — [releases](https://github.com/GPUOpen-Tools/compressonator/releases) |
| NVIDIA Texture Tools 3 | Proprietary SDK | CUDA for BC4–BC7, CPU fallback; no speed figures published [V] — [NVIDIA](https://developer.nvidia.com/gpu-accelerated-texture-compression) |
| Betsy (GPU, GLSL compute) | Work in progress, last push 2022 | BC1, 25 images at 2048 wide: 4.87 s versus 85.07 s for nvcompress on one CPU thread, 1.34 s versus 16.17 s multithreaded [V, 2020, GPU listed as "Radeon HD 560 2GB", CPU i7-7700] — [Godot](https://godotengine.org/article/betsy-gpu-texture-compressor/). Covers BC1, 3, 4, 5, 6 but **not BC7** |
| Spark (GPU) | Commercial; free tier under $100K lifetime revenue | 1024² in about 1 ms on a budget phone [V, June 2026] — [Ludicon](https://www.ludicon.com/castano/blog/2026/06/spark-for-unity/) |

- 2020 speeds at high quality [I]: BC7 above 45 dB ran at 10–20 Mpix/s; many BC1/BC3 options exceeded 100 Mpix/s. Hardware: 2018 MacBook Pro, 6-core Core i9 at 2.9 GHz, all threads — [Aras P.](https://aras-p.info/blog/2020/12/08/Texture-Compression-in-2020/). Six years old; newer encoders are faster.

**RDO (rate-distortion optimisation).** The encoder accepts slightly worse blocks that repeat earlier bytes, so Zstd or Deflate packs them smaller. GPU memory does not change.
- Example, February 2021, one photo, Deflate [V]: plain BC7 stored at 7.69 bits/pixel (almost no gain from Deflate); reduced-entropy mode 7.18; RDO at lambda 0.5 = 6.44 — [Rich Geldreich](https://richg42.blogspot.com/2021/02/how-to-use-bc7encrdo.html)
- Microsoft's Game Asset Conditioning Library (GACL) 1.2.0, MIT, 6 November 2026: lossless byte shuffle gives up to about 10% over Zstd alone; lossy block merging (BLER) gives up to 50% at 40 dB or better; "savings can vary widely" [V] — [GACL README](https://github.com/microsoft/Game-Asset-Conditioning-Library)

**General-purpose decompression speed** (one thread, Core i7-9700K, general test files, not textures) — [Zstd README](https://github.com/facebook/zstd), [LZ4 README](https://github.com/lz4/lz4) [V]

| Codec | Ratio | Decompress |
|---|---|---|
| LZ4 1.11.1 | 2.11 | 5060 MB/s |
| LZ4 HC -9 | 2.72 | 4970 MB/s |
| Zstd 1.5.7 -1 | 2.90 | 1570 MB/s |
| zlib -6 (PNG's family) | 3.11 | 413 MB/s |

### Inferences
- Cooking estimate at the 2020 rate of 10–20 Mpix/s: a 2K texture with mips (5.6 Mpix) takes about 0.3–0.6 s, once. That is fine for a cooker but too slow on every load.
- Suggested tool choice: Basis Universal's encoder library or bc7enc_rdo for the cooker; both are open source and CPU-only, so the cooker works on any machine.
- Start with no supercompression or LZ4; add Zstd and RDO only when download size matters.

### Gaps
- bc7f, NVTT 3 and Compressonator have no current independent speed benchmark that I could find.
- NVTT 3's redistribution terms were not confirmed; read its licence before shipping the DLL.

---

## 3. Neural texture compression

### Takeaway
Real and improving, but not practical for this engine now. The shipping-friendly mode only saves disk space, and the VRAM-saving mode costs about 0.7–0.85 ms at 1080p on a faster laptop GPU, needs noise-hiding temporal anti-aliasing, and has no usable hardware path on the Intel iGPU.

### Cited Findings

**What it is.** All textures of one material (up to 16 channels) are squeezed into a small data grid plus a tiny neural network. Pixels are rebuilt by running the network, either at load time (then stored as BC) or in the shader at every sample.

**NVIDIA RTXNTC** — [README](https://github.com/NVIDIA-RTX/RTXNTC), [releases](https://github.com/NVIDIA-RTX/RTXNTC/releases) [V]
- Status: v0.10.1, still **beta**, 4 November 2026. Licence: NVIDIA RTX SDKs licence (proprietary, with distribution conditions).
- One 2K material, no mips: raw 32 MB; BCn 12 MB; NTC-on-Load 2.5 MB on disk but **12 MB in VRAM**; NTC-on-Sample 2.5 MB in both. About 5 bits per texel for the whole material versus 24 for BCn.
- On-Sample recommended GPU: RTX 4000 series or newer. Other Shader Model 6 GPUs are "functional but very slow".
- Vulkan path: Vulkan 1.3 + `VK_NV_cooperative_vector`, driver 570 or newer. The DirectX 12 path says "DO NOT SHIP ANY PRODUCTS USING IT".
- The decoder returns one unfiltered texel, so filtering needs random (stochastic) sampling plus temporal clean-up.
- v0.9.0 (10 December 2025) shrank the network for speed at about 0.25 dB quality cost, so older timings are out of date.

**Independent timing** [I], Tom's Hardware, 11 April 2026, Intel Sponza sample, driver 590.26 — [article](https://www.tomshardware.com/pc-components/gpus/benchmarking-nvidias-rtx-neural-texture-compression-tech-that-can-reduce-vram-usage-by-over-80-percent)

| GPU | Resolution | Added cost of On-Sample versus BCn |
|---|---|---|
| RTX 5070 | 1440p | 0.50–0.70 ms |
| RTX 5070 | 4K | about 1.20 ms |
| RTX 5060 | 1080p | 0.60–0.70 ms |
| RTX 5060 | 4K | approaching 2 ms |
| **RTX 4060 Laptop** | 1080p | **0.70–0.85 ms** |

- Texture memory fell 85% versus On-Load. Without anti-aliasing the image is noisy; TAA does not fully clean it, DLSS does — same article.
- The mode that decodes only visible tiles (On-Feedback) is DirectX 12 only, because Vulkan has no sampler feedback — same article.

**Intel TSNC**
- v1.0.0 released 3 December 2026 — [releases](https://github.com/intel/tsnc/releases). MIT licence — [repository](https://github.com/intel/tsnc)
- Three 4K textures: 192 MB raw, 40 MB as BC, 20 MB "High", 10.63 MB "Low" [V] — [Intel](https://www.intel.com/content/www/us/en/developer/topic-technology/gamedev/tsnc.html). Against BC that is 2x and 3.8x, not the headline 18x.
- DirectX 12 / HLSL only. Hardware path needs Intel XMX units or another vendor's matrix hardware — [Intel](https://www.intel.com/content/www/us/en/developer/topic-technology/gamedev/tsnc.html)
- 0.194 ns per pixel with XMX and 0.661 ns without, on a Panther Lake B390 iGPU at 1080p [V, X] — [TechPowerUp, 6 April 2026](https://www.techpowerup.com/348013/intel-texture-set-neural-compression-shrinks-textures-by-up-to-18x-with-minimal-quality-loss). Multiplied out, that is about 0.40 ms and 1.37 ms per 1080p frame.

**AMD and academic**
- AMD Neural Texture Block Compression (2024): predicts BC1/BC4 blocks; up to 70% less *storage*, no VRAM saving [V, X] — [WCCFtech](https://wccftech.com/amd-ntbc-neural-texture-block-compression-shrinks-storage-footprint-by-70/). No public AMD SDK was found.
- Neural data stored in BC textures, so hardware filtering still works: nine-channel 4K material in 28 MB, 0.55 ms at 1080p on Intel Arc B580 [paper, 6 June 2025] — [arXiv 2506.06040](https://arxiv.org/abs/2506.06040)
- AF-NTC, 9 November 2026: adds anisotropic filtering. At a quarter of BC7's size it beats BC7 *without* anisotropic filtering by 1.3–7.6 dB, but is 0–3.4 dB below BC7 *with* it — [arXiv 2611.12650](https://arxiv.org/abs/2611.12650)

**Cooperative vectors** (shader instructions that use the GPU's matrix hardware)
- `VK_EXT_cooperative_vector` now exists as a ratified cross-vendor extension and replaces the NVIDIA-only one [S] — [vk.xml](https://raw.githubusercontent.com/KhronosGroup/Vulkan-Docs/main/xml/vk.xml)
- The local RTX 4050 driver (617.71) exposes only the `NV` version, not the `EXT` one. The UHD 770 exposes neither [L].

### Inferences
- The RTX 4050 Laptop is in NVIDIA's recommended generation but slower than the 4060 Laptop tested, so expect at least 0.7–0.85 ms at 1080p. Not measured.
- Revisit when three things are true: VRAM is a proven limit, the engine has temporal anti-aliasing, and `VK_EXT_cooperative_vector` is common in drivers.
- OpenGL 4.5 has no equivalent path at all.

### Gaps
- No RTX 4050 or UHD 770 timing exists. No shipped game using either SDK was confirmed.

---

## 4. Mipmaps, filtering and samplers

### Takeaway
Add mipmaps before anything else in this file: they cost one third more memory and fix both shimmer and wasted memory traffic in 3D. Pre-compute them in the cooker, turn on anisotropic filtering, and give pixel art its own sampler.

### Cited Findings

**Mipmaps** (pre-shrunk copies of a texture used at a distance)
- The engine currently uses 1 mip level (engine context file). In 3D that means distant surfaces sample the full-size texture.
- Without mipmaps, a 256x256 texture drawn at 8x8 pixels makes each output pixel need about 25% of the texture [V] — [Apple Metal docs](https://developer.apple.com/documentation/metal/improving-texture-sampling-quality-and-performance-with-mipmaps.md)
- Mipmaps "massively" improve texture-cache efficiency under strong shrinking, for about a third more memory [V] — [Imagination](https://docs.imgtec.com/performance-guides/graphics-recommendations/html/topics/using-mipmapping-to-improve-quality-and-performance.html)

**Generating them**

| Method | Good for | Limits |
|---|---|---|
| Offline in the cooker | All loaded textures; required for BC | None at runtime |
| `glGenerateTextureMipmap` / Vulkan blit chain | Uncompressed textures made at runtime | Cannot write BC formats [L] |
| AMD FidelityFX SPD (compute) | Render targets, bloom, depth pyramid | Needs compute and storage images |

- SPD (MIT) makes up to 12 mips from a source up to 4096² in one dispatch, with one global atomic counter instead of a barrier per level [V] — [SPD repo](https://github.com/GPUOpen-Effects/FidelityFX-SPD), [manual](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/single-pass-downsampler/)
- SPD supports only a 2x2 kernel per level (average, min or max) [V, X] — [manual](https://gpuopen.com/manuals/fidelityfx_sdk/fidelityfx_sdk-page_techniques_single-pass-downsampler)
- **Alpha-tested foliage.** Ordinary mips make leaves thin out with distance. Fix: measure how much of the top level passes the alpha test, then scale each mip's alpha to match. No runtime cost [V] — [Ignacio Castaño, 9 September 2010](http://the-witness.net/news/2010/09/computing-alpha-mipmaps/). Implemented in NVIDIA Texture Tools.

**Anisotropic filtering** (keeps floors sharp at shallow angles by taking extra samples)
- Core in OpenGL only since **4.6**; on 4.5 use `ARB_texture_filter_anisotropic` or the older EXT [S] — [gl.xml](https://raw.githubusercontent.com/KhronosGroup/OpenGL-Registry/main/xml/gl.xml), [ARB spec](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_texture_filter_anisotropic.txt)
- Vulkan: enable the `samplerAnisotropy` feature. Both local GPUs allow 16x [L]. The engine does not enable it today (engine context file).
- Cost evidence is weak. A settings guide estimates 1–3% of frame rate for 16x with no method given [X] — [tier1settings](https://tier1settings.com/anisotropic-filtering-on-or-off-for-gaming/). Intel says the cost is relatively low, varies by game, and that 8x to 16x is a small visual step [V, X] — [Intel](https://www.intel.com/content/www/us/en/gaming/resources/what-is-anisotropic-filtering.html). The only hard numbers found are about 20 years old and should not be used.

**Pixel art in a 3D scene**
- "None of the GPU hardware assisted filtering methods work well" for pixel art in 3D: nearest shimmers and linear blurs — [Hans-Kristian Arntzen, August 2018](https://themaister.net/blog/2018/08/)
- His fix: use a **linear** sampler, bend the texture coordinate in the shader so blending happens only at texel edges, and leave shrinking to ordinary mipmaps and anisotropic filtering — same source.
- Survey of shader variants, most based on `fwidth` (how fast the coordinate changes per pixel), April 2021 — [Gabriel Sassone](https://jorenjoestar.github.io/post/pixel_art_filtering)

### Inferences
- Suggested sampler set: (1) 3D materials: linear, trilinear mips, 8x or 16x anisotropic, repeat; (2) pixel art in 3D: same sampler plus the edge shader; (3) 2D sprites and UI at whole-number scale: nearest, clamp.
- On the iGPU, offer 4x or 8x as a quality setting until measured.
- Average colour mips in linear light: decode sRGB, average, re-encode. Use sRGB formats for colour and linear formats for normals and masks. Re-normalise normal-map mips.

### Gaps
- No source gave a measured frame-time gain from mipmaps on modern desktop GPUs, nor SPD milliseconds against a blit chain. Both are easy to measure in-engine with timestamp queries.
- Mip bias for upscalers was not researched here.

---

## 5. Arrays, atlases, bindless, sparse and streaming

### Takeaway
Start with a simple texture budget and "drop the top mip" control. Full streaming is worth building only when scenes stop fitting. Avoid hardware sparse textures: bind times are unpredictable, and the DirectX feature that makes them attractive does not exist in Vulkan.

### Cited Findings

**Ways to group textures**

| Method | Plain meaning | Fit here |
|---|---|---|
| Atlas | Many images in one | Good for 2D sprites; mips bleed between neighbours in 3D |
| Texture array | Same-size layers in one texture | Works in both GL 4.5 and Vulkan; good for terrain and tiles |
| Bindless | Shader picks from a large table by index | Vulkan yes (descriptor indexing on both GPUs, engine context file); OpenGL needs `ARB_bindless_texture`, an extension and not core ([gl.xml](https://raw.githubusercontent.com/KhronosGroup/OpenGL-Registry/main/xml/gl.xml)) |
| Sparse / virtual | Only some tiles are in memory | Not recommended |

**Sparse textures**
- Both local GPUs report `sparseBinding` and `sparseResidencyImage2D` [L].
- Developer reports [I, anecdotal, one forum thread from 2023 on]: about 0.25 ms for one page, tens of milliseconds for 1,000–10,000 pages, spikes to 1,000 ms, and blocking of other threads. Some said Windows 11 24H2 fixed it; another still saw it on 24H2 — [NVIDIA forum](https://forums.developer.nvidia.com/t/sparse-texture-binding-is-painfully-slow/259105)
- One reporter's software version (a lookup table updated in compute) "bound" 10,000 pages in under 10 µs, at the cost of two texture reads per sample — same thread.

**Sampler feedback** (GPU reports which mips were really used)
- DirectX 12 Ultimate feature [V] — [NVIDIA](https://developer.nvidia.com/blog/advanced-api-performance-sampler-feedback). No sampler-feedback extension exists in the current Vulkan registry [S] — [vk.xml](https://raw.githubusercontent.com/KhronosGroup/Vulkan-Docs/main/xml/vk.xml)
- NVIDIA's RTX Texture Streaming SDK (v0.7.0 beta) "does not currently support Vulkan API due to a lack of sampler feedback support" [V] — [RTXTS](https://github.com/NVIDIA-RTX/RTXTS)

**A realistic streaming model: Godot (experimental, read December 2026)** — [docs](https://docs.godotengine.org/en/stable/tutorials/rendering/texture_streaming.html) [S]
1. The fragment shader works out the mip each *material* needs and writes it to a feedback buffer.
2. The CPU reads it back periodically and adjusts targets to fit a budget.
3. An I/O thread loads the needed mips and swaps in a replacement texture. No sparse memory is used.
4. Textures not requested decay by one level every 5 seconds.
- Defaults: budget 512 MB when enabled (off by default), 200 operations per second, lowest quality = mip 3 (so 4096 never drops below 512).
- Excludes 2D textures, arrays, cubemaps and 3D textures. Godot's advice: projects that already fit in VRAM "should leave it disabled".

**Budgets on the development machine [L]** (from `VK_EXT_memory_budget`)

| GPU | Heap | Budget reported at the time | Note |
|---|---|---|---|
| RTX 4050 Laptop | 5.78 GiB | **5.03 GiB** | Plan against this, not "6 GB" |
| UHD 770 | 7.86 GiB | 7.21 GiB | Shared with Windows and the program itself |

### Inferences
- Suggested texture budgets: 2–2.5 GiB on the 6 GB GPU and 512 MiB–1 GiB on the iGPU. These are judgement calls, not sourced figures.
- Three steps in order: (1) global "skip N top mips" setting, which cuts memory about 4x per level; (2) load small mips first, then sharpen on a worker thread; (3) Godot-style feedback only if needed.
- Store mips smallest-first in the cooked file so step 2 needs only one read at the start.
- Use the budget query every second or so and lower quality before the driver starts paging.

### Gaps
- No 2025–2026 source with streaming numbers for a 6 GB GPU or an iGPU was found.

---

## 6. Loading: decoding, DirectStorage, GPU decompression, host image copy

### Takeaway
Stop decoding PNG at runtime. Loading a cooked BC7 file on worker threads should turn hundreds of milliseconds per 4K texture into roughly tens, with no new GPU features. DirectStorage and GPU decompression solve problems this engine does not have yet, and the RTX 40-series loses frame rate with them.

### Cited Findings

**PNG and image decoders**

Megapixels per second, one thread:

| Decoder | Speed | Test |
|---|---|---|
| stb_image | 45.7 (photo textures), 63.6 (game screenshots) | i7-6700K, gcc — [QOI benchmark](https://qoiformat.org/benchmark/) [V] |
| libpng | 50.7 / 66.4 | same |
| QOI | 166.0 / 227.8 | same |
| stb_image | 50.0 | Xeon E5-2690, MSVC 2019, 303 images — [fpng](https://github.com/richgel999/fpng) [V] |
| fpng | 162–166 | same; **only for PNGs written by fpng** |
| QOI | 138.2 | same |

Megabytes per second, one thread, Core m3-6Y30, April 2021 [V, by the Wuffs author] — [Nigel Tao](https://nigeltao.github.io/blog/2021/fastest-safest-png-decoder.html)

| Decoder | 552k 32-bit image | 4002k 24-bit image |
|---|---|---|
| Wuffs | 370–388 | 156–164 |
| libspng | 223–236 | 109–110 |
| stb_image | 145–162 | 80–81 |
| libpng | 146 | 104 |

- These are 2021-era tests; relative order is more reliable than absolute speed.
- Licences: stb_image is public domain and now itself names Wuffs as an alternative (MIT/Apache) — [stb_image.h v2.34](https://github.com/nothings/stb/blob/master/stb_image.h). libspng is BSD 2-clause — [repo](https://github.com/randy408/libspng). QOI is MIT — [repo](https://github.com/phoboslab/qoi). fpng is public domain — [repo](https://github.com/richgel999/fpng). libjpeg-turbo is BSD-style — [repo](https://github.com/libjpeg-turbo/libjpeg-turbo)
- Basis Universal moved its PNG, TGA, QOI and JPEG loading to Wuffs on 23 October 2026 — [release notes](https://github.com/BinomialLLC/basis_universal/wiki/Release-Notes)
- stb_image is safe to call from worker threads on modern compilers. Use `stbi_set_flip_vertically_on_load_thread`, not the global flip setting — [stb_image.h](https://github.com/nothings/stb/blob/master/stb_image.h)

**Estimated load work for one 4096² texture** (calculated from the figures above; not measured on this machine)

| Path | CPU work on one thread | Uploaded |
|---|---|---|
| PNG via stb_image, RGBA8, mips made at load | about 370 ms + mip time | 64 MiB |
| QOI, RGBA8 | about 100 ms + mip time | 64 MiB |
| Cooked BC7 + mips, Zstd | about 14 ms | 21.3 MiB |
| Cooked BC7 + mips, LZ4 | about 4–5 ms | 21.3 MiB |
| Cooked BC7 + mips, uncompressed, memory-mapped | One copy | 21.3 MiB |

**DirectStorage** (Windows API for fast SSD reads with optional GPU decompression)
- 1.4.0 is final — [NuGet versions](https://api.nuget.org/v3-flatcontainer/microsoft.direct3d.directstorage/index.json) [S]. Announced 1 December 2026; adds Zstd on CPU or GPU beside GDeflate — [Hardware Busters, 3 December 2026](https://hwbusters.com/news/directstorage-1-4-leaves-preview-with-zstd-and-gacl-can-cut-texture-size-by-up-to-half/)
- GDeflate keeps lower decode latency; Zstd compresses smaller [V, reported] — same article.
- NVIDIA and AMD promised tuned Zstd drivers for the second half of 2026 [V, 11 March 2026] — [Microsoft](https://devblogs.microsoft.com/directx/directstorage-1-4-release-adds-support-for-zstandard/)
- Independent test [I, 27 March 2026] — [Tom's Hardware](https://www.tomshardware.com/pc-components/gpus/testing-directstorage-with-gpu-decompression-do-blackwell-gpus-have-the-upper-hand):
  - RTX 5060, 5070 and 5090 lost nothing with GPU decompression.
  - The **RTX 4060 and RTX 4060 Laptop lost performance**. The desktop card's drop was called "quite significant" in the slowest 1% of frames, and the laptop lost performance even with its weaker CPU. The exact figures are in images and were not read.
  - On an RTX 4090, turning DirectStorage off raised Spider-Man 2's 1% lows by 18–25%.

**GPU decompression in Vulkan**
- `VK_EXT_memory_decompression` is a ratified cross-vendor extension that decompresses GDeflate 1.0 from buffer to buffer, with direct and indirect commands; it replaces the NVIDIA version [S] — [proposal](https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_memory_decompression.html), [vk.xml](https://raw.githubusercontent.com/KhronosGroup/Vulkan-Docs/main/xml/vk.xml)
- The RTX 4050 on driver 617.71 exposes both the EXT and NV versions; the UHD 770 exposes neither [L]. So a CPU path is needed regardless.
- NVIDIA's own NTC notes report a GPU crash with the NV extension on developer driver 590.26 [V] — [RTXNTC](https://github.com/NVIDIA-RTX/RTXNTC)
- GDeflate has open tooling in NVIDIA's libdeflate fork — [repo](https://github.com/NVIDIA/libdeflate)

**Host image copy** (CPU writes straight into a GPU texture, with no staging buffer)
- Core in Vulkan 1.4; extension `VK_EXT_host_image_copy` on 1.3 [S] — [vk.xml](https://raw.githubusercontent.com/KhronosGroup/Vulkan-Docs/main/xml/vk.xml)
- Benefits: no staging copy, lower peak memory, no queue submission. Risks: the CPU does the pixel reordering and may be slower, and some drivers may pick a slower layout. Block-compressed formats are required to report optimal device access. The proposal does not recommend sending every upload this way [S] — [proposal](https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_host_image_copy.html)
- Khronos' sample says it "can actually be faster" than staging in many cases, with no figures [S] — [sample](https://docs.vulkan.org/samples/latest/samples/extensions/host_image_copy/README.html)
- Both local GPUs support it, including for BC formats. NVIDIA accepts 28 destination layouts, including shader-read-only; **Intel accepts only `GENERAL`** [L]. The code must handle both.

**Meshes, in brief**
- meshoptimizer v1.3 (25 September 2026) decodes compressed vertices at 3–6 GB/s on desktop CPUs, typically 2–4x smaller than already-quantised data. It is also a glTF extension, now with a Khronos version (`KHR_meshopt_compression`) [V] — [meshoptimizer](https://github.com/zeux/meshoptimizer)

### Inferences

**Suggested cooking pipeline**
1. Source PNG/glTF stays in the project. The cooker writes one binary per asset, keyed by asset ID and a hash of the source plus settings.
2. Cooker steps: decode, build mips in linear light, compress to BC, write mips smallest-first, optionally LZ4 or Zstd.
3. In the editor, show the PNG immediately and swap in the cooked file when a worker finishes. This keeps hot reload fast.
4. At runtime: worker threads read and decompress; the main thread only records uploads, with a per-frame byte limit to avoid hitches.
5. OpenGL: decode on workers and call `glCompressedTextureSubImage2D` on the GL thread.

**Limits in the current engine**
- The Vulkan staging pages are 4 MiB (engine context file). A 2K BC7 top mip is exactly 4 MiB and a 4K one is 16 MiB, so uploads need splitting by rows or a larger page.
- Vulkan uses one graphics queue. A separate transfer queue would let copies run beside rendering, but is not needed for the first version.
- DirectStorage delivers into Direct3D 12 resources, so using it from this Vulkan/OpenGL engine would need cross-API sharing. Not worth it at this scale.

### Gaps
- No published milliseconds for host image copy versus staging were found.
- No independent GB/s comparison of GPU Zstd and GDeflate was found.
- The load-time table is arithmetic from other machines' benchmarks. Measure on the i5-12450HX.

---

## 7. Priority order for this engine

### Takeaway
Mipmaps, then BC formats with an offline cooker, then worker-thread loading. Everything newer (neural compression, sparse textures, DirectStorage) can wait.

### Cited Findings
The evidence for each row is in the section named; no new sources are introduced here.

| Order | Work | Gain | Effort | Evidence |
|---|---|---|---|---|
| 1 | Mip chains + trilinear + anisotropic sampler | Removes shimmer, cuts memory traffic; +33% memory | Small | Section 4; no frame-time figure found |
| 2 | sRGB and BC1/4/5/6H/7 texture formats | 4–8x less material memory | Small–medium | Section 1; exact |
| 3 | Offline cooker + cooked files | About 370 ms to about 14 ms of CPU work per 4K texture | Medium | Section 6; estimate |
| 4 | Decode and read on worker threads | Main thread stops blocking | Medium | Section 6; not measured |
| 5 | Pixel-art edge shader for 3D | Sharp, stable sprites in 3D | Small | Section 4 |
| 6 | "Skip top mips" quality setting + memory budget query | About 4x less per level skipped | Small | Section 5 |
| 7 | Host image copy (Vulkan) | Fewer copies | Small–medium | Section 6; unmeasured |
| 8 | Feedback-based streaming | Only when scenes exceed the budget | Large | Section 5 |
| Skip for now | Neural compression, sparse textures, DirectStorage, GPU decompression, RGBA4444 | — | — | Sections 1, 3, 5, 6 |

### Inferences
- Items 1 and 2 belong together, because BC textures cannot have their mips generated by blits.
- Leave the existing sprites as RGBA8. The whole small-sprite set is about 1.6 MiB.

### Gaps
- The engine has no frame timings yet, so none of these gains is proven in place. Add GPU timestamps first, then compare mips on/off and RGBA8 versus BC7 on both GPUs.
