# Pillar Engine API Reference

A comprehensive guide to all public APIs available in the Pillar Engine. This document helps developers and AI agents quickly discover and understand available features.

---

## Table of Contents

1. [Getting Started](#getting-started)
2. [Core Systems](#core-systems)
3. [Rendering](#rendering)
4. [Entity Component System (ECS)](#entity-component-system-ecs)
5. [Audio System](#audio-system)
6. [Input System](#input-system)
7. [Scene Management](#scene-management)
8. [Assets](#assets)
9. [Utility Classes](#utility-classes)
10. [Quick Reference Tables](#quick-reference-tables)

---

## Getting Started

### Main Include

```cpp
#include <Pillar.h>  // Includes all public headers
```

### Application Entry Point

```cpp
class MyGame : public Pillar::Application
{
public:
    MyGame()
    {
        PushLayer(new GameLayer());
    }
};

Pillar::Application* Pillar::CreateApplication()
{
    return new MyGame();
}
```

---

## Core Systems

### Application

**Header:** `Pillar/Application.h`

| Method | Description |
|--------|-------------|
| `Run()` | Main application loop (called automatically) |
| `Close()` | Request application shutdown |
| `PushLayer(Layer*)` | Add a layer to the stack |
| `PushOverlay(Layer*)` | Add an overlay (renders on top) |
| `GetWindow()` | Get the main window reference |
| `Get()` | Static accessor to application instance |

### Layer

**Header:** `Pillar/Layer.h`

Base class for game logic organization. Override these virtual methods:

| Method | Description |
|--------|-------------|
| `OnAttach()` | Called when layer is added |
| `OnDetach()` | Called when layer is removed |
| `OnUpdate(float dt)` | Called every frame with delta time |
| `OnEvent(Event& e)` | Handle input/window events |
| `OnImGuiRender()` | Render ImGui debug UI |

### Time

**Header:** `Pillar/Time.h`

```cpp
// Get delta time (scaled by time scale)
float dt = Pillar::Time::GetDeltaTime();

// Get unscaled delta time
float realDt = Pillar::Time::GetUnscaledDeltaTime();

// Slow motion / pause
Pillar::Time::SetTimeScale(0.5f);  // Half speed
Pillar::Time::SetTimeScale(0.0f);  // Paused

// Time since startup
float elapsed = Pillar::Time::GetTimeSeconds();

// Frame counter
uint64_t frame = Pillar::Time::GetFrameCount();
```

### Logger

**Header:** `Pillar/Logger.h`

```cpp
// Client application logging
PIL_TRACE("Debug info: {}", value);
PIL_INFO("Information: {}", message);
PIL_WARN("Warning: {}", warning);
PIL_ERROR("Error: {}", error);

// Engine-internal logging (for Pillar development)
PIL_CORE_TRACE("...");
PIL_CORE_INFO("...");
PIL_CORE_WARN("...");
PIL_CORE_ERROR("...");
```

---

## Rendering

### Renderer2D (Primary API)

**Header:** `Pillar/Renderer/Renderer2D.h`

High-performance batched 2D renderer. **Use this for most 2D rendering.**

```cpp
// Lifecycle: Application calls Pillar::Renderer::Init(window)/Shutdown(), which creates the
// graphics backend and initializes Renderer2D and Lighting2D. Game code never calls these.

// Application begins and ends the frame. BeginScene targets its window output.
Pillar::Renderer2D::BeginScene(camera, {0.1f, 0.1f, 0.1f, 1.0f});

// Draw colored quad
Pillar::Renderer2D::DrawQuad({0, 0}, {1, 1}, {1, 0, 0, 1});

// Draw textured quad
Pillar::Renderer2D::DrawQuad({2, 0}, {1, 1}, texture);

// Draw with texture + color tint
Pillar::Renderer2D::DrawQuad({4, 0}, {1, 1}, {1, 1, 1, 1}, texture);

// Draw rotated quad (rotation in radians)
Pillar::Renderer2D::DrawRotatedQuad({0, 2}, {1, 1}, glm::radians(45.0f), {0, 1, 0, 1});

// Draw from texture atlas
Pillar::Renderer2D::DrawQuad({0, 0}, {1, 1}, {1, 1, 1, 1}, atlas, "sprite_name");

// Debug drawing
Pillar::Renderer2D::DrawLine({0, 0}, {5, 5}, {1, 1, 1, 1});
Pillar::Renderer2D::DrawRect({0, 0}, {2, 2}, {0, 1, 0, 1});
Pillar::Renderer2D::DrawCircle({3, 3}, 1.0f, {0, 0, 1, 1});

// ECS convenience
Pillar::Renderer2D::DrawSprite(transform, sprite);

Pillar::Renderer2D::EndScene();
```

Sprite colours are stored with 8 bits per channel. Values below 0 or above 1 are clamped before
they are multiplied with the texture, so a tint cannot brighten a texture.

`BeginScene` also accepts any view-projection matrix, for example to put sprites into a 3D view.
Quads lie in the XY plane and cover each other in drawing order, whatever their distance.

```cpp
Pillar::Renderer2D::BeginScene(perspectiveCamera.GetViewProjectionMatrix(), pass); // or an open CommandList
```

### Camera

**Header:** `Pillar/Renderer/OrthographicCamera.h`, `Pillar/Renderer/OrthographicCameraController.h`

```cpp
// Manual camera
Pillar::OrthographicCamera camera(-16.0f, 16.0f, -9.0f, 9.0f);
camera.SetPosition({0, 0, 0});
camera.SetRotation(0.0f);

// Camera controller with built-in input (recommended)
float aspectRatio = 16.0f / 9.0f;
Pillar::OrthographicCameraController controller(aspectRatio, true);  // true = enable rotation

// In OnUpdate:
controller.OnUpdate(deltaTime);  // Handles WASD, Q/E rotation, scroll zoom

// In OnEvent:
controller.OnEvent(event);  // Handles resize, scroll

// Get camera for rendering
Renderer2D::BeginScene(controller.GetCamera());

// Control zoom
controller.SetZoomLevel(2.0f);  // 2x zoom out
```

### Textures

**Header:** `Pillar/Renderer/Texture.h`

```cpp
// Load texture (auto-resolves path via AssetManager)
auto texture = Pillar::Texture2D::Create("my_sprite.png");

// Get dimensions
uint32_t width = texture->GetWidth();
uint32_t height = texture->GetHeight();
```

By default a texture has hard pixels when enlarged and no smaller copies, which suits pixel art.
Textures on 3D surfaces usually want all three settings:

```cpp
Pillar::TextureSettings settings;
settings.Magnification = Pillar::TextureFilter::Linear; // blend enlarged pixels
settings.Mipmaps = true;                                // no flickering in the distance
settings.MaxAnisotropy = 8;                             // sharp floors and walls at flat angles
auto bricks = Pillar::Texture2D::Create("bricks.png", settings);
```

Leave `Mipmaps` off for sprite sheets and atlases: in the smaller copies neighbouring sprites run
into each other. `MaxAnisotropy` only works with `Linear` magnification and is limited to what the
GPU supports.

### Texture Atlas

**Header:** `Pillar/Renderer/TextureAtlas.h`

```cpp
// Create atlas from texture file
auto atlas = Pillar::TextureAtlas::Create("spritesheet.png");

// Define sprites manually
atlas->AddSubTexture("player_idle", 
    Pillar::SubTexture::CreateFromGrid(0, 0, 32, 32, 256, 256));

// Or load from JSON (TexturePacker format)
atlas->LoadFromJSON("spritesheet.json");

// Get sprite for rendering
auto sprite = atlas->GetSubTexture("player_idle");

// Direct draw
Pillar::Renderer2D::DrawQuad(pos, size, color, atlas, "player_idle");
```

### Framebuffer (Render to Texture)

**Header:** `Pillar/Renderer/Framebuffer.h`

```cpp
Pillar::FramebufferSpecification spec;
spec.Width = 1280;
spec.Height = 720;
auto framebuffer = Pillar::Framebuffer::Create(spec);

// Render to framebuffer
Pillar::Renderer2D::BeginScene(camera, *framebuffer);
// ... draw scene ...
Pillar::Renderer2D::EndScene();

// Sample the color attachment in a different pass with a matching pipeline.
Pillar::DescriptorSetLayout source{ { 0, Pillar::DescriptorType::SampledTexture, Pillar::ShaderStage::Fragment } };
auto images = Pillar::DescriptorSet::Create(source, {
    Pillar::DescriptorWrite::ColorAttachment(0, framebuffer)
});
commandList.BindDescriptorSet(0, images);

// Resize on window resize
framebuffer->Resize(newWidth, newHeight);
```

`Create` returns null and logs why if a side is empty or longer than `Framebuffer::MaxSize` (8192
pixels), if there is no attachment, or if a format is in the wrong place. Shaders read the colour
blended between pixels and find the edge colour beyond the edges.

### 2D Lighting

**Header:** `Pillar/Renderer/Lighting2D.h`

```cpp
// Lighting2D is initialized by Renderer::Init(window); just configure and use it.
Pillar::Lighting2DSettings settings;
settings.AmbientColor = {0.1f, 0.1f, 0.15f};
settings.AmbientIntensity = 0.15f;
settings.EnableShadows = true;

// Begin lit scene
Pillar::Lighting2D::BeginScene(camera, viewportWidth, viewportHeight, settings);

// Draw your scene here with Renderer2D::DrawQuad()
// ...

// Submit lights
Pillar::Light2DSubmit light;
light.Position = {5.0f, 3.0f};
light.Color = {1.0f, 0.8f, 0.6f};
light.Radius = 10.0f;
light.Intensity = 1.5f;
Pillar::Lighting2D::SubmitLight(light);

// Submit shadow casters
Pillar::ShadowCaster2DSubmit caster;
caster.WorldPoints = { {0,0}, {1,0}, {1,1}, {0,1} };
Pillar::Lighting2D::SubmitShadowCaster(caster);

Pillar::Lighting2D::EndScene();
```

### Post-Processing

**Header:** `Pillar/Renderer/PostProcessing.h`

```cpp
auto vignette = std::make_shared<Pillar::VignetteEffect>();
vignette->SetRadius(0.8f);
vignette->SetSoftness(0.4f);

Pillar::PostProcessStack stack;
stack.Init(width, height);
stack.AddEffect(vignette); // AddEffect calls Init()

// Draw the scene into an image, then put the effects over it. The last one renders to the screen.
Pillar::RenderPassInfo pass;
pass.Target = sceneFramebuffer.get();
pass.ClearColor = true;
Pillar::SceneRenderer::Render(scene, view, pass);
stack.Process(sceneFramebuffer);
```

| Effect | What it does |
|---|---|
| `GrayscaleEffect` | Takes the colours away. |
| `VignetteEffect` | Darkens the corners. |
| `ChromaticAberrationEffect` | Coloured fringes towards the edges. |
| `GrainGradientEffect` | A grainy print in seven inks, from dark to bright: `SetPalette`, `SetGrain`, `SetGrainSize`, `SetExposure`. |
| `ThresholdEffect` | Three colours only: `SetPalette`, and `SetThresholds(low, high)` for where the middle one starts and ends. |

All have `SetEnabled` and `SetIntensity`. With every effect off, the picture reaches the screen as it
is. The stack follows the size of the picture, so only the framebuffer has to be resized.
The sandbox shows them on a real scene: set `PILLAR_DEMO=matriarch`.

The stack takes a shared framebuffer and binds the fullscreen quad buffers. Custom effects
implement `Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input)`.
Bind the effect pipeline, call `cmd.BindDescriptorSet(0, input)`, set any push constants
and call `DrawFullscreen(cmd)`. The input is a fragment texture at set 0, binding 0.

### Meshes

**Header:** `Pillar/Renderer/Mesh.h`

`MeshData` is a mesh on the CPU and `Mesh` is its copy on the GPU. `MeshData::CreateCube()`,
`CreatePlane()` and `CreateSphere(segments, rings)` make shapes one unit in size. `CreateCapsule()`
and `CreateCylinder()` take a radius and a height, and stand up along Y. Everything else goes through `Pack()`, which takes plain vertices, triangle indices and optionally submeshes
(one index range per material):

```cpp
std::vector<Pillar::MeshVertex> vertices = { { position, normal, texCoord }, ... };
Pillar::MeshData data = Pillar::MeshData::Pack(vertices, indices, { { 0, 36 }, { 36, 12 } });
auto mesh = Pillar::Mesh::Create(data); // null if the data is not valid
```

A packed vertex takes 16 bytes in two buffers: the position alone in slot 0, normal and texture
coordinate in slot 1. The pipeline gets its layouts from `Mesh`:

```cpp
spec.VertexLayout = Pillar::Mesh::GetPositionLayout();          // in vec3 a_Position; at location 0
spec.ExtraVertexLayouts = { Pillar::Mesh::GetAttributeLayout() }; // in vec3 a_Normal; and in vec2 a_TexCoord;

mesh->Bind(*cmd);
cmd->SetPushConstants(objectMatrix * mesh->GetUnpackTransform());
mesh->Draw(*cmd, 0);                                            // (subMesh, level = 0, instances = 1, firstInstance = 0)
```

- Positions are stored relative to the mesh's centre and size. Always multiply the object's matrix
  by `GetUnpackTransform()`. It scales all axes equally, so normals stay correct.
- If a texture repeats across the mesh, compute `offset + a_TexCoord * scale` in the shader with
  `GetTexCoordOffset()` and `GetTexCoordScale()`. They are 0 and 1 for coordinates from 0 to 1.
- `GetBox()` and `GetSphere()` enclose the mesh before the object's matrix is applied.
- `MeshData::Levels` holds detail levels. All levels share the vertices and have the same submeshes.
  `Pack()` fills in level 0. An importer can append indices and add more levels.
- Indices take 2 bytes up to 65,535 vertices and 4 bytes above that.

### Materials

**Headers:** `Pillar/Renderer/Material.h`, `Pillar/Assets/MaterialFile.h`

A material says what a surface looks like. It is an asset (`.material.json`), so many objects can share one, and changing it changes all of them.

```cpp
Pillar::MaterialData brick;
brick.BaseColor = { 0.8f, 0.3f, 0.2f, 1.0f };      // As a colour picker shows it
brick.BaseColorTexture = assets.FindByPath("textures/brick.png");
brick.Roughness = 0.9f;                            // 0 is a mirror, 1 is chalk
brick.Metallic = 0.0f;                             // 1 is bare metal
Pillar::SaveMaterial(assets.GetRoot() / "materials/brick.material.json", brick);

// Or without a file. The ID works until the asset folder is closed and can't be saved in a scene.
const Pillar::AssetID id = assets.Add(Pillar::Material::Create(brick));
```

| Setting | Meaning |
|---|---|
| `Shading` | `Lit`, or `Unlit` to ignore all lights |
| `Surface` | `Solid`, `Cutout` (each pixel is there or missing: leaves, fences) or `SeeThrough` (glass). `Solid` is the fastest |
| `TwoSided` | Draws the back too. For leaves and cloth |
| `NormalTexture`, `NormalStrength` | Fakes small bumps with light |
| `MetallicRoughnessTexture` | Green multiplies `Roughness`, blue multiplies `Metallic`, as in glTF |
| `Emissive`, `EmissiveStrength`, `EmissiveTexture` | Light the surface gives off by itself. It doesn't light other objects |
| `AlphaCutoff` | `Cutout` pixels with less alpha than this are missing |
| `TexCoordScale`, `TexCoordOffset` | Repeats and shifts all textures of the material |

### Renderer3D

**Header:** `Pillar/Renderer/Renderer3D.h`

Most games never call this: put objects in a scene and use [SceneRenderer](#scenerenderer). Renderer3D collects meshes, leaves out those the camera can't see, sorts the rest so that equal ones are drawn together, and draws them into an image of its own. `Composite` then puts that image, with its depth, into the pass of your choice.

```cpp
Pillar::Renderer3D::BeginScene({ viewMatrix, projection }, light);
Pillar::Renderer3D::AddLamp({ { 0.0f, 3.0f, 0.0f } });          // At this place
Pillar::Renderer3D::DrawMesh(*mesh, 0, *material, transform);   // Part 0 of the mesh
Pillar::Renderer3D::EndScene(commands, { width, height });      // Between render passes

commands.BeginRenderPass(pass);                                 // Its target needs depth
Pillar::Renderer3D::Composite(commands);
```

`Renderer3D::GetStats()` counts the meshes, how many were out of view and the draw calls. `Renderer3D::GetOptions()` switches each speed-up on and off:

| Option | Default | What it does |
|---|---|---|
| `Culling` | on | Skips meshes the camera can't see |
| `Instancing` | on | Draws equal meshes with equal materials in one draw call |
| `DetailLevels`, `DetailError` | on, 1 pixel | Uses simpler versions of meshes that are small on screen |
| `SmallTarget` | off | Half the bytes per pixel when nothing is see-through. Smooth gradients can show faint steps |
| `Resolution` | 1 | Size of the 3D image, from 0.25 to 1. Sprites and text stay sharp |
| `Samples` | 4 | Smooths the edges of meshes. 1 leaves them jagged and is faster |
| `Shadows` | on | Shadows from the sun |
| `ShadowMapSize` | 4096 | Pixels on a side, from 256 to 8192. More makes sharper shadows |

`DrawMeshes` shares the collecting between the processor's cores. It pays off from a few thousand objects, and SceneRenderer always uses it.

```cpp
Pillar::Renderer3D::DrawMeshes(objects.size(), [&](Pillar::MeshList& list, size_t begin, size_t end) {
    for (size_t i = begin; i < end; ++i) // Other ranges run at the same time
        if (Pillar::Renderer3D::BeginObject(list, *objects[i].Mesh, 1, objects[i].Rows, uint32_t(i), true))
            Pillar::Renderer3D::DrawPart(list, 0, *objects[i].Material);
});
```

### Graphics device and resource creation

`Renderer::Init(window)` creates the active `GraphicsDevice` before initializing the rendering frontends.
`Application` manages this lifetime. In a standalone renderer, create the window first and release
your GPU resources before `Renderer::Shutdown()`. OpenGL is always built. Vulkan is optional.

`Renderer::GetDevice()` returns a borrowed pointer to the active device. It returns `nullptr`
outside that lifetime, as do the static GPU resource factories. Use `Renderer::GetAPI()` to
query the current backend or the configured default before initialization.

```cpp
// Both forms allocate on the same device during an active renderer lifetime.
auto dynamicVertices = Pillar::VertexBuffer::Create(4096);
auto indices = Pillar::Renderer::GetDevice()->CreateIndexBuffer(indexData, indexCount);
auto camera = Pillar::UniformBuffer::Create(sizeof(glm::mat4));
```

`VertexBuffer::Create(data, byteSize)` accepts immutable vertex bytes, including arrays of
interleaved structs. Put the layout in `PipelineSpecification::VertexLayout`. Bind the pipeline,
buffers and textures through `CommandList`. Use push constants or uniform buffers for shader parameters.
`Texture2D::Create(path)` decodes an RGBA8 image and falls back to the device's checkerboard on load failure.

`Texture2D::Create(image)` takes a `TextureImage` with pixels that are ready for the GPU: `RGBA8`, or
the compressed `BC4`, `BC5` and `BC7`. The image brings either one level or all of them down to 1x1.
`TextureLevelSize()` gives the bytes in a level, and `Renderer::GetDevice()->SupportsTextureFormat()`
says whether the GPU can read the format.

### Vulkan backend

Configure with `PILLAR_ENABLE_VULKAN=ON` as described in the [build instructions](../README.md#optional-vulkan-backend).
`GraphicsDevice::IsBackendBuilt(RendererAPI::Vulkan)` reports compile-time availability.
Choose the backend before window creation. `PILLAR_RENDERER=vulkan` selects Vulkan for every
window whose `WindowProps::API` the program does not set itself.

```cpp
Pillar::WindowProps props("My game", 1280, 720);
props.API = Pillar::RendererAPI::Vulkan;
Pillar::Application app(props);
app.Run();
```

The Windows backend selects a Vulkan 1.3 GPU with a shared graphics/present queue,
swapchain and dynamic rendering support, a UNORM RGBA8 or BGRA8 surface, a depth and a
depth-stencil format, drawing into `R11G11B10F`, and non-uniform indexing of at least 32 sampled textures per stage.
An unsupported request fails during startup. Set
`PILLAR_VULKAN_VALIDATION=1` to enable the Khronos validation layer when installed.
If the SDK was extracted locally, set `VK_LAYER_PATH` to its `Bin` directory first.

### Choosing the GPU

On a PC with two GPUs, both backends use the discrete one. `EntryPoint.h` exports the variables
that the NVIDIA and AMD OpenGL drivers look for; Vulkan picks the device itself. Set
`PILLAR_GPU=integrated` before launch to use the power-saving GPU on either backend. The log line
`Graphics device: ...` and `Renderer::GetDevice()->GetAdapterName()` say which one is running.
An executable without `EntryPoint.h` can include `Pillar/Renderer/GpuPreference.h` in one source
file and call `ApplyGpuPreference()` before creating its window.

### Depth

Depth is reversed on every backend: 1 at the near plane, falling to 0 far away. The defaults match,
so a pass only needs `ClearDepth = true` (clears to 0) and a pipeline only needs `DepthTest` and
`DepthWrite` (compares with `CompareOp::Greater`). Build projections with `OrthographicProjection()`
and `PerspectiveProjection()` from `Pillar/Renderer/Projection.h`. A matrix straight from
`glm::perspective` or `glm::ortho` has the opposite direction. `PerspectiveCamera` has no far distance.

### Frame stats

`Renderer::GetStats()` returns a `FrameStats` for the newest fully measured frame, a few frames old:

- `FrameMs`, `CpuMs`, `WaitMs` and `GpuMs`, plus GPU time per render pass. Name a pass with `RenderPassInfo::Name`.
- `DrawCalls`, `Triangles`, `PipelineBinds`, `DescriptorBinds` and `UploadedBytes`.

With VSync on, `WaitMs` is high and that is normal. ImGui's own draws are not counted, and detached
ImGui windows are not timed. Reading the stats never makes the CPU wait for the GPU.

`Renderer::GetDevice()->QueryVideoMemory()` returns the bytes of GPU memory in use and the budget, or
zero for what the driver does not tell. Vulkan counts this program, OpenGL (NVIDIA only) all programs.

### Measuring

The sandbox measures itself. Use a Release build, close other programs, and plug a laptop in:

```powershell
.\bin\Release-x64\Sandbox\SandboxApp.exe --benchmark --out results.csv
```

It draws a list of scenes with a camera that takes the same path every time, once normally and once with each speed-up switched off. The variants take turns, five rounds each, so a laptop that slows down as it warms up treats all of them alike. It prints a summary, writes every round to the CSV file and closes.

| Argument | Meaning |
|---|---|
| `--scene cubes` | Only scenes with this in their name. `--list` prints all names |
| `--rounds 5`, `--frames 120` | How often, and how many frames each time |
| `--model ship.glb` | Adds a scene with 400 copies of a model |
| `--loading` | Times the first load of every asset instead, then loads all textures in the background |

Set `PILLAR_RENDERER=vulkan` for Vulkan and `PILLAR_GPU=integrated` for the other graphics card. `Application::GetArguments()` gives a program its own arguments.

### Speed-ups that can be switched off

`Renderer::GetOptions()` returns a `RendererOptions` to change, for example to measure what a speed-up
saves or to find out whether one breaks something. A change takes effect at the next `BeginFrame()`, and
none of them changes what is drawn. All are on by default:

- `InstancedSprites`: a sprite goes to the GPU as one record of 60 bytes instead of four vertices of 28.
- `MappedBuffers` (OpenGL): per-frame data goes straight into memory that the GPU reads.
- `StateCache` (OpenGL): the engine remembers what is bound and skips calls that would change nothing.
  It then no longer puts back the OpenGL state that it found. OpenGL calls of your own belong between
  command lists, where they cannot confuse the engine, and must set all the state they need.

### Frames in flight

Both backends use two frames in flight. A successful `EndFrame()` queues the work and can
return while the GPU is still drawing. Keep writing dynamic buffer data each frame.
A write between frames can wait for prior submissions and updates both frame slots.
Use `Renderer::GetDevice()->WaitIdle()` when CPU code needs all queued work to finish.

`Texture2D::SetData` copies the input pixels before returning. Pillar batches GPU
transfers ahead of draws on the graphics queue at submission, including uploads
requested before `BeginFrame()`. The next draw can use the texture without an
explicit wait. To load files ahead of time on other threads, see [loading ahead](#loading-ahead).
See [how Vulkan frames overlap](../Pillar/docs/Rendering_System_Guide.md#how-vulkan-frames-overlap).

### Vulkan pipeline cache

The Vulkan backend keeps the driver's compiled pipelines in
`%LOCALAPPDATA%\Pillar\pipelines-<vendor>-<device>.bin`, so later runs create them faster. The file
is written at renderer shutdown and can be deleted at any time. A damaged file, or one from another
GPU or driver version, is ignored and replaced. Set `PILLAR_CACHE_DIR` to use another folder.

### Vulkan shaders

A Vulkan build compiles the engine's own shaders to SPIR-V and puts the result into the library.
They are listed in `Pillar/Renderer/EngineShaders.h`: add every new engine shader there. All other
shaders, including changed copies of the engine's, are compiled with shaderc when they are created.

The backend checks shader bindings and push constant ranges with SPIRV-Reflect. Keep using the
shared shader macros below.
Vulkan-enabled executables need the Vulkan loader and `shaderc_shared.dll`. When
consuming a Vulkan-enabled Pillar SDK, set `VULKAN_SDK` before configuring the client
and use `pillar_copy_runtime_dependencies` to copy the shader compiler and OpenAL.

### Window and frame lifecycle

Choose `WindowProps::API` before constructing an `Application` or calling `Window::Create(props)`.
The selected backend configures the native window, creates the device and supplies the ImGui renderer.
The default is OpenGL. `RendererAPI::None` creates a standalone native window without a graphics
context and cannot initialize a rendering application.

`Application::Run()` polls events and manages frames for layers. Standalone renderers use
the same sequence after `Renderer::Init(*window)` succeeds.

```cpp
// Inside the event loop
window->PollEvents();
Pillar::RenderPassInfo mainPass;
mainPass.ClearColor = true;
mainPass.ClearDepth = true;
const auto begin = Pillar::Renderer::BeginFrame(mainPass);
if (begin == Pillar::FrameResult::Skipped)
    continue;
if (begin == Pillar::FrameResult::Error)
    break;

// Record and submit scene and UI work here.
if (Pillar::Renderer::EndFrame() == Pillar::FrameResult::Error)
    break;
```

A null main target acquires the window swapchain. A non-null `mainPass.Target` renders
offscreen and bypasses acquisition and presentation. Keep that framebuffer alive until
`EndFrame()`. The main target supplies `Renderer::GetFrameWidth()` and `GetFrameHeight()`
in pixels. `Window::GetWidth()` and `GetHeight()` report logical coordinates.
`Window::SetVSync()` takes effect at the next window acquisition.

Without VSync, Vulkan prefers a mode that does not tear, where waiting for the screen can hide what a
frame costs. To measure, call `Renderer::GetDevice()->GetSwapchain().SetUncapped(true)`, which presents
every frame at once. `GetPresentMode()` says which mode the swapchain really uses.

Only a successful `BeginFrame()` opens a frame. A minimized window or a surface change
can return `Skipped`. Poll events and retry on the next iteration. `EndFrame()` always
closes an active frame, even when presentation returns `Skipped`. Shut down the renderer
before destroying the window.

### Pipelines and Command Lists

**Headers:** `Pillar/Renderer/Pipeline.h`, `Pillar/Renderer/CommandList.h`, `Pillar/Renderer/UniformBuffer.h`

Backend-agnostic, Vulkan-shaped rendering API used by `Renderer2D`, `Lighting2D` and `PostProcessStack`.
All fixed-function state is baked into a `Pipeline`; draws are recorded into explicit render passes.

```cpp
Pillar::PipelineSpecification spec;
spec.ShaderProgram = shader;
spec.VertexLayout = { { Pillar::ShaderDataType::Float2, "a_Position" } };
spec.Blend = Pillar::BlendMode::Additive;
spec.Layout.PushConstants = { sizeof(params), Pillar::ShaderStage::Fragment };
auto pipeline = Pillar::Pipeline::Create(spec);

auto cmd = Pillar::CommandList::Create();
cmd->Begin();                       // Inside a successful renderer frame
Pillar::RenderPassInfo pass;
pass.Target = framebuffer.get();    // nullptr selects this frame's main target
pass.ClearColor = true;
cmd->BeginRenderPass(pass);
cmd->BindPipeline(*pipeline);       // bind after BeginRenderPass
cmd->BindVertexBuffer(*vertexBuffer);
cmd->BindIndexBuffer(*indexBuffer);
cmd->SetPushConstants(params);      // <= 128 bytes
cmd->DrawIndexed(6);                // (indexCount, firstIndex = 0, vertexOffset = 0, instanceCount = 1, firstInstance = 0)
cmd->EndRenderPass();
cmd->End();
Pillar::Renderer::Submit(*cmd);
```

Each pass uses its target's pixel size. Submit each ended list once, in recording order.
After submission you can record another list of commands with the same object. An incomplete
frame fails at `EndFrame()` and is discarded without presentation.
For `Renderer2D`, use `BeginScene(camera, framebuffer, &clearColor)` for an offscreen target,
or pass a `RenderPassInfo` to describe the pass. To mix `Renderer2D` into your own pass, call
`Renderer2D::BeginScene(camera, *cmd)` after `BeginRenderPass`; `Renderer2D::EndScene()`
flushes into that pass and leaves the command list open.

Vertex elements can be packed. `Byte4`, `UByte4`, `Short4`, `UShort2` and `UShort4` read as floats
from -1 to 1 or 0 to 1 when `Normalized` is set, and as integers otherwise. `Half2` and `Half4` hold
16-bit floats, and `Packed10_10_10_2` a signed normalized vector, for example from
`glm::packSnorm3x10_1x2`. Some Vulkan GPUs cannot read the last one: check
`Renderer::GetDevice()->SupportsVertexType()` or use `Mesh`, which falls back by itself.

A pipeline reads up to four vertex buffers. `ExtraVertexLayouts` describes slots 1 and up, and shader
locations count on from one slot to the next. A `VertexRate::PerInstance` buffer advances once per
instance, which draws many copies of a mesh in one call:

```cpp
spec.VertexLayout = { { Pillar::ShaderDataType::Float3, "a_Position" } };          // location 0
spec.ExtraVertexLayouts = { Pillar::BufferLayout(
    { { Pillar::ShaderDataType::Mat4, "i_Transform" } }, Pillar::VertexRate::PerInstance) }; // locations 1 to 4

cmd->BindVertexBuffer(*vertices, 0);
cmd->BindVertexBuffer(*transforms, 1);
cmd->DrawIndexed(indexCount, 0, 0, 100); // 100 instances
```

Use the per-instance data instead of `gl_InstanceID` or `gl_InstanceIndex`, which count differently
on the two backends. Draws are skipped with an error while a slot has no buffer.

`BlendMode::Alpha` and `BlendMode::Premultiplied` both leave the area covered in the target's alpha,
so a target cleared to (0, 0, 0, 0) can be drawn over something else afterwards. Its colours are then
already multiplied by alpha: draw it with `Premultiplied`.

Set `RenderPassInfo::DiscardDepth` when nothing after a pass needs its depth and stencil. The GPU
then does not have to write them to memory. A later pass must clear both before using them. Clearing
colour, or depth and stencil together, also saves the GPU from loading the old contents.

`ReadPixels` copies part of a framebuffer's colour to the CPU without making it wait for the GPU:

```cpp
cmd->EndRenderPass();                                  // the pass that drew the object ids
auto picked = cmd->ReadPixels(*idTarget, mouseX, mouseY); // one pixel, bottom-left origin

// In a later frame, usually the second one after it
if (picked && picked->IsReady())
    Select(picked->At<uint32_t>(0, 0));
```

The framebuffer can be resized or destroyed in the meantime. Pixels arrive in `Renderer::BeginFrame()`
or `GraphicsDevice::WaitIdle()`, and never if their frame was discarded.

Shader conventions (GLSL 450): write resources with the backend-neutral macros from
`Pillar/Renderer/ShaderSource.h`, which each backend defines when it compiles the shader:
`PIL_PUSH_CONSTANTS Name { ... };` (std140, <= 128 bytes), `PIL_UNIFORM_BUFFER(set, binding) Name { ... };`,
`PIL_TEXTURE(set, binding) sampler2D u_Name;`, `PIL_NONUNIFORM(i)` for sampler-array indices, and
`PIL_VERTEX_INDEX` for the number of the vertex.
On OpenGL that index must be the same for the whole draw; select through constant indices to vary it per fragment.
Every stage input and output needs `layout(location = N)`. Both set and binding numbers
are significant. The OpenGL backend reflects active shader resources and assigns native slots.
Pipeline creation fails if the layout omits a required binding, stage, array element or push range.

Attachment formats (`Pillar/Renderer/RenderFormat.h`): every `FramebufferSpecification` and
`PipelineSpecification` carries `AttachmentFormats Attachments` (default `RGBA8` color +
`DepthStencil`, the same as the window's `WindowAttachmentFormats`). A pipeline only binds in a
pass whose target has identical formats; mismatches are logged and its draws are skipped.
Use `RenderFormat::RGBA16F` for HDR targets, or `R11G11B10F` for half the memory if they need no
alpha and no negative values. `R32UInt` holds whole numbers such as object ids: the fragment shader
writes a `uint`, `RenderPassInfo::ClearIntegerValue` clears it, and it can be neither blended nor
sampled. `RenderFormat::None` omits an attachment; pipelines with depth or stencil state require a
depth-stencil attachment.
`AttachmentFormats::Samples` can be 1 or 4. A framebuffer with 4 keeps four values per pixel. Only a
shader can read it, with `texelFetch` from a `sampler2DMS`, and has to combine them itself.
`DepthStencil` and `Depth` (no stencil) are 32-bit float wherever the GPU can store it. An OpenGL
window normally has 24-bit depth, so draw 3D with long view distances into a framebuffer.

Dynamic buffers (`Pillar/Renderer/Buffer.h`): buffers created with data are immutable. Data in
`VertexBuffer::Create(size)` and `UniformBuffer` buffers is per frame, because a backend may keep a
copy for each frame in flight. Inside a `Renderer` frame, `SetData(data, size, offset)` only appends:
a write that would overwrite a range already written that frame is rejected, so draws recorded earlier
keep their data. Use `FrameVertexStream::Upload()`, which returns the first vertex for `Draw`/`DrawIndexed`.
### Descriptor sets and pipeline layouts

`Pillar/Renderer/DescriptorSet.h` defines the resource layout for a pipeline. The index in
`PipelineSpecification::Layout.Sets` is the shader set number (0 through 3). A binding
number must be unique within its set. Use an empty layout for an unused set index.
Each binding declares its type, shader stages and array count. Use `ShaderStage::AllGraphics`
for both vertex and fragment access.

For a vertex shader declaring `PIL_UNIFORM_BUFFER(0, 0) Camera { mat4 u_ViewProjection; };`
and a fragment shader declaring `PIL_TEXTURE(1, 0) sampler2D u_Albedo;`, build two sets.

```cpp
using namespace Pillar;
DescriptorSetLayout scene{ { 0, DescriptorType::UniformBuffer, ShaderStage::Vertex } };
DescriptorSetLayout material{ { 0, DescriptorType::SampledTexture, ShaderStage::Fragment } };
spec.Layout.Sets = { scene, material };
auto pipeline = Pipeline::Create(spec); // spec also supplies the matching shader and vertex layout

auto camera = UniformBuffer::Create(sizeof(glm::mat4));
camera->SetData(&viewProjection, sizeof(viewProjection));
auto sceneSet = DescriptorSet::Create(scene, { DescriptorWrite::Uniform(0, camera) });
auto materialSet = DescriptorSet::Create(material, { DescriptorWrite::Sampled(0, albedo) });

// In a recording command list, inside the render pass
cmd->BindPipeline(*pipeline);
cmd->BindDescriptorSet(0, sceneSet);
cmd->BindDescriptorSet(1, materialSet);
// Bind geometry and draw.
```

- A descriptor set is an immutable snapshot. Creation requires exactly one write per
  element. Invalid writes return a null set. Reuse an unchanged set across compatible
  pipelines or create a replacement to change the resources.
- `DescriptorWrite::Uniform(binding, buffer, offset, size)` selects a range. Align offsets to
  `UniformBuffer::OffsetAlignment`. Size zero selects the remaining bytes. The range must
  cover the shader block, including its std140 padding.
- `DescriptorWrite::Sampled(binding, texture, element)` and
  `DescriptorWrite::ColorAttachment(binding, framebuffer, element)` populate the same
  sampled texture type. Array elements start at zero and share one binding. The renderer
  rejects sampling the current render target.
- `DescriptorWrite::DepthAttachment(binding, framebuffer, element)` reads a framebuffer's depth in a
  later pass, from `.r` of a `sampler2D` and without filtering. Binding fails if the last pass into
  that framebuffer set `DiscardDepth`, or if nothing was drawn since it was created or resized.
- `DescriptorWrite::ShadowMap(binding, framebuffer, element)` reads a depth through a
  `sampler2DShadow`, which compares it with a depth you give: 1 where nothing is in front, 0 in full
  shadow. Outside the map, nothing is in front.
- Each pipeline bind resets the sets and push constants. Bind all nonempty sets and write
  the declared push range before drawing. The range starts at zero, must cover the block,
  and accepts exactly its declared size up to 128 bytes.
- Creating a set with the same resources every frame is fine: Vulkan reuses the native set it built
  for them before.
- Bound sets keep resources alive through frame submission. A framebuffer descriptor
  follows its current color attachment on the next bind after a resize. Release persistent
  sets before renderer shutdown.

---

## Entity Component System (ECS)

### Scene

**Header:** `Pillar/ECS/Scene.h`

```cpp
Pillar::Scene scene("MyLevel");

// Create entity
Pillar::Entity player = scene.CreateEntity("Player");

// Find entities
Pillar::Entity e = scene.FindEntityByName("Player");
auto entities = scene.GetAllEntities();

// Destroy entity
scene.DestroyEntity(player);

// Runtime control
scene.OnRuntimeStart();
scene.OnUpdate(deltaTime);
scene.OnRender();
scene.OnRuntimeStop();

// Query entities with specific components
scene.ForEach<TransformComponent, SpriteComponent>([](auto entity, auto& transform, auto& sprite) {
    // Process entities with both Transform and Sprite
});

// Get EnTT view for advanced usage
auto view = scene.GetEntitiesWith<TransformComponent, VelocityComponent>();
```

### Entity

**Header:** `Pillar/ECS/Entity.h`

```cpp
Pillar::Entity entity = scene.CreateEntity("MyEntity");

// Add components
auto& transform = entity.AddComponent<Pillar::TransformComponent>();
auto& sprite = entity.AddComponent<Pillar::SpriteComponent>();

// Get components
auto& t = entity.GetComponent<Pillar::TransformComponent>();

// Check if has component
if (entity.HasComponent<Pillar::SpriteComponent>()) { ... }

// Safe get (returns nullptr if missing)
auto* rb = entity.TryGetComponent<Pillar::RigidbodyComponent>();

// Get or add
auto& vel = entity.GetOrAddComponent<Pillar::VelocityComponent>();

// Remove component
entity.RemoveComponent<Pillar::SpriteComponent>();

// Entity comparison
if (entity == otherEntity) { ... }
if (entity.IsValid()) { ... }
```

### Core Components

| Component | Header | Description |
|-----------|--------|-------------|
| `TransformComponent` | `ECS/Components/Core/TransformComponent.h` | Position, rotation, scale (3D) |
| `WorldTransformComponent` | `ECS/Components/Core/WorldTransformComponent.h` | Calculated world matrix, never saved |
| `TagComponent` | `ECS/Components/Core/TagComponent.h` | Entity name |
| `UUIDComponent` | `ECS/Components/Core/UUIDComponent.h` | Unique identifier |
| `HierarchyComponent` | `ECS/Components/Core/HierarchyComponent.h` | Which object this one hangs from |

#### TransformComponent

```cpp
auto& t = entity.GetComponent<Pillar::TransformComponent>();

// The data: 40 bytes, 3D for every object
t.Position;  // glm::vec3
t.Rotation;  // glm::quat, keep it at length 1
t.Scale;     // glm::vec3

// 2D helpers change X, Y and the turn around Z. Depth and tilt stay as they are.
t.SetPosition(5.0f, 3.0f);          // or a glm::vec2; pass a glm::vec3 to set the depth too
t.Translate(1.0f, 0.0f);
t.SetRotationZ(glm::radians(45.0f));
t.SetRotationZDegrees(45.0f);
t.RotateZ(0.1f);
t.SetScale(2.0f, 2.0f);
t.SetScale(1.5f);                   // All three axes

glm::vec2 position = t.GetPosition2D();
float angle = t.GetRotationZ();     // Radians, always between -pi and pi
glm::vec2 scale = t.GetScale2D();

// Builds the matrix on every call, so keep the result if you need it more than once
glm::mat4 matrix = t.GetTransform();

// Directions for an angle
glm::vec2 forward = Pillar::Transform2D::Forward(angle);
glm::vec2 right = Pillar::Transform2D::Right(angle);
```

2D cameras see depths (`Position.z`) from -200 to 200. A sprite's depth does not decide what it covers: `SpriteComponent::ZIndex` does.

#### WorldTransformComponent

`WorldTransformSystem` works out every object's world matrix in one pass, parents before their children, and stores the top three rows (48 bytes), the layout the GPU will read. Run it once per frame, after movement and before drawing:

```cpp
Pillar::WorldTransformSystem::Update(scene);
glm::mat4 world = entity.GetComponent<Pillar::WorldTransformComponent>().GetMatrix();
```

It is meant for drawing many objects at once. Nothing in the engine reads it yet; mesh drawing will. The systems below ask the scene for exact values instead, so a game has no extra call to remember.

#### Parents and children

A child moves, turns and scales with its parent. Its `TransformComponent` is relative to that parent.

```cpp
sword.SetParent(player);              // Stays where it is in the world
sword.SetParent(player, false);       // Its transform is now read as relative to the player
sword.SetParent({});                  // Detach

Pillar::Entity owner = sword.GetParent();
for (Pillar::Entity child : player.GetChildren()) { /* ... */ }

// Where something is in the world, exact at any moment
glm::vec3 tip     = scene.GetWorldPosition(sword);
float angle       = scene.GetWorldRotationZ(sword);
glm::mat4 world   = scene.ComputeWorldTransform(sword);
scene.SetWorldPosition(sword, {4.0f, 2.0f});
```

- Destroying a parent with `Scene::DestroyEntity` destroys its children. `DuplicateEntity` copies them.
- `SetParent` returns `false` and changes nothing if the object would end up inside itself.
- Sprites, lights, shadows, sound, particles, physics and pickups all use world positions. `VelocityComponent` is in world units too.
- A turned child of an unevenly stretched parent gets slanted. Sprites and shadows show that; physics shapes don't, and ignore scale altogether.
- Don't destroy a parent while looping over its children with a registry view. Collect the entities first.
- `HierarchyComponent` holds the parent's ID, which is what gets saved. The scene turns it into a direct link the first time it is needed, so change parents with `SetParent` and not by writing the ID.

### Rendering Components

| Component | Description |
|-----------|-------------|
| `SpriteComponent` | 2D sprite with texture, color, UVs |
| `AnimationComponent` | Animation playback control |
| `MeshRendererComponent` | 3D mesh with one material per part |
| `CameraComponent` | In-game camera, orthographic (2D) or perspective (3D) |
| `DirectionalLightComponent` | The sun: light from one direction with shadows, plus light from the sky |
| `LampComponent` | A lamp or spotlight that lights meshes around it |
| `Light2DComponent` | 2D light source |
| `ShadowCaster2DComponent` | Shadow casting geometry |

#### SpriteComponent

```cpp
auto& sprite = entity.AddComponent<Pillar::SpriteComponent>();
sprite.Texture = Pillar::Texture2D::Create("player.png");
sprite.Color = {1, 1, 1, 1};  // Tint
sprite.Size = {1, 1};
sprite.ZIndex = 0.0f;
sprite.FlipX = false;
sprite.FlipY = false;
sprite.Layer = "Player";
sprite.OrderInLayer = 0;

// For sprite sheets
sprite.SetUVFromGrid(column, row, cellW, cellH, sheetW, sheetH);
```

#### MeshRendererComponent

```cpp
Pillar::Entity crate = scene.CreateEntity("Crate");
crate.AddComponent<Pillar::MeshRendererComponent>(Pillar::BuiltinAssets::Cube, brickID);
crate.GetComponent<Pillar::TransformComponent>().Position = { 0.0f, 0.5f, -3.0f };
```

`BuiltinAssets` has `Cube`, `Sphere`, `Plane`, `Capsule`, `Cylinder` and `DefaultMaterial`. `MaterialIDs` holds one material for each part of the mesh; a mesh with more parts uses the last one for the rest.

#### Cameras, the sun and lamps

They all look along the object's local -Z, so turn the object to aim them. +Y is up and distances are metres.

```cpp
Pillar::Entity camera = scene.CreateEntity("Camera");
camera.GetComponent<Pillar::TransformComponent>().Position = { 0.0f, 2.0f, 6.0f };
auto& lens = camera.AddComponent<Pillar::CameraComponent>();
lens.Projection = Pillar::CameraProjection::Perspective;
lens.FieldOfView = glm::radians(60.0f);   // From the bottom to the top of the picture

Pillar::Entity sun = scene.CreateEntity("Sun");
sun.GetComponent<Pillar::TransformComponent>().Rotation = glm::quat(glm::vec3(glm::radians(-50.0f), 0.5f, 0.0f));
sun.AddComponent<Pillar::DirectionalLightComponent>().Intensity = 1.2f;

Pillar::Entity torch = scene.CreateEntity("Torch");
torch.GetComponent<Pillar::TransformComponent>().Position = { 0.0f, 2.0f, 0.0f };
auto& lamp = torch.AddComponent<Pillar::LampComponent>();
lamp.Shape = Pillar::LampShape::Spot;     // Point shines all around
lamp.Intensity = 8.0f;                    // 1 is as bright at a distance of 1 as a sun of strength 1
lamp.Range = 15.0f;                       // Nothing farther away is lit
```

- New cameras are orthographic. A scene without a sun gets light from above, with shadows.
- The strongest `DirectionalLightComponent` is the sun. Others add light without shadows.
- `ShadowDistance` (60) is how far from the camera there are shadows. Shorter makes near ones sharper.
- `MeshRendererComponent::CastsShadows = false` leaves an object out of the shadows. See-through materials cast none, and neither do lamps.
- Each part of the picture only pays for the lamps that reach it. 128 can light one picture; if there are more, the farthest go out.

#### AnimationComponent

```cpp
auto& anim = entity.AddComponent<Pillar::AnimationComponent>();
anim.Play("walk");
anim.Pause();
anim.Resume();
anim.Stop();
anim.PlaybackSpeed = 1.5f;

// Callbacks
anim.OnAnimationComplete = [](entt::entity e) { /* ... */ };
anim.OnAnimationEvent = [](const std::string& event, entt::entity e) { /* ... */ };
```

### Physics Components

| Component | Description |
|-----------|-------------|
| `RigidbodyComponent` | Physics body (Box2D integration) |
| `ColliderComponent` | Collision shape definition |
| `Rigidbody3DComponent` | Makes a 3D object fall and get pushed |
| `Collider3DComponent` | The solid shape of a 3D object. On its own it is scenery |
| `VelocityComponent` | Simple velocity for lightweight entities |

#### RigidbodyComponent

```cpp
auto& rb = entity.AddComponent<Pillar::RigidbodyComponent>();
rb.BodyType = b2_dynamicBody;  // or b2_kinematicBody, b2_staticBody
rb.FixedRotation = true;
rb.GravityScale = 1.0f;
rb.LinearDamping = 0.5f;
rb.IsBullet = true;  // CCD for fast objects
```

#### ColliderComponent

```cpp
// Circle collider
auto& col = entity.AddComponent<Pillar::ColliderComponent>(
    Pillar::ColliderComponent::Circle(0.5f)
);

// Box collider
auto& col = entity.AddComponent<Pillar::ColliderComponent>(
    Pillar::ColliderComponent::Box({0.5f, 0.5f})
);

// Properties
col.Density = 1.0f;
col.Friction = 0.3f;
col.Restitution = 0.2f;  // Bounciness
col.IsSensor = false;    // Trigger-only?
```

#### Rigidbody3DComponent

Settings only. `Physics3DSystem` has the functions that move and push the object.

| Field | Default | Meaning |
|---|---|---|
| `Type` | `BodyType3D::Dynamic` | `Static` never moves, `Kinematic` moves as the game says, `Dynamic` falls |
| `Mass` | 0 | Kilograms. 0 works it out from the collider's size and density |
| `GravityScale` | 1 | 0 floats, below 0 it falls upwards |
| `LinearDamping`, `AngularDamping` | 0.05 | How fast it stops moving and turning by itself |
| `LockPosition`, `LockRotation` | false | For the X, Y and Z axis of the world |
| `IsBullet` | false | For small, fast things that would otherwise jump through walls |
| `IsEnabled` | true | Off: it stays where it is, and nothing touches it |

#### Collider3DComponent

`Box(halfExtents)`, `Sphere(radius)`, `Capsule(radius, height)` and `Cylinder(radius, height)` make one.
The height is from end to end. `Around(type, min, max)` fits one around a box, such as `mesh->GetBox()`.
All sizes grow with the object's scale and that of its parents.

| Field | Default | Meaning |
|---|---|---|
| `Offset` | 0 | Moves the shape away from the middle of the object |
| `Friction` | 0.5 | 0 slides like ice, 1 grips like rubber |
| `Restitution` | 0 | 0 doesn't bounce, 1 bounces back as high as it fell from |
| `RollingResistance` | 0.02 | How soon a ball comes to rest: 0 never, 0.02 on a hard floor, 0.1 on grass. The higher one of the two that touch counts |
| `Density` | 1000 | Kilograms per cubic metre |
| `CategoryBits`, `MaskBits` | 1, all | Two objects touch if each one's category is in the other one's mask. The highest bit is not used |
| `IsSensor` | false | Lets everything through |

A collider below an object with a `Rigidbody3DComponent` does nothing yet, and says so in the log.

### Gameplay Components

| Component | Description |
|-----------|-------------|
| `ParticleEmitterComponent` | Particle system emitter |
| `BulletComponent` | Projectile data |
| `XPGemComponent` | Collectible item |

#### ParticleEmitterComponent

```cpp
auto& emitter = entity.AddComponent<Pillar::ParticleEmitterComponent>();
emitter.EmissionRate = 50.0f;  // particles/sec
emitter.Shape = Pillar::EmissionShape::Circle;
emitter.ShapeSize = {1.0f, 1.0f};
emitter.Speed = 5.0f;
emitter.Lifetime = 2.0f;
emitter.StartColor = {1, 0.5f, 0, 1};  // Orange
emitter.Gravity = {0, -2};
emitter.FadeOut = true;
```

### Audio Components

| Component | Description |
|-----------|-------------|
| `AudioSourceComponent` | Sound emitter on entity |
| `AudioListenerComponent` | 3D audio listener (usually on camera) |

```cpp
auto& audio = entity.AddComponent<Pillar::AudioSourceComponent>("explosion.wav");
audio.Volume = 0.8f;
audio.Pitch = 1.0f;
audio.Loop = false;
audio.Is3D = true;
audio.MinDistance = 5.0f;
audio.MaxDistance = 50.0f;
audio.PlayOnAwake = true;
```

### Systems

Systems process entities with specific components. Use the built-in systems or create custom ones.

| System | Description |
|--------|-------------|
| `PhysicsSystem` | Box2D physics simulation |
| `Physics3DSystem` | 3D physics, by Jolt |
| `AnimationSystem` | Animation playback |
| `SpriteRenderSystem` | Sprite batch rendering |
| `ParticleEmitterSystem` | Particle emission |
| `ParticleSystem` | Particle simulation |
| `AudioSystem` | Audio source position updates |
| `Lighting2DSystem` | Light/shadow collection |

```cpp
// Create and attach physics system
Pillar::PhysicsSystem physics({0, -9.81f});
physics.OnAttach(&scene);

// In game loop
physics.OnUpdate(deltaTime);
```

#### Physics3DSystem

**Header:** `Pillar/ECS/Systems/Physics3DSystem.h`

`Physics3DSystem(gravity = { 0, -9.81, 0 }, maxBodies = 65536)`. It takes 60 steps a second whatever
the frame rate, and puts what is drawn between the last two, so that movement is smooth on any screen.
After a hiccup it catches up on at most a tenth of a second. Each update looks for changes in the
scene, so components and transforms can be added, changed and removed at any time.

| Function | What it does |
|---|---|
| `SetLinearVelocity`, `GetLinearVelocity` | Metres per second |
| `SetAngularVelocity`, `GetAngularVelocity` | Radians per second, around the axis it points along |
| `AddForce`, `AddTorque` | A steady push. Call it in every frame |
| `AddImpulse` | A single kick |
| `GetMass`, `IsAwake`, `WakeUp` | About one object |
| `SetGravity`, `GetGravity` | For everything |
| `GetStats` | How many objects there are, how many are awake, and how long the last update took |

What lies still for half a second falls asleep and costs nothing until something touches it.
`scene.GetPhysics3DSystem()` gives the system that the scene is attached to.

No header that a game includes mentions Jolt. How to change Jolt itself is in `patches/jolt/README.md`.

### SceneRenderer

**Header:** `Pillar/ECS/SceneRenderer.h`

Draws the meshes and sprites of a scene together. The editor uses it too, so both show the same picture.

```cpp
void OnUpdate(float deltaTime) override
{
    auto& window = Pillar::Application::Get().GetWindow();
    const float aspect = float(window.GetWidth()) / window.GetHeight();
    if (const auto view = Pillar::SceneRenderer::FindCamera(*m_Scene, aspect))
        Pillar::SceneRenderer::Render(*m_Scene, *view);
}
```

- Meshes come first, then sprites. A sprite is hidden behind solid meshes but covers see-through ones.
- An orthographic camera shows sprites in the order of `ZIndex`. A perspective camera shows them from far to near.
- The 2D lights only light sprites, and only when they are drawn through `Lighting2D`.
- `Render(scene, background)` does all of the code above in one call: it finds the camera, fills the background and draws. It returns false if the scene has no camera.
- `PrepareMeshes` and `DrawSprites` are the steps of `Render`, for drawing something else in between.

### Object Pooling

**Header:** `Pillar/ECS/ObjectPool.h`

```cpp
Pillar::ObjectPool bulletPool;
bulletPool.Init(&scene, 100);  // Pre-allocate 100

// Get entity from pool
Pillar::Entity bullet = bulletPool.Acquire();

// When done, return to pool
bulletPool.Release(bullet);

// Stats
size_t available = bulletPool.GetAvailableCount();
size_t active = bulletPool.GetActiveCount();
```

---

## Audio System

### AudioEngine (Static API)

**Header:** `Pillar/Audio/AudioEngine.h`

```cpp
// Lifecycle (called automatically by Application)
Pillar::AudioEngine::Init();
Pillar::AudioEngine::Shutdown();

// Master volume
Pillar::AudioEngine::SetMasterVolume(0.8f);

// One-shot playback (fire and forget)
Pillar::AudioEngine::PlayOneShot("explosion.wav", 1.0f);

// With 3D position
Pillar::AudioEngine::PlayOneShot("explosion.wav", 1.0f, 1.0f, glm::vec3(5, 0, 0));

// 3D Listener (usually follows camera)
Pillar::AudioEngine::SetListenerPosition({cameraX, cameraY, 0});
Pillar::AudioEngine::SetListenerOrientation({0, 0, -1}, {0, 1, 0});

// Global control
Pillar::AudioEngine::StopAllSounds();
Pillar::AudioEngine::PauseAllSounds();
Pillar::AudioEngine::ResumeAllSounds();
```

### AudioBuffer & AudioSource (Manual Control)

```cpp
// Load audio data
auto buffer = Pillar::AudioEngine::CreateBuffer("music.wav");

// Create source
auto source = Pillar::AudioEngine::CreateSource();
source->SetBuffer(buffer);
source->SetLooping(true);
source->SetVolume(0.7f);
source->Play();

// Playback control
source->Pause();
source->Resume();
source->Stop();

// 3D positioning
source->SetPosition({x, y, z});
source->SetMinDistance(5.0f);
source->SetMaxDistance(50.0f);

// State queries
bool isPlaying = source->IsPlaying();
```

### AudioClip (Simple Wrapper)

**Header:** `Pillar/Audio/AudioClip.h`

```cpp
auto clip = Pillar::AudioClip::Create("jump.wav");
clip->SetVolume(0.5f);
clip->Play();
```

---

## Input System

**Header:** `Pillar/Input.h`, `Pillar/KeyCodes.h`

### Keyboard

```cpp
// Held this frame
if (Pillar::Input::IsKeyDown(PIL_KEY_W)) { /* move forward */ }

// Just pressed this frame (rising edge)
if (Pillar::Input::IsKeyJustPressed(PIL_KEY_SPACE)) { /* jump */ }

// Just released this frame
if (Pillar::Input::IsKeyJustReleased(PIL_KEY_E)) { /* end interaction */ }
```

### Mouse

```cpp
// Button state
if (Pillar::Input::IsMouseButtonDown(PIL_MOUSE_BUTTON_LEFT)) { /* fire */ }
if (Pillar::Input::IsMouseButtonJustPressed(PIL_MOUSE_BUTTON_RIGHT)) { /* aim */ }

// Position
auto [x, y] = Pillar::Input::GetMousePosition();
auto [dx, dy] = Pillar::Input::GetMouseDelta();
auto [scrollX, scrollY] = Pillar::Input::GetScrollDelta();

// Cursor control
Pillar::Input::SetCursorMode(Pillar::CursorMode::Locked);
Pillar::Input::SetMousePosition(400, 300);
```

### Action Bindings

```cpp
// Bind multiple keys/buttons to an action
Pillar::Input::BindAction("Jump", {PIL_KEY_SPACE, PIL_KEY_W}, {});
Pillar::Input::BindAction("Fire", {}, {PIL_MOUSE_BUTTON_LEFT});

// Check action state
if (Pillar::Input::IsActionPressed("Jump")) { /* jump */ }
if (Pillar::Input::IsActionReleased("Fire")) { /* stop firing */ }
```

### Common Key Codes

```cpp
// Letters: PIL_KEY_A through PIL_KEY_Z
// Numbers: PIL_KEY_0 through PIL_KEY_9
// Function: PIL_KEY_F1 through PIL_KEY_F12
// Arrows: PIL_KEY_LEFT, PIL_KEY_RIGHT, PIL_KEY_UP, PIL_KEY_DOWN
// Modifiers: PIL_KEY_LEFT_SHIFT, PIL_KEY_LEFT_CONTROL, PIL_KEY_LEFT_ALT
// Special: PIL_KEY_SPACE, PIL_KEY_ENTER, PIL_KEY_ESCAPE, PIL_KEY_TAB
// Mouse: PIL_MOUSE_BUTTON_LEFT, PIL_MOUSE_BUTTON_RIGHT, PIL_MOUSE_BUTTON_MIDDLE
```

---

## Scene Management

### SceneManager

**Header:** `Pillar/ECS/SceneManager.h`

```cpp
auto& sm = Pillar::SceneManager::Get();

// Create scenes
auto menuScene = sm.CreateScene("MainMenu");
auto gameScene = sm.CreateScene("Level1");

// Switch scenes
sm.SetActiveScene("Level1");

// Request scene change (safe, happens at end of frame)
sm.RequestSceneChange("GameOver");

// Load from file
sm.LoadScene("assets/scenes/level1.scene", "Level1");

// Save current scene
sm.SaveScene("assets/scenes/level1.scene");

// Callbacks
sm.SetOnSceneChangeCallback([](const std::string& from, const std::string& to) {
    PIL_INFO("Scene changed: {} -> {}", from, to);
});
```

### SceneSerializer

**Header:** `Pillar/ECS/SceneSerializer.h`

```cpp
Pillar::SceneSerializer serializer(&scene);

// Save to JSON (human-readable)
serializer.Serialize("level.scene");

// Load from JSON
serializer.Deserialize("level.scene");

// Binary (faster, for runtime)
serializer.SerializeBinary("level.bin");
serializer.DeserializeBinary("level.bin");

// String (for clipboard, network)
std::string data = serializer.SerializeToString();
serializer.DeserializeFromString(data);
```

Files are saved as version `2.0.0`, with 3D transforms: position and scale as `[x, y, z]`, rotation as a quaternion `[x, y, z, w]`. Version 1.x scenes and prefabs still load: depth becomes 0, Z scale becomes 1 and the old angle becomes a turn around Z. In those files a parent moved nothing, so transforms of children are converted to relative ones and nothing moves on screen. Older versions of the engine can't read 2.0.0 files.

---

## Assets

Every asset has a permanent 64-bit ID. It is stored in a `.meta` file beside the asset (`player.png.meta`), so the asset can be renamed or moved without breaking what refers to it. **Commit `.meta` files.** If you move a file outside the engine, move its `.meta` too.

Scenes, prefabs and animation files save these IDs. Files from before that, which store paths, still load: each path is looked up once and saved as an ID the next time.

### AssetRegistry

**Header:** `Pillar/Assets/AssetRegistry.h`

```cpp
auto& assets = Pillar::AssetRegistry::Get();

// Read the asset folder. Writes nothing.
assets.Open(Pillar::AssetManager::GetAssetsDirectory());

// Editor only: write .meta files for new assets, and give copies an ID of their own.
assets.AssignMissingIDs();

// ID to path and back
Pillar::AssetID hero = assets.FindByPath("textures/hero.png");
std::string path = assets.GetPath(hero);  // "textures/hero.png"

// Paths from old scenes: absolute, relative to assets/, or a bare name
Pillar::AssetID old = assets.FindByStoredPath("hero.png");

// Move or rename a file or folder with its .meta files. All of it or nothing.
if (assets.Move("textures/hero.png", "characters/knight.png"))
    ;  // hero still names the same asset

// Load by ID. Each asset is loaded once and shared.
auto texture = assets.GetTexture(hero);
auto sound = assets.GetAudio(soundID);
auto clip = assets.GetAnimation(clipID);

// After changing scenes
assets.ReleaseUnused();
```

#### Loading ahead

Reading and unpacking a large picture takes longer than a frame lasts, so its first use can make the game stutter. `Preload` does that work on other threads:

```cpp
assets.Preload({ bossPicture, castleMesh, bossMaterial });
assets.Preload(assets.List(Pillar::AssetType::Texture));  // Everything, behind the menu

if (assets.GetPreloadCount() == 0)
    StartLevel();  // For a loading screen
```

- `Application` hands the finished ones to the GPU, about 8 MB per frame. Without `Application`, call `FinishPreloads()` every frame.
- Using something that isn't ready yet is safe: the call waits for it.
- Works for textures and meshes. Materials and animations are small and load at once, and their textures follow in the background. Sounds are not included.
- Opening a scene or a prefab does this by itself for everything in the file.

| Situation | What happens |
|---|---|
| ID is none (`AssetID()`) | Null, nothing logged |
| Texture is missing or broken | Pink checkerboard, logged once with its ID |
| Sound or animation is missing or broken | Null, logged once with its ID |
| Two files have the same ID | The file that already had it keeps it, otherwise the one with the shortest path, then the first by name. The other has no ID until `AssignMissingIDs()` |
| `.meta` file is damaged | Logged and left alone. The asset has no ID until you restore or delete the file |
| `.meta` file has no asset beside it | Logged and kept, in case the file comes back |
| Files changed outside the engine | Call `Scan()`. It also retries assets that failed to load |

Textures follow the settings in their `.meta`. Those with `smooth` or `compress` are converted on first use and kept in `.pillar-cache`, see [Cooked files](#cooked-files). After editing a `.meta` file, or replacing an asset while the program runs, call `Reload(id)`.

### AssetID

**Header:** `Pillar/Assets/AssetID.h`

Its own type, so an entity UUID can't be passed by mistake. In JSON it is a string of 16 hex digits, because many JSON readers round large numbers.

```cpp
json["texture"] = id;                                   // "0123456789abcdef"
auto id = json["texture"].get<Pillar::AssetID>();       // None, and a log line, if it isn't an ID
```

### .meta files

**Header:** `Pillar/Assets/AssetMeta.h`

```json
{
  "formatVersion": 1,
  "id": "0123456789abcdef",
  "type": "texture",
  "texture": {
    "usage": "color",
    "filter": "pixelArt",
    "compress": false
  }
}
```

| Setting | Values | Default |
|---|---|---|
| `usage` | `color`, `data` (numbers, such as roughness), `normal` (normal maps) | `color` |
| `filter` | `pixelArt` (hard pixels), `smooth` (blended, with mipmaps and 8x anisotropic filtering; not for sprite sheets) | `pixelArt` |
| `compress` | `true`, `false` | `false` |

```cpp
if (auto meta = Pillar::LoadAssetMeta(file))  // Path of the asset, not of its .meta
{
    meta->Texture.Style = Pillar::TextureStyle::Smooth;
    Pillar::SaveAssetMeta(file, *meta);       // Keeps fields it doesn't know
}
```

### Importing models

**Headers:** `Pillar/Assets/ModelImporter.h`, `Pillar/Assets/ModelAssets.h`

A glTF 2.0 model (`.glb` or `.gltf`, which Blender exports) becomes ordinary assets in a folder of your choice: a `.mesh` file per mesh, the image files as they were, a `.material.json` per material, and a `.prefab.json` with one object per part of the model. The editor does this with **File > Import 3D Model**.

```cpp
std::string error;
const auto model = Pillar::ImportModel("C:/downloads/ship.glb", error);
if (!model)
    PIL_ERROR("Can't import the ship: {}", error);
else
{
    const Pillar::WrittenModel ship = Pillar::WriteModel(*model, assets.GetRoot() / "models/ship");
    Pillar::Entity entity = Pillar::PrefabSerializer(&scene).DeserializeFromFile(ship.PrefabFile.u8string());
    // For the user: model->Warnings, ship.Warnings
}
```

| When the model is imported again | Result |
|---|---|
| A mesh or image changed in the model | Its file is replaced. ID and import settings stay |
| You renamed the file within the folder | It keeps your name |
| You changed the file's content | Your version stays, with a warning. Delete it to get the model's version |
| Another file already has the name | It is never touched. The import takes the next free name, such as `Hull 2.mesh` |

Parts that are gone from the model keep their files, because a scene may still use them.

Skeletons, animations, shape keys, vertex colours, cameras, lights and ambient occlusion textures are left out, with a warning for each. Files that need Draco or meshopt compression are refused: export them without it. A model can only load files from its own folder.

### Mesh files

**Headers:** `Pillar/Assets/MeshOptimizer.h`, `Pillar/Assets/MeshFile.h`

```cpp
// Fewer vertices, a better order for the GPU, and simpler levels for far away
const Pillar::MeshData mesh = Pillar::OptimizeMesh(vertices, indices);
Pillar::SaveMesh(path, mesh);

const Pillar::MeshData loaded = Pillar::LoadMesh(path);  // Logged and not IsValid() if damaged
```

### Cooked files

**Header:** `Pillar/Assets/CookedCache.h`

A cooked file is an asset converted once into the form the engine loads. They go in `.pillar-cache` beside the asset folder. It can be deleted at any time and should not be committed. The editor removes copies of deleted assets when it starts.

**Ship `.pillar-cache` with a finished game**, beside its `assets` folder. Without it the game still works, but converts its textures at the first start, which takes seconds for large ones.

Textures are cooked by `Pillar/Assets/TextureCooker.h`: it makes the smaller copies of `smooth` textures and compresses those with `compress` on, as BC7 (colours), BC5 (normal maps) or the smallest of BC4, BC5 and BC7 that holds the channels in use (data).

```cpp
const auto folder = assets.GetCookedFolder();
const auto key = Pillar::MakeCookedKey(*meta, sourceBytes, Pillar::TextureCookerVersion);
const auto cooked = Pillar::GetOrCook(folder, key, [&] { return Pillar::CookTexture(sourceBytes, *meta); });
const std::optional<Pillar::TextureImage> image = Pillar::ReadCookedTexture(cooked);  // Ready for the GPU

// Delete cooked files of assets that no longer exist
Pillar::PruneCooked(folder, [&](const Pillar::CookedKey& k) { return !assets.GetPath(k.Asset).empty(); });
```

---

## Utility Classes

### AssetManager

**Header:** `Pillar/Utils/AssetManager.h`

```cpp
// Get resolved path (searches multiple locations)
std::string path = Pillar::AssetManager::GetAssetPath("config.json");

// Specialized resolvers
std::string tex = Pillar::AssetManager::GetTexturePath("player.png");
std::string audio = Pillar::AssetManager::GetAudioPath("music.wav");
std::string sfx = Pillar::AssetManager::GetSFXPath("shoot.wav");
std::string music = Pillar::AssetManager::GetMusicPath("theme.wav");

// Manual override
Pillar::AssetManager::SetAssetsDirectory("C:/MyGame/assets");
```

### Random

**Header:** `Pillar/Utils/Random.h`

```cpp
using namespace Pillar::Random;

// Seed for deterministic runs
Seed(12345);

// Random values
float f = Float01();           // [0, 1]
float f2 = Float(-5, 5);       // [-5, 5]
float angle = AngleRadians();  // [0, 2π)
glm::vec2 dir = Direction2D(); // Unit vector
```

### Math2D

**Header:** `Pillar/Utils/Math2D.h`

Common 2D math utilities (distance, angle, lerp, etc.).

---

## Quick Reference Tables

### All Components

| Category | Component | Key Fields |
|----------|-----------|------------|
| **Core** | `TransformComponent` | Position, Rotation, Scale |
| | `TagComponent` | Name |
| | `UUIDComponent` | UUID |
| | `HierarchyComponent` | ParentUUID (use `Entity::SetParent`) |
| **Rendering** | `SpriteComponent` | Texture, Color, Size, ZIndex, Layer |
| | `AnimationComponent` | CurrentClipName, PlaybackSpeed, Playing |
| | `CameraComponent` | OrthographicSize, Primary |
| | `Light2DComponent` | Color, Intensity, Radius, CastShadows |
| | `ShadowCaster2DComponent` | Points, Closed |
| **Physics** | `RigidbodyComponent` | BodyType, FixedRotation, GravityScale |
| | `ColliderComponent` | Type, Radius/HalfExtents, Density, IsSensor |
| | `VelocityComponent` | Velocity, AngularVelocity |
| **Gameplay** | `ParticleEmitterComponent` | EmissionRate, Shape, Speed, Lifetime |
| | `BulletComponent` | Damage, Speed, Lifetime |
| | `XPGemComponent` | Value |
| **Audio** | `AudioSourceComponent` | AudioFile, Volume, Loop, Is3D |
| | `AudioListenerComponent` | (marker component) |

### All Systems

| System | Processes | Description |
|--------|-----------|-------------|
| `PhysicsSystem` | Rigidbody, Collider | Box2D physics simulation |
| `PhysicsSyncSystem` | Rigidbody, Transform | Sync Box2D ↔ ECS |
| `VelocityIntegrationSystem` | Velocity, Transform | Simple physics (no Box2D) |
| `WorldTransformSystem` | Transform, Hierarchy | Work out all world matrices, parents first |
| `AnimationSystem` | Animation, Sprite | Animation playback |
| `SpriteRenderSystem` | Transform, Sprite | Batched sprite rendering |
| `ParticleEmitterSystem` | ParticleEmitter | Particle spawning |
| `ParticleSystem` | Particle | Particle simulation |
| `AudioSystem` | AudioSource, Transform | 3D audio positioning |
| `Lighting2DSystem` | Light2D, ShadowCaster2D | Collect lights/shadows |

### Keyboard Quick Reference

| Action | Keys |
|--------|------|
| Movement | `PIL_KEY_W`, `PIL_KEY_A`, `PIL_KEY_S`, `PIL_KEY_D` |
| Jump | `PIL_KEY_SPACE` |
| Interact | `PIL_KEY_E` |
| Escape | `PIL_KEY_ESCAPE` |
| Shift | `PIL_KEY_LEFT_SHIFT` |
| Control | `PIL_KEY_LEFT_CONTROL` |

---

## Version

This document reflects Pillar Engine as of January 2026.

For build instructions and project setup, see [USERS_GUIDE.md](USERS_GUIDE.md).
