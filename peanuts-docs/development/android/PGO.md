# The compiler's profile of the host (Android)

`libnxhost.so` is compiled with a profile of real games, `android/host/nxhost.profdata`: how often each function and branch ran, which functions the indirect calls reached and how large the copies were. The compiler inlines, orders and splits the code by it. The work is the same; it takes fewer instructions and cache lines. Measured gains are in [rendering.md](../../reference/rendering.md), "Many small checks a draw on the replay thread".

A normal build uses the file when it is there. Functions changed since the profile was made are compiled as they would be without one, so the profile does not have to be made again for each change. Make it again after large changes to the renderer.

| Gradle property | CMake | Build |
|---|---|---|
| none | `NX_PGO=use` | with `nxhost.profdata` |
| `-PnxPgo=gen` | `NX_PGO=gen` | records a profile; slower, never for a release |
| `-PnxPgo=off` | `NX_PGO=off` | without a profile, to compare |
| `-PnxLto=off` | `NX_LTO=off` | without link-time optimisation (ThinLTO, on by default): a quicker build |

## Make a profile

1. Build with `-PnxPgo=gen -PnxLto=off` and install the APK over the app.
2. Play a few different games for some minutes each, menus and loading included. Each game's process writes `files/pgo/nxhost.profraw` in the app's folder every 5 seconds, over the file of the game before: copy it away after each game.

   ```bash
   adb pull /sdcard/Android/data/<package>/files/pgo/nxhost.profraw ori.profraw
   ```

3. Merge them, with the NDK's tool. `--sparse` leaves out the functions that never ran.

   ```bash
   llvm-profdata merge --sparse -o android/host/nxhost.profdata ori.profraw botw.profraw tennis.profraw
   ```

4. Build again without the property, and delete `files/pgo` on the device.

The files hold the names and counts of the host's own functions. No game data is in them.
