package dev.nxnative.android;
// GANUPI: new file. The game file (.nup, .nsp, .xci…) as something Delete may remove for good: the checks and the delete itself, without Android (tested on the PC).

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.util.Collection;
import java.util.List;
import java.util.Locale;

/**
 * Only ever one plain file with a game's ending: never a folder (a dump folder may hold other things), never a link, never a file inside a save folder, and never
 * one that another game of the library needs (a collection's .nup, an update or DLC a direct .nsp refers to).
 */
final class RomFile {
    private RomFile() {}

    private static final List<String> ENDINGS = List.of(".nup", ".nsp", ".xci", ".nsz", ".xcz");

    /** Why this file cannot be deleted, in words for the player; null when it can */
    static String refuse(File f, Collection<File> saves, Collection<File> others) {
        if (f == null || !Files.exists(f.toPath(), LinkOption.NOFOLLOW_LINKS)) return "it is not there any more";
        if (!Files.isRegularFile(f.toPath(), LinkOption.NOFOLLOW_LINKS)) return "it is a folder or a link, not one file";
        String n = f.getName().toLowerCase(Locale.ROOT);
        if (ENDINGS.stream().noneMatch(n::endsWith)) return "it is not a game file this app knows";
        String c = canon(f);
        if (c == null) return "its place could not be read";
        for (File s : saves) {
            String d = s == null ? null : canon(s);
            if (d != null && (c + "/").startsWith(d + "/")) return "it lies in a save folder";
        }
        for (File o : others) if (o != null && c.equals(canon(o))) return "another game in your library uses it";
        return null;
    }

    /** Deletes the file the player was asked about: false (and nothing done) when it is another one by now (its length changed) or it could not be deleted */
    static boolean delete(File f, long asked) {
        return Files.isRegularFile(f.toPath(), LinkOption.NOFOLLOW_LINKS) && f.length() == asked && f.delete() && !f.exists();
    }

    private static String canon(File f) {
        try { return f.getCanonicalPath().replace('\\', '/'); } catch (IOException e) { return null; }
    }
}
