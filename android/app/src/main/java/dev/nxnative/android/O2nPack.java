package dev.nxnative.android;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

/**
 * GANUPI: a packed RomFS of Ounce2NX (github.com/traumzip/Ounce2NX, MIT), &lt;version&gt;/romfs.o2n-pack/ in place of &lt;version&gt;/romfs/: the files' data one after the other,
 * uncompressed, in parts "0", "1", … below 4 GiB, and "index", which its packer writes last (the format: dm/host/o2n_pack.h, the host's reader; the build's tools
 * read it in dm/tools/romfs.py). The second form is a whole RomFS image cut into parts, &lt;version&gt;/romfs/romfs.img.o2n-parts*&#47; (Mario Kart World's port), read by the
 * image's own tables. The launcher finds it, says whether it is complete, and reads single files of it. No Android classes: dm/tools/tests/test_o2n_pack.py
 */
final class O2nPack {
    private O2nPack() {}

    static final String DIR = "romfs.o2n-pack";

    private static final String IMAGE = "romfs.img.o2n-parts";

    static boolean is(File dir) { return dir != null && (dir.getName().endsWith(".o2n-pack") || image(dir)) && dir.isDirectory(); }

    private static boolean image(File dir) { return dir.getName().startsWith(IMAGE); }

    /** The pack in a version's folder, complete or not: the image in parts inside its romfs/, else romfs.o2n-pack/; null without one */
    static File in(File pkg) {
        File[] l = new File(pkg, "romfs").listFiles(f -> image(f) && f.isDirectory());
        if (l != null && l.length > 0) { java.util.Arrays.sort(l); return l[0]; }
        File packed = new File(pkg, DIR);
        return packed.isDirectory() ? packed : null;
    }

    /** The RomFS folder of a version's package: its romfs/ when that has files, else its complete packed one; null when it has neither */
    static File romfs(File pkg) {
        File plain = new File(pkg, "romfs"), packed = in(pkg);
        String[] l = plain.list();
        if (l != null && l.length > 0 && (packed == null || !image(packed))) return plain;
        return packed != null && problem(packed) == null ? packed : null;
    }

    /** What is wrong with a pack, in the player's words, null for a complete one (every part there with the size the index names) */
    static String problem(File dir) {
        try {
            if (image(dir)) { imageHead(dir); return null; }
            ByteBuffer d = head(dir);
            for (int k = 0, n = d.getInt(12); k < n; k++) {
                File part = new File(dir, String.valueOf(k));
                long want = d.getLong(0x18 + 8 * k);
                if (part.length() != want) return "Its part " + k + " has " + part.length() + " of " + want + " bytes.";
            }
            return null;
        } catch (IOException e) {
            return e.getMessage();
        }
    }

    private static final int MAX_PARTS = 64;

    private static ByteBuffer head(File dir) throws IOException {
        File index = new File(dir, "index");
        if (!index.isFile()) throw new IOException("Its index file is not there yet.");
        byte[] b = new byte[0x18 + 8 * MAX_PARTS];
        try (RandomAccessFile f = new RandomAccessFile(index, "r")) {
            int n = 0;
            for (int r; n < b.length && (r = f.read(b, n, b.length - n)) > 0; ) n += r;
            ByteBuffer d = ByteBuffer.wrap(b, 0, n).order(ByteOrder.LITTLE_ENDIAN);
            if (n < 0x20 || !new String(b, 0, 8, StandardCharsets.US_ASCII).equals("O2NRPAK1") || d.getInt(12) < 1 || d.getInt(12) > MAX_PARTS || n < 0x18 + 8 * d.getInt(12))
                throw new IOException("Its index file is damaged.");
            return d;
        }
    }

    /** The parts' sizes, in order */
    private static long[] sizes(File dir) throws IOException {
        if (image(dir)) {
            int n = 0;
            while (n < MAX_PARTS && new File(dir, String.valueOf(n)).isFile()) n++;
            long[] out = new long[n];
            for (int k = 0; k < n; k++) out[k] = new File(dir, String.valueOf(k)).length();
            return out;
        }
        ByteBuffer d = head(dir);
        long[] out = new long[d.getInt(12)];
        for (int k = 0; k < out.length; k++) out[k] = d.getLong(0x18 + 8 * k);
        return out;
    }

    /** The header of an image in parts: ten numbers, its size (0x50), offset and size of each table (folder hashes, folders, file hashes, files), and where the data
     *  begins. IOException (in the player's words) when a part is missing or cut: the parts but the last have one size, and the tables stand at the image's end */
    private static long[] imageHead(File dir) throws IOException {
        long[] parts = sizes(dir);
        long total = 0;
        for (int k = 0; k < parts.length; k++) {
            if (k + 1 < parts.length ? parts[k] != parts[0] : parts[k] > parts[0]) throw new IOException("Its part " + k + " has " + parts[k] + " bytes, its first " + parts[0] + ".");
            total += parts[k];
        }
        if (total < 0x50) throw new IOException("Its part 0 is not there yet.");
        ByteBuffer b = ByteBuffer.wrap(bytes(dir, parts, 0, 0x50)).order(ByteOrder.LITTLE_ENDIAN);
        long[] h = new long[10];
        for (int i = 0; i < 10; i++) h[i] = b.getLong(8 * i);
        if (h[0] != 0x50 || h[3] < 0 || h[4] < 24 || h[4] > 1 << 29 || h[7] < 0 || h[8] < 0 || h[8] > 1 << 29 || h[9] < 0) throw new IOException("Its part 0 is damaged.");
        long end = Math.max(h[9], Math.max(h[3] + h[4], h[7] + h[8]));
        if (end > total) throw new IOException("It has " + total + " of " + end + " bytes.");
        return h;
    }

    /** Bytes of the data, over the parts (a range may cross from one into the next) */
    private static byte[] bytes(File dir, long[] parts, long at, int size) throws IOException {
        byte[] out = new byte[size];
        long start = 0;
        int done = 0;
        for (int k = 0; k < parts.length && done < size; k++) {
            long end = start + parts[k], from = at + done;
            if (from < end) {
                int len = (int) Math.min(size - done, end - from);
                try (RandomAccessFile f = new RandomAccessFile(new File(dir, String.valueOf(k)), "r")) { f.seek(from - start); f.readFully(out, done, len); }
                done += len;
            }
            start = end;
        }
        if (done < size) throw new IOException(dir + ": Its index file is damaged.");
        return out;
    }

    /** find in an image in parts: the folders of the path one after the other, then the file in the file table */
    private static long[] findInImage(File dir, String path) throws IOException {
        long[] parts = sizes(dir), h = imageHead(dir);
        String[] names = path.replaceFirst("^/+", "").split("/+");
        ByteBuffer d = ByteBuffer.wrap(bytes(dir, parts, h[3], (int) h[4])).order(ByteOrder.LITTLE_ENDIAN);
        int folder = 0;
        for (int i = 0; i + 1 < names.length; i++) if ((folder = entry(d, 20, folder, names[i])) <= 0) return null;
        ByteBuffer f = ByteBuffer.wrap(bytes(dir, parts, h[7], (int) h[8])).order(ByteOrder.LITTLE_ENDIAN);
        int at = entry(f, 28, folder, names[names.length - 1]);
        return at < 0 ? null : new long[] {h[9] + f.getLong(at + 8), f.getLong(at + 16)};
    }

    /** Where a table's entry with this parent and name stands, -1 without one; len: where an entry keeps its name's length (the name follows, 4-byte aligned) */
    private static int entry(ByteBuffer t, int len, int parent, String name) {
        byte[] want = name.getBytes(StandardCharsets.UTF_8);
        for (int at = 0; at + len + 4 <= t.capacity(); ) {
            int n = t.getInt(at + len), from = at + len + 4;
            if (n < 0 || n > t.capacity() - from) return -1;
            if (n == want.length && t.getInt(at) == parent && (len != 20 || at > 0) && java.util.Arrays.equals(java.util.Arrays.copyOfRange(t.array(), from, from + n), want)) return at;
            at = from + (n + 3 & ~3);
        }
        return -1;
    }

    /** A file of the pack, whole; null when it has no such file. IOException when the pack is not complete or the file is larger than max */
    static byte[] read(File dir, String path, int max) throws IOException {
        long[] at = find(dir, path);
        if (at == null) return null;
        if (at[1] > max) throw new IOException(path + " is " + at[1] + " bytes, more than is read at once");
        return bytes(dir, sizes(dir), at[0], (int) at[1]);
    }

    /** Where a file of the pack is: its offset in the data and its size; null when it has no such file (a folder is none). IOException when the pack is not complete */
    static long[] find(File dir, String path) throws IOException {
        String wrong = problem(dir);
        if (wrong != null) throw new IOException(dir + ": " + wrong);
        if (image(dir)) return findInImage(dir, path);
        byte[] want = path.replaceFirst("^/+", "").getBytes(StandardCharsets.UTF_8);
        ByteBuffer d = ByteBuffer.wrap(Files.readAllBytes(new File(dir, "index").toPath())).order(ByteOrder.LITTLE_ENDIAN);
        int parts = d.getInt(12), at = 0x18 + 8 * parts;
        try {
            for (int i = 0, n = d.getInt(8); i < n; i++) {
                at = (at + 7) & ~7;
                long off = d.getLong(at), size = d.getLong(at + 8);
                int flags = d.getShort(at + 16) & 0xFFFF, len = d.getShort(at + 18) & 0xFFFF, name = at + 20;
                at = name + len;
                if ((flags & 1) == 0 && len == want.length && at <= d.capacity() && java.util.Arrays.equals(java.util.Arrays.copyOfRange(d.array(), name, at), want)) return new long[] {off, size};
            }
        } catch (IndexOutOfBoundsException e) {
            throw new IOException(dir + ": Its index file is damaged.");
        }
        return null;
    }
}
