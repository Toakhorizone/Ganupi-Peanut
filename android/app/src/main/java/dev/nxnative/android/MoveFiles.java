package dev.nxnative.android;
// GANUPI: new file. The file side of moving the Ganupi folder (GanupiMove), without Android classes: MoveFilesJvmTest (peanuts/tests/test_ganupi_move.py) runs it.

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.function.BooleanSupplier;
import java.util.function.LongConsumer;

/**
 * One folder or file from the old Ganupi folder to the new one. On the same storage it is a rename. To another storage it is a copy into a staging folder, checked,
 * renamed into its place, and only then is the old one deleted: whatever stops it (the app closed, the card out, no room), the game is whole in one of the two
 * places, and the same move started again goes on from there.
 */
final class MoveFiles {
    private MoveFiles() {}

    /** The player pressed Stop */
    static final class Stopped extends IOException {
        private static final long serialVersionUID = 1L;
        Stopped() { super("stopped"); }
    }

    /** The Ganupi folder that a picked folder stands for: the folder itself when it is one (or its built/), else a Ganupi folder in it; beside a folder named built */
    static File home(File picked) {
        File p = picked.getAbsoluteFile(), up = p.getParentFile();
        if (p.getName().equalsIgnoreCase(GanupiNames.BUILT) && up != null && up.getParentFile() != null) return up.getName().equalsIgnoreCase(GanupiNames.DIR) ? up : new File(up, GanupiNames.DIR);
        return p.getName().equalsIgnoreCase(GanupiNames.DIR) ? p : new File(p, GanupiNames.DIR);
    }

    /** Whether one folder is the other, or lies in it: a move into itself never ends */
    static boolean nested(File a, File b) {
        String x = canon(a) + "/", y = canon(b) + "/";
        return x.startsWith(y) || y.startsWith(x);
    }

    private static String canon(File f) {
        try { return f.getCanonicalPath().replace(File.separatorChar, '/'); } catch (IOException e) { return f.getAbsolutePath().replace(File.separatorChar, '/'); }
    }

    /** The path itself, or the nearest folder above it that is there: where a question about its storage (free space, device) can be asked */
    static File existing(File f) { while (!f.exists() && f.getParentFile() != null) f = f.getParentFile(); return f; }

    /** The bytes of a file or a folder's files */
    static long size(File f) {
        if (!f.isDirectory()) return f.length();
        long n = 0;
        File[] l = f.listFiles();
        if (l != null) for (File x : l) n += size(x);
        return n;
    }

    /** Whether every file of a is in b with the same size */
    static boolean holds(File a, File b) {
        if (!a.isDirectory()) return b.isFile() && a.length() == b.length();
        String[] l = a.list();
        if (l == null || !b.isDirectory()) return false;
        for (String n : l) if (!holds(new File(a, n), new File(b, n))) return false;
        return true;
    }

    /** Whether every file of a is in b with the same bytes: before a file is deleted that this move did not copy itself */
    static boolean same(File a, File b) throws IOException {
        if (a.isDirectory()) {
            String[] l = a.list();
            if (l == null || !b.isDirectory()) return false;
            for (String n : l) if (!same(new File(a, n), new File(b, n))) return false;
            return true;
        }
        if (!b.isFile() || a.length() != b.length()) return false;
        try (InputStream x = new java.io.BufferedInputStream(new FileInputStream(a), 1 << 18); InputStream y = new java.io.BufferedInputStream(new FileInputStream(b), 1 << 18)) {
            for (int c; (c = x.read()) >= 0; ) if (c != y.read()) return false;
        }
        return true;
    }

    /**
     * Moves from to to. false: to is there already and is another one (both stay). stage: a folder on to's storage for the copy; copied: the bytes written since the last
     * call; stop: asked between two pieces of a file; place: run once to is whole and before from is deleted (what points to the old place is changed there; it may
     * refuse with an exception, and from stays)
     */
    static boolean move(File from, File to, File stage, LongConsumer copied, BooleanSupplier stop, Placed place) throws IOException {
        long all = size(from);
        if (to.exists()) {
            if (!same(from, to)) return false;
            copied.accept(all);   // an earlier move ended between its copy and the delete
        } else {
            File up = to.getAbsoluteFile().getParentFile();
            if (up == null || !up.isDirectory() && !up.mkdirs()) throw new IOException("cannot create " + up);
            if (from.renameTo(to)) copied.accept(all);
            else {
                if (!stage.isDirectory() && !stage.mkdirs()) throw new IOException("cannot create " + stage);
                File part = new File(stage, to.getName());
                deleteTree(part);   // this move's own staging copy, left by one that stopped
                try {
                    copy(from, part, copied, stop);
                    if (!holds(from, part) || !holds(part, from)) throw new IOException("the copy of " + from.getName() + " does not match it");
                    if (!part.renameTo(to)) throw new IOException("cannot rename " + part + " to " + to);
                } catch (IOException e) {
                    deleteTree(part);
                    throw e;
                }
            }
        }
        place.run();
        deleteTree(from);
        return true;
    }

    /** What follows once a folder is whole in its new place */
    interface Placed { void run() throws IOException; }

    /** Written to the storage after each so many bytes: the memory would take hundreds of MB first, the bar would run ahead, and Stop would wait for all of it (13 s, to an SD card) */
    private static final int SYNC = 16 << 20;

    private static void copy(File from, File to, LongConsumer copied, BooleanSupplier stop) throws IOException {
        if (Files.isSymbolicLink(from.toPath())) throw new IOException(from + " is a link");
        if (from.isDirectory()) {
            if (!to.isDirectory() && !to.mkdirs()) throw new IOException("cannot create " + to);
            String[] l = from.list();
            if (l == null) throw new IOException("cannot list " + from);
            for (String n : l) copy(new File(from, n), new File(to, n), copied, stop);
            return;
        }
        try (InputStream in = new FileInputStream(from); FileOutputStream out = new FileOutputStream(to)) {
            byte[] b = new byte[1 << 20];
            int n, unsaved = 0;
            while ((n = in.read(b)) > 0) {
                if (stop.getAsBoolean()) throw new Stopped();
                out.write(b, 0, n);
                if ((unsaved += n) >= SYNC) { out.getFD().sync(); unsaved = 0; }
                copied.accept(n);
            }
            out.getFD().sync();
        }
        long t = from.lastModified();
        if (t > 0 && !to.setLastModified(t)) return;   // a storage that keeps no times: the copy's own time stays
    }

    static void deleteTree(File f) {
        if (Files.isDirectory(f.toPath(), java.nio.file.LinkOption.NOFOLLOW_LINKS)) {
            File[] l = f.listFiles();
            if (l != null) for (File x : l) deleteTree(x);
        }
        f.delete();
    }

    /** A small text file with every mention of the folder was at now, its JSON form too; nothing when it has none */
    static void repath(File f, String was, String now) throws IOException {
        if (!f.isFile()) return;
        String s = new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8);
        String t = s.replace(was.replace("/", "\\/") + "\\/", now.replace("/", "\\/") + "\\/").replace(was + "/", now + "/");
        if (t.equals(s)) return;
        File tmp = new File(f.getPath() + ".tmp");
        try (FileOutputStream out = new FileOutputStream(tmp)) { out.write(t.getBytes(StandardCharsets.UTF_8)); out.getFD().sync(); }
        Files.move(tmp.toPath(), f.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING);
    }

    /** The names in the Ganupi folder */
    static final class GanupiNames {
        private GanupiNames() {}
        static final String DIR = "Ganupi", BUILT = "built";
    }
}
