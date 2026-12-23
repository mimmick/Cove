// Android shell: window, input, audio device and frame pacing. No Java.
#include "audio.h"
#include "game.h"
#include <EGL/egl.h>
#include <aaudio/AAudio.h>
#include <android/choreographer.h>
#include <android/log.h>
#include <android/window.h>
#include <android_native_app_glue.h>
#include <atomic>
#include <cerrno>
#include <ctime>
#include <sys/resource.h>
#include <unistd.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "Boostline", __VA_ARGS__)

static int64_t nowNs() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);  // same clock as input event times
    return int64_t(t.tv_sec) * 1000000000 + t.tv_nsec;
}
static void sleepUntil(int64_t t) {
    timespec s{time_t(t / 1000000000), long(t % 1000000000)};
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &s, nullptr) == EINTR) {}
}

static Game game;

// ---- Video ----------------------------------------------------------------
static struct Video {
    EGLDisplay dpy = EGL_NO_DISPLAY;
    EGLConfig conf = nullptr;
    EGLSurface surf = EGL_NO_SURFACE;
    EGLContext ctx = EGL_NO_CONTEXT;
    EGLint w = 0, h = 0;
    int msaa = -1;

    bool choose(int samples) {
        const int depths[] = {24, 16};
        for (int s = samples; ; s = s > 2 ? 2 : 0) {
            for (int d : depths) {
                const EGLint a[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
                                    EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, d,
                                    EGL_SAMPLE_BUFFERS, s ? 1 : 0, EGL_SAMPLES, s, EGL_NONE};
                EGLint n = 0;
                if (eglChooseConfig(dpy, a, &conf, 1, &n) && n > 0) return true;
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
        close(want != msaa);
        if (ctx == EGL_NO_CONTEXT && !choose(want)) return false;
        msaa = want;
        // Draw at the chosen height and let the display hardware scale it up
        ANativeWindow_setBuffersGeometry(win, 0, 0, 0);
        int ww = ANativeWindow_getWidth(win), wh = ANativeWindow_getHeight(win), rh = RES_HEIGHTS[cfg.i(S_RESOLUTION)];
        if (ww < 1 || wh < 1) return false;
        if (rh > wh) rh = wh;
        EGLint fmt = 0;
        eglGetConfigAttrib(dpy, conf, EGL_NATIVE_VISUAL_ID, &fmt);
        ANativeWindow_setBuffersGeometry(win, (rh * ww / wh + 1) & ~1, rh, fmt);
        surf = eglCreateWindowSurface(dpy, conf, win, nullptr);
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
        LOGI("video %dx%d, %dx MSAA, swap interval %d %s", w, h, samples, cfg.on(S_VSYNC) ? 1 : 0, ok ? "ok" : "refused");
        return !fresh || gfx::init();
    }
} video;

// ---- Audio ----------------------------------------------------------------
static AAudioStream* stream = nullptr;
static std::atomic<bool> audioLost{false};
static aaudio_data_callback_result_t audioData(AAudioStream* s, void*, void* out, int32_t n) {
    audio::render((float*)out, n, AAudioStream_getSampleRate(s));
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
    AAudioStreamBuilder_setDataCallback(b, audioData, nullptr);
    AAudioStreamBuilder_setErrorCallback(b, [](AAudioStream*, void*, aaudio_result_t) { audioLost = true; }, nullptr);
    if (AAudioStreamBuilder_openStream(b, &stream) != AAUDIO_OK) stream = nullptr;
    else AAudioStream_requestStart(stream);
    AAudioStreamBuilder_delete(b);
}

// ---- Input ----------------------------------------------------------------
static void setAxis(int64_t t, int a, float v) {
    static float last[AX_COUNT];
    if (v == last[a]) return;
    last[a] = v;
    input.push({t, uint16_t(AXIS_FLAG | a), true, v});
}
static void setHat(int64_t t, int neg, int pos, float v, int& state) {
    int s = v > .5f ? 1 : v < -.5f ? -1 : 0;
    if (s == state) return;
    if (state) input.push({t, uint16_t(state > 0 ? pos : neg), true, 0});
    if (s) input.push({t, uint16_t(s > 0 ? pos : neg), true, 1});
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
        bool pad = AInputEvent_getSource(e) & (AINPUT_SOURCE_GAMEPAD & ~AINPUT_SOURCE_CLASS_BUTTON);
        if (act == AKEY_EVENT_ACTION_MULTIPLE || (act == AKEY_EVENT_ACTION_DOWN && AKeyEvent_getRepeatCount(e))) return 1;
        input.push({AKeyEvent_getEventTime(e), uint16_t(code), pad, act == AKEY_EVENT_ACTION_DOWN ? 1.f : 0.f});
        return 1;
    }
    if ((AInputEvent_getSource(e) & AINPUT_SOURCE_JOYSTICK) != AINPUT_SOURCE_JOYSTICK) return 0;
    // Batched events carry older samples too. Each keeps its own timestamp.
    size_t hist = AMotionEvent_getHistorySize(e);
    static int hatX = 0, hatY = 0;
    for (size_t i = 0; i <= hist; i++) {
        bool cur = i == hist;
        int64_t t = cur ? AMotionEvent_getEventTime(e) : AMotionEvent_getHistoricalEventTime(e, i);
        auto ax = [&](int a) { return cur ? AMotionEvent_getAxisValue(e, a, 0) : AMotionEvent_getHistoricalAxisValue(e, a, 0, i); };
        setAxis(t, AX_LX, ax(AMOTION_EVENT_AXIS_X));
        setAxis(t, AX_LY, ax(AMOTION_EVENT_AXIS_Y));
        setAxis(t, AX_RX, ax(AMOTION_EVENT_AXIS_Z));
        setAxis(t, AX_RY, ax(AMOTION_EVENT_AXIS_RZ));
        setAxis(t, AX_LT, fmaxf(ax(AMOTION_EVENT_AXIS_LTRIGGER), ax(AMOTION_EVENT_AXIS_BRAKE)));
        setAxis(t, AX_RT, fmaxf(ax(AMOTION_EVENT_AXIS_RTRIGGER), ax(AMOTION_EVENT_AXIS_GAS)));
        setHat(t, key::DPAD_LEFT, key::DPAD_RIGHT, ax(AMOTION_EVENT_AXIS_HAT_X), hatX);
        setHat(t, key::DPAD_UP, key::DPAD_DOWN, ax(AMOTION_EVENT_AXIS_HAT_Y), hatY);
    }
    return 1;
}

// ---- Lifecycle ------------------------------------------------------------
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
        haveWindow = video.open(app->window);
        game.resync(nowNs());
        break;
    case APP_CMD_TERM_WINDOW: haveWindow = false; video.close(false); break;
    case APP_CMD_GAINED_FOCUS: focused = true; game.resync(nowNs()); break;
    case APP_CMD_LOST_FOCUS: focused = false; game.pause(); break;
    case APP_CMD_RESUME: resumed = true; audioStart(); break;
    case APP_CMD_PAUSE: resumed = false; game.pause(); audioStop(); break;
    case APP_CMD_LOW_MEMORY: LOGI("system is low on memory"); break;
    }
}

// ---- Frame pacing ---------------------------------------------------------
// With v-sync on, starting each frame at the display's own beat keeps finished
// frames from queueing up, which would show every button press a frame or two late.
static bool beat = false;
static void onBeat(long, void*) { beat = true; }

void android_main(android_app* app) {
    int64_t t0 = nowNs();
    app->onAppCmd = onCmd;
    app->onInputEvent = onInput;
    ANativeActivity_setWindowFlags(app->activity, AWINDOW_FLAG_KEEP_SCREEN_ON | AWINDOW_FLAG_FULLSCREEN, 0);
    setpriority(PRIO_PROCESS, 0, -8);
    gfx::prepare();
    game.init(app->activity->internalDataPath, nowNs());
    LOGI("ready in %.1f ms", (nowNs() - t0) / 1e6);

    int64_t due = 0, mark = nowNs();
    int frames = 0, ticks = 0;
    int64_t simTime = 0;
    bool closing = false, beatAsked = false;
    int64_t work = 0;
    while (!app->destroyRequested) {
        bool active = haveWindow && focused && resumed;

        // 1. Frame limiter. It waits before input is read, so input stays fresh.
        int limit = FPS_LIMITS[cfg.i(S_FPS_LIMIT)];
        if (active && limit) {
            int64_t n = nowNs();
            due += 1000000000 / limit;
            if (due <= n) due = n; else sleepUntil(due);
        }

        // Skipped when frames take too long to make the next beat anyway
        if (active && !limit && cfg.on(S_VSYNC) && work < 11000000) {
            if (!beatAsked) { AChoreographer_postFrameCallback(AChoreographer_getInstance(), onBeat, nullptr); beatAsked = true; }
            for (int64_t end = nowNs() + 25000000; !beat && nowNs() < end && !app->destroyRequested && haveWindow && focused && resumed;) {
                android_poll_source* src = nullptr;
                if (ALooper_pollOnce(8, nullptr, nullptr, (void**)&src) >= 0 && src) src->process(app, src);
            }
        }
        if (beat) beat = beatAsked = false;

        // 2. Input and system events. Blocks, using no CPU, while in the background.
        android_poll_source* src = nullptr;
        int r;
        while ((r = ALooper_pollOnce(active ? 0 : -1, nullptr, nullptr, (void**)&src)) >= 0 || r == ALOOPER_POLL_CALLBACK) {
            if (r >= 0 && src) src->process(app, src);
            src = nullptr;
            if (app->destroyRequested) break;
            active = haveWindow && focused && resumed;
        }
        if (app->destroyRequested) break;
        if (!active) continue;

        // 3. Physics and controls: every 120 Hz tick that is due
        int64_t a = nowNs();
        ticks += game.update(a);
        simTime += nowNs() - a;

        // 4. Graphics
        if (game.quit && !closing) { closing = true; ANativeActivity_finish(app->activity); }
        if (game.videoChanged) { game.videoChanged = false; haveWindow = video.open(app->window); if (!haveWindow) continue; }
        if (audioLost) audioStart();
        game.render(video.w, video.h);
        work = nowNs() - a;
        if (!eglSwapBuffers(video.dpy, video.surf)) {
            EGLint err = eglGetError();
            LOGI("swap failed %x", err);
            if (err == EGL_CONTEXT_LOST) video.close(true);
            haveWindow = video.open(app->window);
        }

        frames++;
        int64_t span = nowNs() - mark;
        if (span > 500000000) {
            game.stats.fps = frames * 1e9f / span;
            game.stats.ticks = int(ticks * 1e9 / span + .5);
            game.stats.simMs = simTime / 1e6f / (ticks ? ticks : 1);
            if (cfg.on(S_SHOW_FPS)) LOGI("%.1f fps, %d ticks/s, %.3f ms per tick", game.stats.fps, game.stats.ticks, game.stats.simMs);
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
