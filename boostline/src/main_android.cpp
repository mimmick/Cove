// Android shell: window, input, audio device and frame pacing. No Java.
#include "audio.h"
#include "devices.h"
#include "../../lan/android.h"
#include "game.h"
#include "governor.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <aaudio/AAudio.h>
#include <android/choreographer.h>
#include <android/data_space.h>
#include <android/log.h>
#include <android/window.h>
#include <android_native_app_glue.h>
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <ctime>
#include <dlfcn.h>
#include <initializer_list>
#include <sys/resource.h>
#include <unistd.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "Boostline", __VA_ARGS__)

static int64_t nowNs() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);  // same clock as input event times
    return int64_t(t.tv_sec) * 1000000000 + t.tv_nsec;
}
static int64_t workedNs() {  // how long this thread has kept a processor busy so far. Waiting for the graphics chip does not count
    timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return int64_t(t.tv_sec) * 1000000000 + t.tv_nsec;
}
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
    int32_t (*space)(ANativeWindow*, int32_t) = nullptr;  // tells the system what the numbers in the picture mean. Android 9 and later
    void load() { if (void* lib = dlopen("libandroid.so", RTLD_NOW)) space = (decltype(space))dlsym(lib, "ANativeWindow_setBuffersDataSpace"); }
    PFNEGLGETCOMPOSITORTIMINGANDROIDPROC compositor = nullptr;  // says when the system puts the next picture together. Android 8 and later

    // When a frame that starts now has to be finished, and how long a refresh lasts
    bool timing(int64_t& deadline, int64_t& every) {
        const EGLint what[] = {EGL_COMPOSITE_DEADLINE_ANDROID, EGL_COMPOSITE_INTERVAL_ANDROID};
        EGLnsecsANDROID v[2] = {};
        if (!compositor || surf == EGL_NO_SURFACE || !compositor(dpy, surf, 2, what, v) || v[0] <= 0 || v[1] < 4000000 || v[1] > 50000000) return false;
        deadline = v[0];
        every = v[1];
        return true;
    }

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
            const char* ext = eglQueryString(dpy, EGL_EXTENSIONS);
            if (ext && strstr(ext, "EGL_ANDROID_get_frame_timestamps")) compositor = (PFNEGLGETCOMPOSITORTIMINGANDROIDPROC)eglGetProcAddress("eglGetCompositorTimingANDROID");
        }
        int want = MSAA_SAMPLES[cfg.i(S_MSAA)];
        int deep = space && game.hdrScreen ? cfg.i(S_HDR) : 0;
        close(want != msaa || deep != hdr);
        if (ctx == EGL_NO_CONTEXT) {
            if (deep && !choose(want, 10)) deep = 0, game.hdrScreen = false;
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
            const int32_t e = space(win, hdr ? ADATASPACE_BT2020_HLG : ADATASPACE_UNKNOWN);
            if (hdr && e) { LOGI("no HDR: %d", e); game.hdrScreen = false; close(true); return open(win); }
        }
        bool fresh = ctx == EGL_NO_CONTEXT;
        if (fresh) {
            const EGLint a[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
            ctx = eglCreateContext(dpy, conf, EGL_NO_CONTEXT, a);
        }
        if (surf != EGL_NO_SURFACE && compositor) eglSurfaceAttrib(dpy, surf, EGL_TIMESTAMPS_ANDROID, EGL_TRUE);
        if (surf == EGL_NO_SURFACE || !eglMakeCurrent(dpy, surf, surf, ctx)) { LOGI("EGL error %x", eglGetError()); close(true); return false; }
        eglQuerySurface(dpy, surf, EGL_WIDTH, &w);
        eglQuerySurface(dpy, surf, EGL_HEIGHT, &h);
        // 1 waits for the display. 0 is immediate: the swap returns at once and
        // Android shows the newest finished frame at each refresh.
        EGLBoolean ok = eglSwapInterval(dpy, cfg.on(S_VSYNC) ? 1 : 0);
        EGLint samples = 0;
        eglGetConfigAttrib(dpy, conf, EGL_SAMPLES, &samples);
        LOGI("video %dx%d, %dx MSAA, %s, swap interval %d %s", w, h, samples, hdr ? "HDR" : "normal colours", cfg.on(S_VSYNC) ? 1 : 0, ok ? "ok" : "refused");
        if (!fresh) return true;
        if (!gfx::init(hdr)) return false;
        gfx::warm();
        return true;
    }
} video;

// ---- Audio ----------------------------------------------------------------
static AAudioStream* stream = nullptr;
static std::atomic<bool> audioLost{false};
static aaudio_data_callback_result_t audioData(AAudioStream* s, void*, void* out, int32_t n) {
    audio::render((float*)out, n, AAudioStream_getSampleRate(s), AAudioStream_getChannelCount(s));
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
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setSharingMode(b, AAUDIO_SHARING_MODE_EXCLUSIVE);  // skips the system mixer where allowed
    AAudioStreamBuilder_setDataCallback(b, audioData, nullptr);
    AAudioStreamBuilder_setErrorCallback(b, [](AAudioStream*, void*, aaudio_result_t) { audioLost = true; }, nullptr);
    if (AAudioStreamBuilder_openStream(b, &stream) != AAUDIO_OK) stream = nullptr;
    else {
        AAudioStream_setBufferSizeInFrames(stream, 2 * AAudioStream_getFramesPerBurst(stream));
        AAudioStream_requestStart(stream);
        LOGI("audio %d Hz, %d channels, buffer %d of %d frames", AAudioStream_getSampleRate(stream), AAudioStream_getChannelCount(stream), AAudioStream_getBufferSizeInFrames(stream), AAudioStream_getBufferCapacityInFrames(stream));
    }
    AAudioStreamBuilder_delete(b);
}

// ---- Input ----------------------------------------------------------------
static int64_t stickAge = 0;  // the longest that a stick movement took to get here
static bool forget = false;  // after losing the focus, since releases may have been missed
struct Device {  // what each controller last reported, since sticks and D-pads repeat themselves
    int32_t id;
    float last[AX_COUNT];
    int hatX, hatY;
    bool known, sticks, shifted;
};
static Device& device(int32_t id) {
    static Device all[16];
    static int next = 0;
    if (forget) { forget = false; for (Device& d : all) { memset(d.last, 0, sizeof d.last); d.hatX = d.hatY = 0; } }
    for (Device& d : all) if (d.id == id) return d;
    Device& d = all[next++ & 15];
    DeviceInfo info{};
    const bool known = deviceInfo && deviceInfo(id, info);
    d = {id, {}, 0, 0, known, info.pads > 0, info.shifted};
    return d;
}
static void setAxis(int64_t t, Device& d, int a, float v) {
    if (v == d.last[a]) return;
    d.last[a] = v;
    input.push({t, uint16_t(AXIS_FLAG | a), true, v, d.id});
}
static void setHat(int64_t t, const Device& d, int neg, int pos, float v, int& state) {
    int s = v > .5f ? 1 : v < -.5f ? -1 : 0;
    if (s == state) return;
    if (state) input.push({t, uint16_t(state > 0 ? pos : neg), true, 0, d.id});
    if (s) input.push({t, uint16_t(s > 0 ? pos : neg), true, 1, d.id});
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
        // Some TV remotes call themselves gamepads. Without sticks they are not
        bool pad = AInputEvent_getSource(e) & (AINPUT_SOURCE_GAMEPAD & ~AINPUT_SOURCE_CLASS_BUTTON);
        const Device& d = device(AInputEvent_getDeviceId(e));
        if (pad && d.known && code < AKEYCODE_BUTTON_A) pad = d.sticks;
        if (d.shifted) code = unshift(uint16_t(code));
        if (act == AKEY_EVENT_ACTION_MULTIPLE || (act == AKEY_EVENT_ACTION_DOWN && AKeyEvent_getRepeatCount(e))) return 1;
        input.push({AKeyEvent_getEventTime(e), uint16_t(code), pad, act == AKEY_EVENT_ACTION_DOWN ? 1.f : 0.f, AInputEvent_getDeviceId(e)});
        return 1;
    }
    if ((AInputEvent_getSource(e) & AINPUT_SOURCE_JOYSTICK) != AINPUT_SOURCE_JOYSTICK) return 0;
    // Batched events carry older samples too. Each keeps its own timestamp.
    size_t hist = AMotionEvent_getHistorySize(e);
    Device& d = device(AInputEvent_getDeviceId(e));
    stickAge = std::max(stickAge, nowNs() - (hist ? AMotionEvent_getHistoricalEventTime(e, 0) : AMotionEvent_getEventTime(e)));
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

// The glue's own version offers every key to the on-screen keyboard first and only gets it back a frame later. A game has no use for that
static void onEvents(android_app* app, android_poll_source*) {
    AInputEvent* e = nullptr;
    while (app->inputQueue && AInputQueue_getEvent(app->inputQueue, &e) >= 0) AInputQueue_finishEvent(app->inputQueue, e, onInput(app, e));
}

// ---- Lifecycle ------------------------------------------------------------
static void fencesClear();
static bool haveWindow = false, focused = false, resumed = false;
static lan::Android network;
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
        game.hdrScreen = devices::takesHdr(app->activity);
        haveWindow = video.open(app->window);
        game.resync(nowNs());
        break;
    case APP_CMD_TERM_WINDOW: haveWindow = false; fencesClear(); video.close(false); break;
    case APP_CMD_GAINED_FOCUS: focused = true; devices::unbuffer(app->activity); game.resync(nowNs()); break;
    case APP_CMD_LOST_FOCUS: focused = false; forget = true; game.pause(); break;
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
static void onBeat(long, void*) { beat = true; deadline = 0; }
static int64_t (*finishBy)(const void*, size_t) = nullptr;
static void onTimeline(const void* d, void*) { beat = true; deadline = finishBy(d, 0); }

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

// Android 13 and later can be told how long each frame's work took and should take, and set the processor's speed to match
static struct Hints {
    struct Session;
    void* manager = nullptr;
    Session* (*create)(void*, const int32_t*, size_t, int64_t) = nullptr;
    int (*tell)(Session*, int64_t) = nullptr;
    int (*aim)(Session*, int64_t) = nullptr;
    Session* session = nullptr;
    int64_t target = 0;
    void load() {
        void* lib = android_get_device_api_level() >= 33 ? dlopen("libandroid.so", RTLD_NOW) : nullptr;  // Android 12 has an unfinished one
        if (!lib) return;
        auto get = (void* (*)())dlsym(lib, "APerformanceHint_getManager");
        create = (decltype(create))dlsym(lib, "APerformanceHint_createSession");
        tell = (decltype(tell))dlsym(lib, "APerformanceHint_reportActualWorkDuration");
        aim = (decltype(aim))dlsym(lib, "APerformanceHint_updateTargetWorkDuration");
        if (get && create && tell && aim) manager = get();
    }
    void report(int64_t work, int64_t refresh) {
        if (!manager || work <= 0) return;
        const int64_t want = (refresh > 0 ? refresh : 16666667) / 2;  // the graphics chip needs the other half
        if (!session) {
            const int32_t me = gettid();
            session = create(manager, &me, 1, target = want);
            LOGI("performance hints: %s", session ? "on" : "not on this device");
            if (!session) { manager = nullptr; return; }
        }
        if (llabs(want - target) > 1000000) aim(session, target = want);
        tell(session, work);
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
    timeline.load();
    video.load();
    devices::init(app->activity);
    network.init(app->activity);
    gfx::prepare();
    game.init(app->activity->internalDataPath, nowNs());
    LOGI("ready in %.1f ms", (nowNs() - t0) / 1e6);

    fences.load();
    hints.load();

    int64_t due = 0, mark = nowNs();
    int frames = 0, ticks = 0;
    int64_t simTime = 0, worked = workedNs();
    bool wasPlaying = false;
    bool closing = false, beatAsked = false;
    int64_t spare = 3000000, refresh = 0, swapped = 0, hold = 0;  // how early to be done, how long a refresh lasts, the last swap, and how long to put off a frame
    int missed = 0, spans = 0;
    bool late = false;
    int64_t work = 0, cost = 1000000000;  // time on the processor, and until the graphics chip is done too
    while (!app->destroyRequested) {
        bool active = haveWindow && resumed && (focused || game.online());

        // 1. Frame limiter. It waits before input is read, so input stays fresh.
        int limit = FPS_LIMITS[cfg.i(S_FPS_LIMIT)];
        if (active && limit) {
            int64_t n = nowNs();
            due += 1000000000 / limit;
            if (due <= n) due = n; else sleepUntil(due);
        }

        // Skipped when frames take too long to make the next beat anyway
        if (active && !limit && cfg.on(S_VSYNC) && work < 11000000) {
            if (!beatAsked) { timeline.next(); beatAsked = true; }
            for (int64_t end = nowNs() + 25000000; !beat && nowNs() < end && !app->destroyRequested && haveWindow && resumed && (focused || game.online());) {
                android_poll_source* src = nullptr;
                if (ALooper_pollOnce(8, nullptr, nullptr, (void**)&src) >= 0 && src) src->process(app, src);
            }
        }
        if (beat) {
            beat = beatAsked = false;
            const int64_t n = nowNs();
            int64_t every = 0;
            if (active && !finishBy && video.timing(deadline, every)) {
                // Before Android 13 the system's next picture is what to be in time for, or the one after it if that is too soon
                timeline.next();
                beatAsked = true;
                if (deadline < n) deadline += (n - deadline) / every * every + every;
                if (deadline < n + cost + spare && cost + spare < every * 9 / 10) deadline += every;
                refresh = every;
            }
            const int64_t start = deadline - cost - spare;
            late = active && deadline && start > n && start < n + 30000000;
            if (late) sleepUntil(start);
        } else if (active && !limit && !cfg.on(S_VSYNC) && hold > 0) sleepUntil(nowNs() + hold);

        // 2. Input and system events. Blocks, using no CPU, while in the background.
        android_poll_source* src = nullptr;
        int r;
        while ((r = ALooper_pollOnce(active ? 0 : -1, nullptr, nullptr, (void**)&src)) >= 0 || r == ALOOPER_POLL_CALLBACK) {
            if (r >= 0 && src) src->process(app, src);
            src = nullptr;
            if (app->destroyRequested) break;
            active = haveWindow && resumed && (focused || game.online());
        }
        if (app->destroyRequested) break;
        if (!active) continue;

        // 3. Physics and controls: every 120 Hz tick that is due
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
        hints.report(work, refresh);
        if (!eglSwapBuffers(video.dpy, video.surf)) {
            EGLint err = eglGetError();
            LOGI("swap failed %x", err);
            fences.clear();
            if (err == EGL_CONTEXT_LOST) video.close(true);
            haveWindow = video.open(app->window);
        } else if (fences.make) {
            // At most one frame may wait behind the one being drawn, or input would show later and later.
            // With time to spare before the next beat, this frame's own finish is awaited and timed.
            const int64_t w = nowNs();
            fences.done(fences.before, 50000000);
            // Without v-sync, whenever the graphics chip is what takes longest, the next frame would only wait here with input
            // that gets older. So it starts later instead, by as much as leaves a millisecond of waiting: as many frames, sooner seen
            const int64_t waited = nowNs() - w;
            hold = waited < 200000 ? hold * 3 / 4 : std::clamp<int64_t>(hold + (waited - 1000000) / 5, 0, 20000000);
            if (!limit && cfg.on(S_VSYNC) && deadline) {
                const bool ok = fences.done(fences.last, deadline - nowNs());
                const int64_t took = ok ? nowNs() - a : 16000000;
                cost = took > cost ? took : cost - (cost - took) / 32;  // quick to grow, slow to shrink
                if (cost > 16000000) cost = 16000000;
            }
        }

        // Starting late must never cost a frame. If one is missed, leave more room, until in the end nothing is held back
        const int64_t shown = nowNs();
        if (late && refresh && shown - swapped > refresh * 3 / 2 && shown - swapped < refresh * 4) { if (++missed >= 3) { missed = 0; spare = std::min<int64_t>(spare + 1500000, 16000000); } }
        swapped = shown;
        late = false;

        frames++;
        int64_t span = nowNs() - mark;
        if (span > 500000000) {
            game.stats.fps = frames * 1e9f / span;
            game.stats.ticks = int(ticks * 1e9 / span + .5);
            game.stats.simMs = simTime / 1e6f / (ticks ? ticks : 1);
            if (cfg.on(S_SHOW_FPS)) LOGI("%.1f fps, %d ticks/s, %.3f ms per tick, frame done in %.1f ms, started %.1f ms later, %.1f ms to spare, sticks up to %.1f ms old", game.stats.fps, game.stats.ticks, game.stats.simMs, double(cost < 16000000 ? cost : work) / 1e6, hold / 1e6, spare / 1e6, stickAge / 1e6);
            stickAge = 0;
            // Resolution that follows what the graphics chip can do
            const float cpu = (workedNs() - worked) / 1e6f / frames;
            int step = cfg.i(S_STEP);
            if (cfg.on(S_SMOOTH) || video.hdr) {
                if (game.playing()) {
                    if (!wasPlaying) governor.begin();
                    const float want = limit ? fminf(limit, 60) : refresh > 0 && cfg.on(S_VSYNC) ? fminf(1e9f / refresh, 60) : 60;
                    const float share = deadline && !limit && cost < 16000000 ? cost * want / 1e9f : 0;
                    if (!video.hdr) step = governor.look(step, game.stats.fps, want, cpu, share);
                    else if (governor.look(0, game.stats.fps, want, cpu, share)) {
                        // Another resolution would make the screen start HDR again, with a flash. So HDR goes instead, once
                        cfg.v[S_HDR] = 0;
                        game.hdrSlow = game.videoChanged = true;
                        game.notice("HDR IS OFF: TOO SLOW HERE");
                        LOGI("HDR off: %.1f fps", game.stats.fps);
                    }
                } else if (wasPlaying && !video.hdr) step = governor.load(step);
            }
            wasPlaying = game.playing();
            if (step != cfg.i(S_STEP)) { cfg.v[S_STEP] = float(step); game.videoChanged = true; LOGI("picture: step %d", step); }
            worked = workedNs();
            frames = ticks = 0;
            simTime = 0;
            if (++spans % 20 == 0) missed = 0;  // three within ten seconds is too often
            mark = nowNs();
        }
    }
    game.pause();  // saves settings
    audioStop();
    video.close(true);
    _exit(0);      // hand all memory back at once instead of staying cached
}
