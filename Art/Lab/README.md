# The places of the look lab

Five places in the style of well-known games, made of formulas. Nothing was drawn by hand, downloaded, or taken from those games.

| File | What it makes |
|---|---|
| `Hallway.py` | A dark hallway with two corners |
| `Chamber.py` | A white test chamber |
| `Street.py` | A street with shops, a crossing, and a broken end |
| `Mansion.py` | A high hall with stairs, gallery and chandelier |
| `Plain.py` | A plain with ruins, cliffs, and a tower with a long bridge |
| `Kit.py` | The workshop: materials, rooms, doors, mouldings, lamps |
| `Pictures.py` | The surfaces: wood, wallpaper, marble, bricks, asphalt, grass, signs, paintings |
| `Make.py` | Makes a place and puts it into the project |

The furniture and some surfaces come from the house in [Art/Brood](../Brood/README.md).

```
cd Art/Lab
python Make.py Hallway           # 5 to 60 seconds. Surfaces are only calculated again if their formula has changed
python Make.py Hallway --quick   # Smaller pictures, for a first look
python Pictures.py marble rock   # Shows surfaces without making a place: out/Pictures/overview.jpg
```

You need Python with `pip install numpy scipy pillow`, and the `ImportModel` tool, which is built together with the engine.
A look lab that is open notices the new model and loads it.

## Making another place

1. Write `Harbour.py` with a function `build()` that returns a `Place("Harbour")`. One unit is a metre, and Y points up.
2. Put lamps where there are any with `p.light("harbour lamp", (x, y, z))`. That only marks the spot and the group.
3. Write `LookLab/places/Harbour.json`: title, `"models": ["Lab/Harbour"]`, a few views, and how each group of lamps shines.

| Name of an object | |
|---|---|
| `Soft …` | Can be walked through |
| `Swing \| lamp` | Swings from its origin, if the file says how far |
| `Light \| candle 3` | A lamp of the group `candle` |
