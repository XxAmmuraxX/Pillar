# CPU side of a fast 3D engine, and how to measure it

Researched 22 December 2026.

**How to read the tags**
- `[Independent]` = measured by someone who does not sell the thing measured.
- `[Vendor]` = measured or claimed by the maker.
- `[Old]` = 2020 or earlier. Direction probably holds; exact numbers may not.
- `[Own]` = micro-benchmark written and run for these notes on the development laptop. Method and limits are in the first section, under "Own benchmark: method". No URL exists for these.
- "Unsourced" or "inference" = not backed by a citation; treat as advice.

## Transform hierarchies

### Takeaway
Store the local transform (position, quaternion, scale) as the only editable truth. Compute world matrices once per frame in one pass that visits parents before children, using entity handles rather than UUIDs. On this laptop that costs about 0.3 ms for 10,500 entities with EnTT pools and about 0.08 ms with flat arrays, against 1.3–1.6 ms when each entity looks its parents up by UUID. Dirty tracking and GPU-side tricks are later options, not Phase 2 needs.

### Cited Findings

**Facts read from the engine's code (22 December 2026)**
- `Scene::FindEntityByUUID` is a linear scan over every entity (`Pillar/src/Pillar/ECS/Scene.cpp`, line 114). There is no UUID map.
- `HierarchyComponent` holds only `uint64_t ParentUUID`.
- `TransformComponent` has public fields plus a cached `mat4` and a `Dirty` flag, about 88 bytes. Code that writes a field directly does not set `Dirty`.
- EnTT is 3.13.2, glm is 1.0.1, the project is C++17. No `/arch`, `/fp`, link-time optimisation or glm SIMD setting is set.

**Own benchmark: method**
- CPU: Core i5-12450HX, one thread pinned to a P-core. MSVC toolset 14.52, `/O2`, EnTT 3.13.2, glm 1.0.1 (the engine's pinned versions). Median of 60 repetitions, 3 separate runs; ranges below are the spread of the three medians.
- Scene: trees of 21 nodes, 3 levels deep, entities created in shuffled order. Every world matrix rebuilt from position, quaternion and scale.
- Limits: the laptop was busy with other work (30–74% CPU load), so trust ratios more than absolute times. It is a synthetic scene, not the engine.

**Own benchmark: updating all world transforms, milliseconds** `[Own]`

| Method | 2,100 entities | 10,500 | 105,000 |
|---|---|---|---|
| A. Walk to root, linear-scan UUID lookup (what using `FindEntityByUUID` would give) | 3.2–3.9 | not run (grows with N²) | not run |
| B. Walk to root, hash-map UUID lookup | 0.20–0.23 | 1.3–1.6 | 63–76 |
| C. Walk to root, entity-handle parent | 0.14–0.16 | 0.81–0.96 | 18–29 |
| D. Recursion from roots through child links | 0.07–0.08 | 0.39–0.47 | 12–17 |
| E. EnTT pools sorted by depth, one linear pass | 0.054–0.065 | 0.30–0.36 | 4.6–5.1 |
| F. Flat arrays, parents first, glm `mat4` | 0.033–0.044 | 0.17–0.22 | 1.8–2.0 |
| G. Flat arrays, parents first, 3x4 matrix, hand-written SSE | 0.015–0.018 | 0.075–0.087 | 0.80–0.89 |

- Dirty flags on top of G at 105,000 entities `[Own]`: nothing changed 0.09 ms; 1% of locals changed 0.14 ms; 10% changed 0.50–0.58 ms (25% of matrices rebuilt because children follow); 50% changed 0.92–0.95 ms; 100% changed about the same as no flags. So flags stop paying at roughly half the scene moving, but cost almost nothing here.
- Sorting the EnTT pool by depth `[Own]`: 0.13–0.22 ms once at 10,500 entities, plus 0.15–0.16 ms to make two more pools follow (single timings, not medians). Re-checking an already sorted pool with insertion sort: 0.024–0.028 ms.

**What engines do**
- **Bevy 0.16 (April 2025)**: sets a dirty bit that travels up to the root, then skips any subtree without one, and spreads the rest over threads. Caldera hotel scene, 127,515 objects: 1.1 ms down to 0.1 ms on an M4 Max laptop. `[Vendor]` — [Bevy 0.16 notes](https://bevy.org/news/bevy-0-16/)
- The threading half alone was reported as 3–7x on that scene and that machine, by the author, who also said timings shift a lot from run to run. — [Bevy PR 17840](https://github.com/bevyengine/bevy/pull/17840)
- The dirty-tree half makes spawning many entities and fully moving scenes slower. — [Bevy PR 18589](https://github.com/bevyengine/bevy/pull/18589)
- A follow-up skips dirty tracking when more than 30% of objects moved, claiming about 2x on moving scenes of ~250,000 entities; no milliseconds or hardware given in text. — [Bevy PR 22281](https://github.com/bevyengine/bevy/pull/22281)
- By Bevy 0.19 this is a plain on/off setting, on by default, with a warning that for very dynamic scenes tracking can cost more than it saves. Entities with no parent and no children take a separate cheap path (copy local to world). World values are written only if they actually differ. — [bevy_transform 0.19 source](https://docs.rs/crate/bevy_transform/0.19.0/source/src/systems.rs)
- **Godot (master, December 2026)**: lazy flags. Setting a transform marks all children dirty at once; `get_global_transform` recomputes on read by calling the parent. — [node_3d.cpp](https://github.com/godotengine/godot/blob/master/scene/3d/node_3d.cpp)
- **Unity Entities 6.6**: local position, quaternion and one uniform scale. Non-uniform scale goes in a separate component. World matrices are computed once per frame and can be stale in between, so there is a helper that computes one exact world matrix on demand. — [Unity transform concepts](https://docs.unity.cn/Packages/com.unity.entities@6.6/manual/transforms-concepts.html)
- **flecs**: iterates breadth-first by hierarchy depth. Version 4.1.5 (March 2026) added a storage where children of different parents stay packed together, because the older "one table per parent" layout can make iteration over 10x slower with 1,000 tables than with 1. — [flecs hierarchies manual](https://github.com/SanderMertens/flecs/blob/master/docs/HierarchiesManual.md)
- **Bitsquid (2014)** `[Old]`: chose to update children immediately on every set, so world values are never stale. Cost grows with the square of chain length when a whole chain moves; the author accepted that because entity chains are short (he guessed 5 or fewer). For deferred updates he advised keeping parents before children in the array. — [Bitsquid blog](https://bitsquid.blogspot.com/2014/10/building-data-oriented-entity-system.html)
- **EnTT guidance**: no built-in hierarchy, on purpose. Suggests a component holding parent, first child, next and previous sibling as entity handles, or raw parent pointers if the pool keeps stable addresses. — [EnTT entity docs, v3.13.2](https://github.com/skypjack/entt/blob/v3.13.2/docs/md/entity.md); the author's posts add that full re-sorting is usually unnecessary and an almost-sorted pool suits insertion sort — [ECS back and forth, part 4 insights](https://skypjack.github.io/2019-08-20-ecs-baf-part-4-insights/) `[Old]`
- **Memory layout beats clever code** `[Independent][Old]`: a 55,000-object scene tree went from 17.5 ms to 9.5 ms by packing nodes together (200-byte nodes down to 44) and to 6.2 ms with SIMD matrix maths. No change to what the code does. Removing virtual functions made it slower (7.6 ms). — [Albrecht, Pitfalls of OOP Revisited, 2017](https://docs.google.com/presentation/d/1ST3mZgxmxqlpCFkdDhtgw116MQdCr2Fax2yjd8Az6zM/htmlpresent)

**World matrix format and what to send to the GPU**
- A 3x4 matrix drops the constant last row: 48 bytes instead of 64. Unity's batch renderer stores 48-byte matrices — [Unity blog](https://unity.com/en/blog/engine-platform/batchrenderergroup-sample-high-frame-rate-on-budget-devices). Bevy sends a 3x4 matrix per mesh and lets a compute shader expand it into the full record — [bevy_pbr mesh.rs](https://github.com/bevyengine/bevy/blob/main/crates/bevy_pbr/src/render/mesh.rs)
- glTF node matrices must split cleanly into translation, rotation and scale; shear is not allowed. A negative determinant flips triangle winding. — [glTF 2.0 spec](https://github.com/KhronosGroup/glTF/blob/main/specification/2.0/Specification.adoc)

**Incremental "render world" updates**
- This means the renderer keeps its own list of drawable objects between frames and touches only those that changed. Bevy 0.16 lists it among the changes that took the Caldera hotel from 33.55 ms to 10.16 ms per frame on a mobile RTX 4090 (Vulkan, Linux). The share due to this one change is not given. `[Vendor]` — [Bevy 0.16 notes](https://bevy.org/news/bevy-0-16/)
- Unreal uploads per-object data to one scene-wide buffer indexed by object ID, so different objects can share an instanced draw. — [Unreal mesh drawing pipeline](https://dev.epicgames.com/documentation/en-us/unreal-engine/mesh-drawing-pipeline-in-unreal-engine)
- Its weak point is many objects changing at once: Unreal users report periodic hitches in that upload step. — [Unreal forum](https://forums.unrealengine.com/t/periodic-hitches-in-updategpuscene-primitives/2554569)
- Unity's system uploads every changed transform. A framework author who also skipped off-screen objects claims 2x in a scene of one million spinning cubes; no hardware given. — [Unity discussion](https://discussions.unity.com/t/gpu-dynamic-upload-culling/1542638)

**Smooth motion with a fixed physics step**
- Keep the previous and current physics state, and draw a blend based on how far the frame is into the next step. — [Fix Your Timestep](https://gafferongames.com/post/fix_your_timestep/) `[Old, still standard]`
- The cost is delay: what is shown is about one physics tick behind. — [Godot interpolation intro](https://docs.godotengine.org/en/stable/tutorials/physics/interpolation/physics_interpolation_introduction.html)
- Godot blends each object's *local* transform and passes the result down to children. Before 4.5 parents did not pass it down, which caused visible jerks. It advises keeping mouse-look out of interpolation. — [Godot advanced interpolation](https://docs.godotengine.org/en/stable/tutorials/physics/interpolation/advanced_physics_interpolation.html)

### Inferences

**Design rules for Phases 1 and 2**

Data:
1. `TransformComponent` holds only local position (vec3), rotation (quaternion) and scale (vec3): 40 bytes. Take the cached matrix and dirty flag out.
2. Add a separate `WorldTransformComponent` holding the world matrix. Only the transform system writes it. Never save it. Prefer 3x4 (48 bytes); `glm::mat4` is fine to start with if access goes through a small wrapper so the format can change later.
3. Keep `ParentUUID` for saving only. At load, turn it into runtime links: parent, first child, next sibling, previous sibling (all `entt::entity`) and depth.
4. Give `Scene` a UUID-to-entity hash map and make `FindEntityByUUID` use it. Never look up a UUID inside a per-frame loop.

Update:
5. One transform system run per frame, after gameplay and physics and before rendering, lights and audio. World values are "as of the last run".
6. Provide `ComputeWorldTransform(entity)`, which walks up the parents, for the few places that need an exact value mid-frame. This is Unity's answer to stale values.
7. Visit parents before children. Start with method E (sorted pools). It keeps the data in EnTT and needs one sort call. Move to method G (flat arrays) only if this step shows up in a profile.
8. Give entities without a parent a fast path: no lookup, just convert local to world. Most 2D sprites will take it.
9. **EnTT trap:** pools iterate from the last element to the first, and deleting moves the last element into the hole. So after a sort, a newly added child is visited *before* its parent, and any delete can break the order. Set an "order dirty" flag on add, remove and re-parent, and re-sort before the next update. Use `entt::insertion_sort` for small changes and the default sort after loading a scene.
10. **Recompute everything first; skip nothing.** At 10,000 entities it is about 0.3 ms or less. Missed dirty flags are a common source of bugs, and the current public fields make them easy to miss.
11. Get the changed list from the *output*: compare the new world matrix with the old one and record the entity only if it differs. This cannot miss a change, and it is what later feeds partial GPU uploads.
12. If skipping is needed later, carry the flag down in the same pass (`dirty = own | parent's`). Do not mark all children on every setter call.

Correctness:
13. Compose world = parent world × local, always as matrices. A rotated child under a non-uniformly scaled parent shears, and position/rotation/scale cannot represent shear. Never rebuild a child from a decomposed world matrix except when re-parenting in the editor; warn there if the result does not match.
14. Physics on a child: local = inverse(parent world) × body world. Box2D is 2D, so reject or warn when a physics body has a parent tilted out of the plane.
15. Interpolation: keep previous and current *local* pose in a separate component only on physics-driven entities. Blend before the hierarchy pass. On teleport or re-parent, set previous = current. Keep the blended value out of `TransformComponent`, or physics will read it back.
16. Reject cycles when setting the parent, not during the update.
17. Normals need the inverse-transpose of the world 3x3 under uneven scale. Build it in the shader or cache it only for objects with uneven scale; do not store it for everything.

**When to send only changed objects.** Uploading everything is 48 bytes × objects per frame. At 10,000 objects that is 0.48 MB per frame (29 MB/s at 60 fps): not worth optimising. At 100,000 it is 4.8 MB per frame (288 MB/s): worth it. If added, remember two frames are in flight, so each change must reach both frame copies, or go through one GPU buffer with an ordered copy.

**World matrices on the GPU.** Sensible: send 48 bytes and derive the normal matrix and combined matrix in the shader. Not sensible here: evaluating the parent chain in compute. It needs one dispatch per depth level, and the CPU still needs world positions for culling, physics and picking. The shared API has no compute yet anyway.

**Fit with the current API.** Without storage buffers or instancing, a 48-byte world matrix plus an object ID fits comfortably in the 128-byte push constant limit. That is the simplest Phase 4 path.

**Complexity:** rules 1–8 low; 9 and 13–15 medium because they are easy to get subtly wrong; flat arrays (G) medium; partial uploads medium-high.

### Gaps
- No published comparison was found of breadth-first against depth-first array order on current CPUs.
- Unity gives no timings for its transform system, and Unreal's `FTransform` page returned no content, so its scale and shear rules are not cited.
- Deeper trees than 3 levels, and real glTF scenes, were not benchmarked.
- No measurement separates "retained render world" from the other Bevy 0.16 changes.

## ECS performance in EnTT

### Takeaway
EnTT 3.13.2 is fast enough for this project. The choices that matter are small, separate components and links by entity handle. Do not jump to EnTT 4.0 now: it needs C++20.

### Cited Findings
- **Versions:** 4.0.0 (23 July 2026), 3.16.0 (20 November 2025), 3.15.0 (19 March 2025), 3.14.0 (23 October 2024). The engine is on 3.13.2 (10 April 2024). — [EnTT releases](https://github.com/skypjack/entt/releases)
- **3.14:** reactive storage, meant to replace `observer`; branch-free sorting; groups no longer swap types they only observe. **3.15:** faster view iteration by skipping more deleted-slot checks. **3.16:** faster `any` and runtime reflection; process module redesigned. **4.0:** C++20 required, old helpers removed, faster destruction of simple types. — [EnTT releases](https://github.com/skypjack/entt/releases)
- 3.16 still builds as C++17. — [EnTT 3.16 CMakeLists](https://github.com/skypjack/entt/blob/v3.16.0/CMakeLists.txt)
- **Views and groups:** a view walks one pool and looks up the others. An owning group keeps several pools in the same order so they can be walked side by side. Docs: single-type views are fastest; groups beat other tools but take over the pool's order; avoid non-owning groups. — [EnTT wiki](https://github.com/skypjack/entt/wiki/Entity-Component-System)
- Third-party benchmark, EnTT 3.13.2, GCC 14.2, 12-core Linux machine, seven systems with mixed components, about 1 million entities: view 40 ms, group 35 ms, runtime view 102 ms, flecs 19 ms. At about 16,000: 0.57, 0.40, 1.46 and 0.12 ms. `[Independent]` — [ecs_benchmark](https://github.com/abeimler/ecs_benchmark)
- Two pools filled in different random orders, simple update `[Own]`:

| Access | 10,000 entities | 100,000 |
|---|---|---|
| view, unsorted | 0.047 ms | 0.77–0.88 ms |
| view, after `sort<A, B>()` | 0.047 ms | 0.60 ms |
| owning group | 0.011–0.012 ms | 0.12 ms |
| plain arrays | 0.007–0.008 ms | 0.07 ms |

- **Component size (hot/cold splitting)**, reading one 12-byte field `[Own]`: at 100,000 entities 0.05 ms from a 12-byte component, 0.39–0.42 ms from a 200-byte one. At 10,000, no difference.
- **Lookups in random order**, per lookup at 105,000 entities `[Own]`: hash map by UUID 25–29 ns, `registry.get` by entity 13–15 ns, plain array index 1.2–1.3 ns. At 10,500: 5.6–6.5, 3.8–4.4 and 0.5–0.6 ns.
- **Pointer stability:** adding components never moves existing ones, because pools are paged. Deleting does, unless the component opts into in-place deletion. Groups refuse to compile with such components. — [EnTT wiki](https://github.com/skypjack/entt/wiki/Entity-Component-System)
- **Sorting:** done in place; a pool owned by a group can no longer be sorted. — [EnTT wiki](https://github.com/skypjack/entt/wiki/Entity-Component-System)
- **Update signals** fire only through functions such as `patch` or `replace`, not when code writes through a reference. — [EnTT entity docs](https://github.com/skypjack/entt/blob/v3.13.2/docs/md/entity.md)
- **Threads:** the registry is not thread-safe in general, but threads may work on different component types, or on the same type if nothing is added or removed. Define `ENTT_USE_ATOMIC` when using threads. — [EnTT wiki](https://github.com/skypjack/entt/wiki/Entity-Component-System)

### Inferences
- Do not put Hierarchy, Transform or WorldTransform in an owning group. Sorting by depth and group ownership exclude each other.
- A group does make sense later for a hot pair that needs no particular order, such as Transform + Velocity.
- In-place deletion would let children hold raw parent pointers, but it gives up groups and leaves gaps. Handles are safer for a student team and fast enough.
- Because fields are written directly today, signal-based change tracking would miss changes. Compare outputs instead (rule 11 above).
- Upgrading to 3.16.0 is low risk for the ECS part. Check use of `observer`, `meta` and `process`. Treat 4.0 as part of a deliberate move to C++20.
- Drop `mutable` cached state from components: it makes `const` access unsafe once threads arrive.

### Gaps
- Release notes give no numbers for the 3.14–4.0 speedups.
- The third-party benchmark uses its own test systems and rounds large results; it says little about rendering.

## SIMD

### Takeaway
SIMD (one instruction working on 4 or 8 numbers) pays in two places here: composing matrices and frustum culling. The gain comes from data layout, not compiler flags. SSE is guaranteed on every 64-bit PC; AVX2 is on 95% of Steam machines, so it should be optional.

### Cited Findings
- **AVX2 availability, November 2026:** AVX2 95.32%, FMA 95.51%, AVX 97.11%, SSE4.2 97.84%, AVX-512F 24.59%. — [Steam Hardware Survey](https://store.steampowered.com/hwsurvey/Steam-Hardware-Software-Survey-Welcome-to-Steam)
- **`/arch:AVX2` alone did nothing measurable for ordinary glm code** `[Own]`: updating 10,500 matrices took 0.18 ms, within the 0.17–0.22 ms range without it. Adding `/fp:fast` gave 0.15 ms.
- **glm's SIMD is off for normal types.** It is used only for aligned types; `GLM_FORCE_INTRINSICS` turns on the SIMD paths and `GLM_FORCE_DEFAULT_ALIGNED_GENTYPES` makes default types aligned. — [glm manual](https://github.com/g-truc/glm/blob/master/manual.md)
- With both switches, 10,500 matrices took 0.12 ms instead of 0.17–0.22 ms. But `vec3` grew from 12 to 16 bytes and the 40-byte transform to 48. `[Own]`
- glm 1.0.2 (October 2025) and 1.0.3 (31 December 2025) improved SIMD support. 1.0.2 changed the direction of quaternion `rotate` and 1.0.3 changed it back. — [glm releases](https://github.com/g-truc/glm/releases)
- Hand-written SSE with 3x4 matrices was about 2.2x faster than default glm in the same flat-array test (0.075–0.087 against 0.17–0.22 ms). `[Own]`
- **How much wider registers help in real code** `[Independent]`: Box2D v3 large pyramid, Ryzen 7950X, 4 workers, August 2024: scalar 1.91 ms per step, SSE2 1.02 ms, AVX2 0.90 ms. SSE2 is about 2x scalar; AVX2 adds 14%. — [Box2D, SIMD Matters](https://box2d.org/posts/2024/08/simd-matters/)
- **On this laptop's E-cores**, 256-bit instructions are split into two 128-bit halves. — [Chips and Cheese, Gracemont](https://chipsandcheese.com/2021/12/21/gracemont-revenge-of-the-atom-cores/)
- **ISPC** (Intel's compiler for SIMD-style C): culling 10,000 boxes took about 0.3 ms against 0.85 ms for plain C++ on a Core i5-6600K. Gathering scattered matrices inside the ISPC code made it slower. `[Independent][Old]` — [bruop, improved frustum culling](https://bruop.github.io/improved_frustum_culling/). Still maintained: 1.32.0 on 13 October 2026. — [ISPC releases](https://github.com/ispc/ispc/releases)
- **RTM** (2.4.0, 1 November 2026) is a SIMD maths library built for animation. — [RTM releases](https://github.com/nfrechette/rtm/releases). Its author found plain scalar quaternion multiply faster than SIMD on the ARM devices he tested, and now always measures scalar first. `[Old]` — [RTM 1.1 post](https://nfrechette.github.io/2019/11/14/realtime_math_11)
- **DirectXMath** (June 2026 release) and **Jolt's maths** (5.7.0, 14 November 2026; needs only SSE2, can be built up to AVX-512) are also active. — [DirectXMath releases](https://github.com/microsoft/DirectXMath/releases), [Jolt README](https://github.com/jrouwe/JoltPhysics)

### Inferences

| Option | Good for | Cost | Fit |
|---|---|---|---|
| Keep glm, write 2–3 SSE helpers (3x4 multiply, build from TRS, batch cull) | The only hot loops | Low; about 100 lines | **Best start** |
| glm aligned types everywhere | Quick 1.4–1.6x on matrix code | Medium; changes `vec3` size, vertex layouts, saved structs and buffer uploads; every module must use the same setting | Avoid as a global switch. Use explicit aligned types locally |
| RTM or DirectXMath | Animation-heavy work later | Medium; second maths library | Later, if skeletal animation comes |
| ISPC | Wide batch loops | Extra compiler in the build | Not worth it now |

- Changing glm's alignment in one module but not another is an ODR and layout bug: the same struct has two sizes. The SDK also exports glm to users, which makes this worse.
- If AVX2 is wanted, compile one culling file with `/arch:AVX2` and pick it at runtime with a CPU check. Do not build the whole engine with it: about 1 in 20 PCs would crash at launch.
- Pin glm deliberately and re-run rotation tests when upgrading past 1.0.1, given the 1.0.2/1.0.3 quaternion reversal.

### Gaps
- No independent, recent comparison of glm, DirectXMath, RTM and Jolt maths was found.

## Spatial structures for culling and queries

### Takeaway
For one camera, a flat list of boxes tested with SIMD is enough up to roughly 100,000 objects: about 0.02 ms at 10,000 and 0.2 ms at 100,000 on this laptop. A tree is faster at every size tested, but the time saved is too small to matter below that, and it must be kept up to date as things move.

### Cited Findings
- **Frustum culling, one P-core, about 25% visible, milliseconds** `[Own]`:

| Method | 1,000 | 10,000 | 100,000 | 1,000,000 |
|---|---|---|---|---|
| Transform 8 box corners per object (common first version) | 0.04 | 0.38–0.43 | 4.3–4.7 | 43–47 |
| Centre/extent box, 6 planes, scalar | 0.004 | 0.10–0.11 | 1.4–1.5 | 14.6–14.7 |
| Same, SSE, one array per field (SoA) | 0.002 | 0.018–0.019 | 0.18–0.22 | 1.9–2.0 |
| Same, AVX2 + FMA | – | 0.009–0.010 | 0.08–0.10 | 1.1–1.2 |
| BVH (tree of boxes), 64 objects per leaf, SSE leaves | 0.001 | 0.004 | 0.023–0.027 | 0.17 |

- With 1.7% visible, the tree's lead at 100,000 grows to about 16x (0.011 against 0.18–0.20 ms). Building that simple tree took 1.5 ms at 10,000 and 24–26 ms at 100,000. `[Own]`
- **Frostbite, GDC 2011** `[Vendor][Old]`: replacing a hierarchical culler with a flat, SIMD, job-based one was 3x faster with one fifth of the code. 15,000 spheres on a 2.66 GHz Core i7: 1.0 ms with one job, about 0.32 ms per job with four. — [Culling the Battlefield slides](https://www.slideshare.net/DICEStudio/culling-the-battlefield-data-oriented-design-in-practice)
- Going from scalar to SIMD culling for 10,000 boxes: 1.1–1.2 ms to 0.3 ms on a desktop; 3.0 to 0.6 ms on a laptop. Culling cut that scene's total frame from 8.2 to 3.3 ms. `[Independent][Old]` — [bruop, frustum culling](https://bruop.github.io/frustum_culling/)
- **Octree or quadtree:** one public test (up to 500,000 objects) found trees hundreds of times faster than a plain list for queries. The octree used over 6x the memory of the quadtree and won only in worlds with real height. The author ended up regretting the octree assumption. `[Independent]` — [acceleration_structure_benchmark](https://github.com/suVrik/acceleration_structure_benchmark)
- **Picking libraries:** tinybvh 1.9.2 has no dependencies and is a few headers. Its author says it builds faster than Embree and traces single rays faster, but calls the results preliminary. `[Vendor]` — [tinybvh](https://github.com/jbikker/tinybvh). Embree is active: 4.5.0 on 17 November 2026. — [Embree releases](https://github.com/RenderKit/embree/releases)

### Inferences

| Technique | Plain meaning | Use when | Downsides |
|---|---|---|---|
| Flat SoA list + SIMD | Test every box, fast | Up to ~100,000 objects per view | Cost grows with object count and number of views |
| Blocks of 64 objects sorted by position, one box per block | Two-level list | 50,000+ mostly static objects | Needs re-sorting now and then |
| BVH | Tree of boxes | Many views (shadow cascades, probes), rays, 100,000+ objects | Must be refitted or rebuilt when things move |
| Loose octree / grid | Fixed cells with slack | Many moving objects of similar size; gameplay neighbour queries | Bad fit for mixed sizes; tuning |

- Why this disagrees with "brute force always wins": Frostbite's old tree touched objects one by one. A tree with big SIMD leaves has none of that cost. The practical point is the same: start flat.
- Plan: after the transform pass, write world-space centre and extent into six float arrays in the same slot order as the render list. Cull that with SSE, output a list of visible indices. About 60 lines, low complexity.
- Build world boxes from the local box with centre' = M × centre, extent' = |M| × extent. No corner transforms.
- Picking: the planned object-ID image already gives exact picking of what is visible. Add tinybvh only when rays are needed (placing objects on surfaces, snapping, gameplay raycasts). Triangle counts here do not justify Embree's extra dependency.

### Gaps
- No 2024–2026 study gives a clean crossover count between flat lists, BVH, loose octree and grid.
- Own tests used randomly spread static boxes and one view. Moving objects and tree refits were not measured.
- tinybvh's speeds are only in images; no Mrays/s figures could be quoted.

## Job systems and threading

### Takeaway
Do not thread transforms or culling yet: both are already well under a millisecond at this project's scale, and waking threads costs tens of microseconds. Thread asset loading first. If a job system is added, enkiTS is the simplest fit for C++17.

### Cited Findings
- **Libraries, December 2026:**
  - enkiTS 1.12 (4 July 2026, first release since 2022): better on CPUs with many threads. C++11, small, no allocations while scheduling, priorities, and tasks pinned to a chosen thread. — [releases](https://github.com/dougbinks/enkiTS/releases), [README](https://github.com/dougbinks/enkiTS)
  - Taskflow 4.1.0 (20 June 2026): since 4.0 it needs C++20. — [Taskflow](https://github.com/taskflow/taskflow)
  - oneTBB 2023.2.0 (28 October 2026). — [releases](https://github.com/uxlfoundation/oneTBB/releases)
- **C++26 `std::execution`** (standard task framework): adopted into the C++26 draft in July 2024; papers in 2026 were still debating what to ship when. — [P2300](https://open-std.org/JTC1/SC22/WG21/docs/papers/2024/p2300r9.html), [P4007R0](https://www.open-std.org/JTC1/SC22/WG21/docs/papers/2026/p4007r0.pdf). MSVC toolset 14.52, installed here, ships no sender headers (checked locally).
- **Scaling is far from perfect** `[Vendor][Old]`: Jolt physics runs 4.9x faster on 8 threads and 5.7x on 16 (8 cores), and stops gaining after about 16 cores because of memory traffic. — [Jolt multicore scaling, 2022–23](https://jrouwe.nl/jolt/JoltPhysicsMulticoreScaling.pdf)
- **Waking workers costs time** `[Independent][Old]`: on a 4-core Windows 10 PC, OpenMP workers started about 20 µs late on average, often dozens to hundreds, and tens of milliseconds under load. — [LLVM OpenMP list, 2020](https://lists.llvm.org/pipermail/openmp-dev/2020-October/003694.html)
- **Recording draws on several threads:** a pass with fewer than about 100 draws is often better recorded in one job. Aim for under 100 command buffers and under 10 submits per frame. `[Old]` — [Writing an efficient Vulkan renderer](https://zeux.io/2020/02/27/writing-an-efficient-vulkan-renderer/)
- **Fibers** (tasks that can pause and resume mid-function): Naughty Dog's fiber jobs plus running game and render work on different frames cut the CPU's critical path from 25 ms to 15.5 ms on PS4. Secondary report of the GDC 2015 talk; 100–200 MB of memory was wasted. `[Old]` — [WorldsFactory](https://www.worldsfactory.net/2015/03/09/naughty-dog-reached-60fps-tlou-remastered/)
- **Pipelining game and render threads:** the render thread works on frame N while the game works on N+1. More throughput, at the price of a frame of delay. Unreal normally runs one frame behind; its extra API thread adds more slack. — [Unreal parallel rendering](https://dev.epicgames.com/documentation/en-us/unreal-engine/parallel-rendering-overview-for-unreal-engine)
- **P-cores and E-cores** (fast and efficient cores; this laptop has 4 + 4). Intel's guide: do not scale thread count to core count; games gain little beyond 6–8 cores; keep render and main work on P-cores; put streaming, decompression and shader compilation on E-cores; avoid hard pinning; balance work dynamically because core types finish at different speeds. `[Vendor]` — [Intel 12th gen game guide](https://www.intel.com/content/www/us/en/developer/articles/guide/12th-gen-intel-core-processor-gamedev-guide.html)
- In one video-encoding test, instructions per clock were 1.72 for the E-core and 2.25 for the P-core, before counting the P-core's higher clock speed. `[Independent]` — [Chips and Cheese](https://chipsandcheese.com/2021/12/21/gracemont-revenge-of-the-atom-cores/)

### Inferences
- Order of work, by value for effort:
  1. Decode images and parse glTF on background threads, then hand results to the main thread for GPU upload. Removes hitches. Low-medium complexity.
  2. Compile shaders and pipelines in the background. Medium.
  3. Parallel culling and transforms when a profile shows more than about 0.5 ms in one of them.
  4. Parallel command recording (Vulkan only) once there are thousands of draws that instancing cannot merge. High.
  5. A separate render thread. High; touches everything. Reducing draw work first is cheaper.
- Rule of thumb: split a job only if one thread needs several times longer than the wake-up cost, so roughly 200 µs or more.
- Hand whole trees to workers, never parts of one, so no child waits on another thread's parent.
- A render thread needs a copied snapshot of render data. A render list with stable slots, filled from the transform pass, is that snapshot. Building it now for one thread keeps the option open.
- Fibers and C++26 executors: skip.
- OpenGL contexts belong to one thread, so parallel recording helps only the Vulkan backend.

### Gaps
- **Thread scaling and E-core speed could not be measured here.** The benchmark process was limited to 3 logical processors, so those results were discarded (details in the measurement section).
- No independent enkiTS against oneTBB against Taskflow comparison was found.
- Epic's page with input-delay figures did not load, so no milliseconds are quoted for pipelining.

## Sorting draws

### Takeaway
Pack the sort order into one 64-bit integer and sort that. Below about 1,000 draws `std::sort` is fine; from about 10,000 a radix sort is 4–5x faster. Instancing shrinks the list enough that this rarely matters.

### Cited Findings
- **Sort key layout** (most important bits first): layer, viewport, translucency, then depth and material. Opaque: material before depth, front to back within that. Transparent: depth first, back to front. The author calls sort cost negligible at 5,000–10,000 draws, and says incremental sorting is not worth the bugs. `[Old]` — [Ericson, Order your graphics draw calls around](https://realtimecollisiondetection.net/blog/?p=86)
- **Depth in few bits:** take the top bits of the float's raw integer form. This groups draws into rough depth ranges, leaving room to sort by material inside each. `[Old]` — [Pranckevičius, Rough sorting by depth](https://aras-p.info/blog/2014/01/16/rough-sorting-by-depth/)
- **Timings**, 16-byte entries (64-bit key plus index), one thread `[Own]`:

| Draws | `std::sort` | Radix sort | `std::sort`, last frame's order with ~2% moved |
|---|---|---|---|
| 1,000 | 0.009 ms | 0.008–0.009 ms | 0.004 ms |
| 10,000 | 0.43–0.51 ms | 0.11–0.13 ms | 0.06–0.07 ms |
| 100,000 | 6.0–7.1 ms | 1.3–1.4 ms | 0.78–0.85 ms |

- Radix sort beat `qsort` by 3.7–5.5x for 64-bit integers in an independent test. `[Independent][Old]` — [Downs, 2019](https://travisdowns.github.io/blog/2019/05/22/sorting.html)
- Unreal pre-builds draw commands for static objects and only picks from them each frame. — [Unreal mesh drawing pipeline](https://dev.epicgames.com/documentation/en-us/unreal-engine/mesh-drawing-pipeline-in-unreal-engine)

### Inferences
- Suggested opaque key: layer (4 bits) | pipeline (10) | material (16) | mesh (18) | depth (16). Suggested transparent key: layer (4) | inverted depth (32) | pipeline (10) | material (18). Use small table indices, not pointers or 64-bit asset IDs.
- Putting mesh in the key makes equal draws neighbours, so instancing later is one linear scan that counts runs.
- **Bucketing instead of sorting:** keep one persistent list per pipeline + material + mesh, and add or remove objects only when they change. Culling then fills each bucket and no per-frame sort is needed for opaque objects. This is the better long-term design once instancing exists.
- `std::sort` is not stable. Add a sequence number to the key where sprite order must hold.
- A radix sort is about 20 lines, low complexity. Skip byte positions that are constant.

### Gaps
- No recent published measurement of how much CPU or GPU time key order saves on current drivers was found.

## Memory

### Takeaway
Reuse per-frame buffers and refer to resources by small handles. Both are cheap to do now and awkward to retrofit. A faster general allocator is a late, optional swap.

### Cited Findings
- **Resource references, 10,000 draws, 200 shared meshes, one thread** `[Own]`: copy `shared_ptr` into a draw list and release 0.098–0.108 ms; raw pointer 0.009–0.010 ms; 32-bit handle with validity check 0.011–0.012 ms.
- MSVC's `shared_ptr` always uses a locked CPU instruction to count, even in a single-threaded program (`_InterlockedIncrement` in the toolset's `xatomic.h`, read locally). — [MSVC STL](https://github.com/microsoft/STL)
- Rough cost ladder: uncontended atomic ~10 ns; contended 40–400 ns; system call ~1,000 ns; forced thread switch ~10,000 ns. `[Independent][Old]` — [Downs, Concurrency cost hierarchy, 2020](https://travisdowns.github.io/blog/2020/07/06/concurrency-costs.html)
- **Allocation, 10,000 blocks of 64 bytes** `[Own]`: `new`/`delete` 0.55–0.61 ms (about 59 ns a pair); frame arena 0.019–0.020 ms (about 2 ns). Refilling a `std::vector` kept from last frame took 0.007 ms against 0.013–0.015 ms for a fresh one.
- **Handles / slot maps:** a handle is an array index plus a generation number that rejects stale use. — [Handle container write-up](https://pr0g.github.io/c++/lookup/handle/2024/01/07/handle-lookup-container.html)
- **mimalloc:** 3.7.2 on 1 December 2026. — [releases](https://github.com/microsoft/mimalloc/releases). Its makers say it outperforms other leading allocators in their own suite. `[Vendor]` — [README](https://github.com/microsoft/mimalloc). Microsoft says it is integrated in Unreal Engine and used in Death Stranding. `[Vendor]` — [Microsoft Research](https://www.microsoft.com/en-us/research/blog/mimalloc-a-high-performance-scalable-memory-allocator-for-the-modern-era)
- **Cache misses:** packing scene nodes together cut a frame from 17.5 to 9.5 ms with no logic change (see the hierarchy section).

### Inferences

| Technique | Complexity | When | Notes |
|---|---|---|---|
| Keep per-frame `std::vector`s and call `clear()` | Very low | Now | Gets most of the arena's benefit |
| Frame arena (one block, bump a pointer, reset each frame) | Low | When profiles show many small per-frame allocations | Never store arena pointers past the frame. With two frames in flight, GPU-visible arenas need two copies |
| Handles for meshes, materials, textures | Medium | Phase 3, with the asset registry | Best moment: components are being changed anyway |
| mimalloc as global `new` | Low | Later | Measure first. Affects DLL boundaries |

- Resource plan: the registry owns the resources; components store a handle or asset ID; the render list stores 32-bit indices. `shared_ptr` can stay at the loading boundary but should not appear in `MeshRendererComponent` or in per-draw code.
- `SpriteComponent` currently holds `std::shared_ptr<Texture2D>`. Iterating by reference costs nothing extra; *copying* the pointer per sprite does. At 10,000 sprites the saving is about 0.1 ms, so this is about design more than speed.
- Deferred deletion fits handles well: retire a slot, then free the GPU object two frames later.

### Gaps
- No independent frame-time comparison of mimalloc against the Windows heap in a game was found. A Doom 3 allocator study exists but its page was unreachable.

## Compiler

### Takeaway
Expect single-digit percentages. Turn on link-time optimisation for shipping builds, keep `/fp:precise` by default, and leave profile-guided optimisation until there is a finished workload to train on.

### Cited Findings
- **Newer MSVC:** toolset 14.51 (March 2026) is 4.3% faster than 14.50 on SPEC integer tests with default settings on x64, and 5.0% with profile-guided optimisation. In an Unreal demo on Xbox Series X, render thread time went from 8.00–8.39 to 7.73–7.95 ms, and whole-frame time from 34.37–34.49 to 34.30–34.35 ms. `[Vendor]` — [MSVC 14.51 post](https://devblogs.microsoft.com/cppblog/c-performance-improvements-in-msvc-build-tools-v14-51)
- **Link-time optimisation** (optimising across source files): up to 3.2%, average 0.9%, on an Unreal 4.21 demo. `[Vendor][Old]` — [Microsoft, 2019](https://devblogs.microsoft.com/cppblog/game-performance-and-compilation-time-improvements-in-visual-studio-2019/)
- **Profile-guided optimisation** (compile using data from real runs): a sample-based version that works on normal release builds arrived in 14.51; Microsoft quotes 5–15% with no benchmark details. `[Vendor]` — [SPGO post, May 2026](https://devblogs.microsoft.com/cppblog/introducing-sample-profile-guided-optimization-in-msvc/)
- **clang-cl against MSVC:** when Chrome switched in 2018, all metrics were within 5% of each other. `[Old]` — [LLVM blog](https://blog.llvm.org/2018/03/clang-is-now-used-to-build-chrome-for.html)
- **`/fp:precise` since Visual Studio 2022** no longer fuses multiply and add by itself. To get FMA with `/arch:AVX2` you must also use `/fp:contract` or `/fp:fast`. `/fp:fast` may break NaN and infinity checks. — [Microsoft Learn, /fp](https://learn.microsoft.com/en-us/cpp/build/reference/fp-specify-floating-point-behavior)
- Hot matrix and culling loops here `[Own]`: `/arch:AVX2` alone no measurable gain on glm code; with `/fp:fast` about 15–20% on glm matrix updates and 15–30% on the AVX2 culler. Changing the data layout gave 2x to 20x.

### Inferences
- Set in CMake for Release: `CMAKE_INTERPROCEDURAL_OPTIMIZATION`. Low effort, slower links.
- Do not set `/fp:fast` globally: physics results and NaN checks would change. Use it per file for culling if wanted.
- Benchmark only in Release or RelWithDebInfo. MSVC Debug builds of glm- and EnTT-heavy code are many times slower and rank options differently (unsourced, general experience).
- Record compiler version and flags with each result; an update alone can move numbers by 5%.
- Adding clang-cl is worth it for extra warnings, not for speed.

### Gaps
- No published clang-cl against MSVC comparison for a game engine from 2024–2026 was found.

## Measurement

### Takeaway
Fix the test conditions before collecting numbers. On this laptop, three things would each spoil results: the two backends run on different GPUs, some processes are limited to 3 of 12 logical processors, and GPU clocks move freely. Then add Tracy plus GPU timestamps, a fixed camera path, and a CSV per run.

### Cited Findings

**Problems found on this machine (22 December 2026)**
- **OpenGL runs on the Intel UHD 770 and Vulkan on the RTX 4050** (from the engine context file). An OpenGL against Vulkan timing currently compares two GPUs.
- **116 running processes had a CPU affinity mask of 0x7**, meaning they may use only logical processors 0–2. These include the terminal, development tools and `sihost.exe`. 62 processes had the full mask (0xFFF). Read directly from Windows; the cause was not identified. Razer Cortex is running and its power plan is active, which makes it a suspect, not a finding.
- Programs normally inherit this limit from whatever starts them, so an engine launched from an affected terminal may get 3 of 12 logical processors.
- The GPU was at 2055 MHz in power state P3 while nearly idle; its supported range is 210–3105 MHz (`nvidia-smi`).

**Tools**

| Tool | Status, December 2026 | Use for | Note |
|---|---|---|---|
| Tracy | 0.15.1, 18 December 2026 | CPU + GPU timeline, everyday use | Best single addition |
| RenderDoc | 1.47, 31 October 2026 | "Why does this frame look wrong", draw counts, state | Its timings are not a benchmark (inference) |
| Nsight Graphics | 2026.4, page dated 27 October 2026, needs driver 620+ | Why a pass is slow on the RTX 4050 | GPU Trace covers OpenGL, Vulkan, D3D12 |
| PresentMon | 2.6.1, 4 December 2026 | Frame times from outside, any API, CSV | Vendor-neutral despite being Intel's |
| Intel GPA | **Discontinued** | – | Final release 2025.1; download withdrawn in 2026 |

Sources: [Tracy](https://github.com/wolfpld/tracy/releases), [RenderDoc](https://github.com/baldurk/renderdoc/releases), [Nsight notes](https://docs.nvidia.com/nsight-graphics/ReleaseNotes/index.html), [Nsight feature matrix](https://docs.nvidia.com/nsight-graphics/UserGuide/appendix.html), [PresentMon](https://github.com/GameTechDev/PresentMon/releases), [Intel GPA](https://www.intel.com/content/www/us/en/developer/tools/graphics-performance-analyzers/download.html)

- The installed driver is 617.71 (`nvidia-smi`), older than the 620 that Nsight 2026.4 asks for.
- **Tracy cost:** about 2.25 ns per zone, by its author's test. `[Vendor]` — [Tracy manual](https://github.com/wolfpld/tracy/blob/v0.15.1/manual/tracy.tex)
- **Tracy on the GPU:** wrap passes in `TracyVkZone` or `TracyGpuZone`, and collect once per frame. For Vulkan use the calibrated context so CPU and GPU line up. OpenGL lines up only once at start and drifts; its optional correction stalls the pipeline about once a second. — [Tracy manual](https://github.com/wolfpld/tracy/blob/v0.15.1/manual/tracy.tex)
- **New in 2026:** 0.14 command-line capture daemon and program sections; 0.15 statistics for GPU zones; 0.15.1 GPU zones in the trace comparison window, which suits before/after checks. — [Tracy releases](https://github.com/wolfpld/tracy/releases)

**GPU timestamps**
- Multiply ticks by `timestampPeriod`, read 64-bit values, reset queries before use, and poll for results rather than waiting. Writing timestamps can itself reduce overlap between passes. Timestamps from different queues cannot be compared. — [Khronos timestamp sample](https://docs.vulkan.org/samples/latest/samples/api/timestamp_queries/README.html)

**Clocks**
- GPU-Z showed an idle GPU at about 300 MHz against 1650–1815 MHz expected. A 2 ms scene jumped to 4–6 ms and back. Mailbox present did not prevent it. Vulkan has no stable-clock call; the author creates a small D3D12 device inside the app and uses its `SetStablePowerState`. `[Independent]` — [Ropert, January 2026](https://mropert.github.io/2026/01/29/benchmarking_vulkan)
- NVIDIA prefers locking core **and** memory clocks with `nvidia-smi --lock-gpu-clocks` and `--lock-memory-clocks` from an administrator console, because `SetStablePowerState` leaves memory unlocked. Reset afterwards with `--reset-gpu-clocks` and `--reset-memory-clocks`. — [NVIDIA](https://developer.nvidia.com/blog/advanced-api-performance-setstablepowerstate)
- CPU turbo and power saving also distort results. A CPU waiting for the GPU may never reach full speed. — [Tracy manual](https://github.com/wolfpld/tracy/blob/v0.15.1/manual/tracy.tex)

**CPU-bound or GPU-bound**
- PresentMon reports `MsCPUBusy`, `MsCPUWait`, `MsGPUBusy` and `MsGPUWait` per frame. — [PresentMon console docs](https://github.com/GameTechDev/PresentMon/blob/main/README-ConsoleApplication.md)
- If frame time is close to GPU busy time, the GPU is the limit. If it is much longer, the CPU (or a frame cap) is. — [TechSpot](https://www.techspot.com/article/2723-intel-presentmon/)

**Statistics**
- Use milliseconds, not fps: 60 to 80 fps saves 4.16 ms; 20 to 40 fps saves 25 ms. — [Albrecht 2017](https://docs.google.com/presentation/d/1ST3mZgxmxqlpCFkdDhtgw116MQdCr2Fax2yjd8Az6zM/htmlpresent)
- "1% low" has no standard meaning. It can be the average of the slowest 1% of frames, or a time-weighted value. The 99th-percentile frame time is unambiguous. — [CapFrameX](https://www.capframex.com/blog/post/Explanation%20of%20different%20performance%20metrics)
- For micro-benchmarks, the minimum is the most repeatable estimate, because noise only adds time. — [Chen & Revels 2016](https://arxiv.org/abs/1608.04295)
- Unrelated details bias results: link order alone made `-O3` look 8% faster or 7% slower than `-O2`. `[Old]` — [course summary](https://cs.cornell.edu/courses/cs6120/2019fa/blog/measurement) of [Mytkowicz et al. 2009](https://sape.inf.usi.ch/publications/asplos09.html)

**Automated regression tests**
- MongoDB dropped a fixed 10% threshold: up to 99% of its alerts were false, depending on how they are counted, and small real changes were missed. It moved to change-point detection, which looks for a lasting shift in the history. — [Daly et al. 2020](https://arxiv.org/pdf/2003.00584)
- Hunter does the same with a t-test and ignores changes under 5%. Moving its tests from shared cloud machines to fixed hardware ended the false alarms (three a month before, none after). — [Hunter, 2023](https://arxiv.org/pdf/2301.03034)
- Godot runs a public benchmark project with JSON output. — [godot-benchmarks](https://github.com/godotengine/godot-benchmarks). Epic's automated performance testing plugin is still labelled experimental. — [Epic forum](https://forums.unrealengine.com/t/automated-performance-testing-plugin-guidance/2666136)

**Public test scenes**

| Scene | Size | Licence | Use here |
|---|---|---|---|
| Crytek Sponza (glTF) | Small | CryEngine Limited License, not open. — [Khronos](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/Sponza) | First import test. Do not ship it |
| Intel Sponza (2022 remake) | 3.71 GB base; curtains, ivy, trees, candles separate | Creative Commons Attribution, per the page. — [Intel](https://www.intel.com/content/www/us/en/developer/topic-technology/graphics-research/samples.html) | Heavy materials; needs texture compression first |
| Amazon Bistro | Exterior 2.83 M triangles, interior 1.05 M | CC BY 4.0. — [NVIDIA ORCA](https://developer.nvidia.com/orca/amazon-lumberyard-bistro) | **Best general stress scene** |
| Activision Caldera | 17.5 M primitives, over 2 billion points; OpenUSD, no textures | Non-commercial, benchmarking allowed. — [Caldera licence](https://github.com/Activision/caldera/blob/main/LICENSE.md) | Object-count stress; needs conversion from USD |
| San Miguel | not confirmed | not confirmed. — [McGuire archive](https://casual-effects.com/data/) | Check its licence before use |

### Inferences

**Before the first number**
1. Make both backends use the same GPU, or label every result with the GPU name. Exporting `NvOptimusEnablement` is the usual fix for OpenGL.
2. At startup, log: GPU and driver, backend, build type, compiler, resolution, vsync, `GetProcessAffinityMask`, and plugged in or on battery. Warn if the affinity mask is not full.
3. Close Razer Cortex and other overlays while benchmarking, and check the mask again. Do not change it on other programs blindly: someone may have set it on purpose.
4. Plug in, use one fixed Windows power mode, vsync off, fixed window size, Release build, Vulkan validation off.
5. Lock GPU clocks to a moderate value, not the maximum; a laptop cannot hold the maximum when hot. Test that locking works: support on laptop GPUs varies.

**What to add to the engine**
6. Tracy behind a CMake option. CPU zones: transforms, culling, sort, record, submit, wait for GPU, present. GPU zones: one per pass. Low complexity, a day or two.
7. Keep your own small timer too: two GPU timestamps per frame, read two frames later. It works without a profiler and feeds the CSV.
8. Pipeline statistics queries (vertices, fragments shaded) are useful for overdraw and culling checks. Use them in a separate run, not while timing.
9. A `--benchmark` mode: load a scene, follow a fixed camera path with a fixed time step, warm up 5 seconds, record 1,000+ frames, write CSV and exit.

**Finding the limit**
10. Halve the resolution: if frame time barely changes, pixels are not the limit. Then skip draw submission: if frame time barely changes, it is game code or waiting. "Wait for GPU" and "present" zones are idle time, not CPU cost.

**Reporting**
11. Report median, 95th and 99th percentile and maximum frame time, plus CPU and GPU time separately. Do not average fps.
12. Run at least five times, alternating old and new (A B A B…), so heating affects both. Treat differences smaller than the spread between identical runs as no difference. In these notes, identical runs differed by up to about 25%.

**Regression tests**
13. In shared CI, check counts, not time: draws, triangles, buffer bytes uploaded, descriptor sets allocated, allocations per frame. These are exact and never flaky. Highest value for effort.
14. Time only on one fixed machine, nightly, and keep the history. Flag a change that is over 5% *and* persists for several runs.

**Suggested scenes**
15. (a) 10,000 sprites; (b) 10,000 cubes with 1 material; (c) 10,000 cubes with 500 materials; (d) 10,000 nodes in 3-level trees, 0%, 10% and 100% moving; (e) Bistro exterior once glTF import works. The synthetic ones separate causes; Bistro shows whether they matter.

### Gaps
- Why 116 processes are limited to 3 logical processors was not established.
- Whether this RTX 4050 laptop accepts `nvidia-smi` clock locks was not tested, because it changes a system setting.
- San Miguel's licence and size could not be read from the archive page.
- No measured cost for pipeline statistics queries was found.
