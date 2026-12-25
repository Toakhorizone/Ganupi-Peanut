package dev.peanuts.ui;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;

/**
 * GANUPI: the games of Ounce2NX (github.com/traumzip/Ounce2NX), which come in two pieces kept side by side: a small NSP (its launcher's, a megabyte or two, no game
 * data in it) and the folder switch from the memory card, with each game's files in switch/ounce2nx/games/&lt;name&gt;/ — a dump folder (updates/&lt;version&gt;/exefs
 * and romfs, or romfs.o2n-pack: dev.nxnative.android.O2nPack) with a game.ini. The rule (owner 2026-12-25): the folder switch lies where the NSP lies. LibraryWalk
 * finds it beside any NSP it finds, each game in it is a dump folder of the library, and the small NSP is that game's and no game of its own ({@link #launcherId}).
 * Other ports keep their games the same way under a name of their own, switch/&lt;port&gt;/games/&lt;name&gt;/ (Mario Kart World's: switch/kart_worldigital/games/mkw/),
 * and a port's folder put into ounce2nx/games/ is found there too ({@link #in}).
 * Plain Java (no android.*): peanuts/tests/test_library_walk.py runs it on the JVM
 */
final class OunceGames {
    private OunceGames() {}

    /** Whether a folder is one the ports' games are looked for in: switch, or ounce2nx put there without it */
    static boolean holds(File dir) { return dir.getName().equalsIgnoreCase("switch") || dir.getName().equalsIgnoreCase("ounce2nx"); }

    /** Whether a folder in switch is a port's: ounce2nx, or one with a game in its games/ */
    static boolean port(File dir) {
        List<File> l = new ArrayList<>();
        games(new File(dir, "games"), 0, l);
        return !l.isEmpty() || dir.getName().equalsIgnoreCase("ounce2nx");
    }

    /** The dump folders of the ports' games below a folder named switch or ounce2nx, in the order of their paths */
    static List<File> in(File dir) {
        List<File> out = new ArrayList<>();
        if (dir.getName().equalsIgnoreCase("ounce2nx")) games(new File(dir, "games"), 0, out);
        else for (File p : folders(dir)) games(new File(p, "games"), 0, out);
        return out;
    }

    private static void games(File games, int depth, List<File> out) {
        for (File g : folders(games)) {
            if (LibraryWalk.isDump(g)) out.add(g);
            else if (depth == 0) games(new File(g, "games"), 1, out);   // a port's whole folder put among the games
        }
    }

    private static File[] folders(File dir) {
        File[] l = dir.listFiles(f -> f.isDirectory() && !f.getName().startsWith("."));
        if (l == null) return new File[0];
        Arrays.sort(l);
        return l;
    }

    /** Whether a dump folder is one of these: …/games/&lt;name&gt; below switch or ounce2nx */
    static boolean is(File dump) {
        File g = dump.getParentFile();
        if (g == null || !g.getName().equalsIgnoreCase("games")) return false;
        for (int i = 0; i < 4 && (g = g.getParentFile()) != null; i++) if (holds(g)) return true;
        return false;
    }

    /** Whether a small NSP belongs to a game in the folder switch whose port has no game.ini to say so: it has the game's name, or that name and more (its settings' NSP:
     *  "Mario Kart World Config") */
    static boolean named(String nsp, String game) {
        String a = plain(nsp), b = plain(game);
        return !b.isEmpty() && (a.equals(b) || a.startsWith(b + " "));
    }

    private static String plain(String s) { return s == null ? "" : s.toLowerCase(Locale.ROOT).replaceAll("[^\\p{L}\\p{N}]+", " ").trim(); }

    /** The game's name in its game.ini, "" without one */
    static String name(File dump) { return ini(dump, "name"); }

    /** The title ID of the small NSP that starts this folder on a Switch (game.ini title_id; not the game's own ID, which its main.npdm has), null without one */
    static String launcherId(File dump) {
        String v = ini(dump, "title_id").toUpperCase(Locale.ROOT);
        if (v.startsWith("0X")) v = v.substring(2);
        return v.matches("[0-9A-F]{16}") ? v : null;
    }

    /** What a small NSP without its folder says: no build of the app has a profile for it, but the game itself may have one */
    static final String FOLDER_MISSING = "This NSP is too small to hold a game. If it came with a folder named switch (Ounce2NX), put that folder in the same place as the NSP, then Rescan.";

    /** Whether a file is an NSP too small to hold a game (a game's SDK alone is larger): Ounce2NX's are 1 to 2 MB */
    static boolean small(File nsp) { return nsp.getName().toLowerCase(Locale.ROOT).endsWith(".nsp") && nsp.isFile() && nsp.length() < 8 << 20; }

    private static String ini(File dump, String key) {
        File f = new File(dump, "game.ini");
        if (!f.isFile() || f.length() > 4 << 20) return "";
        try {
            for (String l : new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8).split("\r?\n")) {
                int eq = l.indexOf('=');
                if (eq > 0 && l.substring(0, eq).trim().equals(key)) return l.substring(eq + 1).trim();
            }
        } catch (IOException e) { /* no name: the title's own is used */ }
        return "";
    }
}
