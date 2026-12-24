package dev.nxnative.android;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

/** MoveFiles on the JVM (peanuts/tests/test_ganupi_move.py): a move to another storage, its stops and what a second run makes of them */
public final class MoveFilesJvmTest {
    /** A folder on another storage: a rename to it fails, as Android's does from the SD card to the device */
    private static final class Far extends File {
        private static final long serialVersionUID = 1L;
        Far(File f) { super(f.getPath()); }
        @Override public boolean renameTo(File to) { return false; }
    }

    private static int n;
    private static void ok(boolean b, String what) { if (!b) throw new AssertionError(what); n++; }
    private static void put(File f, String s) throws IOException { f.getParentFile().mkdirs(); Files.write(f.toPath(), s.getBytes(StandardCharsets.UTF_8)); }
    private static String get(File f) throws IOException { return new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8); }

    private static File game(File root, String name) throws IOException {
        File g = new File(root, name);
        put(new File(g, ".title"), "0100000000000001\n");
        put(new File(g, "graphics.ini"), "scale = i:2\n");
        put(new File(g, "pack/pack.tsv"), "title\n");
        put(new File(g, "pack/shaders/v-1/dmsh_vk.lib"), new String(new char[3 << 20]).replace('\0', 's'));
        ok(new File(g, "pack/pack.tsv").setLastModified(1_600_000_000_000L), "a time");
        return g;
    }

    public static void main(String[] args) throws IOException {
        File t = new File(args[0]), old = new File(t, "a/Ganupi/built"), now = new File(t, "b/Ganupi/built"), stage = new File(t, "b/Ganupi/.moving");

        // a folder nothing has made yet (a game's first build): the nearest one above it that is there
        File base = new File(t, "c/Ganupi/built"), work = new File(base, "New Game/0100000000000002-work");
        ok(base.mkdirs() && MoveFiles.existing(work).equals(base) && MoveFiles.existing(work).getUsableSpace() > 0, "two folders missing");
        ok(work.mkdirs() && MoveFiles.existing(work).equals(work), "there: itself");

        // the same storage: a rename
        File g = game(old, "One"), to = new File(now, "One");
        long[] sum = {0};
        long size = MoveFiles.size(g);
        ok(MoveFiles.move(g, to, stage, x -> sum[0] += x, () -> false, () -> {}), "renamed");
        ok(!g.exists() && get(new File(to, "graphics.ini")).startsWith("scale") && sum[0] == size && !stage.exists(), "all of it there, no copy");

        // another storage: a copy, checked, and the old one deleted only after place
        g = game(old, "Two"); to = new File(now, "Two");
        sum[0] = 0;
        File gg = g, tt = to;
        boolean[] both = {false};
        ok(MoveFiles.move(new Far(g), to, stage, x -> sum[0] += x, () -> false, () -> both[0] = gg.exists() && MoveFiles.holds(gg, tt)), "copied");
        ok(both[0], "both are whole while the settings change");
        ok(!g.exists() && sum[0] == size && new File(to, "pack/shaders/v-1/dmsh_vk.lib").length() == 3 << 20 && new File(to, ".title").isFile(), "whole in the new place, gone from the old one");
        ok(new File(to, "pack/pack.tsv").lastModified() == 1_600_000_000_000L, "a file keeps its time");

        // Stop half way: the old one whole, nothing half in the new place
        g = game(old, "Three"); to = new File(now, "Three");
        int[] asks = {0};
        try { MoveFiles.move(new Far(g), to, stage, x -> {}, () -> ++asks[0] > 3, () -> { throw new IOException("placed"); }); ok(false, "went on"); }
        catch (MoveFiles.Stopped e) { ok(true, "stopped"); }
        ok(!to.exists() && MoveFiles.size(g) == size && !new File(stage, "Three").exists(), "the old one whole, no rest of the copy");

        // refused at the last step (a game started): both stay, and the next run only deletes the old one
        try { MoveFiles.move(new Far(g), to, stage, x -> {}, () -> false, () -> { throw new IOException("a game started"); }); ok(false, "went on"); }
        catch (IOException e) { ok(e.getMessage().equals("a game started"), "refused"); }
        ok(MoveFiles.size(g) == size && MoveFiles.holds(g, to), "both whole");
        ok(new File(g, "pack/pack.tsv").delete(), "the delete had begun");
        ok(MoveFiles.move(new Far(g), to, stage, x -> {}, () -> { throw new AssertionError("copied again"); }, () -> {}), "the second run");
        ok(!g.exists() && new File(to, "pack/pack.tsv").isFile(), "finished");

        // another one there already: neither is touched
        g = game(old, "Four"); to = game(now, "Four");
        put(new File(to, "graphics.ini"), "scale = i:3\n");   // the same size
        ok(!MoveFiles.move(new Far(g), to, stage, x -> {}, () -> false, () -> { throw new IOException("placed"); }), "kept");
        ok(MoveFiles.size(g) == size && get(new File(to, "graphics.ini")).contains("i:3"), "both as they were");

        // which Ganupi folder a picked folder means
        File p = new File("/s/Games").getAbsoluteFile();
        ok(MoveFiles.home(p).equals(new File(p, "Ganupi")), "a folder in it");
        ok(MoveFiles.home(new File(p, "Ganupi")).equals(new File(p, "Ganupi")), "itself");
        ok(MoveFiles.home(new File(p, "Ganupi/built")).equals(new File(p, "Ganupi")), "its built");
        ok(MoveFiles.home(new File(p, "Built")).equals(new File(p, "Ganupi")), "beside a folder named built");

        ok(MoveFiles.nested(old, new File(old, "x")) && MoveFiles.nested(new File(old, "x"), old) && MoveFiles.nested(old, old), "in itself");
        ok(!MoveFiles.nested(new File(t, "a/One"), new File(t, "a/One More")), "a longer name is not inside");

        // the paths in a build's job, plain and as JSON writes them; another game with a longer name is left
        File job = new File(t, "job.json");
        put(job, "{\"pack\":\"\\/s\\/built\\/Mario\\/pack\",\"b\":\"\\/s\\/built\\/Mario Kart\\/pack\",\"c\":\"/s/built/Mario/work\"}");
        MoveFiles.repath(job, "/s/built/Mario", "/d/Ganupi/built/Mario");
        ok(get(job).equals("{\"pack\":\"\\/d\\/Ganupi\\/built\\/Mario\\/pack\",\"b\":\"\\/s\\/built\\/Mario Kart\\/pack\",\"c\":\"/d/Ganupi/built/Mario/work\"}"), get(job));
        System.out.println("ok " + n);
    }
}
