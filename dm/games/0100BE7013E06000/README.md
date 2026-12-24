# Ni no Kuni II: Revenant Kingdom - PRINCE'S EDITION (`0100BE7013E06000`)

<!-- PEANUTS: a Ganupi profile and note (neither Banana Native nor Peanuts Native has one for this title). -->

Update 1.10 (v65536) over the base game (v0), SDK 11.4.3. LEVEL5's own engine on NVN, CRIWARE audio and movies. Modules `main` and `sdk`; `subsdk0` (NintendoSDK_movie) and `subsdk1` (GLSLC) are in the package and not loaded: `main` takes nothing from them the host does not supply. 64-bit, unlike the first game, *Wrath of the White Witch*, whose 32-bit program cannot run here.

## Status

**Plays**, on a Lenovo TB323FU from a new save: the agreement, the title (Ver. 1.10), New Game, the opening movies and scenes, the castle's stairs, the first battle (won), the scenes after it, the pause menu and the auto-save; a second launch offered Continue and loaded that save. No crash and no `[RED]` line. Not yet played past the scene after the first battle.

## Tested on

- Lenovo TB323FU (Snapdragon 8 Elite Gen 5, Adreno 840, 16 GB, 3040x1904), a patched Turnip 27.0.0 (Mesa git-dbfb907dbf), 2026-12-24: 18 minutes in one run at the game's own 60 fps (present interval 1): 223 windows of 5 s, mean 60.0, one below 58 (57.7). GPU busy 8.4 ms at the median in the battle, about 400 draws a frame. Qualcomm's own driver not run.

## Builds

| Version | Build | `main` build ID | Shaders |
|---|---|---|---|
| 1.10 (`v65536`) | update | `14c7986beb94a1a19f3c34fa2b490aa1` | the tables are this version's |

The base game's `main` (`2c931e8a…`, 1.0.0) is not registered: only the update was run.

## Files and shaders

- 1,334 RomFS files: three Level-5 VFS3 archives (`data/nx64_zstd.vfs`, `common_zstd.vfs`, `preload_zstd.vfs`; zstd), beside CRIWARE sound (`.acb`, `.awb`) and movies (`.usm`).
- 902 shaders (compute 12, geometry 12, pixel 415, vertex 463), all in `data/preload_zstd.vfs`, one GLSLC object a member ([shaders.md](../../../peanuts-docs/reference/shaders.md), VFS3); 926 variation pairs. Two splits on a PC gave the same tables byte for byte, and the tablet's own build made its library from them: 902 of 902 translated, 923 modules, 5.3 MB.
- `shader_files.tsv` names that one archive, so a build on the device reads it alone: the split took 3 s and the whole build under half a minute.

## Fill (picture shape)

Game settings > Display offers **Fill the screen** on 1.10 through 20 `aspect_plan` rows; `game.tsv` tells what they do. The renderer and the 2D layer take the screen's shape, the projection takes the game's own mode for pictures narrower than 16:9 (the width of the view stays, more shows above and below), and one effect that works places out from the depth gets the camera's real angle.

Seen on a Lenovo TB323FU (3040x1904, 1.6:1) on 2026-12-24: title, load list, the opening, story scenes and the throne room, the castle, the first battle with the names over the enemies, tutorial pages, the item page and Game Over. What is laid out in 2D (menus, HUD, films) is drawn about 11 % taller. Open: the world map, skirmishes, the kingdom, and a screen wider than 16:9.

## Memory

- The game gives memory pools back at each change of scene. On the render thread that held 10 frames up for 17-87 ms each through the opening; `pool_giveback async` does it on a worker: 64 give-backs of 276 MiB both times, none on the render thread.
- `main` sets a heap of the application pool less the used memory. `main` and `sdk` take 106 MB once loaded (`0x6a00000`); with 96 MB reported as used, `SetHeapSize` failed and the game stopped at its start (`[mem] SetHeapSize 0xc6c00000 + modules 0x6a00000 > app pool 0xcd500000`), so `mem_used` is 108 MB.
- The NPDM declares no system resource and a 39-bit address space.

## Open

- Everything after the first battle's scenes: the world map, skirmishes, the kingdom, later chapters.
- Whether the game's speed at 60 fps is the console's: not compared.
- Qualcomm's own driver, the base game without the update, add-on content (none was in the tested package).
- A prewarm seed.
