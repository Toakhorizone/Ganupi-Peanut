# MOBILE SUIT GUNDAM SEED BATTLE DESTINY REMASTERED (`010093C01F256000`)

<!-- GANUPI: a Ganupi Native profile and note (Banana Native and Peanuts Native have none for this title). -->

## Status

**Starts (Android), no battle seen yet.** The memory rows of `game.tsv` are Stray's, the same engine and SDK 17, and held as far as it was run.

## Tested on

- Lenovo TB323FU (Snapdragon 8 Elite Gen 5, Adreno 840), Android, Turnip v27.0.0-R4, 2026-12-24, Ganupi Native 1.3.8.1: the notices, the title and the pilot creation page with the text keyboard, 30 frames a second (60 shown with frame generation), no `[RED]` line.

## Builds

Base game (`v0`, 1.0.0), SDK 17.5.1. Unreal Engine 4.27 (project `life`) on NVN, CRIWARE sound and movies. Modules `main`, `subsdk0` (`NintendoSDK_movie`) and `sdk`.

## Shaders

One version 11 pak with an encrypted index (`dm/gfx/tools/uepak.py` reads it) holds two shader code archives, global and game: 8,408 shaders (1,468 vertex, 6,212 pixel, 36 geometry, 692 compute).

## Open

- Battles, movies, sound by ear, Qualcomm's driver, long play.
- 60 frames a second: the game caps itself at 30 (`rhi.syncinterval=2` in `BaseSwitchDeviceProfiles.ini`, `bUseFixedFrameRate=False`), so `fps_target 60` is the row to try; the speed of a battle must be compared at both.
- Fill: the picture is 16:9 with bars.
