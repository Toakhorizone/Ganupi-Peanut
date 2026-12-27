# MOBILE SUIT GUNDAM SEED BATTLE DESTINY REMASTERED (`010093C01F256000`)

<!-- GANUPI: a Ganupi Native profile and note (Banana Native and Peanuts Native have none for this title). -->

## Status

**Plays (Android): the first mission runs at 30 frames a second.** The memory rows of `game.tsv` are Stray's, the same engine and SDK 17, and held as far as it was run.

## Tested on

- Lenovo TB323FU (Snapdragon 8 Elite Gen 5, Adreno 840), Android, Turnip v27.0.0-R4, 2026-12-24, Ganupi Native 1.3.8.1: the notices, the title and the pilot creation page with the text keyboard, 30 frames a second (60 shown with frame generation), no `[RED]` line.
- The same tablet, driver Ganupi_840 (Turnip 27.0.0-devel, Mesa main), 2026-12-28, Ganupi Native 1.4.0.1: a new pilot, a partner, the first mission (Mobile Suit Operation Manual): the opening flight, moving, shooting, the saber, the pause page. 28 to 30 frames a second (54 to 60 shown), GPU 21 to 24 ms a frame with frame generation (7 to 8 ms of it for the display and generated frames).

## Shadow maps on Turnip

Without the option below the first mission stopped the game at its first 3D frame, every time (`GPU hang: vkWaitSemaphores -4`, the device lost). The submission that hung is the depth-only one: 208 draws into a D16 shadow map of 8192x2048, which the game makes, clears and draws in that same frame. Dropping every compute dispatch, every geometry shader draw or every draw with a pixel shader did not help, and neither did `TU_DEBUG=sysmem`; dropping every draw did, and so did `TU_DEBUG=nolrz` and `TU_DEBUG=nolrzfc` (one run each into the mission). So it is Turnip's fast clear of its low-resolution depth buffer, and `DM_VK_TU_NOLRZFC` turns only that off: always on for this game in Ganupi, read by Turnip alone. The case is close to [Turnip hangs in the first 3D frame of a cold run](../../../peanuts-docs/reference/rendering.md#turnip-hangs-in-the-first-3d-frame-of-a-cold-run), whose fix (the image's first clear in the pass's own command buffer) was in place here.

## Builds

Base game (`v0`, 1.0.0), SDK 17.5.1. Unreal Engine 4.27 (project `life`) on NVN, CRIWARE sound and movies. Modules `main`, `subsdk0` (`NintendoSDK_movie`) and `sdk`.

## Shaders

One version 11 pak with an encrypted index (`dm/gfx/tools/uepak.py` reads it) holds two shader code archives, global and game: 8,408 shaders (1,468 vertex, 6,212 pixel, 36 geometry, 692 compute).

## Open

- Battles with enemies and later missions, movies, sound by ear, Qualcomm's driver, long play.
- The cause in Turnip of the lost device (above).
- 60 frames a second: the game caps itself at 30 (`rhi.syncinterval=2` in `BaseSwitchDeviceProfiles.ini`, `bUseFixedFrameRate=False`), so `fps_target 60` is the row to try; the speed of a battle must be compared at both.

<!-- GANUPI begin: picture shapes -->
## Picture shapes (Android)

Game settings > Display offers **Fill the screen** on 20 `aspect_plan` rows; `game.tsv` tells what they do. The camera keeps the width of the view, so a taller screen shows more above and below; the size the game renders at does not change.

Seen on a Lenovo TB323FU (3040x1904, 1.6:1) on 2026-12-28: title, menus, pilot and partner pages, the loading pages, the opening flight of the first mission, moving, shooting and the saber, the HUD and the pause page over the whole screen; the 3D in its right shape. Menus and the HUD are drawn about 11 % taller. Open: later missions, and a screen wider than 16:9 (the rows are written for it, none was tried).
<!-- GANUPI end -->
