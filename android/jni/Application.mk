APP_ABI := arm64-v8a
APP_PLATFORM := android-29
APP_STL := c++_static
APP_MODULES := main game ref_gles3
# Keep headset frame timing representative even in the debug-signed APK.
# Pass APP_OPTIM=debug explicitly for unoptimized native debugging.
APP_OPTIM := release
