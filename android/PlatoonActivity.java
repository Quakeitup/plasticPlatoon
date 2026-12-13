package org.plasticplatoon.vr;

import android.content.BroadcastReceiver;
import android.content.Intent;
import android.content.IntentFilter;
import android.os.Build;
import android.util.Log;
import android.widget.Toast;
import java.io.File;
import java.io.IOException;
import org.libsdl.app.SDLActivity;

public final class PlatoonActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        // SDL resolves SDL_main in the last library. The engine loads its own
        // renderer and game module by name from the APK's native library dir.
        return new String[] { "SDL2", "openxr_loader", "main" };
    }

    @Override
    protected String[] getArguments() {
        // SDL 2.32 invokes this on SDLMain, off the Android UI thread.
        try {
            File files = getExternalFilesDir(null);
            if (files == null) throw new IOException("App storage is unavailable");
            GameData.install(getPackageCodePath(), files);
            return new String[0];
        } catch (IOException error) {
            Log.e("Plastic Platoon", "Could not install game data", error);
            runOnUiThread(() -> Toast.makeText(this,
                    "Could not install game data. Check free space and relaunch.",
                    Toast.LENGTH_LONG).show());
            return new String[] { "-asset-error" };
        }
    }

    // SDL 2.32's HID manager uses the old overload for USB broadcasts.
    // Android 14 requires an explicit export policy for its permission event.
    @Override
    public Intent registerReceiver(BroadcastReceiver receiver, IntentFilter filter) {
        if (Build.VERSION.SDK_INT >= 33) {
            return super.registerReceiver(receiver, filter, RECEIVER_NOT_EXPORTED);
        }
        return super.registerReceiver(receiver, filter);
    }
}
