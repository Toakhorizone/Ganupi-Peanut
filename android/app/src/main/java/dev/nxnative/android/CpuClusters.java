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
