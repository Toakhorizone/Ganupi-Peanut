# Troubleshooting

Start with the first steps below: they find most problems, and they give you what a bug report needs. Then look up what you see in the [index](#what-you-see-and-where-to-look).

## First steps

1. Update the app: Settings › App › **Check for updates**. Many problems are fixed in the newest version; after an update, build your games again ([Updates](../faq/updates.md)).
2. When a game stops or misbehaves, [share its log](#share-log) right away, before you start the game again.
3. Look up what you see in the [index](#what-you-see-and-where-to-look). If nothing there helps, [open an issue](#opening-an-issue).

## Share log

Every start of a game writes a log. **Share log** sends one through Android's share menu: to a mail, a chat, or a file you save. Nothing leaves the device unless you share it.

Share log sends the newest log, and the next start of the game writes a new one. So share right after the problem, before you start the game again.

| Where | What it sends |
|---|---|
| The **Share log** button of "The game stopped unexpectedly" | The log of the run that stopped, and the digest the notice wrote of it ([the notice](start-and-crashes.md#the-game-stopped-unexpectedly)). |
| The game's page: hold its cover on Home › **Help** › **Share log…** | This game's newest run or its newest build. |
| The in-game menu, while the game runs › **Share log** | This run's log so far ([the in-game menus](../Side-Panel-In-Game.md)). |
| Settings › Help › **Share log** | The newest run of any game, or the newest build. |
| The start screen's card "The game stopped while starting" (with Smooth Experience) | The log of that start. |
| A stopped or failed build's card on Home, the Prepare card, or **Share build log** | The build's log as one `.zip` ([Builds](builds.md)). |

When a game has a game log and a build log, Share log asks which: **Newest game run** or **Newest build**, each with when it happened and how it ended, for example "Stopped today at 14:32 after 18 min". For a problem while playing, pick **Newest game run**.

### Where the logs are

The app keeps its logs in its own folder on the device's storage, `Android/data/dev.nxnative.android.peanuts/files/logs/`. Share log is the easy way to get them.

| Log | File name |
|---|---|
| A game's run | `<title ID>-<date>-<time>.log`: the name starts with the game's title ID. The app keeps each game's ten newest. |
| The notice's digest of a run | `<title ID>-<date>-<time>.digest.txt`, beside that run's log. |
| A build | A `.zip` made when you share it, kept for a day ([Builds](builds.md)). |

### What a game's log holds

Besides what the game and the app did, a game's log near its top says:

- the GPU driver it started with: `GPU driver: system` or `GPU driver:` and the driver's name;
- the result of its start-up check: a line `[readiness]` with PASS, WARN or FAIL, and what was missing;
- the settings you changed from the defaults: each Advanced row you set, and each `DM_` line of your own `env.txt` or a game's **Extra environment**, as lines that start with `[adv]` (a folder path shows as `<path>`). With nothing changed, the line says `[adv] none`.

So a helper sees your settings without asking. [GPU drivers](../faq/gpu-drivers.md) shows how to read which driver really ran.

## What to send

For a problem with a game:

- what happened, where in the game, and any message on the screen, word for word; for "The game stopped unexpectedly", its code (for example `gpu-hang`);
- the log of that run (above), shared before the game started again;
- what [Not ready for this game](start-and-crashes.md#not-ready-for-this-game) said, if it showed: its **Details** have **Copy report**;
- the GPU driver and its version, and whether another driver does the same;
- the settings you changed for the game;
- for a wrong picture, a screenshot or a short video;
- for a problem at a certain place in the game, a backup of your save from just before it (hold the cover › **Saves** › **Back up saves**; [Saves and users](../faq/saves-and-users.md)).

For a build that went wrong: the build's `.zip` from **Share log** › **Newest build** ([Builds](builds.md)).

Never attach, offer or link game files, keys or firmware. Logs, saves and screenshots are fine.

## Opening an issue

Open an [issue](https://github.com/igawa6/peanuts-native/issues/new/choose) and pick the form that fits. Most fields are a pick from a list; the forms say where each thing is.

| Form | For |
|---|---|
| **Game problem** | "A game crashes, freezes, shows a black screen, draws wrong, runs slowly, sounds wrong, or its controls or saves misbehave". It asks for the log of that run. |
| **Build problem** | "Adding a game went wrong: the import, Prepare or the companion failed, stopped or never finished, or the app closed during it". It asks for the build log's `.zip`. |
| **Setup or app problem** | "Keys, firmware, the game folder and library, storage, a GPU driver, a companion or mod install, saves, the second screen, or the app itself". |
| **Desktop builder problem** | Building a game on a computer ([the desktop builder](../../development/BUILDER.md)). A problem with the Peanuts Native Builder app goes to that app's own issues, which the form links. |
| **Feature request** | One idea per post. Search first, and add a 👍 to an existing one. |
| **Question, device report or development topic** | "Ask how something works, tell how a game runs on your device, or discuss how to build or contribute something". |

Requests for new games, or for another version or DLC of a game, are not accepted as issues and are closed. The games and versions the app supports are in the README's [Supported games](../../../README.md#supported-games).

A companion's page that shows something wrong goes to the [companions' own issues](https://github.com/igawa6/eden-duo-companions/issues). A companion that does not install or start is a **Setup or app problem**.

Before you send: update the app, build the game again (hold its cover › **Build** › **Rebuild**), and try once more. Many reports are fixed by that.

## What you see, and where to look

| What you see | Where to look |
|---|---|
| A game does not start, a question comes instead of the game, **Not ready for this game**, **Cannot start**, a black screen, the game freezes | [A game does not start, or stops](start-and-crashes.md) |
| "The game stopped unexpectedly", a code such as `gpu-hang` or `oom-android`, **Try:** a setting | [A game does not start, or stops](start-and-crashes.md#the-game-stopped-unexpectedly) |
| Missing or black objects, "% of draws skipped", "Preparing graphics", flicker, stripes, a picture too bright, a driver that made it worse | [The picture is wrong](graphics.md) |
| A build that fails, stops, stalls, pauses for heat, or runs out of storage or memory | [Builds](builds.md) |
| A game that is not listed, has no cover, says **File gone** or **Wrong version**, file access, the microSD card | [Library and files](library-and-files.md) |
| A low frame rate, a hot device, battery drain, crackling sound | [Performance and audio](performance-and-audio.md) |
| A message about the keys or the firmware | [Keys and firmware](../faq/keys-and-firmware.md) |
| What a label on a cover means, a game the app does not support | [Library](../faq/library.md) |
| A build that sits at the same percentage, or was interrupted | [Building](../faq/building.md) |
| A driver the app marks as drawing broken, a Mali or other non-Adreno GPU | [GPU drivers](../faq/gpu-drivers.md) |
| A companion that is empty or waiting | [Companions](../faq/companions.md) |
| Cheats or mods after a game update | [Mods and cheats](../faq/mods-and-cheats.md) |
| A save that is missing, or a removed user's saves | [Saves and users](../faq/saves-and-users.md) |
| Your games after an app update | [Updates](../faq/updates.md) |
| Controls, settings, the overlay | [Playing](../faq/playing.md) |
| Playing together | [Multiplayer](../faq/multiplayer.md) |
