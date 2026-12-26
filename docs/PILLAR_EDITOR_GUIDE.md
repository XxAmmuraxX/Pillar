# PillarEditor User's Guide

**Version:** 1.0  
**Last Updated:** January 6, 2026  

A comprehensive guide to using the PillarEditor for 2D game development with the Pillar Engine.

---

## Table of Contents

1. [Introduction](#introduction)
2. [Getting Started](#getting-started)
3. [Interface Overview](#interface-overview)
4. [Scene Hierarchy Panel](#scene-hierarchy-panel)
5. [Inspector Panel](#inspector-panel)
6. [Viewport Panel](#viewport-panel)
7. [Content Browser Panel](#content-browser-panel)
8. [Console Panel](#console-panel)
9. [Animation System](#animation-system)
10. [Entity Templates](#entity-templates)
11. [Working with Scenes](#working-with-scenes)
12. [Creature Workshop](#creature-workshop)
13. [Play Mode](#play-mode)
14. [Transform Gizmos](#transform-gizmos)
15. [Undo/Redo System](#undoredo-system)
16. [Keyboard Shortcuts](#keyboard-shortcuts)
17. [Tips & Best Practices](#tips--best-practices)

---

## Introduction

PillarEditor is a 2D and 3D game editor built on top of the Pillar Engine. It provides a visual interface for creating and editing game scenes, managing entities, configuring components, and testing your game in real-time.

### Key Features

- **Visual Scene Editor** - Drag-and-drop entity creation and manipulation
- **3D View** - Fly through the scene, click objects to select them, and import models from Blender
- **Component-Based Architecture** - Add/remove components with live editing
- **Play Mode Testing** - Test your game instantly without leaving the editor
- **Transform Gizmos** - Visual translate, rotate, and scale tools
- **Undo/Redo** - Full command history for all edits
- **Entity Templates** - Reusable entity presets for rapid prototyping
- **Animation Editor** - Frame-by-frame sprite animation tools
- **Sprite Sheet Support** - Import and slice sprite sheets visually
- **Asset Browser** - Organized view of all project assets
- **Console Logging** - Real-time debug output with filtering

---

## Getting Started

### Launching the Editor

Run `PillarEditor.exe` from your build directory:
```
bin/Debug-x64/PillarEditor/PillarEditor.exe
```

### First Launch

When you first launch PillarEditor, you'll see:
- A default empty scene with a camera entity
- Multiple dockable panels arranged in the default layout
- The viewport displaying the scene view

![Editor on first launch](screenshots/first_launch.png)

### Creating Your First Scene

1. **Create a New Scene**: File → New Scene (Ctrl+N) or start with the default scene
2. **Save the Scene**: File → Save Scene As (Ctrl+Shift+S) and choose a location in `assets/scenes/`
3. **Create an Entity**: Right-click in the Scene Hierarchy and select "Create Entity"
4. **Add Components**: Select the entity and use "Add Component" in the Inspector

![Editor first launch with labeled panels](screenshots/editor-first-launch-labeled.png)

---

## Interface Overview

PillarEditor uses a dockable panel system powered by ImGui Docking. You can rearrange, resize, and tab panels to customize your workspace.

### Default Layout

The editor opens with the following panels:

| Panel | Location | Size | Purpose |
|-------|----------|---------|---------|
| **Viewport** | Center | ~54% | Scene rendering and entity manipulation (LARGEST) |
| **Scene Hierarchy** | Left | ~18% | Entity tree structure |
| **Inspector** | Right | ~28% | Component editing for selected entities |
| **Content Browser** | Bottom-Left | ~30% height | Asset browsing and management |
| **Console** | Bottom-Right | ~30% height | Log output with filtering |
| **Animation Manager** | Tab (Bottom-Right) | Optional | Animation clip management |
| **Template Library** | Tab (Right) | Optional | Entity template browser |

The viewport is intentionally the largest panel, centralized for optimal scene editing. All panels are properly docked on first launch.

![Labeled editor interface showing all panels](screenshots/interface-overview-all-panels.png)

### Customizing the Layout

1. **Resize Panels** - Drag panel borders to resize
2. **Move Panels** - Drag panel title bar to undock and redock
3. **Create Tabs** - Drag panel onto another to create tabs
4. **Float Panels** - Drag panel outside dockspace to float

### Resetting the Layout

If you've rearranged panels and want to restore the default:

1. Go to **View → Reset Layout**
2. The layout will reset on the next frame
3. All panels return to their default positions and sizes

![View menu with Reset Layout option highlighted](screenshots/view-menu-reset-layout.png)

### Menu Bar

#### File Menu
- **New Scene** (Ctrl+N) - Create a blank scene
- **New 3D Scene** - A scene with a floor, a cube, a sun and a 3D camera
- **Open Scene** (Ctrl+O) - Load an existing scene
- **Save Scene** (Ctrl+S) - Save current scene
- **Save Scene As** (Ctrl+Shift+S) - Save scene with new name
- **Import 3D Model** - Add a `.glb` or `.gltf` file to the project and the scene, see [Importing 3D Models](#importing-3d-models)
- **Add File IDs to Old Scenes** - Convert scenes that still store file paths, so that assets can be renamed safely
- **Exit** - Close the editor

#### Edit Menu
- **Undo** (Ctrl+Z) - Undo last action
- **Redo** (Ctrl+Y) - Redo previously undone action
- **Duplicate** (Ctrl+D) - Duplicate selected entities

#### View Menu
- Toggle visibility of each panel
- **Creature Workshop** - Try out a creature and teach it to walk, see [Creature Workshop](#creature-workshop)
- **3D View** (3) - Switch the viewport between 2D and 3D
- **Reset Camera** (H)
- Reset Layout - Restore default panel arrangement

#### Entity Menu
- **Create Entity** - Create a new empty entity
- **Cube**, **Sphere**, **Capsule**, **Cylinder**, **Plane** - Create a 3D shape
- **Sun** - Light from one direction, with shadows. The strongest one is the sun; others only add light
- **Lamp** - Light that shines in all directions from one place
- **Spotlight** - A lamp that only shines the way it faces
- **3D Camera** - What the player sees in a 3D game
- **Creature** - A spider, crab, dog or strider that finds its own steps
- **Create Template** - Create entity from template library

---

## Scene Hierarchy Panel

The Scene Hierarchy displays all entities in your scene as a tree structure. It supports parent-child relationships and multi-selection.

![Scene Hierarchy panel with entities](screenshots/scene-hierarchy-panel.png)

### Creating Entities

**Right-click in empty space:**
- **Create Entity** - Create a new entity with default components (Tag, Transform, UUID, Hierarchy)
- **Create Template** - Browse and instantiate entity templates

**Keyboard:**
- **Ctrl+Shift+N** - Create new entity

### Selecting Entities

- **Left-Click** - Select a single entity
- **Ctrl+Click** - Add/remove entity from selection
- **Click Empty Space** - Deselect all

Selected entities are highlighted in orange.

### Entity Operations

**Right-click on an entity:**
- **Duplicate** (Ctrl+D) - Create a copy
- **Delete** (Delete key) - Remove entity

---

## Inspector Panel

The Inspector displays and allows editing of all components attached to the selected entity. Each component type has a specialized editor interface.

![Inspector panel showing multiple components](screenshots/inspector-panel-components.png)

### Component Headers

Each component has a collapsible header showing:
- Component type name
- Collapse/expand arrow
- **Remove button (X)** - Delete the component (not available for Transform/Tag)

![Component header with remove button highlighted](screenshots/component-header-remove.png)

### Transform Component

**Non-removable.** Defines the entity's position, rotation, and scale.

- **Position** (X, Y, Z) - Place in the scene. An entity with a parent counts from its parent
- **Rotation** (X, Y, Z) - Turn around each axis in degrees. 2D games only use Z
- **Scale** (X, Y, Z) - Size multiplier

**Features:**
- Drag values to adjust incrementally
- Click and type for precise values
- Right-click for reset options
- Linked to viewport gizmos


### Sprite Component

Renders a textured or colored quad.

- **Texture** - Drag & drop from Content Browser
- **Color** - RGBA color picker with tint control
- **Size** (Width, Height) - Sprite dimensions in world units
- **Use Texture Size** - Button to match sprite size to texture dimensions
- **Sorting Layer** - Render order layer name
- **Order in Layer** - Render priority within layer

**Presets:**
- **White Square** - Default white sprite
- **Colored Sprite** - Common solid colors (Red, Green, Blue, Yellow)

![Sprite component with texture loaded](screenshots/sprite-component.png)

### Velocity Component

Adds constant velocity to entity position each frame.

- **Velocity** (X, Y) - Movement speed in units per second
- **Enable Rotation** - Align sprite with velocity direction

**Presets:**
- **Stationary** (0, 0)
- **Move Right** (5, 0)
- **Move Up** (0, 5)
- **Diagonal** (3.5, 3.5)

![Velocity component with presets dropdown](screenshots/velocity-component.png)

### Rigidbody Component

Makes a flat object fall, bounce and get pushed while the scene plays. For 3D objects there is a
Rigidbody (3D) of its own. Both live in the same world and can touch.

- **Body Type**
  - **Static** - Immovable, infinite mass (walls, floors)
  - **Dynamic** - Full physics simulation (player, enemies)
  - **Kinematic** - Velocity-controlled, no physics forces (platforms)
- **Fixed Rotation** - Prevent physics rotation
- **Gravity Scale** - Multiply global gravity (0 = no gravity, 1 = normal)
- **Linear Damping** - Slow down over time (air resistance)
- **Angular Damping** - Slow rotation over time

**Presets:**
- **Static Wall**
- **Dynamic Object** (player/enemy)
- **Kinematic Platform**
- **Zero Gravity**

**Warning:** Requires a Collider component to work!

![Rigidbody component with body type dropdown](screenshots/rigidbody-component.png)

### Collider Component

Physics collision shape.

- **Type** - Circle, Box or polygon
- **Size** (Width, Height) - Collider dimensions
- **Offset** (X, Y) - Position offset from transform
- **Is Sensor** - Detect collisions without physical response (triggers)
- **Density** - Mass per unit area
- **Friction** - Surface friction (0 = ice, 1 = rubber)
- **Restitution** - Bounciness (0 = no bounce, 1 = perfect bounce)

![Box Collider component with visualization in viewport](screenshots/box-collider-component.png)


### Rigidbody (3D) Component

Makes an object fall, bounce and get pushed in a 3D scene while it plays. Adding it also adds a
collider that fits the mesh.

- **Kind** - Static never moves, Kinematic moves as the game says and pushes what is in its way, Dynamic falls
- **Own mass** - Off works the weight out from the size and density of the collider
- **Gravity** - 1 is normal, 0 floats, and below 0 it falls upwards
- **Air drag**, **Turn drag** - How fast it stops moving and turning by itself
- **Can't move**, **Can't turn** - Along or around the axes of the world. For a player, use a Character component instead
- **Switched on** - Off: it stays where it is, and nothing touches it

While the scene plays, the last line shows the weight, the speed, and whether the object is asleep.

### Collider (3D) Component

The solid shape of an object. Without a Rigidbody (3D) it is scenery, fixed in place.

- **Shape** - Picking one fits it to the mesh
  - Box, sphere, capsule and cylinder are the fastest
  - Mesh follows every hole and dent. For scenery only
  - Shrink-wrap has no holes and dents. For rocks, furniture and whatever else falls
- **Fit to the mesh** - Sets the size and offset again
- **Pick the best shape** - Pillar looks at the mesh and decides
- **Grip** - 0 slides like ice, 1 grips like rubber
- **Bounce** - 0 doesn't bounce, 1 bounces back as high as it fell from
- **Rolling** - How soon a ball on it comes to rest: 0 never, 0.02 on a hard floor, 0.1 on grass
- **Density** - Kilograms per cubic metre. Water is 1000, wood about 600, steel 7800
- **Sensor** - Lets everything through
- **What it touches** - Categories, so that some things ignore others. A group comes before them

Colliders on objects below a Rigidbody (3D) belong to it and move with it as one piece.

The viewport outlines colliders: blue, green when selected, yellow for sensors. **C** hides the
outlines of what isn't selected.

### Character Component

Makes an object walk like a person in a game: up stairs and slopes, on lifts, and it jumps. It never falls over.
**Entity → Character** makes a complete one. On an object that has none, the component adds a capsule to stand in.

- **Steer it** - Only while the scene plays: walk with the arrow keys, and jump with the space bar
- **Step height**, **Steepest** - What it walks up without a jump. It slides down what is steeper
- **Quickness**, **Turns** - How fast it starts and stops, and how fast it turns to look where it goes
- **Jump height**, **Air control**, **Gravity** - How it jumps
- **Late jumps**, **Early jumps** - Small kindnesses at edges and before landing
- **Mass**, **Strength** - How hard it presses and pushes
- **Switched on** - Off: nothing touches it, and it stays where it is

### Joint Component

Connects an object to the body above it in the hierarchy, or to another one that you pick. Both need a
Rigidbody of the same kind. The viewport shows joints as pink lines.

- **Kind** - Hinge for doors, knees and wheels, ball for shoulders, slider for lifts, fixed, or rope
- **Place**, **Axis** - Where the joint is, and which way it turns or moves
- **Has limits** - How far it can go, counted from the pose in which it starts
- **Motor** - Holds goes to its target and stays there, like a muscle. Runs keeps turning, like an engine
- **They touch** - Off: the two pass through each other, because they usually overlap at the joint

### Creature, Leg and Muscles Components

A **Creature** component on a body makes it walk on the legs below it. The last object of each leg needs a
**Leg** component. Pillar finds the rest of the leg and measures it. The viewport shows the legs as light blue lines.

- **Walks**, **Turns** - Where to. Usually the game sets these
- **Fastest**, **Step time** - "Pillar decides" goes by the length of the legs
- **Step height**, **Height** - How high it lifts its feet, and how high it stands
- **Firmness**, **Bounce**, **Strength** - How its body swings on its legs
- **From above** - For flat games that are seen from above
- **Climbs** - Walks up walls and along ceilings
- **Try it out** - Opens the Creature Workshop

**Muscles** give the joints motors, and nothing else then holds the creature up. It needs a brain that was trained
for its body. Give one to a boss or a few big creatures, not to a crowd.

### Animator and Feet Components

An **Animator** component plays motions on the bones below it. Importing a character with motions adds one to
its top object. While the character is selected, the viewport shows its bones as yellow lines.

- **Preview in the viewport** - Plays while the character is selected, without changing the scene
- **Motion** - What it plays. Without one, the motions by speed play
- **Loops**, **Stays at end** - What happens at the end of the motion
- **Plays**, **Tempo**, **Fade time** - Tempo 1 is as it was made. Fade time is how long it takes to go over to another motion
- **Starts at** - Give each one in a crowd another number, and they don't march in step
- **Travels** - When a motion carries the hips along, the object goes that way itself
- **Motions by speed** - Standing, walking and running. Pull **Moves at** to see how they are mixed. Usually the game sets it
- **Layers** - Motions for a part of the body, such as an arm that waves while the legs walk

**Feet** puts the feet on stairs, slopes and stones with a collider. This works in play mode. Pillar guesses which
bones are the feet; the list shows them.

To let a character hold something, drag it onto the hand in the Scene Hierarchy.

### Real Body Component

For people with an Animator: they stumble when something hits them, catch themselves or fall, and get up again.
Adding it looks for the brain and the motions in the project and fills them in.

- **Brain** - Keeps the balance. Without one, they go down like a doll
- **Always real** - Moves with muscles all the time, and not only after a hit. Costs more
- **Minds hits**, **Landing** - How hard a hit or a fall has to be before the real body takes over
- **Strength**, **Mass** - Of the muscles, and of the whole person
- **Knocked out** - Goes down, and stays down until this is off again
- **Gets up**, **After**, **From back**, **From front** - Whether, when and with which motions
- **Push** - Only while the scene plays: a shove in the direction in which you look

The line above the button tells what they are doing. Pink lines are the joints of the real body.

### Mesh (3D) Component

Draws a 3D mesh.

- **Mesh** - Pick one of the built-in shapes, or drag a `.mesh` file from the Content Browser
- **Materials** - One for each part of the mesh. **New material** makes a file in `assets/materials`

The material's own settings are below it: colour, textures, roughness, metal, glow and see-through. Changing a material changes every object that uses it.

**Shadow** can be switched off for single objects. See-through materials never cast one.

### Sun (3D) Component

Light for 3D meshes. Turn the entity to change where the light comes from; its position means nothing. Sky light also reaches the sides that face away from the sun.

- **Shadows** - Whether things keep its light from what is behind them
- **Up to** - How far from the camera there are shadows. Shorter makes the near ones sharper

With several suns, the strongest casts the shadows and sets the sky light. The others only add light.

### Lamp (3D) Component

Light for 3D meshes that shines from one place, like a light bulb or a torch.

- **Kind** - A lamp shines in every direction, a spotlight where the object points
- **Colour**, **Strength** - 1 is as bright as the sun at a distance of 1. Twice as far away is a quarter of that
- **Range** - Nothing farther away is lit. The viewport shows it while the lamp is selected. A small range is faster
- **Beam angle**, **Bright middle** - Spotlight only: how wide the beam is, and the part of it with the full strength
- **Size** - How large the glowing part is. The larger, the softer its shadows
- **Shadows**, **Start** - Whether things keep its light from what is behind them, and how far from the lamp that begins. A spotlight costs less than a lamp that shines in every direction

Up to 128 lamps can light one picture. If there are more, the nearest are used.

### Camera Component

Makes entity act as a rendering camera.

- **Projection** - 2D (orthographic) or 3D (perspective)
- **Field of View**, **Near** - Perspective only: how wide the camera sees, and how close things may come
- **Orthographic Size** - Height of the visible area in world units
- **Primary** - Mark as the active rendering camera
- **Fixed Aspect Ratio** - Maintain aspect ratio on window resize

**Note:** Scenes must have exactly one primary camera.

![Camera component with primary toggle](screenshots/camera-component.png)

### Animation Component

Plays sprite animations using animation clips.

- **Animation Clip** - Select animation asset from dropdown
- **Current Animation** - Display name of active animation
- **Playing** - Playback state indicator
- **Playback Speed** - Speed multiplier (1.0 = normal speed)

**Controls:**
- **Play** - Start animation playback
- **Pause** - Pause animation
- **Stop** - Stop and reset to first frame

![Animation component with clip selected](screenshots/animation-component.png)


### Adding Components

Click **"Add Component"** button at bottom of Inspector to open component menu.

**Available Components:**
- Mesh (3D)
- Sun (3D)
- Lamp (3D)
- Velocity
- Rigidbody
- Rigidbody (3D)
- Collider (3D)
- Joint
- Creature
- Leg
- Muscles
- Animator
- Feet (beside an Animator)
- Box Collider
- Circle Collider
- Sprite
- Camera
- Animation
- Bullet
- XP Gem

![Add Component dropdown menu](screenshots/add-component-menu.png)

### Removing Components

Click the **X button** in the component header. Transform components cannot be removed.

---

## Viewport Panel

The Viewport displays your scene with real-time rendering. It supports camera navigation, entity selection, and transform manipulation.

![Viewport panel with entities visible](screenshots/viewport-panel.png)

### Viewport Controls

#### Camera Navigation

- **Middle Mouse Button (Hold)** - Pan camera
- **Mouse Wheel** - Zoom in/out
- **F Key** - Focus on selected entity
- **Alt+Mouse Wheel** - Fine zoom control

#### 3D View

Press **3** or **3D view** in the toolbar. Opening a scene picks 2D or 3D by its camera.

- **Right Mouse Button (Hold)** - Look around. While holding it, **W A S D** fly, **Q** and **E** go down and up, **Shift** is faster and the **Mouse Wheel** changes the speed
- **Middle Mouse Button (Hold)** - Slide sideways, up and down
- **Alt+Left Mouse Button** - Circle around what you look at
- **Mouse Wheel** - Move closer or away
- **F Key** - Focus on the selected entity and its children
- **H Key** - Back to the start

The red, green and blue lines are the X, Y and Z axes. The numbers in the corner show how long the CPU and the GPU take per frame and how many draw calls and triangles there are; **Stats** in the toolbar hides them. **World axes** switches the move and rotate handles between the world's directions and the object's own.

#### Entity Selection

- **Left-Click** on entity - Select entity
- **Ctrl+Left-Click** - Multi-select toggle
- **Click Empty Space** - Deselect all

Selected entities are highlighted with a **bright orange outline** (4-line box).

![Viewport showing selected entity with orange outline](screenshots/viewport-selection-outline.png)

### Viewport Toolbar

Located at the top of the viewport:

- **Play Button** ▶ (Ctrl+P) - Enter play mode
- **Pause Button** ⏸ - Pause simulation
- **Stop Button** ⏹ (Ctrl+Shift+P) - Exit play mode
- **Gizmo Mode Buttons** - Switch between transform tools (W/E/R)

![Viewport toolbar highlighted](screenshots/viewport-toolbar.png)

### Selection Highlighting

Selected entities are rendered with a bright orange box outline:
- 4 lines: top, bottom, left, right
- Color: (1.0, 0.7, 0.0, 1.0) - Orange
- Renders on top of all entities
- Visible even when entity is behind others

---

## Content Browser Panel

The Content Browser provides a file explorer for your project assets. It displays textures, audio files, scenes, and other resources.


### Navigation

- **Double-Click Folder** - Navigate into folder
- **Back Button** - Return to parent directory
- **Root Directory** - Project `assets/` folder

### Asset Types

Every file gets a small `.meta` file beside it with its permanent ID and import settings. **Keep and commit these files.** Rename and delete assets here and not in Explorer, so that the `.meta` file goes along.

#### Textures (PNG, JPG, TGA)
- **Right-Click > Import Settings** - Pixel art or smooth, colour or data, and compression. Keep pixel art for sprites and sprite sheets; use smooth and compression for textures on 3D models
- **Thumbnail Preview** - Visual preview of image
- **Drag to Inspector** - Add to Sprite component texture slot
- **Double-Click** - Open in external image editor (if configured)

#### Audio Files (WAV)
- **Waveform Icon** - Audio file indicator
- **Drag to Inspector** - Add to Audio Source component

#### Scene Files (.scene.json)
- **Double-Click** - Open scene in editor

#### 3D Models (.glb, .gltf) and Prefabs (.prefab.json)
- **Double-Click** - Import the model, or add the prefab to the scene

#### Animation Files (.anim.json)
- **Drag to Entity in hierarchy** - Add to Animation component

#### Motions (.motion)
- How the bones of a character move, such as walking. The import makes one from each animation of a model. Pick it in the Animator component, or drag it there

#### Brains (.brain)
- What a creature has learned about walking. Pick it in the Muscles component, or make one in the Creature Workshop

![Content Browser showing asset folders](screenshots/content-browser-panel.png)


### Importing 3D Models

1. In Blender, use **File > Export > glTF 2.0** and keep the default settings. The format **glTF Binary (.glb)** puts everything in one file. Turn **Compression** off.
2. In the editor, use **File > Import 3D Model** and choose the file.

The model appears in the scene, selected. Its meshes, pictures, materials, motions and a prefab are in `assets/models/<name>`. Double-click the prefab to add the model again.

After changing the model in Blender, export and import it again. The files are updated in place and everything that uses them keeps working. Files that you changed yourself are left alone, and the Console says so.

The Console also lists what the engine can't use yet and leaves out, such as cameras and shape keys. Skeletons and animations come along: the bones become objects, and each animation a `.motion` file. Name the animations Idle, Walk and Run, and the character stands, walks and runs without any more work. Lamps and suns come along. Pillar turns their strengths into its own units, so check them in the Inspector if the model looks too bright or too dark.

### Asset Operations

**Right-Click on Asset:**
- **Rename** - Change asset filename
- **Delete** - Move to system trash
- **Show in Explorer** - Open file location in Windows Explorer
- **Copy Path** - Copy relative asset path to clipboard

**Right-Click in Empty Space:**
- **Create Folder** - Create new subdirectory
- **Import** - Open system file dialog to import assets
- **Refresh** - Reload directory contents

---

## Console Panel

The Console displays runtime log messages with filtering and search capabilities.

![Console panel with log messages](screenshots/console-panel.png)

### Log Levels

- **Trace** - Detailed debug information (gray)
- **Info** - General information (white)
- **Warning** - Non-critical issues (yellow)
- **Error** - Critical errors (red)

### Console Controls

- **Clear** - Remove all log entries
- **Filter Buttons** - Toggle visibility by log level
  - Trace
  - Info
  - Warning
  - Error
- **Auto-Scroll** - Automatically scroll to newest messages

### Using the Console

The console automatically displays:
- Scene loading/saving messages
- Asset loading messages
- Physics warnings
- Script errors
- Custom log messages from your game code

**Example Custom Logging:**
```cpp
ConsolePanel::Log("Controls:", LogLevel::Info);
ConsolePanel::Log("  - Middle Mouse: Pan viewport", LogLevel::Trace);
```

---

### Sprite Sheet Editor Panel

For importing sprite sheet atlases.


#### Importing Sprite Sheets

1. **Load Texture** - Select sprite sheet image, drag and drop also support from content browser panel
2. **Configure Grid:**
   - **Cell Width/Height** - Size of each sprite in pixels
   - **Spacing** - Pixels between sprites
   - **Padding** - Starting position in texture
3. **Preview Grid** - Overlay shows slice boundaries
4. **Add to Frame Library** - Create individual frame from selected cell in preview grid
5. **Export to Animation** - Create animation clip from sequence (Can then be viewed in the content browser and in the Animation Editor)

![Sprite Sheet Editor panel](screenshots/sprite-sheet-editor-panel.png)

## Animation System

PillarEditor includes comprehensive sprite animation tools for frame-by-frame animation.

### Animation Manager Panel


#### Creating Animation Clips

1. Once frame library is complete in the **Sprite Sheet Editor**, Click **"Export to Animation"**, the clip will be then available in the animation editor as well as in your assets/animations, the json will be visiblel.
3. In the Animation editor, you can:
   - Duplicate frames
   - Set frame duration (seconds per frame)
   - Reorder frames by dragging
4. **Set Properties:**
   - **Looping** - Repeat animation
   - **Speed** - Playback speed multiplier
5. **Save Clip** - Saves as `.anim.json` file

#### Animation Clip Properties

- **Clip Name** - Display name
- **Total Duration** - Sum of all frame durations
- **Frame Count** - Number of frames
- **Default Loop** - Enable looping

![Animation clip editor with frames](screenshots/animation-clip-editor.png)



### Using Animations in Game

1. Add **Animation Component** to entity
2. Add **Sprite Component** to entity (required)
3. Select animation clip in component dropdown
4. Animation plays automatically in play mode

**Code Example:**
```cpp
// Playing animations via script
auto& anim = entity.GetComponent<AnimationComponent>();
anim.Play("walk_right");
anim.SetSpeed(1.5f);

// Animation events
anim.OnAnimationComplete = [](entt::entity e) {
    // Animation finished
};
```

---

## Entity Templates

Templates are reusable entity presets that speed up development. Create once, instantiate many times.

### Template Library Panel

### Creating Templates

**Method 1: From Scene Hierarchy**
1. Set up an entity with desired components
2. Right-click entity in hierarchy
3. Select **"Save as Template"**
4. Name the template

**Method 2: JSON Files**
Create `.template.json` files in `assets/templates/`:
```json
{
    "name": "Player",
    "description": "Playable character template",
    "components": {
        "Transform": { "Position": [0, 0], "Scale": [1, 1] },
        "Sprite": { "Color": [0.2, 0.8, 0.3, 1.0] },
        "Velocity": { "Velocity": [0, 0] },
        "Rigidbody": { "BodyType": "Dynamic" },
        "CircleCollider": { "Radius": 0.5 }
    }
}
```

### Using Templates

**Method 1: Template Library Panel**
1. Browse templates in Template Library
2. Click **"Instantiate"** button

**Method 2: Scene Hierarchy**
1. Right-click in Scene Hierarchy
2. Select **"Create from Template"**
3. Choose template from list

### Built-in Templates

PillarEditor includes common templates:
- **Player** - Character with physics and collision
- **Enemy** - Basic enemy setup
- **Wall** - Static physics obstacle
- **Collectible** - Item with trigger collider
- **Bullet** - Projectile with lifetime
- **Camera** - Standard game camera

![Template Library panel showing templates](screenshots/template-library-panel.png)


---

## Working with Scenes

### Scene File Format

Scenes are saved as JSON files (`.scene.json`) containing:
- Entity hierarchy
- Component data
- Scene settings
- Asset references

**Recommended Location:** `assets/scenes/Level1.scene.json`

### Creating New Scenes

1. File → New Scene (Ctrl+N)
2. Confirms save of current scene if modified
3. Creates empty scene with default camera

### Opening Scenes

**Method 1: File Menu**
- File → Open Scene (Ctrl+O)
- Navigate to `.scene.json` file

**Method 2: Content Browser**
- Double-click scene file

### Saving Scenes

- **Save** (Ctrl+S) - Quick save to current file
- **Save As** (Ctrl+Shift+S) - Save with new filename

**Best Practice:** Save frequently! The editor has auto-save, but manual saves ensure data safety.


---

## Creature Workshop

Open it with **View → Creature Workshop** or **Try it out** in the Inspector, and select a creature. A copy of it
walks on the spot, so that you see at once what a setting does. Drag the picture to look around.

- **Speed**, **Turn** - What the copy should do
- **Push**, **Knock over**, **Tear off a leg**, **Bumps** - How well it copes

### Your First Creature

1. **Entity → Creature → Spider** puts one in the scene.
2. Change its settings in the Inspector while you watch it in the workshop.
3. Move its hips, knees and feet, make the legs longer, or duplicate one. The workshop starts again with the new body.
4. Drag it into the Content Browser to keep it as a prefab.

### Teaching It to Walk With Muscles

1. Click **Give it muscles**.
2. Click **Train**. Hundreds of copies practise at the same time, while you go on working. It takes 10 to 20 minutes and uses the whole processor.
3. Watch the curves: the score goes up, and the number of falls goes down. The copy in the window always has the newest brain.
4. **Keep this brain** writes a `.brain` file and gives it to the creature. **Throw it away** changes nothing.

A brain belongs to one body. Small changes are fine. After adding or removing a leg, or making the legs much
longer, train it again.

---

## Play Mode

Play Mode allows you to test your game directly in the editor without building.

![Editor in play mode with play button highlighted](screenshots/play-mode-active.png)

### Entering Play Mode

**Methods:**
- Click **Play Button** ▶ in viewport toolbar
- Press **Ctrl+P**

**What Happens:**
1. Current scene state is backed up
2. All game systems activate (physics, audio, animation)
3. Viewport switches to game camera
4. Editor UI remains active for debugging

### Play Mode Features

- **Full Physics Simulation** - Things fall, bounce and get pushed, in 2D and 3D
- **Input Handling** - WASD, mouse, etc. work as in game
- **Audio Playback** - Sounds play with 3D positioning
- **Animation Playback** - Sprite animations play
- **Live Inspector** - Watch component values update in real-time

**Warning:** Edits made in play mode are NOT saved!

### Pausing Simulation

Click **Pause Button** ⏸ or press **Ctrl+Shift+Pause** to pause simulation:
- Physics stops updating
- Audio pauses
- Animations freeze
- Inspect entity states without changes

Click pause again to resume.

### Exiting Play Mode

**Methods:**
- Click **Stop Button** ⏹ in toolbar
- Press **Ctrl+Shift+P**

**What Happens:**
1. Simulation stops
2. Scene state is restored to pre-play snapshot
3. All temporary runtime changes are discarded
4. Editor camera is restored

---

## Transform Gizmos

Gizmos are visual tools for manipulating entity transforms directly in the viewport.

![All three gizmo types shown side-by-side](screenshots/gizmos-move.png)
![All three gizmo types shown side-by-side](screenshots/gizmos-rotate.png)
![All three gizmo types shown side-by-side](screenshots/gizmos-scale.png)

### Gizmo Modes

| Mode | Hotkey | Icon | Purpose |
|------|--------|------|---------|
| **Translate/Move** | W | ⊕ | Move entity position |
| **Rotate** | E | ⟲ | Rotate entity |
| **Scale** | R | ⊡ | Change entity size |

### Using Translate Gizmo

- **Red Arrow (X-axis)** - Drag to move horizontally
- **Green Arrow (Y-axis)** - Drag to move vertically
- **Blue Square/ White dot(Center)** - Drag to move in any direction

**Snapping:**
- Hold **Ctrl** while dragging to snap to grid (configurable increment)

### Using Rotate Gizmo


- **White Circle** - Drag around circle to rotate
- Shows angle indicator as you drag

**Snapping:**
- Hold **Ctrl** to snap to 15-degree increments

### Using Scale Gizmo

- **Red Handle (X-axis)** - Scale width
- **Green Handle (Y-axis)** - Scale height
- **Yellow Square (Center)** - Uniform scale (proportional)

**Snapping:**
- Hold **Ctrl** to snap to 0.1 increments

### Gizmo Settings

Gizmos are fully integrated with:
- **Undo/Redo** - All gizmo operations can be undone (Ctrl+Z)
- **Multi-Select** - Transform multiple entities at once (moves all selected entities)
- **Coordinate Space** - Local vs. World space toggle (future feature)

---

## Undo/Redo System

PillarEditor includes a comprehensive undo/redo system for all editing operations.

### Supported Operations

- **Transform Changes** - Position, rotation, scale
- **Component Edits** - Any component property change
- **Entity Creation/Deletion**
- **Component Add/Remove**
- **Hierarchy Changes** - Parenting operations

### Using Undo/Redo

**Undo:**
- Edit → Undo
- **Ctrl+Z**

**Redo:**
- Edit → Redo
- **Ctrl+Y** or **Ctrl+Shift+Z**

### Command History

The editor maintains a history of the last **100 commands**. Older commands are automatically removed to save memory.

---

## Keyboard Shortcuts

### General

| Shortcut | Action |
|----------|--------|
| **Ctrl+N** | New Scene |
| **Ctrl+O** | Open Scene |
| **Ctrl+S** | Save Scene |
| **Ctrl+Shift+S** | Save Scene As |
| **Ctrl+Z** | Undo |
| **Ctrl+Y** | Redo |
| **Ctrl+D** | Duplicate Entity |
| **Delete** | Delete Entity |

### Viewport

| Shortcut | Action |
|----------|--------|
| **MMB (Hold)** | Pan Camera |
| **Mouse Wheel** | Zoom In/Out |
| **F** | Focus on Selected Entity |
| **W** | Translate Gizmo Mode |
| **E** | Rotate Gizmo Mode |
| **R** | Scale Gizmo Mode |

### Entity Hierarchy

| Shortcut | Action |
|----------|--------|
| **Ctrl+Click** | Multi-Select Toggle |

### Gizmo Modifiers

| Shortcut | Action |
|----------|--------|
| **Ctrl+Drag** | Snap to Grid/Increment |

---

## Tips & Best Practices

### Organization

1. **Use Meaningful Names** - Name entities descriptively ("Player", "Enemy_Goblin", "Wall_Left")
2. **Layer Your Sprites** - Use Sorting Layers to control render order
3. **Folder Structure** - Organize assets into `textures/`, `audio/sfx/`, `audio/music/`, `scenes/`



### Debugging

1. **Watch the Console** - Check for warnings/errors regularly
2. **Use Inspector in Play Mode** - Watch values update live
3. **Selection Highlighting** - Orange outlines help identify selected entities
4. **Pause to Inspect** - Use pause button to freeze simulation and examine state

### Component Setup

1. **Transform First** - Set position/scale before adding other components
2. **Physics Pairs** - Always pair Rigidbody with a Collider
3. **Sprite + Animation** - Animation requires Sprite component
4. **Test Colliders** - Use play mode to verify collision shapes

### Asset Management

1. **Relative Paths** - Keep all assets in `assets/` folder
2. **PNG for Transparency** - Use PNG for sprites with alpha channel
3. **WAV for Audio** - Only WAV format is currently supported
4. **Scene Backups** - Keep backup copies of important scenes
5. **Version Control** - Use Git to track scene and asset changes

---

## Appendix

### File Formats

#### Scene File (.scene.json)
JSON format containing:
- Entity list with UUIDs
- Component data for each entity
- Hierarchy relationships
- Asset references (paths)

#### Animation Clip (.anim.json)
JSON format containing:
- Frame list with texture paths
- Frame durations
- Looping flag
- Total duration

#### Entity Template (.template.json)
JSON format containing:
- Template name and description
- Component type list
- Default component values

### Asset Paths

PillarEditor uses relative paths from project root:
- Textures: `assets/textures/`
- Audio: `assets/audio/`
- Scenes: `assets/scenes/`
- Animations: `assets/animations/`
- Templates: `assets/templates/`

During development, the editor searches:
1. `PillarEditor/assets/` (for editor testing)
2. `assets/` next to executable (for distribution)

---

## Getting Help

### Resources

- **Engine Guide**: See `USERS_GUIDE.md` for Pillar Engine API reference
- **Installation**: See `INSTALLATION_GUIDE.md` for build instructions

### Feature Requests

We welcome suggestions! Consider:
- What problem does it solve?
- How would the UI/UX work?
- Is there a workaround currently?

---

**End of PillarEditor User's Guide**

*Happy game making!*
