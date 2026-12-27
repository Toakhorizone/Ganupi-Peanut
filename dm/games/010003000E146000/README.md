# Mario & Sonic at the Olympic Games Tokyo 2020 (`010003000E146000`)

<!-- GANUPI: a Ganupi Native profile and note (Banana Native and Peanuts Native have none for this title). -->

## Status

**Plays (Android):** title, menus and two events of Quick Match (100m, Dream Racing) at 60 frames a second.

## Tested on

- Lenovo TB323FU (Snapdragon 8 Elite Gen 5, Adreno 840), Android, driver Ganupi_840 (Turnip 27.0.0-devel, Mesa main), 2026-12-28, Ganupi Native 1.4.0.3: the cards at the start, the opening film, country choice, the main menu, event and character choice, How to Play films, a whole 100m with its results, and the first part of Dream Racing. 59.5 to 60 frames a second in play (120 shown with frame generation) with single drops while an event loads, GPU 4 to 11 ms a frame (3 to 6 ms of it for the display and generated frames), footprint 2.8 to 3.2 GiB. The first start prepared 42,935 programs in about 70 s. With `pso_async=off` a start of 1.4.0.5 with no shader cache showed every text and the L and R icons up to the title.

## Builds

Update `v65536` (1.0.1), SDK 6.4.0. Hedgehog Engine 2 on NVN, CRIWARE sound and movies. Modules `main` and `sdk`.

## Shaders

Needle containers (`HNSHV002`) in `main` and in packed PACx 402 archives (`.pac`) inside `disk/rings_0.cpk`: 16,703 shaders. The largest, `NeedleShader.pac`, is packed as a whole (one stored stream in chunks before the root), which `shader_split.py` reads as `pacx402_packed`.

## Rendering

The text's glyphs are drawn once into their picture. With background pipelines on, the first run skipped some of those draws while their pipelines were made: the first card had no text and the title no L and R icons, for that run only. The profile recommends background pipelines off.

`[RED] shader 720380bb292c22ac binding 259: texture ID 2493 has no view of shape 0x3` is logged a few times in 100m (a 108x4x8 3D texture read as a 2D array); nothing wrong was seen.

## Memory

The NPDM declares no system resource and a 39-bit address space; the memory rows are guesses that held in the runs above.

## Open

- The other events, Story Mode, the 1964 events, local and online play, motion controls, sound by ear, Qualcomm's driver, long play.

<!-- GANUPI begin: picture shapes -->
## Picture shapes (Android)

Game settings > Display offers **Fill the screen** on 8 `aspect_plan` rows: the game's 16/9 in its constants, its data and its cameras.

Seen on a Lenovo TB323FU (3040x1904, 1.6:1) on 2026-12-28: everything under Tested on, over the whole screen; the 3D in its right shape with more in view above and below. Menus, HUD and films are drawn about 11 % taller. Open: the other events, split screen, and a screen wider than 16:9.
<!-- GANUPI end -->
