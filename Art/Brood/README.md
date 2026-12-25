# The Matriarch and her children

Nobody drew these models by hand. They are made of formulas: a few hundred tubes and eggs that melt into each other,
and lines that press wrinkles into the skin. Change a number, run a program, and she has a longer neck.

| File | What it does |
|---|---|
| `Mother.py` | The Matriarch: where every limb, fold and bone is |
| `Child.py` | One of her children. Sculpted four times as large as it is, because the tools are made for its mother |
| `Limbs.py` | Hands, feet, thin legs, rolls of fat, eyeballs. Both creatures are built from these |
| `Sculpt.py` | The workshop: tells for any point in space how far away the skin is |
| `Look.py` | Shows a sculpture within seconds, without making a model of it |
| `Make.py` | Makes the finished model, and puts it into the project |
| `Mesh.py` | Finds the skin, ties it to the bones, and cuts it into patches for the textures |
| `Bake.py` | Calculates the textures: colour, wrinkles, shade, and how thin the flesh is |
| `Flatten.py` | The two things that Blender does: leave out triangles, and lay the skin flat |
| `Glb.py` | Writes the `.glb` file |
| `Sounds.py` | All sounds of the game: what each is made of, how long and how loud it is |
| `Acoustics.py` | The workshop of the sounds: voices, things that are hit, things that creak, rooms |

## Making a model

You need Python with `pip install numpy scipy numba pillow`, [Blender](https://www.blender.org) 4 or newer, and the
`ImportModel` tool, which is built together with the engine.

```
cd Art/Brood
python Make.py Mother
```

This takes about seven minutes and ends in `Sandbox/assets/models/Mother`. While you try things, `--quick` makes a coarse
one in a minute and a half. `--again` keeps the skin and its textures from last time, for changes to everything else, such
as the eyes or the materials. The files in between are in `out/`, which git ignores.

To see a change at once, look at the formulas themselves:

```
python Look.py Mother face,belly --out . --name look
python Look.py Child front,side,hand --out . --name look
```

The views are listed at the end of each creature's file.

## How it works

1. **Solids.** `Mother.py` adds tubes and eggs, each with a number that says how softly it melts into the others. Some cut
   something away: the eyes, the mouth, the opening of the belly.
2. **Bones** are added in the same places, so they always fit. Each tube knows which bones it follows.
3. **Skin.** Space is divided into small cubes. Where a cube is partly inside and partly outside, there is skin. That gives
   more than a million points, and Blender leaves out all but the ones that matter.
4. **Textures.** For every pixel, the program goes back to the formulas. So the textures still have the fine wrinkles that
   the triangles have lost, and light falls into them as if they were there.
5. **Extras** that aren't skin: eyeballs, the membrane of the belly, and the young in it.

## Names of the bones

The program finds bones by name, so be careful with those. All of them turn the same way: Y points along the bone and Z to
its back, so a finger bends around X.

- `Body` carries everything. `Hips`, `Spine`, `Chest`, then the neck from `Neck.01` upwards, `Head`, `Jaw`, `Lid.Upper.L` and so on.
- Arms: `Cradle.A.Shoulder`, `.Upper`, `.Lower`, `.Hand`, and fingers such as `Cradle.A.Hand.Index.1`.
- Thin legs: `Stilt1.Hip`, `.Thigh`, `.Shin`, `.Shank`, `.Foot`, and toes such as `Stilt1.Toe1.1`.
- Soft parts: `Belly`, `Curtain`, `Fold.1`, `Breast.L`, `Dewlap.1` ... They have nothing to do but swing.
- `Breath.L` and `Breath.R` move her sides out and in. `Push.1` to `Push.3` press against the membrane from inside.
- `Young1.Body` to `Young5.Body` are the ones that aren't born yet.

## Sounds

Nobody recorded them either. One program calculates all 152 files in about a minute, and needs only numpy and scipy:

```
python Art/Brood/Sounds.py
python Art/Brood/Sounds.py mother_step
```

The second line makes only those whose name begins like that. They go to `Sandbox/assets/audio/brood`. To change one, look
for its name in the table at the end of `Sounds.py`: it says which function makes it, how long it is and how loud.

- **Voices** are made as in a throat. Folds open and shut, and each pulse rings through a mouth that moves. Hers is up to
  three times as long as a woman's, and there are always two voices in it. Under each child's voice is another one that is
  too deep, and sometimes it comes through.
- **Things that are hit** ring in dozens of tones at once, which fade as fast as the material wants: wood soon, glass late.
  Grit, splinters and leaves are thousands of tiny knocks.
- **Things that creak** stick, give way, and stick again. The skin of the mother does the same, only more slowly.
- **Rooms.** What is outside echoes from the houses, what is inside from wooden walls.
- **Loops** are calculated on a circle, so there is no place where they begin.

Only the music, `house_hum` and `night_wind` are stereo. Everything else is mono, because it has a place in the world.

Moments that the game may want to meet, in seconds:

| File | What happens |
|---|---|
| all steps | The foot touches at 0.005. Only `mother_step_thin_5` begins with its claws, and the bone follows at 0.05 |
| `mother_step_giant_1` to `_4` | The ground gives way until 0.04, 0.05, 0.02, 0.10. In `_1` her fingers follow at 0.16, 0.23, 0.32 and 0.44, in `_2` and `_4` the front of her foot at 0.27 and 0.17 |
| `mother_breath_in_1` to `_3` | Her lungs are full after 1.90, 2.44, 1.76 |
| `mother_breath_out_1` to `_3` | They are empty after 2.35, 2.95, 2.15 |
| `mother_hum` | Five notes: 0.45, 2.70, 4.05, 7.55, 9.35. She breathes in at 6.35 to 7.50 and 12.75 to 13.90 |
| `mother_hum_birth` | The pain is worst at 1.6 and 6.0 |
| `player_cough_1`, `_2` | Coughs begin at 0.02, 0.43 and at 0.02, 0.29, 0.63. `child_cough_1` and `_2` have the same rhythm |
| `heartbeat` | 0.01 and 0.29 |
| `sting_seen` | The strings stop at 2.45 |
