#pragma once
#include "common.h"
#include "platform.h"

// Key codes are Android's, on every platform.
namespace key {
enum : uint16_t {
    BACK = 4, DPAD_UP = 19, DPAD_DOWN = 20, DPAD_LEFT = 21, DPAD_RIGHT = 22, DPAD_CENTER = 23,
    A = 29, C = 31, D = 32, E = 33, Q = 45, R = 46, S = 47, W = 51,
    SHIFT_L = 59, TAB = 61, SPACE = 62, ENTER = 66, MENU = 82, MEDIA_PLAY_PAUSE = 85,
    BTN_A = 96, BTN_B = 97, BTN_X = 99, BTN_Y = 100, BTN_L1 = 102, BTN_R1 = 103, BTN_L2 = 104, BTN_R2 = 105,
    BTN_L3 = 106, BTN_R3 = 107, BTN_START = 108, BTN_SELECT = 109, ESCAPE = 111, CTRL_L = 113, NUM_ENTER = 160,
    COUNT = 320
};
}
enum Axis : uint8_t { AX_LX, AX_LY, AX_RX, AX_RY, AX_LT, AX_RT, AX_COUNT };
constexpr uint16_t AXIS_FLAG = 0x1000;
constexpr uint16_t axisCode(Axis a, int dir) { return uint16_t(AXIS_FLAG | a << 1 | (dir < 0)); }

enum Action : uint8_t {
    A_GAS, A_BRAKE, A_STEER_L, A_STEER_R, A_DRIFT, A_BOOST, A_ITEM, A_REAR, A_UP, A_DOWN,
    A_COUNT
};
constexpr int BIND_SLOTS = 5;  // three for a gamepad, then a keyboard and a TV remote
enum Make : uint8_t { MAKE_XBOX, MAKE_PLAYSTATION };  // whose signs a gamepad has on its buttons
extern const char* const ACTION_NAMES[A_COUNT];

struct InputEvent {
    int64_t t;       // when it happened, not when we read it
    uint16_t code;   // key code, or AXIS_FLAG | axis
    bool gamepad;
    float value;     // key: 0 or 1. axis: -1..1
    int32_t dev = 0; // which controller
    uint8_t make = MAKE_XBOX;
};

constexpr int MAX_PLAYERS = 4, MAX_DEVICES = 16;

// What is held down, on one controller or on several together
class Pad {
public:
    bool apply(const InputEvent& e);  // true if it was a deliberate press, which tells what kind of device this is
    void clear();
    void add(const Pad& p);           // holds whatever either of them holds
    void looksLike(const Pad& p) { onRemote = p.onRemote; onPad = p.onPad; make = p.make; }
    bool idle() const;
    void nav(int& x, int& y, bool letters = false) const;  // the way it points in a menu
    float action(Action a) const;
    bool held(Action a) const { return action(a) > 0.5f; }
    bool keyDown(uint16_t k) const { return k < key::COUNT && (keys[k >> 5] >> (k & 31) & 1); }
    float axis(Axis a) const { return axes[a]; }
    bool onRemote = !PC;    // last used device was a TV remote
    bool onPad = !PC;       // ... or a gamepad rather than a keyboard
    uint8_t make = MAKE_XBOX;
    int binds(Action a, uint16_t* out) const;  // the buttons for it on whatever was used last, up to three
private:
    float read(uint16_t code) const;
    uint32_t keys[key::COUNT / 32] = {};
    float axes[AX_COUNT] = {};
    bool analogTriggers = false;
    bool typed = false;      // it has letters, so its arrow keys are not a remote's
};

// Everything that has been plugged in or pressed
struct Device {
    int32_t id = INT32_MIN;
    Pad pad;
    char name[40] = "";
    int64_t heard = 0, busy = 0;  // when it last said anything, and when something on it was last held
    bool gamepad = false; bool joinHeld = false;
    uint8_t copies = 1;      // how many controllers the system passes off as this one
    int navX = 0;            // on the controllers screen
};

// Timestamped events wait here until the physics tick they belong to. Input itself holds every device
// together, for the menus. One player drives with `solo`: every remote and keyboard, and one gamepad at a
// time, so that a second one lying around or in other hands does not steer the same car. In split screen
// each player has a device, and a Pad that holds only that.
class Input : public Pad {
public:
    // Some input layers deliver A as a shared keyboard key. The analog
    // trigger still identifies its own device. Latch it separately per pad.
    bool joinPress(const InputEvent& e) {
        if (!e.gamepad || e.code != (AXIS_FLAG | AX_RT)) return false;
        bool& held = device(e.dev).joinHeld;
        if (e.value < .25f) held = false;
        if (held || e.value < .85f) return false;
        held = true;
        return true;
    }
    void push(const InputEvent& e);
    bool popBefore(int64_t t, InputEvent& e);
    bool apply(const InputEvent& e);  // true if the press only gave a player this device, and means nothing more
    void releaseAll();
    void assign(int p, int32_t device);
    void swap(int32_t device, int p); // gives it to player p. Whoever had that one gets the player this device had
    Device& device(int32_t id);
    Device* find(int32_t id) { for (Device& d : devices) if (d.id == id && id != NOBODY) return &d; return nullptr; }
    void remove(int32_t id);          // it was switched off or unplugged
    int gamepads() const { int n = 0; for (const Device& d : devices) n += d.id != NOBODY && d.gamepad ? d.copies : 0; return n; }
    bool merged() const { for (const Device& d : devices) if (d.id != NOBODY && d.copies > 1) return true; return false; }
    bool down(const InputEvent& e) { const Device* d = find(e.dev); return d && d->pad.keyDown(e.code); }
    int owner(int32_t device) const { for (int p = 0; p < MAX_PLAYERS; p++) if (dev[p] == device) return p; return -1; }
    static constexpr int32_t NOBODY = INT32_MIN;
    Pad player[MAX_PLAYERS], solo;
    Device devices[MAX_DEVICES];
    int32_t driver = NOBODY; // the gamepad that drives when one person plays
    int32_t last = NOBODY;   // the device used last
    bool menu = true;        // a menu is open, where any gamepad may become the driver
    bool gone[MAX_PLAYERS] = {}, lost = false;  // a player's device went away, and that just happened
    int32_t dev[MAX_PLAYERS] = {NOBODY, NOBODY, NOBODY, NOBODY};
    int64_t pressed = 0;     // when the first thing happened that no picture shows yet
    int playing = 0;         // during a split screen match, how many there are
private:
    void combine();
    InputEvent q[256];
    unsigned head = 0, tail = 0;
};
extern Input input;
void bindName(uint16_t code, char* out, int n);
