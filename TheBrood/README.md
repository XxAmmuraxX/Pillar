# The Brood

A demo of two kinds of creatures: the Matriarch, who is twelve metres high and walks through a street on eight limbs,
and her children, who live in a house there and copy whatever you do.

It is not a game. There is no story and nothing to win. It shows how they move, how they decide what to do, and which
systems work behind that. Nothing in it is an animation that somebody made: every step, every turn of a head and every
hand on a wall is worked out in the moment it happens.

## Start it

Build the target `TheBrood`, then double-click [`scripts/Play-TheBrood.cmd`](../scripts/Play-TheBrood.cmd), or:

```powershell
cmake --build --preset windows-release --target TheBrood
.\bin\Release-x64\TheBrood\TheBrood.exe
```

Use headphones if you have some. You hear where they are.

## What there is to see

| Scene | What it shows |
|---|---|
| **Move her yourself** | You tell the Matriarch where to go, how to move and what to look at. **Begin here** |
| **Her twin with real muscles** | Two of her walk down the street. One is worked out, and the other only has her own muscles and a brain that has practised |
| **She looks at you** | She comes along, notices you, and brings her face to yours |
| **She climbs onto a house, and hunts** | She settles on a roof, sees you, and you run |
| **One of her children** | You stand in a dark hallway with two of them. They watch you and copy you |
| **Walk around among them** | The street and the house, with everybody in it doing what they want |
| **A birth** | How something new gets out of her, unfolds, and takes its first steps |
| **Look at them from all sides** | Only the models |

### Keys that work everywhere

| Key | What it does |
|---|---|
| **X** | X-ray: draws what the systems do over the picture |
| **V** | X-ray without their skin, so that only the lines are left |
| **Z** | Slow motion |
| **P** | Like a drawing, or plain. Where you walk around yourself, use the box in the panel |
| **F1** | Hides the panel |
| **Esc** | Back to the menu |

### Move her yourself

| Key | What it does |
|---|---|
| **F2** to **F8** | Walk, crawl, climb, hunt, look closely, rest, hang between houses (first she goes to where all of her limbs find a roof) |
| Left mouse button | She goes to that place. Click on a roof, and she climbs onto the house |
| **Space** | She stands still, or goes on |
| **B** | Pushes her, as if a truck had hit her. She catches herself |
| **C** | Two of her children play around her |
| **H** | Takes her weight away, and gives it back. Without it, her body only glides along. The slider *Weight* does more |
| **1** to **7** | Cameras that go along: beside her, her other side, her belly, her face, in front, behind, above |
| Right mouse button + **W A S D Q E** | Fly around |

Try the box *Stays still while her body moves* in the panel. With it, her head stays where it is in the air while her
body walks on below it, like the head of a bird. Without it, you see how much it would shake.

Press **H** while she walks, and once more after a few steps. With her weight, she leans over the feet that stay before a
heavy one lifts, every step pushes her on, and her shoulder sinks while the huge arm hangs from it. Together with the X-ray
you see how much each foot carries.

### Her twin with real muscles

One of them is the Matriarch as everywhere else in this demo. Pillar works out where her body is, and her legs follow.
Nothing can throw her over, because nothing really holds her up.

Her twin has a weight in every bone and a motor in every joint, 33 bodies altogether. Only her feet hold her
up. If they stood in the wrong place, twenty tons would fall over. If she does fall, she gets up again after a while.

| Key | What it does |
|---|---|
| **Space** | They stand still, or go on |
| **B** | Pushes both from the side. At 7 metres per second (the slider *How hard*), the twin catches herself with her brain, and falls over without it |
| **N** | Takes the twin's brain away, and gives it back. Without it, her muscles only follow the walk that Pillar works out |
| **H** | Takes the weight of the other one away, and gives it back |
| **R** | They begin again |
| **1** to **7** | Cameras: in front, from the side, between them, each of them, behind, above |

The panel compares how fast they walk, how much they sway and lean, and how often they have fallen. Press **X** to see how
much each foot carries.

### One of her children, and the street

You are a small person here. **W A S D** walk, **Shift** runs, **Ctrl** crouches, **Q** and **E** lean, **Space** jumps,
**F** opens doors and switches lamps, **T** is a torch and **G** coughs. In the hallway, **F2** to **F7** tell the children
what to do, and **1** to **4** show them from outside.

Things to try with a child:

- **Crouch.** It lowers itself to your height. Lean, and it tilts its head.
- **Cough.** After a moment it coughs too. It is bad at it, and gets better.
- **Open a door** while it watches. Later it tries that itself. At first it only rattles at the handle.
- **Turn around.** It comes closer whenever you don't look at it.
- **F7.** It tries to stand on two legs like you. It learns that while you watch: the panel shows how many lessons it
  has had and how long it stays up.

In the street, she hears and sees you. If you hide in the house, she looks for you through the windows. Then she breaks one
and feels for you with her long hand.

## The colours of the X-ray

| Colour | What it means |
|---|---|
| Green | A limb that carries weight, and the area between all of them. While her middle is above that area, she is in balance. The larger the dot below a foot, the more it carries |
| Green with a white middle | The point where all of her weight rests. It pushes her away from itself, along the dashed line |
| White | A limb in the air with the curve that it follows, or a head on its way |
| Light blue | A head that is perfectly still, and what it looks at |
| Pink | An arm that feels around. A dot: it touches something |
| Yellow | An arm that reaches for a place or holds on to it |
| Violet | The way that somebody takes, and where the body has been |
| Red | You, and who sees you |
| Orange | A noise. Whoever is inside of its ring hears it |

## The systems

Those in the upper table belong to the engine, so every game can use them. They know nothing about this demo.

| In `Pillar` | What it does |
|---|---|
| `CreatureSystem` | Legs. Finds a place for every foot, lifts one after the other, keeps the body up, and shifts its weight from foot to foot. Limbs can hold on to walls and roofs, and a hand can be a foot for a while |
| `BodySystem` | Necks that hold a head still, arms that feel, reach and hold, and soft parts that swing |
| `LegSolver`, `NeckSolver` | Bend a row of bones so that its end is where it has to be |
| `WayMap` | Finds the way through a house, around corners and up the stairs |
| `Muscles`, `WalkingSchool` | Legs with real weight and motors, and the school in which they learn to walk |
| `BrainTrainer`, `Brain` | Small brains that learn by trying |
| `PhysicsSystem` | Everything that falls, stands and gets pushed |
| `InkLinesEffect`, `StippleEffect` | The look of a drawing: dark lines around everything, and dots in a few colours |

These are in `src` here:

| File | What it does |
|---|---|
| `MotherBody`, `ChildBody` | Know the bones of a model, and which of them are legs, arms, necks and soft parts |
| `MotherMind` | How she moves. All seven ways are the same walk with other numbers: how high, how fast, how long a step takes |
| `Anchors` | Which roofs and walls her limbs hold on to |
| `Senses` | Eyes and ears. What is far away, low or in the dark takes longer to see |
| `MotherWill` | What she wants: strolls, listens, searches, looks into a house, reaches for you |
| `ChildMind`, `ChildWill` | The same for the children, only quick and never calm |
| `Copycat` | What a child has seen you do and wants to try as well |
| `Standing` | Standing upright, and the school in which a child learns it |
| `HouseBody`, `HouseWays` | Doors, lamps, places to hide, and where one can walk |
| `Player`, `Grip` | You: walking, crouching, leaning, and what your hands can do |
| `Stage` | The street with everything in it, and who hears what |
| `XRay` | The coloured lines |
| `Chapter...` | One file for each scene |
| `Film` | Makes a film of a scene |

### How she decides what to do

She has eyes and ears, and a number for how sure she is that you are there. A noise makes her stop and listen. A glimpse
of you makes that number grow, and it grows faster if you are near, upright, moving or in the light. When she is sure, she
comes. When she loses you, she searches where she saw you last, and forgets you after a while. You can watch that number in
the panel of *Walk around among them*.

### How a child copies you

`Player` writes a diary of what you do: crouches, opens a door, coughs. A child reads it, but only what it could have seen
or heard. It keeps up to four things in mind, waits a little, and tries one of them. Each try makes it better. Sometimes it
does something again much later, when nobody has done it.

### How a child learns to stand

`StandingSchool` lets 96 copies of the child try at the same time, in a small world where only balance counts. Whoever
stays up longer is right, and the brain moves a little towards that. That runs beside the picture and costs nothing you would
notice. The child gets a few more lessons for each try that you see.

## Changing something

- **How she moves:** the table in `MotherMind::GetGait`. One line for each way of moving.
- **How well they see and hear:** `Senses::Settings`, set in `MotherWill.cpp` and `ChildWill.cpp`.
- **What a child can copy:** `Deed` in `Copycat.h`, and what it then does in `ChildWill::Copy`.
- **The models and sounds** are made by programs too. See [`Art/Brood`](../Art/Brood/README.md).

## Making a film of it

These are read when the program starts:

| Variable | What it does |
|---|---|
| `BROOD_ROOM` | Begins with this scene, 1 to 8 |
| `BROOD_SPOT` | Where you stand in *Walk around among them*: 1 the street, 2 a room upstairs, 3 the hallway |
| `BROOD_KEYS` | Presses keys: `"5 X 0.1;8 @0.3,0.6"` presses X after five seconds for 0.1 seconds, and clicks after eight |
| `BROOD_FILM` | Writes a film with sound into this file. Needs [ffmpeg](https://ffmpeg.org) |
| `BROOD_FILM_FROM`, `BROOD_FILM_FOR` | From which second, and for how many |
| `BROOD_FILM_HEIGHT` | How high its picture is. A multiple of 180 |
| `BROOD_FILM_EYE` | `"x y z x y z"`: looks from the first place to the second one |
| `BROOD_SUN` | `"x y z"`: another direction for the light |
| `BROOD_LOG`, `BROOD_LOG2` | Writes down where her body, her head and her feet are, one line for each picture. The second one is for her twin |
| `BROOD_BRAIN` | Another brain for her twin, such as one that is still in training |
| `BROOD_SAVE_LEGS` | Writes the skeleton of her twin into this file. `TrainBrain matriarch` practises with it |
| `BROOD_TELL` | `1`: says every second what everybody does and what it costs |
| `BROOD_RACE` | `1`: as many pictures per second as possible |

`PILLAR_RENDERER=vulkan` works here too.

## Tests

`PillarTests` has them in the suites `MatriarchTests`, `ChildrenTests`, `SensesTests`, `CopycatTests`, `StandingTests`,
`HouseTests`, `HouseWayTests`, `XRayTests` and `MeshPiecesTests`. They let the creatures live for a while without a window and
measure them. One of them checks that the whole story still works: she hears you in the house, looks in, breaks the window,
and gets you out.

`src` is a library called `BroodParts`, and only `Main.cpp` is the program. That is how the tests can use all of it.
