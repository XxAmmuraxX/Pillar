# The look lab

Five places that always stay the same, for judging and adjusting how the engine looks. You walk around in one of them while
somebody works on the engine. What they change appears in front of you, and one key shows how it was before.

```
cmake --build build/release --target LookLab ImportModel
scripts\Play-LookLab.cmd
```

| Key | Place | What it is good for |
|---|---|---|
| F5 | Dark hallway | Few lamps, deep shadows, wood and wallpaper close up. In the style of P.T. |
| F6 | Test chamber | White walls. Every wrong tint, stain and step in the light shows. In the style of Portal |
| F7 | Foggy street | Air, flat daylight, and at night a torch. In the style of Silent Hill |
| F8 | Mansion hall | Many small warm lamps, polished stone, a chandelier. In the style of Resident Evil |
| F9 | Wide plain | Glaring sun, haze, great distances, and room for a giant. In the style of Shadow of the Colossus |

The hallway and the mansion hall also have a look *As before*: how they were when bulbs cast no shadows and hidden lamps stood in
for what a real lampshade does.

They are our own versions, with our own plans, pictures and signs. Nothing comes from those games.
[Art/Lab](../Art/Lab/README.md) says how they are made.

## Before and now

The lab always has two complete looks: **before** and **now**. The panel changes *now*.

| Key | |
|---|---|
| B | Shows before or now |
| V | Shows both, with a line between them that you can drag |
| N | From now on, *before* is what you see now |
| 1 to 9 | The views of this place, always from exactly the same spot |
| F12 | Takes a picture of every view of this place, and keeps the last series. A button in the panel does it for all places |
| P | Saves the picture, the spot and all settings in `shown/`, so that somebody can see what you mean |
| M | Turns every switch off and on, and measures what it costs |
| R | Everything in this place as it came: the look, the views, and nothing that you have put there. A button does it for all places, and another one takes it back |

Some places have more than one **look**, such as the foggy street at night or the wide plain in the evening. The buttons for them are
right below the views. A click changes *now*, and the right mouse button *before*.

*Save this look* writes into `saved/`, never into `places/`. So a reset always knows the original.

## Three ways to do the shadows of bulbs

**C** goes through them, from none to rays. The panel has buttons for them under *Compare*, and everything else about shadows is
under *Shadows*.

| Way | |
|---|---|
| Six flat pictures | The lamp looks out of the six sides of a box |
| Two bent pictures | It looks up and down, and each picture shows half of everything, like a mirror ball |
| Rays | No pictures. Every pixel looks along the way to the lamp. This needs Vulkan and a graphics card that can do it |

The lab starts with Vulkan if it can, and with OpenGL otherwise. A button under *What it costs* closes it and opens it again with
the other one. `PILLAR_RENDERER` (`vulkan` or `opengl`) decides if it is set.

## What the eye does

At the top of the panel, under *Eye*:

| Switch | |
|---|---|
| Glow | Some of all light spreads, so lamps glow. How bright a bulb itself is stands at each lamp, under *Lamps*: the brighter, the more glow |
| Gets used to the dark | And to bright places. The panel shows how bright what you see is. *Take this* means: here the light is right as it is |
| Very bright light | *Clear* or *Like film*. Film keeps the sun, the clouds and a lamp apart where clear shows white, and makes bright colours paler |
| No stripes in the dark | A bit of noise that nobody sees |

*Before* and *now* each have eyes of their own. After a jump to another view they have been there for a while already.

## Light that bounces off walls

The buttons *Off* and *On* are under *Compare*, and the sliders under *Light that bounces*. This needs Vulkan. Small measuring
points all around you catch the light with rays, and every surface asks those next to it.

| Slider | |
|---|---|
| How much | 1 is as much as there really would be. The hallway has 0.5, so that it stays gloomy |
| Flat light on top | Without bouncing, every corner gets the same flat light. With it, that light stands for the sky and only gets to where one can see the sky from. This much of it comes on top everywhere, as before |
| Points are apart | Closer together shows smaller things |
| Rays for each point | More is smoother |

What glows gives light, too. Where a place has a lamp for it already, such as the one inside of a bulb, the glow gives none, or it
would count twice.

## Darker corners

The buttons *Off* and *On* are under *Compare*, below those for light that bounces, and the sliders under *Darker corners*. Little of
the light from all around gets into corners, creases, and below things. The light of a lamp stays as it is, because it has shadows.

| Slider | |
|---|---|
| How dark | 1 is as much as there really would be |
| How wide | How far away something can be and still darken a place. Rooms look right with less than a metre, the street with more |
| Things are thick | The picture only shows their front. With more, there is more dark behind a pole |
| Straight light, too | Also darkens the light of lamps. That looks like drawn with a pencil |

*Only corners* in the light X-ray shows nothing but this, on white.

For it, the lab draws how far away everything is before anything else. That is *Distances first* under *Edges and details*. It
changes nothing that you see, and in the mansion hall it saves a quarter of the time.

## Mirrors, shiny floors and wet streets

The buttons *Off* and *On* are under *Compare*, and the sliders under *Mirrors*. Everything smooth shows what is around it: the
mirrors in the hallway, polished stone, glass and water. This needs Vulkan. Each pixel sends a ray to find out what it mirrors.

| Slider | |
|---|---|
| How much | 1 is as much as there really would be. The mansion hall has 2, because its floor should shine |
| How blurred | Rough surfaces blur what they show, the more the farther away it is |
| Up to this rough | A mirror is 0, and a dry street is almost 1. Rougher ones don't take part |
| As far as | What is farther away isn't in any mirror |

*Wet ground* is right below, and works with OpenGL, too. It is best seen in the foggy street, in the looks *Night* and *After rain*.
*How wet*, *Puddles* and *Puddles are apart* change the water. At night, every lamp draws a streak of light on the wet road, wherever
you stand. In a puddle you see the bulb itself, with a weak streak around it.

## Beams in the air

The buttons *Off* and *On* are under *Compare*, and the sliders under *Beams in the air*. Dust and fog throw back a little of the
light that passes through them. So you see the cone below a lamp, the moon through a window, and shadows in the middle of a room.

| Slider | |
|---|---|
| How strong | 1 is about as much as there really would be |
| Dust | How dusty the air is. Fog comes on top, so the street has no dust |
| Brighter towards lamps | Dust sends most light on almost straight |
| Uneven | The air is thicker and thinner from place to place, and drifts slowly |
| Sun in the air | How much of the sun's light takes part |
| As far as | Farther away than this, you see no light in the air |
| How exact | More makes fine beams clearer and takes longer |

Each lamp has a slider *In the air*, under *Lamps*. The moon in the hallway has 30, or nobody would see its beam. The test chamber has
clean air, so there the beams are off at first.

## Light X-ray

It shows how light gets to where it is. **L** switches it on and off, and its buttons are in the panel above *Compare*.

| Button | |
|---|---|
| Lamps | A ball where each lamp is, and lines around all that it can reach |
| Rays | Light on its way. It leaves the lamps, bounces off things and takes their colours with it |
| This spot | Where the spot under the mouse gets its light from. A line in the colour of the light: this lamp reaches it. Red and in pieces: something is in the way. Light blue: the measuring points that it asks |
| Points | The measuring points. Each ball shows how much light comes to it from each side |
| Rays of a point | Everything that the most important one for this spot looks at |
| Only straight, Only bounced | Leaves out the other half of the light |
| Only corners | How much light gets into each corner. White is all of it |
| Only mirrored | Only what smooth surfaces show of what is around them |
| Only in the air | Only the light that dust and fog throw back |
| White walls | Paints everything white, so that one only sees the light |

**K** holds the spot, so that you can walk around it and look at its rays from the side. All but *Lamps*, *Only straight*,
*Only bounced*, *Only corners*, *Only in the air* and *White walls* needs Vulkan. F12 leaves the X-ray out of its pictures.

## Moving and trying things

| Key | |
|---|---|
| W A S D, right mouse or Tab | Walk and look around |
| Shift, Ctrl | Faster, slower |
| F, Q, E | Walk or fly, down, up |
| T | Torch |
| L, K | Light X-ray on or off, and hold its spot |
| Z | Everything but you stands still |
| Enter | Puts the last thing here again: a person, a child, the Matriarch, crates, balls of every surface, a colour card, lamps |
| G, X | Moves or removes the thing in the middle of the picture |
| H | Hides the panel |

## What changes while it is open

| What | How long it takes |
|---|---|
| A number of the look, or a file in `places/` | At once |
| A shader in `EmbeddedShaders.h` | About a second. If there is a mistake in it, the old one stays, and the panel shows the mistake |
| A model in `Sandbox/assets/models/Lab` | A few seconds after it was made |
| The engine itself | As long as building `LookLab` takes. Then the lab starts again by itself, at the same spot with the same settings |

## Orders from outside

The lab reads `LookLab/do.json` as soon as somebody writes it. Everything in it is optional:

```json
{
    "place": "Hallway", "view": 2,
    "now": { "ambient": 0.02, "groups": { "lamp": { "strength": 6 } } },
    "show": "both", "line": 0.5,
    "things": [ { "kind": "Person", "at": [0, 0, -3], "yaw": 3.1 } ],
    "say": "Left is before. Is the corner behind the lamp dark enough?"
}
```

| Name | |
|---|---|
| `place`, `view`, `eye`, `target` | Where to look from |
| `usual`, `look` | Back to how the place is saved, or to one of its other looks, such as `"Night"` |
| `beforeLook` | The same for *before* |
| `beforeIsNow` | What was *now* becomes *before*. Happens first |
| `before`, `now` | What changes. The names are those in `src/Look.cpp` |
| `show` | `"now"`, `"before"` or `"both"` |
| `things`, `clear` | What to put here, and whether everything else goes first |
| `xray` | What the light X-ray shows, such as `{ "rays": true, "whiteWalls": true }` |
| `still`, `fly`, `say` | Stops time, flies, shows a message |
| `renderer` | `"vulkan"` or `"opengl"`: starts again with that one, at the same spot |

For pictures without anybody watching, set these before starting it: `LAB_PICTURES` (a folder), and if you like `LAB_PLACE`,
`LAB_VIEW` (counted from 1) and `LAB_DO` (a file like the one above). With `PILLAR_WINDOW=hidden` nobody notices it.
With `LAB_TIMES=1` instead of `LAB_PICTURES`, it writes how long each view takes, always in 1920 x 1080. `LAB_DO` can then hold a
list of orders, each with a `name`, to compare them.

## A new feature of the engine

1. Give it a switch in `Look` (`src/Look.h`) that is **off** at first, and a line in `src/Look.cpp`. It is then in the panel, in all
   files, in *before* and *now*, and in the measurement.
2. Hand it to the engine in `Place::Apply`.
3. Turn it on in a place, compare, and only then save it there.
