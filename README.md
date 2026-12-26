# Pillar Engine

<p align="center">
  <strong>A modern C++ game engine framework with OpenGL and Vulkan rendering, audio, physics, and ECS</strong>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/C%2B%2B-17-blue.svg" alt="C++17">
  <img src="https://img.shields.io/badge/OpenGL-4.6-green.svg" alt="OpenGL 4.6">
  <img src="https://img.shields.io/badge/Platform-Windows-lightgrey.svg" alt="Windows">
  <img src="https://img.shields.io/badge/License-MIT-yellow.svg" alt="MIT License">
</p>

---

## Features

- **Rendering System** - OpenGL and optional Vulkan 1.3 backends with batched sprites, lighting and post-processing
- **3D** - Meshes, materials, cameras and sprites in one scene. A sun and lamps with soft shadows and smooth edges, lamps that glow, light that bounces off walls, dark corners, mirrors, wet streets, beams of light in dusty air, eyes that get used to the dark, with culling, instancing and detail levels
- **Editor** - 2D and 3D scenes, undo, prefabs, and import of glTF models from Blender and other programs
- **Audio System** - OpenAL-Soft backend with 2D/3D spatial audio, WAV loading, and volume/pitch controls
- **Entity Component System** - EnTT-based ECS with scene management and component architecture
- **Physics** - Things fall, bounce, stack and get pushed. Flat and 3D objects live in one world, by Jolt Physics. Nothing flies through walls, objects can tell what hit them, and the physics can work while the picture is drawn. Models from Blender become solid by themselves
- **Walking character** - A player who climbs stairs and slopes, rides on lifts, crouches, jumps and pushes crates, in three lines of code
- **Creatures** - Give anything legs, and it finds its own steps over any ground, in 2D and 3D. No animation needed. Big ones can have real muscles and a trained brain, and limp on when they lose a leg. Giants climb over houses, hang between them, and keep their heads perfectly still in the air
- **People and animals with bones** - Import characters with their motions from Blender. They walk, run and wave, blend from one into the other, hold things, and put their feet on stairs and stones. A thousand of them at once. When something hits them, they get real weight and muscles: they stagger, catch themselves or fall, and get up again
- **Event System** - Type-safe event dispatching with keyboard, mouse, window, and audio events
- **Layer Architecture** - Stackable layers for modular game logic
- **ImGui Integration** - Built-in Dear ImGui (docking branch) for debug UI and tools
- **Input System** - Polling API for keyboard and mouse input
- **Asset Management** - Permanent IDs that survive renaming, loading in the background, and textures converted for the GPU

## Prerequisites

- **Visual Studio 2022** with C++ development tools
- **CMake 3.21+**
- **Ninja 1.12.1+**
- **Python 3.x** with jinja2 (`pip install jinja2`)

## Quick Start

### 1. Clone the Repository

```powershell
git clone https://github.com/yourusername/Pillar.git
cd Pillar
```

### 2. Bootstrap (First-Time Setup)

```powershell
.\scripts\bootstrap.ps1
```

This validates prerequisites, sets up the MSVC environment, and configures CMake.

### 3. Build

```powershell
cmake --build --preset windows-debug
```

### 4. Run

```powershell
.\bin\Debug-x64\Sandbox\SandboxApp.exe
```

### 5. Run Tests

```powershell
ctest --preset windows-debug
```

### The Matriarch demo

A street at sunset, printed in a few inks with dark lines around everything. It is an ordinary scene: two
models of the sample project with their own sun, lamps and shadows, and screen effects over them. After building
Sandbox, double-click [`scripts/View-Matriarch.cmd`](scripts/View-Matriarch.cmd), or:

```powershell
$env:PILLAR_DEMO = "matriarch"
.\bin\Debug-x64\Sandbox\SandboxApp.exe
Remove-Item Env:PILLAR_DEMO
```

**F1** opens a panel for the inks, the lines and the other effects. **P** switches the print in dots, **L** the
ink lines, **G** a smoother, grainy print and **T** a version in three colours. **F** makes it night and lights a
torch that points at the mouse. **H** hides the street. The arrow keys turn the view, **W/S** move nearer and
farther, **R** resets everything and **Esc** closes.

### The Brood

A program of its own, about two kinds of creatures. The Matriarch is twelve metres high and walks through a street
on eight limbs. She climbs over houses, hangs between them, and looks through windows. Her children live in a house
there and copy whatever you do. Not one of their movements is an animation. Build the target `TheBrood` in Release,
then double-click [`scripts/Play-TheBrood.cmd`](scripts/Play-TheBrood.cmd), or:

```powershell
.\bin\Release-x64\TheBrood\TheBrood.exe
```

Pick **Move her yourself** first. **F2** to **F8** say how she moves, a click on the road or on a roof says where to,
and **B** pushes her. **X** draws what the systems do over the picture. Everything else is in
[its own readme](TheBrood/README.md).

### The look lab

Five places for judging and adjusting how the engine looks: a dark hallway, a white test chamber, a street in fog, the
hall of a mansion, and a wide plain. Every part of the light has a slider, and every feature a switch. **B** shows how it
was before, and **V** shows both at once. Shaders, models and the engine itself can change while it is open. Build the
targets `LookLab` and `ImportModel` in Release, then double-click [`scripts/Play-LookLab.cmd`](scripts/Play-LookLab.cmd).
Everything else is in [its own readme](LookLab/README.md).

### The 3D physics demo

A wall to shoot at, a pyramid, 420 dominoes, a box full of shapes, and a few machines. Five more scenes
each show one ability:

| Key | Scene |
|---|---|
| **6** | Balls of up to 400 metres a second against walls two centimetres thick |
| **7** | Things that flash when they hit something, a button that opens a gate, and a plate that deletes what touches it |
| **8** | Laser beams that end at what they hit, and blasts |
| **9** | The same towers twice: solved the usual way, and in small steps |
| **0** | 2,000 shapes that are stirred, and a graph that shows how long the picture waits for them |

After building Sandbox, double-click [`scripts/View-Physics.cmd`](scripts/View-Physics.cmd), or set
`PILLAR_DEMO` to `physics` as above.

The left mouse button shoots, and **B** sets off a blast where you look. Hold the right button to look
around, and fly with **W A S D Q E**. **1** to **9** and **0** pick the scene, **R** starts it again,
**Space** drops 100 more shapes, **T** is slow motion and **P** pauses. **G** turns everything grey that
has fallen asleep and costs nothing. **K** lets the physics work while the picture is drawn.

### The creatures demo

Nothing in here is animated. Each foot finds its own place.

| Key | Scene |
|---|---|
| **1** | A spider, a crab, a dog and a two-legged strider on a path with obstacles |
| **2** | A crowd of 200 |
| **3** | Climbing up walls and along a ceiling |
| **4** | Hits, falls and getting up again |
| **5** | Flat creatures, seen from the side and from above |
| **6** | Joints with motors |
| **7** | Muscles and trained brains |
| **8** | A spider in the Matriarch street, where every house, fence and car is solid. Crates fall on the roofs |

After building Sandbox, double-click [`scripts/View-Creatures.cmd`](scripts/View-Creatures.cmd), or set
`PILLAR_DEMO` to `creatures`. The arrow keys steer, **L** tears off a leg, **B** sets off a blast and the
left mouse button shoots. The other keys are those of the physics demo.

### The walking demo

| Key | Scene |
|---|---|
| **1** | A playground: stairs, slopes, a lift, a rope bridge, a roundabout, a low tunnel, crates to push and a seesaw |
| **2** | A stroll through the Matriarch street |
| **3** | A crowd of 300 |

After building Sandbox, double-click [`scripts/View-Walk.cmd`](scripts/View-Walk.cmd), or set `PILLAR_DEMO` to
`walk`. The person finds the way alone until you press a key: **W A S D** or the arrow keys walk, **Shift** runs,
**Space** jumps and **C** crouches. Hold the right mouse button to look around, and turn the wheel to come closer.
**V** looks through the person's eyes. The left mouse button throws a ball, and **B** sets off a blast.

### The people demo

| Key | Scene |
|---|---|
| **1** | One person on a round course with stairs, a slope and stones. A slider sets the speed |
| **2** | All motions side by side |
| **3** | A square with 50 to 2,000 people, and how long they take |
| **4** | One person who gets hit by balls and punches, stumbles over low steps, and gets up again |
| **5** | A way between heavy bags that swing on ropes |
| **6** | 28 people and a boulder of three tonnes |

After building Sandbox, double-click [`scripts/View-People.cmd`](scripts/View-People.cmd), or set
`PILLAR_DEMO` to `people`. In the first scene, **V** waves, **Space** jumps, **G** lies down and gets up
again and **H** picks up a lantern. The arrow keys steer, and **B** shows the bones. Hold the right mouse
button to look around, and fly with **W A S D Q E**.

### Teaching a creature to walk

[`scripts/Train-Brain.cmd`](scripts/Train-Brain.cmd) trains a spider for 10 to 20 minutes. Build the target
`TrainBrain` in Release first. For another body, add `crab`, `dog`, `strider` or a prefab file. Meanwhile,
[`scripts/View-Training.cmd`](scripts/View-Training.cmd) shows the newest brain beside older ones, and the
progress as curves. Add the same name there, such as `dog`. The editor can do it too, in **View → Creature Workshop**.

`scripts/Train-Brain.cmd person` trains the brain that keeps people on their feet. That takes several hours. You
rarely need it, because the one in `Sandbox/assets/brains` works for people of all sizes. `View-Training.cmd person`
shows its curves, but not the people.

`scripts/Train-Brain.cmd matriarch` trains the giant of [The Brood](TheBrood/README.md) in about an hour, and
`View-Training.cmd matriarch` shows how she walks so far.

### Optional Vulkan backend

OpenGL remains the default. To build both backends, install the x64 Vulkan SDK with
shaderc and SPIRV-Reflect sources. Use a developer PowerShell with `VULKAN_SDK` set
to the SDK root, or pass its path as `-DPILLAR_VULKAN_SDK=...` when configuring.

```powershell
cmake --preset windows-debug -DPILLAR_ENABLE_VULKAN=ON
cmake --build --preset windows-debug
ctest --preset windows-debug -R Vulkan --output-on-failure

$env:PILLAR_RENDERER = "vulkan"
.\bin\Debug-x64\PillarEditor\PillarEditor.exe
.\bin\Debug-x64\Sandbox\SandboxApp.exe
Remove-Item Env:PILLAR_RENDERER
```

The launch override applies to default-constructed applications in that shell.
Both backends use the fastest GPU. Set `$env:PILLAR_GPU = "integrated"` to use the power-saving one instead.
With Vulkan, graphics cards that can trace rays can also use those for the shadows of lamps. `$env:PILLAR_RAYS = "0"` turns that off.
See the [renderer API](docs/API_REFERENCE.md#vulkan-backend) for device requirements,
validation, and per-window selection. The [rendering guide](Pillar/docs/Rendering_System_Guide.md#how-vulkan-frames-overlap)
explains how Pillar uploads textures and keeps two Vulkan frames in flight.

The [renderer handover](docs/RENDERER_HANDOVER.md) covers the layers below the scene renderer
and the latest test results. The [3D roadmap](docs/3D_ROADMAP.md) records what was built, why, and what comes next.

## Project Structure

```
Pillar/
├── Pillar/          # Core engine library (static)
│   └── src/
│       ├── Pillar/          # Public API headers
│       │   ├── Events/      # Event system
│       │   ├── Renderer/    # Rendering abstraction
│       │   ├── Audio/       # Audio system
│       │   ├── ECS/         # Entity Component System
│       │   └── Utils/       # Utilities (AssetManager, etc.)
│       └── Platform/        # Platform-specific implementations
│           ├── OpenGL/      # OpenGL rendering backend
│           ├── Vulkan/      # Optional Vulkan rendering backend
│           └── OpenAL/      # OpenAL audio backend
├── PillarEditor/    # Visual scene editor application
├── Sandbox/         # Example application
├── TheBrood/        # Demo of creatures that decide for themselves
├── LookLab/         # Places for judging and adjusting the light
├── Art/             # Scripts for Blender and Python that make models and sounds
├── Tests/           # Unit tests (Google Test)
├── docs/            # Documentation
├── scripts/         # Build and utility scripts
└── templates/       # Project templates
```

## 🎮 Creating a Game

### Using the SDK

1. Build the SDK:
   ```powershell
   .\scripts\build-sdk.ps1 -Config Release -CreateZip
   ```

2. Start from a template: `templates/GemRun/` is a small 3D game in one file, `templates/EmptyProject/` an empty 2D one. The [User's Guide](docs/USERS_GUIDE.md#make-a-game-without-the-editor) explains how

### Basic Example

```cpp
#include <Pillar.h>

class GameLayer : public Pillar::Layer
{
public:
    void OnAttach() override
    {
        m_Texture = Pillar::Texture2D::Create("player.png");
    }

    void OnUpdate(float dt) override
    {
        Pillar::Renderer2D::BeginScene(m_Camera);
        Pillar::Renderer2D::DrawQuad({0.0f, 0.0f}, {1.0f, 1.0f}, m_Texture);
        Pillar::Renderer2D::EndScene();
    }

private:
    Pillar::OrthographicCamera m_Camera{-1.6f, 1.6f, -0.9f, 0.9f};
    std::shared_ptr<Pillar::Texture2D> m_Texture;
};

Pillar::Application* Pillar::CreateApplication()
{
    auto app = new Pillar::Application();
    app->PushLayer(new GameLayer());
    return app;
}
```

## CMake Presets

| Preset | Description |
|--------|-------------|
| `windows-debug` | Debug build with full symbols |
| `windows-release` | Optimized release build |
| `windows-relwithdebinfo` | Release with debug info |
| `ci` | CI/CD build configuration |

```powershell
# Configure and build with a preset
cmake --preset windows-release
cmake --build --preset windows-release
```

## Documentation

- [Quick Start Guide](docs/QUICK_START.md)
- [User's Guide](docs/USERS_GUIDE.md)
- [API Reference](docs/API_REFERENCE.md)
- [Installation Guide](docs/INSTALLATION_GUIDE.md)
- [Pillar Editor Guide](docs/PILLAR_EDITOR_GUIDE.md)

### Engine Subsystem Docs

- [Rendering System Guide](Pillar/docs/Rendering_System_Guide.md)
- [Animation System Guide](Pillar/docs/Animation_System_Guide.md)
- [Audio System Integration](Pillar/docs/AUDIO_SYSTEM_INTEGRATION.md)
- [Object Pooling](Pillar/docs/ObjectPooling.md)
- [Batch Renderer Usage](Pillar/docs/BatchRenderer_Usage.md)

## Testing

The project uses Google Test for unit testing.

```powershell
# Run all tests
ctest --preset windows-debug

# Run with verbose output
ctest --preset windows-debug --output-on-failure

# Run specific test suite
.\bin\Debug-x64\Tests\PillarTests.exe --gtest_filter=EventTests.*
```

See [Tests/README.md](Tests/README.md) for detailed testing documentation.

## Dependencies

CMake fetches the dependencies below. Vulkan builds also use a local Vulkan SDK.

| Dependency | Version | Purpose |
|------------|---------|---------|
| [GLFW](https://www.glfw.org/) | 3.4 | Window management |
| [spdlog](https://github.com/gabime/spdlog) | 1.13.0 | Logging |
| [Dear ImGui](https://github.com/ocornut/imgui) | docking | Debug UI |
| [GLAD2](https://github.com/Dav1dde/glad) | 2.0.8 | OpenGL loader |
| [Vulkan Memory Allocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator) | 3.3.0 | Buffer and image memory in Vulkan builds |
| [GLM](https://github.com/g-truc/glm) | 1.0.1 | Math library |
| [stb_image](https://github.com/nothings/stb) | master | Image loading |
| [OpenAL-Soft](https://github.com/kcat/openal-soft) | 1.24.3 | Audio backend |
| [EnTT](https://github.com/skypjack/entt) | 3.13.2 | ECS library |
| [Jolt Physics](https://github.com/jrouwe/JoltPhysics) | 5.7.0 | Physics, for flat and 3D objects |
| [cgltf](https://github.com/jkuhlmann/cgltf) | 1.15 | Reads glTF models |
| [meshoptimizer](https://github.com/zeux/meshoptimizer) | 1.3 | Faster meshes and detail levels |
| [Google Test](https://github.com/google/googletest) | 1.14.0 | Testing framework |

## Troubleshooting

### Missing Python or jinja2
```powershell
python -m pip install jinja2
```

### cl.exe not found
Use Developer PowerShell for VS 2022 or run `.\scripts\bootstrap.ps1`

### Build Issues
```powershell
# Clean rebuild
Remove-Item -Path build\windows-debug -Recurse -Force -ErrorAction SilentlyContinue
cmake --preset windows-debug
cmake --build --preset windows-debug
```

## Asset Notice

All art/audio assets included in this repository were AI-generated.

## License

This project is licensed under the MIT License - see the [LICENSE.txt](LICENSE.txt) file for details.

## Contributing

Contributions are welcome! Please feel free to submit a Pull Request.

---

<p align="center">
  Built with ❤️ for game developers
</p>
