# Mortal Kombat 11 (`0100F2200C984000`)

<!-- PEANUTS: a Ganupi profile and note (neither Banana Native nor Peanuts Native has one for this title). -->

Update 1.0.26 (v1703936) over the base game (v0), SDK 9.3.1. NetherRealm Studios' Unreal Engine 3 (package version 0x301) on NVN, Wwise audio, MP4 movies. Modules `main`, `subsdk0` (NintendoSDK_movie) and `sdk`.

## Status

**Playable (Android).** Title, menus, fighter and arena selection, a local match, the first story film and the first story fight at 60 fps, menus at the game's own 30. The memory rows of `game.tsv` started as guesses and held in these runs.

## Tested on

- Lenovo TB323FU (Snapdragon 8 Elite Gen 5, Adreno 840, 3040x1904), Android, Turnip v27.0.0-R4, 2026-12-24, Ganupi Native 1.3.7.8: a match between Noob Saibot and Sub-Zero, and Cassie Cage against Sonya in the story: 60 frames a second, 120 shown with frame generation, GPU busy about 6 ms a frame. The game renders its scene at 1280x720 and enlarges it itself.

## Builds

| Version | Build | `main` build ID | Shaders |
|---|---|---|---|
| 1.0.26 (`v1703936`) | update | `4f7ab1a3eefc7eb20413936e8e37c2e9` | the tables are this version's |

The base game's `main` (`b87694bc…`) is not registered.

## Files and shaders

- 4,621 RomFS files. The 76,865 shaders (compute 972, domain 152, hull 127, pixel 63,739, vertex 11,875) are in the 943 `Asset/<package>_shaders.xxx` packages: Unreal Engine 3's tag with a section table and 64-bit sizes of NetherRealm's own, blocks of Oodle Kraken and a few short ones of LZB16 (`dm/gfx/tools/ssr_ue3.py`).

## Fill (picture shape)

Game settings > Display offers **Fill the screen** on 1.0.26 through four `aspect_plan` rows: every camera asks `FViewport::GetDesiredAspectRatio` for the picture's shape, and it answers the screen's.

Seen on the Lenovo TB323FU (1.6:1): title, menus, fighter and arena selection, two rounds of a match, the pause page, a story fight and the Klassic Towers, the 3D in its right shape with more in view above and below. What is laid out in 2D (menus, HUD, films) is drawn about 11 % taller. Open: Fatalities, the towers' fights, and a screen wider than 16:9.

## Rendering

- The game does work on the GPU once and keeps the result, a fighter's large portrait for one (a BC3 compression pass, `db4c650ed89c46ac`). With background pipelines such a dispatch was skipped while its pipeline was made: noise in place of the portrait, and an arena of flat grey blocks. `game.tsv` recommends them off.
- The first portrait of the selection page is compressed while the page loads and drawn later: [A texture compressed on the GPU and drawn later is noise](../../../peanuts-docs/reference/rendering.md#a-texture-compressed-on-the-gpu-and-drawn-later-is-noise-android).
- The first frames after the start log `54c07df66c259ee6 binding 1 ... has no view of shape 0x1` for the window texture, before it is remade with storage use; nothing is missing on screen.

## Online

The Krypt and the Towers of Time ask for the game's own servers and answer with a network error here. At the start the game waits for the network clock; the host answers that it is not available, and "Updating Game Data" closes.

## Open

- Qualcomm's driver, Fatalities and Brutalities, the tutorial pages, the later story, a tower played to its end, two players, long play.
