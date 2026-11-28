package org.bzflag.quest;

import android.content.Context;
import android.content.res.AssetManager;
import android.net.ConnectivityManager;
import android.os.Bundle;
import android.system.Os;
import android.util.Log;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * BZFlag on Meta Quest. SDL2 drives the window, input and audio; this class
 * only prepares the environment the desktop code expects:
 *  - HOME points to the app's private storage (config goes to $HOME/.bzf)
 *  - the game data from the APK assets is extracted to files/data
 *  - c-ares gets access to Android's DNS configuration
 */
public class BZFlagActivity extends SDLActivity {
    private static final String TAG = "BZFlag";
    private static final int UI_WIDTH = 1920;
    private static final int UI_HEIGHT = 1200;

    private static native void nativeInitAres(ConnectivityManager cm);

    @Override
    protected String[] getLibraries() {
        // libc++_shared is loaded automatically as a dependency
        return new String[] { "SDL2", "GL", "bzflag" };
    }

    @Override
    protected String[] getArguments() {
        // a window exactly the size of the (fixed) surface, see onCreate();
        // more arguments can be passed for testing, e.g.
        //   adb shell am start -n org.bzflag.quest/.BZFlagActivity --es args "me@host:5154"
        java.util.ArrayList<String> args = new java.util.ArrayList<>();
        args.add("-window");
        args.add(UI_WIDTH + "x" + UI_HEIGHT);
        String extra = getIntent() != null ? getIntent().getStringExtra("args") : null;
        if (extra != null && !extra.trim().isEmpty())
            args.addAll(java.util.Arrays.asList(extra.trim().split("\\s+")));
        return args.toArray(new String[0]);
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        File files = getFilesDir();
        try {
            Os.setenv("HOME", files.getAbsolutePath(), true);
            // gl4es: be quiet in logcat unless debugging
            Os.setenv("LIBGL_NOBANNER", "1", true);
            // for testing: environment variables from the launch intent,
            //   adb shell am start ... --es env "NAME=VALUE NAME2=VALUE2"
            String env = getIntent() != null ? getIntent().getStringExtra("env") : null;
            if (env != null)
                for (String kv : env.trim().split("\\s+")) {
                    int eq = kv.indexOf('=');
                    if (eq > 0) Os.setenv(kv.substring(0, eq), kv.substring(eq + 1), true);
                }
        } catch (Exception e) {
            Log.e(TAG, "setenv failed", e);
        }
        extractGameData(files);

        super.onCreate(savedInstanceState);   // loads the native libraries

        if (!mBrokenLibraries) {
            nativeInitAres((ConnectivityManager) getSystemService(Context.CONNECTIVITY_SERVICE));
        }

        // As a VR app the surface would get the headset's full panel size
        // (4128x2208). The game window is only used for the 2D interface,
        // which is shown on a floating panel in VR: give it a sane size.
        if (mSurface != null) {
            mSurface.getHolder().setFixedSize(UI_WIDTH, UI_HEIGHT);
        }
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();      // SDL ends the game thread
        // BZFlag (and gl4es, OpenXR) can not start a second time in the same
        // process: Android may keep the process and only create a new activity
        // in it on the next launch, which then crashed (black screen). End the
        // process, so that every launch starts from scratch.
        Log.i(TAG, "activity destroyed, ending the process");
        System.exit(0);
    }

    /** Copies assets/data to files/data once per app version. */
    private void extractGameData(File files) {
        File marker = new File(files, "data/.version");
        String version = String.valueOf(BuildConfigVersion.get(this));
        try {
            if (marker.exists() && version.equals(readFile(marker))) return;
            long t = System.currentTimeMillis();
            copyAssetDir(getAssets(), "data", new File(files, "data"));
            try (OutputStream o = new FileOutputStream(marker)) { o.write(version.getBytes()); }
            Log.i(TAG, "game data extracted in " + (System.currentTimeMillis() - t) + " ms");
        } catch (IOException e) {
            Log.e(TAG, "extracting game data failed", e);
        }
    }

    private static void copyAssetDir(AssetManager am, String path, File dest) throws IOException {
        String[] entries = am.list(path);
        if (entries == null || entries.length == 0) {          // a file
            try (InputStream in = am.open(path); OutputStream out = new FileOutputStream(dest)) {
                byte[] buf = new byte[65536];
                int n;
                while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            }
            return;
        }
        dest.mkdirs();
        for (String e : entries) copyAssetDir(am, path + "/" + e, new File(dest, e));
    }

    private static String readFile(File f) throws IOException {
        try (InputStream in = new java.io.FileInputStream(f)) {
            return new String(in.readAllBytes());
        }
    }

    /** versionCode + install time, so reinstalls with new data re-extract. */
    private static final class BuildConfigVersion {
        static long get(Context c) {
            try {
                android.content.pm.PackageInfo pi =
                    c.getPackageManager().getPackageInfo(c.getPackageName(), 0);
                return pi.getLongVersionCode() * 1000003L + pi.lastUpdateTime;
            } catch (Exception e) {
                return 0;
            }
        }
    }
}
