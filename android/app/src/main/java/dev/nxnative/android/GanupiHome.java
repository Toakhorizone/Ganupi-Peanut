package dev.nxnative.android;
// GANUPI: new file. The Ganupi folder in the first game folder: what Android removes with the app (its settings, the games' saves and builds) kept where an
// uninstall does not reach, and read back on the first start of a new install, so the games are ready to play on their own saves without a build.

import android.app.Activity;
import android.app.ActivityManager;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Environment;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;
import android.util.Log;
import android.util.Xml;
import android.widget.Toast;

import dev.peanuts.ui.Toasts;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;
import org.xmlpull.v1.XmlPullParser;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.Iterator;
import java.util.List;
import java.util.Set;

/**
 * {@code <first game folder>/Ganupi/}:
 * <ul>
 * <li>{@code built/<game's name>/graphics.ini} (GANUPI: beside the game's builds; Ganupi 1.3 had games/&lt;name&gt; [&lt;title ID&gt;]/): each game's own settings (graphics, frame rate, driver, controls: every "key@title ID"), without the
 *     title ID on each key; left out of settings.ini and loaded with it.</li>
 * <li>{@code settings.ini}: every other setting of the app (shared_prefs, read from disk so the game process's writes are in it too), written when the launcher
 *     goes to the background. Never keys or firmware: those are files the player imports, never settings, and they never go here.</li>
 * <li>{@code Driver/}: a copy of each GPU driver zip downloaded in the app (a driver is loaded only from the app's own files, which an uninstall removes);
 *     after Load settings, every zip there is installed again, so the games' driver choices find their driver.</li>
 * <li>{@code saves/}: Settings › Library › Saves folder, set here once when none is set (DefaultSaves copies every save across, nothing deleted).</li>
 * <li>{@code built/}: Settings › Library › Build folder, set here once when none is set (Ganupi 1.2's builds/ becomes it), with every game's builds in
 *     built/&lt;game's name&gt;/ (BuildFolders.gather); a game's pack in the app's storage moves into it while no game
 *     runs (copied, checked file by file, then the app's copy removed), so a new install finds it ready.</li>
 * </ul>
 * Settings › Library › Build folder › Move takes all of it to {@code <another folder>/Ganupi} (GanupiMove), which is the Ganupi folder from then on (PeanutsPrefs.ganupiDir).
 * <p>
 * A new install (no game folder yet) looks for the newest {@code Ganupi/settings.ini} on every storage volume (its root and two folders down) once it has
 * All files access and asks: Load settings (every setting put back, then the app starts again) or Start fresh. An install with a game folder that finds
 * one there never written by it asks the same.
 */
public final class GanupiHome {
    private GanupiHome() {}

    private static final String TAG = "GanupiHome";
    public static final String DIR = "Ganupi", FILE = "settings.ini", GAMES = "games", GAME_FILE = "graphics.ini", DRIVERS = "Driver", BUILT = "built";
    /** A game's own setting: "<key>@<title ID>" (Prefs.gameKey) */
    private static final java.util.regex.Pattern GAME_KEY = java.util.regex.Pattern.compile("(.+)@([0-9A-Fa-f]{16})"),
            GAME_FOLDER = java.util.regex.Pattern.compile(".*\\[([0-9A-Fa-f]{16})\\]");
    private static final int FORMAT = 1;
    /** Its own state, never written to settings.ini: whether this install looked for one, the folders set up, where it came from */
    private static final String STATE = "ganupi_home";
    /** Settings files that are a run's or a job's state, not the player's: left out of settings.ini */
    private static final Set<String> SKIP = new HashSet<>(Arrays.asList(STATE, "ondevice", "packcheck", "peanuts_buildlog", "peanuts_game_return", "peanuts_update"));

    static SharedPreferences state(Context c) { return c.getSharedPreferences(STATE, Context.MODE_PRIVATE); }

    /** {@code <first game folder>/Ganupi}, or the folder it was moved to (GanupiMove); null when no game folder is set */
    public static File home(Context c) {
        String to = dev.peanuts.PeanutsPrefs.ganupiDir(c);
        if (to != null && !to.isEmpty()) return new File(to);
        String g = dev.peanuts.PeanutsPrefs.gameDir(c);
        return g == null || g.isEmpty() ? null : new File(g, DIR);
    }

    // ---- settings.ini ----

    private static File prefsDir(Context c) { return new File(c.getApplicationInfo().dataDir, "shared_prefs"); }

    /** Every settings file as {file: {key: [type, value]}}, read from disk */
    static JSONObject collect(Context c) {
        JSONObject all = new JSONObject();
        File[] files = prefsDir(c).listFiles((d, n) -> n.endsWith(".xml"));
        if (files == null) return all;
        Arrays.sort(files);
        for (File f : files) {
            String name = f.getName().substring(0, f.getName().length() - 4);
            if (SKIP.contains(name)) continue;
            try (InputStream in = new FileInputStream(f)) {
                JSONObject one = parse(in);
                if (one.length() > 0) all.put(name, one);
            } catch (IOException | JSONException | org.xmlpull.v1.XmlPullParserException e) {
                Log.w(TAG, "settings file " + name + " not read: " + e);
            }
        }
        return all;
    }

    /** One shared_prefs XML file: <map> of <string>, <boolean>, <int>, <long>, <float>, <set> of <string> */
    private static JSONObject parse(InputStream in) throws IOException, JSONException, org.xmlpull.v1.XmlPullParserException {
        JSONObject out = new JSONObject();
        XmlPullParser p = Xml.newPullParser();
        p.setInput(in, "UTF-8");
        String setName = null; JSONArray set = null;
        for (int ev = p.getEventType(); ev != XmlPullParser.END_DOCUMENT; ev = p.next()) {
            if (ev == XmlPullParser.START_TAG) {
                String tag = p.getName(), name = p.getAttributeValue(null, "name"), value = p.getAttributeValue(null, "value");
                switch (tag) {
                    case "set": setName = name; set = new JSONArray(); break;
                    case "string":
                        String text = p.nextText();
                        if (set != null && name == null) set.put(text);
                        else if (name != null) out.put(name, new JSONArray().put("s").put(text));
                        break;
                    case "boolean": if (name != null) out.put(name, new JSONArray().put("b").put(Boolean.parseBoolean(value))); break;
                    case "int": if (name != null) out.put(name, new JSONArray().put("i").put(Integer.parseInt(value))); break;
                    case "long": if (name != null) out.put(name, new JSONArray().put("l").put(value)); break;   // as text: JSON numbers lose a long's last digits
                    case "float": if (name != null) out.put(name, new JSONArray().put("f").put(value)); break;
                    default: break;
                }
            } else if (ev == XmlPullParser.END_TAG && "set".equals(p.getName()) && set != null) {
                if (setName != null) out.put(setName, new JSONArray().put("set").put(set));
                setName = null; set = null;
            }
        }
        return out;
    }

    static String lastWritten;

    private static String esc(String v) { return v.replace("\\", "\\\\").replace("\n", "\\n").replace("\r", "\\r"); }
    private static String escKey(String k) { return esc(k).replace("=", "\\="); }
    private static String unesc(String v) {
        StringBuilder b = new StringBuilder(v.length());
        for (int i = 0; i < v.length(); i++) {
            char ch = v.charAt(i);
            if (ch == '\\' && i + 1 < v.length()) { char n = v.charAt(++i); b.append(n == 'n' ? '\n' : n == 'r' ? '\r' : n); }
            else b.append(ch);
        }
        return b.toString();
    }

    private static void sections(StringBuilder b, JSONObject prefs) throws JSONException {
        List<String> files = new ArrayList<>();
        for (Iterator<String> it = prefs.keys(); it.hasNext(); ) files.add(it.next());
        java.util.Collections.sort(files);
        for (String file : files) {
            JSONObject one = prefs.getJSONObject(file);
            if (one.length() == 0) continue;
            List<String> keys = new ArrayList<>();
            for (Iterator<String> it = one.keys(); it.hasNext(); ) keys.add(it.next());
            java.util.Collections.sort(keys);
            b.append("\n[").append(file).append("]\n");
            for (String k : keys) {
                JSONArray tv = one.getJSONArray(k);
                String t = tv.getString(0), v = t.equals("set") ? tv.getJSONArray(1).toString() : String.valueOf(tv.get(1));
                b.append(escKey(k)).append(" = ").append(t).append(':').append(esc(v)).append('\n');
            }
        }
    }

    /** settings.ini: comments, format and written at the top, then a [section] for each settings file with a line "key = type:value" for each setting */
    static String toIni(Context c, JSONObject prefs, long when) throws JSONException {
        String version = "";
        try { version = c.getPackageManager().getPackageInfo(c.getPackageName(), 0).versionName; } catch (android.content.pm.PackageManager.NameNotFoundException e) { /* none */ }
        StringBuilder b = new StringBuilder();
        b.append("; Ganupi Native settings\n")
                .append("; Written by ").append(c.getPackageName()).append(' ').append(version).append(" on ")
                .append(new java.text.SimpleDateFormat("yyyy-MM-dd HH:mm", java.util.Locale.ROOT).format(new java.util.Date(when))).append('\n')
                .append("; A new install of Ganupi finds this file and asks: Load settings, or Start fresh. Keys and firmware are never kept here.\n")
                .append("; Each game's own settings are in built/<game's name>/graphics.ini, beside its builds, loaded with this file.\n")
                .append("; Each line is  key = type:value  (s text, b true or false, i number, l long number, f decimal, set a list). \\n is a new line.\n\n")
                .append("format = ").append(FORMAT).append('\n')
                .append("written = ").append(when).append('\n');
        sections(b, prefs);
        return b.toString();
    }

    /** A game's graphics.ini: its own settings ({file: {key without "@title ID": [type, value]}}). No time in it, so the same settings make the same file */
    static String toGameIni(String id, String name, JSONObject own) throws JSONException {
        StringBuilder b = new StringBuilder();
        b.append("; Ganupi Native: ").append(name == null ? id : name).append(", its own settings (graphics, frame rate, driver, controls)\n")
                .append("; Loaded with ../../settings.ini when a new install chooses Load settings. A setting not here is the app's default.\n")
                .append("; Each line is  key = type:value  (s text, b true or false, i number, l long number, f decimal, set a list). \\n is a new line.\n\n")
                .append("format = ").append(FORMAT).append('\n')
                .append("title = ").append(id).append('\n');
        sections(b, own);
        return b.toString();
    }

    /** Takes every game's own settings ("key@title ID") out of prefs: {title ID: {file: {key: [type, value]}}}, the keys without their title ID */
    private static java.util.TreeMap<String, JSONObject> splitGames(JSONObject prefs) throws JSONException {
        java.util.TreeMap<String, JSONObject> out = new java.util.TreeMap<>();
        for (Iterator<String> fi = prefs.keys(); fi.hasNext(); ) {
            String file = fi.next();
            JSONObject one = prefs.getJSONObject(file);
            List<String> keys = new ArrayList<>();
            for (Iterator<String> it = one.keys(); it.hasNext(); ) keys.add(it.next());
            for (String k : keys) {
                java.util.regex.Matcher m = GAME_KEY.matcher(k);
                if (!m.matches()) continue;
                String id = m.group(2).toUpperCase(java.util.Locale.ROOT);
                JSONObject g = out.get(id);
                if (g == null) out.put(id, g = new JSONObject());
                JSONObject gf = g.optJSONObject(file);
                if (gf == null) g.put(file, gf = new JSONObject());
                gf.put(m.group(1), one.get(k));
                one.remove(k);
            }
        }
        return out;
    }

    /** Each game's name, from the game list (games › list) */
    private static java.util.Map<String, String> gameNames(JSONObject prefs) {
        java.util.Map<String, String> out = new java.util.HashMap<>();
        try {
            JSONArray l = new JSONArray(prefs.getJSONObject("games").getJSONArray("list").getString(1));
            for (int i = 0; i < l.length(); i++) {
                JSONObject g = l.optJSONObject(i);
                if (g != null && g.has("title_id")) out.put(g.getString("title_id").toUpperCase(java.util.Locale.ROOT), g.optString("name", null));
            }
        } catch (JSONException | RuntimeException e) { /* no list: folders by title ID */ }
        return out;
    }

    /** GANUPI: built/<game's name>: the game's folder beside its builds (BuildFolders.dir: found by its mark, else named after the game), so the Ganupi
     *  folder has one folder per game. Ganupi 1.3's games/<name> [<title ID>] is moved into it (moveOld) */
    private static File gameFolder(File home, String id) { return BuildFolders.dir(new File(home, BUILT), id); }

    /** GANUPI: games/<name> [<title ID>] (Ganupi 1.3): its files moved into the game's folder in built/, then the old folder and an empty games/ removed */
    private static void moveOld(File home, String id, File to) {
        File old = oldGameFolder(home, id);
        if (old == null) return;
        File[] files = old.listFiles(File::isFile);
        if (files != null) for (File x : files) {
            File dest = new File(to, x.getName());
            if (x.getName().equals(GAME_FILE) && dest.isFile()) { x.delete(); continue; }   // the new graphics.ini is written already
            if (!x.renameTo(dest)) {
                try { Files.copy(x.toPath(), dest.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING); x.delete(); }
                catch (IOException e) { Log.w(TAG, x + " not moved: " + e); }
            }
        }
        old.delete();   // only when empty
        File games = new File(home, GAMES);
        String[] left = games.list();
        if (left != null && left.length == 0) games.delete();
    }

    /** games/<name> [<title ID>]: the folder there for the title ID, whatever its name; null when there is none */
    private static File oldGameFolder(File home, String id) {
        File games = new File(home, GAMES);
        File[] have = games.listFiles(File::isDirectory);
        if (have != null) for (File d : have) {
            java.util.regex.Matcher m = GAME_FOLDER.matcher(d.getName());
            if (m.matches() && m.group(1).equalsIgnoreCase(id)) return d;
        }
        return null;
    }

    /** Writes text to dir/name through a .tmp file; nothing when the file holds it already. A file this install did not write (own false: one it chose
     *  not to load) is kept first as <name>-before-<stamp>.ini */
    private static void put(File dir, String name, String text, boolean own, String stamp) throws IOException {
        File to = new File(dir, name);
        byte[] bytes = text.getBytes(StandardCharsets.UTF_8);
        if (to.isFile() && Arrays.equals(Files.readAllBytes(to.toPath()), bytes)) return;
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("cannot create " + dir);
        if (to.isFile() && !own)
            Files.copy(to.toPath(), new File(dir, name.replace(".ini", "") + "-before-" + stamp + ".ini").toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING);
        File tmp = new File(dir, name + ".tmp");
        try (FileOutputStream out = new FileOutputStream(tmp)) {
            out.write(bytes);
            out.getFD().sync();
        }
        if (!tmp.renameTo(to)) { Files.copy(tmp.toPath(), to.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING); tmp.delete(); }
    }

    /** settings.ini back into {file: {key: [type, value]}}; written[0] gets its time. A file of another format, or none at all, is refused */
    static JSONObject fromIni(String text, long[] written) throws JSONException {
        JSONObject all = new JSONObject(), cur = null;
        int format = 0;
        for (String raw : text.split("\n")) {
            String line = raw.endsWith("\r") ? raw.substring(0, raw.length() - 1) : raw;
            String trim = line.trim();
            if (trim.isEmpty() || trim.startsWith(";") || trim.startsWith("#")) continue;
            if (trim.startsWith("[") && trim.endsWith("]")) { cur = new JSONObject(); all.put(trim.substring(1, trim.length() - 1).trim(), cur); continue; }
            int eq = line.indexOf(" = ");
            if (eq < 0) continue;
            String k = unesc(line.substring(0, eq).trim()), v = line.substring(eq + 3);
            if (cur == null) {
                try {
                    if (k.equals("format")) format = Integer.parseInt(v.trim());
                    else if (k.equals("written") && written != null) written[0] = Long.parseLong(v.trim());
                } catch (NumberFormatException e) { /* a line someone changed: left out */ }
                continue;
            }
            int colon = v.indexOf(':');
            if (colon < 0) continue;
            String t = v.substring(0, colon).trim(), val = unesc(v.substring(colon + 1));
            try {
                switch (t) {
                    case "s": cur.put(k, new JSONArray().put("s").put(val)); break;
                    case "b": cur.put(k, new JSONArray().put("b").put(Boolean.parseBoolean(val.trim()))); break;
                    case "i": cur.put(k, new JSONArray().put("i").put(Integer.parseInt(val.trim()))); break;
                    case "l": cur.put(k, new JSONArray().put("l").put(String.valueOf(Long.parseLong(val.trim())))); break;
                    case "f": cur.put(k, new JSONArray().put("f").put(String.valueOf(Float.parseFloat(val.trim())))); break;
                    case "set": cur.put(k, new JSONArray().put("set").put(new JSONArray(val))); break;
                    default: break;
                }
            } catch (NumberFormatException | JSONException e) { /* a line someone changed: left out */ }
        }
        if (format != FORMAT || all.length() == 0) throw new JSONException("not a settings file of this app");
        return all;
    }

    /** Writes settings.ini and each game's graphics.ini now (the caller's thread: not the UI's). Nothing without All files access or a game folder, nor
     *  before this install chose to load the files there or not; the same settings are not written twice */
    static synchronized void write(Context c) {
        File home = home(c);
        if (home == null || !Environment.isExternalStorageManager()) return;
        SharedPreferences st = state(c);
        if (!st.getBoolean("checked", false)) return;   // the question about the files there comes first: never over them before it
        try {
            JSONObject prefs = collect(c);
            if (!prefs.has("peanuts")) return;   // nothing set up yet: never over a good file with an empty one
            String body = prefs.toString();
            if (body.equals(lastWritten)) return;
            long now = System.currentTimeMillis();
            String stamp = new java.text.SimpleDateFormat("yyyyMMdd-HHmmss", java.util.Locale.ROOT).format(new java.util.Date(now));
            // the files are this install's own only in the folder it wrote them to: with another game folder (one from another device, say) the ones there are kept beside the new ones
            boolean own = st.getBoolean("own_file", false) && home.getPath().equals(st.getString("own_home", home.getPath()));
            java.util.Map<String, String> names = gameNames(prefs);
            java.util.TreeMap<String, JSONObject> games = splitGames(prefs);
            for (java.util.Map.Entry<String, JSONObject> g : games.entrySet()) {
                String name = names.get(g.getKey());
                File dir = gameFolder(home, g.getKey());
                put(dir, GAME_FILE, toGameIni(g.getKey(), name, g.getValue()), own, stamp);
                BuildFolders.mark(dir, g.getKey());   // GANUPI: a folder made for graphics.ini alone is the game's too, whatever its name becomes
                moveOld(home, g.getKey(), dir);
            }
            put(home, FILE, toIni(c, prefs, now), own, stamp);
            st.edit().putBoolean("own_file", true).putString("own_home", home.getPath()).apply();
            lastWritten = body;
        } catch (IOException | JSONException | RuntimeException e) {
            Log.w(TAG, "settings.ini not written: " + e);
        }
    }

    /** In the launcher's process: every page of the app (Home, the Drivers page, Settings' own pages) writes settings.ini and graphics.ini as it goes to
     *  the background, so a choice made on any of them is in the files. Not in the game's process, whose changes the launcher writes when it comes back */
    public static void install(android.app.Application app) {
        if (!app.getPackageName().equals(android.app.Application.getProcessName())) return;
        appContext = app;
        Prefs.of(app).registerOnSharedPreferenceChangeListener(CHANGED);   // GANUPI: a setting changed is in the files at once
        app.registerActivityLifecycleCallbacks(new android.app.Application.ActivityLifecycleCallbacks() {
            @Override public void onActivityPaused(Activity a) { writeLater(a); }
            @Override public void onActivityCreated(Activity a, android.os.Bundle b) {}
            @Override public void onActivityStarted(Activity a) {}
            @Override public void onActivityResumed(Activity a) {}
            @Override public void onActivityStopped(Activity a) {}
            @Override public void onActivitySaveInstanceState(Activity a, android.os.Bundle b) {}
            @Override public void onActivityDestroyed(Activity a) {}
        });
    }

    // GANUPI: every change of the launcher's settings: a Global game's graphics choice makes it This game (GfxProfile.owned), then settings.ini and each game's
    // graphics.ini are written 0.5 s after the last change (one write for a sheet that sets several keys). Held here: the preferences keep listeners weakly
    private static final android.os.Handler MAIN = new android.os.Handler(android.os.Looper.getMainLooper());
    private static Context appContext;
    private static final Runnable WRITE = () -> { if (appContext != null) writeLater(appContext); };
    private static final SharedPreferences.OnSharedPreferenceChangeListener CHANGED = (p, key) -> {
        Context c = appContext;
        if (c == null) return;
        String id = GfxProfile.gameOf(key);
        if (id != null && p.contains(key)) GfxProfile.owned(c, id);   // GANUPI: a choice on a Global game's page makes it This game (Settings stays as it is)
        MAIN.removeCallbacks(WRITE);
        MAIN.postDelayed(WRITE, 500);
    };

    /** write() off the UI thread */
    public static void writeLater(Context c) {
        Context app = c.getApplicationContext();
        new Thread(() -> write(app), "ganupi-home-write").start();
    }

    /** Puts every setting of settings.ini back (each file as it was there), commit()ed so the next process reads them */
    static void apply(Context c, JSONObject prefs) throws JSONException {
        for (Iterator<String> fi = prefs.keys(); fi.hasNext(); ) {
            String file = fi.next();
            if (SKIP.contains(file)) continue;
            JSONObject one = prefs.getJSONObject(file);
            SharedPreferences.Editor e = c.getSharedPreferences(file, Context.MODE_PRIVATE).edit().clear();
            for (Iterator<String> ki = one.keys(); ki.hasNext(); ) {
                String k = ki.next();
                JSONArray tv = one.getJSONArray(k);
                switch (tv.getString(0)) {
                    case "s": e.putString(k, tv.getString(1)); break;
                    case "b": e.putBoolean(k, tv.getBoolean(1)); break;
                    case "i": e.putInt(k, tv.getInt(1)); break;
                    case "l": e.putLong(k, Long.parseLong(tv.getString(1))); break;
                    case "f": e.putFloat(k, Float.parseFloat(tv.getString(1))); break;
                    case "set": {
                        JSONArray a = tv.getJSONArray(1); Set<String> s = new HashSet<>();
                        for (int i = 0; i < a.length(); i++) s.add(a.getString(i));
                        e.putStringSet(k, s);
                        break;
                    }
                    default: break;
                }
            }
            e.commit();
        }
    }

    // ---- finding one on a new install ----

    /** Every storage volume's root (the phone's and each SD card's) */
    private static List<File> volumes(Context c) {
        List<File> out = new ArrayList<>();
        StorageManager sm = c.getSystemService(StorageManager.class);
        if (sm != null) for (StorageVolume v : sm.getStorageVolumes()) { File d = v.getDirectory(); if (d != null && d.isDirectory()) out.add(d); }
        if (out.isEmpty()) out.add(Environment.getExternalStorageDirectory());
        return out;
    }

    /** The newest Ganupi/settings.ini at a volume's root or up to two folders down (Android/ left out), null when none */
    static File find(Context c) {
        File best = null;
        for (File v : volumes(c)) {
            List<File> dirs = new ArrayList<>();
            dirs.add(v);
            File[] one = v.listFiles(File::isDirectory);
            if (one != null) for (File d : one) {
                if (d.getName().equals("Android") || d.getName().startsWith(".")) continue;
                dirs.add(d);
                File[] two = d.listFiles(File::isDirectory);
                if (two != null) for (File e : two) if (!e.getName().startsWith(".")) dirs.add(e);
            }
            for (File d : dirs) {
                File f = new File(new File(d, DIR), FILE);
                if (f.isFile() && (best == null || f.lastModified() > best.lastModified())) best = f;
            }
        }
        return best;
    }

    /** settings.ini, with each game folder's graphics.ini beside it put back into it as "key@title ID" */
    private static JSONObject read(File f, long[] written) throws IOException, JSONException {
        JSONObject prefs = fromIni(new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8), written);
        List<File> dirs = new ArrayList<>();   // GANUPI: built/<game's name> (its mark names the game), and Ganupi 1.3's games/<name> [<title ID>]
        for (String sub : new String[] {BUILT, GAMES}) { File[] l = new File(f.getParentFile(), sub).listFiles(File::isDirectory); if (l != null) dirs.addAll(Arrays.asList(l)); }
        for (File d : dirs) {
            java.util.regex.Matcher m = GAME_FOLDER.matcher(d.getName());
            File g = new File(d, GAME_FILE);
            String id = BuildFolders.markOf(d);
            if (id == null && m.matches()) id = m.group(1).toUpperCase(java.util.Locale.ROOT);
            if (id == null || !id.matches("[0-9A-F]{16}") || !g.isFile()) continue;
            try {
                JSONObject own = fromIni(new String(Files.readAllBytes(g.toPath()), StandardCharsets.UTF_8), null);
                for (Iterator<String> fi = own.keys(); fi.hasNext(); ) {
                    String file = fi.next();
                    JSONObject from = own.getJSONObject(file), to = prefs.optJSONObject(file);
                    if (to == null) prefs.put(file, to = new JSONObject());
                    for (Iterator<String> ki = from.keys(); ki.hasNext(); ) { String k = ki.next(); to.put(k + "@" + id, from.get(k)); }
                }
            } catch (IOException | JSONException e) {
                Log.w(TAG, g + " not read: " + e);
            }
        }
        return prefs;
    }

    private static boolean looking;

    /**
     * The launcher's onResume: on a new install (no game folder), once it has All files access, looks for a settings.ini and asks: Load settings (every setting
     * put back, then the app starts again) or Start fresh. An install with a game folder that never looked asks the same about the one in its Ganupi folder,
     * if there is one. Then sets up the saves and builds (folders)
     */
    public static void resume(Activity a) {
        SharedPreferences st = state(a);
        String from = st.getString("restored_from", null);
        if (from != null) {
            st.edit().remove("restored_from").apply();
            if (Environment.isExternalStorageManager()) reinstallDrivers(a, new File(from));
            if (dev.peanuts.PeanutsPrefs.keysFile(a).isFile()) Toasts.makeText(a, "Settings loaded from " + from, Toast.LENGTH_LONG).show();
            else new dev.peanuts.ui.Sheet(a).setTitle("Settings loaded")
                    .setMessage("Your settings, games and builds were loaded from " + from + ".\n\nAdd your prod.keys and the firmware again in Settings › Console: "
                            + "they are never kept in the Ganupi folder.")
                    .setPositiveButton("OK", null).show();
        }
        if (!Environment.isExternalStorageManager() || looking) return;
        boolean fresh = dev.peanuts.PeanutsPrefs.gameDir(a) == null;
        if (st.getBoolean("checked", false)) { if (!fresh && !GanupiMove.resume(a)) { folders(a); writeLater(a); } return; }   // back from a game: its panel's changes into graphics.ini
        looking = true;
        new Thread(() -> {
            File f = null; JSONObject prefs = null; long[] when = {0};
            try {
                f = fresh ? find(a) : new File(home(a), FILE);
                if (f != null && f.isFile()) prefs = read(f, when);
            } catch (IOException | JSONException | RuntimeException e) {
                Log.w(TAG, "settings.ini not read: " + e);
            }
            File file = f; JSONObject got = prefs;
            a.runOnUiThread(() -> {
                looking = false;
                if (a.isFinishing() || a.isDestroyed()) return;
                if (got == null) {
                    if (!fresh) { st.edit().putBoolean("checked", true).apply(); folders(a); }   // a new install with nothing found keeps looking (a card put in later)
                    return;
                }
                String saved = when[0] > 0 ? " (saved " + java.text.DateFormat.getDateTimeInstance(java.text.DateFormat.MEDIUM, java.text.DateFormat.SHORT).format(new java.util.Date(when[0])) + ")" : "";
                android.app.AlertDialog found = new dev.peanuts.ui.Sheet(a).setTitle("Ganupi settings found")
                        .setMessage("Settings from an earlier install were found in " + file.getParent() + saved + ".\n\n"
                                + "Load settings: your games, their saves and builds, the folders, every setting and each game's graphics.ini come back, ready to play without a new build.\n\n"
                                + (fresh ? "Start fresh: set up the app from the start. " : "Keep these settings: this install stays as it is. ")
                                + "The file is kept either way.")
                        .setPositiveButton("Load settings", (d, w) -> restore(a, file, got))
                        .setNegativeButton(fresh ? "Start fresh" : "Keep these settings", (d, w) -> { st.edit().putBoolean("checked", true).apply(); if (!fresh) { writeLater(a); folders(a); } })
                        .setCancelable(false).show();
                android.view.View load = found.getButton(android.app.AlertDialog.BUTTON_POSITIVE);
                if (load != null) {   // a controller starts on it, not on the button that leaves the settings out
                    load.setFocusedByDefault(true);
                    if (!load.isInTouchMode()) load.requestFocus();
                }
            });
        }, "ganupi-home-find").start();
    }

    private static void restore(Activity a, File file, JSONObject prefs) {
        try {
            apply(a, prefs);
        } catch (JSONException | RuntimeException e) {
            Log.w(TAG, "settings.ini not applied: " + e);
            Toasts.makeText(a, "The settings in " + file.getParent() + " could not be read", Toast.LENGTH_LONG).show();
            state(a).edit().putBoolean("checked", true).apply();
            return;
        }
        state(a).edit().putBoolean("checked", true).putBoolean("own_file", true).putString("restored_from", file.getParent()).commit();
        Intent i = a.getPackageManager().getLaunchIntentForPackage(a.getPackageName());
        if (i != null) { i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK); a.startActivity(i); }
        a.finishAffinity();
        Runtime.getRuntime().exit(0);   // every setting read again by a new process
    }

    // ---- GPU drivers ----

    /** Keeps a copy of a downloaded driver zip in Ganupi/Driver/&lt;its file name&gt;. Nothing without All files access or a game folder; a failure only logs */
    public static void keepDriver(Context c, File zip, String name) {
        File home = home(c);
        if (home == null || zip == null || !zip.isFile() || !Environment.isExternalStorageManager()) return;
        String clean = (name == null ? "" : name).replaceAll("[\\\\/:*?\"<>|\\p{Cntrl}]", "").trim();
        if (clean.isEmpty()) clean = "driver-" + System.currentTimeMillis();
        if (!clean.toLowerCase(java.util.Locale.ROOT).endsWith(".zip")) clean += ".zip";
        try {
            File dir = new File(home, DRIVERS);
            if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("cannot create " + dir);
            File tmp = new File(dir, clean + ".tmp"), to = new File(dir, clean);
            Files.copy(zip.toPath(), tmp.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING);
            if (!tmp.renameTo(to)) { Files.copy(tmp.toPath(), to.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING); tmp.delete(); }
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "driver " + clean + " not kept: " + e);
        }
    }

    /** After Load settings: installs every zip in Ganupi/Driver (off the UI thread), then says how many */
    private static void reinstallDrivers(Activity a, File home) {
        File[] zips = new File(home, DRIVERS).listFiles((d, n) -> n.toLowerCase(java.util.Locale.ROOT).endsWith(".zip"));
        if (zips == null || zips.length == 0) return;
        Arrays.sort(zips);
        Context app = a.getApplicationContext();
        new Thread(() -> {
            int ok = 0;
            for (File z : zips) {
                try { GpuDriver.install(app, z); ok++; }
                catch (IOException | RuntimeException e) { Log.w(TAG, "driver " + z + " not installed: " + e); }
            }
            int n = ok;
            if (n > 0) a.runOnUiThread(() -> Toasts.makeText(a, n + (n == 1 ? " GPU driver" : " GPU drivers") + " installed from " + DIR + "/" + DRIVERS, Toast.LENGTH_LONG).show());
        }, "ganupi-home-drivers").start();
    }

    // ---- saves and builds ----

    private static boolean gameRuns(Context c) {
        ActivityManager am = c.getSystemService(ActivityManager.class);
        List<ActivityManager.RunningAppProcessInfo> l = am == null ? null : am.getRunningAppProcesses();
        if (l != null) for (ActivityManager.RunningAppProcessInfo p : l) if (p.processName.equals(c.getPackageName() + ":game")) return true;
        return false;
    }

    private static boolean settingUp;

    /** Once: the Saves folder and the Build folder in the Ganupi folder when the player has set none; a game's pack in the app's storage moved into it */
    static void folders(Activity a) {
        File home = home(a);
        if (home == null || settingUp) return;
        SharedPreferences st = state(a);
        File built = new File(home, BUILT), oldBuilds = new File(home, "builds");   // Ganupi 1.2's default, now built/
        List<String> dirs = new ArrayList<>(dev.peanuts.PeanutsPrefs.buildDirs(a));
        if (!dirs.isEmpty() && new File(dirs.get(0)).getAbsoluteFile().equals(oldBuilds.getAbsoluteFile())) {
            if (!built.exists()) oldBuilds.renameTo(built);
            if (built.isDirectory() || built.mkdirs()) { dirs.set(0, built.getAbsolutePath()); dev.peanuts.PeanutsPrefs.buildDirs(a, dirs); }
        }
        if (!st.getBoolean("builds_set", false)) {
            if (dev.peanuts.PeanutsPrefs.buildDirs(a).isEmpty()) {
                File b = built;
                if (b.isDirectory() || b.mkdirs()) dev.peanuts.PeanutsPrefs.buildDirs(a, java.util.Collections.singletonList(b.getAbsolutePath()));
            }
            if (!dev.peanuts.PeanutsPrefs.buildDirs(a).isEmpty()) st.edit().putBoolean("builds_set", true).apply();
        }
        if (st.getBoolean("builds_set", false) && !gameRuns(a)) {
            Context app = a.getApplicationContext();
            new Thread(() -> {
                movePacks(app);
                if (dev.peanuts.PeanutsPrefs.buildDirs(app).contains(built.getAbsolutePath())) {   // every game's builds into built/<game's name>
                    int n;
                    synchronized (GanupiHome.class) { n = BuildFolders.gather(app, built, oldBuilds); }   // not while the folder moves (GanupiMove)
                    if (n > 0) a.runOnUiThread(() -> Toasts.makeText(a, n + (n == 1 ? " built game moved" : " built games moved") + " to " + DIR + "/" + BUILT, Toast.LENGTH_LONG).show());
                }
            }, "ganupi-home-packs").start();
        }
        if (!st.getBoolean("saves_set", false)) {
            String before = dev.peanuts.PeanutsPrefs.saveDir(a);
            if (before != null) { st.edit().putBoolean("saves_set", true).apply(); return; }
            File s = new File(home, "saves");
            if (!s.isDirectory() && !s.mkdirs()) return;
            settingUp = true;
            DefaultSaves.changed(a, null, s.getAbsolutePath(), ok -> {
                settingUp = false;
                if (ok) { dev.peanuts.PeanutsPrefs.saveDir(a, s.getAbsolutePath()); st.edit().putBoolean("saves_set", true).apply(); writeLater(a); }
            });
        }
    }

    private static boolean moving;

    /** Each game's pack in the app's storage with none in the build folder: copied there, checked file by file, then the app's copy removed (it plays from
     *  the build folder from then on: AppStorage.pack). Stops at a game that starts meanwhile; the app's copy stays whenever anything is not right */
    static synchronized void movePacks(Context c) {
        if (moving) return;
        moving = true;
        try {
            File[] packs = AppStorage.packs(c).listFiles(File::isDirectory);
            if (packs == null) return;
            for (File p : packs) {
                String id = p.getName();
                if (!dev.peanuts.PeanutsPrefs.validTitleId(id) || !new File(p, "pack.tsv").isFile()) continue;
                File to = dev.peanuts.PeanutsPrefs.buildPackDir(c, id);
                if (to == null || new File(to, "pack.tsv").isFile()) continue;
                if (gameRuns(c) || BuildFolders.busy(c)) return;   // a build writes the pack this would copy or replace
                File part = new File(to.getParentFile(), to.getName() + ".partial");
                try {
                    SaveStore.deleteTree(part);
                    SaveStore.copyTree(p, part);
                    if (!sameFiles(p, part)) throw new IOException("the copy differs");
                    if (BuildFolders.busy(c)) throw new IOException("a build started meanwhile");
                    if (to.exists()) SaveStore.deleteTree(to);
                    if (!part.renameTo(to)) throw new IOException("cannot rename " + part);
                    if (gameRuns(c)) return;   // the app's copy stays until the next time no game runs
                    SaveStore.deleteTree(p);
                    Log.i(TAG, "pack " + id + " moved to " + to);
                } catch (IOException | RuntimeException e) {
                    Log.w(TAG, "pack " + id + " not moved: " + e);
                    SaveStore.deleteTree(part);
                }
            }
        } finally {
            moving = false;
        }
    }

    /** Whether every file of a is in b with the same size */
    private static boolean sameFiles(File a, File b) {
        if (a.isDirectory()) {
            String[] l = a.list();
            if (l == null || !b.isDirectory()) return false;
            for (String n : l) if (!sameFiles(new File(a, n), new File(b, n))) return false;
            return true;
        }
        return b.isFile() && a.length() == b.length();
    }
}
