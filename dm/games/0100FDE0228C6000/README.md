# Taxi Chaos 2 (`0100FDE0228C6000`)

<!-- PEANUTS: a Ganupi profile and note (neither Banana Native nor Peanuts Native has one for this title). -->

Update 1.0.5 (v327680) over the base game (v0), SDK 20.5.13. Unreal Engine 5.6.0 (`SDK MW+EpicGames+UnrealEngine-5_6_0` in `main`; `SF_GLSL_SWITCH` shaders), NVN. Modules `main`, `subsdk0` (NintendoSDK_movie, which `main` imports from) and `sdk`.

## Status

**Starts and plays** (one session of 2 minutes, 2026-12-23, stopped by the player): no crash and no `[RED]` line in its log, 30 fps held once loaded. The GPU is busy 3 to 8 ms of a 33 ms frame in play, with 300 to 2,500 draws. The longest frames, 596, 393 and 324 ms, are loads. On 2026-12-23 and 24 the title, the dialogs, the opening scenes, the tutorial cards and the first drives in Oakley Hills were looked at frame by frame: the game's own picture is right, and the faults a player saw were in the frames made between (see [Frame generation](#frame-generation-android)). The memory rows are still the survey's guess. A pack made from the profile on a PC (2026-12-23) is complete: all three modules rewritten, all 13,252 shaders translated, every one of the 17,561 shader modules valid for Vulkan 1.3.

## Tested on

- Lenovo Legion Tab (TB323FU, Snapdragon 8 Elite Gen 5 / Adreno 840, 16 GB, Android 16), Turnip v27.0.0-R4-patched, Ganupi 1.3.5.4, its pack built on the tablet: 2 minutes, 2,970 frames, frame rate cap 30.
- The same tablet and driver, Ganupi 1.3.5.6 to 1.3.5.8, 2026-12-23 and 24, on a copy of the save: Fill, frame generation 30 to 60, CRT look, about ten short drives.

## Builds

| Version | Build | `main` build ID | Shaders |
|---|---|---|---|
| 1.0.5 (`v327680`) | update | `61f6d5009319cc558b7359d79eee524a` | the tables are this version's |

The base game's `main` (`171eab75…`) is not registered: only the update is.

## Files and shaders

- 20 RomFS files in the update: an IoStore container, `Mango/Content/Paks/Mango-Switch.utoc` / `.ucas` (the profile's `romfs_marker`), beside `Mango-Switch.pak` and a `global.utoc` / `.ucas`, as [Minecraft Dungeons II](../0100A7C01B792000/README.md) (Unreal 5.6.1).
- The shaders are in the container's IoStore shader libraries, `ShaderArchive-Global-…` and `ShaderArchive-Mango-…`, each for `SF_GLSL_SWITCH` and `SF_GLSL_SWITCH_MOBILE`, Oodle-compressed (2,422 Mermaid streams).
- **How the tables were made:** on a PC, `shader_split.py` with `DM_UE_DECODE` and `DM_OODLE_OOZ` (the open-source ooz decoder, `unoodle`, [dm/third_party/ooz](../../third_party/ooz/README.md)) on the update's RomFS and `main`: 13,252 shaders (compute 3,367, geometry 6, pixel 7,185, vertex 2,694; game 8,636, global 4,616) in 5 s, no stream failed.

## Picture shapes (Android)

Game settings > Display offers **Fill the screen** on 1.0.5 through 16 `aspect_plan` rows. This `main` has no 16/9 float to change, so three places of Unreal 5.6 follow the screen; `game.tsv` tells what each row does:

- the receiver of `r.SetRes`: the window's width becomes the height times the screen's shape, 1728x1080 at 1.6:1;
- a camera that asks for 16:9 no longer puts bars around the view (the title's and the opening scenes' do);
- a window narrower than 16:9 keeps the width of the view and shows more above and below, a wider one keeps the height and shows more at the sides.

Seen on a Lenovo TB323FU (3040x1904, 1.6:1) on 2026-12-23: the studios' films, title, dialogs, opening scenes, tutorial cards and driving fill the screen with nothing stretched, the HUD in its corners. Open: later areas, and a screen wider than 16:9 (the rows are written for it, none was tried).

## Frame generation (Android)

The torn HUD text, the doubled distance marker and the cracks around smoke, grass and fences while driving came from Snapdragon's frame generation, not from the game: [Torn HUD text and cracks around moving things](../../../peanuts-docs/reference/rendering.md#torn-hud-text-and-cracks-around-moving-things-in-generated-frames-android-snapdragon). What is left: the distance marker's number and the car's edges ragged for a moment when the camera spins very fast (a hard turn after a crash), and thin things that appear in one game frame (flying bits of a broken barrier) are drawn in part in the frame before.

## Memory

The survey's guess for Unreal, as Minecraft Dungeons II uses it: `mem_reserve 0x1028000000`, `mem_alias 0x1000000000`, `app_pool 0xCD500000`; the NPDM declares 20 MB of system resource and a 39-bit address space.

Measured in the 2-minute session: the process's footprint 1,833 MiB in the menus, 3,230 MiB at most in play; Unreal's own heap (the host's malloc zone) up to 1.0 GB.

The rewriter knows this `main`'s engine parts: the allocator (`FMallocBinned3`, Unreal 5.6's slot layout) and the engine region, `t.MaxFPS`, `rhi.SyncInterval` and `r.Streaming.PoolSize`.

## Open

- Long play, later areas, and Qualcomm's own driver.
- A choice of frame rates: none is offered until a run was measured; the engine's own limit is found, so `fps_target` can be used.
- The base game without the update.
