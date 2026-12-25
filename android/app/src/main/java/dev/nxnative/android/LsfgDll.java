// SPDX-License-Identifier: GPL-3.0-or-later
package dev.nxnative.android;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;

/**
 * GANUPI: whether a Lossless.dll holds shaders this app can run. Lossless Scaling 3.2.2 has its frame generation shaders as DirectX code and as SPIR-V; 3.3.0 has the DirectX code
 * alone, which Vulkan cannot take (the shaders the app uses are the same in both). The host reads exactly the ones it needs (dm/gfx/vk_android/lsfg/lsfg_dll.c); this
 * only counts SPIR-V headers, so that the launcher passes over a file without them. No Android classes: LauncherJvmTest runs it
 */
final class LsfgDll {
    private LsfgDll() {}

    static final int OK = 0, NOT_DLL = 1, NO_SPIRV = 2;
    /** The host needs 25 of them */
    static final int NEEDED = 25;
    static final String WHY_NO_SPIRV = "this version (3.3.0 or later) has no shaders Android can run. Use the Lossless.dll of Lossless Scaling 3.2.2: its frames are the same";

    private static final java.util.Map<String, Integer> seen = new java.util.HashMap<>();

    /** OK, NOT_DLL (or unreadable) or NO_SPIRV. The answers are kept until a file changes: a DLL is 6 to 8 MB */
    static synchronized int check(File f) {
        if (!f.isFile() || f.length() < 100_000) return NOT_DLL;
        String k = f.getPath() + ' ' + f.length() + ' ' + f.lastModified();
        Integer was = seen.get(k);
        if (was != null) return was;
        int r;
        try (InputStream in = new FileInputStream(f)) { r = scan(in); } catch (IOException | SecurityException e) { return NOT_DLL; }
        seen.put(k, r);
        return r;
    }

    /** SPIR-V modules start with 0x07230203 and a version 1.0 to 1.6, on a multiple of 4 bytes */
    static int scan(InputStream in) throws IOException {
        byte[] b = new byte[1 << 16];
        int have = 0, n, found = 0;
        boolean first = true;
        while ((n = in.read(b, have, b.length - have)) > 0) {
            have += n;
            if (first) {
                if (have < 8) continue;
                if (b[0] != 'M' || b[1] != 'Z') return NOT_DLL;
                first = false;
            }
            int o = 0;
            for (; o + 8 <= have; o += 4)
                if (b[o] == 3 && b[o + 1] == 2 && b[o + 2] == 0x23 && b[o + 3] == 7 && b[o + 4] == 0 && b[o + 5] >= 0 && b[o + 5] <= 6 && b[o + 6] == 1 && b[o + 7] == 0 && ++found >= NEEDED) return OK;
            System.arraycopy(b, o, b, 0, have - o);
            have -= o;
        }
        return first ? NOT_DLL : NO_SPIRV;
    }
}
