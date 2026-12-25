package dev.nxnative.android;

import android.content.Context;
import android.content.SharedPreferences;
import android.net.Uri;
import android.view.View;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.TextView;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.List;

/**
 * Lossless Scaling frame generation (LSFG): the user's own Lossless.dll and the settings. The DLL is never part of the APK: the launcher looks for it in a few known places on
 * the phone's storage (it has All files access), takes the first it finds, and keeps a copy in the app's private files; the user can also pick it by hand. The host reads
 * the copy (DM_LSFG_DLL) and the settings (DM_LSFG*), and takes changes made while the game runs through Native.frameGenSet.
 */
final class Lsfg {
    private Lsfg() {}

    /** The places looked in, in order; then the app's own folders */
    static final String[] KNOWN = {"/storage/emulated/0/Documents/Emulation/bios/Lossless.dll", "/storage/emulated/0/Switch2/Lossless.dll", "/storage/emulated/0/Download/Lossless.dll",
            "/storage/emulated/0/Nintendo/Ganupi/Lossless.dll", "/storage/emulated/0/Firmware/Lossless.dll"};   // GANUPI: the last two
    static final int[] MULTS = {2, 3, 4}, TARGETS = {0, 60, 90, 120}, FLOWS = {25, 50, 75, 100};

    static File privateCopy(Context c) { return new File(c.getFilesDir(), "lsfg/Lossless.dll"); }

    private static SharedPreferences prefs(Context c) { return Prefs.of(c); }
    static boolean on(Context c) { return prefs(c).getBoolean("lsfg", false); }
    /** On or off for one game: its own (the game's page, the in-game panel), else Settings'. Only on / off is per game; the other three are for every game */
    static boolean on(Context c, String titleId) { return titleId == null ? on(c) : prefs(c).getBoolean(Prefs.gameKey("lsfg", titleId), on(c)); }
    static void on(Context c, String titleId, boolean v) { prefs(c).edit().putBoolean(titleId == null ? "lsfg" : Prefs.gameKey("lsfg", titleId), v).commit(); }
    static int multiplier(Context c) { return prefs(c).getInt("lsfg_mult", 2); }
    static int target(Context c) { return prefs(c).getInt("lsfg_target", 0); }
    /** Motion estimation resolution, % of the picture: 50 by default (at 1280x720 on an Adreno 740, 3x at the game's own 33 fps where 100 % was not worth one
     *  generated frame). The old Auto (0) was the full size: read as 100 */
    static int flow(Context c) { int v = prefs(c).getInt("lsfg_flow", 50); return v <= 0 ? 100 : v; }

    /** GANUPI: what makes the frames. Snapdragon: the GPU's motion engine and the app's own shaders (dm/gfx/vk_android/vka_fg_qcom.c), no file needed; offered only on a
     *  Snapdragon 8 Elite Gen 5, where it is the default. Elsewhere there is Lossless Scaling's alone, as before */
    static final int LOSSLESS = 0, SNAPDRAGON = 1;
    static boolean snapdragonChip() { return android.os.Build.VERSION.SDK_INT >= 31 && android.os.Build.SOC_MODEL.startsWith("SM8850"); }
    static int engine(Context c) { return snapdragonChip() ? prefs(c).getInt("fg_engine", SNAPDRAGON) : LOSSLESS; }
    static boolean snapdragon(Context c) { return engine(c) == SNAPDRAGON; }
    /** Everything it needs is there */
    static boolean ready(Context c) { return snapdragon(c) || LsfgDll.check(privateCopy(c)) == LsfgDll.OK; }

    /** Where the DLL in use came from (for the main screen and the log) */
    static String note = "";

    private static void copy(InputStream in, File to) throws IOException {
        File dir = to.getParentFile();
        if (dir != null && !dir.isDirectory() && !dir.mkdirs()) throw new IOException("cannot create " + dir);
        File tmp = new File(to.getPath() + ".part");
        try (OutputStream out = new FileOutputStream(tmp)) {
            byte[] b = new byte[1 << 16]; int n;
            while ((n = in.read(b)) > 0) out.write(b, 0, n);
        }
        if (!tmp.renameTo(to)) throw new IOException("cannot replace " + to);
    }

    /** The DLL to use: the first known place that has one with shaders the host can run (GANUPI: LsfgDll; copied into private files when the copy differs from it), else an earlier copy. Null = none. */
    static File find(Context c) {
        File copy = privateCopy(c);
        File ext = c.getExternalFilesDir(null);
        String passed = null;   // GANUPI: a DLL without usable shaders
        String[] where = ext != null ? new String[KNOWN.length + 1] : KNOWN;
        if (ext != null) { System.arraycopy(KNOWN, 0, where, 0, KNOWN.length); where[KNOWN.length] = new File(ext, "Lossless.dll").getPath(); }
        for (String p : where) {
            File f = new File(p);
            if (!f.isFile()) continue;
            try {
                // GANUPI: the copy already made from this very file is not read again
                boolean same = copy.isFile() && copy.length() == f.length() && copy.lastModified() == f.lastModified();
                int k = LsfgDll.check(same ? copy : f);
                if (k == LsfgDll.NO_SPIRV && passed == null) passed = p;
                if (k != LsfgDll.OK) continue;
                if (!copy.isFile() || copy.length() != f.length() || copy.lastModified() != f.lastModified()) {
                    try (InputStream in = new FileInputStream(f)) { copy(in, copy); }
                    copy.setLastModified(f.lastModified());
                }
                note = "Lossless.dll from " + p;
                return copy;
            } catch (IOException | SecurityException e) {
                note = "Lossless.dll at " + p + " could not be copied: " + e.getMessage();
            }
        }
        int own = LsfgDll.check(copy);
        if (own == LsfgDll.OK) { note = "Lossless.dll: the copy picked earlier"; return copy; }
        if (own == LsfgDll.NO_SPIRV || passed != null) { note = "Lossless.dll" + (passed != null ? " at " + passed : "") + ": " + LsfgDll.WHY_NO_SPIRV; return null; }   // GANUPI
        if (note.isEmpty() || !note.contains("could not")) note = "Lossless.dll not found (looked in Documents/Emulation/bios, Switch2, Download, Nintendo/Ganupi, Firmware and the app's files)";
        return null;
    }

    /** The manual pick (the fallback when it is in none of the known places): copied into private files. Null = done, else the error. */
    static String install(Context c, Uri uri) {
        try (InputStream in = c.getContentResolver().openInputStream(uri)) {
            if (in == null) return "cannot open " + uri;
            // GANUPI: looked at before it takes the place of a copy that works
            File picked = new File(privateCopy(c).getPath() + ".picked");
            copy(in, picked);
            int k = LsfgDll.check(picked);
            if (k != LsfgDll.OK) { picked.delete(); return k == LsfgDll.NO_SPIRV ? LsfgDll.WHY_NO_SPIRV : "that file is not a Windows DLL"; }
            if (!picked.renameTo(privateCopy(c))) { picked.delete(); return "cannot replace " + privateCopy(c); }
        } catch (IOException | SecurityException e) { return e.getMessage(); }
        note = "Lossless.dll: picked by hand";
        return null;
    }

    /** The host's switches for a run (env.txt lines come after these and win) */
    static void env(Context c, String titleId, List<String> env) {
        File dll = find(c);
        if (dll != null) env.add("DM_LSFG_DLL=" + dll.getPath());
        env.add("DM_FG_ENGINE=" + engine(c));   // GANUPI
        env.add("DM_LSFG=" + (on(c, titleId) ? 1 : 0));
        env.add("DM_LSFG_MULT=" + multiplier(c));
        env.add("DM_LSFG_TARGET=" + target(c));
        env.add("DM_LSFG_FLOW=" + flow(c));
    }

    private static RadioGroup choice(Context c, int[] values, int current, String[] labels, java.util.function.IntConsumer pick) {
        RadioGroup g = new RadioGroup(c);
        g.setOrientation(LinearLayout.HORIZONTAL);
        for (int i = 0; i < values.length; i++) {
            RadioButton b = new RadioButton(c);
            b.setText(labels[i]);
            b.setId(1000 + i);
            g.addView(b);
            if (values[i] == current) b.setChecked(true);
        }
        g.setOnCheckedChangeListener((gr, id) -> pick.accept(values[id - 1000]));
        return g;
    }

    private static int at(int[] values, int v) { for (int i = 0; i < values.length; i++) if (values[i] == v) return i; return 0; }
    private static void keep(Context c, String key, int v) { prefs(c).edit().putInt(key, v).commit(); }
    static final int[] ENGINES = {SNAPDRAGON, LOSSLESS};
    static final String[] TARGET_NAMES = {"Fixed", "60", "90", "120"}, MULT_NAMES = {"2x", "3x", "4x"}, FLOW_NAMES = {"25%", "50%", "75%", "100%"};
    private static final String[] TARGET_NOTES = {
            "The same number of frames for each game frame, whatever the game's rate.",
            "Lifts a 30 fps game to 60. A game that already runs at 60 gets no extra frames.",
            "Fills a slower game up to 90 fps.",
            "Lifts a 60 fps game to 120, on a screen that shows 120 Hz."};
    private static final String[] MULT_NOTES = {"One added frame for each game frame.", "Two added frames for each game frame.", "Three added frames for each game frame."};

    /**
     * GANUPI: Settings' dialog, from the app's own blocks: a switch row, then each choice as one track under its heading with a line on what it does. The plain radio
     * buttons it had were black on Dark and stood against each other (owner 2026-12-21). pick opens the file picker for Lossless.dll
     */
    static void sheet(Context c, dev.peanuts.ui.Sheet.Body box, String dllNote, Runnable pick) {
        if (!BuildConfig.NX_LSFG) { box.text(dev.peanuts.smooth.DevView.panel(c, "Not in this build (built with -PnxLsfg=false).")); return; }
        dev.peanuts.ui.Sheet.Body opts = new dev.peanuts.ui.Sheet.Body(c), dll = new dev.peanuts.ui.Sheet.Body(c), fixed = new dev.peanuts.ui.Sheet.Body(c);
        Runnable vis = () -> {   // only what counts: the choices with frame generation on, the file for Lossless Scaling, the frames per game frame without a target
            opts.setVisibility(on(c) ? View.VISIBLE : View.GONE);
            dll.setVisibility(snapdragon(c) ? View.GONE : View.VISIBLE);
            fixed.setVisibility(target(c) == 0 ? View.VISIBLE : View.GONE);
        };
        Ui.Setting sw = new Ui.Setting(c, "", "Add frames between the game's own", null).toggle(c, on(c), (b, v) -> { on(c, null, v); vis.run(); })
                .value("Motion looks smoother. The picture comes one game frame later.");
        sw.tile.setVisibility(View.GONE);
        sw.view.getChildAt(1).setPadding(0, 0, Ui.dp(c, 8), 0);   // the words on the dialog's edge, where the tile was
        box.row(sw.view);
        if (snapdragonChip()) {   // only on this processor
            opts.group(dev.peanuts.ui.Sheet.heading(c, "Made by"));
            opts.under(dev.peanuts.ui.Sheet.tabs(c, new String[]{"Snapdragon", "Lossless Scaling"}, at(ENGINES, engine(c)), i -> { keep(c, "fg_engine", ENGINES[i]); vis.run(); }));
            opts.note("Snapdragon uses this processor's own motion engine and needs no file. Lossless Scaling needs your own Lossless.dll.");
        }
        if (!snapdragonChip()) dll.group(dev.peanuts.ui.Sheet.heading(c, "Lossless Scaling, with your own Lossless.dll"));
        dll.note(dllNote);
        android.widget.Button file = Ui.button(c, "Pick Lossless.dll", Ui.Kind.TONAL, v -> pick.run());
        file.setLayoutParams(Ui.wrap());
        dll.add(file, 10);
        dll.note("Ported from Eden (GPL-3.0-or-later). Lossless.dll is yours; it is never part of the app.");
        opts.add(dll, dev.peanuts.ui.Sheet.NOTE);
        TextView[] note = new TextView[2];
        opts.group(dev.peanuts.ui.Sheet.heading(c, "Target frame rate"));
        opts.under(dev.peanuts.ui.Sheet.tabs(c, TARGET_NAMES, at(TARGETS, target(c)), i -> { keep(c, "lsfg_target", TARGETS[i]); note[0].setText(TARGET_NOTES[i]); vis.run(); }));
        note[0] = opts.note(TARGET_NOTES[at(TARGETS, target(c))]);
        fixed.group(dev.peanuts.ui.Sheet.heading(c, "Frames per game frame"));
        fixed.under(dev.peanuts.ui.Sheet.tabs(c, MULT_NAMES, at(MULTS, multiplier(c)), i -> { keep(c, "lsfg_mult", MULTS[i]); note[1].setText(MULT_NOTES[i]); }));
        note[1] = fixed.note(MULT_NOTES[at(MULTS, multiplier(c))]);
        opts.group(fixed);
        opts.group(dev.peanuts.ui.Sheet.heading(c, "Motion estimation resolution"));
        opts.under(dev.peanuts.ui.Sheet.tabs(c, FLOW_NAMES, at(FLOWS, flow(c)), i -> keep(c, "lsfg_flow", FLOWS[i])));
        opts.note("Lower is faster and lighter, higher follows small things better. 50% suits most games.");
        box.group(opts);
        vis.run();
    }

    private static TextView label(Context c, String s) {
        TextView t = new TextView(c);
        t.setText(s);
        t.setPadding(0, Ui.dp(c, 10), 0, Ui.dp(c, 4));
        return t;
    }

    /** The in-game panel's rows (its Performance tab, the bottom screen's pop-up); apply runs after each change (Native.frameGenSet). titleId: the game whose own on / off
     *  the switch keeps. Returns the "Now:" line (null without LSFG in this build) */
    static TextView rows(Context c, LinearLayout box, String status, String titleId, Runnable apply) {
        TextView head = new TextView(c);   // GANUPI: a section's heading, as SidePanel.head
        head.setText("Frame generation");
        head.setTypeface(android.graphics.Typeface.DEFAULT_BOLD);
        head.setTextSize(15);
        head.setPadding(0, Ui.dp(c, 18), 0, 0);
        box.addView(head);
        if (!BuildConfig.NX_LSFG) { TextView t = new TextView(c); t.setText(dev.peanuts.smooth.DevView.panel(c, "Not in this build (built with -PnxLsfg=false)."));   /* PEANUTS: Developer view off: player words */ box.addView(t); return null; }
        // The options only where they apply: everything below the switch only with frame generation on; the frames per game frame only with a fixed rate (with a
        // target the multiplier follows the target)
        LinearLayout opts = new LinearLayout(c), fixed = new LinearLayout(c);
        opts.setOrientation(LinearLayout.VERTICAL); fixed.setOrientation(LinearLayout.VERTICAL);
        Runnable vis = () -> { opts.setVisibility(on(c, titleId) ? View.VISIBLE : View.GONE); fixed.setVisibility(target(c) == 0 ? View.VISIBLE : View.GONE); };
        CheckBox on = new CheckBox(c);
        on.setText("Add frames between the game's own");
        on.setChecked(on(c, titleId));
        on.setOnCheckedChangeListener((b, v) -> { on(c, titleId, v); vis.run(); apply.run(); });
        box.addView(on);
        TextView st = new TextView(c);
        st.setText(status);
        st.setTextSize(12);
        box.addView(st);
        TextView own = new TextView(c); own.setText("On or off is kept for this game. The other choices count for every game."); own.setTextSize(12); box.addView(own);
        TextView mode = new TextView(c);
        if (snapdragonChip()) {   // GANUPI: only on this processor. "Lossless": short enough for the panel's track (PanelPolish.segmented)
            opts.addView(label(c, "Made by"));
            opts.addView(choice(c, ENGINES, engine(c), new String[]{"Snapdragon", "Lossless"}, v -> {
                keep(c, "fg_engine", v);
                mode.setVisibility(v == SNAPDRAGON ? View.GONE : View.VISIBLE); apply.run();
            }));
            mode.setVisibility(snapdragon(c) ? View.GONE : View.VISIBLE);
        }
        opts.addView(label(c, "Target frame rate"));
        opts.addView(choice(c, TARGETS, target(c), TARGET_NAMES, v -> { keep(c, "lsfg_target", v); vis.run(); apply.run(); }));
        fixed.addView(label(c, "Frames per game frame"));
        fixed.addView(choice(c, MULTS, multiplier(c), MULT_NAMES, v -> { keep(c, "lsfg_mult", v); apply.run(); }));
        opts.addView(fixed);
        opts.addView(label(c, "Motion estimation resolution (lower is faster)"));
        opts.addView(choice(c, FLOWS, flow(c), FLOW_NAMES, v -> { keep(c, "lsfg_flow", v); apply.run(); }));
        // mode: Eden ports only the performance shader set (lossless_dll.h PerformanceShader); the quality set would need its own chain
        mode.setText(dev.peanuts.smooth.DevView.panel(c, "Mode: performance (the only shader set Eden's LSFG uses)"));   // PEANUTS: Developer view off: player words
        mode.setTextSize(12);
        opts.addView(mode);
        box.addView(opts);
        vis.run();
        return st;
    }

    static void push(Context c, String titleId) {
        boolean enabled = on(c, titleId);
        dev.peanuts.display.RunningDisplayMode.beforeFrameGeneration(c, enabled);   // PEANUTS: release the window request before enabling FG
        Native.frameGenEngine(engine(c));   // GANUPI
        Native.frameGenSet(enabled, multiplier(c), target(c), flow(c));
    }
}
