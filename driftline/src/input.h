#pragma once
#include "common.h"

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

constexpr int MAX_PLAYERS = 4;

// What is held down, on one controller or on all of them together
class Pad {
public:
    void apply(const InputEvent& e);
    void clear();
    float action(Action a) const;
    bool held(Action a) const { return action(a) > 0.5f; }
    bool keyDown(uint16_t k) const { return k < key::COUNT && (keys[k >> 5] >> (k & 31) & 1); }
    float axis(Axis a) const { return axes[a]; }
    bool onRemote = true;    // last used device was a TV remote
    bool onPad = true;       // ... or a gamepad rather than a keyboard
    uint8_t make = MAKE_XBOX;
    int binds(Action a, uint16_t* out) const;  // the buttons for it on whatever was used last, up to three
private:
    float read(uint16_t code) const;
    uint32_t keys[key::COUNT / 32] = {};
    float axes[AX_COUNT] = {};
    bool analogTriggers = false;
};

// Timestamped events wait here until the physics tick they belong to. Input itself holds every
// device together, for the menus and for one player. In split screen each player has a Pad too.
class Input : public Pad {
public:
    void push(const InputEvent& e);
    bool popBefore(int64_t t, InputEvent& e);
    void apply(const InputEvent& e);
    void releaseAll();
    void assign(int p, int32_t device) { player[p].clear(); dev[p] = device; }
    int owner(int32_t device) const { for (int p = 0; p < MAX_PLAYERS; p++) if (dev[p] == device) return p; return -1; }
    static constexpr int32_t NOBODY = INT32_MIN;
    Pad player[MAX_PLAYERS];
    int32_t dev[MAX_PLAYERS] = {NOBODY, NOBODY, NOBODY, NOBODY};
    int playing = 0;         // during a split screen match, how many there are
private:
    InputEvent q[256];
    unsigned head = 0, tail = 0;
    int64_t heard[MAX_PLAYERS] = {};
};
extern Input input;
void bindName(uint16_t code, char* out, int n);
