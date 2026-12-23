# Batch Renderer 2D - Usage Guide

**Version:** 1.0  
**Date:** December 8, 2025  

---

## Overview

The Batch Renderer 2D is a high-performance GPU-accelerated rendering system that dramatically reduces draw calls by batching multiple quads into single GPU submissions. It replaces the immediate-mode Renderer2D with a batching system that can handle 10,000 quads per draw call.

**Performance Gain:** 100-10,000x reduction in draw calls depending on scene complexity.

### Key Specifications

| Metric | Value |
|--------|-------|
| Max Quads Per Batch | 10,000 |
| Max Texture Slots | 32 descriptors per batch |
| Supported Primitives | Quads (textured & colored) |
| Rotation Support | ✅ Yes |
| Z-Ordering | ✅ Yes (textured quads only) |
| Sprite Sheets | ✅ Yes (via texture coordinates) |

---

## Quick Start

### Basic Usage

```cpp
#include "Pillar/Renderer/Renderer2D.h"

// In OnUpdate(float dt), within the Application-managed frame
Renderer2D::BeginScene(camera, {0.1f, 0.1f, 0.1f, 1.0f});

// Draw colored quad
Renderer2D::DrawQuad(
    glm::vec2(0, 0),           // position
    glm::vec2(1, 1),           // size
    glm::vec4(1, 0, 0, 1)      // color (red)
);

// Draw textured quad
Renderer2D::DrawQuad(
    glm::vec2(2, 0),           // position
    glm::vec2(1, 1),           // size
    glm::vec4(1, 1, 1, 1),     // tint color (white = no tint)
    myTexture                   // shared_ptr<Texture2D>
);

Renderer2D::EndScene();
```

### Switching Renderers at Runtime

```cpp
// Use batch renderer (default, recommended)
Renderer2D::SetAPI(Renderer2D::API::Batch);

// Use basic renderer (legacy, for debugging)
Renderer2D::SetAPI(Renderer2D::API::Basic);

// Check current API
auto currentAPI = Renderer2D::GetAPI();
```

---

## API Reference

### Initialization

```cpp
// Called automatically by Application via Renderer::Init(window),
// which creates the graphics backend first
Renderer2D::Init();

// Shutdown (automatic on app exit via Renderer::Shutdown())
Renderer2D::Shutdown();
```

### Scene Management

```cpp
void BeginScene(const OrthographicCamera& camera);
// Record into a caller-owned CommandList that is already inside a render pass
void BeginScene(const OrthographicCamera& camera, CommandList& commandList);
void BeginScene(const glm::mat4& viewProjection, const RenderPassInfo& pass = {});  // any other camera
void BeginScene(const glm::mat4& viewProjection, CommandList& commandList);
void EndScene();
```

**Rules:**
- Must call `BeginScene()` before any draw calls
- Must call `EndScene()` after all draw calls
- Pairs must match (no nested scenes)
- `BeginScene(camera)` draws to the current frame's main target; `BeginScene(camera, framebuffer, clearColor)` explicitly targets an offscreen framebuffer
- Each owned scene records one explicit render pass. The caller's OpenGL state survives it only with `Renderer::GetOptions().StateCache` off
- `BeginScene(camera, cmd)` records into `cmd`'s current pass; `EndScene()` flushes but leaves the pass and list open for the caller (this is how `Lighting2D` renders its scene pass)
- Batches always render with alpha blending and depth test/write off; z-ordering is submission order

### Draw Commands

#### 1. Colored Quad (vec2 position)

```cpp
void DrawQuad(
    const glm::vec2& position,
    const glm::vec2& size,
    const glm::vec4& color
);
```

**Example:**
```cpp
// Draw red square at origin
Renderer2D::DrawQuad(
    glm::vec2(0, 0),
    glm::vec2(1, 1),
    glm::vec4(1, 0, 0, 1)  // RGBA
);
```

#### 2. Textured Quad (vec2 position)

```cpp
void DrawQuad(
    const glm::vec2& position,
    const glm::vec2& size,
    const glm::vec4& color,
    const std::shared_ptr<Texture2D>& texture
);
```

**Example:**
```cpp
auto sprite = Texture2D::Create("assets/textures/player.png");

Renderer2D::DrawQuad(
    glm::vec2(0, 0),
    glm::vec2(2, 2),
    glm::vec4(1, 1, 1, 1),  // No tint
    sprite
);
```

#### 3. Textured Quad with Custom UV (vec3 position)

```cpp
void DrawQuad(
    const glm::vec3& position,        // x, y, z (z = depth)
    const glm::vec2& size,
    const glm::vec4& color,
    const std::shared_ptr<Texture2D>& texture,
    const glm::vec2& texCoordMin = glm::vec2(0.0f),
    const glm::vec2& texCoordMax = glm::vec2(1.0f)
);
```

**Example - Sprite Sheet:**
```cpp
// Draw character from sprite sheet (16x16 sprites in 256x256 texture)
float spriteSize = 16.0f / 256.0f;
int spriteX = 3, spriteY = 2;  // Which sprite to use

Renderer2D::DrawQuad(
    glm::vec3(0, 0, 0.5f),  // Z = 0.5 for layering
    glm::vec2(1, 1),
    glm::vec4(1, 1, 1, 1),
    spriteSheet,
    glm::vec2(spriteX * spriteSize, spriteY * spriteSize),      // UV min
    glm::vec2((spriteX + 1) * spriteSize, (spriteY + 1) * spriteSize)  // UV max
);
```

#### 4. Rotated Colored Quad

```cpp
void DrawRotatedQuad(
    const glm::vec2& position,
    const glm::vec2& size,
    float rotation,              // radians
    const glm::vec4& color
);
```

**Example:**
```cpp
#include <glm/gtc/constants.hpp>

// Draw rotated square (45 degrees)
Renderer2D::DrawRotatedQuad(
    glm::vec2(0, 0),
    glm::vec2(1, 1),
    glm::radians(45.0f),
    glm::vec4(0, 1, 0, 1)  // Green
);
```

#### 5. Rotated Textured Quad

```cpp
void DrawRotatedQuad(
    const glm::vec2& position,
    const glm::vec2& size,
    float rotation,
    const glm::vec4& color,
    const std::shared_ptr<Texture2D>& texture
);
```

### Statistics

```cpp
uint32_t GetDrawCallCount();  // How many GPU draw calls this frame
uint32_t GetQuadCount();       // How many quads rendered this frame
void ResetStats();             // Reset counters (call at frame start)
```

**Example:**
```cpp
void OnUpdate(float dt) {
    Renderer2D::ResetStats();
    
    Renderer2D::BeginScene(camera);
    // ... draw calls ...
    Renderer2D::EndScene();
    
    uint32_t drawCalls = Renderer2D::GetDrawCallCount();
    uint32_t quads = Renderer2D::GetQuadCount();
    
    PIL_INFO("Rendered {0} quads in {1} draw calls", quads, drawCalls);
}
```

---

## ECS Integration

### Using SpriteComponent

```cpp
#include "Pillar/ECS/Components/Rendering/SpriteComponent.h"

// Add sprite to entity
auto& sprite = entity.AddComponent<SpriteComponent>();
sprite.Texture = Texture2D::Create("player.png");
sprite.Color = glm::vec4(1, 1, 1, 1);
sprite.Size = glm::vec2(2, 2);
sprite.ZIndex = 1.0f;  // Render order

// For sprite sheets
sprite.TexCoordMin = glm::vec2(0.0f, 0.0f);
sprite.TexCoordMax = glm::vec2(0.25f, 0.25f);  // Quarter of texture
```

### Using SpriteRenderSystem

```cpp
#include "Pillar/ECS/Systems/SpriteRenderSystem.h"

// In Scene setup
auto spriteSystem = new SpriteRenderSystem();
spriteSystem->OnAttach(scene);

// In OnUpdate
Renderer2D::BeginScene(camera);
spriteSystem->OnUpdate(dt);  // Automatically renders all sprites
Renderer2D::EndScene();
```

**Features:**
- ✅ Automatic sorting by Z-index (correct layering, whatever the textures)
- ✅ Rotation support (uses the turn around Z from `TransformComponent`)
- ✅ Scaling support (multiplies sprite size by transform scale)

---

## Performance Tips

### 1. Keep Each Batch Under 32 Textures

Quads are drawn in the order you submit them, and a later quad covers an earlier
one. One draw call can mix up to 31 textures plus plain colored quads, so there is
no need to group draws by texture:

```cpp
// 1 draw call, and the sprites overlap in submission order
for (int i = 0; i < 10000; ++i) {
    auto texture = (i % 2 == 0) ? texture1 : texture2;
    Renderer2D::DrawQuad(pos, size, color, texture);
}
```

Every texture beyond the 31st, and every quad beyond the 10,000th, starts another
draw call. Only scenes with more textures than that gain from grouping draws.

### 2. Use Texture Atlases

Combine multiple sprites into one texture to reduce draw calls.

```cpp
// Instead of 100 different textures (4 or more draw calls)
// Use 1 texture atlas with 100 sprites (1 draw call)
auto atlas = Texture2D::Create("sprites_atlas.png");

for (int i = 0; i < 100; ++i) {
    float u = (i % 10) * 0.1f;
    float v = (i / 10) * 0.1f;
    
    Renderer2D::DrawQuad(
        glm::vec3(pos, 0),
        size,
        color,
        atlas,
        glm::vec2(u, v),
        glm::vec2(u + 0.1f, v + 0.1f)
    );
}
```

### 3. Submit Back to Front

There is no depth test, so submit backgrounds first and overlays last:

```cpp
// 1. Draw the background
// 2. Draw the world, sorted by layer
// 3. Draw overlays
```

### 4. Use Object Pooling

Reuse entities instead of creating/destroying:

```cpp
#include "Pillar/ECS/ObjectPool.h"

ObjectPool bulletPool;
bulletPool.Init(scene, 1000);

// Acquire from pool (reuses dead bullets)
Entity bullet = bulletPool.Acquire();

// Release when done
bulletPool.Release(bullet);
```

### 5. Profile Your Scene

```cpp
void OnImGuiRender() {
    ImGui::Begin("Renderer Stats");
    ImGui::Text("Draw Calls: %u", Renderer2D::GetDrawCallCount());
    ImGui::Text("Quads: %u", Renderer2D::GetQuadCount());
    
    // Aim for:
    // - Draw calls < 10 for best performance
    // - Draw calls = 1 per 10,000 quads or 31 textures (ideal)
    ImGui::End();
}
```

---

## Common Patterns

### Animated Sprites

```cpp
class AnimatedSprite {
    std::shared_ptr<Texture2D> m_SpriteSheet;
    int m_FrameCount;
    int m_CurrentFrame;
    float m_FrameTime;
    float m_Timer;
    
    void Update(float dt) {
        m_Timer += dt;
        if (m_Timer >= m_FrameTime) {
            m_Timer = 0;
            m_CurrentFrame = (m_CurrentFrame + 1) % m_FrameCount;
        }
    }
    
    void Render(glm::vec2 position) {
        float frameWidth = 1.0f / m_FrameCount;
        float u = m_CurrentFrame * frameWidth;
        
        Renderer2D::DrawQuad(
            glm::vec3(position, 0),
            glm::vec2(1, 1),
            glm::vec4(1, 1, 1, 1),
            m_SpriteSheet,
            glm::vec2(u, 0),
            glm::vec2(u + frameWidth, 1)
        );
    }
};
```

### Particle Systems

```cpp
struct Particle {
    glm::vec2 Position;
    glm::vec2 Velocity;
    glm::vec4 Color;
    float Lifetime;
};

std::vector<Particle> particles;

void UpdateParticles(float dt) {
    for (auto& p : particles) {
        p.Position += p.Velocity * dt;
        p.Lifetime -= dt;
        p.Color.a = p.Lifetime;  // Fade out
    }
}

void RenderParticles() {
    Renderer2D::BeginScene(camera);
    
    for (const auto& p : particles) {
        if (p.Lifetime > 0) {
            Renderer2D::DrawQuad(
                p.Position,
                glm::vec2(0.1f, 0.1f),
                p.Color
            );
        }
    }
    
    Renderer2D::EndScene();
}
```

### Health Bars

```cpp
void DrawHealthBar(glm::vec2 position, float health, float maxHealth) {
    float barWidth = 1.0f;
    float barHeight = 0.1f;
    
    // Background (red)
    Renderer2D::DrawQuad(
        position,
        glm::vec2(barWidth, barHeight),
        glm::vec4(0.8f, 0, 0, 1)
    );
    
    // Foreground (green)
    float healthPercent = health / maxHealth;
    Renderer2D::DrawQuad(
        position,
        glm::vec2(barWidth * healthPercent, barHeight),
        glm::vec4(0, 0.8f, 0, 1)
    );
}
```

---

## Migration from Renderer2D

### Before (Legacy)

```cpp
#include "Pillar/Renderer/Renderer2D.h"

void OnUpdate(float dt) {
    Renderer2D::BeginScene(camera);
    Renderer2D::DrawQuad(pos, size, color);
    Renderer2D::EndScene();
}
```

### After (Batch Renderer)

```cpp
#include "Pillar/Renderer/Renderer2D.h"

void OnUpdate(float dt) {
    Renderer2D::ResetStats();  // Add for statistics
    Renderer2D::BeginScene(camera);
    Renderer2D::DrawQuad(pos, size, color);
    Renderer2D::EndScene();
}
```

**Changes:**
1. Replace `Renderer2D` with `Renderer2D`
2. Add `ResetStats()` if using statistics
3. Initialize backend in Application: `Renderer2D::Init()`
4. Texture parameters now use `shared_ptr<Texture2D>` instead of raw pointers

---

## Troubleshooting

### Problem: Nothing Renders

**Check:**
1. Did you call `BeginScene()` before draw calls?
2. Did you call `EndScene()` after draw calls?
3. Is camera configured correctly? (check view bounds)
4. Check stats: `GetQuadCount()` should be > 0

### Problem: Poor Performance

**Check:**
1. How many draw calls? Aim for < 10
2. Are you calling `Flush()` when it is not needed?
3. Using too many unique textures? (31 per batch, plus white)
4. Try Basic renderer to see if batching helps

### Problem: Textures Not Showing

**Check:**
1. Is texture loaded successfully? (check logs)
2. Is texture bound to correct slot?
3. Tint color is white? (other colors modify texture)
4. UV coordinates correct? (0-1 range)

### Problem: Z-Ordering Issues

**Check:**
1. Are quads submitted back to front? Submission order decides what is on top; the Z value does not.
2. Do sprites drawn through SpriteRenderSystem have different `ZIndex` values?
3. Camera near/far planes include your Z range? (quads outside it are clipped)

---

## Technical Details

### Batching Algorithm

```
1. BeginScene()
   - Reset statistics and the quad list
   - Store camera matrix
   - Reset texture slot index

2. DrawQuad()
   - If the batch is full (10,000 quads), flush
   - Get/assign a texture slot; if all slots are taken, flush first
   - Append one instance, carrying the slot, to the one ordered list

3. EndScene()
   - Flush the remaining quads

4. Flush()
   - Upload the list (one SetData per flush)
   - Bind the BatchRenderer2D pipeline, push the view-projection matrix, bind textures
   - DrawIndexed(6, 0, 0, quads, firstInstance) once via the CommandList
```

With `Renderer::GetOptions().InstancedSprites` off, a quad is four vertices of 28 bytes instead and a
flush draws `quads * 6` indices. Both ways give the same picture.

### Memory Layout

**Instance Structure (60 bytes):**
```cpp
struct QuadInstance {
    glm::vec3 Corner;       // 12 bytes, bottom left
    glm::vec3 Right;        // 12 bytes, from there to the bottom right
    glm::vec3 Up;           // 12 bytes, from there to the top left
    uint32_t Color;         //  4 bytes, RGBA with 8 bits each
    glm::vec2 TexCoordMin;  //  8 bytes, at the bottom left
    glm::vec2 TexCoordMax;  //  8 bytes, at the top right
    int32_t TexIndex;       //  4 bytes
};  // Total: 60 bytes
```

Two sides instead of a size and an angle, because quads can also be tilted and skewed.
The public functions take `glm::vec4` colors. Values outside 0 to 1 are clamped when the instance is
written, before the shader multiplies the color with the texture.

**Buffer Sizes:**
- Instances: 10,000 quads × 60 bytes = 600 KB per frame in flight, more if a frame needs it
- Index Buffer: 10,000 quads × 6 indices × 4 bytes = 240 KB

### Shader Code

**Vertex Shader (GLSL 450):**
```glsl
layout(location = 0) in vec3 a_Corner;
layout(location = 1) in vec3 a_Right;
layout(location = 2) in vec3 a_Up;
layout(location = 3) in vec4 a_Color;
layout(location = 4) in vec4 a_TexCoords;
layout(location = 5) in int a_TexIndex;

// Push constants, set with CommandList::SetPushConstants
PIL_PUSH_CONSTANTS SceneParams
{
    mat4 u_ViewProjection;
};

layout(location = 0) out vec4 v_Color;
layout(location = 1) out vec2 v_TexCoord;
layout(location = 2) flat out int v_TexIndex;

void main() {
    // The indices 0, 1, 2, 2, 3, 0 go around the quad
    bvec2 corner = bvec2(PIL_VERTEX_INDEX == 1 || PIL_VERTEX_INDEX == 2, PIL_VERTEX_INDEX >= 2);
    v_Color = a_Color;
    v_TexCoord = mix(a_TexCoords.xy, a_TexCoords.zw, corner);
    v_TexIndex = a_TexIndex;
    gl_Position = u_ViewProjection * vec4(a_Corner + float(corner.x) * a_Right + float(corner.y) * a_Up, 1.0);
}
```

**Fragment Shader (GLSL 450):**
```glsl
layout(location = 0) in vec4 v_Color;
layout(location = 1) in vec2 v_TexCoord;
layout(location = 2) flat in int v_TexIndex;

layout(location = 0) out vec4 o_Color;

// Set 0, binding 0 contains the entire texture array
PIL_TEXTURE(0, 0) sampler2D u_Textures[32];

void main() {
    o_Color = SampleSlot(v_TexIndex, v_TexCoord) * v_Color;
}
```

`SampleSlot` picks the texture. Vulkan indexes the array with `PIL_NONUNIFORM`.
OpenGL only allows an index that is constant across a draw, so it uses a `switch`
over constant indices. See `EmbeddedShaders.h` for the full source.

The batch pipeline declares a vertex push range for the view-projection matrix
and one fragment array of 32 sampled textures. Each flush creates a complete
descriptor set, filling unused elements with the white texture. Submitted sets
retain sprite textures through the end of the frame.

The `PIL_*` macros are defined by the active backend (see `Pillar/Renderer/ShaderSource.h`).

---

## Limitations

1. **Texture Limit:** Maximum 32 unique textures per batch
   - **Workaround:** Use texture atlases or split into multiple scenes

2. **Primitive Type:** Only quads supported (no lines, circles)
   - **Workaround:** Use multiple quads to approximate shapes

3. **Z-Ordering:** Z does not reorder quads; submission order does
   - **Workaround:** Sort before drawing, or use SpriteRenderSystem

4. **Shader Customization:** Embedded shaders cannot be hot-reloaded
   - **Future:** External shader file support planned

---

## Best Practices

✅ **DO:**
- Submit quads back to front
- Use texture atlases when possible
- Reset stats each frame for accurate metrics
- Use SpriteRenderSystem for automatic optimization
- Profile with statistics (aim for < 10 draw calls)

❌ **DON'T:**
- Call `Flush()` to keep draw order (it is already kept)
- Create new textures every frame
- Ignore draw call count warnings
- Use > 32 unique textures in one scene
- Call BeginScene/EndScene multiple times per frame

**Last Updated:** December 8, 2025
