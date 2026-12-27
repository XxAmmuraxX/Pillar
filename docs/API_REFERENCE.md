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
stack.Process(sceneFramebuffer, picture); // Or into another framebuffer, such as for a film
```

| Effect | What it does |
|---|---|
| `GrayscaleEffect` | Takes the colours away. |
| `VignetteEffect` | Darkens the corners. |
| `ChromaticAberrationEffect` | Coloured fringes towards the edges. |
| `InkLinesEffect` | Draws dark lines around things and in deep folds, a little uneven, as if with a pen: `SetView`, `SetThickness`, `SetHalfDistance`, `SetFolds`, `SetUnevenness`, `SetColor`. |
| `StippleEffect` | A print in evenly spread, worm-like dots and a few inks: `SetLook`. |
| `GrainGradientEffect` | A grainy print in seven inks, from dark to bright: `SetPalette`, `SetGrain`, `SetGrainSize`, `SetExposure`. |
| `ThresholdEffect` | Three colours only: `SetPalette`, and `SetThresholds(low, high)` for where the middle one starts and ends. |

All have `SetEnabled` and `SetIntensity`. With every effect off, the picture reaches the screen as it
is. The stack follows the size of the picture, so only the framebuffer has to be resized.
The sandbox shows them on a real scene: set `PILLAR_DEMO=matriarch`. **F** switches on a torch there.

To make a scene look like an ink drawing in a print, use these two in this order:

```cpp
auto lines = std::make_shared<Pillar::InkLinesEffect>();
auto dots = std::make_shared<Pillar::StippleEffect>(); // Starts with StippleLook::Sundown()
stack.AddEffect(lines);
stack.AddEffect(dots);

// For every picture: the camera it was drawn with
lines->SetView(view);
stack.Process(sceneFramebuffer);

// Another look
Pillar::StippleLook look = Pillar::StippleLook::Sundown();
look.Exposure = 0.8f; // Darker
look.DotSize = 1.5f;  // Coarser
dots->SetLook(look);
```

| `InkLinesEffect` | Default | Meaning |
|---|---|---|
| `SetView(view)` | | What the picture was drawn with. Needed for every picture. |
| `SetThickness` | 3.2 | Of lines right in front of the camera, in pixels of a picture that is 1080 high. Up to 10. |
| `SetHalfDistance` | 80 | How many metres away lines are half as thick. |
| `SetFolds` | 0.6 | 0 only goes around things. The closer to 1, the shallower the folds that get a line. |
| `SetUnevenness` | 0.35 | 0 is as even as a machine draws, 1 very uneven. |
| `SetColor` | almost black | |

The lines come from the depth of the picture, so the framebuffer needs a depth image, as it has by
default. Flat ground never gets lines, however flat the angle. See-through parts have none either,
unless their material has `SolidDepth`.

| `StippleLook` | `Sundown()` | Meaning |
|---|---|---|
| `Inks[7]` | | From dark to bright: `Brightness`, and the ink for `Cool`, `Neutral` and `Warm` colours that are this bright. |
| `Exposure` | 1 | Makes the picture brighter or darker before it is printed. |
| `Contrast` | 0.7 | More makes what is dark darker. |
| `Dots` | 1 | How much the dots differ from what is around them. |
| `DotSize` | 1 | 1 makes them about 3 pixels wide in a picture that is 1080 high. |
| `Cool`, `Warm` | -0.6, 0.5 | Which colours get the cool and the warm inks: (red - blue) / strongest channel. |

`Sundown()` needs light with both kinds of colour: a low orange sun from one side, blue light from
behind on the other side, and violet ambient light. `MatriarchStreet::SetSundownLight` in the sandbox
has numbers that work.

The stack takes a shared framebuffer and binds the fullscreen quad buffers. Custom effects
implement `Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input)`.
Bind the effect pipeline, call `cmd.BindDescriptorSet(0, input)`, set any push constants
and call `DrawFullscreen(cmd)`. The input is a fragment texture at set 0, binding 0. If `UsesDepth()`
returns true, the depth of the picture is at binding 1, also when other effects came before. The
effect is left out if the picture has no depth.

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

A mesh that bends has a skin: up to 256 bones by name, and for each vertex the four bones it follows most.
That takes 8 bytes more per vertex, in slot 3. `MeshData::SetSkin` adds one, and `BoneWeights::Pick` finds
the four. Import does all of this. `Mesh::GetSkin()` is null for a mesh that is stiff.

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
| `DetailNormalTexture`, `DetailScale`, `DetailStrength` | A second normal map that repeats `DetailScale` times on top: pores, cloth, stone. Keeps large things sharp from close up |
| `MetallicRoughnessTexture` | Green multiplies `Roughness`, blue multiplies `Metallic`, as in glTF. With `Translucency`, blue is how thin a place is instead |
| `OcclusionStrength` | How much the red of that texture darkens creases. 0 ignores it |
| `Translucency`, `TranslucencyColor`, `TranslucencyDepth`, `Thinness` | Light gets into the surface, as with skin, wax and leaves. See below |
| `Emissive`, `EmissiveStrength`, `EmissiveTexture` | Light the surface gives off by itself. It only lights other things if light [bounces](#light-that-bounces) |
| `GivesLight` | Whether it does so then. Switch it off where a lamp stands for the glow already, or the light counts twice |
| `AlphaCutoff` | `Cutout` pixels with less alpha than this are missing |
| `GetsWet` | How much rain gets to it (see [wet ground](#wet-ground)). 0 keeps it dry, such as what is indoors |
| `Glassy` | For `SeeThrough`. 0 fades everything with alpha. 1 keeps highlights strong and hides more at the edges, like glass and wet skin |
| `SolidDepth` | For `SeeThrough`. Counts as solid for ink lines and for sprites drawn later: the outline goes around it, and what is inside gets no lines |
| `TexCoordScale`, `TexCoordOffset` | Repeats and shifts all textures of the material |

**Skin.** With `Translucency`, light spreads inside the surface. The edge between light and shadow gets soft, and light from behind shines through thin parts. On its way it fades, and what is left takes on `TranslucencyColor`. After `TranslucencyDepth` metres about a third is left: 0.02 suits people, and a giant of 17 metres needs about 0.4.

How thin a place is comes from two sources. The shadow maps of the sun and of spots with `CastsShadows` measure it, so fingers glow without any extra work. Lamps without shadows have no such map. For them, the blue of `MetallicRoughnessTexture` says it: **0 is thick, 1 is as thin as a membrane.** What light gets into is never metal, so blue is free for that. `Thinness` does the same for the whole thing, such as 1 for a leaf.

| Texture | Red | Green | Blue |
|---|---|---|---|
| `MetallicRoughnessTexture` | Open to the light around it (with `OcclusionStrength`) | `Roughness` | `Metallic`, or how thin it is (with `Translucency`) |
| `DetailNormalTexture` | Slope to the right | Slope up | Open, not deep in a pore |

**Small bumps.** Import a detail map as `Data` in the `Smooth` style. Its red and green are those of a normal map. Its blue says how open a place is: 1 changes nothing, and less darkens pores. A texture imported as `NormalMap` works too, but has no blue.

**See-through things** are drawn from far to near, part by part, by where their visible side is. A small see-through thing inside a large one is right, and so are both sides of a `TwoSided` glass. Something as large as a lake or a glass house around the camera counts as behind everything else.

`OcclusionStrength`, `Translucency`, `Glassy` and the detail map use a longer shader. Materials without them cost what they always did.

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
| `DepthFirst` | off | Draws only how far away everything is before anything else. Then no light is worked out for what something else hides. In places with many lamps that saves up to a quarter of the time. It costs 0.1 to 0.2 ms, and as many draw calls again, so leave it off where light is simple and there are very many small things. [Dark corners](#dark-corners) switch it on by themselves |
| `SmallTarget` | off | Half the bytes per pixel when nothing is see-through. Smooth gradients can show faint steps |
| `Resolution` | 1 | Size of the 3D image, from 0.25 to 1. Sprites and text stay sharp |
| `Samples` | 4 | Smooths the edges of meshes. 1 leaves them jagged and is faster |
| `Shadows` | on | Shadows from the sun, and from lamps with `CastsShadows` |
| `ShadowMapSize` | 4096 | Pixels on a side of the sun's map, from 256 to 8192. More makes sharper shadows |
| `LampShadowMapSize` | 4096 | Pixels on a side of the one image that all lamps share. 4096 takes 64 MB |
| `LampShadowDetail` | 1 | How large each lamp's maps are, as long as all fit: 1 is about one pixel for each one in the picture |
| `Bulbs` | `SixPictures` | How lamps that shine all around cast shadows, see below |
| `SoftLampShadows` | on | Shadows get softer with `SceneLamp::Size` and with the distance to what casts them. Where a lamp adds less than 5 to 10 % of the light that arrives, its shadow is sharp, which is quicker |
| `LampShadowRays` | 4 | For `BulbShadows::Rays`: how many rays each pixel sends to a lamp that matters there. Edges of shadows get five times as many |
| `KeepLampShadows` | on | Draws a map again only when something in it has changed |
| `LampMapsPerPicture` | 0 | At most so many maps are drawn per picture. The others show for a moment how it was. 0 is all |

A spot looks at the world through one shadow map. A lamp that shines all around needs another way, and there are three. `Renderer3D::Supports` says which ones work here; without support it is six pictures.

| `BulbShadows` | How | Good | Bad |
|---|---|---|---|
| `SixPictures` | Six flat maps, like the inside of a box | The fastest where things move. Works everywhere | Six maps per lamp |
| `TwoBowls` | Two maps, bent like the reflection in a ball | A third of the maps | Large triangles have to be cut into small ones, so drawing a map takes two to three times as long |
| `Rays` | Every pixel asks whether something lies between it and the lamp. Spots do that too then | Exact, no maps | Only Vulkan on graphics cards with ray tracing. Slower with many lamps, and wide soft edges are a little grainy |

Things closer to a lamp than its `ShadowStart` cast none. With six pictures that part is a box inside of the ball, so what lies between half of `ShadowStart` and `ShadowStart` can still cast one. Up to 16 cut-out textures have holes for rays; what uses more counts as solid.

Add lamps that cast shadows before the meshes. A mesh out of sight is only kept if one of the lamps so far may need its shadow. The order of everything else doesn't matter.

A mesh with a skin takes a list instead of one transform: where each of its bones is in the world. All bones of a frame go to the graphics card in one buffer, so people with the same mesh are drawn together even though each of them stands differently.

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
Ray tracing is optional: `GraphicsDevice::SupportsRays()` says whether it is there, and `PILLAR_RAYS=0` turns it off.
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

Set `PILLAR_WINDOW=hidden` for tests and for programs that only write pictures, so that no window pops up while somebody
works. `behind` opens it below all other windows and leaves the keyboard alone. `WindowProps::Start` does the same for one window.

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

### Changing shaders while the program runs

```cpp
// Before the first shader is made. In a tool or a debug build, not in a finished game:
Pillar::LiveShaders::WatchEngine("Pillar/src/Pillar/Renderer/EmbeddedShaders.h");

// Between two frames:
if (const auto change = Pillar::LiveShaders::Update())
    if (!change->Error.empty())
        PIL_WARN("{}", change->Error);    // Everything still looks as it did
```

Save the header, and the running program draws with it about a second later. `LiveShaders::Watch` does the same for a
header of your own. Only the text of shaders can change this way: new constants or textures also need C++.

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
- `DescriptorWrite::StorageRange(binding, buffer, offset, size)` selects a range of a `StorageBuffer`,
  for long lists that shaders only read. The shader declares it as
  `PIL_STORAGE_BUFFER(0, 1) Bones { vec4 u_Rows[]; };`, the layout as `DescriptorType::StorageBuffer`.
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
- `DescriptorWrite::Rays(binding, scene)` lets a shader send rays into a `RayScene`, which holds all things that they can
  hit. The shader declares it as `PIL_RAY_SCENE(0, 7) u_Things;`. Only where `GraphicsDevice::SupportsRays()` says so.
- `Shader::Create(ShaderText{ vertex, control, evaluation, fragment })` makes a shader that cuts triangles into smaller
  ones. Its pipeline draws `PrimitiveTopology::Patches`.
- `CommandList::BeginWork(name)` and `EndWork()` put a name on work between two render passes, so that `FrameStats` shows
  how long it takes.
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
| `MeshRendererComponent` | 3D mesh with one material per part. It bends if the mesh has bones |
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

A mesh with bones looks for them by name: in the smallest group of objects around it that has them all. They
are ordinary objects, so anything can move them, and whatever hangs below one goes along. When bones are
missing, the mesh stands as it was modelled.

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
lamp.CastsShadows = true;
```

- New cameras are orthographic. A scene without a sun gets light from above, with shadows.
- The strongest `DirectionalLightComponent` with `CastsShadows` is the sun. Others add light without shadows, which goes through walls. If none casts shadows, the strongest one is the sun.
- `ShadowDistance` (60) is how far from the camera there are shadows. Shorter makes near ones sharper.
- Any number of lamps can have `CastsShadows`. They share one image: near and bright ones get large shadow maps, and far ones small ones. A spot needs one map, a lamp that shines all around six (see `Renderer3D::GetOptions().Bulbs`).
- Things closer to a lamp than `ShadowStart` (0.1) cast none, such as its glass or the hand around a torch. A lampshade that should cast one must be farther away than that.
- `Size` is how large the glowing part of a lamp is. The light falls off with 1 / (distance² + size²), so somebody who walks through an unseen lamp of size 2 isn't burnt white. 0 is a tiny lamp. Shadows of larger ones are softer.
- Switch a torch off with an `Intensity` of 0 and leave `CastsShadows` on. Scenes with such a lamp use longer shaders, and this way they are ready before somebody switches it on.
- `MeshRendererComponent::CastsShadows = false` leaves an object out of all shadows. See-through materials cast none.
- Each part of the picture only pays for the lamps that reach it. 128 can light one picture; if there are more, the farthest go out.
- `CameraComponent::Exposure` (1) is how much light the camera takes in. 2 makes everything twice as bright, as if the eye had got used to the dark.

#### Glow, eyes that adjust, and bright light

Everything here is off at first, and a scene without it looks as it always did.

```cpp
auto& finish = camera.GetComponent<Pillar::CameraComponent>().Finish; // The editor has it as well.
finish.Glow = 0.05f;                       // This share of all light spreads around where it comes from.
finish.Curve = Pillar::ToneCurve::Film;    // Very bright things stay apart from each other.
finish.HideSteps = true;                   // Smooth dark walls show no stripes.
```

| `SceneFinish` | Usual | |
|---|---|---|
| `Glow` | 0 | How much light spreads. It is missing where it comes from, so the picture as a whole gets no brighter |
| `GlowWidth` | 0.7 | How far, from 0 to 1. A large picture glows as wide as a small one |
| `Curve` | `Clear` | `Clear` leaves everything alone that a screen can show, and squeezes only what is brighter. `Film` squeezes from middle grey on, and bright colours get paler |
| `FilmContrast`, `FilmColor` | 1.15, 1.1 | Only for `Film` |
| `HideSteps` | false | A little noise, never more than two of the 255 steps between black and white |

Only what is really bright glows. A bulb that is as bright as the wall next to it doesn't, so give the material of a bulb an
`EmissiveStrength` of 100 to 1500, a frosted dome or a shop sign 5 to 50. Bulbs should be at least one pixel wide on the screen, or they
flicker from afar. Sprites are drawn after all this, and stay as they are.

An `Eye` gets used to how bright a place is. It belongs to whoever watches, so a scene doesn't keep one:

```cpp
Pillar::Eye m_Eye;                          // One for each camera, for as long as it is in use

auto view = Pillar::SceneRenderer::FindCamera(scene, width / height);
view->Adapts = &m_Eye;                      // On top of the exposure of the camera
Pillar::SceneRenderer::Render(scene, *view, pass);
m_Eye.Update(deltaTime, settings);          // And m_Eye.Forget() after a jump to somewhere else
```

| `Eye::Settings` | Usual | |
|---|---|---|
| `Strength` | 0.6 | 1 makes every place equally bright, also those that should be dark. 0 never adjusts |
| `Normal` | 0.18 | How bright it is where the light needs no adjusting. Go there and take what `GetBrightness()` says |
| `Limit` | 1.5 | How far it goes at most. 1 is half or twice the light, 2 a quarter or four times. Keep it small where it should stay dark |
| `ToBright`, `ToDark` | 3, 1 | How fast, per second |

It judges by the brighter half of the picture without the brightest twentieth. So dark corners don't turn a hallway bright, and a lamp
that swings into view doesn't make everything else dark. What it has seen arrives two pictures later, which nobody can notice.

Light goes through all this in the same order as through an eye: exposure, glow, curve, noise. Glow and eyes together take about
0.3 ms, and 1 ms at most, on an RTX 4050 in 1920 x 1080.

#### Light that bounces

**Headers:** `Pillar/Renderer/BounceLight.h`, `Pillar/Renderer/LightXray.h`

Without this, what no lamp reaches gets the same flat light everywhere (`AmbientColor`). With it, light bounces off walls and takes
their colours with it. It needs Vulkan and a graphics card that can send rays: `BounceLight::IsSupported()`. Everywhere else nothing
happens, and the flat light stays.

```cpp
Pillar::BounceLight m_Bounces;              // One for each camera, for as long as it is in use

m_Bounces.Use.Strength = 0.7f;
view->Bounces = &m_Bounces;                 // And m_Bounces.Forget() when everything has changed at once
Pillar::SceneRenderer::Render(scene, *view, pass);
```

| `BounceLight::Settings` | Usual | |
|---|---|---|
| `Strength` | 1 | 1 is as much as there really would be |
| `Flat` | 0 | The flat light only gets to where one can see the sky from now. This much of it comes on top everywhere, as before |
| `Spacing` | 0.7 | How far the measuring points next to the camera are apart, in metres. About a third of the height of a room is right |
| `Boxes` | 4 | Each one is twice as large as the one before. With 0.7 the last one reaches about 40 metres far, and half as far up and down |
| `Rays` | 64 | How many each point sends for each picture: 16, 32 or 64 |

- Measuring points stand in boxes around the camera. Each one finds out how much light comes to it from each side, and a surface asks
  the eight around it. A point also knows how far it can see, so no light gets through a wall that is at least 10 cm thick.
- A point always looks in the same 512 directions, some of them for each picture. So a scene in which nothing moves doesn't flicker.
  If a lamp goes off, more than half of its bounced light is gone after 16 pictures, and nearly all after 80. Far away it takes three
  times as long.
- What glows gives light, see `GivesLight` in [Materials](#materials).
- It takes 2.4 to 3.8 ms on an RTX 4050 in 1920 x 1080.
- Shiny things mirror nothing yet. Their shine from all around takes on the colour of the light next to them.

`SceneView::Xray` shows all this over the finished picture. It is for finding out why something looks the way it does:

```cpp
view->Xray.Lamps = true;                    // Where the lamps are, and how far they reach. This also works with OpenGL
view->Xray.Rays = true;                     // Light on its way, with everything it bounces off
view->Xray.Points = true;                   // The measuring points
view->Xray.Shows = Pillar::LightXray::Light::Bounced; // Only this half of the light
view->Xray.WhiteWalls = true;               // As if everything was painted white
view->Xray.Time = seconds;                  // For the sparks that show where the light goes
```

`Spot` with `SpotEye` and `SpotWay` shows where one place gets its light from, and which lamps something hides from it.

#### Dark corners

**Header:** `Pillar/Renderer/CornerShade.h`

Little of the light from all around gets into corners, into creases, and below things. Without that, a car seems to float above
the road. A camera of a scene has these settings (`CameraComponent::Corners`), and so does a `SceneView`:

```cpp
camera.Corners.Strength = 1.0f;
camera.Corners.Radius = 0.8f;
```

| `CornerShade` | Usual | |
|---|---|---|
| `Strength` | 0 | 1 is about as much as there really would be. More is darker, and 0 is off |
| `Radius` | 0.6 | How far away something can be and still darken a place, in metres. Half of `BounceLight::Settings::Spacing` up to all of it fits well with light that bounces. Outside, 1 to 2 metres look right |
| `Thickness` | 0.25 | The picture only shows the front of things. This is how thick they are taken to be, in metres. Light gets past behind thin ones, so they have no dark edge around them |
| `Lamps` | 0 | Light straight from a lamp or the sun has shadows of its own and stays as it is. This much of it gets darkened anyway, from 0 to 1. It looks good where lamps have no shadows |

- It works with OpenGL and Vulkan, and needs no rays.
- It is found out from the depth of the picture. So what the camera doesn't see darkens nothing, and at the border of the picture
  corners are a little lighter.
- A crease that is painted into a material (`OcclusionStrength`) isn't darkened twice. The darker one of both counts.
- See-through things neither darken anything nor get darker.
- The pattern is the same for every picture, so nothing flickers.
- It takes 0.8 to 1.5 ms on an RTX 4050 in 1920 x 1080. For it, the depth is drawn first (`Options::DepthFirst`), and in places with
  many lamps that saves more than it takes.
- `Xray.Shows = LightXray::Light::Corners` shows only this: white is all of the light.

#### Mirrors and shiny floors

**Header:** `Pillar/Renderer/Reflections.h`

Smooth surfaces show what is around them. Without this, they only mirror the light from all around, without any shapes in it, and
a mirror is black. It needs Vulkan and a graphics card that can send rays. Everywhere else nothing changes.

```cpp
camera.Mirrors.Strength = 1.0f; // Of a CameraComponent. A SceneView has the same
```

| `Reflections` | Usual | |
|---|---|---|
| `Strength` | 0 | 1 is as much as there really would be, and 0 is off |
| `Roughest` | 0.45 | Surfaces with more `Roughness` don't take part. They mirror hardly any shapes. More takes longer |
| `Reach` | 150 | How far rays go, in metres. What is farther away counts as sky |
| `Spread` | 1 | How much rough surfaces blur. 0 makes all of them perfect mirrors |

- A material for a mirror has a `Metallic` of 1, a `Roughness` of 0 and a light `BaseColor`. A perfectly clean one looks like a hole in
  the wall. What makes it look like glass: a frame that sticks out, a slanted edge, dark spots in the textures for colour and metal, and
  a see-through pane with dust in front of it. `Art/Lab/Hallway.py` has two of them.
- What a mirror shows has the light of lamps and the sun with shadows, and light that [bounces](#light-that-bounces). A
  mirror in a mirror only shows a plain colour.
- See-through things show up in mirrors, and glass mirrors, too. So does the light of lamps in the air, but not that of the sun. Sprites
  don't show up.
- For long streaks on a wet street, the engine must know which lamp stands for which bulb. That is so if the material of the bulb has
  `GivesLight` off, and its lamp is less than a metre away from it. The bulb must be a submesh of its own.
- It takes 3.5 ms in a hallway with one mirror and 6.3 ms on a wet street at night, on an RTX 4050 in 1920 x 1080.
- `Xray.Shows = LightXray::Light::Mirrored` shows only this.

#### Wet ground

```cpp
auto& rain = air.AddComponent<Pillar::WetnessComponent>(); // Or Renderer3D::SetWetness
rain.Amount = 1.0f;                       // 0 is dry, and 1 is soaked
rain.Puddles = 0.45f;                     // How much of the ground is under water
rain.PuddleSize = 3.0f;                   // From one to the next, in metres
```

- Everything gets darker, and what is flat gets smoother. Puddles stand on flat ground, first where its texture is smooth.
- It gets everywhere, also indoors. Give materials that should stay dry a `GetsWet` of 0.
- It works with OpenGL and Vulkan. Streets only mirror lamps and houses when mirrors are on. The highlights of lamps are there without them.

#### Beams of light in the air

**Header:** `Pillar/Renderer/LightBeams.h`

Dust and fog throw back a little of the light that passes through them. So one sees the cone below a street lamp, a beam through a
window, and the shadows of things in the middle of a room.

```cpp
camera.Beams.Strength = 1.0f; // Of a CameraComponent. A SceneView has the same
camera.Beams.Dust = 0.015f;
```

| `LightBeams` | Usual | |
|---|---|---|
| `Strength` | 0 | 1 is about as much as there really would be, and 0 is off |
| `Dust` | 0.015 | How much of the light clear air throws back in each metre. A `FogComponent` comes on top. With fog, 0 is often enough |
| `Forward` | 0.5 | How much brighter it is when one looks towards the lamp, from 0 to 0.9 |
| `Uneven` | 0.3 | How much thicker and thinner the air is from place to place |
| `Reach` | 80 | How far to look, in metres |
| `Sun` | 1 | How much of the sun's light takes part |
| `Steps` | 8 | How often each pixel looks at each lamp. More makes fine beams clearer and takes longer |
| `Time` | 0 | Seconds, for air that drifts. Somebody has to count them up |

- Only lamps with `CastsShadows` have beams with shapes. The light of others goes through everything, in the air as on walls.
- A sun without shadows shows nothing, because it would only make everything paler.
- `LampComponent::InAir` (1) is how much one lamp takes part. 0 leaves it out, for example a hidden lamp that only fills a dark corner.
- Dust takes no light away, fog does. So more dust never hides what is far away.
- It works with OpenGL and Vulkan, and takes 0.8 to 2.5 ms on an RTX 4050 in 1920 x 1080, or up to 4.3 where many things mirror it. `Stats::Beams` counts the lamps it had to look at.
- With `BulbShadows::Rays`, it sends rays as well. That takes four times as long and looks the same.
- `Xray.Shows = LightXray::Light::Air` shows only this.

#### The sky and the air

```cpp
Pillar::Entity air = scene.CreateEntity("Air");
auto& sky = air.AddComponent<Pillar::SkyComponent>();
sky.HorizonColor = { 0.80f, 0.83f, 0.82f };
sky.Clouds = 0.4f;                        // How much of the sky they cover

auto& fog = air.AddComponent<Pillar::FogComponent>();
fog.Density = 0.03f;                      // How much of the light gets lost in each metre
fog.Falloff = 0.2f;                       // Thinner above this object. 0 is the same everywhere
fog.SunGlow = 0.8f;                       // Shines when somebody looks towards the sun
```

- A scene shows one sky and one fog. The sun in the sky is the one that casts the shadows.
- The sky gives no light. `DirectionalLightComponent::AmbientColor` does that, so give both similar colours.
- Clouds only move if somebody counts up `SkyComponent::Time`.
- `FogComponent::Most` below 1 lets very distant things show through.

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
| `RigidbodyComponent` | Makes a flat object fall and get pushed |
| `ColliderComponent` | The solid shape of a flat object |
| `Rigidbody3DComponent` | Makes a 3D object fall and get pushed |
| `Collider3DComponent` | The solid shape of a 3D object. On its own it is scenery |
| `JointComponent` | Connects an object to another one: hinge, ball, slider, rope or fixed. Can have a motor |
| `TouchComponent` | Tells an object what touches it |
| `VelocityComponent` | Simple velocity for lightweight entities |

#### RigidbodyComponent

```cpp
auto& rb = entity.AddComponent<Pillar::RigidbodyComponent>();
rb.BodyType = Pillar::BodyType::Dynamic;  // or Kinematic, Static
rb.FixedRotation = true;
rb.GravityScale = 1.0f;
rb.LinearDamping = 0.5f;
rb.IsEnabled = true;  // Off: it stays where it is, and nothing touches it
```

Settings only. `PhysicsSystem` has the functions that move and push the object. It stays flat: the
physics changes X, Y and the turn around Z, and leaves the depth and any tilt alone.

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

// Polygon collider: 3 to 128 corners, in any order. Dents are filled in.
auto& col = entity.AddComponent<Pillar::ColliderComponent>(
    Pillar::ColliderComponent::Polygon({ {0, 0}, {1, 0}, {0, 2} })
);

// Properties
col.Density = 1.0f;      // Kilograms per square metre
col.Friction = 0.3f;
col.Restitution = 0.2f;  // Bounciness
col.IsSensor = false;    // Trigger-only?
col.CategoryBits = 0x0001;  // Two objects touch if each one's category is in the other one's mask.
col.MaskBits = 0xFFFF;
col.GroupIndex = 0;      // The same number: above 0 they always touch, below 0 never. 0 is no group.
```

It needs a `RigidbodyComponent` to do anything, and doesn't grow with the object's scale.

#### Rigidbody3DComponent

Settings only. `PhysicsSystem` has the functions that move and push the object.

| Field | Default | Meaning |
|---|---|---|
| `Type` | `BodyType::Dynamic` | `Static` never moves, `Kinematic` moves as the game says, `Dynamic` falls |
| `Mass` | 0 | Kilograms. 0 works it out from the collider's size and density |
| `Bulk` | 0 | Metres. The larger, the harder it is to turn, as if its weight was this far from its middle. Calms thin rods that tremble between heavy things |
| `GravityScale` | 1 | 0 floats, below 0 it falls upwards |
| `LinearDamping`, `AngularDamping` | 0.05 | How fast it stops moving and turning by itself |
| `LockPosition`, `LockRotation` | false | For the X, Y and Z axis of the world |
| `IsEnabled` | true | Off: it stays where it is, and nothing touches it |

#### Collider3DComponent

`Box(halfExtents)`, `Sphere(radius)`, `Capsule(radius, height)` and `Cylinder(radius, height)` make one.
The height is from end to end. `Around(type, min, max)` fits one around a box, such as `mesh->GetBox()`.
`Standing(radius, height)` is a capsule for somebody whose object is between the feet.
All sizes grow with the object's scale and that of its parents.

Two more take their shape from a mesh:

| Made by | What it is | For |
|---|---|---|
| `Mesh(meshID)` | The mesh itself, with every hole and dent | Scenery. One can walk into a house |
| `Hull(meshID)` | A shrink-wrap around the mesh, without holes and dents | Whatever falls, such as rocks and furniture |

Without an ID they take the mesh that the object shows. A `Mesh` on something that falls becomes a hull by
itself, because hollow things can't be weighed. See [solid models](#solid-models).

| Field | Default | Meaning |
|---|---|---|
| `Offset` | 0 | Moves the shape away from the middle of the object |
| `Rotation` | none | Turns the shape, for example to lay a capsule on its side |
| `Friction` | 0.5 | 0 slides like ice, 1 grips like rubber |
| `Restitution` | 0 | 0 doesn't bounce, 1 bounces back as high as it fell from |
| `RollingResistance` | 0.02 | How soon a ball comes to rest: 0 never, 0.02 on a hard floor, 0.1 on grass. The higher one of the two that touch counts |
| `Density` | 1000 | Kilograms per cubic metre |
| `CategoryBits`, `MaskBits` | 1, all | Two objects touch if each one's category is in the other one's mask |
| `GroupIndex` | 0 | Comes before the categories. The same number above 0 always touches, the same below 0 never. 0 is no group |
| `MeshID` | none | For `Mesh` and `Hull` |
| `IsSensor` | false | Lets everything through |

Colliders below an object with a `Rigidbody3DComponent` belong to its body: a table is a top and four legs, and
falls as one piece. A part with a rigidbody of its own is a body of its own.

#### Solid models

**Header:** `Pillar/ECS/Physics/SolidShapes.h`

```cpp
Pillar::MakeSolid(street);   // Every part of an imported model gets the collider that suits it

Pillar::MakeSolid(cupboard); // With a body above them, all parts fall as one
cupboard.AddComponent<Pillar::Rigidbody3DComponent>();
```

| Function | What it does |
|---|---|
| `MakeSolid(object, filter)` | Gives everything that is drawn in an object the shape that suits it. The filter can leave parts out, such as leaves. Returns how many got one |
| `SuggestCollider(mesh)` | The simplest shape that fits: a box, ball, cylinder or capsule if the mesh looks like one, else a hull if it has no dents, else the mesh |
| `FindColliderMesh(object)`, `IsColliderExact(object)` | Which mesh a collider follows, and whether it is taken as it is |
| `GetColliderEdges(mesh, type)` | Its edges, for drawing |

The same mesh is only worked out once, however many objects use it.

#### CharacterComponent

**Header:** `Pillar/ECS/Components/Physics/CharacterComponent.h`

Makes an object walk like a person in a game: up stairs and slopes, along walls, on lifts, and it jumps. It
never falls over. Goes on an object with a collider, best a capsule, and needs no rigidbody. `PhysicsSystem` moves it.

```cpp
player.AddComponent<Pillar::Collider3DComponent>(Pillar::Collider3DComponent::Standing(0.3f, 1.8f));
auto& character = player.AddComponent<Pillar::CharacterComponent>();
character.Move = { 3.0f, 0.0f, 0.0f };  // Metres per second. Change it at any time
character.Jump = true;                  // Turns itself off
```

| Field | Default | Meaning |
|---|---|---|
| `Move`, `Jump` | 0, false | What the game asks for |
| `StepHeight` | 0.35 | The highest step that it walks up, in metres |
| `MaxSlope` | 50 degrees | The steepest slope that it can stand on, in radians. It slides down what is steeper |
| `Acceleration` | 40 | How quickly it starts, stops and turns round, in metres per second, per second |
| `TurnSpeed` | 0 | How fast it turns to look where it goes, in radians per second. 0: only the game turns it |
| `JumpHeight` | 1.1 | Metres |
| `AirControl` | 0.3 | How well it steers in the air, from 0 to 1 |
| `GravityScale` | 1 | 2 falls twice as hard |
| `JumpGrace`, `JumpMemory` | 0.1, 0.12 | It can still jump this many seconds after an edge, and a jump asked for this long before landing counts |
| `Mass`, `Strength` | 75, 500 | Its weight presses on what it stands on. The strength, in newtons, is how hard it can push |
| `IsEnabled` | true | Off: nothing touches it, and it stays where the game puts it. On again, it goes on from there |

It also tells what it does right now: `IsOnGround`, `Velocity`, `GroundNormal`, `Ground` (what it stands on),
`AirTime`, and `HasRoom`. The last one is false while its collider has grown, as after crouching, but something is
in the way. It then stays small until there is room.

Setting its position puts it there. Rays hit it, a `TouchComponent` tells what it bumps into, and `AddImpulse`
throws it back.

#### TouchComponent

Put it on an object with a collider, flat or 3D, to hear what touches it. Objects without it cost nothing.

| Field | Meaning |
|---|---|
| `OnBegin`, `OnEnd` | Functions that get a `Touch` when something starts or stops touching it |
| `Touching` | Everything that touches it now. `IsTouching(other)` asks about one object |

A `Touch` says who it was (`Self`, `Other`), where (`Point`, `Normal`), how fast they came together
(`Speed`, metres per second) and how hard the hit was (`Impulse`, kg m/s). `IsSensor` is true if one of
the two is a sensor, and then nothing was hit.

`PhysicsSystem::OnUpdate` calls the functions when the physics is done, so they may change, add and
delete objects. Something that falls asleep still touches what it lies on. The component is not saved
with the scene, because it belongs to code.

Two solid things only touch if the physics moves at least one of them (`Dynamic`). A sensor also notices
`Kinematic` ones, such as a player that the game moves itself. It can miss what flies through it within a
single step, so use `Raycast` for shots.

#### JointComponent

**Header:** `Pillar/ECS/Components/Physics/JointComponent.h`

Connects an object with the closest one above it in the hierarchy that has a body. Without one above it,
it hangs from the world. `OtherUUID` picks another partner. Works for 3D objects and for flat ones, but
both partners have to be of the same kind.

```cpp
// A door that opens by 100 degrees
door.AddComponent<Pillar::JointComponent>(
    Pillar::JointComponent::Hinge({ 0, 1, 0 }, { -0.5f, 0, 0 }).Between(0.0f, glm::radians(100.0f)));

// A muscle: goes to its target and stays there, with at most 200 newton metres
auto& elbow = arm.AddComponent<Pillar::JointComponent>(Pillar::JointComponent::Hinge({ 1, 0, 0 }).Hold(200.0f));
elbow.Target = 0.8f;  // Radians. Change it at any time
```

| Made by | Moves |
|---|---|
| `Hinge(axis, anchor)` | Turns around one axis: doors, knees, wheels |
| `Ball(axis, swingLimit, twistLimit, anchor)` | Turns every way within its limits: shoulders, hips |
| `Slider(axis, anchor)` | Along one axis: lifts, pistons |
| `Rope(length, anchor)` | Freely, but never further away than its length |
| `Fixed()` | Not at all |

| Field | Default | Meaning |
|---|---|---|
| `Motor` | `Off` | `Holds` goes to `Target` like a muscle, `Runs` keeps going at that speed like a wheel |
| `Target`, `TargetRotation` | 0 | Radians or metres, or that per second if it runs. Ball joints use the rotation |
| `Strength` | 100 | The most the motor can do: newton metres when turning, newtons when sliding |
| `Firmness`, `Damping` | 6, 1 | How quickly it gets there, in swings per second, and how soon it stops swinging |
| `Stiffness`, `Brake` | 0 | Used instead of the two above if set, for joints that carry a load, such as knees |
| `Friction` | 0 | Slows a joint down whose motor is off |
| `Collides` | false | Whether the two partners touch each other |

Angles and distances count from the pose in which the joint started. If that isn't known beforehand, set
`HasRest` and give the turn that counts as 0 in `Rest`, as the parent sees it. `PhysicsSystem::GetJointPosition`
and `GetJointRotation` say where it is now.

### Creature Components

| Component | Description |
|-----------|-------------|
| `CreatureComponent` | Makes a body walk on the legs below it. Each foot finds its own place |
| `LegComponent` | Goes on every foot |
| `NeckComponent` | Goes on the head. It stays perfectly still in the world while the body moves |
| `ArmComponent` | Goes on a hand. It wanders about, feels for things around it, or holds on to something |
| `SoftComponent` | Goes on a bone that swings after the body, such as a belly or loose skin |
| `MuscleComponent` | Makes it walk with motors in its joints, and a trained brain |

#### CreatureComponent and LegComponent

**Header:** `Pillar/ECS/Components/Creatures/CreatureComponent.h`

Put the first on the body and the second on every foot. The 1 to 8 objects between the two are the leg, and
each of them turns where it sits. `CreatureSystem` measures the legs and picks a rhythm that fits.

```cpp
Pillar::Entity spider = Pillar::MakeCreature(scene, Pillar::CreatureShape::Spider, { 0, 0, 0 });
spider.GetComponent<Pillar::CreatureComponent>().Move = { 2.0f, 0.0f, 0.0f };  // Metres per second
```

| Field | Default | Meaning |
|---|---|---|
| `Move`, `Turn` | 0 | What the game asks for: metres per second in the world, and radians per second |
| `IsLimp` | false | Lets go of everything and falls. It gets up again when this is false |
| `MaxSpeed`, `StepTime` | 0 | 0 leaves it to Pillar, which goes by the length of the legs |
| `StepHeight`, `Height` | 0.2, 1 | How high it lifts its feet, as a share of its legs, and how high it stands |
| `Spread` | 1 | How far from its middle the feet stand. Less than 1 pulls them in, more stands wide. See [Lying down](#lying-down) |
| `Firmness`, `Bounce` | 3, 0.35 | How quickly the legs bring the body back to where it belongs, and how much it swings |
| `Strength` | 2.5 | How many times its own weight the legs can push |
| `FollowsGround` | 0.7 | 1 leans the way the ground does, 0 stays level |
| `Heft` | 0 | How much of its weight you see. 0 glides along evenly. 1 leans over the feet that carry it, and every step pushes it on. See [Weight](#weight) |
| `Clearance` | 0 | How far something hangs down below its middle, such as a belly. It glides over everything with it. 0: nothing does |
| `SeenFromAbove` | false | For flat games without gravity. Every place is good for a foot |
| `Climbs` | false | Walks up walls and along ceilings. 3D only |
| `GroundMask` | all | The categories of things it can step on |
| `LimpAt`, `LimpTime` | 0, 2.5 | A hit that changes its speed by this much knocks it over, for so many seconds. 0: nothing does |
| `OnStep` | none | A function that gets a `Footstep`, for sounds, dust and footprints. Not saved |

A body with dynamic physics is held up by its feet like by springs: it dips, leans, and catches itself
when it is pushed. Any other body is moved by the game, and the feet follow. The legs need no physics.

A foot looks for its place when it leaves the ground, and once more halfway, because the body may be somewhere
else by then. If the new place is better, the foot bends its way there. It never jumps. A step onto something
high, or down from it, takes up to twice as long as a usual one.

How high it stands is the average of its feet, where a foot with twice the `Share` counts twice: with half
of its legs on a roof that is 7 metres high, it rises by 3.5 metres. That suits animals, but not something
huge that carries its belly over a house. For that there is `Clearance`, in metres that grow with the scale
of the object. Its body then follows a calm line instead, and doesn't jump when a heavy foot finds a roof:

- It feels what lies below its belly now and in the next seconds, also wires and posts, and rises in good time.
  Something as large as a house rises by about half a metre in a second. If that is too slow, it walks slower.
- It keeps a tenth of the clearance as extra room, as long as its legs stay comfortable. For the belly itself
  they stretch as far as they can, up to 1.2 times as high as it was built. It walks up to whatever is
  higher than that as if it wasn't there.
- When it is past, it sinks back to `Height` just as calmly. Over open ground, `Height` counts as always.

| `LegComponent` | Default | Meaning |
|---|---|---|
| `Rhythm` | -1 | When in the cycle it steps, from 0 to 1. Below 0, Pillar decides |
| `LiesFlat` | false | Turns the foot the way the ground leans, and keeps it from turning while it stands. For feet, not for tips |
| `Thickness` | 0.05 | Of the leg, from the middle. Counts when it is limp or has muscles |
| `Parts` | 0 | How many of the objects above the foot are the leg. 0: all up to the body |
| `FootParts` | 0 | How many of those belong to a foot that lies flat |
| `StepTime`, `StepHeight` | 0 | For legs that are slower or lift higher than the others. 0: like the others |
| `Share` | 0 | How much of the weight it carries. 2 is twice as much as the others. 0: as much as them |
| `LeastSpread` | 0 | `Spread` doesn't pull this foot in any further. For one that would end up inside of a low belly |
| `IsFree` | false | This limb has something else to do. See [Limbs that are both](#limbs-that-are-both) |
| `Holds` | false | Its foot goes to `HoldPlace` and holds on there. See [Holding on](#holding-on) |
| `HoldPlace` | (0, 0, 0) | In the world |
| `HoldNormal` | (0, 0, 0) | The way the surface faces there, such as up for a roof. (0, 0, 0): Pillar looks |

**Models.** The bones of a skinned model are objects too, so it can walk on them. Its legs often begin at a bone
of the back, and its ankles are above the soles. Say so with `Parts` and `FootParts`, and add an empty object on the
ground below each ankle for the `LegComponent`:

```cpp
// Body > Spine1 > Spine2 > Thigh > Shin > Ankle > Sole
auto& leg = sole.AddComponent<Pillar::LegComponent>();
leg.Parts = 3;      // Thigh, Shin and Ankle
leg.FootParts = 1;  // The ankle stays above the sole.
leg.LiesFlat = true;
```

The game may bend the bones of the back while the creature walks. Its feet stay where they stand, and step when
their hips have gone too far. Toes, which are rows of two or more bones below the ankle or the sole, bend to the ground
by themselves and spread out in the air.

#### Weight

By itself, a body glides along at an even speed while the legs look for their places. That is fine for a spider. Something
of twenty tons looks like a balloon that way. `Heft` gives it weight that you can see:

```cpp
giant.GetComponent<Pillar::CreatureComponent>().Heft = 1.0f;
if (creatures.GetLoad(hugeHand) > 0.3f) // Now it leans on this hand.
	dust.Emit();
```

- Before a foot lifts, the body leans over the feet that stay. A foot that has just landed takes its share a moment later.
- Every step pushes the body on, and between two steps it gets slower. On average it is as fast as without.
- With few feet on the ground it sinks a little, mostly on the side where nothing carries it.
- `Share` of a leg says how much it can carry. The body leans further for a foot with a large one.

Pillar knows when each foot will lift and land. From that it works out where the weight rests during the whole next cycle
of steps, and moves the body the way a stick would move that is balanced on exactly these feet. So a body with a `Heft` of
1 stays above the feet that carry it, also in a slow crawl.

`Heft` works at any time and may change slowly, for example down to 0 while something hangs from a roof. The heavier and
slower a creature is, the more there is to see. Small ones are so quick that nearly nothing changes.

Creatures with muscles have real weight already. For them, `Heft` changes the walk that their muscles follow: it leans over
the feet that carry it. Whatever is large needs that. Our giant of twenty tons fell over after half a minute when its
muscles followed a gliding body. Set it before you train a brain, because the brain gets used to it.

#### Lying down

A creature that is low and has its feet close to its body folds its legs around itself, with the knees up and outside:

```cpp
auto& walk = giant.GetComponent<Pillar::CreatureComponent>();
walk.Spread = 0.55f;                                           // The feet go there by themselves.
walk.Height = std::max(walk.Height - 0.12f * deltaTime, 0.4f); // The body follows its height at once, so lower it calmly.
```

- The feet walk to their new places one after the other, with calm steps, also while the creature stands. The others keep
  still and carry it. Back at 1, it gets up and stands as before. It may walk meanwhile.
- Give a foot that would end up inside of the belly a `LeastSpread`. Below 1, a creature takes shorter steps.
- Feet stand as wide as the legs reach and no wider. Legs that are nearly straight need a lower `Height` for that.
- A leg folds from the moment on in which `Height` or `Spread` isn't 1. As long as both are, it bends as always. Only legs
  with `FootParts` always fold.
- Muscles have learned their own way to stand and ignore `Spread`.

#### Holding on

The game can say where a foot goes, and it holds on there: on a wall, on the edge of a roof, on a tree, also high above
the body.

```cpp
auto& leg = foot.GetComponent<Pillar::LegComponent>();
leg.HoldPlace = { -9.0f, 6.0f, -8.0f }; // Six metres up a house
leg.HoldNormal = { 1.0f, 0.0f, 0.0f };  // The way its wall faces
leg.Holds = true;

if (creatures.IsHolding(foot)) // It has got there.
    leg.Holds = false;         // It walks back.
```

- The foot goes there in one step: off the ground, up and over, and then straight onto the place. If something is in between,
  it goes higher. A long way takes up to 2.2 times as long as a usual step. Several feet go one after the other.
- It stays exactly there and carries like the others, whatever the body does. If the thing moves, it goes along. With
  `LiesFlat` it turns towards the surface, and its toes bend to it.
- A foot on a wall, or higher up than a fifth of its leg, doesn't lift or tilt the body the way a step up does. `Height`
  still counts from the street, also when all feet stand on roofs. So lower it to let the body down between two houses,
  and raise it again before the feet let go.
- If the body moves too far away, the foot lets go and stretches towards the place, as long as enough others carry the body.
  It takes hold again once it can. If the place is much too far away, the leg walks like the others until it is closer.
- The game may move `HoldPlace` slowly, and the foot slides along. If it jumps by more than 2 % of the leg's length, the
  foot takes another step.
- Whoever is limp lets go, and `IsFree` counts more than `Holds`. Muscles have learned to walk and ignore it.

#### MuscleComponent

Goes beside a `CreatureComponent` on a body with dynamic physics. Each part of the legs then becomes a body
with a motor in its joint, and nothing else holds the creature up. It stumbles, staggers when it is hit, and
limps on when it has lost a leg.

| Field | Default | Meaning |
|---|---|---|
| `BrainID` | none | A `.brain` file that was trained for this body. It can be changed while it walks |
| `Strength` | 1 | Of the muscles, compared to those the brain has practised with |
| `GetsUp` | true | Picks itself up after a fall |
| `Mind` | none | For code: a brain that isn't an asset. Not saved |

Without a brain it does only what Pillar works out, which is enough for calm walks on six or more legs.
Muscles take about twenty times as long as springy feet, 0.04 ms each, so use them for a few big creatures.

For a giant made from a model, a few things help:

- Give it a `Heft` of 1, and let the `Parts` of a leg end before a short hip that hardly moves. Every joint less is calmer.
- `Thickness` counts. Thick legs are heavier, and their weight is taken from the thin ones. `Share` makes a leg stronger.
- Legs with `FootParts` get joints that turn to all sides, and their feet lie flat on the ground.
- Its trunk and its legs should not touch each other: take its own category out of the `MaskBits` of its collider.

Pillar slows everything down that would be too hasty for its size: how it corrects itself, what its brain may ask for, and
the times in school.

#### NeckComponent

**Header:** `Pillar/ECS/Components/Creatures/BodyPartComponents.h`

Carries a head like a bird does. It stays perfectly still in the world while the body walks, sways and breathes
below it. When the neck can't make up for that any more, the head glides to its next place, and is still again.
Put it on the head. The objects above it are the neck, which becomes one smooth curve. `BodySystem` does the work.

```cpp
auto& neck = head.AddComponent<Pillar::NeckComponent>();
neck.Parts = 12;                  // Bones of the neck. Without this, it takes those of the back along.
neck.Looks = true;
neck.LookAtUUID = window.GetUUID();
neck.LookFrom = { 0, 0, 1 };      // The way the window looks
neck.Reach = 1.0f;                // Go there.
neck.Roll = glm::pi<float>();     // Upside down. The whole neck shares the twist.
```

| Field | Default | Meaning |
|---|---|---|
| `Parts` | 0 | How many of the objects above the head are the neck, up to 16. 0: all up to the body |
| `Looks`, `LookAt`, `LookAtUUID` | false | Looks at a place in the world, or at a place seen from an object. If not, it looks ahead, as it was built |
| `LookFrom` | 0 | The side of it that the head goes to. 0: the side where it is anyway |
| `Reach` | 0 | 0 stays above the body and only turns, 1 goes there if the neck is long enough |
| `Distance` | 0 | How close it gets, in metres. 0: twice the size of the head |
| `Roll` | 0 | Turns the head around the way it looks, in radians |
| `Stillness` | 1 | 1 is perfectly still, 0 goes along with the body |
| `Slack` | 0.2 | How far the body may get away before the head follows. 1 is the length of the neck |
| `GlideTime` | 0 | Seconds that a glide takes. 0: Pillar goes by the length of the neck, and of the way |
| `Face` | 0 | Which way the face looks, seen from the head. 0: the way the body looked when it was built |
| `HeadSize` | 0 | How far the head reaches to all sides, in metres. 0: Pillar goes by the neck |
| `GroundMask` | all | The categories of things that it doesn't go through |

The head keeps out of the ground and of walls, and the neck goes around them. When the head has been turned around and
around, it comes back the other way before the neck is wrung out.

#### ArmComponent

**Header:** `Pillar/ECS/Components/Creatures/BodyPartComponents.h`

Goes on a hand. The objects above it are the arm, and rows of two or more bones below it are its fingers. They bend
to fit what the hand lies on.

| `Mode` | What the hand does |
|---|---|
| `Rests` | Wanders about a little, close to how it was built. No two hands ever keep step |
| `Feels` | Looks for walls, ceilings and things around it, lays its palm flat on them, and moves on |
| `Holds` | Lays its palm on the target and stays exactly there, also while that moves |
| `Reaches` | Stretches its fingers out to the target |
| `Off` | Nothing. The limb is left alone. Switched on again, it goes on from where the hand is |

```cpp
arm.Mode = Pillar::ArmMode::Holds;   // Her hand on her belly, wherever that swings
arm.TargetUUID = belly.GetUUID();
arm.Target = { 0, 0, -1.2f };        // Seen from the belly
arm.TargetNormal = { 0, 0, -1 };     // Which way its skin looks there
```

| Field | Default | Meaning |
|---|---|---|
| `Parts` | 2 | How many of the objects above the hand are the arm, up to 8. 0: all up to the body |
| `Target`, `TargetUUID` | 0 | A place in the world, or seen from that object |
| `TargetNormal` | 0 | Which way the surface there looks. 0: the hand stays as it comes |
| `Grip` | 0 | How far the fingers close, from 0 to 1 |
| `Restless` | 1 | How far it wanders, and how soon a feeling hand moves on. 0 keeps still |
| `MoveTime` | 0 | Seconds that it takes to get somewhere. 0: Pillar goes by its length, and by the way |
| `Palm` | 0 | Which way the palm looks, seen from the hand. 0: Pillar goes by how the fingers are bent |
| `Thickness` | 0 | Of the hand, from its bones to the palm, in metres. 0: Pillar goes by its length |
| `TouchMask` | all | The categories of things that it can touch |
| `OnTouch` | none | A function that gets a `HandTouch` when a feeling hand lands, for sounds and marks. Not saved |

A hand can hold another hand, also that of somebody else. Only one of the two may do that.

On its way, a hand doesn't pass right by its own shoulder, but goes around it.

#### Limbs that are both

A child that walks on its hands can stand up and row with them, and be back on all fours when it falls. Give the limb
both components while the model stands as it was built: a `LegComponent` on the sole, and an `ArmComponent` on the
hand above it. Then say who has it:

```cpp
// It stands up. The foot lets go at once, and the hand goes on from there.
leg.IsFree = true;
arm.Mode = Pillar::ArmMode::Reaches;

// It falls. The hand comes down in one step, from wherever it is.
leg.IsFree = false;
arm.Mode = Pillar::ArmMode::Off;
```

- A foot that is free carries nothing and isn't counted, also not in `GetState`. The others go on without a restart and
  share the rhythm. The body stays as high and as level as if it stood on all of them. If all are free, nothing holds it up.
- Coming back takes as long as a usual step, and up to 1.7 times that for a long way. If the shoulder sinks or no other
  foot stands, it is quicker. With a `StepTime`, it takes exactly that long. If the ground is too far away, the limb
  reaches down for it, and stands as soon as it can. It carries and counts again once it stands.
- Nothing jumps in either direction, at any frame rate. The change is up to you in every picture.
- If both want the limb, the leg wins, and the log says so once.
- A free limb without an arm is left alone, for a motion or your own code. It goes back to how it was built when it is a
  leg again.
- Whoever is limp has loose limbs, whatever they were before. Muscles have learned to walk on all legs and ignore `IsFree`.

#### SoftComponent

**Header:** `Pillar/ECS/Components/Creatures/BodyPartComponents.h`

Makes a bone swing after what carries it, and sag when that leans. It never drifts away from its place, looks the
same at any frame rate, and sleeps when nothing moves. The game can still scale it, for breathing.

| Field | Default | Meaning |
|---|---|---|
| `Firmness` | 1.5 | How quickly it swings, in swings per second. Heavy and soft things are slow |
| `Bounce` | 0.5 | 0 settles at once, 1 goes on swinging for ever |
| `Limit` | 0.25 | How far it gets away from its place at most, in metres |
| `Middle` | 0 | Where its weight sits, seen from the bone. 0: the whole bone moves, such as a belly. Anything else hangs: the bone stays where it is attached, and turns |

Necks, arms and soft parts are measured when the system first sees them. How they are built is how they rest, and
metres are those of a body that isn't scaled. They work on any objects, with or without a `CreatureComponent` above.

### Character Components

| Component | Description |
|-----------|-------------|
| `AnimatorComponent` | Plays motions on the bones below it, and mixes them |
| `FeetComponent` | Puts the feet of a character on stairs, slopes and stones |
| `PersonComponent` | Gives a person real weight and muscles when something hits them |

To let one walk through a level, add a [CharacterComponent](#charactercomponent). `MotionSystem` moves the bones. For flat pictures that change like a flip book, see [AnimationComponent](#animationcomponent).

#### AnimatorComponent

**Header:** `Pillar/ECS/Components/Motion/AnimatorComponent.h`

Import puts it on the top object of a model that has motions. If those are called Idle, Walk and Run, it also
fills in `BySpeed`.

```cpp
auto& animator = person.GetComponent<Pillar::AnimatorComponent>();
animator.MoveSpeed = 2.0f;                 // Between walking and running
animator.PlayOn("Shoulder.R", waveID);     // Waves with one arm. The legs walk on.
animator.StopOn("Shoulder.R");
animator.Play(jumpID, false);              // Once. Then it goes back to walking.
```

| Field | Default | Meaning |
|---|---|---|
| `MotionID` | none | The motion that plays. Without one, `BySpeed` plays |
| `Loops`, `StaysAtEnd` | true, false | Whether it begins again at its end, or else keeps its last pose |
| `IsPlaying`, `Speed` | true, 1 | Off stands still. Below 0 plays backwards |
| `FadeTime` | 0.25 | Seconds that it takes to go over to another motion |
| `StartsAt` | 0 | Where in its round it begins, from 0 to 1. Different numbers keep a crowd from marching in step |
| `BySpeed` | empty | A motion for each speed, from slow to fast. The two around `MoveSpeed` are mixed, with their steps in time |
| `MoveSpeed` | 0 | How fast the character is now, in metres per second. The game sets this |
| `Layers` | empty | Motions for one bone and everything below it, on top of the rest. `PlayOn` and `StopOn` fill this in |
| `MovesObject` | false | When a motion carries the hips along, the object goes that way itself |

- `Play` starts a motion from its beginning, `Stop` goes back to `BySpeed`.
- Bones are found by name, but not below another animator. A rider keeps their own bones.
- What a motion says nothing about lies as it did in the scene.
- Two characters can share motions if their bones have the same names.

#### FeetComponent

**Header:** `Pillar/ECS/Components/Motion/FeetComponent.h`

Goes beside an `AnimatorComponent`. The motion stays as it is, but every foot is as far above the real ground
as the motion has it above level ground. If one foot has to go lower than its leg can reach, the hips go down.
The ground is anything with a collider. The game itself keeps the object at the right height.

| Field | Default | Meaning |
|---|---|---|
| `Feet` | Foot.L, Foot.R | The bones where the ankles are. The two bones above each one are its leg |
| `Reach` | 0.5 | How far above and below the object it looks for ground, in metres |
| `SmoothTime` | 0.1 | How long a foot takes to follow the ground while it swings, in seconds |
| `Tilt` | 0.6 | How far a foot can turn to lie on a slope, in radians |
| `Share` | 1 | How much of all this it does. Turn it down to 0 for jumping and falling |
| `GroundMask` | all | The categories of things that are ground |

#### PersonComponent

**Header:** `Pillar/ECS/Components/Creatures/PersonComponent.h`

Goes beside the `AnimatorComponent` of somebody with two arms and two legs. As long as nothing happens, the
motions move the bones, and this costs nothing. When something is about to hit them, they get a real body with 14
parts and muscles in every joint. A trained brain keeps the balance: they take a few quick steps in the direction of
the shove, slow down, and go on, or they fall and get up again. `PersonSystem` does the work.

```cpp
auto& person = guard.AddComponent<Pillar::PersonComponent>();
person.BrainID = assets.FindByPath("brains/person.brain");
person.GetUpFromBackID = assets.FindByPath("models/Person/GetUpFromBack.motion");
person.GetUpFromFrontID = assets.FindByPath("models/Person/GetUpFromFront.motion");
```

| Field | Default | Meaning |
|---|---|---|
| `BrainID` | none | Keeps the balance. Without one, they go down like a doll |
| `HitAt` | 0.35 | What would change their speed by this much, in metres per second, makes the real body take over. 0: only `PersonSystem::Hit` does |
| `HardLanding` | 7 | Whoever comes down faster than this can't just walk on. 0: never |
| `IsAlwaysReal` | false | Keeps the real body all the time. Costs more |
| `IsLimp` | false | Knocked out: goes down, and stays down until this is off again |
| `GetsUp`, `DownTime` | true, 1 | Whether they get up, and after how many seconds |
| `GetUpFromBackID`, `GetUpFromFrontID` | none | Motions that begin lying down |
| `Mass`, `Strength` | 0, 1 | Kilograms, 0 is what is usual for their height. The muscles, compared to those of a fit person |
| `CategoryBits`, `MaskBits` | 1, all | What the real body touches |
| `Move` | 0 | Where the real body walks. With a `CharacterComponent`, that one's counts |
| `State` | `Acting` | Written by the system: `Acting`, `Balancing`, `Fallen` or `GettingUp` |

Pillar finds the parts by the names of the bones and knows those of Mixamo, Unreal and Blender's Rigify. Anybody
between a child and a giant can use the same brain. With a `CharacterComponent`, that one is switched off while the
real body walks.

The motions don't have to be perfect. A change that is faster than falling is slowed down, hips that aren't above the
feet move there, and a foot that has to be somewhere else takes a step. The arms only leave the motion when
somebody is about to fall.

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
| `PhysicsSystem` | Physics for flat and 3D objects in one world, by Jolt |
| `CreatureSystem` | Walks everything with a `CreatureComponent` |
| `BodySystem` | Moves everything with a `NeckComponent`, an `ArmComponent` or a `SoftComponent` |
| `MotionSystem` | Moves the bones of everything with an `AnimatorComponent` |
| `PersonSystem` | Real bodies for everyone with a `PersonComponent`, when they are hit |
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

#### PhysicsSystem

**Header:** `Pillar/ECS/Systems/PhysicsSystem.h`

`PhysicsSystem(gravity = { 0, -9.81, 0 }, maxBodies = 65536)`, or `PhysicsSystem({ 0, -9.81 })` for a 2D
game. Flat and 3D objects live in the same world and can touch. Flat ones are a metre deep, with their
middle at a depth of 0 whatever Z says, because Z only decides what is drawn in front.

It takes 60 steps a second whatever the frame rate, and puts what is drawn between the last two, so
that movement is smooth on any screen.
After a hiccup it catches up on at most a tenth of a second. Each update looks for changes in the
scene, so components and transforms can be added, changed and removed at any time.

| Function | What it does |
|---|---|
| `SetLinearVelocity`, `GetLinearVelocity` | Metres per second |
| `SetAngularVelocity`, `GetAngularVelocity` | Radians per second, around the axis it points along |
| `AddForce`, `AddTorque` | A steady push. Call it in every frame |
| `AddImpulse` | A single kick |
| `AddVelocity` | Changes the speed at once, however heavy the object is |
| `GetPose` | Where the last step took an object. Its transform lies a little behind that |
| `SetPose` | Puts an object somewhere at once. The same as changing its transform, but `GetPose` knows it right away |
| `GetBox` | The smallest box around all colliders of a body, turned like the object |
| `GetJointPosition`, `GetJointRotation`, `GetJointPartner` | About an object with a `JointComponent` |
| `AddStepWork(function)`, `RemoveStepWork` | Calls the function before every step, so 60 times a second at any frame rate. For whatever steers by forces |
| `GetMass`, `GetCenterOfMass`, `IsAwake`, `WakeUp` | About one object |
| `Raycast(from, to, mask, ignored)` | The first solid thing on a line: which object, where, and which way its surface faces. Leaves out sensors, one object if you name it, and whatever the line starts inside |
| `FindInSphere(middle, radius, mask)`, `FindInCircle` | Every solid thing that is at least partly in there. For blasts, or to see who is near |
| `FindInBox(middle, halfExtents, mask, rotation)` | The same for a box |
| `GetTouches` | What started and stopped touching in the last update, each pair once. Only pairs with a `TouchComponent` on at least one side |
| `SetSmallSteps(count)` | Splits each step into this many small ones for whatever touches. 0 (the default) is off, 5 is a good number |
| `SetRunsAlongside(true)` | Takes each step in the background while the game draws the one before |
| `SetGravity`, `GetGravity` | For everything |
| `GetStats` | How many objects there are, how many are awake, how long the steps took, and how long the game was held up |

Give them `glm::vec2` for flat objects: `SetLinearVelocity(entity, { 5, 0 })`. A flat object turns with
a single number, `SetAngularVelocity(entity, 2)`.

Nothing flies through a wall, however fast it is.

**Small steps** let a crate of 1,000 kg stand on crates of 10 kg, and keep towers of 30 crates up. 4 cost
about as much as none, and 5 about 7% more. Bouncing things come up to 4% less high.

**Alongside** means that the game hardly ever waits for the physics. In return, what the game does to an
object shows one step (1/60 of a second) later, and riders follow their lift that much later. Speeds, forces and
impulses never wait. `Raycast` and the `Find` functions do if the step isn't done, so call them just before
`OnUpdate`.

What lies still for half a second falls asleep and costs nothing until something touches it.
`scene.GetPhysicsSystem()` gives the system that the scene is attached to.

No header that a game includes mentions Jolt. How to change Jolt itself is in `patches/jolt/README.md`.

#### CreatureSystem

**Header:** `Pillar/ECS/Systems/CreatureSystem.h`

```cpp
Pillar::PhysicsSystem physics;
Pillar::CreatureSystem creatures(&physics);
physics.OnAttach(&scene);
creatures.OnAttach(&scene);

// In the game loop, right after the physics
physics.OnUpdate(deltaTime);
creatures.OnUpdate(deltaTime);
```

| Function | What it does |
|---|---|
| `GetState(creature)` | How many legs it has and how many of them carry it, whether it is limp or asleep, whether it walks with muscles and a brain, and its top speed |
| `GetFootPosition(foot)`, `IsPlanted(foot)` | About one foot. Takes the object with the `LegComponent` |
| `IsHolding(foot)` | Whether it is at the place that it should [hold on](#holding-on) to |
| `GetLoad(foot)` | How much of the weight of its body is on this foot now, from 0 to 1. All feet together carry 1 |
| `TearOff(foot)` | Tears a leg off. It falls down as a limp chain, and the creature goes on without it |
| `GetStats` | How many there are, how many stand still, and how long it all took |

Creatures that stand still fall asleep and cost next to nothing. They wake up when they are pushed, when
they should move, and when their ground moves.

#### BodySystem

**Header:** `Pillar/ECS/Systems/BodySystem.h`

```cpp
Pillar::BodySystem bodies(&physics);
bodies.OnAttach(&scene);

// In the game loop. What the game does to bones itself, such as breathing, comes before the physics.
physics.OnUpdate(deltaTime);
creatures.OnUpdate(deltaTime);
bodies.OnUpdate(deltaTime);
```

| Function | What it does |
|---|---|
| `GetNeck(head)` | Whether the head glides or is still, whether it has arrived where it should look from, how sharply its neck is bent, and where it is |
| `GetArm(hand)` | Whether it touches something, and what. Whether it is where it should be, or too short for that. Whether it is off. Where its palm is |
| `GetStats` | How many necks, arms and soft parts there are, and how long it all took |

It only bends bones. Nothing that it moves pushes anything. A giant with 8 legs, 6 arms that feel around, a neck of
12 bones and 20 soft parts takes 0.04 ms, and that includes its legs. `GiantSpeed` in the tests measures it.

#### MotionSystem

**Header:** `Pillar/ECS/Systems/MotionSystem.h`

```cpp
Pillar::MotionSystem motions;
motions.OnAttach(&scene);

// In the game loop, after the physics, so that feet find the ground where the character is now
physics.OnUpdate(deltaTime);
motions.OnUpdate(deltaTime);
```

| Function | What it does |
|---|---|
| `GetTime`, `HasEnded` | How far the `MotionID` of an animator has played, and whether it is at its end |
| `GetTravel` | How far the motion wanted to carry the object in the last update |
| `GetBones` | The objects that an animator moves, parents before children |
| `GetWantedPose(scene, bone)` | Where the motion wants a bone, relative to its parent |
| `Preview` | Plays one animator for a single picture, and tells you how to put everything back. For editors |
| `GetStats` | How many animators and bones there were, and how long it took |

A bone with a dynamic `Rigidbody3DComponent` belongs to the physics, so the motion doesn't move it.
`GetWantedPose` still says where it should be, for muscles that pull it there. When the body is gone, the
bone goes back to its motion from wherever it is.

On a laptop (i5-12450HX, RTX 4050), 1,000 people with 21 bones each take 0.4 ms, or 1.4 ms with their feet on
the ground. Drawing them with shadows in 1920 x 1080 takes the processor 1.8 ms and the graphics card 1.7 ms;
the same people without bones take 1.2 and 1.6 ms. `MotionSpeed` in the tests measures it on your computer.

#### PersonSystem

**Header:** `Pillar/ECS/Systems/PersonSystem.h`

```cpp
Pillar::PersonSystem people(&physics);
people.OnAttach(&scene);

// In the game loop, in this order
people.OnUpdate(deltaTime);
physics.OnUpdate(deltaTime);
motions.OnUpdate(deltaTime);

people.Hit(guard, direction * 90.0f, point);  // A punch
```

| Function | What it does |
|---|---|
| `Hit(person, impulse, point)` | A punch, a kick or a bullet: mass times speed. 75 changes the speed of a usual person by one metre per second. The part closest to the point feels it |
| `MakeReal(person)` | Lets the real body take over, even if nothing has happened |
| `FindClosestPart(person, point)` | The bone that was hit |
| `GetVelocity(person)`, `HasBrain(person)` | About one of them |
| `GetStats` | How many there are, how many have a real body right now, and how long it took |

Whatever the physics moves counts as a hit by itself: thrown balls, falling crates, swinging bags, cars and
people who run into each other. What they walk into themselves doesn't, and neither does what they can step over.

#### Building creatures

**Header:** `Pillar/Creatures/CreatureMaker.h`

| Function | What it does |
|---|---|
| `MakeCreature(scene, shape, position, look)` | A complete `Spider`, `Crab`, `Dog` or `Strider` out of ordinary objects, to use or to change |
| `AddCreatureLeg(body, joints, thickness, look, depth)` | Gives any body a leg with joints at these places. Returns the foot |
| `FindFeet(creature)` | All of its objects with a `LegComponent`, from front to back and from left to right |

#### Training a brain

**Headers:** `Pillar/Creatures/WalkingSchool.h`, `Pillar/Brains/Brain.h`

```cpp
Pillar::WalkingSchool school(spider);          // Copies it 512 times, into a world of its own
if (school.GetProblem().empty())
    while (school.GetReport().Lessons < 900)
        school.TeachLesson();                  // About a second each
school.GetBrain()->Save("assets/brains/spider.brain");
```

`GetReport` tells the score, how often a pupil falls in a minute, and how far their speed is off. `StartFrom`
goes on with an older brain. For the first ten lessons it then only looks on (`TrainingSettings::Settling`), so that it
forgets nothing. `Examine` lets them walk without learning, also without a brain, to compare.
`SchoolSettings` sets the number of pupils, how many of them miss a leg, the bumps and the pushes.

A brain belongs to one kind of body: the same number of legs, and roughly the same build. `Brain::Purpose`
says which. One that doesn't fit is refused with a line in the log, and the creature walks without it.

The editor's Creature Workshop and the program `TrainBrain` do the same without any code:

```powershell
.\scripts\Train-Brain.cmd spider --lessons 900   # Also crab, dog, strider, or a .prefab.json file
.\scripts\Train-Brain.cmd person                 # Keeps people on their feet. Takes several hours
.\scripts\Train-Brain.cmd matriarch              # The giant of The Brood. About an hour
.\scripts\View-Training.cmd                      # Watch them get better in the meantime
```

`PersonSchool` (`Pillar/Creatures/PersonSchool.h`) does the same for people. Its pupils have to copy the motions
with their muscles while they get pushed from all sides. Each direction has its own difficulty, so they practise most
what they are bad at. `TryShoves` tells how many catch themselves, for each direction. You rarely need the school,
because `Sandbox/assets/brains/person.brain` works for people of all sizes and with motions of their own.

If one of your motions is difficult to balance, such as sneaking or a dance, let the brain practise it. It keeps what
it knows. Give it about half an hour:

```powershell
.\scripts\Train-Brain.cmd person --from Sandbox/assets/brains/person.brain --hardness 1 --motions models/Person/Crouch.motion+models/Thief/Sneak.motion
```

In code, they go into `PersonSchoolSettings::Exercises`, each with its speed (`Motion::GetMoveSpeed`).

`BrainTrainer` (`Pillar/Brains/BrainTrainer.h`) is the part that learns. It knows nothing about walking, so
it can teach a brain other things too: give it what is seen, do what it chooses, and tell it how good that was.

### Ways

**Header:** `Pillar/Ways/WayMap.h`

`WayMap` feels a scene once from above, with everything that has a collider. Then it finds ways in a fraction of a
millisecond: along streets, through rooms, up stairs, and over roofs for those who climb.

```cpp
Pillar::WayMapSettings child;
child.Low = { -20.0f, -1.0f, -20.0f }; // The box that the map covers
child.High = { 20.0f, 8.0f, 20.0f };
child.Radius = 0.3f;                   // How much room it needs to each side
child.Height = 1.2f;                   // And above the ground

Pillar::WayMap map;
map.Build(physics, child); // After the scene's first update. A street takes a few tenths of a second.
for (const glm::vec3& corner : map.Find(from, to))
    ...
```

| Function | What it does |
|---|---|
| `Find(from, to)` | The corners of the shortest way, or nothing if there is none. A function can make places cost more, so that somebody avoids the light |
| `FindNearest(place)` | The nearest place to stand |
| `FindAround(place, distance)` | All places that are so near on foot, for choosing where to look or to hide |
| `IsStraight(from, to)` | Whether nothing is in between |
| `Mark(low, high, cost)` | Changes a box: 1 is as usual, 5 is avoided, and below 0 nobody gets through |

- It doesn't notice when the scene changes. Use `Mark` for doors.
- Each kind of creature needs a map of its own, because they differ in size. With `StepUp` = 10, a giant finds its way
  over houses. `OnlyTop` is for giants too: they step on things and never under them.
- `Mask` and `Ignored` say what doesn't count, such as doors, glass and whoever walks.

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

// Dull and a little quieter, as if a wall were in between. 1 is a thick one
source->SetMuffled(0.6f);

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
auto brain = assets.GetBrain(brainID);
auto motion = assets.GetMotion(motionID);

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
- Works for textures and meshes. Materials, animations and motions are small and load at once, and their textures follow in the background. Sounds are not included.
- Opening a scene or a prefab does this by itself for everything in the file.

| Situation | What happens |
|---|---|
| ID is none (`AssetID()`) | Null, nothing logged |
| Texture is missing or broken | Pink checkerboard, logged once with its ID |
| Sound, animation or motion is missing or broken | Null, logged once with its ID |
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

A glTF 2.0 model (`.glb` or `.gltf`, which Blender exports) becomes ordinary assets in a folder of your choice: a `.mesh` file per mesh, the image files as they were, a `.material.json` per material, a `.motion` file per animation, and a `.prefab.json` with one object per part of the model. The editor does this with **File > Import 3D Model**.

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

Bones come along as ordinary objects, and meshes bend with them. A vertex can follow four bones, so of more only the strongest four stay. Motions get evenly spaced times, at least 30 in a second, and import measures how fast a character walks with each of them (`Motion::GetMoveSpeed`).

Occlusion is read if it is the red of the metallic-roughness texture, which is how most programs export it. `KHR_materials_diffuse_transmission` sets `Translucency` and its colour, and `KHR_materials_volume` sets its depth (`attenuationDistance`). Without a `thicknessFactor`, the thing is thin, as glTF says. For what glTF has no name for, a material's `extras` can hold the settings of a `.material.json` file, such as `"extras": { "translucency": 0.6, "translucencyColor": [1, 0.4, 0.25], "translucencyDepth": 0.4 }`. They win over the rest.

Shape keys, vertex colours, cameras and other occlusion textures are left out, with a warning for each. Files that need Draco or meshopt compression are refused: export them without it. A model can only load files from its own folder.

### Mesh files

**Headers:** `Pillar/Assets/MeshOptimizer.h`, `Pillar/Assets/MeshFile.h`

```cpp
// Fewer vertices, a better order for the GPU, and simpler levels for far away
const Pillar::MeshData mesh = Pillar::OptimizeMesh(vertices, indices);
Pillar::SaveMesh(path, mesh);

const Pillar::MeshData loaded = Pillar::LoadMesh(path);  // Logged and not IsValid() if damaged
```

A mesh with bones takes its `MeshSkin` as the last argument, with one entry for each vertex.

### Motion files

**Headers:** `Pillar/Motions/Motion.h`, `Pillar/Assets/MotionFile.h`

A `Motion` says how bones lie at evenly spaced times. It knows them only by name.

```cpp
Pillar::MotionSource source;
source.FrameCount = 31;                     // One second, at 30 frames per second
source.Bones.push_back({ "Head" });
for (uint32_t i = 0; i < source.FrameCount; ++i)
    source.Bones[0].Rotations.push_back(glm::angleAxis(0.3f * std::sin(i * 0.2094f), glm::vec3(0, 1, 0)));

const auto motion = Pillar::Motion::Create(source); // Null if the lists don't fit
Pillar::MotionFile::Save("assets/motions/LookAround.motion", *motion);

std::vector<Pillar::TransformComponent> pose(motion->GetBones().size());
motion->Sample(0.5f, pose.data());          // How the bones lie after half a second
```

A turn takes 6 bytes per frame and is off by less than 0.01 degrees. What never changes is stored once. A
round of walking with 21 bones takes 4 KB.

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
| | `MeshRendererComponent` | MeshID, MaterialIDs, CastsShadow |
| | `CameraComponent` | OrthographicSize, Primary, Finish, Corners, Mirrors, Beams |
| | `LampComponent` | Shape, Color, Intensity, Range, Size, InnerAngle, OuterAngle, CastsShadows, ShadowStart, InAir |
| | `WetnessComponent` | Amount, Puddles, PuddleSize |
| | `Light2DComponent` | Color, Intensity, Radius, CastShadows |
| | `ShadowCaster2DComponent` | Points, Closed |
| **Physics** | `RigidbodyComponent` | BodyType, FixedRotation, GravityScale |
| | `ColliderComponent` | Type, Radius/HalfExtents, Density, IsSensor |
| | `TouchComponent` | OnBegin, OnEnd, Touching |
| | `VelocityComponent` | Velocity, AngularVelocity |
| | `Rigidbody3DComponent` | Type, Mass, LockPosition, LockRotation |
| | `Collider3DComponent` | Type, HalfExtents, Radius, Height, MeshID, IsSensor |
| | `JointComponent` | Type, Motor, Target, Strength |
| **Characters** | `CharacterComponent` | Move, Jump, StepHeight, MaxSlope, IsOnGround |
| | `AnimatorComponent` | MotionID, BySpeed, MoveSpeed, Layers |
| | `FeetComponent` | Feet, Reach, Share |
| | `PersonComponent` | BrainID, HitAt, IsLimp, State |
| **Creatures** | `CreatureComponent` | Move, Turn, IsLimp, Height, Spread |
| | `NeckComponent` | Looks, LookAt, Reach, Roll |
| | `ArmComponent` | Mode (also Off), Target, TargetUUID |
| | `SoftComponent` | Firmness, Bounce, Limit |
| | `LegComponent` | Rhythm, LiesFlat, Thickness, IsFree, Holds |
| | `MuscleComponent` | BrainID, Strength |
| **Gameplay** | `ParticleEmitterComponent` | EmissionRate, Shape, Speed, Lifetime |
| | `BulletComponent` | Damage, Speed, Lifetime |
| | `XPGemComponent` | Value |
| **Audio** | `AudioSourceComponent` | AudioFile, Volume, Loop, Is3D |
| | `AudioListenerComponent` | (marker component) |

### All Systems

| System | Processes | Description |
|--------|-----------|-------------|
| `PhysicsSystem` | Rigidbody, Collider, Transform, and the 3D ones | Physics for flat and 3D objects |
| `VelocityIntegrationSystem` | Velocity, Transform | Simple movement without physics |
| `WorldTransformSystem` | Transform, Hierarchy | Work out all world matrices, parents first |
| `AnimationSystem` | Animation, Sprite | Animation playback |
| `MotionSystem` | Animator, Feet | Moves the bones of characters |
| `PersonSystem` | Person, Animator, Character | Real bodies for people who are hit |
| `CreatureSystem` | Creature, Leg, Muscle | Creatures that find their own steps |
| `BodySystem` | Neck, Arm, Soft | Still heads, feeling hands and swinging bellies |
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
