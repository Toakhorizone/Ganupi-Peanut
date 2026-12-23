package dev.nxnative.android;
// GANUPI: new file. A game's build size and game file size, for Settings › Build's list and the game page.

import android.os.Handler;
import android.os.Looper;

import java.io.File;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.function.Consumer;

/**
 * The size of a game's build: what Delete in Settings › Build frees (GameDelete.parts: pack/ with its shaders, mod-&lt;hash&gt;/, graphics.ini), else its
 * pack folder alone when the pack is not in a build folder of its own. Counted off the main thread, one game at a time, and kept by title ID until the pack
 * changes (its pack.tsv's time and length), so the list and the page do not walk the shaders again.
 */
public final class BuildSize {
    private BuildSize() {}

    private static final class Known { final String stamp; final long bytes; Known(String s, long b) { stamp = s; bytes = b; } }
    private static final Map<String, Known> KNOWN = new HashMap<>();
    private static final ExecutorService ONE = Executors.newSingleThreadExecutor(r -> new Thread(r, "ganupi-build-size"));
    private static final Handler UI = new Handler(Looper.getMainLooper());

    /** A size in words: "850 MB", "1.2 GB" */
    public static String words(long b) {
        if (b < 1L << 20) return Math.max(1, Math.round(b / 1024.0)) + " KB";
        if (b < 1L << 30) return Math.round(b / 1048576.0) + " MB";
        return String.format(Locale.ROOT, "%.1f GB", b / 1073741824.0);
    }

    /** The build's size, on the main thread (at once when it is known and unchanged); nothing when the game has no build */
    public static void of(String titleId, String packDir, Consumer<Long> done) {
        if (titleId == null || packDir == null || packDir.isEmpty()) return;
        File pack = new File(packDir), tsv = new File(pack, "pack.tsv");
        String key = titleId.toUpperCase(Locale.ROOT), stamp = packDir + "|" + tsv.lastModified() + "|" + tsv.length();
        synchronized (KNOWN) {
            Known k = KNOWN.get(key);
            if (k != null && k.stamp.equals(stamp)) { long b = k.bytes; UI.post(() -> done.accept(b)); return; }
        }
        ONE.execute(() -> {
            if (!tsv.isFile()) return;
            File dir = GameDelete.buildDir(titleId, packDir);
            long b = 0;
            if (dir != null) for (File p : GameDelete.parts(dir)) b += GameDelete.size(p);
            else b = GameDelete.size(pack);
            synchronized (KNOWN) { KNOWN.put(key, new Known(stamp, b)); }
            long bytes = b;
            UI.post(() -> done.accept(bytes));
        });
    }

    private static final Map<String, Known> FILES = new HashMap<>();

    /** The game file's size (a .nup, .nsp, .xci… or a dump folder), on the main thread; kept by its path, time and length */
    public static void game(String path, Consumer<Long> done) {
        if (path == null || path.isEmpty()) return;
        File f = new File(path);
        String stamp = f.lastModified() + "|" + f.length();
        synchronized (FILES) {
            Known k = FILES.get(path);
            if (k != null && k.stamp.equals(stamp)) { long b = k.bytes; UI.post(() -> done.accept(b)); return; }
        }
        ONE.execute(() -> {
            if (!f.exists()) return;
            long b = GameDelete.size(f);
            synchronized (FILES) { FILES.put(path, new Known(stamp, b)); }
            UI.post(() -> done.accept(b));
        });
    }

    /**
     * Where each game's files are, from one reading of upstream's list: (title ID, true) its pack folder, null without a build; (title ID, false) its game
     * file, else the one the library found (a game without a build)
     */
    public static java.util.function.BiFunction<String, Boolean, String> places(android.content.Context c) {
        Map<String, Game> list = new HashMap<>();
        for (Game g : Game.load(c)) list.putIfAbsent(g.titleId.toUpperCase(Locale.ROOT), g);
        return (id, pack) -> {
            Game g = list.get(id.toUpperCase(Locale.ROOT));
            if (g != null) return pack ? g.packDir : g.gameDir;
            String[] t = pack ? null : dev.peanuts.ui.Library.scannedGame(id);
            return t == null ? null : t[1];
        };
    }

    /** A build deleted or made again: its size is counted anew */
    static void forget(String titleId) { synchronized (KNOWN) { KNOWN.remove(titleId.toUpperCase(Locale.ROOT)); } }
}
