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
 * <li>{@code settings.ini}: every settings file of the app (shared_prefs, read from disk so the game process's writes are in it too), written when the launcher
 *     goes to the background. Never keys or firmware: those are files the player imports, never settings, and they never go here.</li>
 * <li>{@code saves/}: Settings › Library › Saves folder, set here once when none is set (DefaultSaves copies every save across, nothing deleted).</li>
 * <li>{@code builds/}: Settings › Library › Build folder, set here once when none is set; a game's pack in the app's storage moves into it while no game
 *     runs (copied, checked file by file, then the app's copy removed), so a new install finds it ready.</li>
 * </ul>
 * A new install (no game folder yet) looks for the newest {@code Ganupi/settings.ini} on every storage volume (its root and two folders down) once it has
 * All files access and asks: Load settings (every setting put back, then the app starts again) or Start fresh. An install with a game folder that finds
 * one there never written by it asks the same.
 */
public final class GanupiHome {
    private GanupiHome() {}

    private static final String TAG = "GanupiHome";
    public static final String DIR = "Ganupi", FILE = "settings.ini";
    private static final int FORMAT = 1;
    /** Its own state, never written to settings.ini: whether this install looked for one, the folders set up, where it came from */
    private static final String STATE = "ganupi_home";
    /** Settings files that are a run's or a job's state, not the player's: left out of settings.ini */
    private static final Set<String> SKIP = new HashSet<>(Arrays.asList(STATE, "ondevice", "packcheck", "peanuts_buildlog", "peanuts_game_return", "peanuts_update"));

    private static SharedPreferences state(Context c) { return c.getSharedPreferences(STATE, Context.MODE_PRIVATE); }

    /** {@code <first game folder>/Ganupi}, null when no game folder is set */
    public static File home(Context c) {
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

    private static String lastWritten;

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

    /** settings.ini: comments, format and written at the top, then a [section] for each settings file with a line "key = type:value" for each setting */
    static String toIni(Context c, JSONObject prefs, long when) throws JSONException {
        String version = "";
        try { version = c.getPackageManager().getPackageInfo(c.getPackageName(), 0).versionName; } catch (android.content.pm.PackageManager.NameNotFoundException e) { /* none */ }
        StringBuilder b = new StringBuilder();
        b.append("; Ganupi Native settings\n")
                .append("; Written by ").append(c.getPackageName()).append(' ').append(version).append(" on ")
                .append(new java.text.SimpleDateFormat("yyyy-MM-dd HH:mm", java.util.Locale.ROOT).format(new java.util.Date(when))).append('\n')
                .append("; A new install of Ganupi finds this file and asks: Load settings, or Start fresh. Keys and firmware are never kept here.\n")
                .append("; Each line is  key = type:value  (s text, b true or false, i number, l long number, f decimal, set a list). \\n is a new line.\n\n")
                .append("format = ").append(FORMAT).append('\n')
                .append("written = ").append(when).append('\n');
        List<String> files = new ArrayList<>();
        for (Iterator<String> it = prefs.keys(); it.hasNext(); ) files.add(it.next());
        java.util.Collections.sort(files);
        for (String file : files) {
            JSONObject one = prefs.getJSONObject(file);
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
        return b.toString();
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
        if (format != FORMAT || all.length() == 0) throw new JSONException("not a settings.ini of this app");
        return all;
    }

    /** Writes settings.ini now (the caller's thread: not the UI's). Nothing without All files access or a game folder; the same settings are not written twice.
     *  A file there that this install did not write (one it chose not to load: Start fresh) is kept first as settings-before-&lt;time&gt;.ini */
    static synchronized void write(Context c) {
        File home = home(c);
        if (home == null || !Environment.isExternalStorageManager()) return;
        try {
            JSONObject prefs = collect(c);
            if (!prefs.has("peanuts")) return;   // nothing set up yet: never over a good file with an empty one
            String body = prefs.toString();
            if (body.equals(lastWritten)) return;
            long now = System.currentTimeMillis();
            String ini = toIni(c, prefs, now);
            if (!home.isDirectory() && !home.mkdirs()) { Log.w(TAG, "cannot create " + home); return; }
            File tmp = new File(home, FILE + ".tmp"), to = new File(home, FILE);
            SharedPreferences st = state(c);
            if (to.isFile() && !st.getBoolean("own_file", false)) {
                String stamp = new java.text.SimpleDateFormat("yyyyMMdd-HHmmss", java.util.Locale.ROOT).format(new java.util.Date(now));
                Files.copy(to.toPath(), new File(home, "settings-before-" + stamp + ".ini").toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING);
            }
            try (FileOutputStream out = new FileOutputStream(tmp)) {
                out.write(ini.getBytes(StandardCharsets.UTF_8));
                out.getFD().sync();
            }
            if (!tmp.renameTo(to)) { Files.copy(tmp.toPath(), to.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING); tmp.delete(); }
            st.edit().putBoolean("own_file", true).apply();
            lastWritten = body;
        } catch (IOException | JSONException | RuntimeException e) {
            Log.w(TAG, "settings.ini not written: " + e);
        }
    }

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

    private static JSONObject read(File f, long[] written) throws IOException, JSONException {
        return fromIni(new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8), written);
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
            if (dev.peanuts.PeanutsPrefs.keysFile(a).isFile()) Toast.makeText(a, "Settings loaded from " + from, Toast.LENGTH_LONG).show();
            else new dev.peanuts.ui.Sheet(a).setTitle("Settings loaded")
                    .setMessage("Your settings, games and builds were loaded from " + from + ".\n\nAdd your prod.keys and the firmware again in Settings › Console: "
                            + "they are never kept in the Ganupi folder.")
                    .setPositiveButton("OK", null).show();
        }
        if (!Environment.isExternalStorageManager() || looking) return;
        boolean fresh = dev.peanuts.PeanutsPrefs.gameDir(a) == null;
        if (st.getBoolean("checked", false)) { if (!fresh) folders(a); return; }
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
                new dev.peanuts.ui.Sheet(a).setTitle("Ganupi settings found")
                        .setMessage("Settings from an earlier install were found in " + file.getParent() + saved + ".\n\n"
                                + "Load settings: your games, their saves and builds, the folders and every setting come back, ready to play without a new build.\n\n"
                                + (fresh ? "Start fresh: set up the app from the start. " : "Keep these settings: this install stays as it is. ")
                                + "The file is kept either way.")
                        .setPositiveButton("Load settings", (d, w) -> restore(a, file, got))
                        .setNegativeButton(fresh ? "Start fresh" : "Keep these settings", (d, w) -> { st.edit().putBoolean("checked", true).apply(); if (!fresh) { writeLater(a); folders(a); } })
                        .setCancelable(false).show();
            });
        }, "ganupi-home-find").start();
    }

    private static void restore(Activity a, File file, JSONObject prefs) {
        try {
            apply(a, prefs);
        } catch (JSONException | RuntimeException e) {
            Log.w(TAG, "settings.ini not applied: " + e);
            Toast.makeText(a, "The settings in " + file.getParent() + " could not be read", Toast.LENGTH_LONG).show();
            state(a).edit().putBoolean("checked", true).apply();
            return;
        }
        state(a).edit().putBoolean("checked", true).putBoolean("own_file", true).putString("restored_from", file.getParent()).commit();
        Intent i = a.getPackageManager().getLaunchIntentForPackage(a.getPackageName());
        if (i != null) { i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK); a.startActivity(i); }
        a.finishAffinity();
        Runtime.getRuntime().exit(0);   // every setting read again by a new process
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
        if (!st.getBoolean("builds_set", false)) {
            if (dev.peanuts.PeanutsPrefs.buildDirs(a).isEmpty()) {
                File b = new File(home, "builds");
                if (b.isDirectory() || b.mkdirs()) dev.peanuts.PeanutsPrefs.buildDirs(a, java.util.Collections.singletonList(b.getAbsolutePath()));
            }
            if (!dev.peanuts.PeanutsPrefs.buildDirs(a).isEmpty()) st.edit().putBoolean("builds_set", true).apply();
        }
        if (st.getBoolean("builds_set", false) && !gameRuns(a)) {
            Context app = a.getApplicationContext();
            new Thread(() -> movePacks(app), "ganupi-home-packs").start();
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
                if (gameRuns(c)) return;
                File part = new File(to.getParentFile(), to.getName() + ".partial");
                try {
                    SaveStore.deleteTree(part);
                    SaveStore.copyTree(p, part);
                    if (!sameFiles(p, part)) throw new IOException("the copy differs");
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
