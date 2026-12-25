# Pillar's changes to Jolt

Every `.patch` file here is applied to Jolt when CMake downloads it, in the order of the names.

| Patch | What it does |
|---|---|
| `0001-small-steps` | Solves touches in many small steps, so that heavy things stand on light ones and tall towers stay up. `PhysicsSystem::SetSmallSteps` switches it on |

**First look for a socket.** Jolt has room for our own shapes, joints, vehicles, touch rules, threads and memory. Code that uses these lives in `Pillar/src/Platform/Jolt/` and survives updates. A patch is for what can't be done that way.

## Make a patch

1. Build once, so that the code is there: `build/<name>/_deps/jolt-src`.
2. Change the code and try it out.
3. In that folder, run `git add --intent-to-add .` if there are new files, and then `git diff > ../../../../patches/jolt/0002-short-name.patch`.
4. Write at the top of the file, before the first `diff` line, what it changes and why. For speed, add the numbers from before and after.
5. Build again. CMake starts from Jolt's own files and applies all patches.

A change made straight in `_deps/jolt-src` is lost at the next step 5, so save it as a patch first.

## Update Jolt

Change the commit in `cmake/Jolt.cmake` and build. If a patch no longer fits, the build stops and names it. Then make that patch again for the new version, or drop it if Jolt now does the same.
