# TargetEffect

[Português](README.md) | **English**

A ring on the ground under the selected target for **aCis 409** (Lineage II Interlude).

`TargetEffect.dll` projects a ring on the ground under the target you select: players, NPCs, monsters and your own character. The ring turns slowly, "breathes" (grows and shrinks back) and follows the size of the target. The color is set in `TargetEffect.ini`, in RGB.

It is client only:

| Part | What it does |
|---|---|
| **Client** (`client/TargetEffect.dll`) | Follows the selected target and projects the ring under it. |

No change to the server, to `interface.u` or to any `.dat` or `.utx`: the ring is inside the DLL.

---

## Features

- **Projected on the ground:** the ring is one of the game's own projectors, so it follows terrain, ramps and stairs, like the shadows.
- **Any target:** players, NPCs, monsters and your own character (can be turned off with `Self=0`).
- **Sized by the target:** the ring follows the collision radius of each target (a big boss gets a big ring), or uses a fixed radius.
- **RGB color** (`Color=255,207,0`), opacity and your own image can be set.
- **Turning and "breathing"** with configurable speed and strength.
- **Live settings:** `TargetEffect.ini` is read again every second, so color, size and turning can be tuned with the game open.
- The ring goes away when the target is cleared or leaves your view.

---

## How it works

- The target comes from `UGameEngine::OnMyTargetSelected` (the `MyTargetSelected` packet), and `UGameEngine::OnTargetUnselected` of your own character clears it. Every tick the target's pawn is looked up again by its id (`UNetworkHandler::GetUser`): a target that left the client has no pawn, and the ring goes away.
- After `ULevel::Tick` of the target's level, the DLL spawns an `Engine.DynamicProjector` (`ULevel::SpawnActor`) pointing down and, every tick, moves it to the target (`ULevel::FarMoveActor`), sets its rotation and scale and attaches it again (`AProjector::Detach` / `Attach`), so that it is drawn where the target is in the same frame. Without a target, the projector is destroyed (`ULevel::DestroyActor`).
- The `DynamicProjector` class is loaded on demand and put in the root set (`AddToRoot`): otherwise the garbage collector frees it on the next map change.
- The property offsets (`DrawScale`, `CollisionRadius`, `ProjTexture`) are found by name, through the engine's `UProperty` objects, and checked against `Location` and `Rotation`. If they do not match, the DLL turns itself off.
- The ring texture is made by the DLL (an RGBA8 `UTexture`) from the built-in image or from a PNG in the `system` folder, recolored with the color of the ini.
- The DLL is loaded by `l2.exe` through its import table. Apart from that import entry in `l2.exe`, no game file is changed.

---

## Requirements

- aCis 409 Interlude client, with the usual `Engine.dll` / `Core.dll`.
- Windows 10/11 (the DLL uses the Universal C Runtime, which is also present on an updated Windows 7/8).

---

## Installation

1. Copy `client/TargetEffect.dll` and `client/TargetEffect.ini` to the client's `system` folder.
2. Add the DLL to the import table of `l2.exe`, so the game loads it at start (needs Python 3 and `pip install pefile`):

   ```
   py -3 dll\tools\add_import.py "C:\path\to\client\system\l2.exe"
   ```

   - The script keeps a copy as `l2.exe.bak`.
   - It changes nothing if the import is already there.
   - It also works on an `l2.exe` that already imports `ArmorGlow.dll`, `RankIcons.dll` and `PlayerFace.dll`.
   - On the original `l2.exe`, whose last section (`.rsrc`) is read only, the script adds a new section (`.rimp`) for the import table.
   - Ship the changed `l2.exe` to your players together with the DLL: without it the game does not start.

`TargetEffect.dll` can also be loaded by any DLL loader your client already has. No function needs to be called; the DLL only has to be loaded.

---

## Settings

### `system/TargetEffect.ini`

The game reads the file again every second. The comments in the file are in Portuguese.

| Key | Meaning |
|---|---|
| `Enabled` | `0` turns the ring off on this client. |
| `Color` | Ring color in RGB: `red,green,blue` (0 to 255 each). `#RRGGBB` also works. `original` keeps the colors of the image. Default `255,207,0` (gold). |
| `Opacity` | Ring opacity, 0 to 100. |
| `Image` | PNG in the `system` folder (up to 1024x1024) used instead of the built-in ring. Empty = built-in ring. |
| `Size` | Size relative to the default (`1` = default). |
| `FixedRadius` | Above 0: this radius for every target, instead of each target's collision radius. |
| `Pulse`, `PulsePeriod` | "Breathing": how much the ring grows at the peak (in %) and how many seconds one breath takes. `Pulse=0` turns it off. |
| `RotationSpeed` | Turning in degrees per second (negative turns the other way, `0` keeps it still). |
| `Self` | `1` = the ring also shows when the target is your own character. |
| `OffsetZ` | Moves up (or down, if negative) the point the ring is projected from. Usually `0`. |
| `Log` | `1` = writes `system/TargetEffect.log`. |

Color examples: `255,207,0` gold, `255,40,40` red, `60,160,255` blue, `80,255,120` green.

---

## Changing the image

The built-in ring is `dll/skin/target_ring.png` (512x512, with transparency). The center of the image goes on the center of the target.

To change it without building, put the PNG in the `system` folder and point the key in the ini at it (for example `Image=MyRing.png`). The image is recolored with `Color`: the color of every pixel becomes the one of `Color`, and the brightness and the white parts are kept. To keep the image's own colors, set `Color=original`.

To change the default, replace the PNG in `dll/skin/` and build the DLL again. If the ring in the image does not fill the same space as the original, adjust `Size`.

---

## Building the DLL

Needs [zig](https://ziglang.org) 0.16 or newer (used as a C compiler for 32-bit Windows; the image is embedded with C23 `#embed`).

```
cd dll
build.bat                                   (only builds dll\TargetEffect.dll)
build.bat "C:\path\to\client\system"        (builds and copies the DLL there, and the ini when missing)
```

If `zig` is not in the `PATH`, set the `ZIG` variable to the full path of `zig.exe`.

| Path | Contents |
|---|---|
| `src/main.c` | Entry, `TargetEffect.ini`, log, hooks, target, projector, texture. |
| `skin/` | Image built into the DLL. |
| `tools/add_import.py` | Adds `TargetEffect.dll` to the import table of `l2.exe`. |
| `minhook/` | MinHook, used for the function hooks. |

---

## Troubleshooting

Set `Log=1` in `TargetEffect.ini` and look at `system/TargetEffect.log`:

| Log line | Meaning |
|---|---|
| `hooks ready` | All hooks are in place. |
| `DynamicProjector class ...` | The projector class was found. |
| `offsets: ...` | The property offsets were found. |
| `target N` / `target cleared` | A target was selected / cleared. |
| `texture ...` | The ring texture was made (image, size, color and opacity). |
| `projector spawned on target N` / `projector removed` | The ring was created / removed. |
| `export not found: ...` / `hook of ... failed` | The client has another version of `Engine.dll` / `Core.dll`. |
| `unexpected property offsets: disabled` | The offsets did not match the expected ones: the DLL turned itself off. |
| `class Engine.DynamicProjector not found` | The class was not found in `Engine.u`: the DLL turned itself off. |
| `SpawnActor(DynamicProjector) failed` | The game refused to create the projector (tried again every 2 seconds). |
| `image not read: ...` | The image file does not exist or is not PNG/BMP; the built-in ring is used. |
| `FAULT ...` | A game fault, with the module, registers and stack (only with `Log=1`). |

If the ring does not show, check:

- `l2.exe` imports `TargetEffect.dll`: with `Log=1`, the log file must exist;
- `Enabled=1`, `Opacity` above 0 and, for your own character, `Self=1`.

---

## Credits

- [MinHook](https://github.com/TsudaKageyu/minhook) by Tsuda Kageyu (BSD 2-Clause, see `dll/minhook/LICENSE.txt`). Changed here so that `MH_EnableHook` walks only the threads of the game process (`NtGetNextThread`), instead of a Toolhelp list of every thread in the system, which froze the game for ~100 ms on each hook.
- See also [ArmorGlow](https://github.com/felipeschustersc/ArmorGlow), [RankIcons](https://github.com/felipeschustersc/RankIcons) and [HUDPlayerFace](https://github.com/felipeschustersc/HUDPlayerFace).
