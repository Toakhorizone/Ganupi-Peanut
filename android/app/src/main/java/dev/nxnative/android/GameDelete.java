package dev.nxnative.android;
// GANUPI: new file. Settings › Library's Delete on a ready game: the game leaves Home with its build, its saves kept, its game file too unless the player deletes that as well.

import android.app.AlertDialog;
import android.widget.Button;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * Delete a game (Settings › Library's bin on a ready game, owner 2026-12-20): its list entry goes, so Home no longer shows it, and with it its build in the build folder
 * ({@code built/<game's name>/}): the pack with its shaders ({@code pack/}), its builds with mods ({@code mod-<hash>/}) and its graphics settings
 * ({@code graphics.ini}). With them everything else the app made for it (owner 2026-12-23, GameTraces): its settings, cheats, shader and pipeline caches, logs and reports, its
 * lines in Builds and the recent games. Kept: the game file (.nup, .nsp, .xci… wherever it is, a .nup in the build folder too), the folder's {@code mods/}, its play time and every save
 * (no save folder of any game, nor the folder that holds them, is inside what goes: checked when asking and again just before, and nothing is deleted when one is). Settings › Library still lists the game, to build it again.
 * Refused while the game runs or while a build of it runs or waits.
 * The dialog's switch Delete game file too (owner 2026-12-23), off each time, deletes the game file for good as well (RomFile: one plain file no other game needs); the saves stay.
 */
public final class GameDelete {
    private GameDelete() {}

    /** Asks first (what goes with its size, what stays), then deletes; after (may be null) runs on the main thread once it is done */
    static void ask(MainActivity a, Game g, Runnable after) {
        if (busy(a, g)) return;
        File dir = buildDir(g);
        File save = Folders.save(a, g);
        List<File> saves = saves(a, g);
        new Thread(() -> {
            List<File> parts = dir == null ? new ArrayList<>() : parts(dir);
            long bytes = 0;
            for (File p : parts) bytes += size(p);
            List<File> traces = traces(a, g, true);
            traces.removeAll(parts);
            long more = 0;
            for (File p : traces) more += size(p);
            List<File> all = new ArrayList<>(parts);
            all.addAll(traces);
            File hit = savesIn(all, saves);
            String why = hit == null ? null : "A save folder is inside what would be deleted (" + hit.getPath() + "): nothing was deleted, so no save is lost.";
            long total = bytes, rest = more;
            String mods = dir != null && new File(dir, "mods").isDirectory() ? ", the mods in its folder" : "";
            String stop = why;
            File rom = new File(g.gameDir);
            String keep = PickedNup.is(a, rom) ? "it was picked in another app" : !dev.peanuts.ui.Library.scannedOnce() ? "the game folders are still being read, so it is not known yet whether another game uses it"
                    : RomFile.refuse(rom, saves, dev.peanuts.ui.Library.filesOfOthers(a, g.titleId));
            long romBytes = rom.length();
            a.runOnUiThread(() -> {
                if (a.isFinishing() || a.isDestroyed()) return;
                if (stop != null) { a.error(stop); return; }
                String what = "Deleted: its place on Home" + (parts.isEmpty() ? "" : ", its build (" + SaveStore.size(total) + " in " + dir.getPath() + ")")
                        + ", its settings and cheats, and its caches and logs (" + SaveStore.size(rest) + ").";
                String saved = "your saves" + (save != null ? " (" + save.getPath() + ")" : "") + mods + " and its play time.", undo = "\n\nThis cannot be undone.";
                String without = what + "\n\nKept: your game file and " + saved + " Settings › Library still lists the game, so you can build it again."
                        + (keep == null ? "" : "\n\nThe game file cannot be deleted here: " + keep + ".") + undo;
                if (keep != null) { Ui.confirmDanger(a, "Delete " + g.name + "?", without, "Delete", () -> delete(a, g, dir, parts, null, 0, after)); return; }
                // one Delete; the switch, off each time, takes the game file along (owner 2026-12-23)
                dev.peanuts.ui.Sheet.Body body = new dev.peanuts.ui.Sheet.Body(a);
                TextView words = body.text(without);
                Switch too = new Switch(a);
                too.setText("Delete game file too");
                too.setTextSize(15);
                too.setTextColor(words.getTextColors());
                too.setMinHeight(Math.round(48 * a.getResources().getDisplayMetrics().density));
                body.group(too);
                TextView note = body.note(rom.getName() + ", " + BuildSize.words(romBytes));
                android.content.res.ColorStateList quiet = note.getTextColors();
                too.setOnCheckedChangeListener((v, on) -> {
                    words.setText(on ? what + "\n\nDeleted for good: your game file. There is no bin to take it back from: to play " + g.name + " again you need the file again.\n\nKept: " + saved + undo : without);
                    if (on) note.setTextColor(a.getColor(R.color.bn_danger)); else note.setTextColor(quiet);
                });
                AlertDialog d = new dev.peanuts.ui.Sheet(a).setTitle("Delete " + g.name + "?").setView(body)
                        .setPositiveButton("Delete", (x, w) -> { boolean with = too.isChecked(); delete(a, g, dir, parts, with ? rom : null, with ? romBytes : 0, after); })
                        .setNegativeButton("Cancel", null).create();
                d.setOnShowListener(x -> {
                    Button yes = d.getButton(AlertDialog.BUTTON_POSITIVE), no = d.getButton(AlertDialog.BUTTON_NEGATIVE);
                    if (yes != null) yes.setTextColor(a.getColor(R.color.bn_danger));
                    if (no != null) no.requestFocus();
                });
                d.show();
            });
        }, "ganupi-delete-size").start();
    }

    /**
     * GANUPI (owner 2026-12-21: saves never go with a delete): every save folder the app knows, this game's and every listed game's (a save folder set by hand,
     * the app's, the old one beside the game), with the folders that hold them. Read on the main thread, before the delete's own thread
     */
    static List<File> saves(MainActivity a, Game g) {
        List<File> out = new ArrayList<>();
        List<Game> all = Game.load(a);
        all.add(g);
        for (Game x : all) {
            File s = Folders.save(a, x);
            if (s != null) out.add(s);
            out.add(AppStorage.appSave(a, x.titleId));
            File old = Prefs.oldSaveDefault(new File(x.gameDir), x.titleId);
            if (old != null) out.add(old);
        }
        return out;
    }

    /** The first save folder a part holds or lies in (a part is the save, inside it, or holds it); also a folder that holds saves (the saves root) inside a
     *  part. Null when none: only then is anything deleted */
    static File savesIn(List<File> parts, List<File> saves) {
        for (File p : parts) for (File s : saves) {
            if (SaveStore.inside(s, p) || SaveStore.inside(p, s)) return s;
            File root = s.getParentFile();
            if (root != null && SaveStore.inside(root, p)) return root;
        }
        return null;
    }

    private static final java.util.Set<String> DELETING = java.util.concurrent.ConcurrentHashMap.newKeySet();

    /** Whether the game's files are being deleted now: no build of it starts meanwhile (BuildPipeline), whose new files would go too */
    public static boolean deleting(String titleId) { return titleId != null && DELETING.contains(titleId.toUpperCase(Locale.ROOT)); }

    private static boolean busy(MainActivity a, Game g) {
        if (deleting(g.titleId)) { a.error(g.name + " is being deleted already."); return true; }
        if (dev.peanuts.build.ModBuildPipeline.running() != 0) { a.error("A build with mods runs now: wait for it to finish, or stop it first."); return true; }   // it reads the game's build
        if (SaveUi.gameRunning(a, g)) { a.error(g.name + " is running: stop it first (its in-game panel › Stop the game)."); return true; }
        dev.peanuts.build.BuildQueue q = dev.peanuts.build.BuildPipeline.queueNow();
        if (q != null) for (dev.peanuts.build.BuildQueue.Item it : q.items())
            // GANUPI: only one that runs or waits: a finished one (ready) stays listed until the next batch, and the last game built could not be deleted
            if (it.titleId().equalsIgnoreCase(g.titleId) && (it.running() || it.waiting())) { a.error(g.name + " is being built or waits in the build queue: stop its build first."); return true; }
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

    /** What goes from the build folder: pack/, every mod-&lt;hash&gt;/, the builds' &lt;title ID&gt;…-work/ and graphics.ini, as they are there */
    static List<File> parts(File dir) {
        List<File> out = new ArrayList<>();
        File[] l = dir.listFiles();
        if (l == null) return out;
        for (File f : l) {
            String n = f.getName();
            if (f.isDirectory() && (n.equals("pack") || n.startsWith("mod-") || n.matches("(?i)[0-9A-F]{16}.*-work"))) out.add(f);
            else if (f.isFile() && n.equals(GanupiHome.GAME_FILE)) out.add(f);
        }
        return out;
    }

    /** rom: the game file that goes too, romBytes long when the player was asked; null keeps it */
    private static void delete(MainActivity a, Game g, File dir, List<File> parts, File rom, long romBytes, Runnable after) {
        if (busy(a, g)) return;   // started or queued while the question showed
        List<File> saves = saves(a, g);
        File hit = savesIn(parts, saves);   // GANUPI: checked again just before, in case a save folder was set meanwhile
        if (hit != null) { a.error("A save folder is inside what would be deleted (" + hit.getPath() + "): nothing was deleted, so no save is lost."); return; }
        List<Game> list;
        synchronized (Game.class) {   // read and written as one step: a scan or a build that ends adds to the list from its own thread
            list = Game.load(a);
            list.removeIf(x -> x.gameDir.equals(g.gameDir) && !GameList.otherProgram(x.titleId, g.titleId, g.gameDir));
            Game.save(a, list);
        }
        String deleting = g.titleId.toUpperCase(Locale.ROOT);
        DELETING.add(deleting);
        PickedNup.forget(a, new File(g.gameDir));   // a .nup used where it is: its read permission goes back (another entry of it keeps it)
        dev.peanuts.ui.Library.drop(g.titleId);
        a.refresh();   // off the lists at once: the deleting below takes some seconds
        boolean twice = list.stream().anyMatch(x -> x.titleId.equalsIgnoreCase(g.titleId));   // the same game listed from another file keeps its settings and caches
        new Thread(() -> { try {
            if (!twice) settings(a, g.titleId);   // before graphics.ini goes, which mirrors them (GanupiHome)
            for (File p : parts) SaveStore.deleteTree(p);
            BuildSize.forget(g.titleId);
            boolean left = false;
            for (File p : parts) left |= p.exists();
            if (dir != null) {   // nothing of the game's left in its folder: the folder goes too (its mark with it)
                File[] rest = dir.listFiles();
                if (rest != null && rest.length == 1 && rest[0].getName().equals(BuildFolders.MARK)) rest[0].delete();
                dir.delete();   // only when empty
            }
            boolean notAll = left, notAllTraces = false;
            // the build first: a game file without its build can be built again, a build without its game file cannot be played
            String kept = rom == null ? null : RomFile.refuse(rom, saves, dev.peanuts.ui.Library.filesOfOthers(a, g.titleId));
            if (rom != null && kept == null && !RomFile.delete(rom, romBytes)) kept = "it changed meanwhile, or Android did not let the app delete it";
            String romKept = kept;
            boolean gone = rom != null && kept == null;
            if (!twice) {
                List<File> traces = traces(a, g, gone);
                try (StorageScan.ReuseLock lock = StorageScan.reuseLock(a.getNoBackupFilesDir(), g.titleId, true)) {
                    for (File p : traces) if (savesIn(java.util.Collections.singletonList(p), saves) == null) SaveStore.deleteTree(p);
                } catch (RuntimeException e) { android.util.Log.w("nxnative", g.titleId + ": what was left of it: " + e); }
                for (File p : traces) notAllTraces |= p.exists();
                dev.peanuts.build.BuildPipeline.forget(a, g.titleId);
                dev.peanuts.launch.RecentGames.forget(a, g.titleId);
            }
            boolean tracesLeft = notAllTraces;
            a.runOnUiThread(() -> {
                if (a.isFinishing() || a.isDestroyed()) return;
                if (gone) dev.peanuts.ui.Library.forget(g.titleId);
                a.refresh();
                // GANUPI: the scan read the folders before the delete and still called the game Ready (its pack then): read again, so Home drops it and
                // Settings › Library offers Build native (the scan's end draws both again)
                dev.peanuts.ui.Library.rescan(a);
                if (after != null) after.run();
                if (notAll) a.error("Not all of " + g.name + "'s build could be deleted (" + dir + ").");
                else if (romKept != null) a.error(g.name + " and its build are deleted, but not its game file: " + romKept + " (" + rom.getPath() + ").");
                else if (tracesLeft) a.error(g.name + " is deleted, but not all of its caches and logs could be.");
                else dev.peanuts.ui.Toasts.makeText(a, g.name + (rom != null ? " and its game file deleted. Your saves are kept." : " deleted. Your game file and saves are kept."), Toast.LENGTH_LONG).show();
            });
        } finally { DELETING.remove(deleting); } }, "ganupi-delete").start();
    }

    /** GameTraces.find with this app's folders. Off the main thread */
    private static List<File> traces(MainActivity a, Game g, boolean gameGoes) {
        List<File> work = new ArrayList<>();
        String n = g.titleId.toUpperCase(Locale.ROOT) + "-work";
        File beside = new File(g.gameDir).getParentFile();
        if (beside != null) work.add(new File(beside, n));
        for (File d : dev.peanuts.PeanutsPrefs.buildGameDirs(a, g.titleId)) work.add(new File(d, n));
        return GameTraces.find(g.titleId, a.getFilesDir(), a.getNoBackupFilesDir(), a.getCacheDir(), a.getExternalFilesDir(null), work, gameGoes);
    }

    /** Every setting of the game, in every settings file of the app: the title ID stands in its name ("<key>@<ID>", "t.<ID>.<key>", "power_<ID>"…), so one added later goes too */
    private static void settings(MainActivity a, String titleId) {
        String[] l = new File(a.getDataDir(), "shared_prefs").list();
        if (l == null) return;
        for (String n : l) {
            if (!n.endsWith(".xml")) continue;
            android.content.SharedPreferences p = Prefs.open(a, n.substring(0, n.length() - 4));
            android.content.SharedPreferences.Editor e = null;
            for (String k : new ArrayList<>(p.getAll().keySet())) if (GameTraces.setting(k, titleId)) (e == null ? e = p.edit() : e).remove(k);
            if (e != null) e.commit();
        }
    }

    static long size(File f) {
        if (!Files.isDirectory(f.toPath(), LinkOption.NOFOLLOW_LINKS)) return f.length();
        long s = 0;
        File[] l = f.listFiles();
        if (l != null) for (File x : l) s += size(x);
        return s;
    }
}
