# Changelog

What each version of Ganupi Native brought. APKs: [releases page](https://github.com/Toakhorizone/Ganupi-Peanut/releases).

## 1.4.3 (2026-12-30)

**Fixes**
- Mario Kart World with Fill: the Settings list no longer has text covered at its edges and beside its arrows, or half a row below its frame. Needs Rebuild once.
- Luigi's Mansion 3 holds its frame rate: a steady 30 at a cap of 30 (60 shown with frame generation), where it fell to 24 to 28, and 60 at a cap of 60.
- Home: the clock and the buttons at the top stay in place, as far from the top edge as from the side.

**Known**
- Mario Kart World can still close by itself, rarely, with Turnip drivers, after a GPU fault. The cause is not found yet.
- Measured on a Lenovo TB323FU (Snapdragon 8 Elite Gen 5) alone.

## 1.4.1 (2026-12-28)

**One more game**
- Mario & Sonic at the Olympic Games Tokyo 2020 (1.0.1): title, menus, 100m and Dream Racing at 60 fps. The other events and Story Mode are not tested.

**Fixes**
- MOBILE SUIT GUNDAM SEED BATTLE DESTINY REMASTERED no longer stops when the first mission starts (Turnip drivers).
- Snapdragon frame generation: fewer torn edges and dark specks beside things that pass close to the camera (Donkey Kong Bananza, Canyon Layer). A thin dark haze can remain there.

**Fill the screen in more games**
- Mario & Sonic at the Olympic Games Tokyo 2020, Gundam SEED Battle Destiny and Monster Hunter Rise: menus and 3D. Not tried yet in later Gundam missions or on a hunt.
- One Piece: Pirate Warriors 4: menus and title; not tried in a battle yet, so the app marks it Untested.

**Known**
- Measured on a Lenovo TB323FU (Snapdragon 8 Elite Gen 5) alone.
- A Sonic X Shadow Generations `.nup` whose base is the Sonic Generations part stops a few seconds after the start: make the file again from the dump.

## 1.4 (2026-12-28)

**Sixteen more games**
- Switch 2, run as a handheld: Donkey Kong Bananza, Mario Kart World (1.0.0), Fast Fusion, The Legend of Zelda: Ocarina of Time (1.1.1 and 1.1.3).
- Mario Golf: Super Rush, Mortal Kombat 11, Ni no Kuni II: Revenant Kingdom, Need for Speed: Hot Pursuit Remastered, Taxi Chaos 2, MOBILE SUIT GUNDAM SEED BATTLE DESTINY REMASTERED.
- Super Mario Party Jamboree, Hyrule Warriors: Definitive Edition, Stardew Valley, NieR:Automata, Persona 5 Royal (Asia), DOOM Eternal: in the list, no run on Ganupi's tablet recorded yet.
- The Legend of Zelda: Tears of the Kingdom: update 1.5.0.
- Games kept in an Ounce2NX `switch` folder are found and read where they are.

**Fill the screen in more games**
- Animal Crossing: New Horizons, Burnout Paradise Remastered, Captain Tsubasa 2, Crash Bandicoot 4, Mario Golf, Mortal Kombat 11, Need for Speed: Hot Pursuit, Ni no Kuni II, Ori and the Will of the Wisps, Super Smash Bros. Ultimate, Taxi Chaos 2, Xenoblade Chronicles 3, Donkey Kong Bananza, Mario Kart World and Fast Fusion.

**Picture**
- Upscalers NIS and FSR 1.0, SMAA anti-aliasing, Output resolution and a Picture preset.
- Texture filtering: the game's own, 4x, 8x or 16x; 8x for every game by default.
- CRT filter: a sixth look, Fine grid, in the game's own colours.
- The 3D picture of a game with resolution presets keeps the size chosen in Settings, never below 720 lines.

**Frame generation**
- Snapdragon's own frame generation, with HUD text and numbers no longer torn, and fewer specks around moving characters.
- A 30 fps cap no longer switches it off, and it shows its frames evenly on a 60 Hz screen.
- Lossless Scaling: a `Lossless.dll` without shaders for Android (3.3.0) is passed over, with the reason; use 3.2.2.

**Speed and memory**
- Ocarina of Time on Turnip: about 40 fps in Kokiri Forest and the Lost Woods, and 160 to 240 MB less graphics memory.
- Old pictures a game has overwritten are given back: 2.89 to 2.43 GB of driver memory on the same way through Kokiri Forest.
- Less work a frame on the CPU for every game; the first start prepares shaders on several cores.
- A frame rate cap lets the clocks come down, so the device stays cooler.
- Dynamic resolution no longer jumps between sharp and soft at short bursts.
- The overlay's frame rate, 1% low and GPU time now follow what the display really shows.

**Home, Settings and mods**
- Home shows six games and then All games, moves smoothly, and puts the game just played first.
- Settings in six sections and one Graphics page; settings for all games or for one.
- Mod Manager: the mods and cheats of every game in one place; a mod belongs to the game it was added to.
- Delete a game from Settings > Build (its saves stay); move the whole Ganupi folder to another place or the SD card.
- PlayStation button icons in games. A driver picked in Settings wins over a game's recommended one.

**Fixes**
- A game's first build no longer stops at the free space check.
- Qualcomm's driver: walls no longer blink, clothes keep their colours.
- A code mod that touches the same code as Fill no longer keeps the game from starting.
- Closing the app after Settings no longer crashes it; lists and play time survive a crash.

**Known**
- Donkey Kong Bananza: the open Canyon Layer runs at 46 to 58 fps by Picture detail; the picture can turn brown when the camera is pressed against DK.
- Mario Kart World: one GPU hang in a menu, not explained.
- Later parts of most new games are not tested. Measured on a Lenovo TB323FU (Snapdragon 8 Elite Gen 5) alone.

**After the update**
- Rebuild your games: Settings > Build, the game, Rebuild.

## 1.3 (2026-12-20)

See the [release notes of 1.3](https://github.com/Toakhorizone/Ganupi-Peanut/releases/tag/v1.3.0).
