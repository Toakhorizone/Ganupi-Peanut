package dev.peanuts.ui;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/**
 * The eleven sections of Settings (in place of one long page), as data: each section's label, icon,
 * line under its title and groups, and in each group the rows by their title as Settings builds them (upstream's MainActivity.buildSettings and
 * LibrarySettings.add), each with the Peanuts icon of its tile. SettingsPage puts the rows Settings built into these places. A row this table does not
 * know (upstream added one) goes to the section of the heading it was built under, in a group "More", so nothing is lost after an update.
 * Plain Java, no Android: peanuts/tests/test_settings_sections.py runs SettingsSectionsJvmTest on it.
 */
public final class SettingsSections {
    private SettingsSections() {}

    /** A row: its title as Settings builds it, and its tile's icon (a pi_* drawable's name) */
    public static final class Row {
        public final String title, icon;
        Row(String title, String icon) { this.title = title; this.icon = icon; }
    }

    /** A group of rows under its label, in one card */
    public static final class Group {
        public final String label;
        public final List<Row> rows;
        Group(String label, Row... rows) { this.label = label; this.rows = Collections.unmodifiableList(java.util.Arrays.asList(rows)); }
    }

    /** A section: a page of its own, an entry of the sidebar, a tablet's tile or a phone's card of it */
    public static final class Section {
        public final String key, label, icon, line;
        public final List<Group> groups;
        Section(String key, String label, String icon, String line, Group... groups) {
            this.key = key; this.label = label; this.icon = icon; this.line = line;
            this.groups = Collections.unmodifiableList(java.util.Arrays.asList(groups));
        }
    }

    /** Where a row goes: its section and its group's label ("More" for a row the table does not know) */
    public static final class Place {
        public final Section section;
        public final String group;
        public final String icon;   // the tile's icon, null when the table does not know the row
        Place(Section s, String group, String icon) { section = s; this.group = group; this.icon = icon; }
        @Override public String toString() { return section.key + "/" + group; }
    }

    /** GANUPI: sections Settings does not show (their rows are still made, so their defaults hold): Developer, for testing and adb only */
    public static boolean hidden(Section s) { return s != null && "developer".equals(s.key); }

    /**
     * GANUPI: the section whose page this one's page goes under, with no entry of its own in the sections (owner 2026-12-21: Users with Console, Screens
     * with Graphics); null for a section with its own entry. Its rows keep their places, so search and the control interface still find them
     */
    public static String foldedInto(Section s) {
        if (s == null) return null;
        if (s.key.equals("users")) return "console";
        if (s.key.equals("screens")) return "graphics";
        return null;
    }

    /** GANUPI: whether the section has an entry of its own in the sidebar, the hub and the sections list */
    public static boolean listed(Section s) { return !hidden(s) && foldedInto(s) == null; }

    public static final String MORE = "More";
    private static final String DEFAULTS = "For every game. A game's own settings come first.";

    private static Row r(String title, String icon) { return new Row(title, icon); }

    public static final List<Section> ALL = Collections.unmodifiableList(java.util.Arrays.asList(
            // GANUPI: Library and Build in one section (owner 2026-12-21: "library dijadikan satu dengan built"): the games and their builds, the folders,
            // when builds run, the space and the play time. Frontend pictures, Frontend folder, Ignore PCs, Overnight and Build kits are gone ("fitur yang
            // tidak terpakai dihapus saja")
            new Section("library", "Library", "library", "Your games and their builds, where the app finds them, when builds run, the space they take and the time you played.",
                    new Group("Games", r("Your games", "library"), r("Add game", "add"), r("Rescan", "search")),   // the game list (SettingsGames), GANUPI: or the build queue (its Queue)
                    new Group("Folders", r("Game folder", "folder-games"), r("Update and DLC folder", "addons"), r("Saves folder", "folder-saves"), r("Build folder", "folder-build"), r("Add folder", "add"),
                            r("Folders", "folder")),
                    new Group("Builds", r("Load NSP / XCI directly", "storage"), r("Only while charging", "battery"), r("Keep the screen on while preparing", "awake")),
                    new Group("Space", r("Storage", "storage"), r("Free up space", "trash")),
                    new Group("Play time", r("Played", "clock"))),
            // GANUPI: every game's mods and cheats in one place (owner 2026-12-22); its page is ModManager's own: no rows of Settings
            new Section("mods", "Mod Manager", "mods", "The mods and cheats of all your games in one place. A game's own page shows only its own."),
            new Section("console", "Console", "console", "What games find on a console of their own: its keys, its firmware, its language and its clock.",
                    new Group("Keys and firmware", r("Keys", "key"), r("Firmware", "firmware")),
                    new Group("Language", r("Console language", "language")),
                    new Group("Clock", r("Time of day", "clock"))),
            new Section("graphics", "Graphics", "driver", DEFAULTS,
                    new Group("Driver", r("GPU driver", "driver")),
                    // GANUPI: in a game's Graphics order (GameAreas): Picture preset and Display as there; Dynamic resolution under Speed
                    new Group("Picture", r("Resolution", "resolution"), r("Picture preset", "upscale"), r("Console mode", "docked"), r("Resolution scale", "scale"), r("Upscaler", "upscale"),
                            r("Output resolution", "upscale"), r("FSR sharpness", "contrast"), r("Display", "display"), r("CRT filter", "crt"), r("CRT filter on the bottom screen", "crt")),
                    new Group("Speed", r("Frame rate cap", "gauge"), r("Dynamic resolution", "dynamic"), r("Frame generation", "frame-gen"), r("Use fast cores", "cores"), r("Overlay", "list"))),
            new Section("controls", "Controls", "controller", DEFAULTS,
                    new Group("Controllers", r("Controllers", "controller")),
                    new Group("Touch", r("On-screen controller", "touch-controls")),
                    new Group("In game", r("Controller: in-game panel", "controller"), r("Button icons in games", "controller"), r("Quick menu button", "menu"))),
            // Screens: a device without a second screen builds no row of Second screen (LibrarySettings), so the group is not there (ScreensCard names its rows)
            new Section("screens", "Screens", "companion", "What each screen shows, where the companion goes, and when the screen stays on.",
                    new Group("Second screen", r("Bottom screen", "companion"), r("Games without a companion", "screens-cover"), r("Swap screens", "swap-off"),
                            r("Match main screen brightness", "sun")),
                    new Group("Companion", r("Companion beside the game", "beside"), r("Companion on a TV", "tv-companion"), r("Dual-screen companions", "companion")),
                    new Group("TV", r("TV and monitors", "tv")),
                    new Group("Display", r("Screen rotation", "screen-landscape"))),
            new Section("users", "Users", "user", "Who plays, and the Miis and amiibo games can use.",
                    new Group("Users", r("Users", "user")),
                    new Group("Miis", r("Miis", "mii")),
                    new Group("amiibo", r("amiibo", "amiibo"), r("amiibo pictures", "amiibo"))),
            new Section("app", "App", "settings", "How the app looks and feels, its pop-ups, its in-game panel, and its updates.",
                    new Group("Look", r("Home view", "library"), r("Theme", "contrast")),
                    new Group("Feel", r("Haptics", "haptics"), r("Motion", "motion"), r("Sounds", "sound")),
                    new Group("Pop-ups", r("Pop-ups", "info"), r("Place in games", "aim"), r("Pop-up time", "clock"), r("Pop-up size", "scale"),
                            r("Pop-ups at once", "layers"), r("Pop-up sound", "sound")),
                    new Group("In-game panel", r("Mods tab", "mods")),
                    new Group("Updates", r("App update", "download"), r("Check for updates", "update"), r("Changelog", "log"), r("Beta updates", "update"), r("Mod kits", "kit")),
                    new Group("Extras", r("Smooth Experience", "peanut"), r("Preparing graphics notice", "hourglass"),
                            r("Graphics driver notice", "driver"), r("Play with other apps' sound", "audio"))),
            new Section("developer", "Developer", "developer", "For testing and for adb. Leave these as they are unless you were asked to change one.",
                    new Group("Testing", r("Advanced", "settings"), r("Tester settings", "flask"), r("ADB control (debug)", "usb"), r("Developer view", "terminal"))),
            // GANUPI: Help is part of About (owner 2026-12-21): the app, then its checks, answers and log; the section is named About
            new Section("about", "About", "star", "The app, the people who made it, checks for this device, the log and answers to common questions.",
                    new Group("Checks", r("Readiness check", "check"), r("Graphics self-test", "self-test")),
                    new Group("Questions and logs", r("Questions and answers", "question"), r("Share log", "share")))));

    /** What each section holds, in a few words: a tablet's tile of it (SettingsPage's hub) */
    private static final String[][] SUMMARY = {
            {"library", "Your games and their builds, folders, saves, space and play time"}, {"mods", "Every game's mods and cheats: turn on or off, add and delete"}, {"console", "Keys, firmware, language, the clock, users, Miis and amiibo"},
            {"graphics", "GPU driver, picture, speed, the companion, a TV and rotation"}, {"controls", "Buttons, touch controls and the controller"},
            {"screens", "Both screens, the companion, a TV and rotation"}, {"users", "Users, Miis and amiibo"},
            {"app", "Home view, theme, haptics, motion, sounds, pop-ups, the in-game panel, updates, Smooth Experience and other apps' sound"},
            {"developer", "Advanced, tester settings, adb and Developer view"},
            {"about", "The app, credits and licenses, checks for this device, the log and answers"}};

    /** A section's few words of what it holds; its line when there are none. Screens' on a device without a second screen speaks of one screen */
    public static String summary(Section s, DeviceScreens.Kind kind) {
        if (s.key.equals("screens") && kind != DeviceScreens.Kind.TWO_SCREENS) return "The companion beside the game, a TV and rotation";
        for (String[] x : SUMMARY) if (x[0].equals(s.key)) return x[1];
        return s.line;
    }

    /** A section's icon on this device: Screens shows this kind of device (two screens, a phone, a tablet, a foldable, a handheld) */
    public static String icon(Section s, DeviceScreens.Kind kind) {
        return s.key.equals("screens") ? kind.icon : s.icon;
    }

    /** The rows whose values a phone's card of a section shows (SettingsPage's overview), each as its row's title then the word it is shown under */
    private static final String[][] GLANCE = {
            {"library", "Played", "Played"}, {"graphics", "GPU driver", "Driver", "Frame rate cap", "Frame rate"},
            {"screens", "Bottom screen", "Bottom screen"}, {"app", "Theme", "Theme", "Home view", "Home"}};

    /** A longer value is a sentence about its row (what it does, what to pick), not what it is set to */
    static final int GLANCE_LONGEST = 26;

    /**
     * What a phone's card of the section says it is set to: [word, value] for each of its GLANCE rows whose value (by the row's title, null for a row that
     * shows none) is short enough to read at a glance. Empty: the card says brief(s)
     */
    public static List<String[]> glance(Section s, java.util.function.Function<String, CharSequence> value) {
        List<String[]> out = new ArrayList<>();
        for (String[] g : GLANCE) {
            if (!g[0].equals(s.key)) continue;
            for (int i = 1; i + 1 < g.length; i += 2) {
                CharSequence v = shorten(g[i], value.apply(g[i]));
                if (v != null && v.length() > 0 && v.length() <= GLANCE_LONGEST) out.add(new String[] {g[i + 1], v.toString()});
            }
        }
        return out;
    }

    /**
     * A row's value as its card shows it: Played the time alone ("12 h 40 min", not "12 h 40 min across 10 games"), GPU driver its name without the Vulkan
     * version in brackets, cut to fit when the name is still long; the page itself keeps the full value. Other values as they are
     */
    static CharSequence shorten(String title, CharSequence v) {
        if (v == null) return null;
        String t = v.toString();
        if (title.equals("Played")) {
            int at = t.indexOf(" across ");
            return at > 0 ? t.substring(0, at) : t;
        }
        if (title.equals("GPU driver")) {
            int at = t.indexOf(" (");
            if (at > 0 && t.endsWith(")")) t = t.substring(0, at);
            return t.length() > GLANCE_LONGEST ? t.substring(0, GLANCE_LONGEST - 1).trim() + "\u2026" : t;
        }
        return v;
    }

    /** What each section holds in the fewest words: a phone's card of it when it has no value to show */
    private static final String[][] BRIEF = {
            {"library", "Games, builds and space"}, {"mods", "Every game's mods and cheats"}, {"console", "Keys, firmware and the clock"}, {"graphics", "Driver, picture and speed"},
            {"controls", "Buttons, touch and controller"}, {"screens", "Companion, TV and rotation"}, {"users", "Users, Miis and amiibo"},
            {"app", "Look, feel and updates"}, {"developer", "Advanced and testing"},
            {"about", "Version, checks and help"}};

    public static String brief(Section s) {
        for (String[] x : BRIEF) if (x[0].equals(s.key)) return x[1];
        return s.line;
    }

    /**
     * The rows whose icon shows what they are set to now: the row's title, then pairs of how its value line starts (a whole word or more) and the icon
     * for it. A row with a switch has the pairs "on" and "off" instead. A value that starts otherwise (upstream changed its text) keeps the table's icon
     */
    static final String[][] BY_VALUE = {
            {"Bottom screen", "On", "companion", "Off", "screens-android"},
            {"Games without a companion", "The game's cover", "screens-cover", "Stats", "gauge", "Android's", "screens-android", "Needs", "screens-android"},
            {"Swap screens", "On", "swap-on", "Off", "swap-off"},
            {"Companion beside the game", "on", "beside", "off", "screen-landscape"},
            {"Companion on a TV", "on", "tv-companion", "off", "tv"},
            {"Screen rotation", "Landscape", "screen-landscape", "Reverse", "screen-landscape-reverse"},   // GANUPI: always landscape, no Automatic
            {"Keep the screen on while preparing", "on", "awake", "off", "sleep"},
            {"Console mode", "Docked", "docked", "Handheld", "console"}};

    /** Whether the row's icon follows its value (BY_VALUE) */
    public static boolean followsValue(String title) {
        for (String[] r : BY_VALUE) if (r[0].equals(title)) return true;
        return false;
    }

    /**
     * The icon of a row's tile as it is set now: from its value line, or from its switch (on: null when it has none); otherwise the table's icon (the
     * place's), null for a row the table does not know
     */
    public static String icon(Place p, String title, CharSequence value, Boolean on) {
        for (String[] r : BY_VALUE) {
            if (!r[0].equals(title)) continue;
            String now = on != null ? (on ? "on" : "off") : value == null ? "" : value.toString();
            for (int i = 1; i + 1 < r.length; i += 2) if (startsWord(now, r[i])) return r[i + 1];
        }
        return p == null ? null : p.icon;
    }

    private static boolean startsWord(String s, String start) {
        return s.startsWith(start) && (s.length() == start.length() || !Character.isLetter(s.charAt(start.length())));
    }

    /** Upstream's headings of the one long page, and the section their rows belong to now (for a row the table does not know, and for Ctl's old names) */
    private static final String[][] HEADINGS = {
            {"Library", "library"}, {"Updates", "app"}, {"Display", "screens"}, {"Controls", "controls"}, {"Performance and picture", "graphics"},
            {"Game defaults", "graphics"}, {"System", "console"}, {"Help", "about"}, {"About", "about"}};

    public static Section section(String key) {
        for (Section s : ALL) if (s.key.equals(key)) return s;
        return null;
    }

    /** Where a row of this title goes; heading is the label it was built under on the long page (null: none, the first card) */
    public static Place place(String title, String heading) {
        for (Section s : ALL) for (Group g : s.groups) for (Row r : g.rows) if (r.title.equals(title)) return new Place(s, g.label, r.icon);
        return new Place(ofHeading(heading), MORE, null);
    }

    /** The section of one of upstream's headings; App for one this table does not know */
    static Section ofHeading(String heading) {
        if (heading != null) for (String[] h : HEADINGS) if (h[0].equalsIgnoreCase(heading.trim())) return section(h[1]);
        return section("app");
    }

    /** The place a name points at, for the control interface (`nav to=settings section=...`): a section's label or key, a group's label, or one of the
     *  long page's old headings (its section). Null when it is none of these */
    public static Place find(String name) {
        if (name == null) return null;
        String n = name.trim();
        for (Section s : ALL) if (s.label.equalsIgnoreCase(n) || s.key.equalsIgnoreCase(n)) return new Place(s, null, s.icon);
        for (Section s : ALL) for (Group g : s.groups) if (g.label.equalsIgnoreCase(n)) return new Place(s, g.label, s.icon);
        for (String[] h : HEADINGS) if (h[0].equalsIgnoreCase(n)) return new Place(section(h[1]), null, null);
        return null;
    }

    /** Every name find() takes, for the control interface's error line */
    public static List<String> names() {
        List<String> out = new ArrayList<>();
        for (Section s : ALL) out.add(s.label);
        return out;
    }

    /** The group order of a section, with "More" last for rows the table does not know */
    public static List<String> groupOrder(Section s) {
        List<String> out = new ArrayList<>();
        for (Group g : s.groups) out.add(g.label);
        out.add(MORE);
        return out;
    }

    /** The position of a row in its group (the table's order; a row it does not know after the others, in the order it was built) */
    public static int order(Section s, String group, String title) {
        for (Group g : s.groups) if (g.label.equals(group)) for (int i = 0; i < g.rows.size(); i++) if (g.rows.get(i).title.equals(title)) return i;
        return Integer.MAX_VALUE;
    }
}
