<!-- PEANUTS: a Ganupi Native profile (Banana Native and Peanuts Native have none for this title) -->
# Mario Golf: Super Rush (`0100C9C00E25C000`)

Update 4.0.0 (`v262144`). SDK 11.4.0, Camelot's engine on NVN, NEX 4.6.5. Modules `main`, `subsdk0` (`NintendoSDK_movie`) and `sdk`.
`main` is a boot stub: it decodes the game's code, an 11.2 MB NRO, from its own data segment in three parts and loads it with `nn::ro`
(`dm/tools/boot_nro.py`, which decodes the same NRO offline; the update's `.nrr/nrr.nrr` registers its SHA-256). Every other file of the game
is in one RomFS file, `rom:/42`, Camelot's CRA archive in its 2021 layout (`dm/gfx/tools/cra.py`, `Index2021`).

## Status

Provisional (GANUPI, 2026-12-20): the profile is the one `build_ipa_from_nsp.py` wrote from the survey, with its name, display version and
the movie module added. Played on a Lenovo TB323FU (Snapdragon 8 Elite Gen 5, Turnip): boots through the opening movie, menus and character
select, and Hole 1 of Bonny Greens plays at a locked 60 fps (GPU 6-8 ms). One shader preparation of about 1.5 minutes on the first start.
**Display › Fill** (GANUPI, 2026-12-21, `aspect_plan` rows in `game.tsv`): the game keeps drawing its 1920x1080, stretched over the screen, and its 3D
cameras take the screen's shape, so the course and the players have right proportions and the menus and the HUD keep the game's own layout,
10 % narrower on a 16:10 screen. A darker, overcast sky seen in one round was not seen again in the next: the sky and its
clouds are built at each course load from the game's own atmosphere tables (a 256x128x32 scattering table, a 128x128 sky cube drawn
face by face, a 384x540 cloud buffer), and both rounds drew the same passes, so it looks like the game's weather rather than a missing write.

## Tested on

- Lenovo TB323FU (Snapdragon 8 Elite Gen 5, Adreno 840, 3040x1904), Turnip 27.0.0-R4, 2026-12-21, Ganupi 1.3.0.14, Fill: opening movie, title, main menu, Golf Mode to Rule Details,
  Hole 1 of the Rookie Course with its top view, Range Finder, a shot, the CPU's turn and the pause menu, Hole 2 to the green and a putt, 60 fps, GPU 5.2 to 7.1 ms a frame. Not seen with Fill:
  results, Golf Adventure, Speed Golf and split screen.

## Builds

- `v262144` (4.0.0): `main=c83882f4352bc4d9bba8e0907a414c46`, `subsdk0=535249a546887cac875a099e9c8ef367`, `sdk=b39add63421be525d352e576dab438d3`

## Shaders

- `shader_split.py` over update 4.0.0: 25,270 shaders (compute 43, domain 3, geometry 104, hull 3, pixel 16,980, vertex 8,137), 25,230 of them
  from the CRA archive and 40 from `main`. The split needed `cra.index` (either layout) where it took only today's (`cra.Index`): with it
  the 2021 table is found in the decoded NRO.

## Memory

- `mem_reserve` and `mem_alias` are the survey's guess (16 MB of system resource, no heap set by `main`); not yet checked on a run.

## Open

- Base game `v0` alone is not surveyed.
