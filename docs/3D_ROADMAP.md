# Pillar 3D roadmap

Agreed on 22 December 2026. This is the plan of record for adding 3D to Pillar. It replaces the proposed steps 2 and 3 in [RENDERER_HANDOVER.md](RENDERER_HANDOVER.md#remaining-work-in-recommended-order).

The team chose the best end result over the quickest route for each design question below.

**To keep this useful:** tick tasks as they land, and record any changed decision in the [decision log](#decision-log) with the reason.

## Where things stand

| Phase | What | Status |
|---|---|---|
| Done | Textured cube on both backends | Done |
| Done | Sprite batcher keeps draw order | Done |
| 0 | Foundations: right GPU, precise depth, timers | Done |
| 1 | 3D transform | Done |
| 2 | Parents and children | Done |
| 3 | Asset registry | Done |
| 4 | Meshes, materials, cameras and mesh rendering | Done |
| 5 | 3D editor | Done |
| 6 | glTF import | Done |
| 7 | Measure and widen test coverage | Done. Still open: an AMD card |
| 8 | Instancing and other tuning | Done |
| 9 | Lamps, sun shadows, smooth edges, many objects | Done |
| 10 | 3D physics: things fall, land and stack | Done |
| 11 | Touch messages, "what does this line hit?", shapes made from models | Planned |
| 12 | Creatures that work out their own steps | Planned |
| 13 | A walking character for players | Planned |
| 14 | Bones, so that people and animals can bend | Planned |
| 15 | Muscles, so that they stumble when hit | Planned |

The [optimisation report](research/reports/Pillar%203D%20rendering%20optimisation.md) explains the numbers and data layouts used below, with the evidence for each.

## Decisions

| Area | Decision | Why |
|---|---|---|
| Transform | One 3D `TransformComponent` for everything | One answer to where an object is |
| Parents and children | Full parenting; children follow parents | Needed for attached objects and imported models |
| Assets | Registry with permanent IDs | Renaming or moving a file must not break scenes |
| Models | glTF, plus built-in shapes | Modern standard that Blender exports |
| Drawing | Materials, sorted draws, instancing | Many looks without new code; copes with many objects |
| Camera | One `CameraComponent` with a projection type | One place that decides the active camera |
| Editor | One viewport with a 2D/3D toggle | One workflow |
| Click selection | Object IDs drawn to a hidden image | Picks exactly what is visible |
| Depth | Reversed (near 1, far 0), 32-bit float wherever the GPU can | Distant surfaces do not flicker; works on AMD |
| Lighting | Forward rendering: light each object as it is drawn | Suits large triangles, sprites, transparency and smooth edges |
| 3D physics | [Jolt](https://github.com/jrouwe/JoltPhysics), hidden behind Pillar's own components, with our own changes on top | Proven in big games, and has room for our own shapes, joints and rules |
| What makes Pillar special | Creatures that work out their own steps, built on our own maths | Easy to see, cheap enough for many at once, and rare as a ready-made part |
| Data sizes | Colour 4 bytes, sprite 40 (once instanced), mesh vertex 16, world matrix 48, object record 64 | Saves memory and CPU copying; instancing needs no rewrite |

## Rules for every phase

- Existing 2D scenes open and look the same. The 2D game plays the same.
- OpenGL and Vulkan both work, from one set of shaders.
- A phase is done when its checks pass in Debug and Release with Vulkan validation on, and the OpenGL-only build compiles. Commands are in the [handover](RENDERER_HANDOVER.md#build-run-and-verify).
- Update the docs that describe what changed.
- Every timing states the GPU, driver and build type. Backends are compared only on the same GPU.
- Up to Phase 8, every feature works on both backends and on the Intel chip. Later features that need mesh shaders, ray tracing or descriptor heaps are optional and Vulkan-only.

## Phase 0: Foundations

- [x] Ask for the fast GPU on OpenGL and Vulkan, and log its name. `PILLAR_GPU=integrated` picks the other one.
- [x] Choose depth formats by asking the driver, 32-bit float first. GPUs without `D24S8` are no longer rejected.
- [x] Reversed depth: clear to 0, compare with "greater", no far plane for perspective cameras.
- [x] CPU, waiting and GPU time per frame, GPU time per pass, and counts of draws, triangles, binds and uploaded bytes (`Renderer::GetStats()`).

**Done when:** all pixel tests pass, both backends log the same GPU, and Vulkan starts when `D24S8` is missing.

Still open: nobody has run it on an AMD card.

## Phase 1: 3D transform

- [x] `TransformComponent` holds only a `vec3` position, a quaternion rotation and a `vec3` scale (40 bytes). Remove the cached matrix and dirty flag.
- [x] Add a `WorldTransformComponent`: a 3x4 matrix (48 bytes), written by one system and never saved.
- [x] Add 2D helpers so game code stays simple: set and get the Z angle, get the 2D position, set X and Y without touching depth.
- [x] Update every user of the old fields, including the editor's `TransformCommand` (undo) and gizmo code.
- [x] Physics writes only X, Y and the Z rotation back from Box2D. Depth and tilt are left alone.
- [x] Sprite depth comes from `Position.z`. `ZIndex` only decides draw order among sprites.
- [x] Bump the scene version from `1.1.0` to `2.0.0`. Old files load with depth 0, Z scale 1 and the old angle as a Z rotation. JSON and binary scenes share this path (binary is MessagePack of the same JSON).
- [x] Do the same for prefabs, and check whether editor templates need it.

**Done when:** an old scene loads, saves and reloads with identical 2D positions, angles and scales, and all existing tests pass.

Editor templates needed nothing: they save through the same component code as scenes.

## Phase 2: Parents and children

`HierarchyComponent` already stores a parent ID, but nothing moves children with their parent.

- [x] The stored transform is relative to the parent. A world transform is calculated from the chain.
- [x] Add an ID-to-entity table to `Scene` and use it in `FindEntityByUUID`, which checks every entity today.
- [x] Keep the parent ID for saving only. On load, turn it into direct entity links plus a level number (how many parents are above).
- [x] Update all world transforms once per frame, parents first, in one pass sorted by level. Recompute everything; no change tracking yet.
- [x] Re-sort after any add, delete or re-parent. EnTT visits the newest component first, and deleting can break the order.
- [x] Combine transforms as matrices, so a turned child under an unevenly stretched parent stays correct.
- [x] Add `ComputeWorldTransform(entity)` for code that needs an exact value mid-frame.
- [x] Rendering, lighting, physics, audio and gameplay code read the world transform.
- [x] When loading an old scene that has parents, convert child transforms to relative ones so nothing moves on screen.
- [x] Reparenting in the editor keeps the object where it is, and can be undone.
- [x] Reject cycles. Deleting a parent deletes its children.
- [x] A physics body on a child writes its result back as a relative transform.

**Done when:** moving, turning and scaling a parent carries its children, and root objects behave exactly as before.

How it differs from the plan: only drawing many meshes at once will read the once-per-frame matrices. Sprites, lights, physics, sound and gameplay ask the scene for the exact value, so nothing is a frame late and existing games need no new call.

Known limits:
- Converting an old file, or reparenting, can't keep a slant exactly. Position is always kept.
- Physics shapes ignore scale, as before, including the parents' scale.
- Creating and duplicating objects in the editor still can't be undone. Moving, reparenting and deleting can.
- Undoing a delete puts the object last in the drawing order. If it overlaps a sprite with the same `ZIndex`, it can come back on the other side of it.

## Phase 3: Asset registry

- [x] Every asset has a permanent 64-bit ID, stored in a small `.meta` file beside it.
- [x] The registry maps ID to path to loaded resource, and loads each asset once.
- [x] Scenes and prefabs save IDs. Old files that store paths are matched to IDs on load.
- [x] The editor moves the `.meta` file when it moves or renames an asset.
- [x] Convert the project's scenes, prefabs, templates and animation files to IDs once. A path saved in an old file can't be matched after the asset has been renamed.
- [x] Open the registry when the editor or a game starts, and close it before the renderer shuts down.
- [x] Components store asset IDs or small handles, not `shared_ptr`.
- [x] Add a cooked-file cache: assets converted once into the form the GPU wants, keyed by asset ID plus a hash of the source and its settings.
- [x] Store import settings in `.meta`: colour or data, pixel art or smooth, compression on or off. Pixel art defaults to uncompressed.
- [x] Use the filter setting when loading.
- [x] A missing asset shows a placeholder and logs which ID was not found.
- [x] Check every file format that stores an asset path, including animation files. Sprites and audio sources store one in scenes, prefabs and templates; animation files store one per frame. The animation component stores a clip name, which survives a rename.

**Done when:** renaming a texture in the editor leaves every scene that uses it working.

How it differs from the plan: components hold the ID and ask the registry when drawing. Prefabs are assets with an ID too. Animation files keep the old path beside the ID, as a hint for people reading them.

## Phase 4: Meshes, materials, cameras and mesh rendering

- [x] Add packed vertex types to the shared API: 8-bit, 16-bit, half float and 10-10-10-2.
- [x] Add per-instance data and an instance count to `DrawIndexed` on both backends. Phase 8 uses it.
- [x] Switch the sprite colour to 4 bytes as the first use of packed types. Allow pixel tests a difference of 1 level in 255.
- [x] `Mesh` (vertex data, indices, parts) with built-in cube, sphere and plane: 16-byte vertices in two streams, 16-bit indices where they fit, a bounding box and sphere, and room for several detail levels.
- [x] Make meshes registry assets, so a component can refer to one by ID.
- [x] `Material` asset (shader, texture, tint, settings), referred to by number when drawing. Each object has one 52-byte record.
- [x] `MeshRendererComponent` referring to both by ID.
- [x] Add a projection type, field of view and perspective near distance to `CameraComponent`. Existing cameras default to orthographic.
- [x] A directional light component.
- [x] A mesh render system that sorts draws by one 64-bit key: pass 4 bits, pipeline 12, material 16, mesh 16, distance 16. See-through draws sort far to near.
- [x] Draw 3D into an off-screen image on both backends. An OpenGL window only has 24-bit depth.
- [x] Separate pipelines for solid, cut-out and see-through. Solid shaders never use `discard`.
- [x] Mipmaps, anisotropic filtering and the Vulkan pipeline cache.
- [x] Reuse descriptor sets with the same contents.
- [x] Compile Vulkan shaders during the build.
- [x] Passes state what they discard. On Vulkan, stop storing unused depth, stop keeping old contents before a clear, and narrow the wait after fetching the next window image.
- [x] Correct lighting under uneven scale (the cube shader assumes even scale).
- [x] Let the sprite batcher accept any camera.
- [x] Draw order: solid 3D with depth testing, then sprites. Sprites placed in the 3D world test depth without writing it, sorted back to front.
- [x] 2D lighting applies to 2D content only for now.

**Done when:** a scene mixing meshes and sprites saves, reloads and renders the same on both backends, checked by pixel tests.

Known limits:
- Sprites are drawn after all meshes, so a sprite behind a see-through mesh covers it.
- The 2D lights only light sprites. Lamps and the sun only light meshes.

## Phase 5: 3D editor

- [x] 2D/3D toggle in the viewport, with a fly camera in 3D.
- [x] 3D move, rotate and scale gizmos (ImGuizmo), with undo.
- [x] Inspector controls for transform, mesh renderer, camera and light.
- [x] Show CPU and GPU milliseconds and the draw count in the viewport, from `Renderer::GetStats()`.
- [x] Click selection through an object-ID image, using the ID in the 64-byte record and reading it back a few frames later.
- [x] Hierarchy panel drag and drop for parenting.

**Done when:** a 3D scene can be built, saved and reopened entirely in the editor, and 2D editing works as before.

## Phase 6: glTF import

- [x] Add `cgltf`, pinned to a version, and list it in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
- [x] Import static meshes, base colour textures and materials as registry assets.
- [x] Keep the model's node tree as parent and child entities.
- [x] Flip the V texture coordinate. glTF starts at the top left; Pillar starts at the bottom left.
- [x] Report unsupported features clearly instead of dropping them silently.
- [x] Add meshoptimizer, pinned, and run it in this order: index, vertex cache, vertex fetch, pack to 16 bytes.
- [x] Generate detail levels on import, with each one's error stored.
- [x] Cook textures: mipmaps first, then BC7 for colour, BC5 for normal maps, BC4 for single channels.
- [x] Read `KHR_mesh_quantization` files.

**Done when:** a textured model exported from Blender appears upright, the right way round and correctly arranged.

Known limits: no animation, no skins, and occlusion maps are left out with a warning. A file that needs an unsupported glTF extension is refused with a message that names it.

## Phase 7: Measure and widen test coverage

- [x] Add a `--benchmark` mode: load a scene, follow a fixed camera path, write a CSV, exit.
- [x] Use the scenes listed in the report. Record the median, 99th percentile, CPU time, GPU time, waits, upload volume and peak memory in Release on both GPUs. An own imported model, 400 times, stands in for Amazon Bistro, which is a large download. To use Bistro, pass it with `--model`.
- [x] Use `IMMEDIATE` presentation when measuring on Vulkan, so no frame cost is hidden.
- [ ] Test on one recent AMD card before claiming support. Not possible on this laptop.
- [x] Move disk and decode work to background jobs if measurements show stalls. They did: one large picture held up the game for 30 to 180 ms.
- [x] Test resizing, minimize and restore, repeated asset replacement and memory pressure.
- [x] Add a Vulkan CI job and keep the OpenGL-only build. CI checks counts (draws, triangles, bytes), never times. The job is `vulkan` in `.github/workflows/build.yml`. Both jobs build with GCC and draw on the processor, so they also catch code that only MSVC accepts.

## Phase 8: Instancing and other tuning

In this order:

- [x] Skip off-screen objects on the CPU, for meshes and sprites.
- [x] Instance sprites (60-byte record) and repeated meshes (52-byte record). The decision log says why these sizes differ from the plan.
- [x] Choose detail levels by size on screen.
- [x] OpenGL: permanently mapped buffers with fences, and state remembered in the engine. Vulkan: grouped, narrower barriers.
- [x] Lower-resolution 3D with full-size 2D, and the 4-byte `R11G11B10F` HDR format as an option.

**Done when:** each change shows a measured gain on the phase 7 scenes. All do except the Vulkan barriers, see below.

### Measured on 23 December 2026

Release build, 1920x1080, no waiting for the screen. RTX 4050 Laptop (driver 617.71) and Intel UHD Graphics 770. Medians of 1 to 9 rounds that take turns. Runs differ by up to about 25% in CPU time and much less in GPU time, so small CPU differences mean nothing.

What a frame costs with everything on, as CPU ms / GPU ms:

| Scene | RTX, OpenGL | RTX, Vulkan | Intel, OpenGL | Intel, Vulkan |
|---|---|---|---|---|
| 10,000 sprites | 1.03 / 0.10 | 0.94 / 0.07 | 1.21 / 1.04 | 1.08 / 1.03 |
| 100,000 sprites | 9.9 / 0.70 | 12.7 / 0.54 | 10.8 / 10.3 | 12.2 / 8.8 |
| 100,000 sprites, 1% in view | 4.2 / 0.87 | 4.2 / 0.58 | 6.7 / 8.5 | 6.5 / 6.5 |
| 10,000 cubes, 1 material | 1.16 / 0.14 | 0.99 / 0.14 | 2.2 / 3.0 | 2.0 / 3.3 |
| 10,000 cubes, 500 materials | 2.4 / 0.31 | 1.4 / 0.15 | 3.2 / 3.9 | 2.6 / 4.0 |
| 3,000 detailed meshes | 0.62 / 0.30 | 0.40 / 0.24 | 1.7 / 6.1 | 1.6 / 6.4 |
| Imported model, 400 times | 0.70 / 0.09 | 0.46 / 0.08 | 1.2 / 1.9 | 1.3 / 2.2 |
| Large lit surfaces | 0.58 / 0.20 | 0.13 / 0.20 | 0.8 / 4.7 | 0.5 / 5.1 |

What each speed-up is worth, as the extra time a frame takes without it:

| Speed-up | Scene | RTX, OpenGL | RTX, Vulkan | Intel, OpenGL | Intel, Vulkan |
|---|---|---|---|---|---|
| Skip off-screen sprites | 100,000 sprites, 1% in view | CPU +153% | CPU +173% | CPU +46% | CPU +74% |
| Skip off-screen meshes | Imported model | GPU +125% | GPU +91% | GPU +48% | GPU +46% |
| Detail levels | Detailed meshes | GPU +387% | GPU +496% | GPU +133% | GPU +141% |
| Mesh instancing | 10,000 cubes, 1 material | CPU +28% | CPU +18% | CPU +9% | CPU +24% |
| One record per sprite | 100,000 sprites | GPU +225% | GPU +248% | CPU +13% | None |
| Mapped buffers (OpenGL) | 10,000 cubes, 500 materials | GPU +27% | - | CPU +51%, GPU +60% | - |
| Remembered state (OpenGL) | 10,000 cubes, 500 materials | CPU +8% to +23% | - | None | - |
| `R11G11B10F` instead of 16-bit HDR | Large lit surfaces | GPU +2% | GPU +1% | GPU +14% | GPU +1% |
| 3D at half size | Large lit surfaces | GPU +54% | GPU +55% | GPU +164% | GPU +157% |

The Vulkan barriers have no switch. Old and new builds were compared: about 1 microsecond of CPU time saved per drawing pass on the RTX, and no difference in these scenes.

Loading the sample game's 210 assets one by one takes 0.6 to 0.7 s. Loading all its textures in the background takes 0.2 s, and the longest frame meanwhile is 4 to 29 ms.

## Phase 9: Lamps, sun shadows, smooth edges and many objects

- [x] Lamps and spotlights (`LampComponent`), up to 128 per picture. The picture is cut into 32 x 18 tiles and the distance into 64 slices. Each has one bit per lamp, filled in by the CPU, and a pixel only looks at lamps whose bit is set in both its tile and its slice.
- [x] Import the lamps and suns of a glTF file (`KHR_lights_punctual`).
- [x] Shadows from the sun: four shadow maps in one 4096 x 4096 picture, each for a part of the view that is farther away and larger. One map for orthographic cameras.
- [x] Smooth edges: four samples per pixel, averaged after the tone curve so that very bright edges are smooth too. Holes in cut-out materials get them as well.
- [x] Controls for all of it in the editor, saved with scenes and prefabs.
- [x] Measure where the time goes with 100,000 objects before deciding on multi-draw indirect.
- [x] Collect, sort and update many objects on several processor cores.
- [x] A small 3D game made without the editor, [templates/GemRun](../templates/GemRun/README.md), that also builds against the installed SDK.
- [x] The sample game draws its sprites through the engine and loads each picture once.
- [x] Screen effects over a 3D scene: a grainy print and a three-colour version, with a demo scene in the sample project.

**Done when:** the Matriarch scene shows its own lamps with shadows and smooth edges on both backends and both GPUs, and all tests pass.

### Why the GPU doesn't write its own draw calls

The plan was multi-draw indirect. Measuring came first. This is one frame of 100,000 cubes before this phase's tuning (CPU, RTX laptop, Vulkan):

| Step | Time | Share |
|---|---|---|
| Work out where every object is | 3.2 ms | 29% |
| Look up its mesh and material, check whether it is in view | 6.0 ms | 55% |
| Sort | 0.7 ms | 6% |
| Lists for the shadow map | 0.5 ms | 5% |
| **Write the draw calls** | **0.3 ms** | **3%** |

Multi-draw indirect replaces only the last line. So the first two were made faster instead: objects out of view are dropped before their material is looked up, and the work is shared between cores from 1,000 objects on. This helps on every GPU and both backends:

| CPU time per frame | Before | After |
|---|---|---|
| 10,000 cubes, 1 material | 1.4 ms | 0.7 ms |
| 100,000 cubes, 1 material | 10.9 ms | 2.5 ms |
| 100,000 cubes, 500 materials | 12.8 ms | 2.9 ms |

**Look at this again** when a real scene spends more than 5 ms collecting and drawing meshes. It then has to be the full version, where the GPU keeps the objects and also decides what is in view. That needs compute shaders, storage buffers and indirect draws in both backends.

### Measured on 23 December 2026, phase 9

Release build, 1920x1080, everything on, as CPU ms / GPU ms. These replace the numbers of phase 8 for meshes, because shadows and smooth edges are now part of every picture.

| Scene | RTX, OpenGL | RTX, Vulkan | Intel, OpenGL | Intel, Vulkan |
|---|---|---|---|---|
| 10,000 cubes, 1 material | 0.80 / 0.59 | 0.72 / 0.59 | 3.3 / 13.0 | 2.1 / 13.5 |
| The same with 100 lamps | 0.78 / 0.65 | 0.70 / 0.64 | 3.3 / 16.1 | 2.5 / 16.3 |
| 100,000 cubes, 1 material | 2.5 / 0.87 | 2.5 / 0.80 | 9.1 / 15.7 | 8.6 / 15.8 |
| 100,000 cubes, 500 materials | 3.9 / 0.87 | 2.9 / 0.86 | 12.6 / 18.1 | 10.5 / 17.9 |
| 3,000 detailed meshes | 0.53 / 1.6 | 0.57 / 1.5 | 1.8 / 24.0 | 1.8 / 24.4 |
| Large lit surfaces | 0.29 / 0.54 | 0.19 / 0.56 | 1.3 / 15.5 | 0.76 / 16.9 |

GPU time saved by switching something off:

| Switched off | Scene | RTX | Intel |
|---|---|---|---|
| Shadows | 10,000 cubes | 42% | 27% to 36% |
| Shadows | 3,000 detailed meshes | 69% to 73% | 35% to 42% |
| Smooth edges | 10,000 cubes | 34% to 36% | 41% to 52% |
| Smooth edges | Large lit surfaces | 31% to 34% | 29% to 37% |
| Full resolution (3D at half size) | Large lit surfaces | 44% to 49% | 51% to 57% |

The Matriarch scene (896,000 triangles, 7 lamps and 2 suns) at 1600x900 on Vulkan takes 0.8 ms on the RTX. The Intel chip needs 23 ms, or 5 ms without shadows, lamps and smooth edges. **A game that should run at 60 pictures per second on such a chip has to offer those as settings.** They are in `Renderer3D::GetOptions()`.

The shadow map draws simpler versions of meshes than the picture does, where its pixels are too coarse to show the difference. That halved the cost of the shadows of detailed meshes on the RTX, from 2.0 to 1.1 ms.

Known limits:
- Only the strongest sun casts shadows. Lamps cast none, so their light goes through walls.
- See-through materials cast no shadow.
- Past 128 lamps in view, the farthest go out.
- Smooth edges only smooth the outlines of shapes. Shiny surfaces can still sparkle.
- Pictures with four samples can't be drawn straight into a window; the engine always goes through its own image.

## Phases 10 to 15: Physics and creatures

Agreed on 24 December 2026. Jolt does the ordinary part: falling, landing, stacking, joints and walking into things. Our own work goes into the special part: creatures that work out their own steps.

**How we change Jolt.** We want to change, tune and extend it, and still be able to take its updates. So, in this order:

1. **Settings and sockets first.** Jolt has room for our own shapes, joints, vehicles, touch rules and threads. Code that uses these lives in Pillar and survives updates.
2. **A patch if there is no socket.** Every change to Jolt's own code is one small file in `patches/jolt/`, with the reason at the top. The build applies them to the exact version of Jolt it downloads. If an update no longer fits a patch, the build stops and names it.
3. **Measure before and after.** A patch for speed needs numbers. Without a gain, it goes.

No Jolt type appears in a header that games include. That keeps games working when Jolt changes, and lets us swap it if we ever have to.

### Phase 10: Things fall, land and stack

- [x] Jolt in the build, pinned to one version, with patches applied by the build. In the SDK too.
- [x] `Rigidbody3DComponent` and `Collider3DComponent`: box, ball, capsule and cylinder. They follow the object's scale.
- [x] A collider without a body is a wall or a floor, so scenery needs only one component.
- [x] Smooth movement on fast screens: physics runs 60 times a second, and what is drawn lies in between.
- [x] Moving an object by hand moves its body, also while playing.
- [x] Locking axes, so that flat characters and 3D objects can share a world.
- [x] Saving, loading, copying and the inspector, with outlines of the shapes in the viewport.
- [x] Our first additions to Jolt: rolling things come to rest, and tall towers stand.
- [x] A demo to play with, and timings.

**Done when:** a stack of boxes stands still, a ball rolls down a slope, a saved scene behaves the same after loading, and 2D games play as before.

**Rolling resistance.** Jolt slows down rolling and spinning only a little and never stops it. Everything that touches has to fall asleep together, so one spinning ball kept a settled pile of 1,000 things awake. Pillar now brakes what rolls, with the force a real ball feels. It uses Jolt's socket for touches, so no patch was needed. The time for one step once the pile looks still, 20 seconds after the start:

| | Awake | Time |
|---|---|---|
| Before | 988 of 1,000 | 1.97 ms |
| After | 0 | 0.04 ms |

It adds about 2% to the time of a pile that moves.

**Towers.** In every step, Jolt goes through all pairs that touch 10 times and pushes them apart. For a tall tower of single crates that isn't enough: it sways for ever and falls over in the end. Pillar now notices towers and gives each one 3 passes per floor. Heaps and walls keep their 10. They don't need more, and with more, a pile of 5,000 took 20% longer. It uses a socket as well: each body may ask for more passes. 24 towers of each height, one minute after they were dropped:

| | 10 crates high | 15 crates high | 20 crates high |
|---|---|---|---|
| Before | 24 at rest | 9 at rest, 3 sway, 12 fell | 2 at rest, 22 fell |
| After | 24 at rest | 23 at rest, 1 sways | 18 at rest, 5 sway, 1 fell |

Tried and dropped, because it didn't help or not enough: going through the pairs from bottom to top (a patch in Jolt), more position passes, a smaller allowed overlap, and two half steps instead of one, which also took more than twice as long.

**Timings** in Release on the i5-12450HX, using half of its 12 threads. One step, 60 times a second:

| Scene | Jolt | Our own part |
|---|---|---|
| Pile of 5,000 mixed shapes, all moving | 9.8 ms | 0.2 ms |
| Wall of 2,000 boxes | 3.8 ms | 0.1 ms |
| 20,000 things in the air | 7.4 ms | 1.1 ms |
| 20,000 pieces of scenery | 0 ms | 0.3 ms |

More threads help less and less: 1 thread needs 34.6 ms for the pile, 4 need 11.4, 6 need 9.7 and 11 need 7.8. Building Jolt for newer processors only (AVX2) gave 2% to 3%, so it isn't done.

Known limits:
- Towers of single things higher than about 20 still sway, and so do shorter ones inside or on top of a heap.
- A collider below an object with a body does nothing yet. Phase 11 joins them.
- Games can't hear about touches yet, so sensors only let things through.
- Changes to components in the inspector can't be undone, as for every component but the transform.

To repeat the timings: `PillarTests --gtest_filter=Physics3DSpeed.* --gtest_also_run_disabled_tests`.

### Phase 11: Touches, lines and shapes from models

- [ ] Games hear when two things start and stop touching, in 3D and in 2D. The 2D listener exists but does nothing yet.
- [ ] "What does this line hit?" and "what is in this area?", for shooting, clicking and finding the floor.
- [ ] Exact shapes for scenery that never moves, and a shrink-wrap for things that do, made from a mesh. Pillar suggests one.
- [ ] Several shapes for one body, taken from its children.
- [ ] Smooth movement for 2D physics as well.

### Phase 12: Creatures that work out their own steps

- [ ] Legs that bend to reach a point.
- [ ] Feet that find the ground, and step when the body has moved on.
- [ ] A spider made of stiff parts that walks through the Matriarch street, then hundreds of them.
- [ ] A test that replays a known walk and warns if an update of Jolt changes it.

### Phases 13 to 15

- **13, walking character:** climbs steps, stays put on slopes, rides on lifts. Jolt has the hard part.
- **14, bones:** read skins and animations from glTF, and bend meshes on the graphics card.
- **15, muscles:** bodies that hold a pose but stumble when hit, from Jolt's ragdolls.

## Not planned yet

A render graph, which is worth revisiting once there are several drawing passes.

Good next steps besides physics: shadows from lamps, and a pixel-art shader that stays sharp when sprites turn. Slug text can be added at any time. If bloom is built, use a chain of half-size images.

Skip for now: everything marked Skip in Group C of the report.

## Decision log

| Date | Decision | Reason |
|---|---|---|
| 2026-12-22 | One 3D transform instead of a separate `Transform3DComponent` | Best end result; cheaper to change now than after more code and scenes exist |
| 2026-12-22 | Asset ID registry instead of path-based shared pointers | Avoids converting saved scenes later |
| 2026-12-22 | Full parenting instead of flattening model hierarchies | Attachments and model structure need it |
| 2026-12-22 | Added Phase 0 and the report's changes to the other phases | Formats are cheap to change before 3D exists and expensive after |
| 2026-12-22 | Reversed 32-bit float depth on both backends | Precision and AMD support |
| 2026-12-22 | `RenderFormat::Depth` and `DepthStencil` name a purpose; the device picks the exact format | Pipelines and targets match on every GPU without callers asking what it supports |
| 2026-12-22 | Colours are 4 bytes (`RGBA8`), not 4 bits; pixel-art sprites stay uncompressed | 4 times smaller with no visible loss; 4-bit channels show steps, and compression harms pixel art |
| 2026-12-22 | 40-byte sprite, 16-byte vertex, 48-byte world matrix, 64-byte object record; sort key 4/12/16/16/16 | Less copying, and identical meshes end up side by side for instancing |
| 2026-12-22 | Forward rendering | Suits large triangles, sprites, transparency and MSAA |
| 2026-12-22 | Instance API, mipmaps and pipeline cache move from Phase 8 to Phase 4 | Shaders, pipelines and texture files depend on them |
| 2026-12-22 | Changing the Z angle of a tilted object keeps its tilt | 2D code and physics can then act on any object safely |
| 2026-12-22 | Files are version `2.0.0`. Transforms are read by their shape, child positions by the version | One reader handles old and new files; positions of children look the same in both |
| 2026-12-22 | 2D systems ask the scene for exact world values; the once-per-frame pass is for mesh drawing | Never a frame late, and existing games need no new call. Costs one small matrix per parent |
| 2026-12-22 | `VelocityComponent` is in world units, also for children | Matches physics, bullets and pickups |
| 2026-12-22 | Scenes save the oldest object first, and copies keep the order | Saving and pressing Play used to reverse it, which could swap overlapping sprites with the same `ZIndex` |
| 2026-12-22 | Editor undo finds objects by ID, and Play has its own history | Play, Stop and undoing a delete replace objects; old steps pointed at freed ones |
| 2026-12-22 | Asset IDs are 16 hex digits of system randomness; two files with one ID keep it on the original | Many JSON readers damage 64-bit numbers; copied files are common |
| 2026-12-22 | Mesh positions are 16-bit fractions of the mesh's size, undone inside the object's matrix | 8 bytes instead of 12 at no shader cost. Separate meshes that must meet exactly can show hairline gaps |
| 2026-12-22 | Mipmaps and anisotropic filtering are off unless a texture asks for them | In the smaller copies of a sprite sheet, neighbouring sprites run into each other |
| 2026-12-22 | Sprite colours are limited to 0 to 1 | That is what 4 bytes can hold. No sprite in the engine or game used more |
| 2026-12-22 | `.gitignore` no longer skips `*.meta` | They hold the permanent IDs and must be shared |
| 2026-12-22 | Details filled in while writing: `.meta` files for IDs, delete children with parent, `ZIndex` for sprite order only | Defaults; change them here if preferred |
| 2026-12-23 | A mesh sends 52 bytes per copy (matrix and object number) instead of 64 | Everything else is the same for all copies that share a draw call |
| 2026-12-23 | A sprite sends one 60-byte record, not 40 | It holds two full 3D edges, so tilted and slanted sprites need no second way of drawing. It was 112 bytes |
| 2026-12-23 | Transforms are still all recalculated every frame | 10,000 objects take about as long when all of them move as when none does (0.2 to 0.3 ms apart), so remembering what changed would not pay |
| 2026-12-23 | 3D is drawn in 16-bit HDR by default; `R11G11B10F` is an option | It saved 13% of the GPU time on the Intel chip with OpenGL but only 1 to 2% elsewhere, and it has no alpha and less precise colours |
| 2026-12-23 | Bright colours go through a tone curve that leaves normal colours alone | Sprites and unlit meshes keep the exact colours of their pictures |
| 2026-12-23 | Perspective and orthographic cameras have separate near and far settings | 2D scenes use negative near distances, which mean nothing in perspective |
| 2026-12-23 | Sprites are drawn after all meshes | Simple and fast. A sprite behind a see-through mesh covers it |
| 2026-12-23 | The 2D lights only light sprites, the sun only lights meshes | Two different lighting models; joining them belongs to tiled lights |
| 2026-12-23 | An imported model becomes a folder of normal assets with a prefab | Every part can be reused, renamed and edited like any other asset |
| 2026-12-23 | Files are read and decoded on other threads, but GPU objects are made on the main thread | OpenGL needs that. Decoding is the slow part anyway |
| 2026-12-23 | Drawing order is found with a radix sort of the 64-bit keys, for meshes and sprites alike | Faster for thousands of items, and equal keys keep their order, so nothing flickers |
| 2026-12-23 | Each low-level speed-up can be switched off while running | To measure it, and to find out quickly whether it causes a problem |
| 2026-12-23 | The Vulkan barrier grouping has no switch and stays, although it gains almost nothing today | Keeping both ways would complicate every pass. It pays off once there are more passes, such as shadows |
| 2026-12-23 | Lamps are found with one bit per lamp in each tile and each depth slice, filled in by the CPU | No compute shaders needed, it can't overflow like lists do, and a lamp in the background costs little for what is in front of it |
| 2026-12-23 | Shadow maps are fitted to balls around parts of the view, and move in whole pixels | Edges of shadows stay still when the camera moves or turns. Costs some sharpness |
| 2026-12-23 | Four samples per pixel are on by default, and the tone curve comes before the averaging | Averaging bright light first leaves edges as jagged as before |
| 2026-12-23 | A half-size 3D picture is smoothed at its own size before it is enlarged | Doing both at once read 32 values per pixel and was 20% slower than full size on the Intel chip. Now it saves over half |
| 2026-12-23 | No multi-draw indirect. Collecting on several cores instead | Writing draw calls was 3% of the CPU time with 100,000 objects. See phase 9 for when to look again |
| 2026-12-23 | An installed SDK brings the Vulkan files that games link with | Games made with it needed a Vulkan SDK of their own to build |
| 2026-12-23 | `PILLAR_RENDERER` counts for every program that doesn't choose a backend itself | Programs with their own window title ignored it |
| 2026-12-23 | The sun keeps four large shadow maps | Tried side by side with fewer, smaller and cheaper ones. Two small maps for the far parts also look good and can be taken when a game needs the time |
| 2026-12-24 | Jolt for 3D physics, not Box3D or our own | Proven in big games, a ready walking character and ragdolls, and free slots for our own shapes and joints. Box3D was faster in one outside test, but is at version 0.1 and has no such slots |
| 2026-12-24 | Our changes to Jolt are patches that the build applies, not a copy of its code | We can change anything and still take updates. A copy would have to be merged by hand each time |
| 2026-12-24 | Creatures that work out their own steps are Pillar's special part | People see it at once, and its first level is our own maths |
| 2026-12-24 | Rolling resistance on every collider, 0.02 unless changed | Without it a single ball keeps a whole pile awake, and balls roll for ever |
| 2026-12-24 | More passes only for towers, not for everything | As steady as 50 passes for all, and piles stay as fast as before |
| 2026-12-24 | 2D physics stays on Box2D, next to Jolt | Existing games keep working. New games can put flat objects into the 3D world by locking axes |
