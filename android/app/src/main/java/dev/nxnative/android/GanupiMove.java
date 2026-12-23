package dev.nxnative.android;
// GANUPI: new file. The Ganupi folder moved to another folder in the app (owner 2026-12-23: "saat memindahkan folder built di aplikasi, shader dan setting dan lainnya
// pindahkan juga ke folder yang dituju"): until then another Build folder only took the new builds, and everything else stayed where it was.

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.SharedPreferences;
import android.os.Environment;
import android.os.SystemClock;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.Window;
import android.view.WindowManager;
import android.widget.ProgressBar;

import dev.peanuts.PeanutsPrefs;
import dev.peanuts.folders.FolderList;
import dev.peanuts.ui.PUi;
import dev.peanuts.ui.Sheet;

import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.function.BooleanSupplier;

/**
 * Settings › Library › Build folder › Move (and the question when another build folder is added or made the default): every game's folder in the build folder (its
 * build with the shaders, graphics.ini, mods), settings.ini, the GPU drivers and the saves go to {@code <picked>/Ganupi}, and every setting that names the old place
 * follows. The game files stay. One game at a time, each whole in the new place before the old one is deleted (MoveFiles), so a move that is stopped or cut off loses
 * nothing: the games moved play from the new place, the others from the old one, and the next start of the app asks to go on. The saves go last: copied and checked
 * (DefaultSaves), and an old one is deleted only when the new place holds the same bytes (SavesFolder.moveOut; owner 2026-12-23: the old saves go along too). The drivers' pipeline caches are in the app's own storage, by title ID: they stay valid.
 */
public final class GanupiMove {
    private GanupiMove() {}

    private static final String TAG = "GanupiMove", TO = "move_to", HOME = "move_home", BUILDS = "move_builds", SAVES = "saves";
    /** A move runs: no build starts, and nothing is written to the Ganupi folder meanwhile (BuildFolders.busy, GanupiHome.folders) */
    static volatile boolean running;
    private static boolean asked;   // the question about a move cut off, once a start

    private static final class Plan {
        File home, to;                             // the Ganupi folder now (null: none), and the new one
        final List<File> builds = new ArrayList<>();   // the build folders that are emptied
        final List<File> games = new ArrayList<>();    // the game folders in them, those that hold only a game's settings too
        int built, drivers;                        // the games with a build, and the drivers' zips
        long bytes, room;
        boolean far, saves;                        // another storage; the saves folder is in the Ganupi folder
        String why;                                // why it cannot be done
        boolean full;                              // because there is not enough room
        File built() { return new File(to, GanupiHome.BUILT); }
    }

    private static final class Result {
        int games, drivers;
        final List<String> kept = new ArrayList<>();
        String stop;     // why it ended early, null when all is done
        boolean pressed; // by Stop
    }

    /** What a move into picked would take; keep: what the picked folder is used for without a move (null: nothing, a move was asked for) */
    public static void ask(Activity a, String picked, Runnable keep) {
        File to = MoveFiles.home(new File(picked));
        new Thread(() -> {
            Plan p = plan(a, to, null, null);
            a.runOnUiThread(() -> { if (!gone(a)) question(a, p, picked, keep); });
        }, "ganupi-move-plan").start();
    }

    /** The build folder in the Ganupi folder stands for all of it (owner 2026-12-23): Settings shows that folder. Any other one is shown as it is */
    public static String shown(Context c, String build) { return whole(c, build) ? new File(build).getParent() : build; }

    /** Whether a build folder is the Ganupi folder's own */
    public static boolean whole(Context c, String build) {
        File h = GanupiHome.home(c);
        return h != null && build != null && new File(build).getAbsoluteFile().equals(new File(h, GanupiHome.BUILT).getAbsoluteFile());
    }

    private static boolean gone(Activity a) { return a.isFinishing() || a.isDestroyed(); }

    private static Plan plan(Context c, File to, File home, List<File> builds) {
        Plan p = new Plan();
        p.to = to;
        File h = home != null ? home : GanupiHome.home(c);
        if (h != null && !SaveStore.same(h, to)) p.home = h;
        List<File> from = new ArrayList<>();
        if (builds != null) from.addAll(builds);
        else {
            String def = PeanutsPrefs.buildDir(c);
            if (def != null && !def.isEmpty()) from.add(new File(def).getAbsoluteFile());
            if (h != null) { File b = new File(h, GanupiHome.BUILT).getAbsoluteFile(); if (!from.contains(b)) from.add(b); }
        }
        for (File b : from) if (!SaveStore.same(b, p.built())) p.builds.add(b);
        if (!Environment.isExternalStorageManager()) { p.why = "The app needs All files access to move its folder. Allow it in Settings › Library › Allow file access, then try again."; return p; }
        if (p.home != null && MoveFiles.nested(p.home, to)) { p.why = "The folder is inside the Ganupi folder itself, or around it. Pick another one."; return p; }
        for (File b : p.builds) for (File g : BuildFolders.gameFolders(b)) {
            if (MoveFiles.nested(g, to)) { p.why = "The folder is inside " + g.getName() + "'s build. Pick another one."; return p; }
            p.games.add(g);
            if (BuildFolders.holdsBuilds(g)) p.built++;
            p.bytes += MoveFiles.size(g);
        }
        if (p.home != null) {
            for (File f : others(c, p.home)) p.bytes += MoveFiles.size(f);
            File[] zips = new File(p.home, GanupiHome.DRIVERS).listFiles(File::isFile);
            if (zips != null) for (File z : zips) { p.drivers++; p.bytes += z.length(); }
            String s = PeanutsPrefs.saveDir(c);
            if (s != null && inside(s, p.home)) { p.saves = true; p.bytes += MoveFiles.size(new File(s)); }
        }
        if (p.games.isEmpty() && p.home == null) { p.why = "Everything is in this folder already."; return p; }
        long there = device(to), here = device(p.home != null ? p.home : p.builds.get(0));
        p.far = there != here || there < 0;
        p.room = existing(to).getUsableSpace();
        p.full = p.far && p.room < p.bytes + (256L << 20);
        if (p.full) p.why = "Not enough room there: " + SaveStore.size(p.bytes) + " is needed, and " + SaveStore.size(p.room) + " is free.";
        return p;
    }

    private static boolean inside(String path, File dir) { return path.startsWith(dir.getPath() + "/"); }

    private static File existing(File f) { while (!f.exists() && f.getParentFile() != null) f = f.getParentFile(); return f; }

    private static long device(File f) {
        try { return Os.stat(existing(f).getPath()).st_dev; } catch (ErrnoException e) { return -1; }
    }

    private static String games(int n) { return n == 1 ? "1 game" : n + " games"; }

    private static void question(Activity a, Plan p, String picked, Runnable keep) {
        if (p.why != null) {
            if (keep != null && !p.full) { keep.run(); return; }   // nothing to move: the folder as it was used before
            Sheet s = PUi.explain(a, "Not moved", p.why, picked);
            if (keep != null) s.setPositiveButton("Only new builds", (d, w) -> keep.run()).setNegativeButton("Cancel", null);
            else s.setPositiveButton("OK", null);
            s.show();
            return;
        }
        List<String> what = new ArrayList<>();
        if (p.built > 0) what.add("the builds of " + games(p.built) + " with their shaders and graphics settings");
        if (p.home != null) what.add(p.built > 0 ? "the app's settings" : "all settings");
        if (p.drivers > 0) what.add("the GPU drivers");
        if (p.saves) what.add("the saves");
        Sheet s = new Sheet(a).setTitle("Move everything there?")
                .setMessage("To: " + p.to + "\nFrom: " + (p.home != null ? p.home : p.builds.get(0)) + "\n\nThis takes " + list(what) + " (" + SaveStore.size(p.bytes) + "). Your game files stay where they are, and so do mods beside them."
                        + (p.saves ? " An old save is deleted only once its copy is the same, byte for byte." : "")
                        + (p.far ? "\n\nIt goes to another storage, so it can take a few minutes. Keep the app open. If it is cut off, nothing is lost: the app asks to go on." : ""))
                .setPositiveButton("Move everything", (d, w) -> start(a, p, picked));
        if (keep != null) s.setNeutralButton("Cancel", null).setNegativeButton("Only new builds", (d, w) -> keep.run());
        else s.setNegativeButton("Cancel", null);
        s.show();
    }

    private static String list(List<String> l) {
        if (l.size() == 1) return l.get(0);
        return String.join(", ", l.subList(0, l.size() - 1)) + " and " + l.get(l.size() - 1);
    }

    private static final class Bar {
        final AlertDialog dialog; final ProgressBar bar; final Activity a; final long all;
        volatile boolean stop;
        volatile String doing = "";
        long done, drawn;
        Bar(Activity a, long all) {
            this.a = a; this.all = Math.max(1, all);
            bar = PUi.progress(a);
            bar.setMax(1000);
            dialog = new Sheet(a).setTitle("Moving").setMessage("Starting").setView(bar).setCancelable(false).setNegativeButton("Stop", null).show();
            android.widget.Button b = dialog.getButton(AlertDialog.BUTTON_NEGATIVE);   // the window stays until the move has ended: a card can take seconds to finish what it was given
            b.setOnClickListener(v -> { stop = true; b.setEnabled(false); doing = "Stopping"; show(); });
            Window w = dialog.getWindow();
            if (w != null) w.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        }
        void add(long n) {
            done += n;
            long t = SystemClock.uptimeMillis();
            if (t - drawn < 120) return;
            drawn = t;
            show();
        }
        void show() {
            long d = Math.min(done, all);
            String s = doing + "\n" + SaveStore.size(d) + " of " + SaveStore.size(all);
            a.runOnUiThread(() -> { if (dialog.isShowing()) { Sheet.message(dialog, s); bar.setProgress((int) (1000 * d / all)); } });
        }
        void close() { try { dialog.dismiss(); } catch (RuntimeException e) { /* the activity went */ } }
    }

    private static void start(Activity a, Plan p, String picked) {
        if (running) return;
        running = true;
        Context c = a.getApplicationContext();
        Bar bar = new Bar(a, p.bytes);
        new Thread(() -> {
            Result r = new Result();
            try { files(c, p, picked, bar, r); }
            catch (MoveFiles.Stopped e) { r.pressed = true; r.stop = "You stopped the move."; }
            catch (IOException | RuntimeException e) { Log.w(TAG, "move to " + p.to, e); r.stop = "The move stopped: " + e.getMessage() + "."; }
            for (File g : BuildFolders.gameFolders(p.built())) if (BuildFolders.holdsBuilds(g)) r.games++;   // all that are there now, those of an earlier try too
            a.runOnUiThread(() -> {
                if (r.stop != null || p.home == null) { end(a, c, p, bar, r, null); return; }
                String from = PeanutsPrefs.saveDir(c);
                File old = new File(p.home, SAVES);
                bar.doing = "The saves";
                bar.show();
                if (from == null || !inside(from, p.home)) {   // the saves play from another folder: what lies here goes along by the same rules
                    if (old.isDirectory()) new Thread(() -> { saves(c, p, old, r); a.runOnUiThread(() -> end(a, c, p, bar, r, null)); }, "ganupi-move-saves").start();
                    else end(a, c, p, bar, r, null);
                    return;
                }
                DefaultSaves.follow(a, from, there(p, new File(from)).getPath(), why -> {
                    if (why != null) { end(a, c, p, bar, r, why); return; }
                    new Thread(() -> {
                        saves(c, p, new File(from), r);
                        if (!old.equals(new File(from)) && old.isDirectory()) saves(c, p, old, r);
                        a.runOnUiThread(() -> end(a, c, p, bar, r, ""));
                    }, "ganupi-move-saves").start();
                });
            });
        }, "ganupi-move").start();
    }

    /** A folder of the Ganupi folder, in the new one */
    private static File there(Plan p, File f) { return new File(p.to, f.getPath().substring(p.home.getPath().length() + 1)); }

    /** An old saves folder emptied into the new one, then the folders that held it when nothing is left in them */
    private static void saves(Context c, Plan p, File from, Result r) {
        File to = there(p, from);
        try {
            for (String id : SavesFolder.moveOut(from, to)) { String n = DefaultSaves.nameOf(c, id); r.kept.add("a save of " + (n == null || n.isEmpty() ? id : n)); }
            File[] rest = from.listFiles();
            if (rest != null) for (File f : rest) if (SavesFolder.gameOf(f.getName()) == null) {
                if (!MoveFiles.move(f, new File(to, f.getName()), new File(p.to, ".moving"), x -> {}, () -> false, () -> {})) r.kept.add(from.getName() + "/" + f.getName());
            }
        } catch (IOException | RuntimeException e) {   // the saves play from the new place already: an old one that stays harms nothing
            Log.w(TAG, "the old saves in " + from, e);
            r.kept.add("some old saves");
        }
        MoveFiles.deleteTree(new File(p.to, ".moving"));
        for (File f = from; f != null && f.getPath().startsWith(p.home.getPath()); f = f.getParentFile()) if (!f.delete()) break;   // only when empty
    }

    /** saves: null when they were not part of it, "" when they are in the new place, else why not */
    private static void end(Activity a, Context c, Plan p, Bar bar, Result r, String saves) {
        SharedPreferences st = GanupiHome.state(c);
        boolean cut = gone(a) && (r.stop != null || saves != null && !saves.isEmpty());
        if (!cut) st.edit().remove(TO).remove(HOME).remove(BUILDS).commit();   // else the next start asks to go on
        running = false;
        bar.close();
        GanupiHome.writeLater(c);
        if (gone(a)) return;
        StringBuilder s = new StringBuilder();
        if (r.stop != null) {
            s.append(r.stop).append(" Nothing is lost: ").append(r.games == 0 ? "no game was moved" : r.games == 1 ? "1 game is in the new folder" : r.games + " games are in the new folder")
                    .append(", and everything else is where it was. Move again to go on.");
        } else {
            List<String> what = new ArrayList<>();
            if (r.games > 0) what.add("the builds of " + games(r.games) + " with their shaders and settings");
            if (p.home != null) what.add("the app's settings");
            if (r.drivers > 0) what.add("the GPU drivers");
            if ("".equals(saves)) what.add("the saves");
            if (!what.isEmpty()) s.append("Now in ").append(p.to).append(": ").append(list(what)).append('.');
            if (saves != null && !saves.isEmpty()) s.append("\n\nThe saves were not moved and play from where they were. ").append(saves);
        }
        if (!r.kept.isEmpty()) s.append("\n\nLeft in the old folder: ").append(String.join(", ", r.kept)).append('.');
        new Sheet(a).setTitle(r.stop == null ? "Moved" : r.pressed ? "Move stopped" : "Not all moved").setMessage(s).setPositiveButton("OK", null).show();
        dev.peanuts.ui.LibrarySettings.foldersChanged(a);
    }

    private static void files(Context c, Plan p, String picked, Bar bar, Result r) throws IOException {
        synchronized (GanupiHome.class) {   // settings.ini is not written while its folder is on its way (GanupiHome.write)
            if (BuildFolders.active(c)) throw new IOException("a game or a build is running, stop it first");
            GanupiHome.write(c);
            SharedPreferences st = GanupiHome.state(c);
            java.util.Set<String> bs = new java.util.LinkedHashSet<>();
            for (File b : p.builds) bs.add(b.getPath());
            st.edit().putString(TO, p.to.getPath()).putString(HOME, p.home == null ? "" : p.home.getPath()).putStringSet(BUILDS, bs).commit();
            File built = p.built(), stage = new File(p.to, ".moving");
            if (!built.isDirectory() && !built.mkdirs()) throw new IOException("cannot create " + built);
            List<String> dirs = new ArrayList<>(PeanutsPrefs.buildDirs(c));
            if (!dirs.contains(built.getPath())) { dirs.add(built.getPath()); PeanutsPrefs.buildDirs(c, dirs); }   // both, until all is there: a game is found in either
            BooleanSupplier stop = () -> bar.stop;
            List<File> games = new ArrayList<>();
            for (File b : p.builds) games.addAll(BuildFolders.gameFolders(b));   // as they are now: write() may have made a game's settings folder since the question
            for (File g : games) {
                if (bar.stop) throw new MoveFiles.Stopped();
                String id = BuildFolders.idOf(g);
                bar.doing = g.getName();
                bar.show();
                File dst = new File(built, g.getName()), there = id == null ? null : BuildFolders.find(built, id);
                if (there != null) dst = there;
                if (there != null && !BuildFolders.holdsBuilds(g) && onlySettings(g)) { MoveFiles.deleteTree(g); continue; }   // the game is there already (a move that was stopped): its settings are written there anew
                if (dst.exists() && !BuildFolders.holdsBuilds(dst)) {
                    if (onlySettings(dst) && MoveFiles.same(dst, g)) MoveFiles.deleteTree(dst);   // the same settings, from a move that was stopped
                    else aside(dst);   // an earlier install's: kept under another name
                }
                File at = dst;
                boolean ok = MoveFiles.move(g, dst, stage, bar::add, stop, () -> {
                    if (BuildFolders.active(c)) throw new IOException("a game or a build started meanwhile");
                    Map<String, String> one = new LinkedHashMap<>();
                    one.put(g.getAbsolutePath(), at.getAbsolutePath());
                    Game.relocate(c, one);
                });
                if (ok) Log.i(TAG, g + " is now " + dst); else r.kept.add(g.getName());
            }
            follow(c, p);
            if (p.home != null) home(c, p, bar, stop, stage, r);
            else PeanutsPrefs.ganupiDir(c, p.to.getPath());
            List<String> now = new ArrayList<>();
            now.add(built.getPath());
            for (String d : PeanutsPrefs.buildDirs(c)) {
                File f = new File(d).getAbsoluteFile();
                boolean old = p.builds.contains(f) || f.equals(p.to.getParentFile()) || picked != null && FolderList.same(d, picked);
                if (!now.contains(d) && (!old || !BuildFolders.gameFolders(f).isEmpty())) now.add(d);
            }
            PeanutsPrefs.buildDirs(c, now);
            for (File b : p.builds) b.delete();   // only when empty, as each of these
            if (p.home != null) p.home.delete();
            MoveFiles.deleteTree(stage);
            GanupiHome.lastWritten = null;
            GanupiHome.write(c);
        }
    }

    /** Whether a game's folder holds nothing but the settings file the app writes (GanupiHome.write) and its mark */
    private static boolean onlySettings(File d) {
        String[] l = d.list();
        if (l != null) for (String n : l) if (!n.equals(BuildFolders.MARK) && !n.equals(GanupiHome.GAME_FILE)) return false;
        return l != null;
    }

    /** A folder of the game with no build in it, in the way: under another name, and no longer marked as the game's */
    private static void aside(File d) throws IOException {
        File to = new File(d.getParentFile(), d.getName() + " (before " + new java.text.SimpleDateFormat("yyyyMMdd-HHmmss", Locale.ROOT).format(new java.util.Date()) + ")");
        new File(d, BuildFolders.MARK).delete();
        String[] left = d.list();
        if (left != null && left.length == 0 ? !d.delete() : !d.renameTo(to)) throw new IOException("cannot move " + d + " aside");
    }

    /** Every setting that names a game's old folder names the new one: the jobs of its builds, the builds' logs, the game started last, the build folder a game chose */
    private static void follow(Context c, Plan p) {
        Map<String, String> moved = new LinkedHashMap<>();
        for (File g : BuildFolders.gameFolders(p.built())) for (File b : p.builds) {
            File was = new File(b, g.getName());
            if (was.exists()) continue;
            moved.put(was.getAbsolutePath(), g.getAbsolutePath());
            File[] work = g.listFiles(f -> f.isDirectory() && f.getName().endsWith("-work"));
            if (work != null) for (File w : work) for (String n : new String[] {"ondevice/job.json", "ondevice/env.txt"}) {
                try { MoveFiles.repath(new File(w, n), was.getAbsolutePath(), g.getAbsolutePath()); }
                catch (IOException e) { Log.w(TAG, w + "/" + n + ": " + e); }
            }
            String id = BuildFolders.idOf(g);
            if (id != null && b.getPath().equals(PeanutsPrefs.chosenBuildDir(c, id))) PeanutsPrefs.chosenBuildDir(c, id, p.built().getPath());
        }
        for (String name : new String[] {"launcher", "peanuts", "ondevice", "peanuts_buildlog", "peanuts_game_return"}) {
            SharedPreferences prefs = Prefs.open(c, name);
            SharedPreferences.Editor e = null;
            for (Map.Entry<String, ?> x : prefs.getAll().entrySet()) {
                if (!(x.getValue() instanceof String)) continue;
                String v = (String) x.getValue(), n = BuildFolders.moved(v, moved);
                if (!v.equals(n)) (e == null ? e = prefs.edit() : e).putString(x.getKey(), n);
            }
            if (e != null) e.commit();
        }
    }

    /** settings.ini, the drivers and all else the Ganupi folder holds, the player's own files too; the saves come last (DefaultSaves.follow) */
    private static void home(Context c, Plan p, Bar bar, BooleanSupplier stop, File stage, Result r) throws IOException {
        SharedPreferences st = GanupiHome.state(c);
        String owned = st.getString("own_home", p.home.getPath());
        boolean own = st.getBoolean("own_file", false) && (owned.equals(p.home.getPath()) || owned.equals(p.to.getPath()));   // the new folder's already: a move cut off after it was written there
        File drivers = new File(p.home, GanupiHome.DRIVERS);
        File[] zips = drivers.listFiles(File::isFile);
        bar.doing = "The GPU drivers";
        if (zips != null) for (File z : zips) {
            if (MoveFiles.move(z, new File(new File(p.to, GanupiHome.DRIVERS), z.getName()), stage, bar::add, stop, () -> {})) r.drivers++;
            else r.kept.add(z.getName());
        }
        drivers.delete();
        File ini = new File(p.home, GanupiHome.FILE), to = new File(p.to, GanupiHome.FILE);
        if (!to.isFile()) st.edit().putString("own_home", p.to.getPath()).commit();   // else that folder's own file is kept beside the new one (GanupiHome.put)
        PeanutsPrefs.ganupiDir(c, p.to.getPath());   // from here on the new folder is the Ganupi folder
        GanupiHome.lastWritten = null;
        GanupiHome.write(c);
        if (!to.isFile()) throw new IOException("the settings could not be written to " + p.to);
        if (own) ini.delete();   // written anew in the new place, from the settings themselves
        bar.doing = "The other files";
        File built = new File(p.home, GanupiHome.BUILT);
        File[] stray = built.listFiles(f -> BuildFolders.idOf(f) == null);   // no game's: the player's own files, settings kept aside
        if (stray != null) for (File f : stray) if (!MoveFiles.move(f, new File(p.built(), f.getName()), stage, bar::add, stop, () -> {})) r.kept.add(GanupiHome.BUILT + "/" + f.getName());
        File[] rest = others(c, p.home);
        for (File f : rest) if (!MoveFiles.move(f, new File(p.to, f.getName()), stage, bar::add, stop, () -> {})) r.kept.add(f.getName());
    }

    /** What is in the Ganupi folder beside the builds, the drivers, the saves and settings.ini */
    private static File[] others(Context c, File home) {
        String s = PeanutsPrefs.saveDir(c);
        File[] l = home.listFiles(f -> !(s + "/").startsWith(f.getPath() + "/") && !f.getName().equals(GanupiHome.BUILT) && !f.getName().equals(GanupiHome.DRIVERS) && !f.getName().equals(SAVES) && !f.getName().equals(GanupiHome.FILE) && !f.getName().equals(".moving"));
        return l != null ? l : new File[0];
    }

    /** The launcher is in front: whether a move runs or was cut off (then it asks to go on, once a start). Nothing else is set up in the Ganupi folder meanwhile */
    static boolean resume(Activity a) {
        if (running) return true;
        SharedPreferences st = GanupiHome.state(a);
        String to = st.getString(TO, null);
        if (to == null) return false;
        if (asked) return true;
        asked = true;
        String home = st.getString(HOME, "");
        List<File> builds = new ArrayList<>();
        for (String b : st.getStringSet(BUILDS, java.util.Collections.emptySet())) builds.add(new File(b));
        new Sheet(a).setTitle("The move was cut off")
                .setMessage("Your games were on their way to " + to + " when the app was closed. Nothing is lost: each game is whole, in the old folder or in the new one.")
                .setPositiveButton("Go on", (d, w) -> new Thread(() -> {
                    Plan p = plan(a, new File(to), home.isEmpty() ? null : new File(home), builds);
                    a.runOnUiThread(() -> {
                        if (gone(a)) return;
                        if (p.why != null) { PUi.explain(a, "Not moved", p.why, to).setPositiveButton("OK", null).show(); if (p.games.isEmpty() && p.home == null) forget(a); return; }
                        start(a, p, null);
                    });
                }, "ganupi-move-plan").start())
                .setNegativeButton("Leave it so", (d, w) -> forget(a))
                .setCancelable(false).show();
        return true;
    }

    private static void forget(Context c) { GanupiHome.state(c).edit().remove(TO).remove(HOME).remove(BUILDS).commit(); }
}
