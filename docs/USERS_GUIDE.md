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
10. [Creatures](#creatures)
11. [People and Animals With Bones](#people-and-animals-with-bones)
12. [Animation System](#animation-system)
13. [Scene Management](#scene-management)
14. [Asset Management](#asset-management)
15. [ImGui Integration](#imgui-integration)
16. [Best Practices](#best-practices)
17. [API Reference](#api-reference)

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
what. Gem Run compares distances instead, which is enough for many small games.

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
// Two components make a flat object solid. 3D objects have their own two, see below.
auto& rb = entity.AddComponent<Pillar::RigidbodyComponent>();
rb.BodyType = Pillar::BodyType::Dynamic;  // or Static, Kinematic
rb.FixedRotation = true;       // Prevent rotation

// Add collider
auto collider = Pillar::ColliderComponent::Circle(0.5f);
// or: auto collider = Pillar::ColliderComponent::Box({0.5f, 0.5f});
// or: auto collider = Pillar::ColliderComponent::Polygon({ {0, 0}, {1, 0}, {0, 2} });
collider.Density = 1.0f;
collider.Friction = 0.3f;
collider.Restitution = 0.1f;  // Bounciness
collider.IsSensor = false;     // true = trigger only, no physics response
entity.AddComponent<Pillar::ColliderComponent>(collider);
```

### Physics System Update

```cpp
Pillar::PhysicsSystem m_Physics;    // #include "Pillar/ECS/Systems/PhysicsSystem.h"
m_Physics.OnAttach(m_Scene.get());  // Once
m_Physics.OnUpdate(dt);             // For every frame, before drawing
```

A game seen from above has no gravity: `Pillar::PhysicsSystem m_Physics{ glm::vec2(0.0f) };`

### Moving and Pushing

```cpp
m_Physics.SetLinearVelocity(player, { 5.0f, 0.0f }); // Metres per second
m_Physics.AddForce(player, { 0.0f, 20.0f });         // A steady push. Call it in every frame.
m_Physics.AddImpulse(enemy, { 8.0f, 0.0f });         // A single kick

// What does this line hit first?
if (const auto hit = m_Physics.Raycast(gunPosition, targetPosition, 0xFFFF, player)) // Not the player
    Damage(hit.Entity, hit.Point);
```

- Inside your own systems, `m_Scene->GetPhysicsSystem()` gives you the physics.
- Changing an object's `TransformComponent` puts it there at once, like picking it up and setting it down.
- Fast things can't fly through walls. You don't need to switch anything on for that.

### Hearing What Touches

Give an object a `TouchComponent`, and it hears what touches it. This works for flat and 3D objects.

```cpp
// A coin that is picked up. IsSensor lets the player walk through it.
coin.GetComponent<Pillar::ColliderComponent>().IsSensor = true;
coin.AddComponent<Pillar::TouchComponent>().OnBegin = [this](const Pillar::Touch& touch)
{
    if (touch.Other == m_Player)
    {
        ++m_Coins;
        m_Scene->DestroyEntity(Pillar::Entity(touch.Self, m_Scene.get()));
    }
};

// A crate that breaks if it is hit hard
crate.AddComponent<Pillar::TouchComponent>().OnBegin = [this](const Pillar::Touch& touch)
{
    if (touch.Speed > 8.0f)
        BreakCrate(touch.Self, touch.Point);
};

// Or just ask: does something lie on the button?
const bool isPressed = !m_Button.GetComponent<Pillar::TouchComponent>().Touching.empty();
```

`OnEnd` is called when they come apart, or when the other one is deleted.

To find what is near without waiting for a touch, ask for an area:

```cpp
// A blast: whoever is within 4 metres gets a kick.
for (const entt::entity found : m_Physics.FindInCircle(middle, 4.0f))
{
    const glm::vec2 way = glm::vec2(m_Physics.GetCenterOfMass(found)) - middle;
    m_Physics.AddImpulse(found, glm::normalize(way + glm::vec2(0.0f, 0.01f)) * 10.0f * m_Physics.GetMass(found));
}
```

### When There Is a Lot of Physics

```cpp
m_Physics.SetRunsAlongside(true); // Works while the game draws. What you do to objects shows 1/60 of a second later.
m_Physics.SetSmallSteps(5);       // Heavy things stand on light ones, and tall towers stay up.
```

Both are off unless you ask for them. The first helps when the physics takes more than a few
milliseconds: the pictures then come evenly. For a game that has to react as fast as possible, and has
little physics, leave it off.

### Collision Filtering

```cpp
collider.CategoryBits = 0x0002;  // What am I?
collider.MaskBits = 0x0001;      // What do I collide with?
collider.GroupIndex = -1;        // Same negative number = never collide. Same positive number = always
```

### 3D physics

3D objects have their own two components. Everything else is the same `PhysicsSystem`: flat and 3D
objects live in one world and can touch, as long as the 3D ones are near a depth (Z) of 0.

```cpp
// A collider alone is scenery: solid, and fixed in place. It grows with the object's scale.
floor.AddComponent<Pillar::Collider3DComponent>();

// With a rigidbody the object falls, bounces and gets pushed.
crate.AddComponent<Pillar::Collider3DComponent>();                                       // A box around the engine's cube
crate.AddComponent<Pillar::Rigidbody3DComponent>();
ball.AddComponent<Pillar::Collider3DComponent>(Pillar::Collider3DComponent::Sphere(0.5f)); // Also Box, Capsule and Cylinder
ball.AddComponent<Pillar::Rigidbody3DComponent>();

m_Physics.AddImpulse(ball, { 0.0f, 2000.0f, 0.0f }); // A kick, in the world's directions
```

- One unit is a metre. Weights come from the size and `Density`, unless you set `Mass`.
- For a player, use a [CharacterComponent](#a-walking-character) instead of a rigidbody.
- For a flat character in a 3D world, set `LockPosition.z`, `LockRotation.x` and `LockRotation.y`.
- For lifts and doors, use `BodyType::Kinematic` and change the object's `TransformComponent`. They push and carry what is in their way.
- Rolling things come to rest because of `RollingResistance`. Set it to 0.1 on a lawn, and to 0 on the ball and the floor for one that rolls for ever.
- Towers of single crates stand up to a height of about 20, and with `SetSmallSteps(5)` up to 30. Build higher ones in a pattern, like a brick wall, or let the lower part be scenery.

### Solid Models

A model from Blender has no solid shape of its own. One line gives it one:

```cpp
Pillar::MakeSolid(street);   // #include "Pillar/ECS/Physics/SolidShapes.h"
```

Pillar looks at each part and takes the simplest shape that fits. A crate becomes a box and a wheel a cylinder.
A house keeps its exact shape, so that one can walk in through the door. The Matriarch street has 214 parts
and is ready in a fifth of a second.

Things that fall can't have an exact shape, because hollow things can't be weighed. They get a shrink-wrap: the
shape that you would get if you wrapped them tightly in foil. For something with several parts, such as a table,
put a `Rigidbody3DComponent` on the top object. All parts then fall as one piece.

In the editor, **Pick the best shape** in the Collider (3D) component does the same.

### A Walking Character

```cpp
player.AddComponent<Pillar::Collider3DComponent>(Pillar::Collider3DComponent::Standing(0.3f, 1.8f));
player.AddComponent<Pillar::CharacterComponent>();

// In every frame
auto& character = player.GetComponent<Pillar::CharacterComponent>();
character.Move = direction * 3.0f;                  // Metres per second
character.Jump = Pillar::Input::IsKeyJustPressed(PIL_KEY_SPACE);
```

It walks up stairs and slopes, slides along walls, rides on lifts, pushes crates and jumps. `PhysicsSystem` moves
it, so there is nothing else to call. To crouch, make the capsule lower. When you make it tall again below a low
ceiling, it stays small until there is room. `scripts/View-Walk.cmd` shows all of this.

### Joints

A joint connects an object to the one above it in the hierarchy. Doors, wheels, chains and arms are made of them.

```cpp
// A door that swings open by 100 degrees. The hinge is at its left edge.
door.AddComponent<Pillar::JointComponent>(
    Pillar::JointComponent::Hinge({ 0, 1, 0 }, { -0.5f, 0, 0 }).Between(0.0f, glm::radians(100.0f)));

// A wheel with an engine
auto& axle = wheel.AddComponent<Pillar::JointComponent>(Pillar::JointComponent::Hinge({ 1, 0, 0 }));
axle.Motor = Pillar::JointMotor::Runs;
axle.Target = 10.0f;  // Radians per second
```

There are also ball joints for shoulders, sliders for lifts, ropes, and fixed ones. A motor that `Holds`
works like a muscle: push it away and it comes back.

---

## Creatures

Spiders, dogs, crabs, robots: anything with legs. You say where it should go, and its feet find their own
places, over stones and stairs, without any animation.

```cpp
Pillar::PhysicsSystem m_Physics;
Pillar::CreatureSystem m_Creatures{ &m_Physics };   // #include "Pillar/ECS/Systems/CreatureSystem.h"
m_Physics.OnAttach(m_Scene.get());                  // Both once
m_Creatures.OnAttach(m_Scene.get());

// #include "Pillar/Creatures/CreatureMaker.h"
Pillar::Entity spider = Pillar::MakeCreature(*m_Scene, Pillar::CreatureShape::Spider, { 0, 0, 0 });
spider.GetComponent<Pillar::CreatureComponent>().Move = { 2.0f, 0.0f, 0.0f };

m_Physics.OnUpdate(dt);    // Both for every frame, in this order
m_Creatures.OnUpdate(dt);
```

`MakeCreature` also knows `Crab`, `Dog` and `Strider`. In the editor, use **Entity → Creature**.

### Building Your Own

1. Make a body, with a dynamic `Rigidbody3DComponent` and a collider that ends above the ground.
2. Hang the legs below it: a hip, a knee in the hip, and a foot in the knee. Each of them turns where it sits.
3. Put a `CreatureComponent` on the body and a `LegComponent` on each foot. That is all. Pillar measures the rest.

`AddCreatureLeg(body, { hip, knee, foot }, 0.05f)` does step 2 and 3 for one leg.

### Hits, Falls and Lost Legs

```cpp
auto& creature = spider.GetComponent<Pillar::CreatureComponent>();
creature.LimpAt = 6.0f;    // A hit this hard (metres per second) knocks it over. It gets up again.
creature.IsLimp = true;    // Dead: it collapses and stays down.
creature.OnStep = [&](const Pillar::Footstep& step) { PlayFootstep(step.Point); };

m_Creatures.TearOff(foot); // Off it comes. The creature walks on with the others.
```

### In 2D

Give the body a `RigidbodyComponent` and a `ColliderComponent` instead. The legs then move in the picture, for
games seen from the side. For games seen from above, also set `SeenFromAbove`.

### Muscles and Brains

There are two ways to walk:

| | Springy feet (the usual way) | Muscles |
|---|---|---|
| How | Pillar holds the body up and bends the legs so that they fit | Every joint has a motor, and nothing else holds it up |
| Looks | Clean and lively | Real weight: it stumbles, staggers and limps |
| Costs | Hundreds at once are fine | About twenty times as much. For a boss or a few big ones |
| Needs | Nothing | A trained brain to walk well |

```cpp
auto& muscles = spider.AddComponent<Pillar::MuscleComponent>();
muscles.BrainID = Pillar::AssetRegistry::Get().FindByPath("brains/spider.brain");
```

A brain is a small file that says how to move the joints. It learned that by practising: hundreds of copies
walk at the same time, much faster than real time, get points for walking well, and do more of what gave points.
You train one for each kind of body, in 10 to 20 minutes and only once. The finished game just reads the file.

- In the editor: **View → Creature Workshop**, then **Train**.
- Without the editor: `scripts/Train-Brain.cmd spider`. Watch the progress with `scripts/View-Training.cmd`.

---

## People and Animals With Bones

A character has a skeleton inside, like a puppet. Each bone is an ordinary object in the scene, and the mesh
bends with them. A motion says how the bones turn over time. You make all of this in Blender or get it with
a downloaded character, and import it as a `.glb` file.

```cpp
Pillar::PhysicsSystem m_Physics;
Pillar::MotionSystem m_Motions;                     // #include "Pillar/ECS/Systems/MotionSystem.h"
m_Physics.OnAttach(m_Scene.get());                  // Both once
m_Motions.OnAttach(m_Scene.get());

auto& assets = Pillar::AssetRegistry::Get();
const auto prefab = assets.GetRoot() / "models/Person/Person.prefab.json";
Pillar::Entity person = Pillar::PrefabSerializer(m_Scene.get()).DeserializeFromFile(prefab.u8string());
person.GetComponent<Pillar::AnimatorComponent>().MoveSpeed = 1.4f; // Walks

m_Physics.OnUpdate(dt);    // Both for every frame, in this order
m_Motions.OnUpdate(dt);
```

`Sandbox/assets/models/Person` is a person to begin with. `scripts/View-People.cmd` shows what they can do.

### Standing, Walking and Running

Motions called Idle, Walk and Run (also Jog, Sprint) are set up by the import: standing at 0, and each of the
others at the speed that its steps were made for. You only say how fast the character is.

```cpp
auto& animator = person.GetComponent<Pillar::AnimatorComponent>();
person.GetComponent<Pillar::TransformComponent>().Position += direction * speed * dt; // Or let the physics move it
animator.MoveSpeed = speed;
```

In between, Pillar mixes the two nearest, and keeps their steps in time so that the feet don't stumble.

### One Motion, or One Arm

```cpp
const auto wave = assets.FindByPath("models/Person/Wave.motion");
const auto jump = assets.FindByPath("models/Person/Jump.motion");
animator.Play(jump, false);          // The whole body, once. Then it walks again.
animator.PlayOn("Shoulder.R", wave); // Only this arm, while the rest walks on
animator.StopOn("Shoulder.R");
```

Changes are never sudden: the body takes a quarter of a second to go over (`FadeTime`).

### Holding Things

Hang the thing below the hand, and it goes along. In the editor, drag it onto the bone in the Hierarchy.

```cpp
lantern.SetParent(m_Scene->FindEntityByName("Hand.R"), false);
```

### Feet on the Ground

Motions are made on a flat floor. Add a `FeetComponent` beside the animator, and the feet find stairs, slopes
and stones, as long as those have colliders. While the character jumps, set its `Share` to 0.

### People Who Stumble

Motions look the same whatever happens. So when a ball hits somebody, a real body takes over: 14 parts with
weight, muscles in every joint, and a trained brain that tries to stay on its feet.

```cpp
Pillar::PersonSystem m_People{ &m_Physics };        // #include "Pillar/ECS/Systems/PersonSystem.h"
m_People.OnAttach(m_Scene.get());                   // Once

auto& real = person.AddComponent<Pillar::PersonComponent>();
real.BrainID = assets.FindByPath("brains/person.brain");
real.GetUpFromBackID = assets.FindByPath("models/Person/GetUpFromBack.motion");
real.GetUpFromFrontID = assets.FindByPath("models/Person/GetUpFromFront.motion");

m_People.OnUpdate(dt);     // All three for every frame, in this order
m_Physics.OnUpdate(dt);
m_Motions.OnUpdate(dt);
```

That is all. Throw something heavy, and they catch themselves with a few quick steps, or fall and get up again.
Afterwards the motions go on, and the real body costs nothing until the next hit.

```cpp
m_People.Hit(person, direction * 90.0f, point); // A punch that adds 1.2 metres per second to 75 kilograms
real.IsLimp = true;                              // Knocked out, until you set it to false
real.HitAt = 1.0f;                               // In a crowd: nobody minds an elbow
```

The brain in `Sandbox/assets/brains` also works for your own people and motions, if they have two arms, two legs and
the usual names for their bones. Your motions don't have to be physically right: Pillar evens out what a body can't do. In the editor, use **Add Component → Real body**: it fills in everything by itself.

---

## Animation System

This is for flat pictures that change like a flip book. For characters with bones, see
[People and Animals With Bones](#people-and-animals-with-bones).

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

