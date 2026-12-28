// Android shell: window, input, audio device and frame pacing. No Java.
#include "audio.h"
#include "game.h"
#include "governor.h"
#include "../../lan/android.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <aaudio/AAudio.h>
#include <android/api-level.h>
#include <android/choreographer.h>
#include <android/data_space.h>
#include <android/log.h>
#include <android/window.h>
#include <android_native_app_glue.h>
#include <atomic>
#include <cerrno>
#include <algorithm>
#include <ctime>
#include <dlfcn.h>
#include <initializer_list>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <unistd.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "Driftline", __VA_ARGS__)

static int64_t nowNs() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);  // same clock as input event times
    return int64_t(t.tv_sec) * 1000000000 + t.tv_nsec;
}
static int64_t threadNs() { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec * 1000000000LL + t.tv_nsec; }
static void sleepUntil(int64_t t) {
    timespec s{time_t(t / 1000000000), long(t % 1000000000)};
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &s, nullptr) == EINTR) {}
}

static Game game;
static Governor governor;

// ---- Video ----------------------------------------------------------------
static struct Video {
    EGLDisplay dpy = EGL_NO_DISPLAY;
    EGLConfig conf = nullptr;
    EGLSurface surf = EGL_NO_SURFACE;
    EGLContext ctx = EGL_NO_CONTEXT;
    EGLint w = 0, h = 0;
    int msaa = -1, hdr = 0;
    // Tells the system what the numbers in the picture mean. Android 9 and later
    int32_t (*space)(ANativeWindow*, int32_t) = nullptr;
    void load() { if (void* lib = dlopen("libandroid.so", RTLD_NOW)) space = (decltype(space))dlsym(lib, "ANativeWindow_setBuffersDataSpace"); }

    // Ten bits a colour for HDR. Its two bits of alpha leave a pixel as large as before
    bool choose(int samples, int bits) {
        const int depths[] = {24, 16};
        for (int s = samples; ; s = s > 2 ? 2 : 0) {
            for (int d : depths) {
                const EGLint a[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
                                    EGL_RED_SIZE, bits, EGL_GREEN_SIZE, bits, EGL_BLUE_SIZE, bits, EGL_ALPHA_SIZE, bits > 8 ? 2 : 0, EGL_DEPTH_SIZE, d,
                                    EGL_SAMPLE_BUFFERS, s ? 1 : 0, EGL_SAMPLES, s, EGL_NONE};
                EGLint n = 0, red = 0;
                if (eglChooseConfig(dpy, a, &conf, 1, &n) && n > 0 && (bits == 8 || (eglGetConfigAttrib(dpy, conf, EGL_RED_SIZE, &red) && red == bits))) return true;
            }
            if (!s) return false;
        }
    }
    void close(bool all) {
        if (dpy == EGL_NO_DISPLAY) return;
        eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (surf != EGL_NO_SURFACE) eglDestroySurface(dpy, surf);
        surf = EGL_NO_SURFACE;
        if (all && ctx != EGL_NO_CONTEXT) { eglDestroyContext(dpy, ctx); ctx = EGL_NO_CONTEXT; }
    }
    bool open(ANativeWindow* win) {
        if (!win) return false;
        if (dpy == EGL_NO_DISPLAY) {
            dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
            if (!eglInitialize(dpy, nullptr, nullptr)) { dpy = EGL_NO_DISPLAY; return false; }
        }
        int want = MSAA_SAMPLES[cfg.i(S_MSAA)];
        int deep = space && game.hdrScreen ? cfg.i(S_HDR) : 0;
        close(want != msaa || deep != hdr);
        if (ctx == EGL_NO_CONTEXT) {
#ifdef TEST_HDR
            constexpr int DEEP = 8;  // the emulator has no more, but takes the rest of the way
#else
            constexpr int DEEP = 10;
#endif
            if (deep && !choose(want, DEEP)) deep = 0, game.hdrScreen = false;
            if (!deep && !choose(want, 8)) return false;
        }
        msaa = want;
        hdr = deep;
        // Draw at the chosen height and let the display hardware scale it up
        ANativeWindow_setBuffersGeometry(win, 0, 0, 0);
        int ww = ANativeWindow_getWidth(win), wh = ANativeWindow_getHeight(win), rh = RES_HEIGHTS[cfg.i(S_RESOLUTION)];
        if (ww < 1 || wh < 1) return false;
        if (rh > wh) rh = wh;
        if (cfg.on(S_SMOOTH)) rh = std::max(std::min(rh, 360), int(rh * Governor::SCALE[cfg.i(S_STEP)] + .5f) & ~1);
        EGLint fmt = 0;
        eglGetConfigAttrib(dpy, conf, EGL_NATIVE_VISUAL_ID, &fmt);
        ANativeWindow_setBuffersGeometry(win, (rh * ww / wh + 1) & ~1, rh, fmt);
        surf = eglCreateWindowSurface(dpy, conf, win, nullptr);
        if (space) {
#ifdef TEST_HDR
            const int32_t e = space(win, ADATASPACE_UNKNOWN);
#else
            const int32_t e = space(win, hdr ? ADATASPACE_BT2020_HLG : ADATASPACE_UNKNOWN);
#endif
            if (hdr && e) { LOGI("no HDR: %d", e); game.hdrScreen = false; close(true); return open(win); }
        }
        bool fresh = ctx == EGL_NO_CONTEXT;
        if (fresh) {
            const EGLint a[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
            ctx = eglCreateContext(dpy, conf, EGL_NO_CONTEXT, a);
        }
        if (surf == EGL_NO_SURFACE || !eglMakeCurrent(dpy, surf, surf, ctx)) { LOGI("EGL error %x", eglGetError()); close(true); return false; }
        eglQuerySurface(dpy, surf, EGL_WIDTH, &w);
        eglQuerySurface(dpy, surf, EGL_HEIGHT, &h);
        // 1 waits for the display. 0 is immediate: the swap returns at once and
        // Android shows the newest finished frame at each refresh.
        EGLBoolean ok = eglSwapInterval(dpy, cfg.on(S_VSYNC) ? 1 : 0);
        EGLint samples = 0;
        eglGetConfigAttrib(dpy, conf, EGL_SAMPLES, &samples);
        LOGI("video %dx%d, %dx MSAA, %s, swap interval %d %s", w, h, samples, hdr ? "HDR" : "normal colours", cfg.on(S_VSYNC) ? 1 : 0, ok ? "ok" : "refused");
        return !fresh || gfx::init(hdr);
    }
} video;

// ---- Audio ----------------------------------------------------------------
static AAudioStream* stream = nullptr;
static std::atomic<bool> audioLost{false};
static aaudio_data_callback_result_t audioData(AAudioStream* s, void*, void* out, int32_t n) {
    audio::render((float*)out, n, AAudioStream_getSampleRate(s));
    // The buffer starts small, for a short delay, and grows only if this device cannot keep up
    static int32_t missed = 0;
    const int32_t x = AAudioStream_getXRunCount(s);
    if (x > missed) AAudioStream_setBufferSizeInFrames(s, AAudioStream_getBufferSizeInFrames(s) + AAudioStream_getFramesPerBurst(s));
    missed = x;
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
static void audioStop() {
    if (!stream) return;
    AAudioStream_requestStop(stream);
    AAudioStream_close(stream);
    stream = nullptr;
}
static void audioStart() {
    audioStop();
    audioLost = false;
    AAudioStreamBuilder* b;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return;
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount(b, 1);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setSharingMode(b, AAUDIO_SHARING_MODE_EXCLUSIVE);  // skips the system mixer where allowed
    AAudioStreamBuilder_setDataCallback(b, audioData, nullptr);
    AAudioStreamBuilder_setErrorCallback(b, [](AAudioStream*, void*, aaudio_result_t) { audioLost = true; }, nullptr);
    if (AAudioStreamBuilder_openStream(b, &stream) != AAUDIO_OK) stream = nullptr;
    else {
        AAudioStream_setBufferSizeInFrames(stream, 2 * AAudioStream_getFramesPerBurst(stream));
        AAudioStream_requestStart(stream);
        LOGI("audio %d Hz, buffer %d of %d frames", AAudioStream_getSampleRate(stream), AAudioStream_getBufferSizeInFrames(stream), AAudioStream_getBufferCapacityInFrames(stream));
    }
    AAudioStreamBuilder_delete(b);
}

// ---- Input ----------------------------------------------------------------
struct Known {  // what each controller is, and last reported, since sticks and D-pads repeat themselves
    int32_t id = INT32_MIN;
    uint8_t make = MAKE_XBOX;
    bool pad = false;      // it has sent something only a gamepad does. Some remotes call themselves gamepads
    bool raw = false;      // a PlayStation controller without its driver, whose buttons come in Sony's own order
    float last[AX_COUNT] = {};
    int hatX = 0, hatY = 0;
};
static JNIEnv* env = nullptr;
// Asks Java, which alone knows, for the name and the maker of a device
static void describe(Known& k) {
    if (!env || env->PushLocalFrame(24)) { if (env) env->ExceptionClear(); return; }
    jclass c = env->FindClass("android/view/InputDevice");
    jobject o = c ? env->CallStaticObjectMethod(c, env->GetStaticMethodID(c, "getDevice", "(I)Landroid/view/InputDevice;"), jint(k.id)) : nullptr;
    if (o && !env->ExceptionCheck()) {
        const int sources = env->CallIntMethod(o, env->GetMethodID(c, "getSources", "()I"));
        const bool sony = env->CallIntMethod(o, env->GetMethodID(c, "getVendorId", "()I")) == 0x054c;
        if (sony) k.make = MAKE_PLAYSTATION;
        if ((sources & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK || k.pad) {
            Device& d = input.device(k.id);
            d.gamepad = k.pad = true;
            if (jstring n = (jstring)env->CallObjectMethod(o, env->GetMethodID(c, "getName", "()Ljava/lang/String;"))) {
                if (const char* s = env->GetStringUTFChars(n, nullptr)) {
                    int j = 0;
                    for (const char* q = s; *q && j < int(sizeof d.name) - 1; q++) if (*q >= 32 && *q < 127) d.name[j++] = *q;
                    d.name[j] = 0;
                    env->ReleaseStringUTFChars(n, s);
                }
            }
            // Android folds controllers that look the same to it into one device. Each still brings a stick of its own
            jobject list = env->CallObjectMethod(o, env->GetMethodID(c, "getMotionRanges", "()Ljava/util/List;"));
            jclass lc = env->FindClass("java/util/List"), rc = env->FindClass("android/view/InputDevice$MotionRange");
            if (list && lc && rc && !env->ExceptionCheck()) {
                const jmethodID at = env->GetMethodID(lc, "get", "(I)Ljava/lang/Object;"), axis = env->GetMethodID(rc, "getAxis", "()I"), source = env->GetMethodID(rc, "getSource", "()I");
                const int n = env->CallIntMethod(list, env->GetMethodID(lc, "size", "()I"));
                int sticks = 0;
                for (int i = 0; i < n; i++) {
                    jobject r = env->CallObjectMethod(list, at, i);
                    if (r && env->CallIntMethod(r, axis) == AMOTION_EVENT_AXIS_X && (env->CallIntMethod(r, source) & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK) sticks++;
                    env->DeleteLocalRef(r);
                }
                d.copies = uint8_t(sticks < 1 ? 1 : sticks > 4 ? 4 : sticks);
            }
            if (sony && !env->ExceptionCheck()) {  // BUTTON_C is no part of Android's layouts for them
                const jint want = 98;
                jintArray q = env->NewIntArray(1);
                env->SetIntArrayRegion(q, 0, 1, &want);
                if (jbooleanArray r = (jbooleanArray)env->CallObjectMethod(o, env->GetMethodID(c, "hasKeys", "([I)[Z"), q)) { jboolean b = 0; env->GetBooleanArrayRegion(r, 0, 1, &b); k.raw = b; }
            }
            LOGI("controller %d: %s, %d in one%s", k.id, d.name, d.copies, k.raw ? ", raw buttons" : "");
        }
    }
    env->ExceptionClear();
    env->PopLocalFrame(nullptr);
}
static Known known[MAX_DEVICES];
static Known& device(int32_t id) {
    static int next = 0;
    for (Known& d : known) if (d.id == id) return d;
    Known& d = known[next++ % MAX_DEVICES];
    d = Known();
    d.id = id;
    describe(d);
    return d;
}
// Once a second: what has come and gone. A controller that is switched off never says that it let go of its stick
static void lookAround() {
    if (!env || env->PushLocalFrame(8)) { if (env) env->ExceptionClear(); return; }
    jclass c = env->FindClass("android/view/InputDevice");
    jintArray a = c ? (jintArray)env->CallStaticObjectMethod(c, env->GetStaticMethodID(c, "getDeviceIds", "()[I")) : nullptr;
    if (a && !env->ExceptionCheck()) {
        jint ids[64];
        const int n = env->GetArrayLength(a);
        if (n > 0 && n <= 64) {
            env->GetIntArrayRegion(a, 0, n, ids);
            static jint seen[64];
            static int seenN = 0;
            if (n != seenN || memcmp(ids, seen, n * sizeof *ids)) {
                auto in = [](const jint* l, int m, int32_t id) { for (int i = 0; i < m; i++) if (l[i] == id) return true; return false; };
                for (Known& d : known) if (d.id > 0 && !in(ids, n, d.id)) { input.remove(d.id); d = Known(); }
                for (int i = 0; i < n; i++) if (ids[i] > 0 && !in(seen, seenN, ids[i])) {
                    Known d;
                    d.id = ids[i];
                    describe(d);
                    if (d.pad) device(d.id);  // only gamepads take a place before they are used
                }
                memcpy(seen, ids, n * sizeof *ids);
                seenN = n;
            }
        }
    }
    env->ExceptionClear();
    env->PopLocalFrame(nullptr);
}
static void setAxis(int64_t t, Known& d, int a, float v) {
    if (v == d.last[a]) return;
    d.last[a] = v;
    input.push({t, uint16_t(AXIS_FLAG | a), true, v, d.id, d.make});
}
static void setHat(int64_t t, const Known& d, int neg, int pos, float v, int& state) {
    int s = v > .5f ? 1 : v < -.5f ? -1 : 0;
    if (s == state) return;
    if (state) input.push({t, uint16_t(state > 0 ? pos : neg), true, 0, d.id, d.make});
    if (s) input.push({t, uint16_t(s > 0 ? pos : neg), true, 1, d.id, d.make});
    state = s;
}
static int32_t onInput(android_app*, AInputEvent* e) {
    if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_KEY) {
        int code = AKeyEvent_getKeyCode(e), act = AKeyEvent_getAction(e);
        switch (code) {  // leave these to the system
        case AKEYCODE_HOME: case AKEYCODE_POWER: case AKEYCODE_VOLUME_UP: case AKEYCODE_VOLUME_DOWN: case AKEYCODE_VOLUME_MUTE:
        case AKEYCODE_SLEEP: case AKEYCODE_WAKEUP: case AKEYCODE_ASSIST: case AKEYCODE_TV_INPUT: return 0;
        }
        if (code <= 0 || code >= key::COUNT) return 0;
        Known& d = device(AInputEvent_getDeviceId(e));
        if (d.raw && code >= AKEYCODE_BUTTON_A && code <= AKEYCODE_BUTTON_SELECT) {
            static constexpr uint8_t SONY[] = {99, 96, 97, 100, 102, 103, 104, 105, 109, 108, 0, 0, 107, 106};  // square, cross, circle, triangle, L1, R1, L2, R2, share, options
            if (SONY[code - AKEYCODE_BUTTON_A]) code = SONY[code - AKEYCODE_BUTTON_A];
        }
        if (code >= AKEYCODE_BUTTON_A && code <= AKEYCODE_BUTTON_SELECT) d.pad = true;
        const bool pad = d.pad && AInputEvent_getSource(e) & (AINPUT_SOURCE_GAMEPAD & ~AINPUT_SOURCE_CLASS_BUTTON);
        if (act == AKEY_EVENT_ACTION_MULTIPLE || (act == AKEY_EVENT_ACTION_DOWN && AKeyEvent_getRepeatCount(e))) return 1;
        input.push({AKeyEvent_getEventTime(e), uint16_t(code), pad, act == AKEY_EVENT_ACTION_DOWN ? 1.f : 0.f, d.id, d.make});
        return 1;
    }
    if ((AInputEvent_getSource(e) & AINPUT_SOURCE_JOYSTICK) != AINPUT_SOURCE_JOYSTICK) return 0;
    // Batched events carry older samples too. Each keeps its own timestamp.
    size_t hist = AMotionEvent_getHistorySize(e);
    Known& d = device(AInputEvent_getDeviceId(e));
    d.pad = true;
    for (size_t i = 0; i <= hist; i++) {
        bool cur = i == hist;
        int64_t t = cur ? AMotionEvent_getEventTime(e) : AMotionEvent_getHistoricalEventTime(e, i);
        auto ax = [&](int a) { return cur ? AMotionEvent_getAxisValue(e, a, 0) : AMotionEvent_getHistoricalAxisValue(e, a, 0, i); };
        setAxis(t, d, AX_LX, ax(AMOTION_EVENT_AXIS_X));
        setAxis(t, d, AX_LY, ax(AMOTION_EVENT_AXIS_Y));
        setAxis(t, d, AX_RX, ax(AMOTION_EVENT_AXIS_Z));
        setAxis(t, d, AX_RY, ax(AMOTION_EVENT_AXIS_RZ));
        setAxis(t, d, AX_LT, fmaxf(ax(AMOTION_EVENT_AXIS_LTRIGGER), ax(AMOTION_EVENT_AXIS_BRAKE)));
        setAxis(t, d, AX_RT, fmaxf(ax(AMOTION_EVENT_AXIS_RTRIGGER), ax(AMOTION_EVENT_AXIS_GAS)));
        setHat(t, d, key::DPAD_LEFT, key::DPAD_RIGHT, ax(AMOTION_EVENT_AXIS_HAT_X), d.hatX);
        setHat(t, d, key::DPAD_UP, key::DPAD_DOWN, ax(AMOTION_EVENT_AXIS_HAT_Y), d.hatY);
    }
    return 1;
}

// Android hands a key to the game first and to the keyboard on the screen next, and only then to the game for real. By
// then it is a frame later, since both visits wait until the game looks. There is nothing to type here: the first one counts
static void onEvents(android_app* app, android_poll_source*) {
    AInputEvent* e = nullptr;
    while (AInputQueue_getEvent(app->inputQueue, &e) >= 0) {
#ifdef TEST_KEYS_LATE
        if (AInputQueue_preDispatchEvent(app->inputQueue, e)) continue;
#endif
        AInputQueue_finishEvent(app->inputQueue, e, onInput(app, e));
    }
}

// ---- Lifecycle ------------------------------------------------------------
static void fencesClear();
static void screenTimes(ANativeActivity* a);
static bool takesHdr(ANativeActivity* a);
static lan::Android network;
static bool haveWindow = false, focused = false, resumed = false;
static void onCmd(android_app* app, int32_t cmd) {
    switch (cmd) {
    case APP_CMD_WINDOW_RESIZED: {
        static int lastW = 0, lastH = 0;  // also sent when nothing changed
        int w = app->window ? ANativeWindow_getWidth(app->window) : 0, h = app->window ? ANativeWindow_getHeight(app->window) : 0;
        bool same = haveWindow && (w == video.w && h == video.h);
        same |= haveWindow && w == lastW && h == lastH;
        lastW = w; lastH = h;
        if (same) break;
    }
        [[fallthrough]];
    case APP_CMD_INIT_WINDOW:
        screenTimes(app->activity);
        game.hdrScreen = takesHdr(app->activity);
        haveWindow = video.open(app->window);
        game.resync(nowNs());
        break;
    case APP_CMD_TERM_WINDOW: haveWindow = false; fencesClear(); video.close(false); break;
    case APP_CMD_GAINED_FOCUS: focused = true; game.resync(nowNs()); break;
    case APP_CMD_LOST_FOCUS: focused = false; game.pause(); break;
    case APP_CMD_RESUME: resumed = true; audioStart(); break;
    case APP_CMD_PAUSE: resumed = false; game.pause(true); audioStop(); break;
    case APP_CMD_LOW_MEMORY: LOGI("system is low on memory"); break;
    }
}

// ---- Frame pacing ---------------------------------------------------------
// With v-sync on, starting each frame at the display's own beat keeps finished
// frames from queueing up, which would show every button press a frame or two late.
static bool beat = false;
static int64_t deadline = 0;  // when the frame that starts at this beat has to be finished. 0: not known
static int64_t cost = 1000000000;  // how long a frame takes from its last look at the input until the graphics chip is done
constexpr int64_t SPARE = 2500000;
// When the display refreshes, from the beat, and how long before that a picture has to be ready
static struct { int64_t period = 0, offset = 0, early = 0; } screen;
static void onBeat(long t, void*) {
    beat = true;
    deadline = 0;
    const int64_t now = nowNs();
#ifdef TEST_PACING
    deadline = now + 16600000;
#endif
    if (screen.period <= 0) return;
    // On a 32-bit chip the time of the beat comes with its upper half cut off
    const int64_t at = now - int64_t(uint32_t(uint32_t(now) - uint32_t(t))) - screen.offset;
    if (now - at > 100000000 || now - at < -screen.period) return;
    // The first refresh that the frame can still make
    deadline = at + screen.period - screen.early;
    const int64_t ready = now + (cost < 16000000 ? cost : 16000000) + SPARE;
    if (deadline < ready && deadline + screen.period < now + 34000000) deadline += screen.period;
}
static int64_t (*finishBy)(const void*, size_t) = nullptr;
static void onTimeline(const void* d, void*) { beat = true; deadline = finishBy(d, 0); }
// Before Android 13 only Java tells
static void screenTimes(ANativeActivity* a) {
    screen = {};
    if (!env || env->PushLocalFrame(8)) { if (env) env->ExceptionClear(); return; }
    jobject wm = env->CallObjectMethod(a->clazz, env->GetMethodID(env->GetObjectClass(a->clazz), "getWindowManager", "()Landroid/view/WindowManager;"));
    jclass wc = env->FindClass("android/view/WindowManager"), dc = env->FindClass("android/view/Display");
    if (wm && wc && dc && !env->ExceptionCheck())
        if (jobject d = env->CallObjectMethod(wm, env->GetMethodID(wc, "getDefaultDisplay", "()Landroid/view/Display;"))) {
            const float hz = env->CallFloatMethod(d, env->GetMethodID(dc, "getRefreshRate", "()F"));
            const int64_t offset = env->CallLongMethod(d, env->GetMethodID(dc, "getAppVsyncOffsetNanos", "()J")), early = env->CallLongMethod(d, env->GetMethodID(dc, "getPresentationDeadlineNanos", "()J"));
            if (!env->ExceptionCheck() && hz > 20 && hz < 400) {
                const int64_t period = int64_t(1e9 / hz);
                if (offset > -period && offset < period && early >= 0 && early < 2 * period) screen = {period, offset, early};
                LOGI("display %.2f Hz, beat %.2f ms after a refresh, pictures due %.2f ms before one", hz, offset / 1e6, early / 1e6);
            }
        }
    env->ExceptionClear();
    env->PopLocalFrame(nullptr);
}
// Whether the screen, with what is between it and this device, takes HLG, and nobody has turned that off. HDR10 alone will not
// do: Android then converts the picture itself, every frame, which costs more than drawing it did
static bool takesHdr(ANativeActivity* a) {
#ifdef TEST_HDR
    cfg.v[S_HDR] = 1;
    return true;
#endif
    if (android_get_device_api_level() < 34) return false;  // before Android 14 a window refuses HLG
    bool ok = false;
    if (!env || env->PushLocalFrame(12)) { if (env) env->ExceptionClear(); return false; }
    jobject wm = env->CallObjectMethod(a->clazz, env->GetMethodID(env->GetObjectClass(a->clazz), "getWindowManager", "()Landroid/view/WindowManager;"));
    jclass wc = env->FindClass("android/view/WindowManager"), dc = env->FindClass("android/view/Display"), hc = env->FindClass("android/view/Display$HdrCapabilities");
    if (wm && wc && dc && hc && !env->ExceptionCheck())
        if (jobject d = env->CallObjectMethod(wm, env->GetMethodID(wc, "getDefaultDisplay", "()Landroid/view/Display;")))
            if (jobject h = env->CallObjectMethod(d, env->GetMethodID(dc, "getHdrCapabilities", "()Landroid/view/Display$HdrCapabilities;"))) {
                jintArray t = (jintArray)env->CallObjectMethod(h, env->GetMethodID(hc, "getSupportedHdrTypes", "()[I"));
                const float peak = env->CallFloatMethod(h, env->GetMethodID(hc, "getDesiredMaxLuminance", "()F"));
                if (t && !env->ExceptionCheck()) {
                    jint type[8] = {};
                    const int n = std::min(8, int(env->GetArrayLength(t)));
                    env->GetIntArrayRegion(t, 0, n, type);
                    for (int i = 0; i < n; i++) ok |= type[i] == 3;
                    LOGI("display takes %d kinds of HDR, up to %.0f nits", n, peak);
                }
            }
    env->ExceptionClear();
    env->PopLocalFrame(nullptr);
    return ok;
}

// Android 13 and later say when that is, so the frame can start as late as possible and still
// make it. Everything pressed in the meantime is then on screen one refresh sooner.
static struct Timeline {
    void (*post)(AChoreographer*, void (*)(const void*, void*), void*) = nullptr;
    void load() {
        void* lib = dlopen("libandroid.so", RTLD_NOW);
        if (!lib) return;
        post = (decltype(post))dlsym(lib, "AChoreographer_postVsyncCallback");
        finishBy = (decltype(finishBy))dlsym(lib, "AChoreographerFrameCallbackData_getFrameTimelineDeadlineNanos");
    }
    void next() {
        AChoreographer* c = AChoreographer_getInstance();
        if (post && finishBy) post(c, onTimeline, nullptr);
        else AChoreographer_postFrameCallback(c, onBeat, nullptr);
    }
} timeline;

// From Android 13 on, the system can be told how long a frame takes and how long it may. It then picks the clocks of the
// processor by that, instead of waiting until it has seen the game be late
static struct Hints {
    struct Manager; struct Session;
    int (*report)(Session*, int64_t) = nullptr;
    int (*target)(Session*, int64_t) = nullptr;
    Session* session = nullptr;
    int64_t want = 0;
    void load() {
        void* lib = dlopen("libandroid.so", RTLD_NOW);
        if (!lib) return;
        auto manager = (Manager* (*)())dlsym(lib, "APerformanceHint_getManager");
        auto make = (Session* (*)(Manager*, const int32_t*, size_t, int64_t))dlsym(lib, "APerformanceHint_createSession");
        report = (decltype(report))dlsym(lib, "APerformanceHint_reportActualWorkDuration");
        target = (decltype(target))dlsym(lib, "APerformanceHint_updateTargetWorkDuration");
        if (!manager || !make || !report || !target) return;
        const int32_t self = gettid();
        if (Manager* m = manager()) session = make(m, &self, 1, want = 12000000);
        LOGI("performance hints %s", session ? "on" : "not offered");
    }
    void frame(int64_t took, int64_t period) {  // most of the period is for the graphics chip and the screen
        if (!session || took <= 0) return;
        if (const int64_t w = period * 7 / 10; w != want) target(session, want = w);
        report(session, took);
    }
} hints;

// Fences tell when the graphics chip has finished a frame
static struct Fences {
    PFNEGLCREATESYNCKHRPROC make = nullptr;
    PFNEGLDESTROYSYNCKHRPROC drop = nullptr;
    PFNEGLCLIENTWAITSYNCKHRPROC wait = nullptr;
    EGLSyncKHR last = EGL_NO_SYNC_KHR, before = EGL_NO_SYNC_KHR;
    void load() {
        make = (PFNEGLCREATESYNCKHRPROC)eglGetProcAddress("eglCreateSyncKHR");
        drop = (PFNEGLDESTROYSYNCKHRPROC)eglGetProcAddress("eglDestroySyncKHR");
        wait = (PFNEGLCLIENTWAITSYNCKHRPROC)eglGetProcAddress("eglClientWaitSyncKHR");
        const char* ext = eglQueryString(eglGetDisplay(EGL_DEFAULT_DISPLAY), EGL_EXTENSIONS);
        if (!drop || !wait || !ext || !strstr(ext, "EGL_KHR_fence_sync")) make = nullptr;
    }
    void clear() {
        for (EGLSyncKHR* f : {&last, &before}) { if (*f != EGL_NO_SYNC_KHR) drop(video.dpy, *f); *f = EGL_NO_SYNC_KHR; }
    }
    void mark() {  // after the last draw call of a frame
        if (!make) return;
        if (before != EGL_NO_SYNC_KHR) drop(video.dpy, before);
        before = last;
        last = make(video.dpy, EGL_SYNC_FENCE_KHR, nullptr);
    }
    bool done(EGLSyncKHR f, int64_t ns) { return f == EGL_NO_SYNC_KHR || wait(video.dpy, f, 0, ns > 0 ? EGLTimeKHR(ns) : 0) != EGL_TIMEOUT_EXPIRED_KHR; }
} fences;
static void fencesClear() { fences.clear(); }

void android_main(android_app* app) {
    int64_t t0 = nowNs();
    app->onAppCmd = onCmd;
    app->onInputEvent = onInput;
    app->inputPollSource.process = onEvents;
    ANativeActivity_setWindowFlags(app->activity, AWINDOW_FLAG_KEEP_SCREEN_ON | AWINDOW_FLAG_FULLSCREEN, 0);
    setpriority(PRIO_PROCESS, 0, -8);
    prctl(PR_SET_TIMERSLACK, 1000);  // wake up when asked to, not up to 50 microseconds later
    timeline.load();
    video.load();
    hints.load();
    gfx::prepare();
    app->activity->vm->AttachCurrentThread(&env, nullptr);
    network.init(app->activity);
    game.init(app->activity->internalDataPath, nowNs());
    LOGI("ready in %.1f ms", (nowNs() - t0) / 1e6);

    fences.load();

    int64_t due = 0, mark = nowNs();
    int frames = 0, ticks = 0;
    int64_t simTime = 0;
    bool closing = false, beatAsked = false;
    int64_t spent = 0;      // of the processor, by this thread, up to the last count
    int64_t work = 0;       // time on the processor for a frame
    int64_t hold = 0;       // when frames follow each other as fast as they can: how long to wait before looking at the input
    while (!app->destroyRequested) {
        bool active = haveWindow && resumed && (focused || game.online());

        // 1. Frame limiter. It waits before input is read, so input stays fresh.
        const int limit = game.frameLimit();
        if (active && limit) {
            int64_t n = nowNs();
            due += 1000000000 / limit;
            if (due <= n) due = n; else sleepUntil(due);
        }

        android_poll_source* src = nullptr;
        // Skipped when frames take too long to make the next beat anyway
        if (active && !limit && cfg.on(S_VSYNC) && work < 11000000) {
            if (!beatAsked) { timeline.next(); beatAsked = true; }
            for (int64_t end = nowNs() + 25000000; !beat && nowNs() < end && !app->destroyRequested && haveWindow && resumed && (focused || game.online());) {
                src = nullptr;
                if (ALooper_pollOnce(8, nullptr, nullptr, (void**)&src) >= 0 && src) src->process(app, src);
            }
        }
        if (beat) {
            beat = beatAsked = false;
            const int64_t n = nowNs(), start = deadline - cost - SPARE;
            if (active && deadline && start > n && start < n + 30000000) {
                // Ticks whose time is over need not wait for that: what they do now, they need not do in a hurry later
                if (start > n + 2000000) {
                    int got;
                    while ((got = ALooper_pollOnce(0, nullptr, nullptr, (void**)&src)) >= 0 || got == ALOOPER_POLL_CALLBACK) {
                        if (got >= 0 && src) src->process(app, src);
                        src = nullptr;
                        if (app->destroyRequested || !haveWindow) break;
                    }
                    if (haveWindow && resumed && (focused || game.online())) ticks += game.ahead(nowNs() - 1500000);
                }
                sleepUntil(start);
            }
        } else if (active && !limit && hold > 200000) sleepUntil(nowNs() + hold);

        // 2. Input and system events. Blocks, using no CPU, while in the background.
        src = nullptr;
        int r;
        while ((r = ALooper_pollOnce(active ? 0 : -1, nullptr, nullptr, (void**)&src)) >= 0 || r == ALOOPER_POLL_CALLBACK) {
            if (r >= 0 && src) src->process(app, src);
            src = nullptr;
            if (app->destroyRequested) break;
            active = haveWindow && resumed && (focused || game.online());
        }
        if (app->destroyRequested) break;
        if (!active) continue;

        static int64_t looked = 0;
        if (nowNs() - looked > 1000000000) { looked = nowNs(); lookAround(); }

        // 3. Physics and controls: every tick that is due
        int64_t a = nowNs();
        ticks += game.update(a);
        network.keep(game.online());
        simTime += nowNs() - a;

        // 4. Graphics
        if (game.quit && !closing) { closing = true; ANativeActivity_finish(app->activity); }
        if (game.videoChanged) { game.videoChanged = false; fences.clear(); haveWindow = video.open(app->window); if (!haveWindow) continue; }
        if (audioLost) audioStart();
        game.render(video.w, video.h);
        fences.mark();
        work = nowNs() - a;
        hints.frame(work, limit ? 1000000000 / limit : screen.period > 0 ? screen.period : 16666667);
        if (!eglSwapBuffers(video.dpy, video.surf)) {
            EGLint err = eglGetError();
            LOGI("swap failed %x", err);
            fences.clear();
            if (err == EGL_CONTEXT_LOST) video.close(true);
            haveWindow = video.open(app->window);
        } else if (fences.make) {
            // At most one frame may wait behind the one being drawn, or input would show later and later.
            // With time to spare before the next beat, this frame's own finish is awaited and timed.
            const int64_t before = nowNs();
            fences.done(fences.before, 50000000);
            // Waiting here means that the picture was begun too early, and with it that its look at the input was. The next
            // one waits first instead, by nearly as much, so that the graphics chip still never runs out of work
            const int64_t waited = nowNs() - before;
            hold += waited > 800000 ? (waited - 800000) / 4 : -hold / 4;
            if (hold > 12000000) hold = 12000000;
            if (!limit && cfg.on(S_VSYNC) && deadline) {
                const bool ok = fences.done(fences.last, deadline - nowNs());
                const int64_t took = ok ? nowNs() - a : 16000000;
                cost = took > cost ? took : cost - (cost - took) / 32;  // quick to grow, slow to shrink
                if (cost > 16000000) cost = 16000000;
            }
        }

        // From the press to the picture that shows it, for the counter in the corner
        if (input.pressed) {
            const float lag = (nowNs() - input.pressed) / 1e6f;
            input.pressed = 0;
            if (lag < 500) game.stats.lagMs = game.stats.lagMs > 0 ? game.stats.lagMs + (lag - game.stats.lagMs) / 8 : lag;
#ifdef TEST_LAG
            LOGI("lag %.1f ms, hold %.1f ms", lag, hold / 1e6);
#endif
        }

        frames++;
        int64_t span = nowNs() - mark;
        if (span > 500000000) {
            game.stats.fps = frames * 1e9f / span;
            game.stats.ticks = int(ticks * 1e9 / span + .5);
            game.stats.simMs = simTime / 1e6f / (ticks ? ticks : 1);
            // Resolution that follows what the graphics chip can do
            static bool wasRacing = false, wasLoading = false;
            int step = cfg.i(S_STEP);
            const float cpu = (threadNs() - spent) / 1e6f / frames;  // not the clock: drawing also waits in there for a free picture
            spent = threadNs();
            const float want = limit ? fminf(limit, 60) : screen.period > 0 && cfg.on(S_VSYNC) ? fminf(1e9f / screen.period, 60) : 60;
            if (video.hdr) {
                // Every new surface makes the TV start HDR over, black for a moment. So nothing changes on the way, but if a race
                // stays slow, HDR goes, once and for all until somebody asks for it again
                if (game.racing()) {
                    if (!wasRacing) governor.begin();
#ifdef TEST_HDR
                    const float cpu = 0;  // the emulator's processor is always the slow one
#endif
                    if (governor.look(0, game.stats.fps, want, cpu, 0)) {
                        governor = Governor();
                        cfg.v[S_HDR] = 0;
                        game.hdrSlow = game.videoChanged = true;
                        LOGI("HDR is too slow here: off");
                        game.tell(0, 0xffffff, "HDR OFF: IT RAN TOO SLOWLY");
                    }
                }
            } else if (cfg.on(S_SMOOTH) && game.racing()) {
                if (!wasRacing) governor.begin();
                step = governor.look(step, game.stats.fps, want, cpu, deadline && !limit && cost < 16000000 ? cost * want / 1e9f : 0);
            } else if (cfg.on(S_SMOOTH) && game.loading() && !wasLoading) step = governor.load(step);
            wasRacing = game.racing(); wasLoading = game.loading();
            if (step != cfg.i(S_STEP)) { cfg.v[S_STEP] = float(step); game.videoChanged = true; LOGI("picture: step %d", step); }
            if (cfg.on(S_SHOW_FPS)) LOGI("%.1f fps, %d ticks/s, %.3f ms per tick, frame done in %.1f ms, input shown after %.1f ms", game.stats.fps, game.stats.ticks, game.stats.simMs, double(cost < 16000000 ? cost : work) / 1e6, game.stats.lagMs);
            frames = ticks = 0;
            simTime = 0;
            mark = nowNs();
        }
    }
    game.pause();  // saves settings
    audioStop();
    video.close(true);
    _exit(0);      // hand all memory back at once instead of staying cached
}
