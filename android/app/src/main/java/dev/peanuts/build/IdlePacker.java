package dev.peanuts.build;

import android.app.ActivityManager;
import android.content.Context;
import android.os.Handler;
import android.os.Process;
import android.util.Log;

import java.util.List;

/**
 * Ends the packer's process (":pack") when a game starts and nothing is being built. After a build Android keeps that process cached with everything the shader
 * translator allocated: 910 MB after Ocarina of Time's 42,848 shaders (Lenovo TB323FU, 2026-12-22), while the game that starts next is what needs the memory.
 * Only a cached process is ended, which Android may do itself at any moment: one that builds holds a foreground service and is never cached.
 */
public final class IdlePacker {
    private static final long FIRST_MS = 3000, AGAIN_MS = 10_000;   // the launcher's screen stays bound to the packer until it has stopped
    private static final int TRIES = 4;

    private IdlePacker() {}

    /** Looks a few seconds after the game's start, and a few times more while the launcher still holds the packer. h: the game screen's handler, cleared when it ends */
    public static void endSoon(Handler h, Context c) { look(h, c.getApplicationContext(), TRIES, FIRST_MS); }

    private static void look(Handler h, Context c, int tries, long wait) {
        h.postDelayed(() -> { if (!end(c) && tries > 1) look(h, c, tries - 1, AGAIN_MS); }, wait);
    }

    /** true when there is nothing left to do: no packer process, or its cached one ended */
    private static boolean end(Context c) {
        try {
            ActivityManager am = c.getSystemService(ActivityManager.class);
            List<ActivityManager.RunningAppProcessInfo> l = am == null ? null : am.getRunningAppProcesses();
            if (l == null) return true;
            String want = c.getPackageName() + ":pack";
            for (ActivityManager.RunningAppProcessInfo p : l) {
                if (!want.equals(p.processName)) continue;
                if (p.importance < ActivityManager.RunningAppProcessInfo.IMPORTANCE_CACHED) return false;
                Process.killProcess(p.pid);
                Log.i("Peanuts", "the idle packer's process " + p.pid + " ended: its memory goes to the game");
            }
        } catch (RuntimeException e) { Log.w("Peanuts", "idle packer: " + e); }
        return true;
    }
}
