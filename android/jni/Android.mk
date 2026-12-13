# Quest shares Plastic Platoon's native game, protocol, SDL2 and GLES3 code.
PP_JNI := $(call my-dir)
PP_ROOT := $(abspath $(PP_JNI)/../..)
PP_XR := $(OPENXR_PATH)/prefab/modules

ifeq ($(wildcard $(SDL_PATH)/Android.mk),)
$(error Set SDL_PATH to the absolute path of an SDL2 source checkout)
endif
ifeq ($(wildcard $(PP_XR)/headers/include/openxr/openxr.h),)
$(error Set OPENXR_PATH to the absolute path of an unpacked Khronos OpenXR loader AAR)
endif

include $(SDL_PATH)/Android.mk

LOCAL_PATH := $(PP_XR)/openxr_loader/libs/android.$(TARGET_ARCH_ABI)
include $(CLEAR_VARS)
LOCAL_MODULE := openxr_loader
LOCAL_SRC_FILES := libopenxr_loader.so
LOCAL_EXPORT_C_INCLUDES := $(PP_XR)/headers/include
include $(PREBUILT_SHARED_LIBRARY)

PP_SOURCE_LISTS_ONLY := 1
YQ2_OSTYPE := Android
WITH_SDL3 := no
include $(PP_ROOT)/Makefile

LOCAL_PATH := $(PP_ROOT)
# Match the desktop integer overflow and aliasing assumptions. Keep shared
# module symbols local except SDL_main, GetGameAPI and GetRefAPI.
PP_CFLAGS := -std=gnu11 -fno-strict-aliasing -fwrapv -ffp-contract=off \
	-fvisibility=hidden -DYQ2OSTYPE=\"Android\" -DYQ2ARCH=\"aarch64\"

# The game library deliberately has no XR dependencies or VR gameplay flags.
include $(CLEAR_VARS)
LOCAL_MODULE := game
LOCAL_CFLAGS := $(PP_CFLAGS)
LOCAL_SRC_FILES := $(GAME_OBJS_:.o=.c)
LOCAL_LDLIBS := -lm
include $(BUILD_SHARED_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := ref_gles3
LOCAL_CFLAGS := $(PP_CFLAGS) -DPP_VR -DYQ2_GL3_GLES3 -DYQ2_GL3_GLES
LOCAL_SRC_FILES := $(REFGL3_OBJS_:.o=.c) $(REFGL3_OBJS_GLADEES_:.o=.c)
LOCAL_C_INCLUDES := $(PP_JNI)/include $(PP_ROOT)/src/client/refresh/gl3/glad-gles3/include
LOCAL_SHARED_LIBRARIES := SDL2
LOCAL_LDLIBS := -lm -ldl -llog
include $(BUILD_SHARED_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := main
LOCAL_CFLAGS := $(PP_CFLAGS) -DPP_VR -DNOUNCRYPT -DIOAPI_NO_64
LOCAL_SRC_FILES := $(filter-out src/backends/unix/signalhandler.c,$(CLIENT_OBJS_:.o=.c)) \
	$(patsubst $(PP_ROOT)/%,%,$(wildcard $(PP_ROOT)/src/client/vr/*.c))
LOCAL_C_INCLUDES := $(PP_JNI)/include
LOCAL_SHARED_LIBRARIES := SDL2 openxr_loader
LOCAL_LDLIBS := -lm -ldl -llog -landroid -lEGL -lGLESv3
include $(BUILD_SHARED_LIBRARY)
