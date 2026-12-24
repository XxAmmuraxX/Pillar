# Pillar Engine - User's Guide

How to make 2D and 3D games with the Pillar Engine.

## Table of Contents

1. [Getting Started](#getting-started)
   - [Make a game without the editor](#make-a-game-without-the-editor)
2. [Project Structure](#project-structure)
3. [Core Concepts](#core-concepts)
4. [Creating Your First Application](#creating-your-first-application)
5. [Entity Component System (ECS)](#entity-component-system-ecs)
6. [Rendering](#rendering)
7. [Input Handling](#input-handling)
8. [Audio System](#audio-system)
9. [Physics System](#physics-system)
10. [Animation System](#animation-system)
11. [Scene Management](#scene-management)
12. [Asset Management](#asset-management)
13. [ImGui Integration](#imgui-integration)
14. [Best Practices](#best-practices)
15. [API Reference](#api-reference)

---

## Getting Started

### Prerequisites

Before using Pillar Engine, ensure you have:
- Successfully built the engine (see [Installation Guide](INSTALLATION_GUIDE.md))
- Basic knowledge of C++17
- Familiarity with game development concepts

### Quick Start

1. Create a new layer class inheriting from `Pillar::Layer`
2. Override `OnAttach()`, `OnUpdate()`, `OnEvent()`, and `OnImGuiRender()`
3. Push your layer in `CreateApplication()`

### Make a game without the editor

The editor is a convenience, not a requirement. A game is a normal C++ program that uses Pillar, and
everything the editor does can be done in code. Start from a game that already works:
[templates/GemRun](../templates/GemRun/src/main.cpp) is a small 3D game in one file of about 200 lines,
with a camera, a sun, shadows, movement, winning, losing and text on the screen.

**1. Build and start it.** In the engine's folder, in any PowerShell window:

```powershell
.\templates\GemRun\build.ps1 -Run
```

The first time takes up to ten minutes, because the engine is built too. After that it takes seconds.

**2. Change something.** Open `templates/GemRun/src/main.cpp`, change a colour in `OnAttach()` or a
number in `MovePlayer()`, and run the same command again.

**3. Make it your own.** For a game with a folder of its own, install the engine once as an SDK, copy
`templates/GemRun` to wherever you like, and build the copy:

```powershell
.\scripts\build-sdk.ps1 -Config Release
```

```powershell
$env:PILLAR_SDK_DIR = "C:\path\to\Pillar\sdk\PillarSDK-0.1.0-Windows-x64"
```

```powershell
.\build.ps1 -Run
```

`templates/EmptyProject` is the same thing for a 2D game, with more build options.

#### The four things every game has

| | What it does | In Gem Run |
|---|---|---|
| **Application** | Opens the window, runs the loop | the last ten lines |
| **Layer** | Your code: `OnAttach()` once at the start, `OnUpdate(dt)` for every frame | `GameLayer` |
| **Scene** | Holds the objects. An object is an `Entity` with components, such as a place, a shape or a light | `StartRound()` |
| **`SceneRenderer::Render(scene, background)`** | Draws the scene through its camera | the end of `OnUpdate()` |

A picture needs a camera to see through and something to see. 3D shapes also need light:

```cpp
auto scene = std::make_unique<Pillar::Scene>("My scene");

Pillar::Entity camera = scene->CreateEntity("Camera");
camera.AddComponent<Pillar::CameraComponent>().Projection = Pillar::CameraProjection::Perspective;
auto& place = camera.GetComponent<Pillar::TransformComponent>();
place.Position = { 0.0f, 3.0f, 6.0f };
place.LookAt({ 0.0f, 0.0f, 0.0f });

Pillar::Entity sun = scene->CreateEntity("Sun");
sun.AddComponent<Pillar::DirectionalLightComponent>();
sun.GetComponent<Pillar::TransformComponent>().LookAt({ 0.5f, -1.0f, -0.5f });

Pillar::Entity box = scene->CreateEntity("Box");
box.AddComponent<Pillar::MeshRendererComponent>(Pillar::BuiltinAssets::Cube);

// For every frame, in OnUpdate():
Pillar::SceneRenderer::Render(*scene, { 0.4f, 0.6f, 0.9f, 1.0f });
```

#### Using your own files

Put them into a folder called `assets`. A program inside the engine's folder uses `Sandbox/assets`.
Any other uses the `assets` folder next to the `.exe`, and the template's build copies yours there.
Files are found by their path in that folder:

```cpp
auto& assets = Pillar::AssetRegistry::Get();

// A picture
player.AddComponent<Pillar::SpriteComponent>().TextureID = assets.Resolve("textures/player.png");

// A sound
auto jump = Pillar::AudioClip::Create("jump.wav"); // assets/audio/jump.wav
jump->Play();

// A scene made in the editor
Pillar::SceneSerializer(scene.get()).Deserialize(Pillar::AssetManager::GetAssetsDirectory() + "/scenes/level1.json");
```

A **model** from Blender (`.glb` or `.gltf`) is converted once into meshes, materials and a prefab.
After that, only the prefab is needed. Lamps and suns in the file come along:

```cpp
const auto folder = std::filesystem::u8path(Pillar::AssetManager::GetAssetsDirectory()) / "models" / "ship";
const auto prefab = folder / "ship.prefab.json"; // Named after the model file
if (!std::filesystem::exists(prefab))
{
    std::string error;
    if (const auto model = Pillar::ImportModel("C:/models/ship.glb", error))
        Pillar::WriteModel(*model, folder);
    else
        PIL_ERROR("{}", error);
}
Pillar::Entity ship = Pillar::PrefabSerializer(scene.get()).DeserializeFromFile(prefab.u8string());
```

#### What is missing in 3D

Things fall, land and stack (see [3D physics](#3d-physics)), but a game can't ask yet what touched
what. Gem Run compares distances instead, which is enough for many small games. Models with skeletal
animation are shown standing still.

---

## Project Structure

```
YourGame/
├── src/
│   ├── GameLayer.h          # Your main game layer
│   ├── GameLayer.cpp
│   └── Source.cpp           # Entry point (CreateApplication)
├── assets/
│   ├── textures/            # PNG, JPG images
│   ├── audio/               # WAV audio files
│   │   ├── sfx/             # Sound effects
│   │   └── music/           # Background music
|   |── templates/           # Entity templates
│   └── scenes/              # Serialized scene files (.json)
└── CMakeLists.txt
```

---

## Core Concepts

### Application Lifecycle

```
main() → CreateApplication() → Application::Run() → Game Loop
                                      ↓
                              ┌──────────────────┐
                              │  Process Events  │
                              │  Update Layers   │
                              │  Render Frame    │
                              │  ImGui Render    │
                              └──────────────────┘
```

### Layer System

Layers are processed in order:
- **Regular Layers:** Game logic, rendering
- **Overlay Layers:** UI, debug panels (rendered on top)

Layers are updated bottom-to-top
Events propagate top-to-bottom until handled


---

## Creating Your First Application

### Step 1: Create Your Layer

```cpp
// GameLayer.h
#pragma once
#include <Pillar.h>

class GameLayer : public Pillar::Layer
{
public:
    GameLayer() : Layer("GameLayer") {}
    
    void OnAttach() override;
    void OnDetach() override;
    void OnUpdate(float dt) override;
    void OnEvent(Pillar::Event& event) override;
    void OnImGuiRender() override;

private:
    Pillar::OrthographicCameraController m_CameraController;
    std::unique_ptr<Pillar::Scene> m_Scene;
};
```

### Step 2: Implement the Layer

```cpp
// GameLayer.cpp
#include "GameLayer.h"

void GameLayer::OnAttach()
{
    // Initialize camera (aspect ratio, enable rotation)
    m_CameraController = Pillar::OrthographicCameraController(16.0f / 9.0f, true);
    
    // Create scene
    m_Scene = std::make_unique<Pillar::Scene>("MainScene");
    
    // Create entities
    auto player = m_Scene->CreateEntity("Player");
    player.GetComponent<Pillar::TransformComponent>().SetPosition(0.0f, 0.0f);
    
    auto& sprite = player.AddComponent<Pillar::SpriteComponent>();
    sprite.Color = {0.2f, 0.8f, 0.3f, 1.0f};
    sprite.Size = {1.0f, 1.0f};
}

void GameLayer::OnDetach()
{
    m_Scene.reset();
}

void GameLayer::OnUpdate(float dt)
{
    // Update camera
    m_CameraController.OnUpdate(dt);
    
    // Clears the window and draws every sprite of the scene.
    const auto& camera = m_CameraController.GetCamera();
    Pillar::Renderer2D::BeginScene(camera, {0.1f, 0.1f, 0.1f, 1.0f});
    Pillar::SceneRenderer::DrawSprites(*m_Scene, { camera.GetViewMatrix(), camera.GetProjectionMatrix() });
    Pillar::Renderer2D::EndScene();
}

void GameLayer::OnEvent(Pillar::Event& event)
{
    m_CameraController.OnEvent(event);
}

void GameLayer::OnImGuiRender()
{
    ImGui::Begin("Game Stats");
    ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
    ImGui::End();
}
```

### Step 3: Create Entry Point

```cpp
// Source.cpp
#include <Pillar.h>
#include <Pillar/EntryPoint.h>
#include "GameLayer.h"

class GameApp : public Pillar::Application
{
public:
    GameApp()
    {
        PushLayer(new GameLayer());
    }
};

Pillar::Application* Pillar::CreateApplication()
{
    return new GameApp();
}
```

---

## Entity Component System (ECS)

### Creating Entities

```cpp
// Create entity with default components (Tag, Transform, UUID)
Pillar::Entity player = m_Scene->CreateEntity("Player");

// Create with specific UUID (for serialization)
Pillar::Entity enemy = m_Scene->CreateEntityWithUUID(12345, "Enemy");
```

### Adding Components

```cpp
// Transform (added by default)
auto& transform = player.GetComponent<Pillar::TransformComponent>();
transform.SetPosition(100.0f, 50.0f);
transform.SetScale(2.0f, 2.0f);
transform.SetRotationZDegrees(45.0f);

// Sprite
auto& sprite = player.AddComponent<Pillar::SpriteComponent>();
sprite.Color = {1.0f, 1.0f, 1.0f, 1.0f};
sprite.TextureID = Pillar::AssetRegistry::Get().Resolve("textures/player.png");
sprite.Size = {64.0f, 64.0f};

// Velocity
auto& velocity = player.AddComponent<Pillar::VelocityComponent>();
velocity.Velocity = {100.0f, 0.0f};

// Collider
auto collider = Pillar::ColliderComponent::Circle(0.5f);
collider.IsSensor = false;
player.AddComponent<Pillar::ColliderComponent>(collider);

// Animation
auto& anim = player.AddComponent<Pillar::AnimationComponent>();
anim.Play("idle");
```

### Querying Components

```cpp
// Check if entity has component
if (player.HasComponent<Pillar::VelocityComponent>())
{
    auto& vel = player.GetComponent<Pillar::VelocityComponent>();
    // Use velocity...
}

// Query all entities with specific components
m_Scene->GetRegistry().view<TransformComponent, SpriteComponent>()
    .each([](auto entity, auto& transform, auto& sprite) {
        // Process each entity
    });
```

### Destroying Entities

```cpp
m_Scene->DestroyEntity(player);  // Its children go with it
```

### Attaching Entities

```cpp
sword.SetParent(player);  // The sword now moves, turns and scales with the player
sword.SetParent({});      // Let go: it stays where it is
```

In the editor, drag one entity onto another in the Scene Hierarchy. Drop it on the empty space below the list, or right-click it and choose **Detach from Parent**, to let go.

---

## Rendering

Usually `SceneRenderer::Render(scene, background)` is all you need: it draws the 3D shapes and the
sprites of a scene through its camera. `Renderer2D` draws single shapes on top, or a 2D game without
a scene.

### Lights in 3D

```cpp
// The sun. It lights everything from one direction and casts shadows. The strongest one is the
// sun, all others only add light.
auto& sun = entity.AddComponent<Pillar::DirectionalLightComponent>();
sun.Intensity = 1.0f;
sun.ShadowDistance = 60.0f; // Shorter makes near shadows sharper
sun.CastsShadows = true;

// A lamp. It shines from the entity's place and reaches no farther than Range.
auto& lamp = entity.AddComponent<Pillar::LampComponent>();
lamp.Color = { 1.0f, 0.8f, 0.5f };
lamp.Intensity = 5.0f;
lamp.Range = 10.0f;
lamp.Shape = Pillar::LampShape::Spot; // Only shines the way the entity faces. Point is all around
```

Up to 128 lamps can light one picture, and each pixel only pays for the ones that reach it. Lamps
don't cast shadows. An object can opt out with `MeshRendererComponent::CastsShadows = false`.

### Speed or beauty

```cpp
auto& options = Pillar::Renderer3D::GetOptions();
options.Samples = 1;           // Jagged edges, but less work. Normally 4.
options.ShadowMapSize = 2048;  // Blurrier shadows. Normally 4096.
options.Shadows = false;
options.Resolution = 0.75f;    // Draws the 3D part smaller and enlarges it
```

### Using Renderer2D

```cpp
void GameLayer::OnUpdate(float dt)
{
    // Begin scene with camera
    Pillar::Renderer2D::ResetStats();
    Pillar::Renderer2D::BeginScene(m_CameraController.GetCamera());
    
    // Draw colored quad
    Pillar::Renderer2D::DrawQuad({0.0f, 0.0f}, {1.0f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f});
    
    // Draw textured quad
    Pillar::Renderer2D::DrawQuad({2.0f, 0.0f}, {1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, m_Texture);
    
    // Draw rotated quad
    Pillar::Renderer2D::DrawRotatedQuad({-2.0f, 0.0f}, {1.0f, 1.0f}, glm::radians(45.0f), {0.0f, 1.0f, 0.0f, 1.0f});
    
    Pillar::Renderer2D::EndScene();

    // Optional: read stats (useful for perf HUDs)
    // uint32_t drawCalls = Pillar::Renderer2D::GetDrawCallCount();
    // uint32_t quads = Pillar::Renderer2D::GetQuadCount();
}
```

> Note: The rotated quad APIs take rotation in **radians**.

### Debug Shapes

```cpp
Pillar::Renderer2D::DrawLine({0.0f, 0.0f}, {2.0f, 1.0f}, {1, 1, 0, 1}, 2.0f);
Pillar::Renderer2D::DrawRect({0.0f, 0.0f}, {2.0f, 1.0f}, {0, 1, 1, 1}, 2.0f);
Pillar::Renderer2D::DrawCircle({0.0f, 0.0f}, 1.0f, {1, 0, 1, 1}, 2.0f);
```

### Loading Textures

```cpp
// Load from file (uses AssetManager for path resolution)
auto texture = Pillar::Texture2D::Create("player.png");

// Create blank texture
auto blankTexture = Pillar::Texture2D::Create(64, 64);

// Set pixel data
uint32_t whitePixel = 0xFFFFFFFF;
blankTexture->SetData(&whitePixel, sizeof(whitePixel));
```

### Camera Controls

```cpp
// Create camera controller
m_CameraController = Pillar::OrthographicCameraController(aspectRatio, enableRotation);

// In OnUpdate
m_CameraController.OnUpdate(dt);  // Handles WASD, Q/E, mouse wheel

// In OnEvent
m_CameraController.OnEvent(event);  // Handles window resize

// Manual camera access
auto& camera = m_CameraController.GetCamera();
camera.SetPosition({10.0f, 5.0f, 0.0f});
```

---

## Input Handling

### Polling Input State

```cpp
// Keyboard
if (Pillar::Input::IsKeyPressed(PIL_KEY_SPACE))
{
    Jump();
}

if (Pillar::Input::IsKeyPressed(PIL_KEY_W))
{
    MoveUp();
}

// Mouse
if (Pillar::Input::IsMouseButtonPressed(PIL_MOUSE_BUTTON_LEFT))
{
    Shoot();
}

auto [x, y] = Pillar::Input::GetMousePosition();
```

### Event-Based Input

```cpp
void GameLayer::OnEvent(Pillar::Event& event)
{
    Pillar::EventDispatcher dispatcher(event);
    
    dispatcher.Dispatch<Pillar::KeyPressedEvent>(
        [this](Pillar::KeyPressedEvent& e) {
            if (e.GetKeyCode() == PIL_KEY_ESCAPE)
            {
                // Handle escape
                return true;  // Event handled
            }
            return false;
        });
    
    dispatcher.Dispatch<Pillar::MouseButtonPressedEvent>(
        [this](Pillar::MouseButtonPressedEvent& e) {
            // Handle mouse click
            return false;
        });
}
```

### Key Codes

Common key codes defined in `KeyCodes.h`:

| Key | Code |
|-----|------|
| W, A, S, D | `PIL_KEY_W`, `PIL_KEY_A`, `PIL_KEY_S`, `PIL_KEY_D` |
| Space | `PIL_KEY_SPACE` |
| Escape | `PIL_KEY_ESCAPE` |
| Enter | `PIL_KEY_ENTER` |
| Arrow Keys | `PIL_KEY_UP`, `PIL_KEY_DOWN`, `PIL_KEY_LEFT`, `PIL_KEY_RIGHT` |
| Numbers | `PIL_KEY_0` through `PIL_KEY_9` |

---

## Audio System

### Initialization

Audio system is automatically initialized by the Application.

### Playing Sounds

```cpp
// Simple one-shot sound
auto clip = Pillar::AudioClip::Create("explosion.wav");
clip->Play();

// With settings
clip->SetVolume(0.8f);
clip->SetPitch(1.2f);
clip->Play();
```

### Background Music

```cpp
// Create buffer and source for looping music
auto musicBuffer = Pillar::AudioBuffer::Create("background.wav");
auto musicSource = Pillar::AudioSource::Create();
musicSource->SetBuffer(musicBuffer);
musicSource->SetLooping(true);
musicSource->SetVolume(0.5f);
musicSource->Play();
```

### 3D Positional Audio

```cpp
// Update listener position (usually camera)
Pillar::AudioEngine::SetListenerPosition(cameraPosition);

// Position sound source in world
soundSource->SetPosition({enemyX, enemyY, 0.0f});
soundSource->SetMinDistance(5.0f);
soundSource->SetMaxDistance(50.0f);
```

### Global Audio Control

```cpp
Pillar::AudioEngine::SetMasterVolume(0.75f);
Pillar::AudioEngine::StopAllSounds();
Pillar::AudioEngine::PauseAllSounds();
Pillar::AudioEngine::ResumeAllSounds();
```

---

## Physics System

### Adding Physics to Entities

```cpp
// Add rigidbody (makes entity a "heavy" physics object)
auto& rb = entity.AddComponent<Pillar::RigidbodyComponent>();
rb.BodyType = b2_dynamicBody;  // or b2_staticBody, b2_kinematicBody
rb.FixedRotation = true;       // Prevent rotation

// Add collider
auto collider = Pillar::ColliderComponent::Circle(0.5f);
// or: auto collider = Pillar::ColliderComponent::Box({0.5f, 0.5f});
collider.Density = 1.0f;
collider.Friction = 0.3f;
collider.Restitution = 0.1f;  // Bounciness
collider.IsSensor = false;     // true = trigger only, no physics response
entity.AddComponent<Pillar::ColliderComponent>(collider);
```

### Physics System Update

```cpp
Pillar::PhysicsSystem m_PhysicsSystem; // Box2D: gravity, collisions and joints in X and Y

m_PhysicsSystem.OnAttach(m_Scene.get()); // Once
m_PhysicsSystem.OnUpdate(dt);            // For every frame
```

### Collision Filtering

```cpp
collider.CategoryBits = 0x0002;  // What am I?
collider.MaskBits = 0x0001;      // What do I collide with?
collider.GroupIndex = -1;        // Negative = never collide with same group
```

### 3D physics

3D has its own two components and its own system. Both kinds of physics can run in the same scene, but
2D bodies and 3D bodies don't touch each other.

```cpp
// A collider alone is scenery: solid, and fixed in place. It grows with the object's scale.
floor.AddComponent<Pillar::Collider3DComponent>();

// With a rigidbody the object falls, bounces and gets pushed.
crate.AddComponent<Pillar::Collider3DComponent>();                                       // A box around the engine's cube
crate.AddComponent<Pillar::Rigidbody3DComponent>();
ball.AddComponent<Pillar::Collider3DComponent>(Pillar::Collider3DComponent::Sphere(0.5f)); // Also Box, Capsule and Cylinder
ball.AddComponent<Pillar::Rigidbody3DComponent>();

Pillar::Physics3DSystem m_Physics;    // #include "Pillar/ECS/Systems/Physics3DSystem.h"
m_Physics.OnAttach(m_Scene.get());    // Once
m_Physics.OnUpdate(dt);               // For every frame, before drawing

m_Physics.AddImpulse(ball, { 0.0f, 2000.0f, 0.0f }); // A kick, in the world's directions
```

- One unit is a metre. Weights come from the size and `Density`, unless you set `Mass`.
- For a player, use a capsule and set `LockRotation` to true on all three axes, so that it doesn't fall over.
- For a flat character in a 3D world, set `LockPosition.z`, `LockRotation.x` and `LockRotation.y`.
- For lifts and doors, use `BodyType3D::Kinematic` and change the object's `TransformComponent`. They push and carry what is in their way.
- Changing the transform of anything else puts it there at once, like picking it up and setting it down.
- Small, fast things can jump through a thin wall between two steps. `IsBullet` prevents that. It costs more, so use it for shots.
- Rolling things come to rest because of `RollingResistance`. Set it to 0.1 on a lawn, and to 0 on the ball and the floor for one that rolls for ever.
- Towers of single crates stand up to a height of about 20. Build higher ones in a pattern, like a brick wall, or let the lower part be scenery.

---

## Animation System

### Setting Up Animations

```cpp
// Add animation component
auto& anim = entity.AddComponent<Pillar::AnimationComponent>();

// Load animation clips (defined in .anim.json files)
// Animation system will read from AnimationClip assets

// Control playback
anim.Play("walk_right");
anim.Pause();
anim.Resume();
anim.Stop();

// Adjust speed
anim.PlaybackSpeed = 1.5f;  // 1.5x speed
```

### Animation Events

```cpp
anim.OnAnimationEvent = [](const std::string& eventName, entt::entity e) {
    if (eventName == "footstep")
    {
        PlayFootstepSound();
    }
};

anim.OnAnimationComplete = [](entt::entity e) {
    // Animation finished (non-looping only)
};
```

---

## Scene Management

### Creating and Switching Scenes

```cpp
auto& manager = Pillar::SceneManager::Get();

// Create scenes
manager.CreateScene("MainMenu");
manager.CreateScene("Level1");
manager.CreateScene("Level2");

// Switch scenes
manager.SetActiveScene("Level1");

// Get current scene
auto* currentScene = manager.GetActiveScene();
```

### Saving and Loading Scenes

```cpp
// Save current scene
Pillar::SceneSerializer serializer(m_Scene.get());
serializer.Serialize("scenes/level1.json");

// Load scene
auto newScene = std::make_unique<Pillar::Scene>("LoadedScene");
Pillar::SceneSerializer loader(newScene.get());
loader.Deserialize("scenes/level1.json");
```

---

## Asset Management

### Path Resolution

```cpp
// AssetManager automatically finds assets in multiple locations:
// 1. Sandbox/assets/ (development)
// 2. assets/ next to executable (distribution)

// Get texture path
std::string texPath = Pillar::AssetManager::GetTexturePath("player.png");

// Get audio path
std::string audioPath = Pillar::AssetManager::GetAudioPath("explosion.wav");

// Get SFX specifically
std::string sfxPath = Pillar::AssetManager::GetSFXPath("jump.wav");

// Get music specifically
std::string musicPath = Pillar::AssetManager::GetMusicPath("background.wav");
```

### Setting Custom Asset Directory

```cpp
Pillar::AssetManager::SetAssetsDirectory("C:/MyGame/assets/");
```

---

## ImGui Integration

### Creating Debug Panels

```cpp
void GameLayer::OnImGuiRender()
{
    ImGui::Begin("Debug Panel");
    
    // Display stats
    ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
    ImGui::Text("Entities: %d", m_Scene->GetEntityCount());
    
    // Edit values
    static float speed = 100.0f;
    ImGui::SliderFloat("Player Speed", &speed, 0.0f, 500.0f);
    
    // Buttons
    if (ImGui::Button("Spawn Enemy"))
    {
        SpawnEnemy();
    }
    
    ImGui::End();
}
```


## Best Practices

### Performance Tips

1. **Use Object Pools** for frequently created/destroyed entities (bullets, particles)
   ```cpp
   Pillar::BulletPool bulletPool(m_Scene.get(), 1000);
   auto bullet = bulletPool.Spawn(position, direction, speed, damage);
   ```

2. **Batch Draw Calls** - `Renderer2D` draws up to 10,000 quads and 31 textures per call, in submission order

3. **Minimize Component Queries** - Cache frequently accessed components

### Code Organization

1. **Separate Concerns** - One layer per major game state (Menu, Gameplay, Pause)
2. **Use Systems** - Put logic in Systems, not Components
3. **Event-Driven** - Use events for loose coupling between systems

### Memory Management

1. Use `std::unique_ptr` for owned resources
2. Use `std::shared_ptr` for shared resources (textures)
3. Let ECS manage entity/component memory

---

## API Reference

### Core Classes

| Class | Purpose |
|-------|---------|
| `Application` | Main application class, manages game loop |
| `Layer` | Base class for game layers |
| `Event` | Base class for all events |
| `Input` | Static input polling |
| `Logger` | Logging utilities (PIL_INFO, PIL_ERROR, etc.) |

### ECS Classes

| Class | Purpose |
|-------|---------|
| `Scene` | Container for entities |
| `Entity` | Wrapper around entt::entity |
| `SceneManager` | Manages multiple scenes |
| `SceneSerializer` | Save/load scenes to JSON |

### Renderer Classes

| Class | Purpose |
|-------|---------|
| `SceneRenderer` | Draws a whole scene: 3D shapes, then sprites |
| `Renderer2D` | Draws single sprites, lines and shapes |
| `Renderer3D` | Draws single meshes, and holds the 3D options |
| `OrthographicCamera` | 2D camera |
| `OrthographicCameraController` | Camera input handling |
| `Texture2D` | 2D texture |
| `Shader` | GPU shader program |

### Audio Classes

| Class | Purpose |
|-------|---------|
| `AudioEngine` | Global audio management |
| `AudioBuffer` | Decoded audio data |
| `AudioSource` | Playback control |
| `AudioClip` | Simple one-shot sounds |

For detailed API documentation, see the header files in `Pillar/src/Pillar/`.

