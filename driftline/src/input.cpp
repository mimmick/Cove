#include "input.h"
#include "settings.h"
#include <cstdio>

Input input;
const char* const ACTION_NAMES[A_COUNT] = {"Accelerate", "Brake / reverse", "Steer left", "Steer right", "Drift, hop, trick", "Boost / hover",
                                          "Use item", "Look behind", "Nose up, item back", "Nose down"};

void Input::push(const InputEvent& e) {
    // Sticks report far more often than we tick, so fold repeats together when the queue is busy
    if (tail - head >= 128 && (e.code & AXIS_FLAG)) {
        InputEvent& last = q[(tail - 1) & 255];
        if (last.code == e.code && last.dev == e.dev) { last = e; return; }
    }
    if (tail - head < 256) q[tail++ & 255] = e;
}
bool Input::popBefore(int64_t t, InputEvent& e) {
    if (head == tail || q[head & 255].t > t) return false;
    e = q[head++ & 255];
    return true;
}
void Input::apply(const InputEvent& e) {
    Pad::apply(e);
    int p = owner(e.dev);
    if (p < 0 && playing && e.gamepad && !(e.code & AXIS_FLAG) && e.value > 0 && e.code >= key::BTN_A && e.code <= key::BTN_START) {
        // A controller that was switched off comes back as a new device. It takes over from the player
        // who has been silent for longest, if that is long enough to be the one it belongs to.
        for (int i = 0; i < playing; i++) if (e.t - heard[i] > 10000000000 && (p < 0 || heard[i] < heard[p])) p = i;
        if (p >= 0) assign(p, e.dev);
    }
    if (p < 0) return;
    heard[p] = e.t;
    player[p].apply(e);
}
void Pad::apply(const InputEvent& e) {
    if (e.code & AXIS_FLAG) {
        int a = e.code & 0xff;
        if (a >= AX_COUNT) return;
        axes[a] = e.value;
        if (a >= AX_LT && e.value > 0.02f) analogTriggers = true;
        if (fabsf(e.value) > 0.4f) { onRemote = false; onPad = true; make = e.make; }
        return;
    }
    if (e.code >= key::COUNT) return;
    uint32_t bit = 1u << (e.code & 31);
    if (e.value > 0) keys[e.code >> 5] |= bit; else keys[e.code >> 5] &= ~bit;
    using namespace key;
    if (e.value > 0) {
        bool remoteKey = (e.code >= DPAD_UP && e.code <= DPAD_CENTER) || e.code == MEDIA_PLAY_PAUSE;
        if (e.gamepad || (!remoteKey && e.code != BACK && e.code != MENU)) onRemote = false;
        else if (remoteKey) onRemote = true;
        if (!onRemote) onPad = e.gamepad;
        if (e.gamepad) make = e.make;
    }
}
void Pad::clear() {
    memset(keys, 0, sizeof keys);
    memset(axes, 0, sizeof axes);
}
void Input::releaseAll() {
    clear();
    for (Pad& p : player) p.clear();
    head = tail;
}
float Pad::read(uint16_t c) const {
    if (!c) return 0;
    if (!(c & AXIS_FLAG)) {
        // Pads often send a button press along with an analogue trigger. The analogue value wins.
        if (analogTriggers && (c == key::BTN_L2 || c == key::BTN_R2)) return 0;
        return keyDown(c) ? 1.f : 0.f;
    }
    int a = c >> 1 & 7;
    if (a >= AX_COUNT) return 0;
    if (a >= AX_LT && !analogTriggers) return keyDown(a == AX_LT ? key::BTN_L2 : key::BTN_R2) ? 1.f : 0.f;  // triggers that are only buttons
    float v = c & 1 ? -axes[a] : axes[a];
    float dz = a >= AX_LT ? 0.03f : cfg.v[S_DEADZONE];
    return v <= dz ? 0 : fminf((v - dz) / (1 - dz), 1);
}
float Pad::action(Action a) const {
    float v = 0;
    for (uint16_t c : cfg.bind[a]) v = fmaxf(v, read(c));
    return v;
}
int Pad::binds(Action a, uint16_t* out) const {
    int n = 0;
    for (int k = onRemote ? 4 : onPad ? 0 : 3, end = onRemote ? 5 : onPad ? 3 : 4; k < end; k++) if (cfg.bind[a][k]) out[n++] = cfg.bind[a][k];
    return n;
}

void bindName(uint16_t c, char* out, int n) {
    using namespace key;
    if (!c) { snprintf(out, n, "-"); return; }
    if (c & AXIS_FLAG) {
        static const char* const names[AX_COUNT][2] = {{"L-stick right", "L-stick left"}, {"L-stick down", "L-stick up"},
            {"R-stick right", "R-stick left"}, {"R-stick down", "R-stick up"}, {"LT / L2", ""}, {"RT / R2", ""}};
        int a = c >> 1 & 7;
        snprintf(out, n, "%s", a < AX_COUNT ? names[a][c & 1] : "?");
        return;
    }
    if (c >= 29 && c <= 54) { snprintf(out, n, "%c", 'A' + c - 29); return; }
    if (c >= 7 && c <= 16) { snprintf(out, n, "%c", '0' + c - 7); return; }
    static const struct { uint16_t c; const char* s; } t[] = {
        {DPAD_UP, "D-pad up"}, {DPAD_DOWN, "D-pad down"}, {DPAD_LEFT, "D-pad left"}, {DPAD_RIGHT, "D-pad right"},
        {DPAD_CENTER, "OK"}, {SHIFT_L, "Shift"}, {60, "R-Shift"}, {TAB, "Tab"}, {SPACE, "Space"}, {ENTER, "Enter"},
        {MENU, "Menu"}, {MEDIA_PLAY_PAUSE, "Play/Pause"}, {BTN_A, "A / Cross"}, {BTN_B, "B / Circle"},
        {BTN_X, "X / Square"}, {BTN_Y, "Y / Triangle"}, {BTN_L1, "LB / L1"}, {BTN_R1, "RB / R1"}, {BTN_L2, "L2 button"},
        {BTN_R2, "R2 button"}, {BTN_L3, "L3"}, {BTN_R3, "R3"}, {BTN_SELECT, "Select"}, {CTRL_L, "Ctrl"}, {114, "R-Ctrl"},
        {57, "Alt"}, {87, "Next"}, {88, "Previous"}, {89, "Rewind"}, {90, "Fast fwd"}, {166, "Channel up"},
        {167, "Channel down"}, {183, "Red"}, {184, "Green"}, {185, "Yellow"}, {186, "Blue"}};
    for (auto& e : t) if (e.c == c) { snprintf(out, n, "%s", e.s); return; }
    snprintf(out, n, "Key %d", c);
}
