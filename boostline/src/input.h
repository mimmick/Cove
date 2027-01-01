#pragma once
#include "common.h"
#include "platform.h"

// Key codes are Android's, on every platform.
namespace key {
enum : uint16_t {
    BACK = 4, DPAD_UP = 19, DPAD_DOWN = 20, DPAD_LEFT = 21, DPAD_RIGHT = 22, DPAD_CENTER = 23,
    A = 29, C = 31, D = 32, E = 33, Q = 45, R = 46, S = 47, W = 51,
    SHIFT_L = 59, SHIFT_R = 60, TAB = 61, SPACE = 62, ENTER = 66, MENU = 82, MEDIA_PLAY_PAUSE = 85,
    BTN_A = 96, BTN_B = 97, BTN_X = 99, BTN_Y = 100, BTN_L1 = 102, BTN_R1 = 103, BTN_L2 = 104, BTN_R2 = 105,
    BTN_L3 = 106, BTN_R3 = 107, BTN_START = 108, BTN_SELECT = 109, ESCAPE = 111, CTRL_L = 113, CTRL_R = 114, NUM_ENTER = 160,
    COUNT = 320
};
}
enum Axis : uint8_t { AX_LX, AX_LY, AX_RX, AX_RY, AX_LT, AX_RT, AX_COUNT };
constexpr uint16_t AXIS_FLAG = 0x1000;
constexpr uint16_t axisCode(Axis a, int dir) { return uint16_t(AXIS_FLAG | a << 1 | (dir < 0)); }

enum Action : uint8_t {
    A_THROTTLE, A_REVERSE, A_STEER_L, A_STEER_R, A_JUMP, A_BOOST, A_SLIDE, A_AIRROLL, A_ROLL_L, A_ROLL_R,
    A_PITCH_UP, A_PITCH_DOWN, A_YAW_L, A_YAW_R, A_BALLCAM, A_REAR, A_LOOK_L, A_LOOK_R, A_LOOK_U, A_LOOK_D, A_RESET,
    A_COUNT
};
constexpr int BIND_SLOTS = 3;
extern const char* const ACTION_NAMES[A_COUNT];

struct InputEvent {
    int64_t t;       // when it happened, not when we read it
    uint16_t code;   // key code, or AXIS_FLAG | axis
    bool gamepad;
    float value;     // key: 0 or 1. axis: -1..1
    int32_t dev = 0; // which controller
};

constexpr int MAX_PLAYERS = 4;

enum DeviceKind : uint8_t { REMOTE, GAMEPAD, KEYBOARD };
// What the system knows of a device. main_android.cpp fills these in; without them, as in the tests, Input goes by the events alone
struct DeviceInfo {
    int pads;            // gamepads in it. Some TVs fold two of a kind into one device, and nothing can tell those apart
    uint32_t hash;       // the same when it comes back
    char name[36];
    bool shifted = false;  // a PlayStation pad on a TV that does not know its buttons, see unshift()
};
extern bool (*deviceInfo)(int32_t id, DeviceInfo& out);          // false if it is not connected
extern int (*deviceList)(int32_t* ids, int most);

// What is held down, on one controller or on all of them together
class Pad {
public:
    void apply(const InputEvent& e);
    void clear();
    float action(Action a) const;
    bool held(Action a) const { return action(a) > 0.5f; }
    bool keyDown(uint16_t k) const { return k < key::COUNT && (keys[k >> 5] >> (k & 31) & 1); }
    float axis(Axis a) const { return axes[a]; }
    bool busy() const;       // something is held or pushed
    bool touched() const;    // or a stick is not quite at rest
    int navX() const;        // the way a menu should move: D-pad, arrows, WASD or left stick
    int navY() const;
    DeviceKind kind = PC ? KEYBOARD : REMOTE;  // of the device, or of the one used last
protected:
    friend class Input;
    float read(uint16_t code) const;
    float trigger(Axis a) const;
    uint32_t keys[key::COUNT / 32] = {};
    float axes[AX_COUNT] = {};
    bool analogTriggers = false;
};

// Timestamped events wait here until the physics tick they belong to. Each device has a Pad of its own.
// Input itself is all of them together, for the menus and for one player, so any device can take over at
// any moment: a key counts while it is held on one of them, and a stick is as far as the one pushed furthest.
// In split screen each player has the Pad of one device.
class Input : public Pad {
public:
    // Some input layers deliver A as a shared keyboard key. The analog
    // trigger still identifies its own device. Latch it separately per pad.
    bool joinPress(const InputEvent& e) {
        if (!e.gamepad || e.code != (AXIS_FLAG | AX_RT)) return false;
        bool& held = source(e.dev).joinHeld;
        if (e.value < .25f) held = false;
        if (held || e.value < .85f) return false;
        held = true;
        return true;
    }
    void push(const InputEvent& e);
    bool popBefore(int64_t t, InputEvent& e);
    void apply(const InputEvent& e);
    void releaseAll();
    void assign(int p, int32_t device);
    bool down(int32_t device, uint16_t code) const { for (const Source& s : src) if (s.used && s.id == device) return s.keyDown(code); return false; }
    bool known(int32_t device) const { for (const Source& s : src) if (s.used && s.id == device) return true; return false; }
    DeviceKind kindOf(int32_t device) const { for (const Source& s : src) if (s.used && s.id == device) return s.kind; return REMOTE; }
    int check(bool all = true);             // drops devices that are gone. Returns players who lost theirs, as bits, and 16 if the one last used went
    bool claim(const InputEvent& e);  // a press on a free device takes the place of a lost one
    int owner(int32_t device) const { for (int p = 0; p < MAX_PLAYERS; p++) if (dev[p] == device) return p; return -1; }
    static constexpr int32_t NOBODY = INT32_MIN;
    Pad player[MAX_PLAYERS];
    int32_t dev[MAX_PLAYERS] = {NOBODY, NOBODY, NOBODY, NOBODY};
    bool lost[MAX_PLAYERS] = {};  // waiting for a controller
    bool anyLost() const { for (bool l : lost) if (l) return true; return false; }
    int pads = -1;           // gamepads the system reports, or -1 if it cannot tell
    bool folded = false;     // two of them share one device
    bool active(int32_t device) const { for (const Source& s : src) if (s.used && s.id == device) return s.busy(); return false; }
    bool drives(int32_t device) const { return !solo || kindOf(device) != GAMEPAD || device == driver; }
    // One car, one gamepad: a second one is ignored until the first has been at rest for half a second
    void setSolo(bool on) { if (on != solo) { solo = on; driver = last; merge(); } }
    int64_t second = 0;      // when a gamepad was last ignored for that
    int32_t last = NOBODY;   // the device used last
    int playing = 0;         // during a split screen match, how many there are
private:
    struct Source : Pad { int32_t id = 0; bool used = false, seen = false; bool joinHeld = false; int64_t heard = 0, moved = 0; } src[16];
    bool solo = false;
    int32_t driver = NOBODY;
    Source& source(int32_t device);
    void merge();
    uint32_t hash[MAX_PLAYERS] = {};
    InputEvent q[256];
    unsigned head = 0, tail = 0;
    int64_t heard[MAX_PLAYERS] = {};
};
extern Input input;
uint16_t unshift(uint16_t code);
void bindName(uint16_t code, char* out, int n);
