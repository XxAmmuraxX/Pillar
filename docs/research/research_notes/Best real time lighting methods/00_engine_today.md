# The engine today (measured or read in its code, 26 December 2026)

This is the starting point for all notes in this folder. It is private: never put the engine's or its author's name into a web search or a form.

- Small C++17 engine by one person. OpenGL 4.5 **and** Vulkan 1.3 from one set of GLSL shaders. Ray queries (`GL_EXT_ray_query`) only on Vulkan, only on cards that have them, with a working fallback for all others.
- Target: RTX 4050 Laptop (6 GB, 2560 cores, 2nd-3rd tier of RT cores), Core i5-12450HX, 1920 x 1080. No AMD card to test on.
- **Forward renderer** with a clustered light grid (32 x 18 tiles, 64 slices, up to 128 lamps). 4x MSAA. HDR target RGBA16F, reversed 32-bit float depth. No G-buffer, no depth prepass, no motion vectors, no temporal anti-aliasing, no normals target. Resolution can be lowered (0.25 to 1) and is then sharpened up.
- Metallic-roughness materials with normal maps, also skin with light that shines through.
- **Direct light is good already**: sun with 4 cascades, any number of spot and point lamps with cached shadow maps on one shared 4096 sheet, contact-hardening soft shadows, or ray-queried shadows instead.
- An acceleration structure of the whole scene (static and skinned meshes) is already built and updated each frame for ray queries. Ray hits only answer "is something in the way" so far: no material or texture lookup at a hit yet.
- **Indirect light is one flat ambient colour.** Smooth surfaces mirror that same flat colour, so mirrors are black, and polished wood and wet asphalt mirror flat grey.
- Tone mapping: Khronos PBR Neutral, done per MSAA sample when resolving. Exposure is a fixed number. No bloom.
- Fog: distance and height fog with one colour and a glow around the sun. Lamps don't light it.
- Full-screen effects run after tone mapping. Compute shaders exist, but only for bending meshes so far (both APIs).
- Cost now, 1080p, with soft shadows: 6 to 18 ms on the graphics card, with another program using the card at the same time. So likely 4 to 10 ms alone. A whole budget of 16.6 ms (60 pictures a second) leaves very roughly 6 to 10 ms for all new light.
- Test places: a narrow dark hallway with a swinging lamp, mirrors and moonlight through a window (in the spirit of P.T.); a white test chamber with flat lamps; a foggy street with wet asphalt and street lamps; a mansion hall with 24 lamps, a chandelier, polished floor and columns; a wide sunlit plain with ruins.
- Lamps and objects move at runtime and levels are made in an editor, so a long baking step is unwelcome. It isn't ruled out if it clearly looks better.
- Goal of the author: the **best final picture**, not the quickest way. But it must stay feasible for one person, and run on this laptop. Each feature gets a switch and a before/after view.
- Licence: the engine is open source on a public repository. Third-party code needs a permissive licence.

## Corrections, found in the code after the notes were written

- **Tone mapping** uses only the bright half of Khronos PBR Neutral. Everything up to 0.8 stays as it is, so it does not crush dark greys.
- **Compute shaders** run only inside the Vulkan ray code. OpenGL has none yet. Visible meshes bend in the vertex shader.
- **Ray hits** already look up texture coordinates and a texture for materials with holes.
- **With ray shadows on**, no shadow maps of lamps are drawn.
- **The graphics layer** has one colour image per pass, no image writes from shaders, no 3D textures and no 10-bit format.
