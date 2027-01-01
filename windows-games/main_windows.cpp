// Desktop shell of Boostline and Driftline: window, controllers, sound and frame pacing.
// SDL has the window, the input and the sound. ANGLE turns the OpenGL ES that both games draw with into Direct3D 11.
// build.sh compiles it once for each game, with that game's own headers.
#include "audio.h"
#include "game.h"
#include "governor.h"
#include "platform.h"
#include "../lan/lan.h"
#ifdef COVE_STEAMOS
#include <time.h>
#include <cstdlib>
#else
#include <EGL/egl.h>
#include <EGL/eglext.h>
#endif
#include <GLES3/gl3.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <string>
#ifndef COVE_STEAMOS
// After the games' own headers, since it claims a few of the names they use
#define POINTS WINDOWS_POINTS
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#undef POINTS
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#ifndef COVE_STEAMOS
// Laptops with two graphics chips: the fast one
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif
#define TEXT_OF_(x) #x
#define TEXT_OF(x) TEXT_OF_(x)
#define LOGI(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr), fflush(stderr))

static Game game;
static Governor governor;
static SDL_Window* window = nullptr;
static std::string folder;  // settings, records and the log
static bool full = true;

constexpr int64_t START = 1000000000000;  // the games take a time of 0 for "never"
static int64_t at(Uint64 sdl) { return START + int64_t(sdl); }
static int64_t nowNs() { return at(SDL_GetTicksNS()); }
static int64_t workedNs() {  // how long this thread has kept a processor busy
#ifdef COVE_STEAMOS
    timespec t{};
    return clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) ? 0 : t.tv_sec * 1000000000LL + t.tv_nsec;
#else
    FILETIME a, b, k, u;
    if (!GetThreadTimes(GetCurrentThread(), &a, &b, &k, &u)) return 0;
    auto t = [](FILETIME f) { return int64_t(uint64_t(f.dwHighDateTime) << 32 | f.dwLowDateTime) * 100; };
    return t(k) + t(u);
#endif
}

// ---- Video ----------------------------------------------------------------
// The games draw into a picture of their own, at the chosen height, which is then stretched over the window
static struct Video {
#ifdef COVE_STEAMOS
    SDL_GLContext ctx = nullptr;
#else
    EGLDisplay dpy = EGL_NO_DISPLAY;
    EGLConfig conf = nullptr;
    EGLSurface surf = EGL_NO_SURFACE;
    EGLContext ctx = EGL_NO_CONTEXT;
#endif
    GLuint fbo[2] = {}, colour = 0, depth = 0, picture = 0;  // fbo: the one drawn into, and the finished picture
    int w = 0, h = 0, ww = 0, wh = 0;
    GLsync last = nullptr, before = nullptr;

#ifdef COVE_STEAMOS
    bool open() {
        ctx = SDL_GL_CreateContext(window);
        if (!ctx) { LOGI("ES context: %s", SDL_GetError()); return false; }
#else
    bool display() {
        constexpr EGLint TYPE = 0x3203, D3D11 = 0x3208, D3D9 = 0x3207, GL = 0x320D, CHIP = 0x3209, HARDWARE = 0x320A, WARP = 0x320B;
        static const EGLint tries[][5] = {{TYPE, D3D11, CHIP, HARDWARE, EGL_NONE}, {TYPE, D3D11, CHIP, WARP, EGL_NONE}, {TYPE, GL, EGL_NONE}, {TYPE, D3D9, EGL_NONE}};
        auto get = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
        if (!get) return false;
        const char* only = SDL_getenv("GAME_RENDERER");  // to try one of them: 0 to 3
        for (int i = 0; i < 4; i++) {
            if (only && atoi(only) != i) continue;
            dpy = get(0x3202, (void*)EGL_DEFAULT_DISPLAY, tries[i]);
            if (dpy == EGL_NO_DISPLAY || !eglInitialize(dpy, nullptr, nullptr)) { LOGI("renderer %d: no, %x", i, eglGetError()); continue; }
            const EGLint a[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE};
            EGLint n = 0;
            const EGLint c[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
            if (eglChooseConfig(dpy, a, &conf, 1, &n) && n > 0 && (ctx = eglCreateContext(dpy, conf, EGL_NO_CONTEXT, c)) != EGL_NO_CONTEXT) return true;
            LOGI("renderer %d: no context, %x", i, eglGetError());
            eglTerminate(dpy);
        }
        dpy = EGL_NO_DISPLAY;
        return false;
    }
    bool open() {
        if (!display()) return false;
        HWND hwnd = (HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
        surf = eglCreateWindowSurface(dpy, conf, hwnd, nullptr);
        if (surf == EGL_NO_SURFACE || !eglMakeCurrent(dpy, surf, surf, ctx)) { LOGI("window surface: %x", eglGetError()); return false; }
#endif
        LOGI("graphics: %s, %s", glGetString(GL_RENDERER), glGetString(GL_VERSION));
        if (!size() || !gfx::init(0)) return false;
#ifdef BOOSTLINE
        gfx::warm();
#endif
        return true;
    }
    void close() {
#ifdef COVE_STEAMOS
        if (!ctx) return;
#else
        if (dpy == EGL_NO_DISPLAY) return;
#endif
        last = before = nullptr;
        fbo[0] = fbo[1] = colour = depth = picture = 0;  // these go with the context
#ifdef COVE_STEAMOS
        SDL_GL_DestroyContext(ctx);
        ctx = nullptr;
#else
        eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (surf != EGL_NO_SURFACE) eglDestroySurface(dpy, surf);
        if (ctx != EGL_NO_CONTEXT) eglDestroyContext(dpy, ctx);
        eglTerminate(dpy);
        dpy = EGL_NO_DISPLAY; surf = EGL_NO_SURFACE; ctx = EGL_NO_CONTEXT;
#endif
    }
    // Makes the picture anew, for another window or other settings
    bool size() {
        SDL_GetWindowSizeInPixels(window, &ww, &wh);
        if (ww < 16 || wh < 16) return false;
        int rh = std::min(RES_HEIGHTS[cfg.i(S_RESOLUTION)], wh);
        if (cfg.on(S_SMOOTH)) rh = std::max(std::min(rh, 360), int(rh * Governor::SCALE[cfg.i(S_STEP)] + .5f) & ~1);
        GLint most = 0, widest = 0;
        glGetIntegerv(GL_MAX_SAMPLES, &most);
        glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &widest);
        h = rh;
        w = std::min((rh * ww / wh + 1) & ~1, int(widest));
        const int samples = std::min(MSAA_SAMPLES[cfg.i(S_MSAA)], int(most));
        if (!fbo[0]) { glGenFramebuffers(2, fbo); glGenRenderbuffers(1, &colour); glGenRenderbuffers(1, &depth); }
        glDeleteTextures(1, &picture);  // the size of a texture made this way is final
        glGenTextures(1, &picture);
        GLint bound = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
        glBindTexture(GL_TEXTURE_2D, picture);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D, bound);  // the games keep theirs in place
        glBindFramebuffer(GL_FRAMEBUFFER, fbo[1]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, picture, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo[0]);
        glBindRenderbuffer(GL_RENDERBUFFER, colour);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colour);
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH24_STENCIL8, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
        const GLenum ok = glCheckFramebufferStatus(GL_FRAMEBUFFER);
#ifdef COVE_STEAMOS
        SDL_GL_SetSwapInterval(cfg.on(S_VSYNC) ? 1 : 0);
#else
        eglSwapInterval(dpy, cfg.on(S_VSYNC) ? 1 : 0);
#endif

        LOGI("video %dx%d in a window of %dx%d, %dx MSAA, v-sync %s%s", w, h, ww, wh, samples, cfg.on(S_VSYNC) ? "on" : "off", ok == GL_FRAMEBUFFER_COMPLETE ? "" : ", incomplete");
        return ok == GL_FRAMEBUFFER_COMPLETE;
    }
    void begin() { glBindFramebuffer(GL_FRAMEBUFFER, fbo[0]); }
    bool show() {
        glDisable(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo[0]);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo[1]);
        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        const GLenum done[] = {GL_COLOR_ATTACHMENT0, GL_DEPTH_STENCIL_ATTACHMENT};
        glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 2, done);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo[1]);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glBlitFramebuffer(0, 0, w, h, 0, 0, ww, wh, GL_COLOR_BUFFER_BIT, w == ww && h == wh ? GL_NEAREST : GL_LINEAR);
        if (before) glDeleteSync(before);
        before = last;
        last = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
#ifdef COVE_STEAMOS
        if (!SDL_GL_SwapWindow(window)) return false;
#else
        if (!eglSwapBuffers(dpy, surf)) return false;
#endif
        // At most one frame may wait behind the one being drawn, or input would show later and later
        if (before) glClientWaitSync(before, GL_SYNC_FLUSH_COMMANDS_BIT, 50000000);
        return true;
    }
    bool save(const char* file) {  // the finished picture, for the test
        SDL_Surface* s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
        if (!s) return false;
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo[1]);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, s->pixels);
        SDL_FlipSurface(s, SDL_FLIP_VERTICAL);
        const bool ok = SDL_SaveBMP(s, file);
        SDL_DestroySurface(s);
        return ok;
    }
} video;

// ---- Sound ----------------------------------------------------------------
static SDL_AudioStream* sound = nullptr;
#ifdef BOOSTLINE
constexpr int CHANNELS = 2;  // it is heard where things happen
#else
constexpr int CHANNELS = 1;
#endif
static std::atomic<float> loudest{0};  // for the test
static void SDLCALL feed(void*, SDL_AudioStream* s, int more, int) {
    float t[512];
    for (int n = more / int(sizeof *t); n > 0;) {
        const int k = std::min(n, 512);
#ifdef BOOSTLINE
        audio::render(t, k / CHANNELS, 48000, CHANNELS);
#else
        audio::render(t, k, 48000);
#endif
        for (int i = 0; i < k; i++) if (fabsf(t[i]) > loudest) loudest = fabsf(t[i]);
        SDL_PutAudioStreamData(s, t, k * int(sizeof *t));
        n -= k;
    }
}
static void soundStart() {
    const SDL_AudioSpec spec{SDL_AUDIO_F32, CHANNELS, 48000};
    sound = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, nullptr);
    if (sound) SDL_ResumeAudioStreamDevice(sound); else LOGI("no sound: %s", SDL_GetError());
}

// ---- Input ----------------------------------------------------------------
constexpr int32_t KEYS = 1, PADS = 100;  // every keyboard is one device. Gamepads count up from there
static uint16_t keyOf(SDL_Scancode s) {  // by where the key is, so WASD stays together on every layout
    using namespace key;
    if (s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_Z) return uint16_t(29 + s - SDL_SCANCODE_A);
    if (s >= SDL_SCANCODE_1 && s <= SDL_SCANCODE_9) return uint16_t(8 + s - SDL_SCANCODE_1);
    if (s >= SDL_SCANCODE_F1 && s <= SDL_SCANCODE_F12) return uint16_t(131 + s - SDL_SCANCODE_F1);
    if (s >= SDL_SCANCODE_KP_1 && s <= SDL_SCANCODE_KP_9) return uint16_t(145 + s - SDL_SCANCODE_KP_1);
    switch (s) {
    case SDL_SCANCODE_0: return 7;
    case SDL_SCANCODE_KP_0: return 144;
    case SDL_SCANCODE_UP: return DPAD_UP;
    case SDL_SCANCODE_DOWN: return DPAD_DOWN;
    case SDL_SCANCODE_LEFT: return DPAD_LEFT;
    case SDL_SCANCODE_RIGHT: return DPAD_RIGHT;
    case SDL_SCANCODE_RETURN: return ENTER;
    case SDL_SCANCODE_KP_ENTER: return NUM_ENTER;
    case SDL_SCANCODE_ESCAPE: return ESCAPE;
    case SDL_SCANCODE_SPACE: return SPACE;
    case SDL_SCANCODE_TAB: return TAB;
    case SDL_SCANCODE_BACKSPACE: return 67;
    case SDL_SCANCODE_LSHIFT: return SHIFT_L;
    case SDL_SCANCODE_RSHIFT: return 60;
    case SDL_SCANCODE_LCTRL: return CTRL_L;
    case SDL_SCANCODE_RCTRL: return 114;
    case SDL_SCANCODE_LALT: return 57;
    case SDL_SCANCODE_RALT: return 58;
    case SDL_SCANCODE_COMMA: return 55;
    case SDL_SCANCODE_PERIOD: return 56;
    case SDL_SCANCODE_GRAVE: return 68;
    case SDL_SCANCODE_MINUS: return 69;
    case SDL_SCANCODE_EQUALS: return 70;
    case SDL_SCANCODE_LEFTBRACKET: return 71;
    case SDL_SCANCODE_RIGHTBRACKET: return 72;
    case SDL_SCANCODE_BACKSLASH: return 73;
    case SDL_SCANCODE_SEMICOLON: return 74;
    case SDL_SCANCODE_APOSTROPHE: return 75;
    case SDL_SCANCODE_SLASH: return 76;
    case SDL_SCANCODE_PAGEUP: return 92;
    case SDL_SCANCODE_PAGEDOWN: return 93;
    case SDL_SCANCODE_DELETE: return 112;
    case SDL_SCANCODE_HOME: return 122;
    case SDL_SCANCODE_END: return 123;
    case SDL_SCANCODE_INSERT: return 124;
    default: return 0;
    }
}
static uint16_t buttonOf(int b) {  // by where the button is: A and Cross are the lower one
    using namespace key;
    static constexpr uint16_t to[] = {BTN_A, BTN_B, BTN_X, BTN_Y, BTN_SELECT, 0, BTN_START, BTN_L3, BTN_R3, BTN_L1, BTN_R1, DPAD_UP, DPAD_DOWN, DPAD_LEFT, DPAD_RIGHT};
    return b >= 0 && b < int(sizeof to / sizeof *to) ? to[b] : 0;
}
[[maybe_unused]] static bool sony(SDL_Gamepad* g) {
    const SDL_GamepadType t = SDL_GetGamepadType(g);
    return t == SDL_GAMEPAD_TYPE_PS3 || t == SDL_GAMEPAD_TYPE_PS4 || t == SDL_GAMEPAD_TYPE_PS5;
}
static void push(Uint64 t, uint16_t code, float v, int32_t dev) {
#ifdef BOOSTLINE
    input.push({at(t), code, dev >= PADS, v, dev});
#else
    input.push({at(t), code, dev >= PADS, v, dev, uint8_t(dev >= PADS && sony(SDL_GetGamepadFromID(SDL_JoystickID(dev - PADS))) ? MAKE_PLAYSTATION : MAKE_XBOX)});
#endif
}
static void plain(const char* s, char* out, int n) {  // what the font has
    int k = 0;
    for (; s && *s && k < n - 1; s++) if (*s >= 32 && *s < 127) out[k++] = *s;
    out[k] = 0;
}
#ifdef BOOSTLINE
static bool infoOf(int32_t id, DeviceInfo& out) {
    out = {};
    if (id == KEYS) { plain("Keyboard", out.name, sizeof out.name); out.hash = 1; return true; }
    SDL_Gamepad* g = id >= PADS ? SDL_GetGamepadFromID(SDL_JoystickID(id - PADS)) : nullptr;
    if (!g) return false;
    out.pads = 1;
    plain(SDL_GetGamepadName(g), out.name, sizeof out.name);
    // Two of a kind differ in their serial number, if they tell it, or else in where they are plugged in
    const char* which = SDL_GetGamepadSerial(g);
    if (!which) which = SDL_GetGamepadPath(g);
    out.hash = 2166136261u;
    for (const char* c : {SDL_GetGamepadName(g), which}) for (; c && *c; c++) out.hash = (out.hash ^ uint8_t(*c)) * 16777619u;
    return true;
}
static int listOf(int32_t* ids, int most) {
    int n = 0, k = 0;
    if (n < most) ids[n++] = KEYS;
    if (SDL_JoystickID* all = SDL_GetGamepads(&k)) {
        for (int i = 0; i < k && n < most; i++) if (SDL_GetGamepadFromID(all[i])) ids[n++] = PADS + int32_t(all[i]);
        SDL_free(all);
    }
    return n;
}
#endif
static void plugged(SDL_JoystickID id) {
    SDL_Gamepad* g = SDL_OpenGamepad(id);
    if (!g) { LOGI("controller: %s", SDL_GetError()); return; }
    LOGI("controller %u: %s", unsigned(id), SDL_GetGamepadName(g));
#ifndef BOOSTLINE
    Device& d = input.device(PADS + int32_t(id));
    d.gamepad = true;
    plain(SDL_GetGamepadName(g), d.name, sizeof d.name);
#endif
}

// ---- Window ---------------------------------------------------------------
static bool focused = true, hidden = false, resized = false, closing = false;
static void fullscreen() {
    full = !full;
    SDL_SetWindowFullscreen(window, full);
    if (FILE* f = fopen((folder + "window.txt").c_str(), "w")) { fputs(full ? "full\n" : "window\n", f); fclose(f); }
}
static void onEvent(const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_QUIT: closing = true; break;
    case SDL_EVENT_KEY_DOWN:
        if (e.key.repeat) break;
        if (e.key.scancode == SDL_SCANCODE_F11 || (e.key.scancode == SDL_SCANCODE_RETURN && e.key.mod & SDL_KMOD_ALT)) { fullscreen(); break; }
        [[fallthrough]];
    case SDL_EVENT_KEY_UP:
        if (const uint16_t c = keyOf(e.key.scancode)) push(e.key.timestamp, c, e.key.down, KEYS);
        break;
    case SDL_EVENT_GAMEPAD_ADDED: plugged(e.gdevice.which); break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        if (SDL_Gamepad* g = SDL_GetGamepadFromID(e.gdevice.which)) SDL_CloseGamepad(g);
#ifndef BOOSTLINE
        input.remove(PADS + int32_t(e.gdevice.which));
#endif
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: case SDL_EVENT_GAMEPAD_BUTTON_UP:
        if (const uint16_t c = buttonOf(e.gbutton.button)) push(e.gbutton.timestamp, c, e.gbutton.down, PADS + int32_t(e.gbutton.which));
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
        static constexpr uint8_t to[] = {AX_LX, AX_LY, AX_RX, AX_RY, AX_LT, AX_RT};
        if (e.gaxis.axis < 6) push(e.gaxis.timestamp, uint16_t(AXIS_FLAG | to[e.gaxis.axis]), std::max(-1.f, e.gaxis.value / 32767.f), PADS + int32_t(e.gaxis.which));
        break;
    }
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: resized = true; break;
    case SDL_EVENT_WINDOW_FOCUS_LOST: focused = false; game.pause(); break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED: focused = true; game.resync(nowNs()); break;
    case SDL_EVENT_WINDOW_MINIMIZED: hidden = true; if (sound) SDL_PauseAudioStreamDevice(sound); break;
    case SDL_EVENT_WINDOW_RESTORED: case SDL_EVENT_WINDOW_MAXIMIZED:
        if (hidden) { hidden = false; if (sound) SDL_ResumeAudioStreamDevice(sound); game.resync(nowNs()); }
        break;
    case SDL_EVENT_MOUSE_MOTION: case SDL_EVENT_MOUSE_BUTTON_DOWN: break;
    }
}

// ---- Microsoft Store --------------------------------------------------------
#ifdef COVE_STEAMOS
static void storeInit() {}
#else
// The Store installs updates by itself. All that the game has to do is lead to its page, which Windows finds by the
// name of the package, so nothing here has to know the number that the Store gives it
static std::wstring family;
static void storePage() { ShellExecuteW(nullptr, L"open", (L"ms-windows-store://pdp/?PFN=" + family).c_str(), nullptr, nullptr, SW_SHOWNORMAL); }
static void storeInit() {
    wchar_t name[256];
    UINT32 n = 256;
    auto get = (LONG(WINAPI*)(UINT32*, PWSTR))(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetCurrentPackageFamilyName");
    if (!get || get(&n, name) != ERROR_SUCCESS) return;  // installed without the Store
    family = name;
    pc::store = storePage;
    LOGI("package %ls", name);
}

#endif
// ---- Test -------------------------------------------------------------------
// GAME --test FOLDER plays by itself for half a minute, with a made-up gamepad, and leaves pictures and a report
static struct Test {
    std::string dir;
    FILE* report = nullptr;
    int64_t began = 0;
    int step = 0, frames = 0;
    bool ok = true;
    SDL_Joystick* pad = nullptr;
    SDL_Joystick* secondPad = nullptr;
    void check(bool good, const char* what) { fprintf(report, "%s: %s\n", good ? "ok" : "FAIL", what); fflush(report); ok &= good; }
    void shot(const char* name) { check(video.save((dir + "/" + name + ".bmp").c_str()), name); }
    void begin() {
        report = fopen((dir + "/report.txt").c_str(), "w");
        if (!report) exit(3);
        fprintf(report, "%s\n", glGetString(GL_RENDERER));
        SDL_VirtualJoystickDesc d;
        SDL_INIT_INTERFACE(&d);
        d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        d.naxes = 6; d.nbuttons = 15;
        d.name = "Test pad";
        if (const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d)) pad = SDL_OpenJoystick(id);
        check(pad, "a gamepad to test with");
        if (const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d)) secondPad = SDL_OpenJoystick(id);
        check(secondPad && secondPad != pad, "two identical virtual gamepads");
        together();
        fprintf(report, "sound: %s\n", sound ? SDL_GetCurrentAudioDriver() : "no device here");
        began = nowNs();
    }
    // Two devices in one: whether they find each other through the network of this PC, and meet
    void together() {
        lan::Session a, b;
        for (lan::Session* s : {&a, &b}) s->setup('T', 1);
        b.locals = 1;
        lan::Net net[8];
        const int nets = lan::networks(net, 8);
        fprintf(report, "networks: %d\n", nets);
        if (!nets) return;
        const bool open = a.host() && b.look();
        for (const int64_t end = nowNs() + 6000000000; open && nowNs() < end && a.room.seats < 1;) {
            if (b.role == lan::LOOKING && b.numFound) b.join(b.found[0].at);
            a.update(nowNs(), false);
            b.update(nowNs(), false);
            SDL_Delay(2);
        }
        fprintf(report, "found %d as %s\n", b.numFound, b.numFound ? b.found[0].name : "-");
        check(a.room.seats == 1, "a lobby on this network can be found and joined");
    }
    void press(int b, bool down) { SDL_SetJoystickVirtualButton(pad, b, down); }
    void frame() {
        const float t = (nowNs() - began) / 1e9f;
        frames++;
        auto when = [&](int s, float sec) { if (step != s || t < sec) return false; step++; return true; };
#ifdef COVE_STEAMOS
        // Exercise the actual framebuffer after each window resize.
        static const float smooth = cfg.v[S_SMOOTH];
        static int layout = 0;
        if (layout < 4) cfg.v[S_SMOOTH] = 0;
        static const int sizes[][2] = {{1280,720},{960,720},{1260,540},{1280,800}};
        if (step == 0 && layout < 4 && t >= .5f * (layout + 1)) {
            const int* size = sizes[layout];
            if (video.w != size[0] || video.h != size[1]) {
                SDL_SetWindowSize(window, size[0], size[1]);
                resized = true;
                if (t < 6) return;
                check(false, "native menu framebuffer size");
            }
            shot(layout == 0 ? "menu-wide" : layout == 1 ? "menu-standard" : layout == 2 ? "menu-ultrawide" : "1-menu");
            if (++layout == 4) cfg.v[S_SMOOTH] = smooth;
            return;
        }
        if (when(0, 3)) {
#else
        if (when(0, 3)) { shot("1-menu");
#endif
            press(SDL_GAMEPAD_BUTTON_SOUTH, true); }
        if (when(1, 3.2f)) press(SDL_GAMEPAD_BUTTON_SOUTH, false);
        if (when(2, 4)) { check(game.screen != SC_MAIN, "A on a gamepad opens a menu"); shot("2-page"); press(SDL_GAMEPAD_BUTTON_EAST, true); }
        if (when(3, 4.2f)) press(SDL_GAMEPAD_BUTTON_EAST, false);
        if (when(4, 5)) {
            check(game.screen == SC_MAIN, "B goes back");
            game.screen = SC_NONE;
            game.autopilot = true;
#ifdef BOOSTLINE
            cfg.v[S_TEAM_SIZE] = MAX_CARS / 2 - 1;  // as many cars as there can be
            cfg.v[S_BOT_SKILL] = BOT_SKILLS - 1;      // stress the strongest bots
            game.start(M_MATCH);
            check(game.now().numCars == MAX_CARS, "full 5v5 Legend AI match");
#else
            game.start(M_SINGLE, 0);
#endif
        }
        if (when(5, 14)) { shot("3-play"); frames = 0; mark = nowNs(); }
        if (when(6, 24)) {
            shot("4-play");
            fprintf(report, "%.1f pictures a second at %dx%d\n", frames * 1e9 / (nowNs() - mark), video.w, video.h);
#ifdef BOOSTLINE
            fprintf(report, "5v5 Legend: simulation %.2f ms/tick, frame %.2f ms, %d ticks/second\n",
                game.stats.simMs, game.stats.frameMs, game.stats.ticks);
            check(game.now().numCars == MAX_CARS && std::isfinite(game.now().ballPos.x) &&
                std::isfinite(game.now().ballPos.y) && std::isfinite(game.now().ballPos.z), "all ten cars remain in a valid match");
#endif
            press(SDL_GAMEPAD_BUTTON_START, true);
        }
        if (when(7, 24.2f)) press(SDL_GAMEPAD_BUTTON_START, false);
        if (when(8, 25)) {
            check(game.screen == SC_PAUSE, "Start pauses");
            shot("5-pause");
            fullscreen();
        }
#ifdef BOOSTLINE
        if (when(9, 26)) {
            using namespace key;
            static const uint16_t want[][BIND_SLOTS] = {{BTN_A, SPACE, ENTER}, {BTN_R1, SHIFT_L, SHIFT_R}, {BTN_L1, CTRL_L, CTRL_R}, {BTN_L1, CTRL_L, CTRL_R}, {BTN_X, Q, 0}, {BTN_B, E, 0}};
            check(!memcmp(cfg.bind[A_JUMP], want, sizeof want), "the default controls");
            game.screen = SC_HELP;
        }
        if (when(10, 26.5f)) { shot("5-help"); game.screen = SC_BINDS; }
#else
        if (when(9, 26)) step++;
#endif
        if (when(11, 27)) {
            check(full == bool(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN), "full screen");
            shot("6-full");
            fullscreen();
            game.autopilot = false;
            game.mode = M_MENU;
            game.screen = SC_NONE;
#ifdef BOOSTLINE
            game.start(M_FREE);
#else
            game.start(M_TRIAL, 0);
#endif
            key(true);
        }
        if (when(12, 40)) {
            shot("7-keyboard");
            fprintf(report, "speed with W held: %.0f\n", fastest);
            check(fastest > 700, "W on the keyboard drives");
            key(false);
            fprintf(report, "loudest sound: %.2f\n", loudest.load());
            check(loudest > .02f && loudest <= 1.5f, "sound is made");
            check(!glGetError(), "no error from the graphics");
            game.screen = SC_JOIN;
            press(SDL_GAMEPAD_BUTTON_SOUTH, true);
            if (secondPad) SDL_SetJoystickVirtualButton(secondPad, SDL_GAMEPAD_BUTTON_SOUTH, true);
        }
        if (when(13, 41)) {
            const int a = input.owner(PADS + int32_t(SDL_GetJoystickID(pad)));
            const int b = secondPad ? input.owner(PADS + int32_t(SDL_GetJoystickID(secondPad))) : -1;
            check(a >= 0 && b >= 0 && a != b, "simultaneous A presses on identical controllers occupy separate seats");
            press(SDL_GAMEPAD_BUTTON_SOUTH, false);
            if (secondPad) SDL_SetJoystickVirtualButton(secondPad, SDL_GAMEPAD_BUTTON_SOUTH, false);
#ifdef COVE_STEAMOS
            if (secondPad) SDL_SetJoystickVirtualAxis(secondPad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767);
        }
        if (when(14, 42)) {
            const int a = input.owner(PADS + int32_t(SDL_GetJoystickID(pad)));
            const int b = secondPad ? input.owner(PADS + int32_t(SDL_GetJoystickID(secondPad))) : -1;
            check(a >= 0 && b >= 0 && input.player[b].axis(AX_RT) > .9f && input.player[a].axis(AX_RT) < .1f, "RT on controller two stays on its own seat");
#endif
            fprintf(report, "%s\n", ok ? "PASSED" : "FAILED");
            fclose(report);
            closing = true;
        }
        if (step == 12) {
#ifdef BOOSTLINE
            fastest = fmaxf(fastest, len(game.now().cars[0].vel));
#else
            fastest = fmaxf(fastest, len(game.now().kart[0].vel));
#endif
        }
    }
    void key(bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.timestamp = SDL_GetTicksNS();
        e.key.scancode = SDL_SCANCODE_W;
        e.key.down = down;
        SDL_PushEvent(&e);
    }
    int64_t mark = 0;
    float fastest = 0;
} test;

int main(int argc, char** argv) {
    if (argc == 3 && !strcmp(argv[1], "--test")) test.dir = argv[2];
    const bool testing = !test.dir.empty();
    SDL_SetAppMetadata(GAME_NAME, TEXT_OF(VERSION_NAME), nullptr);
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, testing ? "1" : "0");
    auto fail = [](const char* what) {
        LOGI("%s: %s", what, SDL_GetError());
        if (test.dir.empty()) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, GAME_NAME, what, window);
        return 1;
    };
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return fail("SDL could not start the game.");
    if (testing) folder = test.dir + "/";
    else if (char* p = SDL_GetPrefPath(nullptr, GAME_NAME)) { folder = p; SDL_free(p); }
    freopen((folder + "log.txt").c_str(), "w", stderr);
    LOGI(GAME_NAME " %s", TEXT_OF(VERSION_NAME));
    if (FILE* f = fopen((folder + "window.txt").c_str(), "r")) { full = fgetc(f) != 'w'; fclose(f); }
    if (testing) full = false;
    SDL_InitSubSystem(SDL_INIT_AUDIO);  // a PC without a sound card can still play
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE;
#ifdef COVE_STEAMOS
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    flags |= SDL_WINDOW_OPENGL;
#endif
    window = SDL_CreateWindow(GAME_NAME, 1280, 720, flags | SDL_WINDOW_HIGH_PIXEL_DENSITY | (full ? SDL_WINDOW_FULLSCREEN : 0));
    if (!window) return fail("There is no window to play in.");
    SDL_SetWindowMinimumSize(window, 640, 360);
    SDL_HideCursor();  // nothing here is done with the mouse
    pc::fullscreen = fullscreen;
    storeInit();
#ifdef BOOSTLINE
    deviceInfo = infoOf;
    deviceList = listOf;
#endif
    gfx::prepare();
    std::string dir = folder;
    if (!dir.empty()) dir.pop_back();  // the games add the slash themselves
    game.init(dir.c_str(), nowNs());
    cfg.v[S_STEP] = 0;  // as sharp as chosen until a match shows that it is too much
    if (!video.open()) return fail("The graphics could not start. A newer driver for the graphics card may help.");
    soundStart();
    if (testing && !sound) {  // nothing to hear it with, but it can still be made
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
        SDL_InitSubSystem(SDL_INIT_AUDIO);
        soundStart();
    }
    if (testing) test.begin();

    int64_t due = 0, mark = nowNs(), simTime = 0, worked = workedNs();
    int frames = 0, ticks = 0;
    bool wasPlaying = false;
#ifndef BOOSTLINE
    bool wasLoading = false;
#endif
    game.resync(nowNs());
    while (!closing && !game.quit) {
        // 1. Frame limiter. It waits before input is read, so input stays fresh
#ifdef BOOSTLINE
        int limit = FPS_LIMITS[cfg.i(S_FPS_LIMIT)];
#else
        int limit = game.frameLimit();
#endif
        if (!focused && !testing && (!limit || limit > 30)) limit = 30;  // someone is doing something else
        if (limit) {
            const int64_t n = nowNs();
            due += 1000000000 / limit;
            if (due <= n) due = n; else SDL_DelayPrecise(Uint64(due - n));
        }

        // 2. Input and the window. Sleeps while minimised
        SDL_Event e;
        if (hidden && !game.online() && SDL_WaitEvent(&e)) onEvent(e);  // others may be waiting for this one
        while (SDL_PollEvent(&e)) onEvent(e);
        if (hidden) { if (game.online()) ticks += game.update(nowNs()); continue; }

        // 3. Physics and controls: every tick that is due
        const int64_t a = nowNs();
        ticks += game.update(a);
        simTime += nowNs() - a;

        // 4. Graphics
        if (game.videoChanged || resized) { game.videoChanged = resized = false; if (!video.size()) { SDL_Delay(10); resized = true; continue; } }
        video.begin();
        game.render(video.w, video.h);
        if (!video.show()) {
#ifdef COVE_STEAMOS
            LOGI("swap failed: %s", SDL_GetError());
#else
            LOGI("swap failed: %x", eglGetError());
#endif
            video.close();  // the graphics driver was updated, or crashed
            SDL_Delay(500);
            if (!video.open()) return fail("The graphics stopped working.");
            game.resync(nowNs());
        }
        if (testing) test.frame();
#ifndef BOOSTLINE
        if (input.pressed) {  // from the press to the picture that shows it, for the counter in the corner
            const float lag = (nowNs() - input.pressed) / 1e6f;
            input.pressed = 0;
            if (lag < 500) game.stats.lagMs = game.stats.lagMs > 0 ? game.stats.lagMs + (lag - game.stats.lagMs) / 8 : lag;
        }
#endif
        frames++;
        const int64_t span = nowNs() - mark;
        if (span < 500000000) continue;
        game.stats.fps = frames * 1e9f / span;
        game.stats.ticks = int(ticks * 1e9 / span + .5);
        game.stats.simMs = simTime / 1e6f / (ticks ? ticks : 1);
        // Resolution that follows what the graphics chip can do
        const float cpu = (workedNs() - worked) / 1e6f / frames;
        int step = cfg.i(S_STEP);
#ifdef BOOSTLINE
        const bool playing = game.playing(), load = wasPlaying && !playing;
#else
        const bool playing = game.racing(), load = game.loading() && !wasLoading;
        wasLoading = game.loading();
#endif
        if (cfg.on(S_SMOOTH) && focused) {
            if (playing) {
                if (!wasPlaying) governor.begin();
                const SDL_DisplayMode* m = cfg.on(S_VSYNC) ? SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window)) : nullptr;
                step = governor.look(step, game.stats.fps, limit ? fminf(float(limit), 60) : m && m->refresh_rate > 0 ? fminf(m->refresh_rate, 60) : 60, cpu, 0);
            } else if (load) step = governor.load(step);
        }
        wasPlaying = playing;
        if (step != cfg.i(S_STEP)) { cfg.v[S_STEP] = float(step); game.videoChanged = true; LOGI("picture: step %d", step); }
        worked = workedNs();
        frames = ticks = 0;
        simTime = 0;
        mark = nowNs();
    }
    game.pause();  // saves settings
    if (sound) SDL_DestroyAudioStream(sound);
    video.close();
    SDL_DestroyWindow(window);
    SDL_Quit();
    fflush(nullptr);
#ifdef COVE_STEAMOS
    std::_Exit(testing && !test.ok ? 1 : 0);
#else
    TerminateProcess(GetCurrentProcess(), testing && !test.ok ? 1 : 0);  // without waiting for a track that is still being made
#endif
    return 0;
}

