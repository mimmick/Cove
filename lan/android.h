// What a game asks of Android to play in one network: the name of the device, and that its Wi-Fi stays awake meanwhile
#pragma once
#include "lan.h"
#include <android/api-level.h>
#include <android/native_activity.h>
#include <cstdio>
#include <jni.h>

namespace lan {
struct Android {
    JNIEnv* env = nullptr;
    jobject wifi = nullptr, hears = nullptr;  // two locks: no pauses to save power, and calls to everyone come through
    bool on = false;
    bool failed() { if (!env->ExceptionCheck()) return false; env->ExceptionClear(); return true; }
    // Once, on the thread that will ask later
    void init(ANativeActivity* a) {
        web::vm = a->vm;
        if (a->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) { env = nullptr; return; }
        if (env->PushLocalFrame(24)) { failed(); env = nullptr; return; }
        jclass context = env->FindClass("android/content/Context"), settings = env->FindClass("android/provider/Settings$Global");
        // The name that its owner gave it, or else the model
        if (settings && !env->ExceptionCheck()) {
            jobject resolver = env->CallObjectMethod(a->clazz, env->GetMethodID(context, "getContentResolver", "()Landroid/content/ContentResolver;"));
            if (!failed() && resolver) name(jstring(env->CallStaticObjectMethod(settings, env->GetStaticMethodID(settings, "getString", "(Landroid/content/ContentResolver;Ljava/lang/String;)Ljava/lang/String;"), resolver, env->NewStringUTF("device_name"))));
        }
        failed();
        if (!deviceName[0]) {
            jclass build = env->FindClass("android/os/Build");
            if (!failed() && build) name(jstring(env->GetStaticObjectField(build, env->GetStaticFieldID(build, "MODEL", "Ljava/lang/String;"))));
            failed();
        }
        // The locks. Without them it still plays, only less evenly
        jobject app = env->CallObjectMethod(a->clazz, env->GetMethodID(context, "getApplicationContext", "()Landroid/content/Context;"));
        jobject wm = failed() || !app ? nullptr : env->CallObjectMethod(app, env->GetMethodID(context, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;"), env->NewStringUTF("wifi"));
        if (!failed() && wm) {
            jclass c = env->FindClass("android/net/wifi/WifiManager");
            const jint mode = android_get_device_api_level() >= 29 ? 4 : 3;  // low latency, or high performance before that
            jobject l = failed() ? nullptr : env->CallObjectMethod(wm, env->GetMethodID(c, "createWifiLock", "(ILjava/lang/String;)Landroid/net/wifi/WifiManager$WifiLock;"), mode, env->NewStringUTF("cove:play"));
            if (!failed() && l) wifi = env->NewGlobalRef(l);
            l = env->CallObjectMethod(wm, env->GetMethodID(c, "createMulticastLock", "(Ljava/lang/String;)Landroid/net/wifi/WifiManager$MulticastLock;"), env->NewStringUTF("cove:find"));
            if (!failed() && l) hears = env->NewGlobalRef(l);
        }
        failed();
        env->PopLocalFrame(nullptr);
    }
    void keep(bool want) {
        if (want == on || !env) return;
        on = want;
        for (jobject l : {wifi, hears}) {
            if (!l) continue;
            jclass c = env->GetObjectClass(l);
            env->CallVoidMethod(l, env->GetMethodID(c, want ? "acquire" : "release", "()V"));
            failed();
            env->DeleteLocalRef(c);
        }
    }
private:
    void name(jstring s) {
        if (failed() || !s) return;
        const char* c = env->GetStringUTFChars(s, nullptr);
        if (!c) { failed(); return; }
        int n = 0;
        for (const char* p = c; *p && n < NAME - 1; p++) if (*p >= 32 && *p < 127) deviceName[n++] = *p;  // what the font has
        deviceName[n] = 0;
        env->ReleaseStringUTFChars(s, c);
    }
};
}  // namespace lan
