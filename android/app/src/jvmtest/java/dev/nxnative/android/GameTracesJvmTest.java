// GANUPI: what a deleted game leaves in the app's own folders (GameTraces) on the JVM, run by peanuts/tests/test_game_traces.py.
package dev.nxnative.android;

import java.io.File;
import java.nio.file.Files;
import java.util.List;
import java.util.TreeSet;

/** Everything of the one game is found and nothing of another game's, of a save's or of the keys' folders. Prints "ok" and the number of files made. */
public final class GameTracesJvmTest {
    private static final String ID = "0100000000000A01", OTHER = "0100000000000A02";
    private static int made;

    private static void make(File root, String path) throws Exception {
        File f = new File(root, path);
        if (path.endsWith("/")) Files.createDirectories(f.toPath());
        else { Files.createDirectories(f.getParentFile().toPath()); Files.createFile(f.toPath()); }
        made++;
    }

    private static TreeSet<String> found(File t, boolean gameGoes) {
        List<File> l = GameTraces.find(ID, new File(t, "files"), new File(t, "nb"), new File(t, "cache"), new File(t, "ext"), List.of(new File(t, "games/" + ID + "-work")), gameGoes);
        TreeSet<String> out = new TreeSet<>();
        for (File f : l) out.add(t.toPath().relativize(f.toPath()).toString().replace('\\', '/'));
        return out;
    }

    private static void same(TreeSet<String> have, String... want) {
        if (!have.equals(new TreeSet<>(List.of(want)))) throw new AssertionError("found " + have + "\nwant " + new TreeSet<>(List.of(want)));
    }

    public static void main(String[] args) throws Exception {
        File t = new File(args[0]);
        for (String id : new String[] {ID, OTHER}) {
            for (String p : new String[] {"files/cheats/" + id + ".json", "files/mods_stage/" + id + "/", "files/mod_shaders/" + id + ".log", "files/icons/" + id + ".png",
                    "nb/reuse/" + id + "/", "nb/reuse/" + id + ".lock", "cache/pack-" + id + ".tmp", "ext/logs/" + id + ".log", "ext/temp/" + id + "/", "games/" + id + "-work/",
                    "files/saves/" + id + "/", "files/save-backups/" + id + "/", "files/users/" + id + "/", "ext/saves/" + id + "/"}) make(t, p);
        }
        make(t, "files/cheats/F" + ID + ".json");   // a longer number that holds the ID is another file
        String[] stays = {"files/cheats/" + ID + ".json", "files/mods_stage/" + ID, "files/mod_shaders/" + ID + ".log", "nb/reuse/" + ID, "cache/pack-" + ID + ".tmp",
                "ext/logs/" + ID + ".log", "ext/temp/" + ID, "games/" + ID + "-work"};
        same(found(t, false), stays);   // the game file stays: its icon too, for the next build
        String[] goes = java.util.Arrays.copyOf(stays, stays.length + 1);
        goes[stays.length] = "files/icons/" + ID + ".png";
        same(found(t, true), goes);
        if (!GameTraces.find("..", t, t, t, t, List.of(), true).isEmpty()) throw new AssertionError("no title ID: nothing");
        if (GameTraces.setting("save_dir_" + ID, ID) || !GameTraces.setting("fps_" + ID, ID)) throw new AssertionError("a game's settings go, its save folder's does not");
        System.out.println("ok " + made);
    }
}
