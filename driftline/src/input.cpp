#include "input.h"
#include "settings.h"
#include <cstdio>

Input input;
const char* const ACTION_NAMES[A_COUNT] = {"Accelerate", "Brake / reverse", "Steer left", "Steer right", "Drift, hop, trick", "Boost / hover",
                                          "Use item", "Look behind", "Nose up, item back", "Nose down"};

void Input::push(const InputEvent& e) {
    if (!pressed) pressed = e.t;
    // Sticks report far more often than we tick, so fold repeats together when the queue is busy. With
    // several controllers they arrive in turns, so the last one of the same stick may be some way back
    if (tail - head >= 128 && (e.code & AXIS_FLAG))
        for (unsigned i = tail; i-- != head;) {
            InputEvent& k = q[i & 255];
            if (k.code == e.code && k.dev == e.dev) { k.value = e.value; return; }
        }
    if (tail - head < 256) q[tail++ & 255] = e;
}
bool Input::popBefore(int64_t t, InputEvent& e) {
    if (head == tail || q[head & 255].t > t) return false;
    e = q[head++ & 255];
    return true;
}
Device& Input::device(int32_t id) {
    if (Device* d = find(id)) return *d;
    Device* best = &devices[0];  // an empty place, or else the one silent for longest that nobody plays with
    for (Device& d : devices) {
        if (d.id == NOBODY) { best = &d; break; }
        if (owner(d.id) < 0 && (owner(best->id) >= 0 || d.heard < best->heard)) best = &d;
    }
    *best = Device();
    best->id = id;
    return *best;
}
void Input::combine() {
    clear();
    solo.clear();
    for (const Device& d : devices) {
        if (d.id == NOBODY) continue;
        add(d.pad);
        if (!d.gamepad || d.id == driver) solo.add(d.pad);
    }
}
void Input::assign(int p, int32_t id) {
    dev[p] = id;
    gone[p] = false;
    player[p] = Pad();
    if (const Device* d = find(id)) { player[p] = d->pad; player[p].clear(); }  // what is already held does not count
}
void Input::swap(int32_t id, int p) {
    const int was = owner(id);
    const int32_t other = dev[p];
    if (was == p) return;
    if (was >= 0) assign(was, other);
    assign(p, id);
}
void Input::remove(int32_t id) {
    Device* d = find(id);
    if (!d) return;
    const int p = owner(id);
    if (playing ? p >= 0 && p < playing : id == last && id == driver) lost = true;
    if (p >= 0) { player[p].clear(); gone[p] = true; }
    if (driver == id) driver = NOBODY;
    *d = Device();
    combine();
}
bool Input::apply(const InputEvent& e) {
    using namespace key;
    Device& d = device(e.dev);
    const bool quiet = d.pad.idle(), told = d.pad.apply(e), press = !(e.code & AXIS_FLAG) && e.value > 0;
    d.heard = e.t;
    if (!quiet || !d.pad.idle()) d.busy = e.t;
    d.gamepad |= e.gamepad;
    if (told) last = e.dev;
    if (d.gamepad && told && driver != e.dev) {  // it takes the wheel as soon as the other one is put down
        const Device* k = find(driver);
        if (menu || !k || (k->pad.idle() && e.t - k->busy > 500000000)) driver = e.dev;
    }
    combine();
    if (told) {
        looksLike(d.pad);
        if (!d.gamepad || driver == e.dev) solo.looksLike(d.pad);
    }

    int p = owner(e.dev);
    if (p < 0 && playing && press && e.code != BACK && e.code != ESCAPE && e.code != MENU) {
        // Whatever is pressed next takes over from a controller that went away. One that comes back does so as a new device
        for (int i = 0; i < playing && p < 0; i++) if (gone[i]) { assign(i, e.dev); return true; }
        // The system does not always tell. Then it is the player who has been silent for longest, if that is long
        // enough. With a remote the car drives by itself, so silence says nothing there.
        if (e.gamepad && !menu) {
            int64_t since = e.t - 10000000000;
            for (int i = 0; i < playing; i++) {
                const Device* k = find(dev[i]);
                const int64_t heard = k ? k->busy : 0;
                if (heard < since && !player[i].onRemote && (!k || k->pad.idle())) { since = heard; p = i; }
            }
            if (p >= 0) assign(p, e.dev);
        }
    }
    if (p < 0) return false;
    gone[p] = false;
    player[p].apply(e);
    return false;
}
bool Pad::apply(const InputEvent& e) {
    if (e.code & AXIS_FLAG) {
        int a = e.code & 0xff;
        if (a >= AX_COUNT) return false;
        axes[a] = e.value;
        if (a >= AX_LT && e.value > 0.02f) analogTriggers = true;
        if (fabsf(e.value) <= 0.4f) return false;
        onRemote = false; onPad = true; make = e.make;
        return true;
    }
    if (e.code >= key::COUNT) return false;
    uint32_t bit = 1u << (e.code & 31);
    using namespace key;
    const bool enter = e.code == ENTER && !e.gamepad;  // some remotes send it for OK
    if (e.value <= 0) {
        keys[e.code >> 5] &= ~bit;
        if (enter) keys[DPAD_CENTER >> 5] &= ~(1u << (DPAD_CENTER & 31));
        return false;
    }
    keys[e.code >> 5] |= bit;
    if (enter && !typed && !PC) keys[DPAD_CENTER >> 5] |= 1u << (DPAD_CENTER & 31);
    // Some remotes call themselves keyboards, so only what a device sends tells. A remote may have digits
    if (!e.gamepad && ((e.code >= A && e.code <= 54) || (e.code >= SHIFT_L && e.code <= SPACE) || e.code == CTRL_L)) typed = true;
    const bool arrow = e.code >= DPAD_UP && e.code <= DPAD_RIGHT, remoteKey = ((arrow || enter) && !typed) || e.code == DPAD_CENTER || e.code == MEDIA_PLAY_PAUSE;
    if (e.gamepad) { onRemote = false; onPad = true; make = e.make; }
    else if (remoteKey && !PC) onRemote = true;
    else if (e.code != BACK && e.code != MENU) onRemote = onPad = false;
    else return false;
    return true;
}
void Pad::clear() {
    memset(keys, 0, sizeof keys);
    memset(axes, 0, sizeof axes);
}
void Pad::add(const Pad& p) {
    using namespace key;
    for (int i = 0; i < int(sizeof keys / sizeof *keys); i++) keys[i] |= p.keys[i];
    for (int a = 0; a < AX_COUNT; a++) {
        // One controller's triggers may only be buttons while another's report how far they are pulled
        const float v = a >= AX_LT ? (p.analogTriggers ? p.axes[a] : p.keyDown(a == AX_LT ? BTN_L2 : BTN_R2) ? 1.f : 0.f) : p.axes[a];
        if (fabsf(v) > fabsf(axes[a])) axes[a] = v;
    }
    analogTriggers = true;
}
bool Pad::idle() const {
    for (uint32_t k : keys) if (k) return false;
    for (float a : axes) if (fabsf(a) > .3f) return false;
    return true;
}
void Pad::nav(int& x, int& y, bool wasd) const {
    using namespace key;
    x = (keyDown(DPAD_RIGHT) || (wasd && keyDown(D)) || axes[AX_LX] > .55f) - (keyDown(DPAD_LEFT) || (wasd && keyDown(A)) || axes[AX_LX] < -.55f);
    y = (keyDown(DPAD_DOWN) || (wasd && keyDown(S)) || axes[AX_LY] > .55f) - (keyDown(DPAD_UP) || (wasd && keyDown(W)) || axes[AX_LY] < -.55f);
    if (y) x = 0;
}
void Input::releaseAll() {
    clear();
    solo.clear();
    for (Pad& p : player) p.clear();
    for (Device& d : devices) { d.pad.clear(); d.joinHeld = false; }
    head = tail;
}
float Pad::read(uint16_t c) const {
    if (!c) return 0;
    // Pads often send a button press along with an analogue trigger. The analogue value wins.
    if (c == key::BTN_L2) c = axisCode(AX_LT, 1); else if (c == key::BTN_R2) c = axisCode(AX_RT, 1);
    if (!(c & AXIS_FLAG)) return keyDown(c) ? 1.f : 0.f;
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
        {DPAD_UP, TV_PC("D-pad up", "Up")}, {DPAD_DOWN, TV_PC("D-pad down", "Down")}, {DPAD_LEFT, TV_PC("D-pad left", "Left")}, {DPAD_RIGHT, TV_PC("D-pad right", "Right")},
        {DPAD_CENTER, "OK"}, {SHIFT_L, "Shift"}, {60, "R-Shift"}, {TAB, "Tab"}, {SPACE, "Space"}, {ENTER, "Enter"},
        {MENU, "Menu"}, {MEDIA_PLAY_PAUSE, "Play/Pause"}, {BTN_A, "A / Cross"}, {BTN_B, "B / Circle"},
        {BTN_X, "X / Square"}, {BTN_Y, "Y / Triangle"}, {BTN_L1, "LB / L1"}, {BTN_R1, "RB / R1"}, {BTN_L2, "L2 button"},
        {BTN_R2, "R2 button"}, {BTN_L3, "L3"}, {BTN_R3, "R3"}, {BTN_SELECT, "Select"}, {CTRL_L, "Ctrl"}, {114, "R-Ctrl"},
        {57, "Alt"}, {87, "Next"}, {88, "Previous"}, {89, "Rewind"}, {90, "Fast fwd"}, {166, "Channel up"},
        {167, "Channel down"}, {183, "Red"}, {184, "Green"}, {185, "Yellow"}, {186, "Blue"},
        {55, ","}, {56, "."}, {58, "R-Alt"}, {67, "Backspace"}, {68, "`"}, {69, "-"}, {70, "="}, {71, "["}, {72, "]"}, {73, "\\"}, {74, ";"}, {75, "'"}, {76, "/"},
        {92, "Page up"}, {93, "Page down"}, {112, "Delete"}, {122, "Home"}, {123, "End"}, {124, "Insert"}, {NUM_ENTER, "Num Enter"}};
    for (auto& e : t) if (e.c == c) { snprintf(out, n, "%s", e.s); return; }
    if (c >= 131 && c <= 142) { snprintf(out, n, "F%d", c - 130); return; }
    if (c >= 144 && c <= 153) { snprintf(out, n, "Num %d", c - 144); return; }
    snprintf(out, n, "Key %d", c);
}
