# Plastic Platoon VR for Meta Quest 2

This experimental arm64 build uses OpenXR, SDL2 and the GLES3 renderer. The
debug APK contains the original Plastic Platoon game data. You do not need a
Quake II installation. Test on a trusted LAN with a matching Plastic Platoon
PC build. The Quest client supports one local player.

## Try the APK

Enable Developer Mode and authorize USB debugging on the headset. Install
`PlasticPlatoonVR-debug.apk` through SideQuest or use Android Platform Tools.

```sh
adb install -r PlasticPlatoonVR-debug.apk
```

Open **Plastic Platoon VR** from **Unknown Sources**. On first run the app
copies about 129 MiB of packaged data into its own Android files directory.
Allow space for both copies. Updates signed with the same key refresh changed
game files and retain saves and settings. A locally rebuilt APK usually has
a different debug key. Back up your saves before uninstalling an earlier build.

Start with **New game / saves**. Face forward when entering play. The headset
controls your view and aim. Physical movement provides limited leaning. Use
the stick to move through the level. The game still uses its desktop
locomotion speeds and vehicle cameras. Stop if you feel uncomfortable.

| Default Touch control | Action |
| --- | --- |
| Either stick in menus | Navigate, returning to center between steps |
| A or right trigger in menus | Confirm |
| B in menus or left menu button | Back or pause |
| Left stick | Move relative to your facing direction |
| Right stick left or right | Snap turn 30 degrees |
| Right stick up or down | Previous or next item |
| A / B | Jump / crouch |
| X / Y | Use / ultimate |
| Left / right trigger | Aim / fire |
| Left / right grip | Scores / quick grenade |
| Left / right stick click | Walk / cycle grenades |

The archived setting `vr_snapturn_angle` accepts 0–90 degrees. A value of
zero disables stick turning. Gamepad remaps also affect the Touch buttons.

## Test a shared match

1. On the PC, start a LAN match from Multiplayer or run a dedicated server
   from the Linux release directory with the command below.
2. On the headset choose **Multiplayer → local → find LAN servers** and
   select the PC. Use the same Wi-Fi network and allow UDP 27910 on the
   host's private network. Network isolation can prevent discovery.
3. Join with the PC client as well. In the server console, `status` should
   show one entry per player. Check movement, respawning, menus and reconnects.

```sh
./q2ded -portable +set deathmatch 1 +set maxclients 4 +map pp_switchyard
```

For direct joining if discovery fails, the engine runs
`baseq2/autoexec.cfg` on startup. Add a line such as `connect 192.168.1.20:27910`
using the PC's LAN address. This file lives under
`/sdcard/Android/data/org.plasticplatoon.vr/files/` and is separate from
the installed mission packs. Remove the line to return to the normal menu.

For launch diagnostics use `adb logcat | grep -E 'Plastic Platoon|OpenXR|SDL'`.
Check the OpenXR stereo dimensions, renderer initialization and map load.
A lost EGL context currently requires relaunching the game.

## Build from source

Use a Linux host with the [desktop build prerequisites](../README.md),
JDK 21, Android SDK platform 34, Build Tools 35.0.0 and NDK r26b
(26.1.10909125). Put `java`, `javac` and `keytool` on PATH. Set
`ANDROID_HOME` to the SDK directory and `ANDROID_NDK_HOME` to the NDK.
Use absolute dependency paths without spaces. The following commands run
from the repository root.

```sh
export SDL_PATH="$PWD/build/deps/SDL"
export OPENXR_PATH="$PWD/build/deps/openxr"
mkdir -p build/deps
git clone --depth 1 --branch release-2.32.10 https://github.com/libsdl-org/SDL.git "$SDL_PATH"
curl -fL https://repo.maven.apache.org/maven2/org/khronos/openxr/openxr_loader_for_android/1.1.46/openxr_loader_for_android-1.1.46.aar -o build/deps/openxr.aar
echo "c2f5268dcdc461dfc5cec16317c4cb317eb22768f5a9ef576d0db17765da0466  build/deps/openxr.aar" | sha256sum -c -
unzip -q build/deps/openxr.aar -d "$OPENXR_PATH"
```

For each build, run the following commands. Set `PP_DEBUG_KEYSTORE` to
override the default `~/.android/plastic-platoon-debug.keystore`. Keep this
test signing key outside the repository. The output is a debuggable APK for
sideloading only.

```sh
make assets
(cd android && "$ANDROID_NDK_HOME/ndk-build" -j4 SDL_PATH="$SDL_PATH" OPENXR_PATH="$OPENXR_PATH")
sh tests/vr/check_android_libs.sh
python3 android/package_debug.py
sh tests/vr/run_tests.sh build/android/PlasticPlatoonVR-debug.apk
adb install -r build/android/PlasticPlatoonVR-debug.apk
```

The native library checks inspect the ABI, loader linkage and dynamic entry
points. The host tests exercise Touch action transitions and focus loss,
pose conversion, eye projection and culling, the split-screen restrictions
and installation from the signed APK.

## Implementation and limitations

* The Android build shares the desktop source lists and game module. Only
  the client and renderer use `PP_VR`. The extra per-eye projection fields
  are local to the renderer interface. The server still receives standard
  Plastic Platoon commands using protocols 3401/3402.
* Each compositor frame advances the game once. The renderer draws the
  same scene for two independently tracked views and draws UI once on a
  transparent head-locked quad. Head yaw and pitch feed ordinary input.
  The viewer can lean up to 12 world units with collision checks. Leaning
  does not move the server player, so close objects can exhibit parallax
  between the reticle and the server's line of sight.
* The first build has head-directed aiming, gamepad-style Touch input and
  a desktop-style HUD. Independent tracked hands, room-scale locomotion,
  VR-specific vehicle cameras and comfort tuning remain future work.
* Host validation used a temporary simulated OpenXR runtime with Mesa GLES
  and an offscreen Linux build of the VR client. It rendered Operation
  Nightlight in stereo and joined a Linux PC player on a dedicated Switchyard
  server. Testing on physical Quest hardware remains necessary for Android
  launch, audio, tracking, suspend/resume, LAN discovery and frame timing.
  In particular check the 13.9 ms frame budget at 72 Hz on large maps.

## Credits

The OpenXR session, frame submission, quaternion transforms and Touch input
adapt [Team Beef's Quake2Quest](https://github.com/Team-Beef-Studios/Quake2Quest/tree/d4dac8b5cdd9627f006cc62b8575c26036e90227/Projects/Android/jni/Quake2VR)
by Simon Brown and contributors, particularly `Q2VR_SurfaceView.c`,
`VrInputDefault.c` and `VrInputCommon.c`. The Quest manifest follows their
Android project. See [LICENSE](../LICENSE) and [ASSET-LICENSE.md](../ASSET-LICENSE.md).
The APK includes the SDL2 and Khronos loader licenses under `assets/licenses`.
