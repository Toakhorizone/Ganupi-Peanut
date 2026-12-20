package dev.nxnative.android;
// GANUPI: new file. Settings › Build's Delete on a ready game: the game leaves Home with its build, its game file and its saves kept.

import android.widget.Toast;

import java.io.File;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * Delete a game (Settings › Build's bin on a ready game, owner 2026-12-20): its list entry goes, so Home no longer shows it, and with it its build in the build folder
 * ({@code built/<game's name>/}): the pack with its shaders ({@code pack/}), its builds with mods ({@code mod-<hash>/}) and its graphics settings
 * ({@code graphics.ini}). Kept: the game file (.nup, .nsp, .xci… wherever it is, a .nup in the build folder too), the folder's {@code mods/} and every save
 * (the save folder is never inside what goes: checked, and nothing is deleted when it is). Settings › Build still lists the game, to build it again.
 * Refused while the game runs or while a build of it runs or waits.
 */
final class GameDelete {
    private GameDelete() {}

    /** Asks first (what goes with its size, what stays), then deletes; after (may be null) runs on the main thread once it is done */
    static void ask(MainActivity a, Game g, Runnable after) {
        if (busy(a, g)) return;
        File dir = buildDir(g);
        File save = Folders.save(a, g);
        new Thread(() -> {
            List<File> parts = dir == null ? new ArrayList<>() : parts(dir);
            long bytes = 0;
            for (File p : parts) bytes += size(p);
            String why = null;
            for (File p : parts) if (save != null && (SaveStore.inside(save, p) || SaveStore.inside(p, save))) why = "Its saves are inside its build folder (" + save.getPath() + "): nothing was deleted.";
            long total = bytes;
            String stop = why;
            a.runOnUiThread(() -> {
                if (a.isFinishing() || a.isDestroyed()) return;
                if (stop != null) { a.error(stop); return; }
                String what = parts.isEmpty() ? "Deleted: its place on Home. It has no build to delete."
                        : "Deleted: its place on Home and its build, " + SaveStore.size(total) + " in " + dir.getPath() + " (the pack, its shaders and its graphics settings).";
                Ui.confirmDanger(a, "Delete " + g.name + "?", what + "\n\nKept: your game file and your saves"
                                + (save != null ? " (" + save.getPath() + ")" : "") + ". Settings › Build still lists the game, so you can build it again.\n\nThis cannot be undone.",
                        "Delete", () -> delete(a, g, dir, parts, after));
            });
        }, "ganupi-delete-size").start();
    }

    private static boolean busy(MainActivity a, Game g) {
        if (SaveUi.gameRunning(a, g)) { a.error(g.name + " is running: stop it first (its in-game panel › Stop the game)."); return true; }
        dev.peanuts.build.BuildQueue q = dev.peanuts.build.BuildPipeline.queueNow();
        if (q != null) for (dev.peanuts.build.BuildQueue.Item it : q.items())
            if (it.titleId().equalsIgnoreCase(g.titleId) && !it.stopped()) { a.error(g.name + " is being built or waits in the build queue: stop its build first."); return true; }
        return false;
    }

    /** The game's own build folder: the pack's parent when it is marked with the game's title ID or named by it; null when its pack is elsewhere */
    static File buildDir(Game g) { return buildDir(g.titleId, g.packDir); }

    static File buildDir(String titleId, String packDir) {
        if (packDir == null || packDir.isEmpty() || titleId == null) return null;
        File pack = new File(packDir), dir = pack.getParentFile();
        if (dir == null || !pack.getName().equals("pack")) return null;
        String id = titleId.toUpperCase(Locale.ROOT);
        return id.equals(BuildFolders.markOf(dir)) || dir.getName().equalsIgnoreCase(id) ? dir : null;
    }

    /** What goes from the build folder: pack/, every mod-&lt;hash&gt;/ and graphics.ini, as they are there */
    static List<File> parts(File dir) {
        List<File> out = new ArrayList<>();
        File[] l = dir.listFiles();
        if (l == null) return out;
        for (File f : l) {
            String n = f.getName();
            if (f.isDirectory() && (n.equals("pack") || n.startsWith("mod-"))) out.add(f);
            else if (f.isFile() && n.equals(GanupiHome.GAME_FILE)) out.add(f);
        }
        return out;
    }

    private static void delete(MainActivity a, Game g, File dir, List<File> parts, Runnable after) {
        if (busy(a, g)) return;   // started or queued while the question showed
        List<Game> list = Game.load(a);
        list.removeIf(x -> x.gameDir.equals(g.gameDir) && !GameList.otherProgram(x.titleId, g.titleId, g.gameDir));
        Game.save(a, list);
        PickedNup.forget(a, new File(g.gameDir));   // a .nup used where it is: its read permission goes back (another entry of it keeps it)
        new Thread(() -> {
            for (File p : parts) SaveStore.deleteTree(p);
            BuildSize.forget(g.titleId);
            boolean left = false;
            for (File p : parts) left |= p.exists();
            if (dir != null) {   // nothing of the game's left in its folder: the folder goes too (its mark with it)
                File[] rest = dir.listFiles();
                if (rest != null && rest.length == 1 && rest[0].getName().equals(BuildFolders.MARK)) rest[0].delete();
                dir.delete();   // only when empty
            }
            boolean notAll = left;
            a.runOnUiThread(() -> {
                if (a.isFinishing() || a.isDestroyed()) return;
                a.refresh();
                if (after != null) after.run();
                if (notAll) a.error("Not all of " + g.name + "'s build could be deleted (" + dir + ").");
                else dev.peanuts.ui.Toasts.makeText(a, g.name + " deleted. Your game file and saves are kept.", Toast.LENGTH_LONG).show();
            });
        }, "ganupi-delete").start();
    }

    static long size(File f) {
        if (!Files.isDirectory(f.toPath(), LinkOption.NOFOLLOW_LINKS)) return f.length();
        long s = 0;
        File[] l = f.listFiles();
        if (l != null) for (File x : l) s += size(x);
        return s;
    }
}
