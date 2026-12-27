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
| 10 | Physics: things fall, land and stack, flat and 3D in one world | Done |
| 11 | Touch messages, steadier stacks, shapes made from models | Done |
| 12 | Creatures that work out their own steps, joints, muscles and trained brains | Done |
| 13 | A walking character for players | Done |
| 14 | Bones, so that people and animals can bend | Done |
| 15 | Muscles, so that people stumble when hit | Done |
| 16 | Creatures with necks, arms, eyes and ears, and a demo of them: [The Brood](../TheBrood/README.md) | Done |
| 17 | The look, part 1: [five places](../LookLab/README.md) for judging the light, with before and after. Sky and fog | Done |
| 18 | The look, part 2: better light, one feature at a time, judged in those places | Begun: all lamps cast soft shadows |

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
| Physics | One world for flat and 3D objects. [Jolt](https://github.com/jrouwe/JoltPhysics), hidden behind Pillar's own components, with our own changes on top | Proven in big games, and has room for our own shapes, joints and rules |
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

## Phases 10 to 16: Physics and creatures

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
- [x] Flat objects in the same world as the 3D ones, and Box2D removed.
- [x] Nothing flies through walls, however fast it is. There is no switch for it.
- [x] "What does this line hit first?", for flat and 3D objects.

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

**One world instead of two.** Until 24 December 2026, flat objects were moved by Box2D and 3D ones by Jolt. They couldn't touch, and everything we add would have been needed twice. Now `PhysicsSystem` does both. A flat object is a slab one metre deep that can only move in X and Y and turn around Z. Its depth in the scene only decides what is drawn in front.

Games made with Box2D have to feel the same. So `Physics2DTests` holds the numbers from Box2D 2.4.2 for falling, slowing down, sliding, rolling, bouncing, kicks, crowds and pushing, and compares. Three things needed extra care:
- Jolt slows things down by a slightly different rule. Pillar converts the number, so that the old settings mean the same.
- Jolt treats flat things smaller than about 2.5 cm as if they were hard to turn. Pillar sets the right value itself.
- A flat circle is a ball inside, because that is faster. It would touch 3D things far in front of the plane, so Pillar rejects those touches.

One step for a flat crowd that pushes to the middle, in Release on the i5-12450HX:

| Enemies | Box2D 2.4.2, one thread | Now, half of the threads |
|---|---|---|
| 200 | 0.20 ms | 0.37 ms |
| 1,000 | 1.5 ms | 1.4 ms |
| 3,000 | 4.8 ms | 3.3 ms |

With one thread each, Box2D 2.4.2 is 1.5 to 2 times faster for crowds. The threads make up for it. The newer Box2D 3 is said to be more than twice as fast as 2.4, but would have been a rewrite as well, and a second world to look after.

**Flying through walls.** Physics looks 60 times a second, so a fast thing can be in front of a thin wall in one step and behind it in the next. Of 200 balls 20 cm wide, thrown at 60 m/s against a wall 20 cm thick, 154 went through. Jolt can check the whole way instead, and does so only for things that move far enough in one step. A pile, a wall and 20,000 falling things took the same time with and without it, so it is now on for everything, and the "Bullet" setting is gone. Now none of the 200 get through.

**Timings** in Release on the i5-12450HX, using half of its 12 threads. One step, 60 times a second:

| Scene | Jolt | Our own part |
|---|---|---|
| Pile of 5,000 mixed shapes, all moving | 9.8 ms | 0.2 ms |
| Wall of 2,000 boxes | 3.8 ms | 0.1 ms |
| 20,000 things in the air | 8.1 ms | 1.1 ms |
| 20,000 pieces of scenery | 0 ms | 0.3 ms |

More threads help less and less: 1 thread needs 34.6 ms for the pile, 4 need 11.4, 6 need 9.7 and 11 need 7.8. Building Jolt for newer processors only (AVX2) gave 2% to 3%, so it isn't done.

Known limits:
- Towers of single things higher than about 20 still sway, and so do shorter ones inside or on top of a heap. Small steps (phase 11) raise that to about 30.
- Changes to components in the inspector can't be undone, as for every component but the transform.

To repeat the timings: `PillarTests --gtest_filter=Physics3DSpeed.* --gtest_also_run_disabled_tests`.

### Phase 11: Touches, steadier stacks and shapes from models

In this order:

- [x] Games hear when two things start and stop touching, flat and 3D alike (`TouchComponent`). "What is in this area?" goes with it (`FindInSphere`, `FindInBox`).
- [x] Many small steps instead of many passes (`SetSmallSteps`), our first change inside Jolt.
- [x] Physics works while the picture is drawn, instead of before it (`SetRunsAlongside`).
- [x] Exact shapes for scenery that never moves, and a shrink-wrap for things that do, made from a mesh. Pillar picks one (`MakeSolid`).
- [x] Several shapes for one body, taken from its children.

**Touches.** Jolt reports everything that is within 2 cm, in every step, and goes silent about things that fall asleep. Pillar turns that into two messages per touch, and a sleeping crate keeps its button pressed. Only objects with a `TouchComponent` take part. If all 5,000 things of the pile listen, an update takes about 3 ms longer.

**Small steps.** Jolt looks for touches once per step and then goes through them 10 times. With small steps it also looks once, but then moves everything 4 or 5 times a little, and goes through the touches 3 times each. What is known as "soft step" in Box2D 3. The numbers, measured in turns on the same computer:

| | As before | 4 small steps | 5 small steps |
|---|---|---|---|
| Pile of 5,000 shapes | 100% | 94% | 107% |
| 96 towers of 20 crates after a minute | 83 at rest, 11 sway, 2 fell | 87 at rest, 9 fell | 95 at rest, 1 fell |
| 96 towers of 30 crates | 37 at rest, 8 sway, 51 fell | 71 at rest, 25 fell | 91 at rest, 5 fell |
| 1,000 kg on five crates of 10 kg | Squashes them | Stands | Stands |

It is off unless a game asks for it, because the usual way is fine for most games and a little better at bouncing: small steps lose up to 4% of the height. Groups that hang together by joints are still solved in Jolt's own way.

**While drawing.** The step that is due next runs in the background. In the demo, 2,000 shapes that are stirred held a picture up for 5.0 ms on average, and now for 0.3 ms. The longest picture went from 27 ms to 12 ms. In return, what the game does shows one step (17 ms) later, which is why it is a switch. Apart from that, everything plays out the same, down to the last digit, and that is tested.

**Shapes from models.** A part becomes a box, ball, capsule or cylinder if it nearly fills one, else a shrink-wrap if it has no dents, else its exact shape. The shrink-wrap is our own code on top of Jolt's: it keeps the corners that matter, up to 256. Choosing the shapes for the 169 solid parts of the largest Matriarch scene takes 0.12 to 0.25 seconds, and building them about as long. A shape is built once for each mesh and shared by all its copies. What falls never gets an exact shape, because hollow things can't be weighed.

Try them in `scripts/View-Physics.cmd`: keys 6 to 9 and 0. For shapes from models, see `scripts/View-Creatures.cmd`, key 8.

### Phase 12: Creatures that work out their own steps

- [x] Legs that bend to reach a point.
- [x] Feet that find the ground, and step when the body has moved on.
- [x] Bodies that hang on their legs like on springs, get pushed, fall and get up. Climbing, and flat creatures seen from the side and from above.
- [x] Joints with limits and motors for everything, flat and 3D (`JointComponent`).
- [x] Creatures with real muscles, and a school that trains a brain for them.
- [x] A test that replays a known walk and warns if an update of Jolt changes it.
- [x] Editor: ready-made creatures, all settings, and a workshop to try out and train them.
- [x] A walk through the Matriarch street.

**Springy feet** are the usual way. Each creature has a clock, and each foot has its moment on it. The rhythm changes from a stroll to a run. A foot that is about to step aims ahead of where the body is going, tries several places on the ground, and takes the best. Two bones are bent by a formula, longer chains by FABRIK. The body is held by springs in the standing feet, worked out so that they stay calm however stiff they are. A hard hit turns the legs into a ragdoll for a while.

500 walking creatures take 0.4 ms per picture for thinking and 0.3 ms for bending their legs, on the i5-12450HX in Release. Standing ones are asleep and cost next to nothing.

**Muscles** are for a few big ones. Every bone is a body with a motor in its joint, and nothing else holds the creature up. Pillar works out a walk and how much each standing foot has to carry. The brain adds corrections, 30 times a second: how much further each foot goes, and how hard it pushes.

**Training** is our own code, without a library: PPO with a small dense network (two layers of 128) on the CPU. 512 copies practise at once, a third of them without a leg or two, half of them on bumpy ground, and all get pushed. Each experience also counts as its mirror image. A lesson takes about a second. Measured after 900 lessons (16 minutes for each animal):

| Falls in a minute | Without a brain | With a brain |
|---|---|---|
| Spider, all six legs | 0 | 0 |
| Spider, one or two legs lost | 7 | 0.9 |
| Dog, all four legs | 2.5 | 0.1 |
| Dog, one leg lost | 52 | 2 |

Half of them walk on bumps here and everyone gets pushed. The numbers vary by about a third from draw to draw. A dog on three legs still falls now and then, and gets up again.

**Giants** need more than larger numbers. The twin of the Matriarch in The Brood weighs 20 tons, and her legs are eleven times as long as the spider's:

- Whatever is large falls slowly. All corrections, the brain's answers and the times in school get slower with the root of the length of the legs (`WalkPlan::GetSlowness`).
- Thin rods that carry tons tremble. `Rigidbody3DComponent::Bulk` makes them harder to turn, without more weight.
- The legs of a model are a little crooked, so its knees are balls in a socket instead of hinges.
- The example shifts its weight like the creature that is worked out.
- She gets up slowly, and the muscles only take over once she stands still.

Her muscles alone walk at the speed that was asked for, 1.43 m/s, and stand pushes of up to 5 m/s. The brain is for what is harder. She practised for 1,600 lessons (182 hours in 47 minutes) with pushes 2.5 times as strong as usual, because she hardly ever fell in the usual school and learned nearly nothing in 275 lessons there.

| | Without a brain | With her brain |
|---|---|---|
| Falls after a push of 7 m/s to the side of her huge limbs, in the street | 12 of 12 | 0 of 12 |
| Falls in a minute, all eight legs | 0.14 | 0.03 |
| Falls in a minute, a quarter without a leg or two | 0.55 | 0.15 |
| Falls in a minute, everyone without a leg or two | 1.4 | 0.6 |

The score of the school is no better with it (0.810 and 0.812), because it takes points off for every foot that isn't where the example has it, and such steps are how she catches herself. So her brain was chosen by pushing her. With a brain she bobs by about 25 cm as she walks, and by 8 without.

Legs are numbered by where they are on the body, because a scene lists its objects in another order once some were deleted. That mistake made good brains fall, and has a test now.

Try them in `scripts/View-Creatures.cmd`. `scripts/Train-Brain.cmd` trains, and `scripts/View-Training.cmd` shows how it goes.

### Phase 13: A walking character

- [x] `CharacterComponent`: walks, climbs steps, stays put on slopes, slides along walls, jumps, crouches.
- [x] Lifts, roundabouts, seesaws and rope bridges carry it. It pushes what a strong person could push.
- [x] Editor: **Entity → Character**, all settings, and steering with the arrow keys while the scene plays.

It is built on Jolt's virtual character, which only asks the physics what is in the way. Ours are the steps, the ride on moving ground, the strength of its push, its weight on what it stands on, the kindnesses for jumping, and crouching below a ceiling. Other things see it as a solid body, so rays, touches and creatures' feet work on it.

One character takes about 0.2 ms a frame, most of it to begin the physics at all. 50 take 0.35 ms and 500 take 2.8 ms, so about 5.5 microseconds each.

Try it in `scripts/View-Walk.cmd`: a playground, the Matriarch street, and a crowd.

### Phase 14: Bones

- [x] Skins and animations from glTF (`Animator`, `Feet`, `.motion` files), also in the editor.
- [x] Mixing by speed and by part of the body, and motions that carry the object along.
- [x] Feet that find stairs and stones, with the same maths as the creatures.
- [x] A person of our own with nine motions, made by a program (`Art/Person`).
- [ ] Left for later: shape keys, such as for faces.

Meshes bend with up to 256 bones, in the vertex shader, from one buffer for the whole frame. So characters with the same mesh and material still share a draw call. Bones are ordinary objects, and anything can hang from them. A corner follows up to four of them and takes 8 more bytes.

| 1,000 people, i5-12450HX and RTX 4050, 1920 x 1080 with shadows | Processor | Graphics card |
|---|---|---|
| All motions | 0.4 ms | |
| Motions, and feet on the ground | 1.4 ms | |
| Drawing them | 1.8 ms | 1.7 ms |
| Drawing them without bones | 1.2 ms | 1.6 ms |

Meshes without bones are as fast as before. `Scene` used to link the whole scene again for every new character. Now only the new objects are linked, and one more person in a crowd of 1,000 takes 0.03 ms.

Try them in `scripts/View-People.cmd`, keys 1 to 3.

### Phase 15: Muscles for people

- [x] A body with weight, worked out from the bones (`PersonComponent`).
- [x] A brain that follows the motions and keeps the balance, and a school that trains it.
- [x] The change from motion to real body and back, without a jump. Falling, lying, getting up.
- [x] Editor: **Add Component → Real body**, with a button to push them.

As long as nothing happens, the motions move the bones, and it costs next to nothing. `PersonSystem` looks 0.12 seconds ahead. Before something hits, 14 bodies with 13 joints take over in the same pose and at the same speed. The motion keeps playing unseen, and the motors pull towards it. The brain (199 numbers in, layers of 256 and 192, 31 out) corrects every joint 30 times a second. After a jolt, the wish goes along with it and then slows down. Somebody who walks gets their steps turned to where they go, and somebody who stands gets steps of their own. So there is always a step to copy, also to the side and back. Once they stand firmly, the motions go on. If they fall, a motion gets them up from the pose in which they lie.

**Training** copies the motions under shoves, which is known as DeepMimic. 1,024 people of different size and strength practise at once, on flat ground, bumps and stairs, while they squat, and with any further motions that a game has (`--motions`). Each direction, standing, walking, running and squatting, has its own difficulty, so that three out of four shoves are caught. All of it together took 9,250 lessons, about 2,100 hours of practice, in six hours on the i5-12450HX.

How many catch themselves, from the average over eight directions with 50 people each:

| | Shove of 0.8 m/s | 1.2 m/s | 1.6 m/s |
|---|---|---|---|
| Standing | 100 % | 99 % | 94 % |
| Walking at 1.4 m/s | 100 % | 94 % | 76 % |
| Running at 3 m/s | 100 % | 98 % | 82 % |

On the course of the school, with stairs, bumps, squats and the hardest shoves, one person falls 2.2 times a minute. Without a brain it is 60 times. Of 64 people each, all stay on their feet while they stand, wave, crouch and walk crouched.

A motion can ask for what no body can do. So before the muscles act, a sudden change is stretched to what gravity allows, the hips move until the weight is above the feet, and feet that have to be somewhere else take a step. Whoever tips over takes steps too: as soon as the spot where they would come to rest (the capture point) leaves their feet.

| On an i5-12450HX, for each step of the physics | |
|---|---|
| 1,000 people moved by motions, all of them watched for hits | 0.4 ms |
| 1 real body with its brain | 0.17 ms |
| 20 | 0.95 ms |
| 100 | 3.5 ms |

Try it in `scripts/View-People.cmd`, keys 4 to 6. `scripts/Train-Brain.cmd person` trains.

### Phase 16: Creatures with a will

- [x] Heads that stay perfectly still while the body walks on below them (`NeckComponent`).
- [x] Arms that feel around, reach, hold, and take turns at being a leg (`ArmComponent`). Soft parts that swing (`SoftComponent`).
- [x] Legs with up to eight parts, and feet with toes that bend to the ground.
- [x] A belly that glides over houses (`Clearance`), lying down (`Spread`), and holding on to walls and roofs (`Holds`).
- [x] Steps that never jump, also when a foot finds a better place halfway or has to go up onto a house.
- [x] `WayMap`: ways along streets, through rooms, up stairs and over roofs.
- [x] The look of a drawing: ink lines, dots in a few colours, light from the back.
- [x] [The Brood](../TheBrood/README.md): the Matriarch, 12 metres high, and her children. Eyes and ears, a will, copying the
  player, learning to stand, and an X-ray that draws all of it over the picture.
- [x] Models and sounds that are made by programs ([Art/Brood](../Art/Brood/README.md)).
- [x] A body that shifts its weight from foot to foot before they lift (`Heft`), and how much each foot carries (`GetLoad`).
- [x] A twin of the Matriarch with real muscles and a trained brain, who walks beside the one that is worked out.
- [ ] Left for later: better plants for the street, and hands for the player. Both have been begun on branches of their own.

It is a demo of movement and of the systems behind it, not a game. Every way of moving, from strolling to hunting to
hanging between two houses, is the same walk with other numbers. No part of it is an animation.

| Measured | |
|---|---|
| Her head while she walks 30 metres | Still in 768 of 1,200 pictures. In those it moves by at most 0.2 mm and 0.02 degrees |
| Her eyes when she looks at you, also upside down or through a window | At most 0.1 degrees beside yours |
| Her belly over a house of 9.9 metres | Just brushes the ridge: it hangs 5.2 metres below her middle, which stays 5.1 metres above the roof |
| The fastest foot of a giant, 60 seconds between houses with turns and shoves | 20 m/s. It was 290 before steps were bent instead of replaced |
| Her eight legs, neck and ten arms | 0.1 ms per picture, and the physics below them 0.17 ms |
| The whole picture at 1600 x 900 (i5-12450HX, RTX 4050) | 2.8 ms of the processor, 2.1 ms of the graphics card |

Try it with `scripts/Play-TheBrood.cmd`. Begin with *Move her yourself* and press **X**.

### Phase 17: A lab for the look

- [x] [The look lab](../LookLab/README.md): a program for walking around while somebody works on the engine. It keeps two looks, *before* and
  *now*, and shows either one or both with a line between them. Every feature has a switch, and the lab measures what each one costs.
- [x] Five places that always stay the same: a dark hallway, a white test chamber, a street in fog, a mansion hall, and a wide plain.
  All are made by programs ([Art/Lab](../Art/Lab/README.md)).
- [x] Things to put anywhere: a person, a child, the Matriarch, crates, a colour card, balls of every surface, lamps, a torch.
- [x] Shaders, models and the engine itself change while it is open (`LiveShaders`).
- [x] A sky with sun and clouds (`SkyComponent`), air that isn't clear (`FogComponent`), and how much light the eye takes in (`CameraComponent::Exposure`).

- [x] Windows can start behind all others or hidden (`WindowProps::Start`), so nothing pops up while somebody does something else.

The lab found two mistakes in the engine before it was finished:

- Surfaces that lay exactly square to a lamp or to the sun got a weave of dark dots, because the distance that keeps a surface from shading itself became 0 there.
- Grass went bald two metres away. The simpler shapes for far away counted how much *area* was lost, and a blade of grass has hardly any. Now every separate piece counts as much as it is wide.

| Measured at 1920 x 1080 (RTX 4050, OpenGL, Release) | |
|---|---|
| Any view of the mansion hall: 24 lamps, 4 of them with shadows | 2.1 to 3.4 ms of the graphics card |
| Any view of the plain: 2.6 million triangles, most of them grass | 0.9 to 3.1 ms |

### Phase 18: Better light

Each one gets a switch in the lab first, and is only kept if it looks better there. The order comes from
[a comparison of all known methods](research/reports/Best%20real%20time%20lighting%20methods.md), with one change: light that bounces comes
before mirrors, because all five places need it.

- [x] Shadows of all lamps, also of those that shine all around. There were four at most, and only for beams.
  - [x] One image for all lamps (`ShadowSheet`). Near and bright ones get large maps, far ones small ones.
  - [x] Three ways for bulbs, to compare them: six flat maps, two bent ones, or rays (`BulbShadows`).
  - [x] Maps in which nothing has changed are kept. A swinging lamp only draws its own again.
  - [x] Soft edges that depend on how large the lamp is.
  - [x] The hidden lamps that stood in for lampshades are gone from the hallway and the mansion hall.
  - [x] A lamp that something hides no longer makes the shadows of others sharp, and soft edges have hardly any grain.
- [x] A glow around bright lamps, and eyes that get used to the dark. 0.3 ms for most pictures, and 1 ms at most.
  - [x] Glow (`SceneFinish::Glow`): the light of a picture, made smaller six times and enlarged again. No threshold, so nothing pops in and out.
  - [x] Eyes (`Eye`) that judge by what is lit, not by dark corners or by lamps. Each place has its own limit, so the hallway stays dark.
  - [x] A second curve for bright light, like film. The clear one stays the default.
  - [x] Noise that hides the stripes in dark walls.
- [x] Light that bounces off walls. Every corner got the same flat light before. 2.4 to 3.8 ms, only with Vulkan.
  - [x] Measuring points (`BounceLight`) in four boxes around the camera catch the light with rays, and every surface asks the eight around it.
  - [x] They know how far they can see, so no light gets through walls. They always look in the same directions, so nothing flickers.
  - [x] What glows gives light, too, unless a lamp stands for it already.
  - [x] An X-ray for light (`LightXray`): where the lamps are, how rays bounce, where one spot gets its light from, and what the measuring points know.
  - [ ] Points that were worked out before, for OpenGL and for graphics cards without rays.
- [x] Darker corners and creases, where little light gets in. 0.8 to 1.5 ms, with OpenGL and Vulkan.
  - [x] The depth of everything is drawn first (`Options::DepthFirst`), and light is only worked out for what one sees. That alone saves 0.5 to 4 ms.
  - [x] Dark corners (`CornerShade`): each pixel looks along three cuts through the picture and notes in 32 bits which directions are blocked. Light gets past behind thin things.
  - [x] Only light from all around gets darker, never that of a lamp or the sun. They have shadows.
  - [x] A camera of a scene keeps the settings, and the editor shows them.
- [x] Mirrors, polished floors and wet streets (`Reflections`). 0.6 to 6.3 ms, only with Vulkan.
  - [x] Every pixel of a smooth surface sends rays to where it mirrors, four for a perfect mirror and one for everything else. What they hit gets the light of all lamps, with shadows.
  - [x] Rough surfaces blur what the rays found, the more the farther away it is. Glass and water take part. A mirror in a mirror only shows a plain colour.
  - [x] Small bulbs are worked out for each pixel and each lamp, and a ray finds out whether one would see them from there. So a wet street has a streak below every lamp, and not only next to a puddle that shows one. A puddle has a weak one around its bulb, too.
  - [x] Mirrors and puddles show the light in the air, but not yet that of the sun.
  - [x] Wet ground (`SceneWetness`, and `WetnessComponent` in a scene): darker, smoother, with puddles where it is flat. Works with OpenGL, too, but nothing is mirrored there.
  - [ ] Mirrors for OpenGL, by drawing the scene a second time from behind the mirror. With Vulkan that would look no better than rays do.
- [x] Beams of light in dusty or foggy air (`LightBeams`). 0.8 to 4.3 ms, with OpenGL and Vulkan.
  - [x] Each pixel looks along its way for the part that a lamp lights, and asks the shadows of that lamp. Sixteen neighbours share what they find, so nothing flickers and nothing lags behind.
  - [x] Works for lamps, spots and the sun, in front of things, sky, glass and nothing at all.

| Milliseconds of the graphics card, 1920 x 1080, RTX 4050, Vulkan, Release | None | Six flat | Two bent | Rays |
|---|---|---|---|---|
| Mansion hall, 24 lamps, hard edges | 2.8 | 7.6 | 11.2 | 23.6 |
| The same, soft edges | | 12.1 | 17.6 | 25.5 |
| Hallway, hard edges | 1.8 | 3.7 | 6.7 | 9.4 |
| The same, soft edges | | 8.8 | 12.4 | 11.1 |
| Test chamber, hard edges | 2.8 | 5.8 | 6.1 | 12.1 |
| The same, soft edges | | 9.3 | 9.5 | 14.3 |

Another program used more than half of the graphics card meanwhile, so only compare these numbers with each other. If every map has
to be drawn again, six flat ones take 1.0 to 5.2 ms and two bent ones 1.7 to 17.5 ms: bent maps need large triangles cut into small ones.

Six flat maps are the default. They are the fastest, work everywhere, and look the same as rays but for tiny details.

Since then, only light that arrives counts when it is decided which shadows may be sharp, and each pixel reads more of the maps.
To pay for that, it stops in the middle of a shadow. Measured again in the same way as before that change, with soft edges and six
flat maps: 17.5 instead of 17.3 to 17.8 ms in the mansion hall, and 12.8 instead of 10.6 to 11.8 ms in the test chamber.

Light that bounces, measured alone on the computer, with soft shadows, glow and eyes switched on:

| Milliseconds of the graphics card, 1920 x 1080, RTX 4050, Vulkan, Release | Without | With |
|---|---|---|
| Hallway, entrance | 6.9 | 9.4 |
| Mansion hall, 23 lamps with shadows | 13.6 | 17.4 |
| Test chamber, 29 lamps with shadows | 10.6 | 13.8 |
| Foggy street | 2.6 | 5.9 |
| Wide plain | 2.9 | 5.6 |

About 1 ms of it is for the points themselves, no matter how large the place is. The rest is for each pixel that asks them.

Dark corners, measured in the same way, with everything above switched on:

| Milliseconds of the graphics card, 1920 x 1080, RTX 4050, Vulkan, Release | Before | Only depth first | With dark corners |
|---|---|---|---|
| Hallway, entrance | 9.4 | 7.8 | 9.2 |
| Mansion hall, 23 lamps with shadows | 17.3 | 13.1 | 14.6 |
| Test chamber, 29 lamps with shadows | 13.7 | 11.0 | 12.3 |
| Foggy street | 5.9 | 5.1 | 6.5 |
| Wide plain | 5.6 | 5.1 | 5.9 |

With OpenGL, the mansion hall went from 15.2 to 12.8 ms, without light that bounces.

Mirrors and beams, measured in the same way, with everything above switched on:

| Milliseconds of the graphics card, 1920 x 1080, RTX 4050, Vulkan, Release | Without | With mirrors | With beams, too |
|---|---|---|---|
| Hallway, entrance | 9.5 | 13.1 | 14.9 |
| Mansion hall, 23 lamps with shadows | 14.8 | 19.7 | 22.2 |
| Test chamber, 29 lamps with shadows | 12.5 | 18.4 | 22.6 |
| Foggy street, dry | 6.6 | 10.2 | 11.0 |
| The same after rain | 6.6 | 11.4 | 12.2 |
| The same at night, wet | 8.6 | 14.9 | 16.7 |
| Wide plain | 7.3 | 8.0 | 8.8 |

The test chamber has clean air, so beams are switched off there at first. With OpenGL, beams take 2.5 ms in the mansion hall. When lamps
send rays for their shadows (`BulbShadows::Rays`), beams do so as well and take 5.6 instead of 1.4 ms in the hallway, and look the same.

## Later: better 2D

Ideas for flat games, collected while Box2D was replaced. None is needed for the phases above.

- Flat colliders that grow with the object's scale, as the 3D ones do. Old scenes need a switch, or they would change.
- A flat collider alone as scenery, without a body.
- Flat capsules, for characters that don't get caught on edges, and lines and chains for ground.
- Rolling resistance for flat balls.
- Platforms that can be jumped through from below.
- Tile maps that become one smooth collider.
- A pixel-art shader that stays sharp when sprites turn.

## Not planned yet

A render graph, which is worth revisiting once there are several drawing passes.

Good next steps: Slug text can be added at any time.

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
| 2026-12-24 | One physics world for flat and 3D objects. Box2D is removed. This replaces "2D physics stays on Box2D" | Everything we add works for both, and they can touch. Flat games feel the same, checked against Box2D's own numbers. Faster from about 1,000 moving things, a little slower below |
| 2026-12-24 | Nothing can fly through walls, without a setting | It costs nothing measurable, and nobody has to find out why a shot got lost |
| 2026-12-24 | Flat objects sit at a depth of 0 for the physics, whatever Z says | Games use Z to decide what is drawn in front. It must not decide what touches |
| 2026-12-24 | A touch is told to the objects that listen, through a component | Nothing to look up, and it costs nothing for all others. The functions run after the physics, so they may delete things |
| 2026-12-24 | Small steps are our own patch to Jolt, and off by default | Four full steps of Jolt do the same but take 3 times as long. Off, every result stays the same as without the patch |
| 2026-12-24 | Physics while drawing is a switch, off by default | It makes pictures come evenly but shows input 17 ms later. Which one matters more depends on the game |
| 2026-12-24 | Creatures get both: springy feet for all, muscles and a brain for a few | Springy feet never fail and are cheap enough for crowds. Muscles look heavier and cope with a lost leg, but cost about twenty times as much |
| 2026-12-24 | The brain corrects a walk that Pillar works out, instead of learning from nothing | It can nearly walk before the first lesson, so minutes are enough on a normal processor |
| 2026-12-24 | The learning is our own code, on the CPU | No library of a gigabyte, no special graphics card, and the finished game only needs a small reader |
| 2026-12-24 | A brain belongs to one kind of body, and says which | One for all bodies would be much larger and take days to train |
| 2026-12-24 | Legs need no physics of their own until they go limp or get muscles | Hundreds of creatures stay cheap, and nobody has to set up ragdolls |
| 2026-12-24 | Pillar picks the solid shape of each part, and the game can choose another one | Most parts are simple, and simple shapes are the fastest. Nobody has to model a second, invisible version |
| 2026-12-24 | The player is a character of its own kind, not a body that gets pushed around | It has to go exactly where the player wants, and never fall over |
| 2026-12-24 | Bones are ordinary objects in the scene | Things can hang from a hand, colliders can sit on a head, and physics can take over any bone. Slower than a hidden list, but 1,000 people still take 0.4 ms |
| 2026-12-24 | Four bones for each corner, in 8 bytes, and only for meshes that have bones | More hardly show, and stiff meshes stay as small as before |
| 2026-12-24 | People follow motions with their muscles, instead of learning a walk of their own | They move the way the artist wants, and one brain works for all motions |
| 2026-12-25 | The real body only takes over when something is about to hit | It looks the same and costs nothing for everybody else. A crowd with bodies for all would need the whole processor |
| 2026-12-25 | After a shove, only the jolt itself changes where they want to go | At first the wish followed the speed of the body. The brain learned to stroll away for ever after every shove, because walking is safer than standing |
| 2026-12-25 | The school keeps a difficulty for each direction, and an exam with the same shove for everybody | The average looked good while nobody ever caught themselves to the back |
| 2026-12-25 | Arms and upper body may only leave the motion freely when somebody is about to fall | With rewards alone, everybody soon went about with their arms spread, because that is safest |
| 2026-12-25 | What a body can't do is taken out of the motion before the brain sees it | Practice didn't help against a crouch that is faster than falling, or a weight beside the feet. It has to work with the motions of any artist |
| 2026-12-25 | A brain that goes on learning keeps still until its adviser has settled | The second network starts from nothing, and its first advice ruined a good brain within 25 lessons |
| 2026-12-25 | One brain for people of all sizes. Its pupils are all different, and everything it sees is measured in lengths of their own legs | Nobody has to train one for their game |
| 2026-12-25 | The Brood is a pure demo of movement and systems, without story, cutscenes or an ending | That is what it is for. The time goes into how they move |
| 2026-12-25 | All ways of moving are one walk with other numbers | Changes between them come for free: she can go from strolling to climbing in the middle of a step |
| 2026-12-25 | Heads are held in the world, not on the body | People find a still head on a moving body uncanny, and it lets eyes look exactly at something |
| 2026-12-25 | How a heavy body shifts its weight is worked out from the timetable of its feet, with the maths of a balanced stick | It leans before a foot lifts, as real ones do. With springs it would only react, and come too late |
| 2026-12-25 | The Matriarch stays worked out. Only her twin has muscles | Muscles have only learned to walk. The other one also climbs, hangs and hunts, and never trips |
| 2026-12-25 | Muscles, their brain and its school get slower with the size of a body | A giant falls slowly. With the hurry of a small animal, its own corrections threw it over |
| 2026-12-25 | A child learns from a diary of what the player does, and only what it could see or hear | Nothing is staged. What it copies, and when, comes from what really happened |
| 2026-12-26 | The look is judged in five places that never change, not in whatever is open at the moment | Two pictures only say something if everything else in them is the same |
| 2026-12-26 | The places are made by our own programs, in the style of well-known games | Nothing may be copied from those games, and free models rarely fit. Ours can also be changed with one number |
| 2026-12-26 | Light is adjusted without the drawing style. That comes on top afterwards | Dots and ink lines hide mistakes in the light |
| 2026-12-26 | A new feature of the light is off until it has a switch in the lab | Everything that was saved before still looks as it did |
| 2026-12-26 | A simpler shape is as wrong as the widest piece that it leaves out, and more if much of the surface is gone | Measured by area, thin things such as grass vanished close to the camera |
| 2026-12-26 | Bulbs cast shadows with six flat maps. Two bent maps and rays stay as choices | All three were tried in the same places. Bent maps save maps but cost more, and rays are exact but take one and a half to three times as long |
| 2026-12-26 | A shadow map is only drawn again if something in it has moved | In most places hardly anything does. In the mansion hall about 20 of 113 are left to draw |
| 2026-12-26 | How much a lamp matters somewhere is judged by the light that arrives there | A bright lamp behind its own shade made the moonlight beside it flip from soft to sharp |
| 2026-12-26 | The hanging lamp in the hallway fades out like a beam, although its shade casts a real shadow | Light that bounces inside a shade makes its edge gentle. This goes away once light can bounce |
| 2026-12-26 | Glow has no threshold, and takes away as much light as it spreads | A threshold makes glow jump when a lamp swings, and glow that only adds makes the whole picture brighter |
| 2026-12-26 | The light for glow is the plain average of the four samples, and the picture still averages after the curve | One of the two alone leaves either jagged lamps or almost no glow around small ones |
| 2026-12-26 | An eye reads the picture back and counts on the processor | No new kind of shader is needed, and it is two pictures late, which nobody sees |
| 2026-12-26 | The clear curve stays the default, and film is a choice | Clear shows the colours as they were painted. Film is better into the sun, and greyer elsewhere |
| 2026-12-26 | Dark corners note blocked directions as 32 bits, instead of one angle for each side | With one angle, everything is as thick as the picture is deep, and every pole gets a dark edge around it |
| 2026-12-26 | Dark corners are worked out for every pixel, in the same pattern each time | Half as many pixels are cheaper but swim along edges, and patterns that change flicker without a mix over time, which would blur everything |
| 2026-12-26 | Where a pixel shows two things, each one takes the shade of the neighbour that is as far away as itself | An average of both leaves a rim around everything |
| 2026-12-26 | The depth is only drawn first if somebody asks for it, or for dark corners. In the lab it always is | It saves a lot where light is expensive, and costs a little where it isn't |
| 2026-12-26 | Where shadows start is a ball around the lamp, and a box of maps must fit inside of it | The corners of a larger box cut holes into lampshades |
