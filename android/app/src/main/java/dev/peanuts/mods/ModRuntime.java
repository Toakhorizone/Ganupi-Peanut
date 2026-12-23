package dev.peanuts.mods;

import android.content.Context;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.List;

/**
 * Play-time wiring for {@link ModStore} (DESIGN-MODS.md "Launch hook"/"Cheats"): called from {@code GameActivity.start()}'s env assembly, once per
 * launch, to turn the enabled mods into the two env lines the host already understands — no new host mechanism, both already exist and are tested
 * (dm/host/tests/t_fs.c "base + overlay" for the overlay; dm/host/hle_cheats.c's own build-ID scan for cheats):
 * <ul>
 * <li>{@code DM_ROMFS_OVERLAY=<dir1>:<dir2>:...} — hle_fs.c:222-223 reads it once per {@code rom} mount; {@code rom_overlay_path} (hle_fs.c:375-388)
 *     checks the roots in that order and the <b>first one that has the file wins</b>; {@code dir_snapshot} (hle_fs.c:1289-1326) unions every root's
 *     directory listing so files the mods don't touch still show from the base RomFS. No copying: the directories are read live, so this is cheap
 *     even for a multi-GB romfs mod.</li>
 * <li>{@code DM_CHEATS=<folder>} — hle_cheats.c scans one flat folder (plus its {@code atmosphere/contents/<tid>/cheats} tree) for
 *     {@code <build id>.txt} by name; only one folder is ever read, so two enabled mods' cheats are staged (copied, not symlinked — shared storage
 *     refuses symlinks, the same FUSE limit {@code GameActivity}'s own DLC-link comment notes) into one folder under the app's own files, first
 *     enabled mod's file winning a same-named collision.</li>
 * </ul>
 * Only "files"-kind content (romfs, cheats) is ever wired here. A "code" mod's exefs/exefs_patches never reach the normal build's process at
 * all — {@link ModStore#needsBuild} is what the Mods section (dev.peanuts.settings.ModsSection) reads to offer "Build with mods" instead of pretending the code ran.
 */
public final class ModRuntime {
    private ModRuntime() {}

    /** A game's mods folder: <game home>/mods, beside its .nup (owner, 2026-11-13: mods next to the game's build): <build folder>/<title ID>/mods for a
     *  game in a build folder, <game folder>/<Name>/mods beside the .nup and <title ID>-work otherwise. Several .nup files in one folder share it, each game
     *  with its own mods of it ({@link ModStore#list}) */
    public static File modsRoot(File gameHome) { return new File(gameHome, "mods"); }

    /** Pure home selection for {@link #home}: uses {@code NspDirect.gameHome(builtGame)} when the built game exists or is a picked-.nup stand-in
     *  (whose path is never created on disk by design, PickedNup/PickedPath), matching GameActivity, MainActivity, CheatsBridge and LocalStart */
    static File resolveHome(File builtGame, boolean pickedStandIn, File buildGameDir, File plannedHome) {
        if (builtGame != null && (builtGame.exists() || pickedStandIn)) return dev.peanuts.build.NspDirect.gameHome(builtGame);
        return buildGameDir != null ? buildGameDir : plannedHome;
    }

    /** The game home its mods go in: the built game's folder (the .nup's, or a dump folder itself); before the first build, where the build will put
     *  it: the build folder's <title ID> when one is set, else the planned folder beside the dump (LibraryScanner.Title.home) */
    public static File home(Context c, String titleId, File builtGame, File plannedHome) {
        File buildGameDir = dev.peanuts.PeanutsPrefs.buildGameDir(c, titleId);
        boolean picked = pickedStandIn(c, builtGame);
        File home = resolveHome(builtGame, picked, buildGameDir, plannedHome);
        if (picked && buildGameDir != null) adoptMods(buildGameDir, home);
        return home;
    }

    /**
     * Before #2636 the Mods page of a .nup picked in place kept its mods in the build folder's &lt;title ID&gt; (without a build folder, in packs/, which all such
     * games shared: those stay, as nothing there says whose they are). The build folder's is this title's alone, so its mods move to the game's home, where its
     * start reads them: once, while the home has none and no game of its own lives beside them. A rename, so the same volume only; else they stay. Whether they moved
     */
    static boolean adoptMods(File from, File home) {
        File old = modsRoot(from), now = modsRoot(home);
        if (from.equals(home) || now.exists() || !old.isDirectory()) return false;
        File[] games = from.listFiles(f -> f.getName().toLowerCase(java.util.Locale.ROOT).endsWith(".nup") || dev.peanuts.build.NspDirect.isDirect(f));
        if (games == null || games.length > 0) return false;   // a game built there owns these mods
        return (home.isDirectory() || home.mkdirs()) && old.renameTo(now);
    }

    /** {@code PickedNup.is(Context, File)} by reflection: true for a .nup picked in place, whose stand-in path never exists on disk (PickedPath) */
    private static boolean pickedStandIn(Context c, File f) {
        if (c == null || f == null) return false;
        try {
            Class<?> k = Class.forName("dev.nxnative.android.PickedNup");
            java.lang.reflect.Method is = k.getDeclaredMethod("is", Context.class, File.class);
            is.setAccessible(true);
            return Boolean.TRUE.equals(is.invoke(null, c, f));
        } catch (Throwable t) { return false; }
    }

    /** The mods currently installed for this title, highest priority (wins first) first. A port between two versions of its mod kit is finished before anything reads
     *  it, and is no mod while it cannot be ({@link PortInstall#settle}). A mod that does not say its game (added before mod.json had the title ID) is this
     *  game's while the folder has no other game; beside another game's file it is no game's, so not here but in Mod Manager ({@link #strays}), which gives it
     *  one ({@link ModStore#setGame}). Before, every game of the folder started with it, and its files replaced theirs. Nothing is written here; a code mod a game
     *  was built with is that game's already ({@link #claimBuilt}), and one that is left out here stops Play ({@link #unclaimed}) */
    public static List<ModStore.Mod> mods(File gameHome, String titleId) {
        List<ModStore.Mod> l = settled(gameHome, titleId);
        if (titleId != null && l.stream().anyMatch(m -> m.titleId == null) && otherGameIn(gameHome, titleId)) l.removeIf(m -> m.titleId == null);
        return l;
    }

    /** The enabled code mods {@link #mods} leaves out: they do not say their game, and the folder has another game's file. The game's save may be the one made with
     *  them, and a start without them can write over it (issue #514): Play asks for their game first (dev.peanuts.settings.ModsSection.packToPlay) */
    public static List<ModStore.Mod> unclaimed(File gameHome, String titleId) {
        List<ModStore.Mod> l = titleId == null ? new java.util.ArrayList<>() : ModStore.enabledCodeMods(settled(gameHome, titleId));
        l.removeIf(m -> m.titleId != null);
        if (!l.isEmpty() && !otherGameIn(gameHome, titleId)) l.clear();
        return l;
    }

    /**
     * The {@link #unclaimed} code mods become the game's that has the build with mods made from them (built: whether a variant id has a pack): it was played with
     * them, so its save is theirs. Another game's file that came into the folder took them from it, and it started without them on that save. Looked for among all
     * games of the folder, so that the others start as before. No game has that build, or two games have one: nothing is written, and Play asks. Only the
     * title ID is written, their switch and place stay. The ones that are still no game's
     */
    public static synchronized List<ModStore.Mod> claimBuilt(File gameHome, String titleId, java.util.function.Predicate<String> built) {
        List<ModStore.Mod> l = unclaimed(gameHome, titleId);
        if (l.isEmpty()) return l;
        java.util.Set<String> ids = new java.util.LinkedHashSet<>();
        ids.add(titleId.toUpperCase(java.util.Locale.ROOT));
        ids.addAll(games(gameHome));
        String owner = null;
        for (String id : ids) {
            if (!built.test(ModStore.variantId(id, ModStore.enabledCodeMods(settled(gameHome, id))))) continue;
            if (owner != null && !ModStore.sameGame(owner, id)) return l;
            if (owner == null) owner = id;
        }
        if (owner == null) return l;
        String of = owner;
        l.removeIf(m -> {
            m.titleId = of;
            m.order = m.savedOrder;
            try { ModStore.save(m); return true; } catch (IOException e) { return false; }
        });
        return l;
    }

    /** The mods in a game home that none of these games (the ones the app knows there) lists: a mod without a game in a folder of several games, and a mod of a
     *  game the app does not know (Mod.titleId says which). For Mod Manager (dev.peanuts.ui.ModManager) */
    public static List<ModStore.Mod> strays(File gameHome, java.util.Collection<String> titleIds) {
        List<ModStore.Mod> l = settled(gameHome, null);
        if (l.isEmpty()) return l;
        boolean shared = false;
        for (String id : titleIds) if (otherGameIn(gameHome, id)) { shared = true; break; }
        boolean one = !shared && !titleIds.isEmpty();
        l.removeIf(m -> m.titleId == null ? one : titleIds.stream().anyMatch(id -> ModStore.sameGame(m.titleId, id)));
        return l;
    }

    private static List<ModStore.Mod> settled(File gameHome, String titleId) {
        if (gameHome == null) return new java.util.ArrayList<>();
        List<ModStore.Mod> l = ModStore.list(modsRoot(gameHome), titleId);
        boolean changed = false;
        for (ModStore.Mod m : l) changed |= PortInstall.settle(m.dir);
        if (changed) l = ModStore.list(modsRoot(gameHome), titleId);
        l.removeIf(m -> PortInstall.pending(m.dir));
        return l;
    }

    /** Whether a game home holds another game's file than titleId's. A file that cannot be read is no game; an update or an add-on in a file of its own is its game's */
    static boolean otherGameIn(File gameHome, String titleId) {
        File[] files = gameHome.listFiles();
        if (files != null) for (File f : files) {
            List<String> ids = titles(f);
            if (!ids.isEmpty() && ids.stream().noneMatch(id -> id.regionMatches(true, 2, titleId, 2, 11) || ModStore.addOnIndex(id, titleId) > 0)) return true;
        }
        return false;
    }

    /** The title IDs the game files of a game home have, each once: its games', and their updates' and add-ons' */
    public static java.util.Set<String> games(File gameHome) {
        java.util.Set<String> out = new java.util.LinkedHashSet<>();
        File[] files = gameHome.listFiles();
        if (files != null) for (File f : files) for (String id : titles(f)) out.add(id.toUpperCase(java.util.Locale.ROOT));
        return out;
    }

    /** The title IDs of a game file's packages, or of a direct NSP/XCI folder; empty for anything else (the "._" files a Mac leaves on a card too).
     *  {@code Nup.peek(File)} by reflection: a .nup's header alone */
    private static List<String> titles(File f) {
        List<String> out = new java.util.ArrayList<>();
        try {
            if (dev.peanuts.build.NspDirect.isDirect(f)) out.add(dev.peanuts.build.NspDirect.read(f).titleId);
            else if (!f.getName().startsWith(".") && (f.getName().endsWith(".nup") || f.getName().endsWith(".nsp")) && f.isFile()) {
                java.lang.reflect.Method peek = Class.forName("dev.nxnative.android.Nup").getDeclaredMethod("peek", File.class);
                peek.setAccessible(true);
                Object nup = peek.invoke(null, f);
                java.lang.reflect.Field packages = nup.getClass().getDeclaredField("packages");
                packages.setAccessible(true);
                for (Object p : (List<?>) packages.get(nup)) {
                    java.lang.reflect.Field id = p.getClass().getDeclaredField("titleId");
                    id.setAccessible(true);
                    out.add(String.format(java.util.Locale.ROOT, "%016X", id.getLong(p)));
                }
            }
        } catch (IOException | ReflectiveOperationException | RuntimeException e) { out.clear(); }
        return out;
    }

    /**
     * The {@code DM_ROMFS_OVERLAY} line to add to the launch env, or null when there is nothing for this method to add (no enabled mod ships a romfs
     * and there is no scene overlay either — the caller's existing scene-overlay line, if any, is then left exactly as it was).
     * <p>
     * Order: enabled mods first, in their list order (list order IS priority — {@link ModStore#list}'s {@code order} field), then the 3D-scene
     * overlay last (lowest priority) when one is active, since a mod intentionally replacing a file should win over a scene/resolution overlay that
     * only exists to serve a higher-resolution variant of the same file. This line is added to the env list after the scene code's own
     * {@code DM_ROMFS_OVERLAY} line, so it wins (the host's env is built with {@code setenv(..., overwrite=1)}; the last line for a given key wins —
     * see the scene code's own comment, "a DM_ROMFS_OVERLAY line of the user's comes later and wins").
     */
    public static String romfsOverlayEnv(Context c, File gameHome, String titleId, File sceneOverlayDirOrNull) { return romfsOverlayEnv(c, gameHome, titleId, sceneOverlayDirOrNull, null); }

    /**
     * The mods this start takes files and cheats from (ModStore.contributing): packDir is the pack being started, and a code mod counts only when that is
     * the build made for the code mods that are on (ModStore.playsVariant). With the game's own pack (their build missing, not ready, refused by the
     * launcher, still running), or without a pack to tell by (null), a code mod gives nothing: its files on the game's own code crashed the game
     */
    static List<ModStore.Mod> forStart(File gameHome, String titleId, File packDir) {
        List<ModStore.Mod> mods = mods(gameHome, titleId);
        return ModStore.contributing(mods, ModStore.playsVariant(titleId, ModStore.enabledCodeMods(mods), packDir));
    }

    /** The enabled mods' romfs folders for a start of packDir, first wins: what a frame rate variant's own files are merged with (VariantMerge) */
    public static List<File> romfsDirs(File gameHome, String titleId, File packDir) { return ModStore.enabledRomfsDirs(forStart(gameHome, titleId, packDir)); }

    /** As above for a start of packDir (GameActivity.start's pack folder): see {@link #forStart} */
    public static String romfsOverlayEnv(Context c, File gameHome, String titleId, File sceneOverlayDirOrNull, File packDir) {
        List<File> dirs = ModStore.enabledRomfsDirs(forStart(gameHome, titleId, packDir));
        if (dirs.isEmpty() && sceneOverlayDirOrNull == null) return null;
        StringBuilder b = new StringBuilder();
        for (File d : dirs) { if (b.length() > 0) b.append(':'); b.append(d.getPath()); }
        if (sceneOverlayDirOrNull != null) { if (b.length() > 0) b.append(':'); b.append(sceneOverlayDirOrNull.getPath()); }
        return "DM_ROMFS_OVERLAY=" + b;
    }

    /** The mods a start of packDir takes files from whose own shaders are not translated for this shader version yet (ModShaders.todo), first mod first */
    public static List<ModStore.Mod> shadersTodo(File gameHome, String titleId, File packDir, String chain) { return ModShaders.todo(forStart(gameHome, titleId, packDir), chain); }

    /** The {@code DM_VK_SHLIB_MODS} line for a start of packDir: the own shaders of the mods it takes files from (ModShaders.envLine); null when none has any */
    public static String shadersEnv(File gameHome, String titleId, File packDir, String chain) { return ModShaders.envLine(forStart(gameHome, titleId, packDir), chain); }

    /** The {@code DM_AOC_OVERLAY_<index>} lines for a start of packDir: each add-on's files from the mods of this start ({@link #forStart}), first mod first
     *  (hle_fs.c MountAddOnContent reads them before the add-on's own, #633); empty when no mod has files for an add-on */
    public static List<String> addOnOverlayEnv(File gameHome, String titleId, File packDir) {
        List<String> out = new java.util.ArrayList<>();
        for (java.util.Map.Entry<Integer, List<File>> e : ModStore.enabledAddOnRomfsDirs(forStart(gameHome, titleId, packDir)).entrySet()) {
            StringBuilder b = new StringBuilder();
            for (File d : e.getValue()) { if (b.length() > 0) b.append(':'); b.append(d.getPath()); }
            out.add("DM_AOC_OVERLAY_" + e.getKey() + "=" + b);
        }
        return out;
    }

    /** The SD card's lines for a start of packDir: DM_SDCARD, the game's own {@code sdcard} folder beside its mods (the game's writes), and DM_SDCARD_OVERLAY, the SD card
     *  files of the mods of this start ({@link #forStart}), first mod first, read before it (hle_fs.c MountSdCard). The folder is made when the game mounts the card */
    public static List<String> sdcardEnv(File gameHome, String titleId, File packDir) {
        List<String> out = new java.util.ArrayList<>();
        if (gameHome == null) return out;
        out.add("DM_SDCARD=" + new File(gameHome, "sdcard").getPath());
        StringBuilder b = new StringBuilder();
        for (File d : ModStore.enabledSdcardDirs(forStart(gameHome, titleId, packDir))) { if (b.length() > 0) b.append(':'); b.append(d.getPath()); }
        if (b.length() > 0) out.add("DM_SDCARD_OVERLAY=" + b);
        return out;
    }

    /**
     * The {@code DM_CHEATS} line, staging the enabled mods' {@code cheats/*.txt} into {@code <files>/mods_stage/<titleId>/cheats} (first enabled
     * mod wins a same-named file); null when no enabled mod ships any cheats, leaving the host's own default ({@code <DM_ROOT>/cheats}) in force.
     * The staging folder is small (plain text cheat files), so this runs synchronously on the launch path, same as the DLC-link setup beside it.
     */
    public static String cheatsEnv(Context c, File gameHome, String titleId) { return cheatsEnv(c, gameHome, titleId, null); }

    /** The enabled mods' cheats folders for a start of packDir, first mod first: what the launcher merges into upstream's cheat list when the game has one
     *  (dev.nxnative.android.ModCheats), in place of the staged folder below */
    public static List<File> cheatsDirs(File gameHome, String titleId, File packDir) { return ModStore.enabledCheatsDirs(forStart(gameHome, titleId, packDir)); }

    /** As above for a start of packDir: a code mod's cheats only with its build ({@link #forStart}) */
    public static String cheatsEnv(Context c, File gameHome, String titleId, File packDir) {
        List<File> dirs = ModStore.enabledCheatsDirs(forStart(gameHome, titleId, packDir));
        if (dirs.isEmpty()) return null;
        File stage = new File(new File(c.getFilesDir(), "mods_stage"), titleId.toUpperCase(java.util.Locale.ROOT) + "/cheats");
        try {
            ModImporter.deleteTree(stage);
            stage.mkdirs();
            for (File dir : dirs) {
                File[] files = dir.listFiles();
                if (files == null) continue;
                for (File f : files) {
                    if (!f.isFile()) continue;
                    File dst = new File(stage, f.getName());
                    if (dst.exists()) continue;   // the first (highest-priority) enabled mod's file for this name wins
                    Files.copy(f.toPath(), dst.toPath(), StandardCopyOption.COPY_ATTRIBUTES);
                }
            }
        } catch (IOException e) {
            return null;   // staging failed: play with the host's own default cheats folder rather than fail the launch over cosmetic cheats
        }
        return "DM_CHEATS=" + stage.getPath();
    }
}
