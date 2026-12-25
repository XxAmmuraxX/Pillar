# The person

`Sandbox/assets/models/Person` holds a person with 21 bones and nine motions. Nobody modelled them by hand:
the scripts in this folder work everything out from formulas, and anybody may use the result for anything.

| File | What is in it |
| --- | --- |
| `Body.py` | The shapes: formulas that say how far any point is from the skin, the shirt, the shoes. Also where the joints are. |
| `Motions.py` | The motions: a pose for each moment, from where the feet, hands and hips should be. |
| `MakePerson.py` | Runs in Blender. Turns the shapes into triangles, adds bones, weights and colours, and writes `Person.glb`. |
| `Person.glb` | The result, for other programs as well. |

## Changing something

1. Change a formula, then make the model again (about 20 seconds, Blender 5):

   ```
   "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" --background --factory-startup --python Art/Person/MakePerson.py
   ```

   To only look at the motions, add `-- --look <folder>`, and a name such as `Walk` for just that one.
   It draws eight moments of each, from the side and from the front.

2. Import it again. In the editor: File > Import Model. Or let the tests do it:

   ```
   bin/Release-x64/Tests/PillarTests.exe --gtest_also_run_disabled_tests --gtest_filter=PersonTest.DISABLED_ImportIntoTheSandbox
   ```

   The asset IDs stay the same, so scenes that use the person don't notice.

3. Run the tests `PersonTest.*`. They check the names of the bones, that feet on the ground don't slide,
   and that getting up ends the way standing begins.

## What to know when using the person

- 1.78 metres tall. The origin is between the feet, and the person looks along -Z.
- Bones: `Hips`, `Spine`, `Chest`, `Neck`, `Head`, and on each side (`.L` and `.R`) `Shoulder`, `UpperArm`,
  `LowerArm`, `Hand`, `UpperLeg`, `LowerLeg`, `Foot`, `Toes`. In each bone, Y runs along it. What a hand
  holds goes below `Hand.R`, 10 cm along Y.
- The shirt is a material of its own, so a crowd can wear many colours.
- `Crouch` and `CrouchWalk` belong together, for places that are less than 1.2 metres high.
- `Wave` is made for a layer from `Shoulder.R`, `Jump` is the time in the air, and `GetUpFromBack` and
  `GetUpFromFront` play once and end in the first pose of `Idle`. In them, the feet end up at the origin, and the
  person lies behind it: head at +Z on the back and head at -Z on the front, with the hips 0.47 and 0.42 metres
  behind the origin.
