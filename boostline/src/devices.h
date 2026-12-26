// Asks Android which input devices are connected. There is no native way before Android 12, so this goes through
// android.view.InputDevice. Android keeps the answers in this process, so asking is cheap.
#pragma once
#include "input.h"
#include <algorithm>
#include <android/native_activity.h>
#include <cstdio>
#include <jni.h>

namespace devices {
inline JNIEnv* env = nullptr;
inline jclass cls = nullptr;
inline jmethodID mGet, mIds, mSources, mName, mDescriptor, mRanges, mSize, mAt, mAxis, mFrom, mVendor, mKeys;

inline bool failed() { if (!env->ExceptionCheck()) return false; env->ExceptionClear(); return true; }

inline bool info(int32_t id, DeviceInfo& out) {
    out = {};
    if (env->PushLocalFrame(48)) { failed(); return false; }
    jobject d = env->CallStaticObjectMethod(cls, mGet, jint(id));
    const bool there = !failed() && d;
    if (there) {
        const uint32_t s = uint32_t(env->CallIntMethod(d, mSources));
        constexpr uint32_t JOYSTICK = 0x01000010;  // SOURCE_JOYSTICK: it has sticks
        out.pads = !failed() && (s & JOYSTICK) == JOYSTICK;
        if (out.pads) {  // a left stick for each gamepad inside
            int sticks = 0;
            jobject all = env->CallObjectMethod(d, mRanges);
            const int n = failed() || !all ? 0 : env->CallIntMethod(all, mSize);
            for (int i = 0; i < n; i++) {
                jobject r = env->CallObjectMethod(all, mAt, i);
                if (failed() || !r) break;
                sticks += env->CallIntMethod(r, mAxis) == 0 && (uint32_t(env->CallIntMethod(r, mFrom)) & JOYSTICK) == JOYSTICK;
                env->DeleteLocalRef(r);
            }
            if (sticks > 1) out.pads = sticks;
            if (env->CallIntMethod(d, mVendor) == 0x054c) {  // Sony. No PlayStation pad has a C button
                const jint c = 98;
                jintArray keys = env->NewIntArray(1);
                env->SetIntArrayRegion(keys, 0, 1, &c);
                jbooleanArray has = jbooleanArray(env->CallObjectMethod(d, mKeys, keys));
                jboolean b = 0;
                if (!failed() && has) env->GetBooleanArrayRegion(has, 0, 1, &b);
                out.shifted = b;
            }
        }
        auto text = [&](jmethodID m, auto use) {
            jstring t = jstring(env->CallObjectMethod(d, m));
            if (failed() || !t) return;
            if (const char* c = env->GetStringUTFChars(t, nullptr)) { use(c); env->ReleaseStringUTFChars(t, c); }
        };
        text(mName, [&](const char* c) {
            int n = 0;
            for (; *c && n < int(sizeof out.name) - 1; c++) if (*c >= 32 && *c < 127) out.name[n++] = *c;  // what the font has
        });
        text(mDescriptor, [&](const char* c) { out.hash = 2166136261u; for (; *c; c++) out.hash = (out.hash ^ uint8_t(*c)) * 16777619u; });
    }
    env->PopLocalFrame(nullptr);
    return there;
}
inline int list(int32_t* ids, int most) {
    jintArray a = jintArray(env->CallStaticObjectMethod(cls, mIds));
    if (failed() || !a) return 0;
    const int n = std::min(int(env->GetArrayLength(a)), most);
    env->GetIntArrayRegion(a, 0, n, ids);
    env->DeleteLocalRef(a);
    return failed() ? 0 : n;
}
// Android keeps stick movements back until the next refresh of the screen, up to 16 ms, unless a view asks for them at
// once. The window has to be up. Android 11 and later.
inline void unbuffer(ANativeActivity* activity) {
    if (!env || activity->sdkVersion < 30 || env->PushLocalFrame(8)) return;
    jclass a = env->GetObjectClass(activity->clazz), w = env->FindClass("android/view/Window"), v = env->FindClass("android/view/View");
    if (!failed() && a && w && v) {
        const jmethodID window = env->GetMethodID(a, "getWindow", "()Landroid/view/Window;"), decor = env->GetMethodID(w, "getDecorView", "()Landroid/view/View;"),
                        ask = env->GetMethodID(v, "requestUnbufferedDispatch", "(I)V");
        jobject o = failed() ? nullptr : env->CallObjectMethod(activity->clazz, window);
        if (!failed() && o) o = env->CallObjectMethod(o, decor);
        if (!failed() && o) env->CallVoidMethod(o, ask, jint(0x10));  // SOURCE_CLASS_JOYSTICK
    }
    failed();
    env->PopLocalFrame(nullptr);
}
// Whether the screen, with what is between it and this device, takes HLG, and nobody has turned that off. A screen that only
// takes HDR10 won't do: the system would have to convert every frame on the graphics chip, which makes the game stutter
inline bool takesHdr(ANativeActivity* a) {
#ifdef TEST_HDR
    return true;
#endif
    bool ok = false;
    if (android_get_device_api_level() < 34) return false;  // older ones refuse HLG for a game's window
    if (!env || env->PushLocalFrame(12)) { if (env) failed(); return false; }
    jobject wm = env->CallObjectMethod(a->clazz, env->GetMethodID(env->GetObjectClass(a->clazz), "getWindowManager", "()Landroid/view/WindowManager;"));
    jclass wc = env->FindClass("android/view/WindowManager"), dc = env->FindClass("android/view/Display"), hc = env->FindClass("android/view/Display$HdrCapabilities");
    if (wm && wc && dc && hc && !env->ExceptionCheck())
        if (jobject d = env->CallObjectMethod(wm, env->GetMethodID(wc, "getDefaultDisplay", "()Landroid/view/Display;")))
            if (jobject h = env->CallObjectMethod(d, env->GetMethodID(dc, "getHdrCapabilities", "()Landroid/view/Display$HdrCapabilities;"))) {
                jintArray t = jintArray(env->CallObjectMethod(h, env->GetMethodID(hc, "getSupportedHdrTypes", "()[I")));
                if (t && !env->ExceptionCheck()) {
                    jint type[8] = {};
                    const int n = std::min(8, int(env->GetArrayLength(t)));
                    env->GetIntArrayRegion(t, 0, n, type);
                    for (int i = 0; i < n; i++) ok |= type[i] == 3;
                }
            }
    failed();
    env->PopLocalFrame(nullptr);
    return ok;
}
// Call once, on the thread that will ask
inline void init(ANativeActivity* activity) {
    if (activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
    jclass c = env->FindClass("android/view/InputDevice");
    if (failed() || !c) return;
    cls = jclass(env->NewGlobalRef(c));
    env->DeleteLocalRef(c);
    mGet = env->GetStaticMethodID(cls, "getDevice", "(I)Landroid/view/InputDevice;");
    mIds = env->GetStaticMethodID(cls, "getDeviceIds", "()[I");
    mSources = env->GetMethodID(cls, "getSources", "()I");
    mName = env->GetMethodID(cls, "getName", "()Ljava/lang/String;");
    mDescriptor = env->GetMethodID(cls, "getDescriptor", "()Ljava/lang/String;");
    mVendor = env->GetMethodID(cls, "getVendorId", "()I");
    mKeys = env->GetMethodID(cls, "hasKeys", "([I)[Z");
    mRanges = env->GetMethodID(cls, "getMotionRanges", "()Ljava/util/List;");
    if (failed()) return;
    jclass l = env->FindClass("java/util/List"), r = env->FindClass("android/view/InputDevice$MotionRange");
    if (failed() || !l || !r) return;
    mSize = env->GetMethodID(l, "size", "()I");
    mAt = env->GetMethodID(l, "get", "(I)Ljava/lang/Object;");
    mAxis = env->GetMethodID(r, "getAxis", "()I");
    mFrom = env->GetMethodID(r, "getSource", "()I");
    env->DeleteLocalRef(l);
    env->DeleteLocalRef(r);
    if (failed()) return;
    deviceInfo = info;
    deviceList = list;
}
}  // namespace devices
