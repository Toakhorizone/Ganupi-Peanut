package dev.nxnative.android;
// GANUPI: new file. A 32-bit game, which no version of the app can run, told apart from a game the app has no profile for yet.

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;

/**
 * Whether a game is a 32-bit ARM program: the app runs a game's own code on the processor as it is, which works with 64-bit games only. The game says it itself,
 * in its main.npdm: the META flags byte (+0xC) has bit 0, "64-bit instructions", clear (scripts/build_ipa_from_nsp.py stops at the same byte). An update can change
 * it (a 32-bit 1.0.0 with a 64-bit update exists), so the newest program in the game files counts. No Android classes: NupIconJvmTest runs it.
 */
public final class Bits32 {
    private Bits32() {}

    /** Its state in the lists and on its cover, in place of "Not Supported Yet" */
    public static final String STATE = "32-bit, cannot run";

    /** Why, in the player's words: the game's page */
    public static String why(String name) {
        return name + " is a 32-bit game. Ganupi runs 64-bit games only, so a newer version of the app will not add it.";
    }

    /** Whether the program these game files would run (a .nup's or a dump folder's: the newest update's, else the base's) is 32-bit; false when it cannot be told */
    public static boolean of(File game) {
        try {
            byte[] b;
            if (Nup.isNup(game)) {
                Nup n = Nup.open(game);
                Nup.Pkg p = n.newest();
                Nup.Node f = p == null ? null : n.lookup(p, "exefs/main.npdm");
                if (f == null || f.dir) return false;
                b = n.read(f, -1);
            } else {
                long v = DumpLayout.newest(game);
                File u = v > 0 ? new File(DumpLayout.dir(game, v), "exefs/main.npdm") : null;
                File f = u != null && u.isFile() ? u : Pack.npdmOf(game);
                if (f == null || f.length() > 1 << 20) return false;
                b = Files.readAllBytes(f.toPath());
            }
            return b.length >= 0x80 && b[0] == 'M' && b[1] == 'E' && b[2] == 'T' && b[3] == 'A' && (b[0xC] & 1) == 0;
        } catch (IOException | RuntimeException e) { return false; }
    }
}
