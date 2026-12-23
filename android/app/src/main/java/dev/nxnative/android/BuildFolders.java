package dev.nxnative.android;
// GANUPI: new file. A build folder's game folders are named after the game ("Mario Tennis Aces"), not its title ID.

import android.app.ActivityManager;
import android.content.Context;
import android.util.Log;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.LinkedHashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;

/**
 * {@code <build folder>/<game's name>/}: a game's builds (pack/, mod-&lt;hash&gt;/pack, its .nup, mods/). A {@value #MARK} file in it holds its title ID, so a
 * folder is found by that and not by its name. A folder named by the title ID (before Ganupi named them) is still found, and {@link #gather} moves every
 * game's builds into the Ganupi folder's built/, each with the game's name. Every place that builds or looks for a build gets the folder from PeanutsPrefs.buildGameDir, which asks {@link #dir}.
 */
public final class BuildFolders {
    private BuildFolders() {}

    private static final String TAG = "BuildFolders";
    /** The file in a game's folder that names its title ID */
    public static final String MARK = ".title";

    /** A name every storage takes: no \ / : * ? " < > | or control characters, no dot or space at the end, at most 80 characters; "" when nothing is left */
    static String clean(String name) {
        String s = name == null ? "" : name.replaceAll("[\\\\/:*?\"<>|\\p{Cntrl}]", " ").replaceAll("\\s+", " ").trim();
        if (s.length() > 80) s = s.substring(0, 80);
        return s.replaceAll("[. ]+$", "");
    }

    /** The game's name (the game list's, else its profile's), cleaned; "" when unknown */
    private static String nameOf(String id) {
        Context c = PathUtil.app;
        if (c == null) return "";
        try {
            String n = DefaultSaves.nameOf(c, id);
            return n == null || n.equalsIgnoreCase(id) ? "" : clean(n);
        } catch (RuntimeException e) {
            return "";
        }
    }

    static String markOf(File dir) {
        try {
            String s = new String(Files.readAllBytes(new File(dir, MARK).toPath()), StandardCharsets.UTF_8).trim().toUpperCase(Locale.ROOT);
            return dev.peanuts.PeanutsPrefs.validTitleId(s) ? s : null;   // an empty or damaged mark is none: the folder is found by its name or its pack, and marked again
        }
        catch (IOException | RuntimeException e) { return null; }
    }

    /** Writes the title ID into the folder's mark; quiet when it cannot */
    static void mark(File dir, String id) {
        if (!dir.isDirectory() || !dev.peanuts.PeanutsPrefs.validTitleId(id) || id.equalsIgnoreCase(markOf(dir))) return;
        try { dev.peanuts.SafeFile.write(new File(dir, MARK), (id.toUpperCase(Locale.ROOT) + "\n").getBytes(StandardCharsets.UTF_8)); }   // whole or not at all: a half-written mark made the folder nobody's
        catch (IOException | RuntimeException e) { Log.w(TAG, "no mark in " + dir + ": " + e); }
    }

    /** Whose builds a folder without a mark holds: its pack's title ID, null when it has no pack */
    private static String packOwner(File dir) {
        try { return Pack.read(new File(dir, "pack")).titleId.toUpperCase(Locale.ROOT); } catch (IOException | RuntimeException e) { return null; }
    }

    /** The game's folder in root as it is now: the one whose mark is the title ID, else one named by the title ID, else one named after the game that is no
     *  other game's. null when none */
    static File find(File root, String id) {
        String up = id.toUpperCase(Locale.ROOT);
        File[] l = root.listFiles(File::isDirectory);
        if (l != null) for (File d : l) if (up.equals(markOf(d))) return d;
        File byId = new File(root, up);
        if (byId.isDirectory()) return byId;
        String name = nameOf(up);
        if (!name.isEmpty()) {
            File byName = new File(root, name);
            if (byName.isDirectory() && markOf(byName) == null) { String o = packOwner(byName); if (o == null || o.equals(up)) return byName; }
        }
        return null;
    }

    /** The name a new folder of the game gets in root: the game's name, with the title ID after it when another game has that name; the title ID when the
     *  name is unknown */
    private static String freshName(File root, String id) {
        String name = nameOf(id);
        if (name.isEmpty()) return id;
        return new File(root, name).exists() ? name + " (" + id + ")" : name;
    }

    private static final Map<String, File> FOUND = new java.util.concurrent.ConcurrentHashMap<>();   // root|title ID → the folder found for it last

    /** {@code <root>/<game's name>}: the game's folder there, or the one a new build makes */
    public static File dir(File root, String titleId) {
        String id = titleId.toUpperCase(Locale.ROOT), key = root.getPath() + "|" + id;
        File was = FOUND.get(key);
        if (was != null && id.equals(markOf(was))) return was;   // still there and still its own: one small file read, not the mark of every folder at every question
        File f = find(root, id);
        if (f != null) { mark(f, id); FOUND.put(key, f); return f; }   // a folder found by its name (a build made it since): marked now, so a rename keeps it
        return new File(root, freshName(root, id));
    }

    /**
     * Where a game's build keeps its job and logs (DumpCheck.workOf): {@code <build folder>/<game's name>/<title ID>-work}. beside, the folder next to the game file, when
     * there is no build folder, or while a job from before is still there ({@link #gatherWork} moves it once nothing runs)
     */
    static File workOf(File beside, String titleId) {
        Context c = PathUtil.app;
        File g = c == null ? null : dev.peanuts.PeanutsPrefs.buildGameDir(c, titleId);
        if (g == null) return beside;
        File in = new File(g, beside.getName());
        return beside.isDirectory() && !in.isDirectory() ? beside : in;
    }

    // ---- the folders made before ----

    /** What a build leaves in a work folder: job.json with its logs, the NROs it collected. With anything else in it (a pack from a computer) a folder stays where it is */
    private static final Set<String> WORK_FILES = Set.of("ondevice", "android-nro", "android-nro.key", "nro_collect.log");

    static boolean onlyWork(File d) {
        String[] l = d.list();
        if (l == null) return false;
        for (String n : l) if (!WORK_FILES.contains(n)) return false;
        return true;
    }

    /** Each &lt;title ID&gt;-work beside the game files into its game's folder in built, on the same storage (a rename), its job's own path with it. Returns how many */
    private static int gatherWork(Context c, File into, Set<File> roots) {
        int n = 0;
        for (File root : roots) {
            if (root.equals(into)) continue;
            File[] l = root.listFiles(f -> f.isDirectory() && f.getName().matches("(?i)[0-9A-F]{16}-work"));
            if (l != null) for (File d : l) {
                File g = find(into, d.getName().substring(0, 16)), to = g == null ? null : new File(g, d.getName());
                if (to == null || to.exists() || !onlyWork(d) || !d.renameTo(to)) continue;
                n++;
                Log.i(TAG, "moved " + d + " to " + to);
                String was = d.getPath(), now = to.getPath();
                File job = new File(to, "ondevice/job.json");
                try {
                    if (job.isFile()) {
                        String s = new String(Files.readAllBytes(job.toPath()), StandardCharsets.UTF_8);
                        dev.peanuts.SafeFile.write(job, s.replace(was.replace("/", "\\/"), now.replace("/", "\\/")).replace(was, now).getBytes(StandardCharsets.UTF_8));
                    }
                } catch (IOException | RuntimeException e) { Log.w(TAG, job + ": " + e); }
                android.content.SharedPreferences p = Prefs.open(c, "ondevice");   // the job Home's card follows, and the one whose game is in the list already
                for (String k : new String[] {"job", "added"}) { String v = p.getString(k, null); if (v != null && v.startsWith(was + "/")) p.edit().putString(k, now + v.substring(was.length())).commit(); }
            }
        }
        return n;
    }


    static boolean busy(Context c) { return GanupiMove.running || active(c); }

    /** The game a folder of a build folder is for: its mark's, its name's (a title ID), else its pack's; null: no game's */
    static String idOf(File d) {
        String id = markOf(d);
        if (id == null && dev.peanuts.PeanutsPrefs.validTitleId(d.getName())) id = d.getName().toUpperCase(Locale.ROOT);
        return id != null ? id : packOwner(d);
    }

    /** The games' folders in a build folder, by name */
    static List<File> gameFolders(File root) {
        List<File> out = new java.util.ArrayList<>();
        File[] l = root.listFiles(File::isDirectory);
        if (l != null) for (File d : l) if (!d.getName().startsWith(".") && idOf(d) != null) out.add(d);
        java.util.Collections.sort(out);
        return out;
    }

    /** Whether a game or a build runs */
    static boolean active(Context c) {
        ActivityManager am = c.getSystemService(ActivityManager.class);
        if (am == null) return true;
        List<ActivityManager.RunningAppProcessInfo> ps = am.getRunningAppProcesses();
        if (ps != null) for (ActivityManager.RunningAppProcessInfo p : ps) if (p.processName.equals(c.getPackageName() + ":game")) return true;
        @SuppressWarnings("deprecation") List<ActivityManager.RunningServiceInfo> ss = am.getRunningServices(200);   // the app's own services only
        if (ss != null) for (ActivityManager.RunningServiceInfo s : ss)
            if (s.started && s.service.getPackageName().equals(c.getPackageName()) && (s.service.getClassName().contains("Build") || s.service.getClassName().endsWith(".PackService"))) return true;
        return false;
    }

    /** Whether a folder holds a game's builds: a pack, or a build with mods (mod-&lt;hash&gt;/pack) */
    static boolean holdsBuilds(File d) {
        if (new File(d, "pack/pack.tsv").isFile()) return true;
        File[] mods = d.listFiles(f -> f.isDirectory() && f.getName().startsWith("mod-"));
        if (mods != null) for (File m : mods) if (new File(m, "pack/pack.tsv").isFile()) return true;
        return false;
    }

    /**
     * Once at each launcher start, while no game and no build runs (off the UI thread): every game's builds go into built, each game in
     * {@code built/<game's name>/} with its mark. Looked for in the build folders set in Settings, the game folders, the folder every listed game's pack is in
     * (&lt;folder&gt;/&lt;title ID&gt;/pack) and the extra ones given (an earlier default build folder): each subfolder named by a title ID or marked with one
     * that holds a pack. A move is a rename on the same storage, never a copy; a game whose folder in built is there already keeps both, and the one outside
     * stays where it is. Folders in built named by a title ID get the game's name. The game list's pack folders follow. Returns how many folders moved
     */
    public static int gather(Context c, File built, File... extra) {
        if (busy(c) || (!built.isDirectory() && !built.mkdirs())) return 0;
        List<Game> games = Game.load(c);
        Set<File> roots = new LinkedHashSet<>();
        for (String r : dev.peanuts.PeanutsPrefs.buildDirs(c)) roots.add(new File(r).getAbsoluteFile());
        for (String r : dev.peanuts.PeanutsPrefs.gameDirs(c)) roots.add(new File(r).getAbsoluteFile());
        for (Game g : games) {
            File gd = g.packDir == null ? null : new File(g.packDir).getAbsoluteFile().getParentFile();
            if (gd != null && gd.getParentFile() != null) roots.add(gd.getParentFile());
        }
        for (File e : extra) if (e != null) roots.add(e.getAbsoluteFile());
        File into = built.getAbsoluteFile();
        int count = 0;
        Map<String, String> moved = new LinkedHashMap<>();   // old path → new path
        for (File root : roots) {
            File[] l = root.listFiles(File::isDirectory);
            if (l == null) continue;
            for (File d : l) {
                String id = markOf(d);
                if (id == null && d.getName().matches("[0-9A-Fa-f]{16}")) id = d.getName().toUpperCase(Locale.ROOT);
                if (id == null || !id.matches("[0-9A-F]{16}")) continue;
                if (root.equals(into)) {   // in built already: its name, then its mark
                    String name = freshName(into, id);
                    File to = new File(into, name);
                    if (d.getName().equalsIgnoreCase(id) && !name.equals(id) && !to.exists() && d.renameTo(to)) { moved.put(d.getAbsolutePath(), to.getAbsolutePath()); mark(to, id); count++; }
                    else mark(d, id);
                    continue;
                }
                if (!holdsBuilds(d)) continue;
                if (find(into, id) != null) { Log.w(TAG, "kept where it is, built has " + id + " already: " + d); continue; }
                File to = new File(into, freshName(into, id));
                if (!d.renameTo(to)) { Log.w(TAG, "not moved (another storage?): " + d + " to " + to); continue; }
                mark(to, id);
                moved.put(d.getAbsolutePath(), to.getAbsolutePath());
                count++;
                Log.i(TAG, "moved " + d + " to " + to);
            }
        }
        if (!moved.isEmpty()) Game.relocate(c, moved);
        gatherWork(c, into, roots);
        return count;
    }

    /** A path under one of the moved folders, at its new place; the path itself otherwise */
    static String moved(String path, Map<String, String> moved) {
        if (path == null) return null;
        for (Map.Entry<String, String> m : moved.entrySet()) {
            if (path.equals(m.getKey())) return m.getValue();
            if (path.startsWith(m.getKey() + File.separator)) return m.getValue() + path.substring(m.getKey().length());
        }
        return path;
    }
}
