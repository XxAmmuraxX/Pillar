# Glow around lamps, eyes that adjust, and tone mapping (bloom, auto exposure, display transform)

How to read this file: "Cited" lines come from the linked source, with its date. "Own calculation" lines are numbers I computed on 26 December 2026 by running the published formulas in a small script (not in the engine). "Estimate" lines are scaled or reasoned, not measured. No published timing for an RTX 4050 Laptop was found for any of these passes.

## Which full chain from scene light to screen is recommended?

### Takeaway
Keep tone mapping per MSAA sample as today, but mix a threshold-free bloom into each sample first, drive exposure from a histogram that only adapts partly, and swap Khronos PBR Neutral for an HDR-ready AgX with a little saturation added back. Estimated total 0.35 to 0.6 ms at 1080p on the target laptop, all with permissive code, and nothing in it needs motion vectors or temporal anti-aliasing.

### Cited Findings
- Bloom before tone mapping is where current engines put it. Godot moved glow before tone mapping for all blend modes except soft light in 4.6 (2025/2026), because blending afterwards gave hard edges and hue shifts — [Godot 4.6 dev snapshot 2](https://godotengine.org/article/dev-snapshot-godot-4-6-dev-2/)
- Godot's current shader order: exposure, FXAA, glow, tone mapping, brightness/contrast/saturation and colour correction, debanding last, right before quantisation — [Godot tonemap.glsl, master, read Dec 2026](https://raw.githubusercontent.com/godotengine/godot/master/servers/rendering/renderer_rd/shaders/effects/tonemap.glsl)
- Filament's order inside its baked colour table: exposure, night adaptation, white balance, channel mixer, shadows/midtones/highlights, slope/offset/power, contrast in log space, vibrance, saturation, curves, tone mapping, output transform. The table is 32³ by default, 16 to 64 allowed, log-encoded — [Filament ColorGrading.cpp, Apache 2.0, read Dec 2026](https://raw.githubusercontent.com/google/filament/main/filament/src/details/ColorGrading.cpp)
- If each MSAA sample is tone mapped before averaging, the resolve no longer holds linear HDR values, so bloom and auto exposure must read the unresolved samples — [Matt Pettineo, MSAA resolve filters, Oct 2012](https://therealmjp.github.io/posts/msaa-resolve-filters)

### Inferences
**The chain (order matters):**

| # | Pass | Recipe | Estimate on target |
|---|---|---|---|
| 1 | Shade the scene | Multiply light by last frame's exposure in the shader (pre-exposure). RGBA16F, 4x MSAA as today | ~0 |
| 2 | Plain resolve for glow and metering | Unweighted average of the 4 samples, into R11G11B10F. Clamp to a high ceiling (start: 1000 x white) and remove NaN | 0.03 to 0.06 ms |
| 3 | Bloom down | 13-tap filter, 6 levels at 1080p, R11G11B10F, no threshold | with 4: 0.2 to 0.35 ms |
| 4 | Bloom up | 3x3 tent, 5 steps, `U_i = mix(D_i, tent(U_{i+1}), 0.7)` | |
| 5 | Metering | Compute histogram on bloom level 1 (960x540), 128 log2 bins; result in a buffer for the next frame, no CPU readback | 0.03 to 0.06 ms |
| 6 | Final resolve | For each of the 4 samples: mix in bloom (0.05), exposure correction, AgX; then average the 4 | +0.03 to 0.1 ms over today |
| 7 | Look | Lift/gamma/saturation in step 6, or one 33³ log-encoded table that holds grade + tone map together | 0 to 0.05 ms |
| 8 | Upscale and sharpen | On the tone-mapped picture, in RGB10A2 or RGBA16F, **not** RGBA8 | as today |
| 9 | Vignette, grain | Display space, grain weaker near black and white | ~0.02 ms |
| 10 | Dither, then write 8-bit | Triangular noise, 2 LSB wide, very last | ~0.01 ms |
| 11 | UI | After everything | - |

Later options: local exposure between 5 and 6 (estimate 0.05 to 0.15 ms); night colour shift inside step 6 or in the table.

**Start values for the lab:**

| Setting | Start | Range worth a slider |
|---|---|---|
| Bloom amount | 0.05 | 0.02 to 0.15 |
| Bloom width (up-mix) | 0.7 | 0.5 to 0.85 |
| Bloom levels | `round(log2(height)) - 4` = 6 at 1080, 5 at 540, 7 at 2160 | - |
| Metered part of histogram | 50 % to 95 % | low 40 to 80, high 90 to 98 |
| Adaptation strength | 0.6 (1 = full auto, 0 = fixed) | 0.3 to 1 |
| Exposure limits | authored per place, about ±1.5 stops around today's fixed value | - |
| Dark to bright / bright to dark | 3 / 1 (as `1 - exp(-dt*speed)`) | 1 to 5 / 0.5 to 2 |
| AgX contrast / saturation / white | 1.15 / 1.2 / 16.29 | 1.0 to 1.4 / 1.0 to 1.4 / 8 to 32 |
| Dither | 2 LSB triangular | fixed |

**Final resolve shader, sketch** (works in GL 4.5 and Vulkan 1.3; curve and matrices are MIT, see the tone mapping section):

```glsl
// CPU: x0=0.18; a=(1/x0-1)*pow(x0,c); slope=c*pow(x0,c-1)*a/pow(pow(x0,c)+a,2);
//      S=peak-x0; H=max(white*peak,peak); w=slope*(H-x0)*(H-x0)/S;   peak=1 on normal screens
const mat3 IN  = mat3(0.544814746, 0.140416948, 0.088810420,
                      0.373787398, 0.754137555, 0.178871756,
                      0.081397855, 0.105445497, 0.732317824);
const mat3 OUT = mat3( 1.964887412,-0.299313365,-0.164352743,
                      -0.855988496, 1.326397965,-0.238183969,
                      -0.108898916,-0.027084600, 1.402536712);
vec3 agx(vec3 v){
  v = max(IN*max(v,0.0), 0.0);
  vec3 d = v-0.18, sd = slope*d;
  vec3 hi = sd*(1.0+d/w)/(1.0+sd/S)+0.18;
  vec3 t = pow(v,vec3(c)), lo = t/(t+a);
  v = min(mix(hi,lo,lessThan(v,vec3(0.18))), peak);
  float l = dot(v,vec3(0.2126,0.7152,0.0722));
  return clamp(OUT*max(mix(vec3(l),v,saturation),0.0), 0.0, peak);
}
vec3 glow = textureLod(bloomTex, uv, 0.0).rgb, o = vec3(0);
for(int i=0;i<4;i++) o += agx(mix(texelFetch(hdrMS,p,i).rgb, glow, bloomAmount)*exposureFix);
o *= 0.25;   // then sRGB encode, look, sharpen, grain, dither
```

- The matrices above are written as GLSL columns. I checked that each matrix keeps white white (rows add up to 1) and that grey 0.18 comes out as 0.18.
- Why this and not the usual "resolve to one HDR image, then everything else": see the MSAA section. It gives perfect lamp edges **and** steady glow, and the engine already tone maps per sample.
- If later passes must change the HDR picture after the resolve (depth of field, reflections, volumetric fog applied late), put them before the resolve or switch to the weighted resolve in the MSAA section.
- Suggested build order by gain per effort: (1) AgX as a switch beside Neutral, (2) bloom, (3) histogram exposure, (4) proper dither at the end, (5) local exposure, (6) night colours.

### Gaps
- All milliseconds in this table are estimates. Measure each pass with timer queries on the laptop before trusting them.

## Bloom: which method looks best, what does it cost, and how do small lamps stay steady?

### Takeaway
The Jimenez down/up chain (13-tap down, 3x3 tent up) mixed in without a threshold is the best looking option that fits the budget. For this engine the key to steady lamps is feeding it an **unweighted** average of the MSAA samples; the popular "Karis average" and tone-mapped resolves throw away much of a small lamp's glow and make it flicker more.

### Cited Findings
**The Call of Duty / Jimenez 2014 chain**
- 13-tap down filter: `e*0.125 + (a+c+g+i)*0.03125 + (b+d+f+h)*0.0625 + (j+k+l+m)*0.125`. Up: 3x3 tent `1/16 * [1 2 1; 2 4 2; 1 2 1]`. 5 or 6 levels are "usually good enough", format R11F_G11F_B10F, clamp-to-edge, floor of 0.0001 to avoid black squares, final `mix(scene, bloom, 0.04)` with 0.03 to 0.15 as useful range — [LearnOpenGL guest article by Alexander Christensen, 2022](https://learnopengl.com/Guest-Articles/2022/Phys.-Based-Bloom)
- Bevy ships the same filters and names the original slides: 13 taps (slide 153), tent (162), firefly-reducing first step with five groups weighted 0.5, 0.125 x4 (168). Bevy is MIT or Apache 2.0 — [Bevy bloom.wgsl 0.18.0, 2026](https://docs.rs/crate/bevy_post_process/0.18.0/source/src/bloom/bloom.wgsl)
- Karis average: weight each sample by `1/(1+luma)` and divide by the sum of the weights, so one very bright sample can't dominate — [Brian Karis, Graphic Rants, Dec 2013](http://graphicrants.blogspot.com/2013/12/tone-mapping.html)

**Threshold or no threshold**
- No threshold, whole picture blurred, mixed by linear interpolation: smoother falloff than Unreal 4's additive bloom, no brightening of the whole picture, no angular steps in the profile. Up-step is `lerp(current, wider, radius)` with radius 0.85 by default; 0.7 to 0.85 is close to a Gaussian. Amount at most about 0.3. Clamp-to-border when going down and clamp-to-edge when going up avoids dark corners — [Léna Piquet (Froyok), Dec 2021](https://www.froyok.fr/blog/2021-12-ue4-custom-bloom/)
- Bevy's recommended "natural" preset is energy-conserving with amount 0.15 and a boost of 0.7 for wide light; additive is only advised together with a threshold — [Bevy bloom settings, read Dec 2026](https://raw.githubusercontent.com/bevyengine/bevy/main/crates/bevy_post_process/src/bloom/settings.rs)
- Filament's defaults: amount 0.10, 6 levels, base height 384, highlights clamped at 1000 before bloom, additive with threshold 1.0 on. The threshold is "usually needed" with a lens dirt texture — [Filament Options.h, read Dec 2026](https://raw.githubusercontent.com/google/filament/main/filament/include/filament/Options.h)
- Unreal's standard bloom is not energy-conserving and can brighten the picture. It sums five Gaussians from 1/2 to 1/32 resolution — [Epic, Bloom in Unreal Engine, read Dec 2026](https://dev.epicgames.com/documentation/en-us/unreal-engine/bloom-in-unreal-engine)

**FFT convolution and lens effects**
- Convolution bloom blurs the picture with a drawn or measured star-shaped image. It is energy-conserving and can show streaks and star bursts, but Epic aims it at cinematics and high-end hardware and says standard bloom has "a significant performance advantage" — [Epic, Bloom in Unreal Engine](https://dev.epicgames.com/documentation/en-us/unreal-engine/bloom-in-unreal-engine)
- Dirt masks brighten the bloom where a texture says so; Epic describes this as a camera-imperfection / war-camera look — [Epic, Bloom in Unreal Engine](https://dev.epicgames.com/documentation/en-us/unreal-engine/bloom-in-unreal-engine)

**Dual Kawase**
- Down: centre x4 plus 4 diagonals, divided by 8. Up: 4 edge samples x1 plus 4 diagonals x2, divided by 12. Low-resolution blurs of small bright lights make them appear to switch on and off; skipping down-steps aliases — [Frost Kiwi, Sept 2025](https://blog.frost.kiwi/dual-kawase/)
- Built for mobile memory limits. Against a true Gaussian the 2015 talk measured 50.02 dB for dual filtering and 49.78 dB for a naive mip method, so almost no quality gap (via search summary) — [Marius Bjørge, SIGGRAPH 2015 slides](https://community.arm.com:443/cfs-file/__key/communityserver-blogs-components-weblogfiles/00-00-00-20-66/siggraph2015_2D00_mmg_2D00_marius_2D00_slides.pdf)
- A mobile study found mip-chain bloom faster than Kawase with HDR (10.29 against 11.49 ms whole frame, phones; via search summary) — [ETASR paper, 2025/2026](https://etasr.com/index.php/ETASR/article/download/19101/6940)

**Cost**
- 1080p on a Radeon RX 5600 XT: Unreal 4 bloom plus lens flares 0.794 ms, Froyok's 8-level chain plus flares 0.723 ms; Unreal's five down-steps alone about 0.075 ms. Pixel shaders, compute would be cheaper — [Froyok, Dec 2021](https://www.froyok.fr/blog/2021-12-ue4-custom-bloom/)
- The RX 5600 XT and RTX 4050 Laptop are close: one site has the laptop chip 13 % ahead at 1080p, another has it 14 % behind — [checkfps](https://checkfps.io/en/compare/rtx-4050-laptop-vs-rx-5600-xt), [technical.city](https://technical.city/en/video/Radeon-RX-5600-XT-vs-GeForce-RTX-4050-mobile) (consumer comparison sites, read as search summaries only)

### Inferences
**Comparison**

| Method | Picture | Cost at 1080p on target (estimate) | Weakness | Verdict |
|---|---|---|---|---|
| 13-tap/tent, no threshold, mix | Smooth, wide, steady under motion | 0.2 to 0.35 ms, 6 levels | Round glow only, no streaks | **Use this** |
| Same with threshold, additive | Glow only on lamps, dark parts stay crisp | same | Brightens picture, pops when a surface crosses the threshold | Offer as style switch at most |
| Dual Kawase | Nearly the same | 0.1 to 0.25 ms | Built for phones; no per-level width control unless added | Not needed on this card |
| Sum of Gaussians (Unreal 4) | Visible steps in the falloff | ~0.5 ms | More passes, worse profile | No |
| FFT convolution | Best for star shapes and streaks | likely well over 1 ms; no reliable figure found | Needs FFT code, a large kernel, a full-screen pass that can't be made local | No, breaks the budget |
| Lens dirt, streaks | Says "camera", not "eye" | 0.02 to 0.1 ms | Needs a threshold to look right; distracting in first person | Off by default |

- The bloom estimate comes from the RX 5600 XT figure minus the lens flares, on a card of similar speed but with a third less memory bandwidth. A tap count agrees: about 9 million fetches down and 6 million up.
- LearnOpenGL adds each wider level on top (`D + blur(E)`), so its bloom image is several times brighter than the scene and 0.04 there is a stronger effect than 0.04 with a normalised chain. Use the normalised up-step `mix(D, tent(U), 0.7)`; then the amount really means "this share of the light scatters".
- With render scaling (0.25 to 1), fix the level count from the height, or the glow gets wider as resolution drops.

**Steady small lamps: own calculation.** A square lamp of brightness 100 on a wall of 0.05 slides through 160 sub-pixel positions with 4x rotated-grid MSAA. "Kept" is the share of its light that reaches bloom level 4 (1.00 = correct). "Flicker" is standard deviation divided by mean of the brightest glow pixel.

| Resolve feeding bloom / first down-step | Lamp 1 px: kept, flicker | Lamp 2 px | Lamp 4 px |
|---|---|---|---|
| **Plain average / 13-tap** | **1.00, 5 %** | **1.00, 4 %** | **1.00, 4 %** |
| Plain average / 2x2 box | 1.00, 13 % | 1.00, 16 % | 1.00, 20 % |
| Plain average / 13-tap + Karis | 0.60, 11 % | 0.58, 11 % | 0.69, 7 % |
| Plain average / 13-tap + soft Karis `1/(1+v/16)` | 0.92, 5 % | 0.86, 4 % | 0.85, 4 % |
| Weighted resolve `1/(1+v)` / 13-tap | 0.09, 272 % | 0.41, 44 % | 0.67, 17 % |

- So: plain average into the 13-tap filter. The Karis average exists to kill stray sparkles, not real lamps. It costs a lamp 30 to 40 % of its glow.
- If wet asphalt or normal-mapped metal sparkles into the glow, use the soft version (`1/(1+luma/16)`, divided by the sum of weights) for the first step only. That loses 8 to 15 %.
- Bevy's version as fetched multiplies by the weights but doesn't divide by their sum, so it darkens the bloom. Don't copy that part.
- Lamps smaller than a pixel flicker about 45 % with every method, since MSAA misses them. Fix it in the scene: never draw a glowing bulb thinner than about 1 pixel (grow it and dim it by the same area), or draw far street lamps as a small billboard glow.
- The size of a lamp's glow follows its brightness. Lamps whose visible bulb is only 1 to 2 times white will hardly glow at 5 %. The bulb or shade needs a physically plausible value, about 10 to 200 times the lit wall.

### Gaps
- Jimenez' own slides were too large to open, so his filters are cited through two codebases that name slide numbers. His PlayStation timings weren't found.
- No reliable millisecond figure for FFT bloom, and no measured desktop comparison of dual Kawase against the 13-tap chain.
- Physically based eye glare (Spencer 1995 and later) was not researched beyond the convolution entry.

## Exposure: how should the eyes adjust without ruining dark places?

### Takeaway
Use a histogram with the darkest half and brightest 5 % cut away, adapt only partly (about 60 %) so dark places stay darker than bright ones, and put authored limits on every place. Local exposure is the best later upgrade for a dark room with a bright window.

### Cited Findings
**Metering**
- The log average alone is thrown off by small bright or dark spots. Build a log2 histogram in compute (64 bins cover about 16 stops), ignore the darkest 50 to 80 % and the brightest 2 to 20 %, average the rest — [Krzysztof Narkowicz, Jan 2016](https://knarkowicz.wordpress.com/2016/01/09/automatic-exposure/)
- Unity's older post stack defaults: percentiles 50 and 95, speed 2 from dark to bright, 1 from bright to dark — [Unity PostProcessing v2 source](https://raw.githubusercontent.com/Unity-Technologies/PostProcessing/v2/PostProcessing/Runtime/Effects/AutoExposure.cs) (values only; code licence not checked)
- Unreal's docs suggest 70 to 80 for the low cut and 80 to 95 for the high cut, a mask that favours the screen centre, separate speeds up and down in stops per second, and equal minimum and maximum to switch adaptation off — [Epic, Auto Exposure, read Dec 2026](https://dev.epicgames.com/documentation/en-us/unreal-engine/auto-exposure-in-unreal-engine), [FCameraExposureSettings](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/FCameraExposureSettings)
- Meter the light that falls on things, not the final colour, so black or white wallpaper doesn't change exposure. Exclude or treat glowing surfaces apart — [Narkowicz, 2016](https://knarkowicz.wordpress.com/2016/01/09/automatic-exposure/)
- Ghost of Tsushima did the same: mostly illuminance-based, with luminance used only for highlights above a threshold (fire, strong reflections). Their earlier colour-based system pushed artists into too dark materials — [Jasmin Patry, SIGGRAPH 2021](https://www.advances.realtimerendering.com/s2021/jpatry_advances2021/index.html)

**Keeping dark places dark**
- Use a compensation curve that aims darker in low light and brighter in strong light, so the player can still feel the difference. The Krawczyk curve is `key = 1.03 - 2/(log10(L+1)+2)`; Narkowicz finds a gentler, hand-drawn curve better — [Narkowicz, 2016](https://knarkowicz.wordpress.com/2016/01/09/automatic-exposure/)
- Unreal has the same as a curve from average scene brightness to compensation, added to the fixed compensation — [Epic, Auto Exposure](https://dev.epicgames.com/documentation/en-us/unreal-engine/auto-exposure-in-unreal-engine)

**Speed**
- `L_adapted += (L - L_adapted) * (1 - exp(-dt*tau))` with separate tau for each direction. Real eyes need about 5 minutes for bright and 20 to 30 minutes for dark, which is useless in a game — [Narkowicz, 2016](https://knarkowicz.wordpress.com/2016/01/09/automatic-exposure/)

**Units and pre-exposure**
- `EV100 = log2(L*100/12.5)`, `exposure = 1/(1.2 * 2^EV100)`, compensation is subtracted from EV100. Multiplying lamp strength by exposure before shading lets the whole shader run in half precision — [Filament documentation, 2018 onward](https://google.github.io/filament/Filament.md.html)
- Unreal applies last frame's exposure in the material shaders before writing scene colour, to avoid overflow with strong lights — [Epic, Auto Exposure](https://dev.epicgames.com/documentation/en-us/unreal-engine/auto-exposure-in-unreal-engine)

**Local exposure**
- Ghost of Tsushima: bilateral grid of 64x32x64 in log luminance, 0.25 ms at 1080p on a base PlayStation 4. `out = c*(B-M) + d*(I-B) + M`, with B a blend of 40 % grid and 60 % wide blur (the blur removes ringing on clouds and soft shadows). Usual contrast: 75 % on the bright side, 100 % on the dark side — [Patry, 2021](https://www.advances.realtimerendering.com/s2021/jpatry_advances2021/index.html)
- Unreal 5 offers the same method and exposure fusion: contrast 0.6 to 1, detail 1, blur blend 0.4 to 0.6, and recommends it whenever Lumen is used — [Epic, Auto Exposure](https://dev.epicgames.com/documentation/en-us/unreal-engine/auto-exposure-in-unreal-engine)
- Exposure fusion: 3 fake exposures, weight by closeness to mid grey only, blend in Laplacian pyramids down to level 5 or 6, at quarter resolution with guided upsampling. Not profiled, author expects under 1 ms on last-generation consoles. Risks: halos, washed-out look, flicker with simple bilinear steps. Demo is public domain — [Bart Wronski, Feb 2022](https://bartwronski.com/2022/02/28/exposure-fusion-local-tonemapping-for-real-time-rendering/)

### Inferences
**Recipe**
1. Histogram on bloom level 1 (960x540, already filtered). 128 bins over -14 to +10 log2. Weight each pixel by a centre mask such as `mix(0.4, 1.0, smoothstep(1.0, 0.2, r))`. Bin 0 holds pure black and is ignored.
2. Average the log values between 50 % and 95 % to get `Lm`. If the scene was shaded with pre-exposure, divide by that factor first, or the loop feeds back on itself. Cutting the dark half means a mostly black hallway is judged by its lit part, which keeps it dark.
3. Partial adaptation: `exposure = E0 * (Lm/L0)^(-A)`. E0 is today's fixed exposure, L0 the metered value of a scene that looks right with E0, A about 0.6.
4. Clamp to the place's limits. Smooth in log2 space, speed 3 going bright, 1 going dark.
5. Store in a buffer that the next frame reads for pre-exposure. In step 6 of the chain multiply by `new/old` exposure so nothing lags.

- Own calculation: where a scene's metered grey ends up on screen (0.18 = normal grey) for different strengths. Full auto turns every place equally bright, which is exactly what kills a horror hallway.

| Metered light, relative | 0.01 | 0.05 | 0.18 | 1 | 4 |
|---|---|---|---|---|---|
| Full auto (A = 1) | 0.18 | 0.18 | 0.18 | 0.18 | 0.18 |
| A = 0.7 | 0.076 | 0.12 | 0.18 | 0.30 | 0.46 |
| A = 0.5 | 0.042 | 0.095 | 0.18 | 0.42 | 0.85 |

- **Cheap trick for a forward renderer:** the alpha channel of the RGBA16F target is likely free. Write the luminance of the diffuse light before it is multiplied by the surface colour into it, and 0 for glowing surfaces. That gives the Ghost of Tsushima style meter with no G-buffer. Transparent surfaces must then leave alpha alone.
- A swinging lamp will make auto exposure pump. Slow speeds help; the better fix is narrow limits (±0.5 stop) in that hallway.
- Physical units aren't required. The chain only needs lamps, sun and sky to be right **relative to each other**. EV100 is worth showing in the editor as a label. A switch to lux and candela would touch every level for no visible gain now.
- Average log luminance alone costs less (read the last bloom level) but reacts to every lamp that enters the view. The histogram costs an estimated 0.03 to 0.06 ms, so take the histogram.
- Local exposure on the target: the PS4 figure scaled by raw compute gives roughly 0.05 to 0.15 ms (estimate). It pays off for the hallway with a window and for looking from ruins into the sun. The bilateral grid is preferable to fusion here: cheaper, simpler, with a shipped recipe. Keep bright-side contrast at 0.75 or higher so lamps don't look flat.
- Local exposure also needs a decision about MSAA: compute the gain once per pixel from the plain resolve and apply it to all 4 samples.

### Gaps
- Unreal's actual default percentiles and speeds aren't in its docs, and Epic's blog post about 4.25 refused access.
- No source gives tested numbers for horror interiors. The strength of 0.6 and the ±1.5 stop limits are my starting points.
- Frostbite's own exposure text ("Moving Frostbite to PBR", 2014) was not opened.

## Tone mapping: which transform treats lamps and dark rooms best?

### Takeaway
Replace PBR Neutral as default. It was made for product photos and crushes exactly the range dark interiors live in, and it turns bright orange lamps pinkish. AgX with a small contrast and saturation adjustment is the best all-round fit; Gran Turismo 7's mapper keeps lamp colour strongest but burns out early on normal screens, so it should be the second switch in the lab.

### Cited Findings
**What each was made for**
- **Khronos PBR Neutral** targets e-commerce, so product colours match the texture under grey light. Highlight detail is knowingly sacrificed. It is tuned for sRGB in and out, and HDR screens would need a changed curve — [Khronos/Google model-viewer article, read Dec 2026](https://modelviewer.dev/examples/tone-mapping)
- Its toe subtracts `x - 6.25*x*x` when the smallest channel is below 0.08, otherwise 0.04 — [model-viewer article](https://modelviewer.dev/examples/tone-mapping), [Filament ToneMapper.cpp](https://raw.githubusercontent.com/google/filament/main/filament/src/ToneMapper.cpp)
- **ACES fits**: strong contrast and strong hue shifts. Bright reds and greens go orange, bright blues go magenta. **Reinhard** per channel: many hue shifts, primaries never go white. **AgX**: very neutral, somewhat desaturated, little to no hue shift. **Tony McMapface**: neutral, small intended hue shift, bright colours desaturate — [Bevy 0.10 release notes, March 2023](https://bevy.org/news/bevy-0-10/)
- **Tony McMapface** is "intentionally boring", has no parameters, adds no contrast or saturation. 48³ table, input encoded as `x/(x+1)`. MIT or Apache 2.0. The generator isn't published — [README](https://raw.githubusercontent.com/h3r2tic/tony-mc-mapface/main/README.md), [shader](https://raw.githubusercontent.com/h3r2tic/tony-mc-mapface/main/shader/tony_mc_mapface.hlsl) (undated, read Dec 2026)
- **Gran Turismo 7** (SIGGRAPH 2025, MIT, Polyphony Digital): mixes 40 % per-channel curve with 60 % hue-preserving result in ICtCp. Curve alpha 0.25, grey point 0.538, linear section 0.444, toe 1.28; colour fades out between 0.98 and 1.16 of the peak; 1.0 = 100 nits, SDR peak 250 nits, then multiplied by 0.4 — [gt7_tone_mapping.cpp, 2025](https://blog.selfshadow.com/publications/s2025-shading-course/pdi/supplemental/gt7_tone_mapping.cpp)
- BeamNG replaced ACES with the GT7 mapper in version 0.39 (2026) to keep SDR and HDR screens alike — [BeamNG documentation](https://documentation.beamng.com/modding/lighting/tonemapping/)
- **Frostbite** (2017) reached the same recipe earlier: brightness curve in ICtCp plus desaturation, and a 0.6 mix between per-channel and hue-preserving, because fully hue-preserving washed out very bright saturated effects. Changed fire was the most common complaint, since artists had relied on the old hue shift — [Alex Fry, GDC 2017 slides](https://www.slideshare.net/slideshow/high-dynamic-range-color-grading-and-display-in-frostbite/72997674)
- **Ghost of Tsushima** kept a per-channel curve but moved it to a custom wide colour space (ACEScg with the red primary at x = 0.75 instead of 0.713), because sunsets went yellow — [Patry, 2021](https://www.advances.realtimerendering.com/s2021/jpatry_advances2021/index.html)
- **ACES 2.0** works in a perceptual lightness/colourfulness/hue space. Developers discussing it advise baking to a 64³ table, and one warns of blue and yellow hue breaks — [ACEScentral thread, 2025](https://community.acescentral.com/t/how-to-integrate-aces-2-0-into-a-game-engine/5807). Another ACEScentral post says it uses noticeably more of the graphics card than ACES 1 (seen only as a search summary, exact page not pinned down)

**Which AgX to take**
- Godot 4.6 rebuilt AgX for HDR screens with a curve by Allen Pestaluky: contrast 1.25 and white 16.29 by default — [Godot 4.6 Environment class](https://docs.godotengine.org/en/4.6/classes/class_environment.html), [HDR article, 2026](https://godotengine.org/article/hdr-output-arrives-in-godot-4-7/)
- That curve is one `pow` plus a fraction, has a free peak value for HDR screens, and leaves dark and middle tones untouched when the peak changes. MIT licence — [allenwp, 29 May 2025](https://allenwp.com/blog/2025/05/29/allenwp-tonemapping-curve/)
- Matrices and shader — [Godot tonemap.glsl](https://raw.githubusercontent.com/godotengine/godot/master/servers/rendering/renderer_rd/shaders/effects/tonemap.glsl). A second MIT GLSL library has AgX and GT7, both with HDR versions — [shaders-tone-map](https://github.com/dmnsgn/shaders-tone-map)

**What people prefer in dark scenes**
- Only anecdotes. The Veil of Ashes team swapped ACES for AgX for its grim, rainy look and reported fewer crushed blacks and washed-out highlights. A plugin manual says AgX makes very dark scenes darker and advises more exposure — both seen only in a search summary, exact pages not pinned down; a related plugin thread is [here](https://forums.unrealengine.com/t/hideout-studio-agx-tone-mappers/2726108). The second remark conflicts with the numbers below, where AgX shows dark greys brighter than Neutral and ACES at equal mid grey. It probably refers to unmatched exposure or the "punchy" look
- Unity users asked for AgX, GT7 or ACES 2.0 in November 2025, calling ACES 1.0 outdated, with clipped blues — [Unity Discussions](https://discussions.unity.com/t/unity-needs-better-tonemappers-especially-for-hdr/1693305)

### Inferences
**Own calculation 1: dark and bright greys.** Each formula got a fixed exposure so that mid grey 0.18 shows as 0.18 (code 118 of 255). Table shows the 8-bit value on screen.

| Scene grey | 0.005 | 0.01 | 0.02 | 0.05 | 0.18 | 0.5 | 1 | 2 | 4 | 8 | 16 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| **PBR Neutral (now)** | 1 | 3 | 12 | 42 | 118 | 199 | 245 | 252 | 254 | 254 | 255 |
| ACES (Hill) | 2 | 6 | 18 | 44 | 118 | 189 | 222 | 240 | 249 | 253 | 255 |
| Gran Turismo 7 SDR | 6 | 14 | 26 | 53 | 118 | 187 | 236 | 255 | 255 | 255 | 255 |
| AgX, Godot default (1.25) | 8 | 18 | 31 | 58 | 118 | 172 | 203 | 225 | 239 | 248 | 255 |
| **AgX, contrast 1.15, sat 1.2** | 12 | 22 | 36 | 62 | 118 | 170 | 200 | 223 | 238 | 248 | 255 |
| Reinhard | 18 | 29 | 43 | 68 | 118 | 165 | 196 | 219 | 235 | 244 | 249 |

- PBR Neutral squares everything below 0.08, so a wall four stops under mid grey ends at code 3 instead of 22. Dark corners look black today partly because of the tone mapper, not only the light.
- At the top, Neutral squeezes everything from 1 to 16 times white into 10 steps, so a lampshade, its bulb and a window all look the same. AgX spreads them over 55 steps.
- GT7 on a normal screen is pure white from 1.47 on, 3.0 stops over grey, against 6.5 stops for AgX. Many lamps in view will show as flat white patches. (In GT7 itself exposure is set differently, and on an HDR screen this problem goes away.)

**Own calculation 2: coloured lamps.** Same exposures. Hue error in degrees (OkLCh) and the resulting screen colour, for lamp colours at 1x and 4x.

| Lamp (linear RGB) | PBR Neutral | ACES Hill | AgX 1.15/1.2 | GT7 SDR | Reinhard |
|---|---|---|---|---|---|
| Sodium orange 1, .35, .04 at 1x | -1°, f59b3d | +14°, e6ab46 | +10°, d69635 | +2°, f99f33 | +17° |
| ... at 4x | **-9°, fec8a6 (pinkish)** | **+28°, feeab0 (yellow)** | +14°, fad59d | +45°, ffffc1 (burnt out) | +31° |
| Red 1, .04, .03 at 1x | -1°, f5403a | +1°, f13b2e | +7°, e44d27 | +1°, fa352a | -1° |
| ... at 4x | **-8°, fea6a5 (pink)** | **+21°, ffb085 (orange)** | +10°, ffa68a | +12°, ff885d | -1° |
| Blue .05, .15, 1 at 4x | +10°, a7b3fe (violet) | +1°, b6cafa | -12°, 9bc7ff | -5°, 99beff | -13° |

- At 4x only AgX and Neutral stay within 15° on all three lamps. They err in opposite directions: Neutral pushes orange and red towards pink and blue towards violet, AgX pushes orange and red towards yellow and blue towards cyan.
- In fairness to Neutral and GT7: at 1x they keep lamp colours truer than AgX (1 to 2° against 7 to 10° for orange and red) and more saturated. That is AgX's price, and the saturation of 1.2 gives back only part of it.
- My judgement: a very bright orange lamp going slightly yellow reads as fire or a hot bulb, while pink reads as wrong. It fits that GT7 keeps 40 % of the per-channel hue shift on purpose, and that Frostbite brought some of it back.

**Ranking for this engine**

| Rank | Transform | Why |
|---|---|---|
| 1 | AgX (allenwp curve) + contrast 1.15 + saturation 1.2 | Best mix of open shadows and highlight range, hue errors in the believable direction, formula only, HDR-ready, MIT |
| 2 | GT7 | Strongest lamp colours, HDR-ready, MIT. Burns out early on SDR |
| 3 | Tony McMapface | Likely similar to AgX and good; but a 48³ table with no knobs, not recomputable, no HDR version found |
| 4 | ACES 2.0 | Well researched, but heavy and baked per screen; more work for no clear gain |
| 5 | ACES 1 fits, Hable, Reinhard | Orange goes yellow, or flat |
| Keep | PBR Neutral | For the white test chamber and for checking material colours |

**Cost.** AgX per sample is about 3 pow and two matrices, four times per pixel; estimate 0.05 to 0.1 ms in total, of which today's Neutral already pays a part. One table for grade and tone map (33³, RGB10A2 or RGBA16F, log2 or PQ input) makes every transform cost the same: 4 filtered 3D reads per pixel. Use the formula first, since it can be tuned live in the lab, and bake later if a colour grade is added.

**Licences**

| Item | Licence | Source checked |
|---|---|---|
| allenwp curve, Godot shader | MIT | curve yes; Godot known MIT, file header not read |
| GT7 code | MIT | yes |
| Tony McMapface | MIT or Apache 2.0 | yes |
| Filament (AgX, GT7, Neutral, night adaptation) | Apache 2.0 | yes |
| Bevy bloom | MIT or Apache 2.0 | via summary |
| shaders-tone-map | MIT | yes |

### Gaps
- Tony McMapface and ACES 2.0 aren't in my calculation, as they need downloaded tables or large code.
- The GT7 slides were too large to open. Its reasons and cost are taken from the code and from secondary pages.
- Not checked: licences of the Hill and Narkowicz ACES fits, ACES 2.0 and the Khronos sample code.
- No survey or blind test of what lighting artists prefer for dark interiors was found. The ranking rests on the numbers above plus which engines adopted what; the lab's before/after view should decide.
- 8-bit values describe the formula, not perceived quality on a given laptop screen.

## MSAA: resolve before or after tone mapping, and in which order does everything run?

### Takeaway
Do both: a plain average feeds bloom and metering, and the visible picture is still tone mapped per sample, with bloom mixed into each sample first. This keeps lamp edges smooth and costs only one small extra resolve.

### Cited Findings
- Averaging raw HDR samples lets bright ones dominate; tone mapping first can make dark objects look thicker against a bright sky. With per-sample tone mapping, bloom and exposure need the unresolved samples — [Pettineo, Oct 2012](https://therealmjp.github.io/posts/msaa-resolve-filters)
- Reversible resolve: multiply each sample by `1/(1+max(r,g,b))`, average, then multiply the result by `1/(1-max(r,g,b))`. `max` instead of luma avoids hue shifts between equally bright colours. Bright edges shrink slightly instead of growing — [Timothy Lottes, AMD GPUOpen, Jan 2016](https://gpuopen.com/learn/optimized-reversible-tonemapper-for-resolve/)
- Triangular noise 2 LSB wide, made from two random numbers, removes banding. Near pure black and white fall back to a narrower uniform noise, so black stays black — [Mikkel Gjøl, Jan 2022](https://pixelmager.github.io/linelight/banding)
- Frostbite graded in a 33³ 10-bit table with PQ input spacing, so entries are evenly spaced for the eye — [Fry, GDC 2017](https://www.slideshare.net/slideshow/high-dynamic-range-color-grading-and-display-in-frostbite/72997674)

### Inferences
**Own calculation: edge of a lamp (50) against a wall (0.05), 0 to 4 of 4 samples covered, 8-bit result with an AgX variant (Blender's curve, contrast 1.15)**

| Way | 0 | 1 | 2 | 3 | 4 | Edge |
|---|---|---|---|---|---|---|
| Plain average, then tone map | 59 | 249 | 250 | 250 | 250 | No anti-aliasing at all |
| Reversible (Lottes), then tone map | 59 | 155 | 198 | 230 | 250 | Good |
| **Tone map each sample, then average** (now) | 59 | 142 | 187 | 222 | 250 | Best, exact in light |

- Today's per-sample way is the best one for the picture. Don't give it up for bloom.
- The reversible resolve is only right for the visible image. As a source for bloom it loses up to 91 % of a small lamp's light (table in the bloom section).
- Bloom is smooth, so one value per pixel is enough for all 4 samples.
- **Order reasons:** bloom happens in the eye or lens, so before exposure and tone mapping. Exposure is a plain factor and may sit on either side of bloom. Grading that should feel like light goes before tone mapping, display tweaks after. Sharpening after tone mapping avoids dark rings around lamps. Grain after sharpening, or it gets sharpened. Dither last, at the size of the final pixels.
- The existing full-screen effects can stay after tone mapping, as long as their in-between images are RGB10A2 or RGBA16F. An RGBA8 step before the dither brings the bands back, which shows most in dark halls.
- With contrast 1.15 a dark wall spans codes 10 to 40, so a soft lamp falloff has only about 30 steps. Dither is a must with these lights, not a luxury.
- Cost control: if 4 tone maps ever get too expensive, compare the 4 samples and do the loop only where they differ.
- Both APIs: OpenGL reads `sampler2DMS`, Vulkan the same with a sampled multisampled image, or a subpass input. No extension is needed.

### Gaps
- No published cost of a 4-sample custom resolve on this class of card. The 0.03 to 0.06 ms for the extra plain resolve is an estimate.

## Eye effects (dazzle, night colours): do they really look better?

### Takeaway
Dazzle comes for free from separate adaptation speeds. The night colour shift has shipped well in Ghost of Tsushima and has a free implementation, but should stay subtle and only on for moonlit places. No test was found that proves viewers prefer it.

### Cited Findings
- Ghost of Tsushima added a night colour shift so that night "feels like night rather than a darker day" and to help visibility in dark areas. It is based on Cao 2008 and Kirk/O'Brien 2011, and adds a rod signal to the HDR colour — [Patry, 2021](https://www.advances.realtimerendering.com/s2021/jpatry_advances2021/index.html)
- Constants: `g = 1/sqrt(1 + 0.33/m*(q + k*qR))`, m = (0.63721, 0.39242, 1.6064), k = (0.2, 0.2, 0.29), K = 45, S = 10, k3 = 0.6, rw = 0.139, p = 0.6189 — [Patry, 2021](https://www.advances.realtimerendering.com/s2021/jpatry_advances2021/index.html)
- Filament has the same model ready under Apache 2.0, with a strength from 0 to 1 and a scale of 380 to map engine units to night levels. It runs inside the colour table, so it costs nothing per pixel — [Filament ColorGrading.cpp](https://raw.githubusercontent.com/google/filament/main/filament/src/details/ColorGrading.cpp)
- The effect in short: at low light the eye's peak shifts to blue and colour fades — [Wikipedia, Purkinje effect](https://en.wikipedia.com/wiki/Purkinje_shift)
- Fast adaptation can be distracting — [Godot docs, read Dec 2026](https://docs.godotengine.org/en/latest/tutorials/3d/environment_and_post_processing.html)

### Inferences
- **Dazzle:** leaving a dark hall for the plain, exposure is still open, so the picture is over-bright for a moment, and bloom grows with it as it is a share of the light. At a speed of 3 this lasts about a second. No extra effect is needed. Cap it with the place's upper limit so it never goes fully white.
- **Dark arrival:** the slower speed of 1 makes a room emerge over 2 to 3 seconds, a strong horror moment at no cost.
- **Night colours:** warm lamps in a moonlit hall look better when the dark parts go cooler and greyer. But it also drains colour from materials the author chose. Start at 0.25 for the moonlit hallway and foggy street, 0 elsewhere. A hand-set grade (shadows slightly blue, saturation 0.9) does nearly the same and is easier to steer.
- Skip: lens dirt, anamorphic streaks, chromatic aberration, afterimages. They imitate a camera or draw attention to themselves.

### Gaps
- No user study or developer survey comparing games with and without these effects was found.

## HDR displays: what is needed so the same chain can feed them later?

### Takeaway
Only the last two steps change: a peak value above 1 in the AgX curve, and a different swapchain encoding. Vulkan can do it properly; in OpenGL it is not a safe target, so treat HDR output as Vulkan only.

### Cited Findings
- Vulkan has the colour spaces `VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT` (scRGB, linear) and `VK_COLOR_SPACE_HDR10_ST2084_EXT` (Rec.2020 with PQ). The program encodes the values itself — [Vulkan reference, read Dec 2026](https://docs.vulkan.org/refpages/latest/refpages/source/VkColorSpaceKHR.html)
- On Windows scRGB, 1.0 = 80 nits and 12.5 = 1000 nits — [Microsoft, High dynamic range](https://learn.microsoft.com/en-ie/Windows/Win32/direct3darticles/high-dynamic-range) (via search summary)
- For OpenGL there is only a half-float window format on Windows, still an open discussion in GLFW — [GLFW issue 1907](https://github.com/glfw/glfw/issues/1907) (via search summary)
- Godot 4.7 (2026) added HDR output without Vulkan on Windows (it uses Direct3D 12 there), and not in its OpenGL renderer. White for normal content is 1.0, the screen's peak is read each frame. Filmic, ACES, soft-light glow and its table-based colour correction can't be used in HDR; Reinhard and AgX can — [Godot 4.7 HDR docs](https://docs.godotengine.org/en/4.7/tutorials/rendering/hdr_output.html), [article](https://godotengine.org/article/hdr-output-arrives-in-godot-4-7/)
- Design goal there: the normal range should look unchanged, HDR only adds highlights — [Godot HDR article](https://godotengine.org/article/hdr-output-arrives-in-godot-4-7/)
- Frostbite: draw UI to its own 8-bit image and combine at the end. HDR10 encoding cost about 0.2 ms on Xbox One S — [Fry, GDC 2017](https://www.slideshare.net/slideshow/high-dynamic-range-color-grading-and-display-in-frostbite/72997674)

### Inferences
- Own calculation: with a peak of 4 (for example 800 nits on a screen with 200-nit white), greys up to 0.18 stay identical and only brighter parts rise (scene 1.0 goes from 0.60 to 0.87, scene 4 from 0.87 to 2.12). So one tuned look serves both screen types.
- **To do now so nothing blocks it later:** keep `peak` as a uniform (1.0), keep everything after tone mapping in RGBA16F or RGB10A2, never clamp to 1 in effects, clamp to `peak`; draw UI separately at the end; keep bloom independent of the peak.
- **To do later:** ask Vulkan for RGBA16F with the linear extended sRGB space, output `colour * white_nits / 80`; or RGB10A2 with Rec.2020 and PQ. Offer sliders for white (default 200 nits) and peak. Dither to 10 bits.
- PBR Neutral would need a new curve for this, one more reason to move to AgX.

### Gaps
- Which format and colour space pairs NVIDIA's Vulkan driver offers on this laptop wasn't checked. Query the surface formats on the machine.
- Whether the laptop's own screen can show HDR is unknown.
