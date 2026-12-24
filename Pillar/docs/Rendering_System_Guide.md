# Pillar Engine - Rendering System Guide

A comprehensive guide to the Pillar Engine's 2D rendering system, covering architecture, features, and best practices.

---

## Table of Contents

1. [Overview](#overview)
2. [Architecture](#architecture)
3. [Getting Started](#getting-started)
4. [Basic Rendering](#basic-rendering)
5. [Texture Atlas System](#texture-atlas-system)
6. [Batch Rendering](#batch-rendering)
7. [Post-Processing Effects](#post-processing-effects)
8. [Render Queue System](#render-queue-system)
9. [Shader Management](#shader-management)
10. [Debug Rendering](#debug-rendering)
11. [Performance Optimization](#performance-optimization)
12. [Best Practices](#best-practices)
13. [Common Issues & Solutions](#common-issues--solutions)
14. [API Reference](#api-reference)

---

## Overview

Pillar Engine features a high-performance 2D rendering system with OpenGL and [optional Vulkan](../../docs/API_REFERENCE.md#vulkan-backend) backends.

- **Batch Rendering**: Minimizes draw calls by drawing many quads, with mixed textures, at once
- **Texture Atlas Support**: Pack multiple sprites into single textures
- **Post-Processing**: Screen-space effects (grayscale, vignette, chromatic aberration)
- **Render Queue**: Sort and optimize draw commands for efficiency
- **Shader Management**: Hot-reloadable shaders with caching
- **Debug Drawing**: Primitives for visualization (lines, rectangles, circles)

**Performance Targets:**
- 50,000+ quads at 60 FPS
- 1-5 draw calls per frame (with proper batching)
- Sub-millisecond frame times for simple scenes

---

## Architecture

### Rendering Layers

```
┌─────────────────────────────────────────┐
│          User Code (Game Layer)         │
│  Renderer2D::DrawQuad(), DrawSprite()   │
└──────────────────┬──────────────────────┘
                   │
┌──────────────────▼──────────────────────┐
│         Renderer2D (Public API)         │
│  High-level batch renderer interface    │
└──────────────────┬──────────────────────┘
                   │
┌──────────────────▼──────────────────────┐
│      BatchRenderer2D (Engine)           │
│  Accumulates quads, records draws       │
└──────────────────┬──────────────────────┘
                   │
┌──────────────────▼──────────────────────┐
│   Pipeline / CommandList (Abstraction)  │
│  Commands bind resources inside a pass  │
└──────────────────┬──────────────────────┘
                   │
┌──────────────────▼──────────────────────┐
│    GraphicsDevice (resource creation)   │
│             GraphicsDevice              │
└──────────────────┬──────────────────────┘
                   │
┌──────────────────▼──────────────────────┐
│        OpenGL or Vulkan driver          │
└─────────────────────────────────────────┘
```

### Key Components

- **Renderer2D**: Static API for 2D drawing commands
- **BatchRenderer2D**: Backend-neutral batch renderer; records into a `CommandList` with a fixed `Pipeline` (alpha blend, no depth)
- **Pipeline / CommandList**: Vulkan-shaped backend abstraction; only `Platform/` code talks to the graphics API
- **TextureAtlas**: Manages sprite sheets and sub-textures
- **ShaderLibrary**: Loads and caches shaders
- **PostProcessStack**: Chains post-processing effects
- **RenderQueue**: Sorts and optimizes draw commands

---

## Getting Started

### Initialization

The application initializes the renderer before attaching game layers.

```cpp
#include "Pillar/Renderer/Renderer2D.h"

class MyGameLayer : public Pillar::Layer
{
public:
    void OnAttach() override
    {
        // Renderer2D is already initialized by Application
        // Just create your camera
        m_Camera = Pillar::OrthographicCamera(-10.0f, 10.0f, -10.0f, 10.0f);
    }
    
private:
    Pillar::OrthographicCamera m_Camera;
};
```

`Renderer::Init(window)` creates a `GraphicsDevice` with its window swapchain, then initializes `Renderer2D` and `Lighting2D`.
`Application` selects the backend from `WindowProps::API` before creating the window.
The renderer acquires the window at `BeginFrame()`, submits completed command lists in order
and presents at `EndFrame()`. An explicit offscreen main target skips acquisition and presentation.
Resource factories such as `Texture2D::Create()` and `Shader::Create()` use that device.
`Renderer::GetDevice()` gives low-level code a borrowed pointer for the renderer lifetime.

### How Vulkan frames overlap

Each frame, the CPU records commands for the GPU. A frame slot holds the command buffers
and dynamic buffer ranges for one submission. A **fence** is the signal
from the GPU that it has finished using that slot.

| Frame | CPU prepares | What needs to finish first |
|---|---|---|
| 1 | Slot A | Nothing from an earlier frame |
| 2 | Slot B | Frame 1 can still be drawing |
| 3 | Slot A | Frame 1 must have finished |
| 4 | Slot B | Frame 2 must have finished |

This is why the camera can move in frame 2 while frame 1 still reads its old position.
The two slots use separate ranges of the uniform buffer. When you release a texture or
resize a framebuffer, Pillar keeps the old GPU objects until the last frame using them finishes.
Swapchain images have their own presentation semaphores because the window system can
return images in a different order from the frame slots.

**Where pixels go.** Vulkan Memory Allocator gives small buffers and images space
inside larger memory blocks. The CPU copies a new texture into temporary, CPU-accessible
memory called a staging buffer. Small uploads share a 4 MiB page. At submission the GPU
copies the pixels into the texture before sampling it. A barrier makes the copied data
visible to the shader. If a texture changes after a draw has already bound it in the same
frame, that draw keeps the old image and the next binding sees the new one.

**Descriptor sets.** A descriptor set tells a shader which textures and buffers to read. Pillar
keeps the ones it has built and binds the same one again when the same resources come back.
Resources are compared by a number that is never used twice, so a new texture cannot pick up the
set of a destroyed one. Sets that were not bound for eight frames can be refilled with other contents.

**Waiting for the window.** The GPU can start on a frame before the window's next image is free.
Only writing pixels has to wait for that image.

**When waiting is useful.** Normal drawing can run ahead by two slots. Reading pixels
back to the CPU, rebuilding the swapchain and shutting down require synchronization.
Calling `WaitIdle()` after every frame would remove the overlap.

### Shutdown

Renderer shutdown is handled automatically:

```cpp
// Called automatically in Application::~Application():
// shuts down Lighting2D and Renderer2D, then destroys the backend
Pillar::Renderer::Shutdown();
```

---

## Basic Rendering

### Drawing Colored Quads

```cpp
void MyGameLayer::OnUpdate(float dt)
{
    // The clear color is part of the explicit scene render pass.
    Pillar::Renderer2D::BeginScene(m_Camera, { 0.1f, 0.1f, 0.1f, 1.0f });
    
    // Draw a red square at (0, 0) with size (1, 1)
    Pillar::Renderer2D::DrawQuad(
        { 0.0f, 0.0f },        // Position (2D)
        { 1.0f, 1.0f },        // Size
        { 1.0f, 0.0f, 0.0f, 1.0f }  // Color (RGBA)
    );
    
    // Draw a blue square at (2, 0) with Z-depth
    Pillar::Renderer2D::DrawQuad(
        { 2.0f, 0.0f, 0.5f },  // Position (3D with Z-depth)
        { 1.0f, 1.0f },        // Size
        { 0.0f, 0.0f, 1.0f, 1.0f }  // Color
    );
    
    // End scene (flushes batches)
    Pillar::Renderer2D::EndScene();
}
```

### Drawing Textured Quads

```cpp
// In OnAttach()
m_Texture = Pillar::Texture2D::Create("player.png");

// In OnUpdate()
Pillar::Renderer2D::BeginScene(m_Camera);

// Draw textured quad (white tint = no color modification)
Pillar::Renderer2D::DrawQuad(
    { 0.0f, 0.0f },
    { 1.0f, 1.0f },
    m_Texture
);

// Draw textured quad with red tint
Pillar::Renderer2D::DrawQuad(
    { 2.0f, 0.0f },
    { 1.0f, 1.0f },
    { 1.0f, 0.0f, 0.0f, 1.0f },  // Red tint
    m_Texture
);

Pillar::Renderer2D::EndScene();
```

Colors use 8 bits per channel, and values outside 0 to 1 are clamped. See
[Textures](../../docs/API_REFERENCE.md#textures) for smooth enlarging, mipmaps and anisotropic filtering.

### Rotated Quads

```cpp
// Rotation in radians
float rotation = glm::radians(45.0f);

Pillar::Renderer2D::DrawRotatedQuad(
    { 0.0f, 0.0f },
    { 1.0f, 1.0f },
    rotation,
    { 1.0f, 1.0f, 1.0f, 1.0f }  // White
);

// With texture
Pillar::Renderer2D::DrawRotatedQuad(
    { 2.0f, 0.0f },
    { 1.0f, 1.0f },
    rotation,
    { 1.0f, 1.0f, 1.0f, 1.0f },
    m_Texture
);
```

### Custom UV Coordinates

For texture sub-regions or flipping:

```cpp
// Draw bottom-left quarter of texture
Pillar::Renderer2D::DrawQuad(
    { 0.0f, 0.0f, 0.0f },
    { 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f },
    m_Texture,
    { 0.0f, 0.0f },  // UV min (bottom-left)
    { 0.5f, 0.5f },  // UV max (half-way)
    false,           // flipX
    false            // flipY
);

// Flip texture horizontally
Pillar::Renderer2D::DrawQuad(
    { 2.0f, 0.0f, 0.0f },
    { 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f },
    m_Texture,
    { 0.0f, 0.0f },
    { 1.0f, 1.0f },
    true,            // flipX = true
    false
);
```

---

## Texture Atlas System

### What is a Texture Atlas?

A texture atlas (sprite sheet) packs multiple sprites into a single texture to reduce draw calls and texture switches.

**Benefits:**
- **Performance**: 100 sprites from 1 atlas = 1 texture bind vs 100 separate textures = 100 binds
- **Memory**: Better GPU memory utilization
- **Batching**: All sprites from atlas can be batched together

### Creating an Atlas from Grid

For uniformly-sized sprites in a grid:

```cpp
// Create atlas from texture
auto atlas = Pillar::TextureAtlas::Create("spritesheet.png");

// Define grid layout: 8 columns, 4 rows, each cell 32x32 pixels
atlas->LoadFromGrid(
    8,      // columns
    4,      // rows
    32.0f,  // cell width
    32.0f   // cell height
);

// Access sprites by index: "0_0", "1_0", "2_0", etc.
Pillar::Renderer2D::DrawQuad(
    { 0.0f, 0.0f },
    { 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f },
    atlas,
    "0_0"  // First sprite (top-left cell)
);
```

### Creating an Atlas from TexturePacker

For optimally-packed sprites from TexturePacker:

```cpp
// Create atlas
auto atlas = Pillar::TextureAtlas::Create("characters.png");

// Load TexturePacker JSON metadata
atlas->LoadFromTexturePacker("characters.json");

// Draw by sprite name (from original filename)
Pillar::Renderer2D::DrawQuad(
    { 0.0f, 0.0f },
    { 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f },
    atlas,
    "player_idle_01"  // Sprite name
);
```

**TexturePacker JSON Format:**
```json
{
  "frames": {
    "player_idle_01.png": {
      "frame": {"x":0, "y":0, "w":32, "h":32},
      "rotated": false,
      "trimmed": false
    }
  },
  "meta": {
    "size": {"w":512, "h":512}
  }
}
```

### Creating an Atlas from Aseprite

```cpp
auto atlas = Pillar::TextureAtlas::Create("animation.png");
atlas->LoadFromAseprite("animation.json");

// Draw animation frame by name
Pillar::Renderer2D::DrawQuad(
    { 0.0f, 0.0f },
    { 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f },
    atlas,
    "frame_0"
);
```

### Manual SubTexture Creation

For custom layouts:

```cpp
auto atlas = Pillar::TextureAtlas::Create("custom.png");

// Add sub-texture manually
Pillar::SubTexture subTex = Pillar::SubTexture::CreateFromGrid(
    0,     // column
    0,     // row
    64.0f, // cell width
    64.0f, // cell height
    512.0f,// atlas width
    512.0f // atlas height
);

atlas->AddSubTexture("my_sprite", subTex);

// Draw it
Pillar::Renderer2D::DrawQuad(
    { 0.0f, 0.0f },
    { 1.0f, 1.0f },
    { 1.0f, 1.0f, 1.0f, 1.0f },
    atlas,
    "my_sprite"
);
```

### Advanced: Direct SubTexture Usage

For low-level control:

```cpp
auto atlas = Pillar::TextureAtlas::Create("sheet.png");
atlas->LoadFromGrid(4, 4, 32, 32);

// Get sub-texture
auto subTex = atlas->GetSubTexture("1_2");

// Draw with custom transform
Pillar::Renderer2D::DrawQuad(
    { 0.0f, 0.0f, 0.0f },
    { 2.0f, 2.0f },  // Double size
    { 1.0f, 0.5f, 0.5f, 1.0f },  // Pink tint
    atlas->GetTexture(),
    subTex
);
```

---

## Batch Rendering

### How Batching Works

The batch renderer collects quads and draws them together, in submission order:

1. **Accumulation**: `DrawQuad()` appends a quad, with its texture slot, to one ordered list
2. **Flushing**: `EndScene()` uploads the list and issues one draw call

**Example:**
```cpp
DrawQuad(pos1, size, textureA);
DrawQuad(pos2, size, textureB);  // covers quad 1 where they overlap
DrawQuad(pos3, size, textureA);  // covers quads 1 and 2

// Total: 1 draw call
```

### Batch Limits

- **Max Quads per Batch**: 10,000 (configurable in code)
- **Texture array** uses 32 descriptors per batch at set 0, binding 0. Unused elements sample white.
- **Automatic Flush**: When batch is full or texture slots exhausted

### Statistics

Monitor batch efficiency:

```cpp
auto stats = Pillar::Renderer2D::GetStats();

PIL_INFO("Draw Calls: {}", stats.DrawCalls);
PIL_INFO("Quads: {}", stats.QuadCount);
PIL_INFO("Batches: {}", stats.BatchCount);
PIL_INFO("Buffer Uploads: {}", stats.BufferUploads);
PIL_INFO("Batch Efficiency: {:.2f} quads/batch", stats.GetBatchEfficiency());
```

**ImGui Display:**
```cpp
auto stats = Pillar::Renderer2D::GetStats();
ImGui::Text("Draw Calls: %u", stats.DrawCalls);
ImGui::Text("Quads: %u", stats.QuadCount);
ImGui::Text("Batches: %u", stats.BatchCount);
ImGui::Text("Efficiency: %.2f", stats.GetBatchEfficiency());
```

---

## Post-Processing Effects

### Overview

Post-processing effects are screen-space shaders applied to the final rendered image.

**Available Effects:**
- **Grayscale**: Desaturation effect
- **Vignette**: Darkens edges
- **Chromatic Aberration**: Color fringing
- **Grain Gradient**: A grainy print in a few inks
- **Threshold**: Only three colors
- **Bloom**: Glow for bright areas (stubbed - needs implementation)

### Basic Usage

```cpp
#include "Pillar/Renderer/PostProcessing.h"

class MyLayer : public Pillar::Layer
{
public:
    void OnAttach() override
    {
        // Create post-process stack
        m_PostProcessStack = std::make_unique<Pillar::PostProcessStack>();
        m_PostProcessStack->Init(1920, 1080);
        
        // Add effects
        auto vignette = std::make_shared<Pillar::VignetteEffect>();
        vignette->SetRadius(0.7f);
        vignette->SetSoftness(0.5f);
        vignette->SetIntensity(0.6f);
        m_PostProcessStack->AddEffect(vignette);
    }
    
    void OnUpdate(float dt) override
    {
        // Render the scene into m_SceneFramebuffer
        Pillar::RenderPassInfo pass;
        pass.Target = m_SceneFramebuffer.get();
        pass.ClearColor = true;
        Pillar::SceneRenderer::Render(m_Scene, view, pass);

        // Put the effects over it, on the screen
        m_PostProcessStack->Process(m_SceneFramebuffer);
    }
    
private:
    std::unique_ptr<Pillar::PostProcessStack> m_PostProcessStack;
};
```

### Effect Chaining

Multiple effects are applied in sequence:

```cpp
auto grayscale = std::make_shared<Pillar::GrayscaleEffect>();
grayscale->SetIntensity(0.5f);

auto vignette = std::make_shared<Pillar::VignetteEffect>();
vignette->SetRadius(0.7f);

auto chroma = std::make_shared<Pillar::ChromaticAberrationEffect>();
chroma->SetOffset(0.005f);

m_PostProcessStack->AddEffect(grayscale);
m_PostProcessStack->AddEffect(vignette);
m_PostProcessStack->AddEffect(chroma);

// Effects applied in order: Grayscale → Vignette → Chromatic Aberration
```

### Effect Controls

All effects support:

```cpp
effect->SetEnabled(true);      // Enable/disable
effect->SetIntensity(0.8f);    // Blend with original (0.0 - 1.0)
```

**Effect-Specific Parameters:**

**Vignette:**
```cpp
vignette->SetRadius(0.7f);     // Inner radius (0.0 - 1.0)
vignette->SetSoftness(0.5f);   // Edge softness (0.0 - 1.0)
```

**Chromatic Aberration:**
```cpp
chroma->SetOffset(0.005f);     // Color separation amount
```

**Grain Gradient:** replaces each color by the ink that fits its brightness. The grain stays still
when the camera moves, as if it were part of the paper.
```cpp
Pillar::GrainGradientPalette inks;        // Seven, from dark to bright
inks.Stops[0] = { 0.0f, 0.0f, 0.1f };
print->SetPalette(inks);
print->SetGrain(0.76f);                   // 0.0 - 1.0
print->SetGrainSize(1.0f);                // In pixels, 1 - 8
print->SetExposure(1.0f);                 // Brighter or darker before the inks are chosen
```

**Threshold:** after a grain gradient, its borders are rough. On its own, they are sharp.
```cpp
threshold->SetThresholds(0.18f, 0.45f);   // The brightness where the middle color starts and ends
threshold->SetPalette({ dark, middle, bright });
```

### Performance Considerations

- Each effect adds ~0.5-2ms per frame at 1080p
- Limit to 2-3 effects for 60 FPS target
- Reduce resolution for cheaper effects

---

## Render Queue System

### Overview

The render queue sorts and batches draw commands for optimal performance.

**Sorting Strategies:**
- **By Texture**: Minimize texture switches
- **By Depth**: Back-to-front for transparency
- **By Layer**: Coarse ordering (Background → World → UI)

### Basic Usage

```cpp
#include "Pillar/Renderer/RenderQueue.h"
#include <functional>

void RenderScene()
{
    Pillar::RenderQueue queue;
    queue.SetSortMode(Pillar::RenderQueue::SortMode::Texture);
    
    // Submit draw commands
    for (auto& sprite : m_Sprites)
    {
        queue.Submit(
            Pillar::RenderQueue::RenderLayer::World,
            sprite.zIndex,
            static_cast<uint32_t>(std::hash<const Pillar::Texture2D*>{}(sprite.texture.get())),
            [&sprite]() {
                Pillar::Renderer2D::DrawQuad(
                    sprite.position,
                    sprite.size,
                    sprite.color,
                    sprite.texture
                );
            }
        );
    }
    
    // Sort and execute all commands
    queue.Flush();
}
```

### Render Layers

Predefined layers for coarse sorting:

```cpp
enum class RenderLayer
{
    Background = 0,  // Sky, parallax background
    World = 1,       // Game objects
    Particles = 2,   // Particle effects
    UI = 3,          // User interface
    Debug = 4        // Debug overlays
};
```

### Sort Modes

```cpp
enum class SortMode
{
    None,           // No sorting (submission order)
    BackToFront,    // Sort by depth (high to low Z)
    FrontToBack,    // Sort by depth (low to high Z)
    Texture         // Sort by texture ID (minimize switches)
};
```

### Advanced: Custom Sort Keys

```cpp
// Manual sort key construction
uint64_t sortKey = Pillar::RenderQueue::CreateSortKey(
    Pillar::RenderQueue::RenderLayer::World,
    sprite.zIndex,
    static_cast<uint32_t>(std::hash<const Pillar::Texture2D*>{}(sprite.texture.get()))
);

queue.Submit(sortKey, []() { /* draw */ });
```

---

## Shader Management

### ShaderLibrary

The `ShaderLibrary` manages shader loading, caching, and hot-reload.

### Loading Shaders from Files

```cpp
#include "Pillar/Renderer/ShaderLibrary.h"

auto& shaderLib = Pillar::ShaderLibrary::GetInstance();

// Load shader
auto shader = shaderLib.Load(
    "MyShader",
    "shaders/MyShader.vert",
    "shaders/MyShader.frag"
);

Pillar::PipelineSpecification spec;
spec.ShaderProgram = shader;
spec.VertexLayout = { { Pillar::ShaderDataType::Float3, "a_Position" } };
auto pipeline = Pillar::Pipeline::Create(spec);

// Inside a render pass, with a matching PIL_PUSH_CONSTANTS color block
cmd->BindPipeline(*pipeline);
cmd->SetPushConstants(glm::vec4(1.0f, 0.0f, 0.0f, 1.0f));
```

### Loading from Source

```cpp
const char* vertSrc = R"(
    #version 450 core
    layout(location = 0) in vec3 a_Position;
    void main() {
        gl_Position = vec4(a_Position, 1.0);
    }
)";

const char* fragSrc = R"(
    #version 450 core
    layout(location = 0) out vec4 FragColor;
    void main() {
        FragColor = vec4(1.0, 0.0, 0.0, 1.0);
    }
)";

auto shader = shaderLib.LoadFromSource("RedShader", vertSrc, fragSrc);
```

### Hot-Reload

Reload the library entry, then rebuild pipelines that should use the new shader.

```cpp
// Reload single shader
shaderLib.Reload("MyShader");

// Reload all shaders
uint32_t reloadedCount = shaderLib.ReloadAll();
PIL_INFO("Reloaded {} shaders", reloadedCount);
```

**ImGui Hot-Reload Button:**
```cpp
if (ImGui::Button("Reload Shaders"))
{
    auto& shaderLib = Pillar::ShaderLibrary::GetInstance();
    uint32_t count = shaderLib.ReloadAll();
    PIL_INFO("Reloaded {} shaders", count);
}
```

---

## Debug Rendering

### Drawing Lines

```cpp
Pillar::Renderer2D::DrawLine(
    { 0.0f, 0.0f, 0.0f },        // Start point
    { 1.0f, 1.0f, 0.0f },        // End point
    { 1.0f, 0.0f, 0.0f, 1.0f }   // Color (red)
);
```

### Drawing Rectangles

```cpp
// Filled rectangle
Pillar::Renderer2D::DrawRect(
    { 0.0f, 0.0f },
    { 2.0f, 1.0f },
    { 0.0f, 1.0f, 0.0f, 1.0f }  // Green
);

// Outlined rectangle
Pillar::Renderer2D::DrawRectOutline(
    { 3.0f, 0.0f },
    { 2.0f, 1.0f },
    { 1.0f, 1.0f, 0.0f, 1.0f }  // Yellow
);
```

### Drawing Circles

```cpp
// Filled circle
Pillar::Renderer2D::DrawCircle(
    { 0.0f, 0.0f },
    1.0f,  // radius
    { 1.0f, 0.0f, 1.0f, 1.0f }  // Magenta
);

// Outlined circle
Pillar::Renderer2D::DrawCircleOutline(
    { 3.0f, 0.0f },
    1.0f,
    { 0.0f, 1.0f, 1.0f, 1.0f }  // Cyan
);
```

---

## Performance Optimization

### Best Practices

**1. Use Texture Atlases**
- Pack sprites into atlases to reduce texture switches
- One 512x512 atlas can hold 256 32x32 sprites
- Result: 1 draw call instead of 256

**2. Minimize Texture Switches**
- One draw call can mix up to 31 textures, so grouping sprites by texture only helps beyond that

**3. Avoid Frequent State Changes**
- Batch similar objects together
- Change shaders sparingly

**4. Profile with Statistics**
```cpp
auto stats = Pillar::Renderer2D::GetStats();
if (stats.DrawCalls > 10)
{
    PIL_WARN("High draw call count: {}", stats.DrawCalls);
}
```

**5. Use Z-Depth Wisely**
- Z-depth affects sorting in render queue
- Keep Z range small (0.0 - 1.0) for precision

### Performance Targets

- **Good**: < 5 draw calls, < 2ms frame time
- **Acceptable**: < 20 draw calls, < 10ms frame time
- **Poor**: > 50 draw calls, > 15ms frame time

---

## Best Practices

### 1. Let Application Own Renderer Lifetime

```cpp
// In Application constructor (automatic) - initializes backend, Renderer2D and Lighting2D
Pillar::Renderer::Init(*m_Window);
```

### 2. Use BeginScene/EndScene

```cpp
// CORRECT
Pillar::Renderer2D::BeginScene(camera);
// ... draw calls ...
Pillar::Renderer2D::EndScene();

// WRONG - missing BeginScene
Pillar::Renderer2D::DrawQuad(...);  // Won't render!
```

### 3. Clear Screen Before Rendering

```cpp
Pillar::Renderer2D::BeginScene(camera, { 0.1f, 0.1f, 0.1f, 1.0f });
// Draw...
Pillar::Renderer2D::EndScene();
```

### 4. Check for Null Textures

```cpp
if (texture)
{
    Pillar::Renderer2D::DrawQuad(pos, size, texture);
}
else
{
    // Fallback to colored quad
    Pillar::Renderer2D::DrawQuad(pos, size, { 1.0f, 0.0f, 1.0f, 1.0f });
}
```

### 5. Use AssetManager for Paths

```cpp
// CORRECT - automatically resolves paths
auto texture = Pillar::Texture2D::Create("player.png");

// WRONG - hardcoded path may not work in distribution
auto texture = Pillar::Texture2D::Create("C:/dev/MyGame/assets/player.png");
```

### 6. Cache Resources

```cpp
// GOOD - load once in OnAttach()
void OnAttach() override
{
    m_PlayerTexture = Pillar::Texture2D::Create("player.png");
}

// BAD - loading every frame
void OnUpdate(float dt) override
{
    auto texture = Pillar::Texture2D::Create("player.png");  // Slow!
    Pillar::Renderer2D::DrawQuad(pos, size, texture);
}
```

### 7. Monitor Statistics in Debug Builds

```cpp
#ifdef PIL_DEBUG
    auto stats = Pillar::Renderer2D::GetStats();
    ImGui::Text("Draw Calls: %u", stats.DrawCalls);
    ImGui::Text("Quads: %u", stats.QuadCount);
#endif
```

---

## Common Issues & Solutions

### Issue: Nothing Renders

**Symptoms:**
- Black screen
- Draw calls execute but nothing visible

**Solutions:**
1. Check if `BeginScene()` was called:
   ```cpp
   Pillar::Renderer2D::BeginScene(camera);
   ```

2. Verify camera settings:
   ```cpp
   // Check camera bounds
   auto camera = Pillar::OrthographicCamera(-10.0f, 10.0f, -10.0f, 10.0f);
   ```

3. Ensure colors are visible (not transparent):
   ```cpp
   // Alpha channel must be > 0
   Pillar::Renderer2D::DrawQuad(pos, size, { 1.0f, 0.0f, 0.0f, 1.0f });
   ```

4. Check the scene pass clear color (it might match the quad color):
   ```cpp
   Pillar::Renderer2D::BeginScene(camera, { 0.0f, 0.0f, 0.0f, 1.0f });
   ```

### Issue: Texture Not Loading

**Symptoms:**
- White or magenta quad instead of texture
- Error: "Failed to load texture"

**Solutions:**
1. Verify file path:
   ```cpp
   PIL_INFO("Attempting to load: {}", path);
   auto texture = Pillar::Texture2D::Create(path);
   ```

2. Check file format (supported: PNG, JPG, BMP, TGA):
   ```cpp
   // Use PNG for best compatibility
   auto texture = Pillar::Texture2D::Create("sprite.png");
   ```

3. Ensure file exists in assets folder:
   ```
   MyGame/
   ├── bin/Debug-x64/MyGame/
   │   └── assets/
   │       └── textures/
   │           └── sprite.png  ← File must be here for distribution
   └── assets/
       └── textures/
           └── sprite.png  ← Or here for development
   ```

### Issue: Poor Performance

**Symptoms:**
- Low FPS
- High draw call count
- Frame stuttering

**Solutions:**
1. Check statistics:
   ```cpp
   auto stats = Pillar::Renderer2D::GetStats();
   PIL_INFO("Draw Calls: {}", stats.DrawCalls);  // Should be < 10
   PIL_INFO("Buffer Uploads: {}", stats.BufferUploads);  // Should be low
   ```

2. Use texture atlases:
   ```cpp
   // Before: 100 separate textures = 4 or more draw calls
   // After: 1 atlas with 100 sprites = 1-2 draw calls
   ```

3. Avoid unneeded `Renderer2D::Flush()` calls. Each one starts another draw call, and draw order is kept without them.

4. Profile post-processing:
   ```cpp
   // Disable effects temporarily to check impact
   effect->SetEnabled(false);
   ```

### Issue: Sprites Draw in Wrong Order

**Symptoms:**
- Sprites appear behind when they should be in front
- Z-fighting or flickering

**Solutions:**
1. Submit back to front. Later quads cover earlier ones; the Z value does not reorder them:
   ```cpp
   // Background first
   Pillar::Renderer2D::DrawQuad({ 0.0f, 0.0f, 0.0f }, size, bgTexture);
   
   // Then the player
   Pillar::Renderer2D::DrawQuad({ 0.0f, 0.0f, 0.5f }, size, playerTexture);
   
   // UI last
   Pillar::Renderer2D::DrawQuad({ 0.0f, 0.0f, 1.0f }, size, uiTexture);
   ```

2. Use render queue with depth sorting:
   ```cpp
   queue.SetSortMode(RenderQueue::SortMode::BackToFront);
   ```

3. Use render layers:
   ```cpp
   queue.Submit(RenderQueue::RenderLayer::Background, ...);
   queue.Submit(RenderQueue::RenderLayer::World, ...);
   queue.Submit(RenderQueue::RenderLayer::UI, ...);
   ```

---

## API Reference

### Renderer2D

**Initialization:**
- `static void Init()` - Initialize renderer (called automatically)
- `static void Shutdown()` - Clean up renderer (called automatically)

**Scene Management:**
- `static void BeginScene(const OrthographicCamera& camera)` - Start rendering frame
- `static void BeginScene(const glm::mat4& viewProjection, const RenderPassInfo& pass = {})` - Same with any other camera
- `static void EndScene()` - End frame and flush batches

**Drawing - Colored Quads:**
- `DrawQuad(vec2 pos, vec2 size, vec4 color)`
- `DrawQuad(vec3 pos, vec2 size, vec4 color)`
- `DrawRotatedQuad(vec2 pos, vec2 size, float rot, vec4 color)`
- `DrawRotatedQuad(vec3 pos, vec2 size, float rot, vec4 color)`

**Drawing - Textured Quads:**
- `DrawQuad(vec2 pos, vec2 size, Texture2D)`
- `DrawQuad(vec3 pos, vec2 size, Texture2D)`
- `DrawQuad(vec3 pos, vec2 size, vec4 color, Texture2D, vec2 uvMin, vec2 uvMax, bool flipX, bool flipY)`
- `DrawRotatedQuad(vec2 pos, vec2 size, float rot, vec4 color, Texture2D)`
- `DrawRotatedQuad(vec3 pos, vec2 size, float rot, vec4 color, Texture2D, vec2 uvMin, vec2 uvMax, bool flipX, bool flipY)`

**Drawing - Texture Atlas:**
- `DrawQuad(vec2 pos, vec2 size, vec4 color, TextureAtlas, string spriteName)`
- `DrawQuad(vec3 pos, vec2 size, vec4 color, TextureAtlas, string spriteName)`
- `DrawRotatedQuad(vec2 pos, vec2 size, float rot, vec4 color, TextureAtlas, string spriteName)`
- `DrawRotatedQuad(vec3 pos, vec2 size, float rot, vec4 color, TextureAtlas, string spriteName)`
- `DrawQuad(vec3 pos, vec2 size, vec4 color, Texture2D, SubTexture)`
- `DrawRotatedQuad(vec3 pos, vec2 size, float rot, vec4 color, Texture2D, SubTexture)`

**Statistics:**
- `static Renderer2DStats GetStats()` - Get rendering statistics

### TextureAtlas

**Creation:**
- `static shared_ptr<TextureAtlas> Create(const string& path)` - Load from file
- `static shared_ptr<TextureAtlas> Create(shared_ptr<Texture2D> texture)` - From existing texture

**Loading:**
- `void LoadFromGrid(int cols, int rows, float cellW, float cellH)` - Uniform grid
- `void LoadFromTexturePacker(const string& jsonPath)` - TexturePacker JSON
- `void LoadFromAseprite(const string& jsonPath)` - Aseprite JSON

**Management:**
- `void AddSubTexture(const string& name, const SubTexture& sub)` - Add manually
- `SubTexture GetSubTexture(const string& name)` - Retrieve by name
- `bool HasSubTexture(const string& name)` - Check existence
- `bool RemoveSubTexture(const string& name)` - Remove by name

**Access:**
- `shared_ptr<Texture2D> GetTexture()` - Get underlying texture
- `const unordered_map<string, SubTexture>& GetSubTextures()` - Get all

### PostProcessStack

**Initialization:**
- `void Init(uint32_t width, uint32_t height)` - Initialize framebuffers
- `void Shutdown()` - Clean up resources

**Effect Management:**
- `void AddEffect(shared_ptr<PostProcessEffect> effect)` - Add effect to chain
- `void RemoveEffect(shared_ptr<PostProcessEffect> effect)` - Remove effect
- `void ClearEffects()` - Remove all effects

**Rendering:**
- `void Process(const shared_ptr<Framebuffer>& input)` - Apply all enabled effects to a framebuffer's color attachment and draw the result to the screen. The input may have any size

**Control:**
- `void SetEnabled(bool enabled)` - Enable/disable entire stack
- `bool IsEnabled()` - Check if enabled

### ShaderLibrary

**Singleton:**
- `static ShaderLibrary& GetInstance()` - Get singleton instance

**Loading:**
- `shared_ptr<Shader> Load(const string& name, const string& vertPath, const string& fragPath)` - Load from files
- `shared_ptr<Shader> LoadFromSource(const string& name, const string& vertSrc, const string& fragSrc)` - Load from strings
- `void Add(const string& name, shared_ptr<Shader> shader)` - Add existing shader

**Access:**
- `shared_ptr<Shader> Get(const string& name)` - Get shader by name
- `bool Exists(const string& name)` - Check if shader exists

**Hot-Reload:**
- `bool Reload(const string& name)` - Reload single shader
- `uint32_t ReloadAll()` - Reload all shaders (returns count)

---

## Conclusion

The Pillar Engine rendering system provides a powerful and flexible 2D rendering pipeline. By following this guide and the best practices outlined, you can create high-performance 2D games with modern rendering features.

**Key Takeaways:**
- Use texture atlases for better performance
- Monitor statistics to identify bottlenecks
- Leverage batch rendering for draw call reduction
- Use post-processing for visual polish
- Profile and optimize based on measurements

For more information, see:
- [User's Guide](../../docs/USERS_GUIDE.md)
- [API Reference (Pillar.h)](../src/Pillar.h)

---

*Last Updated: January 11, 2026*
