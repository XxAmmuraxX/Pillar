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
