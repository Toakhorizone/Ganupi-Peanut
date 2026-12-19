package dev.nxnative.android;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

/**
 * Whether this phone's CPU is of the Snapdragon 8 Elite's kind (8 Elite, 8 Elite Gen 5): one or two prime cores at the top clock and every other core a
 * performance core at 75 % of it or more, no small cores (8 Elite: 2 at 4.32 GHz + 6 at 3.53, 0.82; 8 Elite Gen 5: 2 at 4.6 + 6 at 3.62, 0.79). There
 * Use fast cores (Native.pinThreads) gives the replay thread and the game's main thread a prime core each and the rest the six others, so it is on by
 * default there (Prefs.pinThreads); a phone with small cores, or without clock data, keeps it off by default. No Android classes: the JVM test runs it.
 */
final class CpuClusters {
    private CpuClusters() {}

    /** A core below this share of the top clock is a small core (nxlaunch.c's pinThreads uses the same 3/4) */
    static final double MID = 0.75;

    /** The rule on the cores' top clocks in kHz (0 or less: not known) */
    static boolean primeAndMid(long[] maxKhz) {
        if (maxKhz == null || maxKhz.length < 3) return false;
        long top = 0;
        for (long f : maxKhz) { if (f <= 0) return false; top = Math.max(top, f); }
        int prime = 0;
        for (long f : maxKhz) {
            if (f == top) prime++;
            else if (f * 4 < top * 3) return false;   // a small core
        }
        return prime >= 1 && prime <= 2 && prime < maxKhz.length;
    }

    /** GANUPI: an ARM core of the small kind by its MIDR (implementer, part): Cortex-A32/A34/A35/A53/A55/A510/A520 and Qualcomm's Kryo Silver of the
     *  SDM8xx years. Those keep their low clock however high it is set, so the clock rule above misses them where they run near the big cores (a 2 x A76 at
     *  2.2 GHz and 6 x A55 at 2.0 has no core under 3/4 of the top). nxlaunch.c's pinThreads has the same list */
    static boolean little(int implementer, int part) {
        if (implementer == 0x41) return part == 0xd01 || part == 0xd02 || part == 0xd04 || part == 0xd03 || part == 0xd05 || part == 0xd46 || part == 0xd80;
        if (implementer == 0x51) return part == 0x801 || part == 0x803 || part == 0x805;
        return false;
    }

    /** GANUPI: the rule on the cores' kinds: every core known, small cores among them and four big ones or more. Use fast cores then keeps the game and the
     *  replay off the small cores (on by default: the small cores are where a frame's thread loses the most time) */
    static boolean bigAndLittle(int[] implementer, int[] part) {
        if (implementer == null || part == null || implementer.length != part.length || implementer.length < 3) return false;
        int small = 0, big = 0;
        for (int i = 0; i < part.length; i++) {
            if (implementer[i] <= 0 || part[i] <= 0) return false;
            if (little(implementer[i], part[i])) small++; else big++;
        }
        return small > 0 && big >= 4;   // two big cores would carry the replay, the encoder and every game thread: left to the player
    }

    /** GANUPI: /proc/cpuinfo's "CPU implementer" and "CPU part" per core, in its order ([0] implementers, [1] parts); empty when it has none */
    static int[][] kinds(String cpuinfo) {
        java.util.List<int[]> l = new java.util.ArrayList<>();
        int impl = -1;
        for (String line : cpuinfo.split("\n")) {
            int c = line.indexOf(':'); if (c < 0) continue;
            String k = line.substring(0, c).trim(), v = line.substring(c + 1).trim();
            try {
                if (k.equals("CPU implementer")) impl = Integer.decode(v);
                else if (k.equals("CPU part")) { l.add(new int[] {impl, Integer.decode(v)}); impl = -1; }
            } catch (NumberFormatException e) { l.add(new int[] {-1, -1}); }
        }
        int[][] r = new int[2][l.size()];
        for (int i = 0; i < l.size(); i++) { r[0][i] = l.get(i)[0]; r[1][i] = l.get(i)[1]; }
        return r;
    }

    private static volatile Boolean kinded;

    /** GANUPI: the kinds' rule on this device (every core must be online and listed), read once */
    static boolean bigAndLittle() {
        Boolean b = kinded;
        if (b == null) {
            boolean v = false;
            try {
                int[][] k = kinds(new String(Files.readAllBytes(new File("/proc/cpuinfo").toPath()), StandardCharsets.US_ASCII));
                v = k[1].length == Runtime.getRuntime().availableProcessors() && bigAndLittle(k[0], k[1]);
            } catch (Exception e) { v = false; }
            kinded = b = v;
        }
        return b;
    }

    /** GANUPI: Use fast cores' default (Prefs.pinThreads): the 8 Elite's kind, or any ARM CPU whose small cores are known by their kind */
    static boolean fastByDefault() { return primeAndMid() || bigAndLittle(); }

    private static volatile Boolean device;

    /** The rule on this device's cores (/sys/devices/system/cpu/cpu<n>/cpufreq/cpuinfo_max_freq), read once */
    static boolean primeAndMid() {
        Boolean b = device;
        if (b == null) {
            int n = Runtime.getRuntime().availableProcessors();
            long[] f = new long[n];
            for (int i = 0; i < n; i++) {
                try { f[i] = Long.parseLong(new String(Files.readAllBytes(new File("/sys/devices/system/cpu/cpu" + i + "/cpufreq/cpuinfo_max_freq").toPath()), StandardCharsets.US_ASCII).trim()); }
                catch (Exception e) { f[i] = 0; }
            }
            device = b = primeAndMid(f);
        }
        return b;
    }
}
