package dev.nxnative.android;

import android.app.Application;

/** Runs first in every process of the app (the launcher, :game, :pack, :readiness, :selftest): a .nup picked in place opens there as any .nup (PickedNup) */
public final class NxApp extends Application {
    @Override public void onCreate() {
        super.onCreate();
        dev.peanuts.ui.PeanutArt.attach(this);   // GANUPI: the logo PeanutArt draws
        PathUtil.app = this;   // a picked folder on an SD card or USB drive: its mount from StorageManager (PathUtil.listedMount)
        PickedNup.install(this);
        dev.peanuts.ui.AppScreens.install(this);   // PEANUTS: the app's pages in other processes keep the second display's page (dev.peanuts.ui.AppScreens)
        dev.peanuts.build.Kits.attach(this);   // PEANUTS: build kits: every process reads a fix release's game index (Kits.index), the packer's version check too
        dev.peanuts.ui.SystemBars.install(this);
        // GANUPI: every page of the app is landscape (owner 2026-12-21: the app always landscape), before its own onCreate; the game's window asks for the same
        // in GameActivity.fitOrientation. The companion's window on a second display keeps that display's way up
        registerActivityLifecycleCallbacks(new ActivityLifecycleCallbacks() {
            @Override public void onActivityPreCreated(android.app.Activity a, android.os.Bundle b) {
                if (!(a instanceof dev.peanuts.CompanionScreen)) a.setRequestedOrientation(Prefs.landscapeOrientation(a));
            }
            @Override public void onActivityCreated(android.app.Activity a, android.os.Bundle b) {}
            @Override public void onActivityStarted(android.app.Activity a) {}
            @Override public void onActivityResumed(android.app.Activity a) {}
            @Override public void onActivityPaused(android.app.Activity a) {}
            @Override public void onActivityStopped(android.app.Activity a) {}
            @Override public void onActivitySaveInstanceState(android.app.Activity a, android.os.Bundle b) {}
            @Override public void onActivityDestroyed(android.app.Activity a) {}
        });
        GanupiHome.install(this);   // GANUPI: the launcher's pages, each as it goes to the background, write the Ganupi folder's settings.ini   // landscape: the launcher's pages without Android's status and navigation bars, as a game
    }
}
