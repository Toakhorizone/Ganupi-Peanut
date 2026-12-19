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
        GanupiHome.install(this);   // GANUPI: the launcher's pages, each as it goes to the background, write the Ganupi folder's settings.ini   // landscape: the launcher's pages without Android's status and navigation bars, as a game
    }
}
