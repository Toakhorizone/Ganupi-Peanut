// PEANUTS: CpuClusters on the JVM; prints "ok <n>" or exits 1 naming the first case that differs
package dev.nxnative.android;

/** Which CPUs take Use fast cores by default: one or two prime cores and no small cores */
public final class CpuClustersJvmTest {
    static int n;

    static void check(String what, Object got, Object want) {
        n++;
        if (!String.valueOf(got).equals(String.valueOf(want))) { System.out.println(what + ": got " + got + ", want " + want); System.exit(1); }
    }

    static long[] cores(long... khz) { return khz; }

    public static void main(String[] args) {
        check("8 Elite: 6 at 3.53 GHz, 2 at 4.32", CpuClusters.primeAndMid(cores(3532800, 3532800, 3532800, 3532800, 3532800, 3532800, 4320000, 4320000)), true);
        check("8 Elite Gen 5: 6 at 3.62 GHz, 2 at 4.61", CpuClusters.primeAndMid(cores(3624000, 3624000, 3624000, 3624000, 3624000, 3624000, 4608000, 4608000)), true);
        check("8 Gen 2: small cores at 2.0 of 3.19", CpuClusters.primeAndMid(cores(2016000, 2016000, 2016000, 2803200, 2803200, 2803200, 2803200, 3187200)), false);
        check("8 Gen 3: small cores", CpuClusters.primeAndMid(cores(2265600, 2265600, 3148800, 3148800, 3148800, 2956800, 2956800, 3302400)), false);
        check("every core alike: nothing to separate", CpuClusters.primeAndMid(cores(3000000, 3000000, 3000000, 3000000)), false);
        check("four at the top: not the 8 Elite's kind", CpuClusters.primeAndMid(cores(3500000, 3500000, 3500000, 3500000, 4300000, 4300000, 4300000, 4300000)), false);
        check("a clock not read", CpuClusters.primeAndMid(cores(3532800, 0, 3532800, 4320000)), false);
        check("none", CpuClusters.primeAndMid(new long[0]), false);
        check("null", CpuClusters.primeAndMid(null), false);
        int[] arm = {0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41};
        check("8 Gen 3: 2 x A520, 5 x A720, X4", CpuClusters.bigAndLittle(arm, new int[] {0xd80, 0xd80, 0xd81, 0xd81, 0xd81, 0xd81, 0xd81, 0xd82}), true);
        check("Helio G99: 6 x A55, 2 x A76 (two big)", CpuClusters.bigAndLittle(arm, new int[] {0xd05, 0xd05, 0xd05, 0xd05, 0xd05, 0xd05, 0xd0b, 0xd0b}), false);
        check("SD 870: 4 x A55, 4 x A77", CpuClusters.bigAndLittle(arm, new int[] {0xd05, 0xd05, 0xd05, 0xd05, 0xd0d, 0xd0d, 0xd0d, 0xd0d}), true);
        check("8 Elite: Oryon only, no small cores", CpuClusters.bigAndLittle(new int[] {0x51, 0x51, 0x51, 0x51, 0x51, 0x51, 0x51, 0x51}, new int[] {1, 1, 1, 1, 1, 1, 1, 1}), false);
        check("SD 845: Kryo 385 Silver and Gold", CpuClusters.bigAndLittle(new int[] {0x51, 0x51, 0x51, 0x51, 0x51, 0x51, 0x51, 0x51}, new int[] {0x803, 0x803, 0x803, 0x803, 0x802, 0x802, 0x802, 0x802}), true);
        check("a part not read", CpuClusters.bigAndLittle(arm, new int[] {0xd05, -1, 0xd05, 0xd05, 0xd41, 0xd41, 0xd41, 0xd41}), false);
        int[][] k = CpuClusters.kinds("processor\t: 0\nCPU implementer\t: 0x41\nCPU part\t: 0xd80\n\nprocessor\t: 1\nCPU implementer\t: 0x41\nCPU part\t: 0xd82\n");
        check("cpuinfo read", k[0][0] + "," + k[1][0] + "," + k[1][1], "65,3456,3458");
        System.out.println("ok " + n);
    }
}
