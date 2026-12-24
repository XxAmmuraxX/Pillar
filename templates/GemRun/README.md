# Gem Run

A small, complete 3D game in one file: [src/main.cpp](src/main.cpp). It is made without the editor,
and is meant to be copied, taken apart and turned into something else.

Move with WASD or the arrow keys. Collect every gem and stay away from the red cube. R starts again.

## Run it

**In the engine's folder:**

```powershell
.\templates\GemRun\build.ps1 -Run
```

**With an installed SDK**, copy this folder to wherever you keep your games and build it there:

```powershell
$env:PILLAR_SDK_DIR = "C:\path\to\PillarSDK"
```

```powershell
.\build.ps1 -Run
```

## Where to change what

| I want to | Look at |
|---|---|
| change what is in the world | `StartRound()` |
| change how things move | `MovePlayer()`, `MoveHunter()` |
| change colours and materials | `OnAttach()` |
| change the text and buttons | `OnImGuiRender()` |
| use my own model, sound or picture | [Make a game without the editor](../../docs/USERS_GUIDE.md#make-a-game-without-the-editor) |
| rename it | `GemRun` in `CMakeLists.txt` |

Pictures, sounds and models go into a folder called `assets` next to `src`. With an SDK it is copied
next to the program every time you build.
