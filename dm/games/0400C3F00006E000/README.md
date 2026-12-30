# Mario Kart World (`0400C3F00006E000`)

A Switch 2 game, version **1.0.0**: the base game's own content (version 0), SDK 19.3.3 built for the Switch 2 (`sdk` names its spec `Ounce`), NVN2. Nintendo EPD's engine (sead / agl / gsys, Phive, Havok 2023.2), modules `main` + `subsdk0` (`nn::ecli`, Nintendo's embedded Mono runtime) + `sdk`. Its closest relative here is [Donkey Kong Bananza](../040074A01BF12000/README.md) (the same engine, NVN2, Ampere shader code).

**Status:** plays on Android (Lenovo TB323FU, Adreno 840, Turnip 27.0.0-R4, 2026-12-25): title, menus and Mario Bros. Circuit at 60 fps, 1280x720, with Fill. One GPU hang in a menu is not explained ([Open](#open)).

GANUPI: upstream (Banana Native) brought up **1.8.0** and this fork dropped the profile with the other Switch 2 games; it came back on 2026-12-25 for the build of the owner's files, 1.0.0. What upstream found on 1.8.0 is quoted here only where it holds for both; its whole note is in this repository's history (`git show 5089fa48^:dm/games/0400C3F00006E000/README.md`).

## The files

The folder `switch` of a Switch 1 port of the game, on the tablet as `switch/<port>/games/mkw/base`, found by the library as a port's game ([Where do I put the `switch` folder of an Ounce2NX game?](../../../peanuts-docs/players/faq/library.md)):

- `exefs`: `main`, `main.npdm`, `subsdk0`, `sdk` as the console has them.
- `romfs/romfs.img.o2n-parts-hybrid/0`, `1`, `2`: one RomFS image of 8,489,007,796 bytes cut into parts of 3,758,096,384 bytes, its tables behind its data: 205,781 files in 121 folders. The port's maker made textures and sound smaller, so the picture is that port's, not the console's. The loose `romfs/Movie/*.webm` are copies of the image's own and are not read.
- The host, the build tools and the launcher read the image where it is ([`dm/host/o2n_pack.h`](../../host/o2n_pack.h), `dm/tools/romfs.py` `O2nImage`, `O2nPack.java`). On the tablet every one of the 205,781 files was read whole (8.47 GB in 2.4 s); the 140,650 `.zs` files begin with zstd's magic and the 49 `.webm` with Matroska's.

A `.nup` or a dump folder of 1.0.0 is the same build and is taken too.

## What it needs

| Setting | Where | Why |
|---|---|---|
| `build v0 1.0.0` | [`game.tsv`](game.tsv) | main `9e244438c3d8ef1c703a6a85ef99c4f0`, subsdk0 `d39a7a3d44530bb61b35690e5b0383d5`, sdk `90ebba182862b9ecdc21fcb87b999012`. 1.8.0 (main `d00e4f39…`) is another build with another `subsdk0` (a movie library) and `subsdk1` (ecli): not registered |
| `modules main subsdk0 sdk` | `game.tsv` | `main` imports `nn::ecli::Allocate` and `Deallocate` from `subsdk0`, which the host does not supply |
| `romfs_check System/RegionLangMask.txt 4 main` | `game.tsv` | line 4 of this file is the build ID of the `main` its RomFS was made for (1.0.0: line 3 `100`, line 4 `9e244438…`). Code and data of two versions crashed 1.7 s in (upstream, 1.8.0) |
| `sys_resource 0x4000000` | `game.tsv` | the NPDM declares 64 MB of system resource: virtual address memory on |
| `mem_alias 0x100000000`, `mem_reserve 0x300000000` | `game.tsv` | with a 1 GB alias region the SDK's node area (0x3fe00000) took nearly all of it, the regions the game maps physical memory into got no address, and this build read a null object 2 s into `nnMain` (upstream, on the Mac). `nninitStartup` sets the heap to the free application memory less 0x60400000 |
| `app_pool 0x240000000` | `game.tsv` | the Switch 2's 9 GB, as Donkey Kong Bananza |
| `tex_soft on` | `game.tsv` | large block-compressed textures without their finest level on the GPU, for memory |
| `event_wait off` | `game.tsv` | the game's GPU waits across queues made 9 submissions a frame of 4 (upstream, 1.8.0) |
| `render_cond on` | `game.tsv` | agl's render buffer binding, as Donkey Kong Bananza |
| `graphics_scale` rows | `game.tsv` | the 3D scenes' size follows the operation mode and the Switch 2 graphics scale, not the window: 1080p is handheld scale 0, 720p handheld scale 2, 1440p and Original the console's scale 1 (2048x1152) |

| `option DM_VK_EVENT_PASS` | `game.tsv` | always on: [GPU waits](#gpu-waits) |
| `option DM_VK_TU_NOLRZFC` | `game.tsv` | always on, does not prevent the stops: [Random GPU stops](#random-gpu-stops) |
| `aspect` rows, `obs` rows | `game.tsv`, [`patches.tsv`](patches.tsv) | [Fill and Aspect ratio](#fill-and-aspect-ratio) |

Left out of upstream's profile, because it is 1.8.0's addresses: the 30 / 20 fps cap through the framework's step count (`fps_steps`).

## GPU waits

The game's queues wait for each other with events and syncs. Honoured, a race stopped the GPU 45 s in (submission answered with -4), as upstream saw on 1.8.0 with Turnip V39, and the replay made 9 submissions a frame instead of 4. With `DM_VK_EVENT_PASS` the replay runs the queues' work in the order the game submitted it, and waits that name work already recorded pass. The launcher sets it for this game always (`Profile.ALWAYS_ON`): there is no row in the settings.

## Random GPU stops

The cause of the fault is open; what closes the game was seen once in the driver. On 2026-12-28 the game closed by itself in 3 of 5 sessions on the Lenovo TB323FU (Adreno 840, Turnip 27.0.0-devel): the device was lost (-4) at frames 322, 3846 and 11085. Repeated trips between Free Roam and the menu bring it back rarely, each time within seconds of confirming "Quit Free Roam": once in 127 trips in one run, not once in 250 in the next.

What happens (2026-12-29, a Turnip that reports its submit errors): the GPU faults in one batch, the kernel driver (KGSL) skips that batch and recovers, and answers the next submit once with `EPROTO`. The context is still valid (reset status 0; a lost one gets `EDEADLK`). Turnip takes `EPROTO` for a lost device, so every later call returns -4 and the launcher stops. This is in the driver, not in the replay.

A Turnip that makes the refused call again was tried and is not a proven fix. With a broken packet put into a submission on purpose, the unchanged behaviour closes the game with the same `EPROTO` and -4, and the changed one played on at 60 fps after each of three faults. But:

- A later session with the change (one recovery in 10 minutes) still closed by itself at frame 4149, with no fault made on purpose: `vkWaitSemaphores` returned -4. The driver's own log of it was not read, so whether it was a second fault or another error is not known.
- The tablet restarted from a kernel panic 39 minutes after four faults made on purpose within 72 s, with the kernel refusing hardware fences before it. Whether those faults, or going on after them, caused it is not known. Do not make faults on purpose without the owner's yes.

Not the cause: `DM_VK_TU_NOLRZFC` and `TU_DEBUG=nolrz` (the game closed with either). `DM_VK_TU_NOLRZFC` is still on; it costs nothing here: GPU 10.4 to 10.9 ms a frame with it, 10.6 to 11.1 without, 60 fps in both.

## Fill and Aspect ratio

`dm/host/android/mkw_wide.c`, the gates of `patches.tsv` (main 1.0.0's own places, found again by the code of upstream's 1.8.0 ones). The picture is fitted at the chosen shape and every 3D camera that asks for 16:9 gets that shape: more to the sides in a wider picture, more above and below in a taller one, nothing stretched. Menus and the race's display stay in the middle 16:9 at their right shape. Behind the character grid the edges of a panel sized for 16:9 can be seen.

Two kinds of pane do not go through the 2D canvas' matrix, so the squeeze into the middle 16:9 has to reach them on its own:

- **A list's window** (gate `main+0x815a30`): the game works out the scissor rectangle for the 16:9 layer. Unsqueezed it was too tall, and half a row showed below the Settings list.
- **A pane that shows the picture beneath it** (`P_Cap`, gate `main+0x76bc28`): it copies a part of the picture by its share of the canvas. These strips hide the rows at a list's edges and what lies beside its arrows; unsqueezed they
  copied the wrong place, which covered text and left yellow and white bits.

Panes over the whole canvas keep the unsqueezed matrix. Seen right on the Lenovo TB323FU on 2026-12-30 (app 1.4.2.4): the Settings list at the top, in the middle and at Minimap, the pause menu, photo mode with its question, free
roaming. A game built before needs **Rebuild** once, as the two places are new gates. The test is `dm/host/tests/t_mkw_wide.c`.

## The port's smaller textures

The port halved many of the terrain's textures, while the game still copies them into arrays of the old size and block format. The console's GPU filters such a copy; here they were left out, so cliffs and roads were black, trees looked torn and the race's boards were magenta. They are packed again in a compute pass since 2026-12-25 ([rendering.md](../../../peanuts-docs/reference/rendering.md), "Copies between block-compressed textures of other block sizes"): 39.5 million blocks while the menus' scenes load, no dropped frames.

## Shaders

11,560 in the 1.0.0 split, made on the tablet: 7,261 pixel, 3,548 vertex, 726 compute, 18 mesh and 7 task. 11,450 of them are 1.8.0's too. The tables hold hashes only.

The first build on the tablet takes the RomFS from the `switch` folder where it is; nothing is copied first. Every shader was made.

## On the tablet

Lenovo TB323FU (Adreno 840, Turnip 27.0.0-R4, panel 3040x1904), test builds 1.3.9.4 to 1.3.9.17, 2026-12-25, a test save:

- Title, the menus with their attract scenes, character and course choice, Mario Bros. Circuit: a full lap at 60.0 fps, every frame on time. 1,200 to 2,460 draws a frame; the GPU works 10 to 11 ms of the 16.7, recording the replay takes 9 to 13 ms, of which mesh shaders through compute 1.7 ms.
- Fixed on the way: the race's GPU hang ([GPU waits](#gpu-waits)); models in pieces (a bind of NVN2's 32 vertex states, `dm/gfx/nvn/nvn_vert16.h`); black cliffs and roads, magenta boards ([above](#the-ports-smaller-textures)).

## Open

- The GPU hung once more in a menu (submission -4 at frame 3172), with the waits passed already; it did not come back in ten more starts. The driver's own words are in the log now when it does (`DM_VK_DRIVER_ERRORS`).
- One course and one lap were driven. Free roaming, the other courses, Knockout Tour, multiplayer and online play were not.
- The console's own files of 1.0.0 were not tried here: only the port's reduced ones.
- `storage pages … not mapped by the guest` in the log: the tails of textures the game never fills. No fault in the picture was seen from it.

## Builds

| Version | Modules (build IDs) | Here |
|---|---|---|
| 1.0.0 (`v0`) | main `9e244438c3d8ef1c703a6a85ef99c4f0`, subsdk0 `d39a7a3d44530bb61b35690e5b0383d5` (ecli), sdk `90ebba182862b9ecdc21fcb87b999012`, SDK 19.3.3 | registered |
| 1.8.0 (`v0` of a later dump, or update 917504) | main `d00e4f39…`, subsdk0 `746302f4…` (movie), subsdk1 `8dec9c0b…` (ecli), sdk `7a68b13d…` | not registered; upstream's build |

## Upstream's findings on 1.8.0

Other pages point here. Each is upstream's, measured on 1.8.0, and shortened; the full text is in the history (above).

### Render resolution (Android; 1.8.0)

The game does not draw at its window's size. The swap chain is 3840x2160 in both operation modes; the 3D scenes' size follows the operation mode and the Switch 2 graphics scale, and the final composite stretches the scene to the window's crop: handheld scale 0 is 1920x1080, handheld scale 2 1280x720, docked scale 1 2048x1152, docked scale 2 1706x960. `DM_WINDOW_SIZE` is not this game's lever, `DM_GRAPHICS_SCALE` is ([services.md](../../../peanuts-docs/reference/services.md)). The `graphics_scale` rows hold for 1.0.0 too: 1280x720 was used in the runs above.

### Frame rate cap (Android; 1.8.0)

The framework runs one or two fixed steps of 1/60 s a frame. The `fps_steps` row held 30 and 20 fps at full game speed through that count. Its addresses are 1.8.0's, so 1.0.0 has no such row: a cap below 60 is not offered at full speed here.

### Prepare on the phone (1.8.0)

The supported build is the base game, so the app has to offer Prepare for files without an update; and a shader that does not build on the Mac either must not stop the shaders step. Both were general and are fixed ([packing.md](../../../peanuts-docs/reference/packing.md)).

## Found on this game

On 1.0.0, by this fork: the copies between compressed textures of other block sizes ([rendering.md](../../../peanuts-docs/reference/rendering.md)) and the bind of NVN2's 32 vertex states (`dm/gfx/nvn/nvn_vert16.h`). On 1.8.0, by upstream: the entries of the reference pages that name this game, among them the graphics scale, the fixed steps per frame, the GPU waits across queues, sparse texture arrays, and mesh programs filed under their SPH's stage.
