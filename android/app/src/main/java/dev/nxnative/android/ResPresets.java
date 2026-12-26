package dev.nxnative.android;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/**
 * Resolution presets (Game settings › Resolution, the in-game panel): one choice that sets the window (a graphics_scale row of the profile: DM_GRAPHICS_SCALE, DM_OPMODE)
 * and the 3D scene inside it (the game's own palette, or a RomFS overlay of it that the pack step made: DM_ROMFS_OVERLAY, SceneRes) together, labelled by what the player
 * gets. From the profile's res_preset rows (build.gradle presetsOf, Profile.presets; the first row is the default, today's start) with each window's scene_output row (the
 * upscaler output the palette scale multiplies: the scene is about that output times the scale, the scale being the target height over the output's height,
 * dm/tools/scene_res.py). Advanced (testers) keeps the two settings apart as before: Game resolution (Prefs.gameWindow) and 3D scene (Prefs.sceneRes).
 * A player who chose neither a preset nor Advanced gets the preset their older choices match (current), so an existing Game resolution or Scene resolution keeps working.
 * No Android classes: the JVM test runs it on the Mac.
 */
final class ResPresets {
    private ResPresets() {}

    /** The stored choice that keeps Game resolution and 3D scene apart (Advanced) */
    static final String ADVANCED = "advanced";
    /** How far a Scene resolution scale chosen before the presets may lie from a preset's to take it (same window, same mode) */
    static final double MATCH = 0.1;

    /** One res_preset row with its window's output */
    static final class Preset {
        final String id, label, window, mode;   // mode: "default" (the game's own palette), "floor" or "fixed"
        final int height, outW, outH;   // the scene's target height; the window's upscaler output (0 without a scene_output row)
        final boolean measured;   // the output (and so the scene size) was measured on a phone; else "about"

        Preset(String id, String label, String window, String mode, int height, int outW, int outH, boolean measured) {
            this.id = id; this.label = label; this.window = window; this.mode = mode; this.height = height; this.outW = outW; this.outH = outH; this.measured = measured;
        }

        /** Whether the preset draws its own scene (a floor or fixed overlay, named by its id in the pack's scene_res rows) rather than the game's own palette */
        boolean overlay() { return !mode.equals("default"); }

        /** The palette scale: the target height over the window's output height; 0 for the game's own palette */
        double scale() { return overlay() && outH > 0 ? (double) height / outH : 0; }

        /** The scene's size as the second line says it: "about 960x540" (open) or "960x540" (measured) */
        String sceneSize() { return (measured ? "" : "about ") + Math.round(outW * scale()) + "x" + height; }

        /** The second line: "window 1280x720 · 3D about 960x540" */
        String detail() {
            String w = window.equals("original") ? "the game's own" : window;
            String scene = !overlay() ? "the game's own dynamic resolution" : mode.equals("floor") ? "dynamic, at least " + sceneSize() : sceneSize();
            return "window " + w + " · 3D " + scene;
        }

        @Override public String toString() { return id + "|" + label + "|" + window + "|" + mode + "|" + height + "|" + outW + "|" + outH + "|" + (measured ? "measured" : "open"); }
    }

    /**
     * The profile's presets as build.gradle presetsOf writes them: "id|label|window|mode|height|outW|outH|measured or open", ';' between them (empty: the game has none).
     * A malformed row is skipped, and so is a floor or fixed row without an output (no scale to give it)
     */
    static List<Preset> parse(String text) {
        if (text == null || text.trim().isEmpty()) return Collections.emptyList();
        List<Preset> out = new ArrayList<>();
        for (String r : text.split(";")) {
            String[] f = r.trim().split("\\|", -1);
            if (f.length < 8 || !f[0].trim().matches("[A-Za-z0-9_-]+") || f[2].trim().isEmpty()) continue;
            String mode = f[3].trim();
            if (!mode.equals("default") && !mode.equals("floor") && !mode.equals("fixed")) continue;
            int h, w, oh;
            try { h = Integer.parseInt(f[4].trim()); w = Integer.parseInt(f[5].trim()); oh = Integer.parseInt(f[6].trim()); } catch (NumberFormatException e) { continue; }
            if (!mode.equals("default") && (h <= 0 || w <= 0 || oh <= 0 || h > oh)) continue;
            String id = f[0].trim();
            out.add(new Preset(id, f[1].trim().isEmpty() ? id : f[1].trim(), f[2].trim(), mode, h, w, oh, f[7].trim().equals("measured")));
        }
        return Collections.unmodifiableList(out);
    }

    /** A profile's presets (Profile.presets); empty without the profile */
    static List<Preset> presets(Profile p) { return p == null ? Collections.emptyList() : parse(p.presets); }

    /** The subtitle of the Resolution setting, the same in Game settings and the in-game panel: what it sets, and when each part applies */
    static final String NOTE = "The size the game draws at, not the size of your screen: that is Output resolution. Window is the whole picture with its menus, 3D is the scene in it; lower is faster and softer. In a running game the window changes at once, the 3D picture the next time the game starts.";

    /** GANUPI: the row of a game that has a Resolution without presets (owner 2026-12-22: is it the game's size or the screen's?) */
    static final String GAME_NOTE = "The size the game draws at, not the size of your screen: that is Output resolution. Higher is sharper and heavier.";

    /** One choice as both lists show it: "Quality (game default, recommended for this phone)" over its second line */
    static String itemText(Preset p, boolean dflt, boolean recommended) {
        String tag = recommended ? " (recommended)" : dflt ? " (the game's own)" : "";
        return p.label + tag + "\n" + p.detail();
    }

    /**
     * A stored choice that the profile no longer offers, mapped to the preset it was replaced by (Profile.presetFrom, game.tsv res_preset_from: "old=new;old=new"): the stored value
     * itself for Advanced, "", a preset the profile has, or an id without a row
     */
    static String mapStored(List<Preset> ps, String from, String stored) {
        if (stored == null || stored.isEmpty() || ADVANCED.equals(stored) || of(ps, stored) != null || from == null) return stored;
        for (String r : from.split(";")) {
            int eq = r.indexOf('=');
            if (eq > 0 && r.substring(0, eq).trim().equals(stored) && of(ps, r.substring(eq + 1).trim()) != null) return r.substring(eq + 1).trim();
        }
        return stored;
    }

    /** The preset of an id; null for Advanced, "" or an id the profile no longer has */
    static Preset of(List<Preset> ps, String id) {
        if (ps == null || id == null) return null;
        for (Preset p : ps) if (p.id.equals(id)) return p;
        return null;
    }

    /**
     * The choice in force: a stored preset id or Advanced as stored; else (nothing stored, or an id the profile no longer has) the default preset when the player made no
     * older choice (legacy false), or the preset that the older choices match: the same window row (Profile.windowRow) and the game's own palette, or a Scene resolution
     * choice of the same mode whose scale lies within MATCH of the preset's (the nearest); Advanced when none matches, so the older choices apply as they are.
     * Without a Scene resolution choice a preset with its scene fixed at exactly the set size comes first; a profile with fixed presets alone takes the largest that is not above it (GANUPI).
     * legacyWindow: Prefs.gameWindow (the game's own choice, else the default); legacyScene: Prefs.sceneRes ("" for the game's own palette); scenes: the profile's
     * scene_scale rows (SceneRes.presets). → a preset id or ADVANCED; "" for a game without presets
     */
    static String current(List<Preset> ps, Profile prof, List<SceneRes.Preset> scenes, String stored, boolean legacy, String legacyWindow, String legacyScene) {
        if (ps == null || ps.isEmpty()) return "";
        if (ADVANCED.equals(stored)) return ADVANCED;
        if (of(ps, stored) != null) return stored;
        if (!legacy) return ps.get(0).id;
        String row = prof != null ? prof.windowRow(legacyWindow) : legacyWindow;
        SceneRes.Preset sc = legacyScene == null || legacyScene.isEmpty() ? null : SceneRes.of(scenes, legacyScene);
        if (sc == null && legacyScene != null && !legacyScene.isEmpty()) return ADVANCED;   // a scene choice the profile no longer has: as before (SceneRes.note says so at start)
        // GANUPI: Game resolution is the size the game draws at (GAME_NOTE), so a set size takes the preset whose 3D scene is fixed at that size. As a window alone it left the
        // scene to the game's own controller, which went down to 569x320 with 1280x720 set
        if (sc == null) for (Preset p : ps) if (p.measured && p.mode.equals("fixed") && p.sceneSize().equals(legacyWindow)) return p.id;
        // GANUPI: a profile whose every preset is fixed (Ocarina of Time since 2026-12-25) has a scene for any set size: the largest that is not above it, else its smallest.
        // With the game's own palette as the 1920x1080 choice its controller held the scene at 854x480: softer than 1280x720 set, whatever the Upscaler
        if (sc == null) { Preset p = fixedFor(ps, legacyWindow); if (p != null) return p.id; }
        Preset best = null;
        double bestD = Double.MAX_VALUE;
        for (Preset p : ps) {
            String pr = prof != null ? prof.windowRow(p.window) : p.window;
            if (row == null || !row.equals(pr)) continue;
            if (sc == null) { if (!p.overlay()) return p.id; continue; }
            if (!p.overlay() || !p.mode.equals(sc.mode) || Double.isNaN(sc.scale)) continue;
            double d = Math.abs(p.scale() - sc.scale);
            if (d <= MATCH + 1e-9 && d < bestD) { best = p; bestD = d; }
        }
        return best != null ? best.id : ADVANCED;
    }

    /** GANUPI: for a profile with fixed presets alone, the one a set size ("1920x1080"; "original": the largest) takes; null for a profile with any other preset */
    private static Preset fixedFor(List<Preset> ps, String size) {
        int h = Integer.MAX_VALUE;
        if (size != null && size.matches("[0-9]+x[0-9]{1,5}")) h = Integer.parseInt(size.substring(size.indexOf('x') + 1));
        Preset fit = null, least = null;
        for (Preset p : ps) {
            if (!p.mode.equals("fixed")) return null;
            if (p.height <= h && (fit == null || p.height > fit.height)) fit = p;
            if (least == null || p.height < least.height) least = p;
        }
        return fit != null ? fit : least;
    }

    /**
     * GANUPI: the overlay to start with when the pack may not have the wanted one (made before the preset): the name itself when the pack has it or it is no fixed preset, else the
     * largest fixed preset of the same window that the pack has, so the game does not lower its scene by itself until the pack is prepared again; the name when there is none
     */
    static String sceneInPack(List<Preset> ps, String name, java.util.function.Predicate<String> has) {
        Preset want = of(ps, name), best = null;
        if (want == null || !want.mode.equals("fixed") || has.test(name)) return name;
        for (Preset p : ps) if (p.mode.equals("fixed") && p.window.equals(want.window) && has.test(p.id) && (best == null || p.height > best.height)) best = p;
        return best != null ? best.id : name;
    }

    /** The window a choice starts the game with: the preset's, else (Advanced) Game resolution's (legacyWindow) */
    static String window(List<Preset> ps, String choice, String legacyWindow) {
        Preset p = of(ps, choice);
        return p != null ? p.window : legacyWindow;
    }

    /** The scene overlay a choice starts the game with, by its name in the pack's scene_res rows: the preset's id for a preset with its own scene, "" for the game's own palette; Advanced: Scene resolution's (legacyScene) */
    static String scene(List<Preset> ps, String choice, String legacyScene) {
        Preset p = of(ps, choice);
        if (p != null) return p.overlay() ? p.id : "";
        return ADVANCED.equals(choice) && legacyScene != null ? legacyScene : "";
    }

    /** The choice's label in Game settings: "Balanced · window 1920x1080 · 3D dynamic, at least about 1280x720", or "Advanced" */
    static String label(List<Preset> ps, String choice) {
        Preset p = of(ps, choice);
        return p != null ? p.label + " · " + p.detail() : "Advanced";
    }
}
