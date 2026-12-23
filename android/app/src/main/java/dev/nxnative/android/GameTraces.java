package dev.nxnative.android;
// GANUPI: new file. Everything the app made for one game outside its build folder, so Delete leaves nothing of it behind. Without Android (tested on the PC).

import java.io.File;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.util.ArrayList;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Set;
import java.util.regex.Pattern;

/**
 * Found by the title ID in a name, only right inside the folders listed here, never by walking the storage: the keys, the users and every folder that holds saves
 * (saves/, save/, save-backups/, saves-folder/, saves-test/, save-seed/, save-starts/) are not among them. GameDelete checks each result against the save folders again.
 */
final class GameTraces {
    private GameTraces() {}

    // The app's private files, its no-backup files and its external folder; "" is the folder itself
    private static final String[] FILES = {"aoc", "touch-frames", "cheats", "mods_stage", "mod_shaders", "local", "upgrade"};
    private static final String[] FOR_BUILD = {"icons", "peanuts/profiles", "peanuts/kits"};   // what a new build of a kept game file uses again
    private static final String[] NO_BACKUP = {"reuse"};   // the last build's shader library and records: often as large as the build
    private static final String[] EXTERNAL = {"", "temp", "aoc", "logs", "reports", "build-logs", "packs", "upgrade"};   // temp: the drivers' pipeline caches

    /** Whether a file's or a setting's name is of this title: its ID stands in it on its own, not inside a longer number */
    static boolean names(String name, String titleId) {
        return name != null && Pattern.compile("(?<![0-9A-Fa-f])" + Pattern.quote(titleId) + "(?![0-9A-Fa-f])", Pattern.CASE_INSENSITIVE).matcher(name).find();
    }

    /** A setting that goes with the game. Not the save folder picked for it: the saves stay, and a game added again must find them */
    static boolean setting(String key, String titleId) { return names(key, titleId) && !key.startsWith("save_"); }

    /** What is there now; work: where its <title ID>-work may lie (beside the game file, in its build folder), gameGoes: the game file is deleted too, so what a new build would use goes as well */
    static List<File> find(String titleId, File files, File noBackup, File cache, File external, List<File> work, boolean gameGoes) {
        Set<File> out = new LinkedHashSet<>();
        if (titleId == null || !titleId.matches("[0-9A-Fa-f]{16}")) return new ArrayList<>();
        in(out, files, FILES, titleId);
        if (gameGoes) in(out, files, FOR_BUILD, titleId);
        in(out, noBackup, NO_BACKUP, titleId);
        in(out, cache, new String[] {""}, titleId);
        in(out, external, EXTERNAL, titleId);
        for (File w : work) if (w != null && w.getName().equalsIgnoreCase(titleId + "-work") && Files.isDirectory(w.toPath(), LinkOption.NOFOLLOW_LINKS)) out.add(w);
        return new ArrayList<>(out);
    }

    private static void in(Set<File> out, File root, String[] folders, String titleId) {
        if (root == null) return;
        for (String s : folders) {
            File[] l = (s.isEmpty() ? root : new File(root, s)).listFiles();
            if (l != null) for (File f : l) if (names(f.getName(), titleId) && !f.getName().endsWith(".lock")) out.add(f);   // .lock: held while its folder is deleted (StorageScan.reuseLock)
        }
    }
}
