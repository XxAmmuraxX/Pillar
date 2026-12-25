# Pillar Engine - Copilot Agent Instructions

## Repository Overview

**Pillar Engine** is a C++ game engine framework in active development, implementing a custom event system, layer-based architecture, windowing abstraction, and OpenGL rendering system. The project consists of three main components:
- **Pillar**: Core engine library (static library on Windows)
- **Sandbox**: Example application demonstrating engine usage with 2D rendering
- **Tests**: Unit tests using Google Test framework

**Tech Stack:**
- Language: C++17
- Build System: CMake 3.21+ (using Ninja generator)
- Dependencies: GLFW 3.4, spdlog 1.15.3, Dear ImGui docking (pinned commit), GLAD2 v2.0.8 (OpenGL 4.6 loader; OpenGL 4.5 runtime minimum), GLM 1.0.1, stb_image (pinned commit), OpenAL-Soft 1.24.3 (shared runtime DLL), EnTT 3.13.2, Jolt Physics 5.7.0, nlohmann/json 3.12.0, ImGuizmo (pinned commit)
- Testing: Google Test 1.18.0
- Platform: Windows (with cross-platform foundation via GLFW)
- Graphics APIs include OpenGL (default) and optional Vulkan 1.3 (PILLAR_ENABLE_VULKAN=ON)
- Audio API: OpenAL-Soft 1.24.3
- Size: ~60+ source files in Pillar excluding vendored dependencies, plus 13 test files

## Build Instructions

### Prerequisites
- Visual Studio 2022 with C++ development tools
- CMake 3.21+ (tested with 3.31.6-msvc6)
- Ninja 1.12.1+
- Python 3.x with jinja2 package (required for GLAD2 code generation)

### Python Setup
GLAD2 requires Python with jinja2. Install it with:
```powershell
python -m pip install jinja2
```

### Quick Start (Recommended)

**First-time setup:**
```powershell
.\scripts\bootstrap.ps1
```

This script will:
- Validate all prerequisites (VS 2022, CMake, Ninja, Python, jinja2)
- Set up MSVC environment automatically
- Configure CMake with the appropriate preset

**Build the project:**
```powershell
cmake --build --preset windows-debug
```

**Run tests:**
```powershell
ctest --preset windows-debug
```

**Run the application:**
```powershell
.\bin\Debug-x64\Sandbox\SandboxApp.exe
```

### Available CMake Presets

The project uses CMake Presets (CMakePresets.json) for consistent builds:

- **windows-debug** - Debug build (default)
- **windows-release** - Optimized release build
- **windows-relwithdebinfo** - Release with debug info
- **ci** - CI/CD build configuration

**Usage:**
```powershell
# Configure
cmake --preset windows-debug

# Build
cmake --build --preset windows-debug

# Test
ctest --preset windows-debug

# For Release builds
cmake --preset windows-release
cmake --build --preset windows-release
```

### Building the SDK

To create a packaged SDK for game developers:

```powershell
.\scripts\build-sdk.ps1 -Config Release -CreateZip
```

This creates:
- SDK directory: `sdk/PillarSDK-{version}-Windows-x64/`
- ZIP archive: `sdk/PillarSDK-{version}-Windows-x64.zip`

**SDK Options:**
```powershell
# Build Debug SDK without ZIP
.\scripts\build-sdk.ps1 -Config Debug

# Skip build step (if already built)
.\scripts\build-sdk.ps1 -SkipBuild -CreateZip

# Custom output directory
.\scripts\build-sdk.ps1 -OutputDir "C:\MySDK"
```

### Manual Build (Alternative)

If you prefer not to use the bootstrap script:

1. **Open Developer PowerShell for VS 2022** (important!)
2. **Configure:**
```powershell
cmake --preset windows-debug
```

3. **Build:**
```powershell
cmake --build --preset windows-debug
```

4. **Full Clean Build:**
```powershell
Remove-Item -Path build\windows-debug -Recurse -Force -ErrorAction SilentlyContinue
cmake --preset windows-debug
cmake --build --preset windows-debug
```

**Build outputs:**
- Pillar.lib → `bin/Debug-x64/Pillar/`
- PillarEditor.exe → `bin/Debug-x64/PillarEditor/`
- SandboxApp.exe → `bin/Debug-x64/Sandbox/`
- PillarTests.exe → `bin/Debug-x64/Tests/`
- Build artifacts → `build/windows-debug/`

**Build time:** ~15-30 seconds for incremental, ~2-3 minutes for clean build

### Running the Application
```powershell
.\bin\Debug-x64\Sandbox\SandboxApp.exe
```
The application opens a window displaying multiple textured and colored 2D quads, demonstrating the Renderer2D API with texture loading, animated scaling, and color tinting. The camera is controllable via:
- **WASD**: Move camera
- **Q/E**: Rotate camera
- **Mouse Wheel**: Zoom in/out
The ImGui panel "Renderer2D Test" shows camera stats and allows real-time adjustment of camera settings. Press ESC or close window to exit.

### Running Tests
```powershell
# Run all tests (using CTest)
ctest --preset windows-debug

# Run with verbose output
ctest --preset windows-debug --output-on-failure

# Or run directly
.\bin\Debug-x64\Tests\PillarTests.exe

# Run with XML output
.\bin\Debug-x64\Tests\PillarTests.exe --gtest_output=xml:test-results.xml

# Run specific test suite
.\bin\Debug-x64\Tests\PillarTests.exe --gtest_filter=EventTests.*

# List all tests
.\bin\Debug-x64\Tests\PillarTests.exe --gtest_list_tests
```

See `Tests/README.md` for detailed testing information.

### Known Build Issues & Workarounds

**Issue 1: Missing Python or jinja2**
- **Symptom:** CMake configure fails with "Python package 'jinja2' is required but not found!"
- **Fix:** Run `.\scripts\bootstrap.ps1` or manually: `python -m pip install jinja2`
- **Reason:** GLAD2 uses Python code generation to create OpenGL loaders

**Issue 2: cl.exe not found**
- **Symptom:** CMake fails with "Could not find C compiler" or "cl.exe not found"
- **Fix:** Use Developer PowerShell for VS 2022 OR run `.\scripts\bootstrap.ps1` which sets up the environment
- **Reason:** MSVC compiler is not in PATH by default

**Issue 3: Missing forward declarations cause C2061 errors**
- **Symptom:** `error C2061: syntax error: identifier 'WindowCloseEvent'`
- **Fix:** Always include event headers when using event types in header files
- **Example:** In `Application.h`, add `#include "Pillar/Events/ApplicationEvent.h"` before using `WindowCloseEvent`

**Issue 4: EventDispatcher template parameter mismatch**
- **Symptom:** `error C2664: cannot convert argument 1 from 'std::_Binder<...>'`
- **Fix:** The `EventDispatcher::Dispatch<T>()` casts `Event&` to specific event type `T&` using `static_cast<T&>`
- **Pattern:** Event handler functions should take specific event types: `bool OnEvent(WindowCloseEvent& e)` not `Event& e`

**Issue 5: First-time build may take longer**
- FetchContent downloads dependencies (GLFW, spdlog, GLAD2, GLM, stb, ImGui, GoogleTest) on first configure
- GLAD2 generates OpenGL loader code using Python during configuration
- Subsequent builds use cached dependencies from `build/windows-debug/_deps/`

**Issue 6: OpenGL shader version**
- Shaders use `#version 450 core` with portable resource declarations
- GLAD2 is configured for OpenGL 4.6 but actual version depends on system

**Issue 7: Texture loading fails**
- **Symptom:** Application runs but texture appears as white or black square
- **Fix:** Ensure texture files are in `Sandbox/assets/textures/` folder or next to executable
- **AssetManager:** Automatically searches multiple locations (development and distribution paths)

## Project Architecture

### Directory Structure
```
PILLAR_/
├── .github/
│   └── workflows/build.yml          # CI pipeline (Windows, Ninja, Debug build + tests)
├── Pillar/                          # Core engine library
│   ├── src/
│   │   ├── Pillar/                  # Public engine API
│   │   │   ├── Application.h/cpp    # Application base class with event handling
│   │   │   ├── Core.h               # PIL_API macro (empty for static lib)
│   │   │   ├── EntryPoint.h         # main() function definition
│   │   │   ├── Logger.h/cpp         # spdlog wrapper (PIL_CORE_*, PIL_*)
│   │   │   ├── LayerStack.h/cpp     # Layer management
│   │   │   ├── Layer.h/cpp          # Layer base class
│   │   │   ├── ImGuiLayer.h/cpp     # ImGui integration layer
│   │   │   ├── Input.h/cpp          # Static input polling API
│   │   │   ├── KeyCodes.h           # Key code definitions (PIL_KEY_*)
│   │   │   ├── Window.h             # Window interface
│   │   │   ├── Events/              # Event system
│   │   │   │   ├── Event.h          # Base Event class, EventDispatcher
│   │   │   │   ├── ApplicationEvent.h/cpp # Window events (Close, Resize, Focus, etc.)
│   │   │   │   ├── KeyEvent.h       # Keyboard events
│   │   │   │   ├── MouseEvent.h     # Mouse events
│   │   │   │   └── AudioEvent.h     # Audio events (playback state, engine init/shutdown)
│   │   │   ├── Utils/               # Utility classes
│   │   │   │   └── AssetManager.h/cpp # Asset path resolution system
│   │   │   ├── Audio/               # Audio system (OpenAL backend)
│   │   │   │   ├── AudioEngine.h/cpp    # Static audio API (Init, Shutdown, factory methods)
│   │   │   │   ├── AudioBuffer.h/cpp    # Abstract audio buffer (decoded audio data)
│   │   │   │   ├── AudioSource.h/cpp    # Abstract audio source (playback control)
│   │   │   │   ├── AudioClip.h/cpp      # High-level audio clip wrapper
│   │   │   │   ├── AudioListener.h/cpp  # 3D audio listener utility
│   │   │   │   └── WavLoader.h/cpp      # WAV file parsing utility
│   │   │   └── Renderer/            # Rendering abstraction
│   │   │       ├── Renderer.h/cpp   # High-level renderer API
│   │   │       ├── Renderer2D.h/cpp # 2D batch renderer with quad drawing
│   │   │       ├── CommandList.h/cpp # Draw commands and render passes
│   │   │       ├── GraphicsDevice.h # Device contract and RendererAPI enum
│   │   │       ├── Swapchain.h      # Acquisition and presentation
│   │   │       ├── Shader.h/cpp     # Shader abstraction with factory
│   │   │       ├── Buffer.h/cpp     # Vertex/Index buffer abstractions with layout system
│   │   │       ├── Pipeline.h/cpp   # Shader, vertex layout and fixed-function state
│   │   │       ├── Mesh.h/cpp       # Packed mesh data, its GPU buffers and built-in shapes
│   │   │       ├── Texture.h/cpp    # Texture abstraction (2D textures)
│   │   │       ├── OrthographicCamera.h/cpp # 2D camera with view-projection matrix
│   │   │       └── OrthographicCameraController.h/cpp # Camera controller with input
│   │   ├── Platform/
│   │   │   ├── GraphicsDevice.cpp    # Window, device and ImGui backend selection
│   │   │   ├── PlatformInput.h      # Internal input contract each platform backend implements
│   │   │   ├── ImGuiBackend.h/cpp   # ImGui integration for the selected window backend
│   │   │   ├── Windows/             # Windows backend (only supported platform)
│   │   │   │   ├── WindowsWindow.h/cpp  # GLFW-based Window implementation
│   │   │   │   └── WindowsInput.h/cpp   # GLFW-based raw input polling
│   │   │   ├── Vulkan/              # Optional Vulkan device, resources, swapchain, commands and ImGui
│   │   │   ├── OpenGL/              # OpenGL-specific implementations (the only place glad/gl* calls live)
│   │   │   │   ├── OpenGLSwapchain.h/cpp    # Context, VSync and presentation
│   │   │   │   ├── OpenGLGraphicsDevice.h/cpp # OpenGL resource creation
│   │   │   │   ├── OpenGLShader.h/cpp       # OpenGL shader compilation/linking
│   │   │   │   ├── OpenGLBuffer.h/cpp       # OpenGL VBO/IBO
│   │   │   │   ├── OpenGLPipeline/CommandList/UniformBuffer.h/cpp # Backends for Pipeline/CommandList/UniformBuffer
│   │   │   │   ├── OpenGLImGuiRenderer.h/cpp # ImGui OpenGL3 backend
│   │   │   │   └── OpenGLTexture.h/cpp      # OpenGL 2D texture storage and upload
│   │   │   └── OpenAL/              # OpenAL-specific implementations
│   │   │       ├── OpenALContext.h/cpp      # OpenAL device/context initialization
│   │   │       ├── OpenALBuffer.h/cpp       # OpenAL audio buffer (loads WAV files)
│   │   │       └── OpenALSource.h/cpp       # OpenAL audio source (playback control)
│   │   ├── ECS/                     # Entity Component System
│   │   │   ├── Entity.h             # Entity wrapper (entt::entity)
│   │   │   ├── Scene.h/cpp          # Scene management (entity creation/destruction)
│   │   │   ├── Components/          # ECS Components
│   │   │   │   ├── Core/            # Core components (Transform, Tag, UUID, Hierarchy)
│   │   │   │   ├── Physics/         # Physics components (Rigidbody, Collider, Joint, Touch, Velocity)
│   │   │   │   ├── Creatures/       # Creature, Leg and Muscle components
│   │   │   │   ├── Gameplay/        # Gameplay components (Bullet, XPGem)
│   │   │   │   └── Audio/           # Audio components
│   │   │   │       ├── AudioSourceComponent.h    # Audio source attached to entity
│   │   │   │       └── AudioListenerComponent.h  # Audio listener (camera)
│   │   │   ├── Systems/             # ECS Systems
│   │   │   │   ├── System.h         # Base system interface
│   │   │   │   ├── PhysicsSystem.h/cpp          # Flat and 3D physics in one world (Jolt)
│   │   │   │   ├── CreatureSystem.h/cpp         # Walking: feet, springy bodies, muscles
│   │   │   │   ├── AudioSystem.h/cpp            # Audio source/listener updates
│   │   │   │   └── ...              # Other systems
│   │   │   └── Physics/             # Spatial hash grid
│   │   ├── Creatures/               # Leg maths, gaits, muscles, ready-made bodies, training
│   │   ├── Brains/                  # Small neural networks: running, saving and training them (PPO)
│   │   └── Pillar.h                 # Single include header
│   └── CMakeLists.txt               # Builds Pillar as STATIC library
├── Sandbox/                         # Example application
│   ├── src/
│   │   ├── Source.cpp               # Application entry point, defines CreateApplication()
│   │   ├── ExampleLayer.h           # 2D rendering demo with textures and camera
│   │   ├── PhysicsDemoLayer.h       # Flat physics demo
│   │   ├── AudioDemoLayer.h         # Audio system demo with UI controls
│   │   └── ...                      # Other demo layers
│   ├── assets/                      # Asset directory
│   │   ├── textures/                # Texture files
│   │   └── audio/                   # Audio files (WAV)
│   └── CMakeLists.txt               # Builds Sandbox as executable
├── Tests/                           # Unit tests
│   ├── src/
│   │   ├── EventTests.cpp           # Event system tests
│   │   ├── LayerTests.cpp           # Layer system tests
│   │   ├── CameraTests.cpp          # Camera tests
│   │   ├── AudioTests.cpp           # Audio system tests
│   │   ├── SceneTests.cpp           # ECS scene tests
│   │   ├── EntityTests.cpp          # ECS entity tests
│   │   └── ...                      # Other test files
│   ├── CMakeLists.txt               # Builds PillarTests executable
│   └── README.md                    # Testing documentation
├── CMakeLists.txt                   # Root CMake (FetchContent setup)
└── .gitignore                       # Visual Studio, CMake build artifacts
```

### Key Architectural Patterns

**1. Event System:**
- Base `Event` class with `EventType` enum and category flags
- `EventDispatcher` dispatches events to type-specific handlers using templates
- Events flow: Platform (GLFW callbacks) → Window → Application → Layers
- All events defined in `Pillar/Events/` (ApplicationEvent, KeyEvent, MouseEvent, AudioEvent)
- Events propagate through layer stack from top to bottom until handled
- Audio events (optional): AudioPlaybackEvent, AudioEngineEvent

**2. Layer System:**
- Layers are stacked and updated in order (bottom to top)
- Each layer can override: `OnAttach()`, `OnDetach()`, `OnUpdate(float dt)`, `OnEvent(Event& e)`, `OnImGuiRender()`
- `LayerStack` manages layer lifetime and iteration
- ImGui is integrated via `ImGuiLayer` (automatically pushed in Application)
- Example: `ExampleLayer` demonstrates 2D rendering with textures, camera control, and animations

**3. Rendering Architecture:**
- **Abstraction Pattern:** Platform-agnostic interfaces with factory methods
- **Renderer API:** Currently supports OpenGL (future: DirectX, Vulkan)
- `Renderer::Init(window)` creates one `GraphicsDevice` before starting `Renderer2D` and `Lighting2D`. `Renderer::Shutdown()` releases the frontends and cached resources before the device.
- `WindowProps::API` selects window hints, device and ImGui together. `RendererAPI::None` is for native windows without graphics.
- `Renderer::BeginFrame(mainPass)` acquires the drawable unless an offscreen target was supplied. Only `FrameResult::Success` opens a frame. Retry `Skipped` after polling events.
- Call `Renderer::Submit(*commands)` once per ended command list, in recording order. `Renderer::EndFrame()` finishes submission and presents window frames.
- `Renderer::GetDevice()` borrows the current device. It returns null outside the renderer lifetime. `Renderer::GetAPI()` reports the active API or the configured default.
- All static GPU resource factories route through the device. Only `Platform/GraphicsDevice.cpp` selects the device implementation. Keep backend headers and resource constructors in `Platform/`.
- **Renderer2D class:** High-level 2D rendering API (new!)
  - `Init()`, `Shutdown()`, `BeginScene(camera)`, `BeginScene(camera, CommandList&)`, `EndScene()`
  - `DrawQuad()` - multiple overloads for colored and textured quads
  - Supports position (2D/3D), size, color, texture, and tint color
  - Backed by the backend-neutral `BatchRenderer2D` (fixed pipeline: alpha blend, no depth; quads keep submission order; one 60-byte instance per quad, one upload and one draw per flush, mixing up to 32 texture slots)
- **Pipeline / CommandList / UniformBuffer (Vulkan-shaped API):** `Pipeline.h`, `CommandList.h`, `UniformBuffer.h`
  - `Pipeline` bakes shader, vertex layout, blend, depth, stencil, and cull state; `CommandList` records draws in explicit render passes with push constants (<=128 bytes)
  - Declare set layouts, binding types, array counts, stage visibility and push ranges in `PipelineSpecification::Layout`. Each pipeline bind requires rebinding its nonempty sets and push constants. Use `DescriptorSet::Create` for immutable resource snapshots. Both set and binding numbers matter.
  - Shaders use backend-neutral GLSL 450 macros from `ShaderSource.h` (`PIL_PUSH_CONSTANTS`, `PIL_UNIFORM_BUFFER(set, binding)`, `PIL_TEXTURE(set, binding)`, `PIL_NONUNIFORM`, `PIL_VERTEX_INDEX`) plus explicit `layout(location)` on all stage inputs/outputs; engine shaders live in `EmbeddedShaders.h`
  - `FramebufferSpecification` and `PipelineSpecification` both carry `AttachmentFormats Attachments` (`RenderFormat.h`, default RGBA8 + DepthStencil = `WindowAttachmentFormats`); `BindPipeline` rejects pipelines whose formats differ from the pass target
  - Depth is reversed on both backends (near 1, far 0): clear to 0, compare with `Greater` (the defaults), and build projections with `Projection.h`, never `glm::perspective`/`glm::ortho` directly
  - `Renderer::GetStats()` returns `FrameStats` (CPU/wait/GPU ms, GPU ms per named pass, draw, triangle, bind and upload counts) for a frame a few frames ago; set `RenderPassInfo::Name` on new passes
  - Dynamic buffers follow an append-only per-frame upload contract (`Buffer.h`): never rewrite a range already written in the current `Renderer` frame; use `FrameVertexStream` for vertices and aligned `DescriptorWrite::Uniform(binding, buffer, offset, size)` ranges for uniforms. Buffers created with data are immutable
  - OpenGL implementations live in `Platform/OpenGL/`; `OpenGLShader` injects the macro preamble and maps logical descriptors to native slots after linking; `OpenGLCommandList::Begin()/End()` snapshot and restore GL state so it coexists with ImGui
  - `Renderer2D`, `Lighting2D` and `PostProcessStack` use this API and contain no direct `gl*` calls; keep new GL calls inside `Platform/OpenGL/`
  - `PostProcessEffect::Apply(cmd, input)` binds its pipeline and input descriptor set 0, pushes parameters and calls `DrawFullscreen(cmd)`
- **Buffer Layout System:** Flexible vertex attribute definition
  - `BufferLayout` - defines structure of vertex data
  - `BufferElement` - single attribute (position, color, texcoord, etc.)
  - `ShaderDataType` enum - Float, Float2, Float3, Float4, Mat3, Mat4, Int, and packed types such as UByte4, Short4, Half2 and Packed10_10_10_2
  - `PipelineSpecification::ExtraVertexLayouts` adds vertex buffer slots 1 to 3; `VertexRate::PerInstance` makes a slot advance per instance of `DrawIndexed`
  - `OpenGLPipeline` owns the VAO and configures attributes from the pipeline layout
- **Texture System:**
  - `Texture2D` interface with factory method
  - Shared `Texture.cpp` uses stb_image for loading (PNG, JPG, etc.)
  - `TextureSettings` chooses magnification, mipmaps and anisotropy per texture. Keep mipmaps off for sprite sheets and atlases
  - Each 2D batch binds an array of 32 sampled texture descriptors at set 0, binding 0
  - Provides dimensions and an opaque ImGui handle

**4. Camera System (NEW):**
- **OrthographicCamera:** 2D camera with view and projection matrices
  - `SetPosition()`, `SetRotation()`
  - `GetViewProjectionMatrix()` - combined matrix for shaders
- **OrthographicCameraController:** Input-driven camera control
  - Handles WASD movement, Q/E rotation, mouse wheel zoom
  - Receives events via `OnEvent()`, updates via `OnUpdate()`
  - Configurable translation speed, rotation speed, zoom speed
  - Automatically handles window resize events

**5. Asset Management:**
- **AssetManager:** Centralized asset path resolution
  - `GetAssetPath()` - resolves generic asset paths
  - `GetTexturePath()` - specifically for textures (checks assets/textures/)
  - `GetAudioPath()` - specifically for audio (checks assets/audio/)
  - `GetSFXPath()` - for sound effects (checks assets/audio/sfx/)
  - `GetMusicPath()` - for music (checks assets/audio/music/)
  - Searches multiple locations:
    1. `Sandbox/assets/` (for development)
    2. `assets/` next to executable (for distribution)
  - `SetAssetsDirectory()` - manual override for custom paths
  - Used by `Texture2D::Create()` and `AudioBuffer::Create()` automatically

**6. Audio System (NEW):**
- **Architecture:** Platform-agnostic audio API with OpenAL-Soft backend
- **AudioEngine:** Static API for global audio control (similar to Renderer)
  - `Init()`, `Shutdown()` - lifecycle management (called in Application constructor/destructor)
  - `CreateBuffer()`, `CreateSource()` - factory methods
  - `SetMasterVolume()`, `GetMasterVolume()` - global volume control
  - `SetListenerPosition()`, `SetListenerOrientation()` - 3D audio listener
  - `StopAllSounds()`, `PauseAllSounds()`, `ResumeAllSounds()` - global playback control
- **AudioBuffer:** Holds decoded audio data (shareable between sources)
  - Loads WAV files (8-bit/16-bit PCM, mono/stereo)
  - `Create()` factory method, uses AssetManager for path resolution
  - Returns duration, sample rate, channels, bits per sample
- **AudioSource:** Controls playback of an audio buffer
  - `Play()`, `Pause()`, `Stop()`, `Rewind()` - playback control
  - `SetVolume()`, `SetPitch()`, `SetLooping()` - audio properties
  - `SetPosition()`, `SetVelocity()`, `SetDirection()` - 3D positioning
  - `SetMinDistance()`, `SetMaxDistance()`, `SetRolloffFactor()` - 3D attenuation
  - `GetState()`, `IsPlaying()`, `IsPaused()`, `IsStopped()` - state queries
- **AudioClip:** High-level wrapper combining buffer and source for simple one-shot playback
  - `Play()`, `Stop()`, `Pause()`, `Resume()` - simple API
  - `SetVolume()`, `SetPitch()`, `SetLooping()`, `SetPosition()` - properties
- **AudioListener:** Standalone utility for 3D audio listener (optional, can use AudioEngine directly)
  - `SetPosition()`, `SetVelocity()`, `SetOrientation()` - listener control
  - `UpdateFromCamera()` - convenience method for camera-based listener
- **WavLoader:** Utility for parsing WAV file format
- **ECS Integration:**
  - `AudioSourceComponent` - attaches audio source to entities
  - `AudioListenerComponent` - marks entity as audio listener (typically camera)
  - `AudioSystem` - updates source positions from transforms, handles listener
- **Events (Optional):**
  - `AudioPlaybackEvent` - fired on sound start/stop/pause/resume
  - `AudioEngineEvent` - fired on audio engine init/shutdown
- **OpenAL Implementation:** Device/context initialization, buffer/source management

**7. Input System:**
- Static polling API via `Input` class
- Platform-agnostic key codes defined in `KeyCodes.h` (e.g., `PIL_KEY_W`, `PIL_KEY_SPACE`)
- Supports keyboard and mouse input
- Methods: `IsKeyPressed()`, `IsMouseButtonPressed()`, `GetMousePosition()`
- Implementation uses GLFW state queries

**8. Static Library Pattern (UPDATED):**
- Pillar is now a static library (.lib)
- `PIL_API` macro: Empty for static library (no import/export needed)
- `PIL_STATIC_LIB` define set by CMake
- All linking is PUBLIC in Pillar, transitively available to client apps
- The Sandbox and Editor copy `OpenAL32.dll` beside their executables after build; SDK game targets use `pillar_copy_runtime_dependencies()`

**9. Entry Point Pattern:**
- Sandbox defines `Pillar::CreateApplication()` returning a new `Application*`
- `EntryPoint.h` defines `main()` which calls `CreateApplication()`, then `app->Run()`
- Only include `EntryPoint.h` in the final application, not in the engine library

### Configuration Files

**CMakePresets.json (NEW):**
- Provides standardized build configurations
- Presets:
  - `windows-debug` - Debug build with full symbols
  - `windows-release` - Optimized release build
  - `windows-relwithdebinfo` - Release with debug info
  - `ci` - CI/CD build configuration
- All presets use Ninja generator
- Build directory: `build/${presetName}/`
- Usage: `cmake --preset windows-debug`, `cmake --build --preset windows-debug`, `ctest --preset windows-debug`
- Supported by VS Code, Visual Studio 2022, CLion, and command line

**CMakeSettings.json:**
- Visual Studio-specific CMake configuration
- Uses presets-compatible paths: `build/windows-debug/`, `build/windows-release/`
- Inherits MSVC environment for Ninja compilation
- Compatible with CMakePresets.json structure

**CMakeLists.txt (root):**
- Sets C++17 standard
- Defines `PIL_WINDOWS` on Windows
- Uses FetchContent for: spdlog, GLFW, GLAD2 (OpenGL 4.6 core profile), GLM, stb_image, ImGui, OpenAL-Soft, EnTT, Jolt Physics, GoogleTest
- Configures output directories: `bin/Debug-x64/{Pillar,Sandbox,Tests}/`
- Custom ImGui library target (static) with GLFW and OpenGL3 backends
- GLAD2 configured using `glad_add_library()` with reproducible build
- GLM configured with tests disabled
- OpenAL-Soft configured as a shared library with utils, examples, and upstream install rules disabled; the SDK installs its runtime DLL and license notices explicitly
- GoogleTest configured with `gtest_force_shared_crt` for Windows compatibility
- Python check at configure time (required for GLAD2 code generation)
- SDK install support with `PILLAR_ENABLE_SDK_INSTALL` option
- Excludes test libraries (gtest, gmock) from SDK install

**Pillar/CMakeLists.txt:**
- Builds `Pillar` as STATIC library (changed from SHARED)
- Defines `PIL_STATIC_LIB` publicly
- Source files include:
  - Core: Application, Logger, Layer, LayerStack, ImGuiLayer, Input, KeyCodes.h
  - Events: ApplicationEvent (cpp), AudioEvent.h, Event.h, KeyEvent.h, MouseEvent.h
  - Utils: AssetManager
  - Audio: AudioEngine, AudioBuffer, AudioSource, AudioClip, AudioListener, WavLoader
  - Renderer: GraphicsDevice, Renderer, Renderer2D, CommandList, Shader, Buffer, Pipeline, Texture, OrthographicCamera, OrthographicCameraController
  - Platform: WindowsWindow, OpenGLSwapchain, OpenGLGraphicsDevice, OpenGLShader, OpenGLBuffer, OpenGLPipeline, OpenGLTexture, OpenALContext, OpenALBuffer, OpenALSource
  - ECS: Scene, ObjectPool, Components (Core, Physics, Gameplay, Audio), Systems (Physics, Audio, etc.)
- Links PUBLIC: spdlog, glfw, glad_gl_core_46, glm, imgui, EnTT, OpenAL::OpenAL; PRIVATE: Jolt
- Includes PUBLIC: Pillar/src, ImGui headers, stb headers
- Opengl32 linked on Windows
- Per-configuration output directory overrides for Debug/Release/RelWithDebInfo/MinSizeRel

**Sandbox/CMakeLists.txt:**
- Builds `Sandbox` as executable (output name: `SandboxApp`)
- Links PRIVATE to Pillar (gets all dependencies transitively)
- Defines `PIL_STATIC_LIB` privately
- POST_BUILD: Creates `assets/` and `assets/textures/` directories in Sandbox source folder
- Per-configuration output directory overrides

**Tests/CMakeLists.txt:**
- Builds `PillarTests` as executable
- Uses FetchContent to fetch GoogleTest 1.14.0
- Source files: EventTests, LayerTests, CameraTests, AudioTests, SceneTests, EntityTests, and more
- Links PRIVATE: Pillar, GTest::gtest_main, GTest::gmock
- Uses `gtest_discover_tests()` for CTest integration
- Per-configuration output directory overrides

## Continuous Integration

**GitHub Actions:** `.github/workflows/build.yml`
- Triggers: Push/PR to `master` branch
- Runner: `windows-latest`
- Steps:
  1. Checkout code
  2. Setup Python 3.14 with pip caching
  3. Install jinja2 via pip (required for GLAD2)
  4. Install Ninja
  5. Setup Mesa3D for software OpenGL rendering (allows GUI tests in CI)
  6. Configure: `cmake --preset ci`
  7. Build: `cmake --build --preset ci`
  8. List outputs: `dir "bin\Debug-x64" -Recurse`
  9. Run tests: `.\bin\Debug-x64\Tests\PillarTests.exe --gtest_output=xml:test-results.xml`
  10. Publish test results using EnricoMi/publish-unit-test-result-action
- **Mesa3D**: Uses software OpenGL rendering (llvmpipe) to enable window/input tests without hardware GPU
- Smoke test for Sandbox is commented out (flaky in CI)

## Documenting Missing Engine Features

When working on a feature or task, if you discover that the engine is missing critical functionality that makes the task significantly harder or impossible to complete properly, **create a markdown file** documenting the missing capability. This helps prioritize engine development and identify gaps.

**File Naming Convention:**
- Use descriptive names: `MISSING_SPRITE_BATCHING.md`, `MISSING_SCENE_SERIALIZATION.md`, etc.
- Place in the root directory alongside other planning documents

**Required Content:**
1. **Title:** Clear description of what's missing
2. **Context:** What feature/task prompted this discovery
3. **Problem:** Explain what's currently difficult or impossible without this
4. **Impact:** How this limitation affects development or performance
5. **Proposed Solution:** Brief outline of what would be needed (architecture, files, APIs)
6. **Workarounds:** Document any temporary solutions being used
7. **Priority Suggestion:** Low/Medium/High based on impact

**Example:**
```markdown
# Missing: Texture Atlas System

## Context
While implementing sprite animation system, discovered no texture atlas support.

## Problem
Loading individual sprite frames as separate textures is inefficient and causes texture binding overhead.

## Impact
- Performance: Excessive texture swaps (30+ per frame)
- Memory: Each texture requires OpenGL state
- Workflow: Artists must export individual files

## Proposed Solution
- TextureAtlas class with sub-texture UV coordinates
- Atlas packing tool or runtime packer
- Sprite class that references atlas regions

## Workarounds
Currently loading each sprite frame as separate Texture2D.

## Priority
High - Critical for performant sprite-based games
```

This documentation will be reviewed later to decide whether to implement the missing feature or find alternative approaches.

## Common Development Tasks

### Adding a New Event Type
1. Define event class in appropriate header (`Pillar/Events/*.h`)
2. Inherit from `Event`, use `EVENT_CLASS_TYPE()` and `EVENT_CLASS_CATEGORY()` macros
3. Add enum value to `EventType` in `Event.h`
4. Set up GLFW callback in `WindowsWindow::Init()` if platform event
5. Handle in `Application::OnEvent()` using `EventDispatcher`
6. Layer can override `OnEvent()` to intercept events
7. Add tests in `Tests/src/EventTests.cpp`

### Adding a New Layer
1. Create class inheriting from `Layer`
2. Override desired virtual methods (`OnAttach`, `OnUpdate`, `OnEvent`, `OnImGuiRender`)
3. Push to application in `CreateApplication()`: `PushLayer(new MyLayer())`
4. Layers receive events in reverse order (top to bottom)
5. Set `event.Handled = true` to prevent further propagation

### Creating Rendering Code with Renderer2D (Recommended)
1. **Include headers:**
   ```cpp
   #include "Pillar/Renderer/Renderer2D.h"
   #include "Pillar/Renderer/OrthographicCameraController.h"
   ```

2. **Initialize in OnAttach():**
   ```cpp
   m_CameraController = Pillar::OrthographicCameraController(aspectRatio, enableRotation);
   m_Texture = Pillar::Texture2D::Create("my_texture.png");
   ```

3. **Render in OnUpdate():**
   ```cpp
   m_CameraController.OnUpdate(dt);
   
   Pillar::Renderer2D::BeginScene(m_CameraController.GetCamera(), glm::vec4(0.1f, 0.1f, 0.1f, 1.0f));
   Pillar::Renderer2D::DrawQuad(glm::vec3(0.0f), glm::vec2(1.0f), m_Texture);
   Pillar::Renderer2D::EndScene();
   ```

4. **Handle events in OnEvent():**
   ```cpp
   m_CameraController.OnEvent(event);
   ```

### Creating Rendering Code with the Low-Level API
1. Create buffers, a shader and textures in `OnAttach()`. Set `PipelineSpecification::ShaderProgram`, `VertexLayout` and attachment formats, then call `Pipeline::Create(spec)`.
2. Inside a frame, begin a command list and a render pass. Bind the pipeline, vertex and index buffers, then textures and uniform ranges with the command list.
3. Call `cmd.SetPushConstants(params)` and `cmd.DrawIndexed(count)`. End the pass and command list unless the caller owns them.
4. Release resources in `OnDetach()` before the renderer shuts down.

### Loading Textures
1. Place texture files in `Sandbox/assets/textures/` during development
2. Use `Texture2D::Create("filename.png")` - automatically searches correct paths
3. Supports PNG, JPG, BMP, TGA (via stb_image)
4. For distribution, include `assets/textures/` folder next to executable

### Loading Audio Files
1. Place audio files in `Sandbox/assets/audio/` during development
2. Use `AudioBuffer::Create("filename.wav")` - automatically searches correct paths
3. Currently supports WAV files (8-bit/16-bit PCM, mono/stereo)
4. For distribution, include `assets/audio/` folder next to executable
5. Organize into subdirectories: `assets/audio/sfx/`, `assets/audio/music/`

### Using the Audio System

**Basic Sound Playback:**
```cpp
// In layer OnAttach()
void MyLayer::OnAttach()
{
    // Simple one-shot sound effect
    m_ExplosionClip = Pillar::AudioClip::Create("explosion.wav");
}

void MyLayer::OnUpdate(float dt)
{
    if (/* explosion happened */)
    {
        m_ExplosionClip->Play();
    }
}
```

**Background Music:**
```cpp
void MyLayer::OnAttach()
{
    auto musicBuffer = Pillar::AudioBuffer::Create("background_music.wav");
    m_MusicSource = Pillar::AudioSource::Create();
    m_MusicSource->SetBuffer(musicBuffer);
    m_MusicSource->SetLooping(true);
    m_MusicSource->SetVolume(0.5f);
    m_MusicSource->Play();
}
```

**3D Positional Audio:**
```cpp
void MyLayer::OnUpdate(float dt)
{
    // Update listener to match camera
    glm::vec3 camPos = m_CameraController.GetCamera().GetPosition();
    Pillar::AudioEngine::SetListenerPosition(camPos);
    
    // Update sound source position
    m_EnemySource->SetPosition(enemyPosition);
    m_EnemySource->SetMinDistance(5.0f);
    m_EnemySource->SetMaxDistance(50.0f);
}
```

**ECS-Based Audio:**
```cpp
// Creating an entity with audio
auto entity = m_Scene.CreateEntity("AudioEmitter");
auto& audioComp = entity.AddComponent<Pillar::AudioSourceComponent>("enemy_growl.wav");
audioComp.Loop = true;
audioComp.Is3D = true;
audioComp.PlayOnAwake = true;
audioComp.Volume = 0.8f;

// Audio listener on camera
auto cameraEntity = m_Scene.CreateEntity("Camera");
cameraEntity.AddComponent<Pillar::AudioListenerComponent>();

// Update in game loop
m_AudioSystem.OnUpdate(dt, m_Scene.GetRegistry());
```

### Adding Input Handling
1. In `OnUpdate()`, poll input state:
   ```cpp
   if (Pillar::Input::IsKeyPressed(PIL_KEY_W)) { /* move up */ }
   ```
2. Or handle `KeyPressedEvent` in `OnEvent()` for key press detection
3. Use key codes from `KeyCodes.h` (e.g., `PIL_KEY_A`, `PIL_KEY_ESCAPE`)
4. Mouse input: `Input::IsMouseButtonPressed()`, `Input::GetMousePosition()`

### Modifying the Window System
- Interface: `Pillar/Window.h`
- Backend selection: `Window::Create()` in `Pillar/Window.cpp` (chooses by platform macro, e.g. `PIL_WINDOWS`)
- Implementation: `Platform/Windows/WindowsWindow.h/cpp`
- Raw input polling: `Platform/Windows/WindowsInput.cpp` implements `Platform/PlatformInput.h`; `Pillar/Input.cpp` stays platform-neutral
- The selected ImGui backend owns the platform binding, draw submission into a command list and extra viewport rendering. Keep GLFW, glad and ImGui backend headers out of `Pillar/ImGuiLayer.cpp`.
- Platform sources are added per OS in `Pillar/CMakeLists.txt`; non-Windows configures fail with a clear message
- GLFW callbacks set in `WindowsWindow::Init()`
- Always update callback when adding new event types

### Adding a New Rendering API
1. Add a `RendererAPI` value in `GraphicsDevice.h`.
2. Implement `GraphicsDevice` and its resources under `Platform/`. Register the device in `Platform/GraphicsDevice.cpp`.
3. Supply matching window, presentation and ImGui implementations and update the build and SDK dependencies.
4. Exercise the same static factories and renderer tests on the new device.

### Writing Unit Tests
1. Create test file in `Tests/src/` (e.g., `MyComponentTests.cpp`)
2. Include Google Test: `#include <gtest/gtest.h>`
3. Include Pillar headers to test
4. Write tests using `TEST()` macro:
   ```cpp
   TEST(MyComponentTests, TestName) {
       // Arrange
       MyComponent component;
       // Act
       component.DoSomething();
       // Assert
       EXPECT_EQ(component.GetValue(), expectedValue);
   }
   ```
5. Add file to `Tests/CMakeLists.txt` in `add_executable(PillarTests ...)`
6. Run tests locally before committing
7. See `Tests/README.md` for more testing patterns and best practices

## Critical Implementation Details

**1. Include Order Matters:**
- `Pillar.h` → includes Application.h, Logger.h, Input.h, Renderer headers, EntryPoint.h
- Application.h requires: `#include "Pillar/Events/ApplicationEvent.h"`
- Always include event headers before using event types in declarations
- Renderer headers should be included after core headers

**2. Event Callback Binding:**
```cpp
// Pattern used throughout:
m_Window->SetEventCallback([this](Event& e) { OnEvent(e); });
// Or using BIND_EVENT_FN macro:
m_Window->SetEventCallback(BIND_EVENT_FN(OnEvent));
```

**3. Logger Macros:**
- Core (engine): `PIL_CORE_TRACE`, `PIL_CORE_INFO`, `PIL_CORE_WARN`, `PIL_CORE_ERROR`
- App (sandbox): `PIL_TRACE`, `PIL_INFO`, `PIL_WARN`, `PIL_ERROR`
- Format: `PIL_INFO("Message: {0}", value)` (uses fmt/spdlog syntax)

**4. Assertions (when enabled):**
```cpp
PIL_ASSERT(condition, "message");       // Application asserts
PIL_CORE_ASSERT(condition, "message");  // Engine asserts
```
Enable by defining `PIL_ENABLE_ASSERTS` (currently not defined)

**5. Shader Uniform Naming:**
- Use consistent naming convention: `u_Transform`, `u_Color`, `u_ViewProjection`, `u_Texture`
- Use uniform blocks for shared data and push constants for small per-draw parameters.

**6. GLM Usage:**
- GLM is used for all math operations (vectors, matrices, transforms)
- Common includes: `<glm/glm.hpp>`, `<glm/gtc/matrix_transform.hpp>`
- Functions: `glm::translate()`, `glm::rotate()`, `glm::scale()`, `glm::radians()`

**7. OpenGL Context:**
- `OpenGLSwapchain::ConfigureWindow()` supplies the graphics hints before native window creation.
- The device activates the window context and loads GLAD2 when the renderer initializes.
- The swapchain acquires the drawable in pixels, applies VSync and presents the main window.

**8. Pipeline Vertex Layout:**
- Use `BufferLayout` with `BufferElement` to define vertex structure
- Example:
  ```cpp
  spec.VertexLayout = {
      { ShaderDataType::Float3, "a_Position" },
      { ShaderDataType::Float4, "a_Color" },
      { ShaderDataType::Float2, "a_TexCoord" }
  };
  ```
- `OpenGLPipeline` owns the VAO and configures attributes from the pipeline layout
- Supports all common types: Float, Float2, Float3, Float4, Int, etc.

**9. Texture Loading:**
- Textures loaded via stb_image (single-header library)
- Images use the engine’s bottom-left origin
- Asset paths resolved via `AssetManager` - searches development and distribution paths
- Create a sampled descriptor with `DescriptorWrite::Sampled(binding, texture, element)` and bind the complete set with `cmd.BindDescriptorSet(set, descriptors)`.

**10. Camera Matrices:**
- OrthographicCamera maintains separate view and projection matrices
- Combined into `ViewProjectionMatrix` for shaders
- Update view matrix when position/rotation changes: automatically handled internally
- Update projection matrix on resize: handled by `OrthographicCameraController::OnEvent()`

## Validation Steps

**After code changes, ALWAYS:**
1. Build: `cmake --build --preset windows-debug`
2. Check for compilation errors (see Known Issues section)
3. Verify build outputs exist:
   - `Test-Path bin/Debug-x64/Pillar/Pillar.lib` should return True
   - `Test-Path bin/Debug-x64/Sandbox/SandboxApp.exe` should return True
   - `Test-Path bin/Debug-x64/Tests/PillarTests.exe` should return True
4. Run tests: `ctest --preset windows-debug` or `.\bin\Debug-x64\Tests\PillarTests.exe`
   - All tests should pass
   - Fix any failing tests before proceeding
5. Run application: `.\bin\Debug-x64\Sandbox\SandboxApp.exe`
   - Window should appear with textured and colored quads
   - Test camera controls: WASD movement, Q/E rotation, mouse wheel zoom
   - Test ESC to close

**Before committing:**
1. Ensure code compiles without warnings
2. All unit tests pass
3. Check GitHub Actions will pass (uses `cmake --preset ci`)
4. Verify no hardcoded paths or user-specific configurations
5. Test that application runs and renders correctly
6. Update tests if you changed behavior
7. Ensure Python/jinja2 requirement is documented if modified

## Current Features & Status

**Implemented:**
- ✅ Event system (keyboard, mouse, window events, audio events)
- ✅ Layer system with update/event handling
- ✅ ImGui integration (docking branch)
- ✅ Input polling API (keyboard and mouse)
- ✅ OpenGL rendering abstraction
- ✅ Shader system with uniform support
- ✅ Vertex/Index buffer abstractions
- ✅ Pipeline-owned vertex input state
- ✅ Flexible vertex layout system (BufferLayout with ShaderDataType)
- ✅ 2D texture loading and binding (PNG, JPG, BMP, TGA via stb_image)
- ✅ Asset management system (AssetManager for path resolution)
- ✅ 2D rendering API (Renderer2D with quad drawing)
- ✅ Orthographic camera system with controller
- ✅ Camera controls (movement, rotation, zoom)
- ✅ Window management (GLFW)
- ✅ Logging system (spdlog)
- ✅ Audio system (OpenAL-Soft backend)
  - ✅ AudioEngine static API (init/shutdown, factory methods)
  - ✅ AudioBuffer/AudioSource abstractions
  - ✅ WAV file loading (8/16-bit PCM, mono/stereo)
  - ✅ 2D and 3D spatial audio
  - ✅ Volume, pitch, looping controls
  - ✅ AudioClip wrapper for simple playback
  - ✅ AudioListener utility
  - ✅ ECS integration (AudioSourceComponent, AudioListenerComponent, AudioSystem)
  - ✅ Audio events (AudioPlaybackEvent, AudioEngineEvent)
- ✅ Entity Component System (EnTT)
  - ✅ Scene management
  - ✅ Entity creation/destruction
  - ✅ Component system (Transform, Tag, UUID, Hierarchy, Physics, Audio)
  - ✅ System architecture (Physics, Audio, etc.)
- ✅ Physics system (Jolt), flat and 3D objects in one world
  - ✅ Rigidbody and Collider components
  - ✅ Spatial hash grid for broad-phase collision
  - ✅ Line checks (raycasts)
- ✅ Unit testing framework (Google Test)
- ✅ CI/CD pipeline with automated tests
- ✅ Static Pillar library with OpenAL-Soft shared runtime packaging




## Testing Strategy

**Testing Approach:**
- Unit tests for business logic and data structures
- Integration tests for subsystem interactions
- Mock objects for GLFW/OpenGL when testing window/renderer (future)
- CI runs all tests on every commit
- Target: < 5 seconds total test execution time

**See `Tests/README.md` for detailed testing documentation.**

## Trust These Instructions

These instructions are comprehensive and verified against the actual codebase state (as of latest update). Only perform additional exploration if:
- Instructions reference a file/path that doesn't exist
- Build commands fail with unexpected errors
- The information contradicts observed behavior

When in doubt about architecture or patterns, refer back to this document before exploring the codebase.

## Review and Update
Periodically review these instructions for accuracy as the codebase evolves. Update sections as needed to reflect new dependencies, build steps, or architectural changes.
