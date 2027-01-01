#include "input.h"
#include "settings.h"
#include <cstdio>

Input input;
bool (*deviceInfo)(int32_t, DeviceInfo&) = nullptr;
int (*deviceList)(int32_t*, int) = nullptr;
const char* const ACTION_NAMES[A_COUNT] = {
    "Throttle", "Brake / reverse", "Steer left", "Steer right", "Jump / dodge", "Boost", "Powerslide",
    "Air roll (hold)", "Air roll left", "Air roll right", "Nose up", "Nose down", "Yaw left", "Yaw right",
    "Ball camera", "Look behind", "Look left", "Look right", "Look up", "Look down", "Reset ball (free play)"};

void Input::push(const InputEvent& e) {
    // Sticks report far more often than we tick, so fold repeats together when the queue is busy
    if (tail - head >= 128 && (e.code & AXIS_FLAG)) {
        for (unsigned i = tail; i != head && (q[(i - 1) & 255].code & AXIS_FLAG); i--) {  // never past a button
            InputEvent& old = q[(i - 1) & 255];
            if (old.code == e.code && old.dev == e.dev) { old.value = e.value; return; }
        }
    }
    if (tail - head < 256) q[tail++ & 255] = e;
}
bool Input::popBefore(int64_t t, InputEvent& e) {
    if (head == tail || q[head & 255].t > t) return false;
    e = q[head++ & 255];
    return true;
}
Input::Source& Input::source(int32_t device) {
    Source* old = &src[0];
    for (Source& s : src) {
        if (s.used && s.id == device) return s;
        if (old->used && (!s.used || s.heard < old->heard)) old = &s;  // a free place, or the one silent for longest
    }
    *old = Source();
    old->id = device;
    old->used = true;
    return *old;
}
void Input::merge() {
    memset(keys, 0, sizeof keys);
    memset(axes, 0, sizeof axes);
    analogTriggers = true;
    for (const Source& s : src) {
        if (!s.used || !drives(s.id)) continue;
        for (int i = 0; i < key::COUNT / 32; i++) keys[i] |= s.keys[i];
        for (int a = 0; a < AX_COUNT; a++) {
            const float v = a >= AX_LT ? s.trigger(Axis(a)) : s.axes[a];
            if (fabsf(v) > fabsf(axes[a])) axes[a] = v;
        }
    }
}
void Input::assign(int p, int32_t device) {
    player[p].clear();
    dev[p] = device;
    lost[p] = false;
    hash[p] = 0;
    if (device == NOBODY) return;
    Source& s = source(device);
    DeviceInfo d;
    if (deviceInfo && deviceInfo(device, d)) {
        hash[p] = d.hash;
        s.seen = true;
        if (d.pads) s.kind = GAMEPAD;
    }
    player[p].kind = s.kind;
}
void Input::apply(const InputEvent& e) {
    Source& s = source(e.dev);
    s.Pad::apply(e);
    s.heard = e.t;
    if (s.busy()) s.moved = e.t;
    if (e.value > .4f || e.value < -.4f) {
        if (solo && s.kind == GAMEPAD && driver != e.dev && (!(e.code & AXIS_FLAG) || (e.code & 0xff) >= AX_LT)) {
            const Source* d = nullptr;
            for (const Source& o : src) if (o.used && o.id == driver) d = &o;
            if (!d || d->kind != GAMEPAD || (!d->busy() && e.t - d->moved > 500000000)) driver = e.dev; else second = e.t;
        }
        if (drives(e.dev)) { kind = s.kind; last = e.dev; }
    }
    merge();
    int p = owner(e.dev);
    if (p < 0 && playing && !deviceInfo && e.gamepad && !(e.code & AXIS_FLAG) && e.value > 0 && e.code >= key::BTN_A && e.code <= key::BTN_START) {
        // Where the system does not say what is connected: a controller that was switched off comes back as a new
        // device. It takes over from the player silent for longest, if that is long enough to be the one it belongs to.
        for (int i = 0; i < playing; i++) if (e.t - heard[i] > 10000000000 && (p < 0 || heard[i] < heard[p])) p = i;
        if (p >= 0) assign(p, e.dev);
    }
    if (p < 0) return;
    heard[p] = e.t;
    player[p].apply(e);
    player[p].kind = s.kind;
}
int Input::check(bool all) {
    if (!deviceInfo) return 0;
    int gone = 0;
    DeviceInfo d;
    for (Source& s : src) {
        if (!s.used) continue;
        if (deviceInfo(s.id, d)) { s.seen = true; continue; }
        if (!s.seen) continue;  // injected keys come from devices that were never there
        const int p = owner(s.id);
        if (p >= 0) { player[p].clear(); dev[p] = NOBODY; lost[p] = true; gone |= 1 << p; }
        if (s.id == last) { gone |= 16; last = NOBODY; }
        s = Source();
    }
    if (gone) merge();
    if (deviceList && (all || anyLost())) {
        int32_t id[32];
        const int n = deviceList(id, 32);
        pads = 0;
        folded = false;
        for (int i = 0; i < n; i++) {
            if (!deviceInfo(id[i], d)) continue;
            pads += d.pads;
            folded |= d.pads > 1;
            // The same controller again: straight back to its player
            if (owner(id[i]) < 0) for (int p = 0; p < MAX_PLAYERS; p++) if (lost[p] && hash[p] && hash[p] == d.hash) { assign(p, id[i]); break; }
        }
    }
    return gone;
}
bool Input::claim(const InputEvent& e) {
    using namespace key;
    if (owner(e.dev) >= 0 || e.value <= 0) return false;
    if (e.code != BTN_A && e.code != BTN_START && e.code != DPAD_CENTER && e.code != ENTER && e.code != NUM_ENTER && e.code != SPACE) return false;
    for (int p = 0; p < MAX_PLAYERS; p++) if (lost[p]) { assign(p, e.dev); heard[p] = e.t; return true; }
    return false;
}
void Pad::apply(const InputEvent& e) {
    using namespace key;
    if (e.code & AXIS_FLAG) {
        int a = e.code & 0xff;
        if (a >= AX_COUNT) return;
        axes[a] = e.value;
        if (a >= AX_LT && e.value > 0.02f) analogTriggers = true;
        kind = GAMEPAD;
        return;
    }
    if (e.code >= COUNT) return;
    uint32_t bit = 1u << (e.code & 31);
    if (e.value > 0) keys[e.code >> 5] |= bit; else keys[e.code >> 5] &= ~bit;
    // What a device sends tells what it is. Arrows, Enter and Back say nothing: remotes and keyboards share them
    if (e.gamepad || (e.code >= BTN_A && e.code <= 110)) kind = GAMEPAD;
    else if (kind == REMOTE && ((e.code >= A && e.code <= 54) || (e.code >= 57 && e.code <= SPACE) || e.code == ESCAPE || e.code == CTRL_L || e.code == 114)) kind = KEYBOARD;
}
void Pad::clear() {
    memset(keys, 0, sizeof keys);
    memset(axes, 0, sizeof axes);
}
bool Pad::busy() const {
    for (uint32_t k : keys) if (k) return true;
    for (float a : axes) if (fabsf(a) > .4f) return true;
    return false;
}
bool Pad::touched() const {
    for (float a : axes) if (fabsf(a) > .2f) return true;
    return busy();
}
int Pad::navX() const {
    using namespace key;
    return (keyDown(DPAD_RIGHT) || keyDown(D) || axes[AX_LX] > .55f) - (keyDown(DPAD_LEFT) || keyDown(A) || axes[AX_LX] < -.55f);
}
int Pad::navY() const {
    using namespace key;
    return (keyDown(DPAD_DOWN) || keyDown(S) || axes[AX_LY] > .55f) - (keyDown(DPAD_UP) || keyDown(W) || axes[AX_LY] < -.55f);
}
void Input::releaseAll() {
    clear();
    for (Pad& p : player) p.clear();
    for (Source& s : src) { s.clear(); s.joinHeld = false; }
    head = tail;
}
// Many pads send a button along with an analogue trigger, and some have only the button. Either way it is one control.
float Pad::trigger(Axis a) const { return analogTriggers ? axes[a] : keyDown(a == AX_LT ? key::BTN_L2 : key::BTN_R2) ? 1.f : 0.f; }
// Right shift boosts next to the button of a remote that shares its column, unless it has been given something else to do
static bool spare(uint16_t c) {
    for (auto& a : cfg.bind) for (uint16_t b : a) if (b == c) return false;
    return true;
}
float Pad::read(uint16_t c) const {
    if (!c) return 0;
    if (c == key::BTN_L2 || c == key::BTN_R2) c = axisCode(c == key::BTN_L2 ? AX_LT : AX_RT, 1);
    if (!(c & AXIS_FLAG)) return keyDown(c) || (c == key::DPAD_CENTER && (keyDown(key::ENTER) || keyDown(key::NUM_ENTER))) ||  // some remotes send Enter for OK
        (c == key::MEDIA_PLAY_PAUSE && keyDown(key::SHIFT_R) && spare(key::SHIFT_R)) ? 1.f : 0.f;
    int a = c >> 1 & 7;
    if (a >= AX_COUNT) return 0;
    float v = a >= AX_LT ? trigger(Axis(a)) : axes[a];
    if (c & 1) v = -v;
    float dz = a >= AX_LT ? 0.03f : cfg.v[a == AX_RX || a == AX_RY ? S_LOOK_DEADZONE : S_DEADZONE];
    return v <= dz ? 0 : fminf((v - dz) / (1 - dz), 1);
}
float Pad::action(Action a) const {
    float v = 0;
    for (uint16_t c : cfg.bind[a]) v = fmaxf(v, read(c));
    return v;
}

// Without Sony's driver the buttons come in the order the pad numbers them, which Android then reads as another pad's
uint16_t unshift(uint16_t c) {
    using namespace key;
    static const uint16_t to[15] = {BTN_X, BTN_A, BTN_B, BTN_Y, BTN_L1, BTN_R1, BTN_L2, BTN_R2, BTN_SELECT, BTN_START, 0, 0, BTN_R3, BTN_L3, 0};
    return c >= BTN_A && c < BTN_A + 15 && to[c - BTN_A] ? to[c - BTN_A] : c;
}

void bindName(uint16_t c, char* out, int n) {
    using namespace key;
    if (!c) { snprintf(out, n, "-"); return; }
    if (c & AXIS_FLAG) {
        static const char* const names[AX_COUNT][2] = {{"L-stick right", "L-stick left"}, {"L-stick down", "L-stick up"},
            {"R-stick right", "R-stick left"}, {"R-stick down", "R-stick up"}, {"L2 / LT", ""}, {"R2 / RT", ""}};
        int a = c >> 1 & 7;
        snprintf(out, n, "%s", a < AX_COUNT ? names[a][c & 1] : "?");
        return;
    }
    if (c >= 29 && c <= 54) { snprintf(out, n, "%c", 'A' + c - 29); return; }
    if (c >= 7 && c <= 16) { snprintf(out, n, "%c", '0' + c - 7); return; }
    static const struct { uint16_t c; const char* s; } t[] = {
        {DPAD_UP, TV_PC("D-pad up", "Up")}, {DPAD_DOWN, TV_PC("D-pad down", "Down")}, {DPAD_LEFT, TV_PC("D-pad left", "Left")}, {DPAD_RIGHT, TV_PC("D-pad right", "Right")},
        {DPAD_CENTER, "OK"}, {SHIFT_L, "Shift"}, {SHIFT_R, "R-Shift"}, {TAB, "Tab"}, {SPACE, "Space"}, {ENTER, "Enter"},
        {MENU, "Menu"}, {MEDIA_PLAY_PAUSE, "Play/Pause"}, {BTN_A, "A / Cross"}, {BTN_B, "B / Circle"},
        {BTN_X, "X / Square"}, {BTN_Y, "Y / Triangle"}, {BTN_L1, "L1 / LB"}, {BTN_R1, "R1 / RB"}, {BTN_L2, "L2 button"},
        {BTN_R2, "R2 button"}, {BTN_L3, "L3"}, {BTN_R3, "R3"}, {BTN_SELECT, "Select"}, {CTRL_L, "Ctrl"}, {CTRL_R, "R-Ctrl"},
        {57, "Alt"}, {87, "Next"}, {88, "Previous"}, {89, "Rewind"}, {90, "Fast fwd"}, {166, "Channel up"},
        {167, "Channel down"}, {183, "Red"}, {184, "Green"}, {185, "Yellow"}, {186, "Blue"},
        {55, ","}, {56, "."}, {58, "R-Alt"}, {67, "Backspace"}, {68, "`"}, {69, "-"}, {70, "="}, {71, "["}, {72, "]"}, {73, "\\"}, {74, ";"}, {75, "'"}, {76, "/"},
        {92, "Page up"}, {93, "Page down"}, {112, "Delete"}, {122, "Home"}, {123, "End"}, {124, "Insert"}, {NUM_ENTER, "Num Enter"}};
    for (auto& e : t) if (e.c == c) { snprintf(out, n, "%s", e.s); return; }
    if (c >= 131 && c <= 142) { snprintf(out, n, "F%d", c - 130); return; }
    if (c >= 144 && c <= 153) { snprintf(out, n, "Num %d", c - 144); return; }
    snprintf(out, n, "Key %d", c);
}
