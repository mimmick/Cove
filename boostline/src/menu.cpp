#include "audio.h"
#include "game.h"
#include <cstdio>

namespace {
enum Kind : uint8_t { ACT, SLIDER, CHOICE };
enum Act { AC_NONE, AC_PLAY, AC_START, AC_FREE, AC_SETTINGS, AC_HELP, AC_QUIT, AC_VIDEO, AC_CAMERA, AC_CONTROLS, AC_AUDIO,
           AC_BINDS, AC_RESUME, AC_LEAVE, AC_BACK, AC_REMATCH, AC_RESET_CAM, AC_RESET_CTL };
struct Item {
    const char* label;
    Kind kind;
    int id;              // action or setting
    float lo, hi, step;  // slider
    const char* fmt;
    const char* const* names;  // choice
    int count;
};
const char* const OFF_ON[] = {"Off", "On"};
const char* const VSYNC[] = {"Off (immediate)", "On"};
const char* const LIMIT[] = {"30", "50", "60", "90", "120", "144", "165", "240", "Unlimited"};
const char* const RES[] = {"540p", "720p", "900p", "1080p"};
const char* const AA[] = {"Off", "2x", "4x"};
const char* const TEAMS[] = {"1 v 1", "2 v 2", "3 v 3"};
const char* const SKILL[] = {"Rookie", "Pro", "All-out"};
const char* const BODY[] = {"Scout", "Brawler", "Wedge"};
#define PICK(label, set, names) {label, CHOICE, set, 0, 0, 0, nullptr, names, int(sizeof names / sizeof *names)}
#define SLIDE(label, set, lo, hi, step, fmt) {label, SLIDER, set, lo, hi, step, fmt, nullptr, 0}
#define DO(label, act) {label, ACT, act, 0, 0, 0, nullptr, nullptr, 0}

const Item MAIN_[] = {DO("PLAY", AC_PLAY), DO("FREE PLAY", AC_FREE), DO("SETTINGS", AC_SETTINGS), DO("HOW TO PLAY", AC_HELP), DO("QUIT", AC_QUIT)};
const Item PLAY_[] = {DO("START MATCH", AC_START), PICK("Teams", S_TEAM_SIZE, TEAMS), PICK("Bots", S_BOT_SKILL, SKILL),
                      SLIDE("Match length", S_MATCH_MIN, 1, 10, 1, "%.0f min"), PICK("Car", S_BODY, BODY)};
const Item SETTINGS_[] = {DO("CONTROLS", AC_CONTROLS), DO("CAMERA", AC_CAMERA), DO("VIDEO", AC_VIDEO), DO("AUDIO", AC_AUDIO)};
const Item VIDEO_[] = {PICK("V-sync", S_VSYNC, VSYNC), PICK("FPS limit", S_FPS_LIMIT, LIMIT), PICK("Resolution", S_RESOLUTION, RES),
                       PICK("Anti-aliasing", S_MSAA, AA), PICK("Show FPS", S_SHOW_FPS, OFF_ON)};
const Item CAMERA_[] = {SLIDE("Field of view", S_FOV, 60, 110, 1, "%.0f"), SLIDE("Distance", S_CAM_DIST, 100, 400, 10, "%.0f"),
                        SLIDE("Height", S_CAM_HEIGHT, 40, 200, 10, "%.0f"), SLIDE("Angle", S_CAM_ANGLE, -15, 0, 1, "%.0f"),
                        SLIDE("Stiffness", S_CAM_STIFF, 0, 1, .05f, "%.2f"), SLIDE("Swivel speed", S_CAM_SWIVEL, 1, 10, .1f, "%.1f"),
                        SLIDE("Transition speed", S_CAM_TRANSITION, 1, 2, .1f, "%.1f"), PICK("Camera shake", S_CAM_SHAKE, OFF_ON),
                        DO("Reset camera", AC_RESET_CAM)};
const Item CONTROLS_[] = {DO("CHANGE BUTTONS", AC_BINDS), SLIDE("Steering sensitivity", S_STEER_SENS, .1f, 10, .1f, "%.1f"),
                          SLIDE("Aerial sensitivity", S_AIR_SENS, .1f, 10, .1f, "%.1f"), SLIDE("Controller deadzone", S_DEADZONE, 0, .9f, .01f, "%.2f"),
                          SLIDE("Dodge deadzone", S_DODGE_DEADZONE, .05f, 1, .05f, "%.2f"), PICK("TV remote auto-drive", S_REMOTE_ASSIST, OFF_ON),
                          DO("Reset controls", AC_RESET_CTL)};
const Item AUDIO_[] = {SLIDE("Master", S_VOL_MASTER, 0, 100, 5, "%.0f"), SLIDE("Engine", S_VOL_ENGINE, 0, 100, 5, "%.0f"), SLIDE("Effects", S_VOL_SFX, 0, 100, 5, "%.0f")};
const Item PAUSE_[] = {DO("RESUME", AC_RESUME), DO("SETTINGS", AC_SETTINGS), DO("HOW TO PLAY", AC_HELP), DO("LEAVE MATCH", AC_LEAVE)};
const Item RESULT_[] = {DO("REMATCH", AC_REMATCH), DO("MAIN MENU", AC_LEAVE)};
const Item HELP_[] = {DO("BACK", AC_BACK)};

struct Page { const char* title; const Item* items; int n; };
template <int N> constexpr Page page(const char* t, const Item (&i)[N]) { return {t, i, N}; }
Page pageOf(Screen s) {
    switch (s) {
    case SC_MAIN: return page("", MAIN_);
    case SC_PLAY: return page("MATCH", PLAY_);
    case SC_SETTINGS: return page("SETTINGS", SETTINGS_);
    case SC_VIDEO: return page("VIDEO", VIDEO_);
    case SC_CAMERA: return page("CAMERA", CAMERA_);
    case SC_CONTROLS: return page("CONTROLS", CONTROLS_);
    case SC_AUDIO: return page("AUDIO", AUDIO_);
    case SC_PAUSE: return page("PAUSED", PAUSE_);
    case SC_RESULT: return page("", RESULT_);
    case SC_HELP: return page("HOW TO PLAY", HELP_);
    default: return {"", nullptr, 0};
    }
}
constexpr int BIND_ROWS = 9;
}  // namespace

void Game::open(Screen s) {
    if (screen != SC_NONE && depth < 6) { selOf[screen] = sel; stack[depth++] = screen; }
    if (s == SC_MAIN || s == SC_PAUSE || s == SC_RESULT) depth = 0;
    screen = s;
    sel = scroll = bindSlot = 0;
    waitBind = 0;
}
void Game::back() {
    if (settingsDirty) { cfg.save(); settingsDirty = false; }
    if (depth) { screen = stack[--depth]; sel = selOf[screen]; }
    else if (screen == SC_PAUSE) { screen = SC_NONE; jumpBlocked = true; }
    else if (screen == SC_RESULT) activate(AC_LEAVE);
    else if (screen == SC_MAIN) sel = int(sizeof MAIN_ / sizeof *MAIN_) - 1;  // highlight Quit
}

void Game::activate(int act) {
    switch (act) {
    case AC_PLAY: open(SC_PLAY); break;
    case AC_START: case AC_REMATCH: if (settingsDirty) { cfg.save(); settingsDirty = false; } screen = SC_NONE; depth = 0; start(M_MATCH); break;
    case AC_FREE: screen = SC_NONE; depth = 0; start(M_FREE); break;
    case AC_SETTINGS: open(SC_SETTINGS); break;
    case AC_HELP: open(SC_HELP); break;
    case AC_QUIT: quit = true; break;
    case AC_VIDEO: open(SC_VIDEO); break;
    case AC_CAMERA: open(SC_CAMERA); break;
    case AC_CONTROLS: open(SC_CONTROLS); break;
    case AC_AUDIO: open(SC_AUDIO); break;
    case AC_BINDS: open(SC_BINDS); break;
    case AC_RESUME: case AC_BACK: back(); break;
    case AC_LEAVE: start(M_DEMO); screen = SC_NONE; open(SC_MAIN); break;
    case AC_RESET_CAM: { Settings d; d.defaults(); for (int i = S_FOV; i <= S_CAM_SHAKE; i++) cfg.v[i] = d.v[i]; settingsDirty = true; break; }
    case AC_RESET_CTL: { Settings d; d.defaults(); for (int i = S_STEER_SENS; i <= S_REMOTE_ASSIST; i++) cfg.v[i] = d.v[i]; cfg.defaultBinds(); settingsDirty = true; break; }
    }
}

void Game::menuKey(const InputEvent& e) {
    using namespace key;
    if (screen == SC_NONE) {
        if (e.code == BTN_START || e.code == BACK || e.code == ESCAPE) { open(SC_PAUSE); audio::play(SFX_BACK); }
        return;
    }
    if (waitBind > 0) {
        if (e.code == BTN_START) return;  // always pause
        cfg.bind[sel][bindSlot] = e.code == BACK || e.code == ESCAPE ? 0 : e.code;
        waitBind = 0;
        settingsDirty = true;
        audio::play(SFX_SELECT);
        return;
    }
    if (e.code >= DPAD_UP && e.code <= DPAD_RIGHT) {  // move on the press itself, so a quick tap is never missed
        navX = (e.code == DPAD_RIGHT) - (e.code == DPAD_LEFT);
        navY = (e.code == DPAD_DOWN) - (e.code == DPAD_UP);
        navTime = .38f;
        menuMove(navX, navY, false);
        return;
    }
    if (e.code == BACK || e.code == ESCAPE || e.code == BTN_B) { audio::play(SFX_BACK); back(); return; }
    if (e.code == BTN_START && screen == SC_PAUSE) { back(); return; }
    if (e.code != DPAD_CENTER && e.code != ENTER && e.code != NUM_ENTER && e.code != BTN_A && e.code != SPACE) return;
    if (screen == SC_BINDS) { waitBind = 5; audio::play(SFX_SELECT); return; }
    const Item& it = pageOf(screen).items[sel];
    if (it.kind == ACT) { audio::play(it.id == AC_BACK ? SFX_BACK : SFX_SELECT); activate(it.id); }
    else if (it.kind == CHOICE) menuMove(1, 0, false);
}

void Game::menuMove(int dx, int dy, bool repeat) {
    if (screen == SC_BINDS) {
        if (dy) sel = repeat ? int(clampf(sel + dy, 0, A_COUNT - 1)) : (sel + dy + A_COUNT) % A_COUNT;
        if (dx) bindSlot = (bindSlot + dx + BIND_SLOTS) % BIND_SLOTS;
        scroll = int(clampf(scroll, sel - BIND_ROWS + 1, sel));
        audio::play(SFX_MOVE);
        return;
    }
    Page p = pageOf(screen);
    if (!p.n) return;
    if (dy) {
        if (repeat && (sel + dy < 0 || sel + dy >= p.n)) return;  // a held key stops at the ends
        sel = (sel + dy + p.n) % p.n;
        audio::play(SFX_MOVE);
        return;
    }
    const Item& it = p.items[sel];
    float& v = cfg.v[it.kind == ACT ? 0 : it.id];
    float old = v;
    if (it.kind == SLIDER) v = clampf(roundf((v + dx * it.step) / it.step) * it.step, it.lo, it.hi);
    else if (it.kind == CHOICE) v = float((int(v + .5f) + dx + it.count) % it.count);
    if (v == old) return;
    settingsDirty = true;
    audio::play(SFX_MOVE);
    if (it.id <= S_MSAA && it.id != S_FPS_LIMIT) videoChanged = true;
    audio::volumes(cfg.v[S_VOL_MASTER] / 100, cfg.v[S_VOL_ENGINE] / 100, cfg.v[S_VOL_SFX] / 100);
}

void Game::menuTick() {
    using namespace key;
    int x = 0, y = 0;
    if (screen != SC_NONE) {
        x = (input.keyDown(DPAD_RIGHT) || input.axis(AX_LX) > .55f) - (input.keyDown(DPAD_LEFT) || input.axis(AX_LX) < -.55f);
        y = (input.keyDown(DPAD_DOWN) || input.axis(AX_LY) > .55f) - (input.keyDown(DPAD_UP) || input.axis(AX_LY) < -.55f);
        if (y) x = 0;
    }
    if (waitBind > 0) {
        waitBind -= TICK_DT;
        static float rest[AX_COUNT];
        if (waitBind > 4.8f) for (int a = 0; a < AX_COUNT; a++) rest[a] = input.axis(Axis(a));
        else for (int a = 0; a < AX_COUNT; a++) {
            float d = input.axis(Axis(a)) - rest[a];
            if (fabsf(d) > .6f && fabsf(input.axis(Axis(a))) > .5f) {
                cfg.bind[sel][bindSlot] = axisCode(Axis(a), d > 0 ? 1 : -1);
                waitBind = 0;
                settingsDirty = true;
                audio::play(SFX_SELECT);
                break;
            }
        }
        navX = x; navY = y;
        navTime = .4f;
        return;
    }
    if (x != navX || y != navY) {
        navX = x; navY = y;
        navTime = .38f;
        if (x || y) menuMove(x, y, false);
    } else if ((x || y) && (navTime -= TICK_DT) <= 0) {
        navTime = x ? .045f : .1f;
        bool slider = false;
        if (screen != SC_BINDS) { Page p = pageOf(screen); slider = p.n && p.items[sel].kind == SLIDER; }
        if (y || slider) menuMove(x, y, true);
    }
}

void Game::menuDraw() {
    using namespace gfx;
    const uint32_t W = rgba(C_WHITE), INK = rgba(C_INK), Y = rgba(C_YELLOW), DIM = rgba(0xa9a5cc);
    char t[64];
    if (mode != M_DEMO) rect(0, 0, 1280, 720, rgba(C_INK, 150));

    if (screen == SC_MAIN) {
        rect(-40, 0, 520, 720, rgba(C_INK, 235), 90);
        text(56, 66, 104, W, "BOOST");
        text(56, 148, 104, Y, "LINE");
        rect(56, 254, 150, 8, rgba(C_BLUE), -2);
        rect(208, 254, 150, 8, rgba(C_ORANGE), -2);
        for (int i = 0; i < int(sizeof MAIN_ / sizeof *MAIN_); i++) {
            float y = 300 + i * 66.f;
            bool s = i == sel;
            if (s) rect(36, y, 340, 56, Y, -14);
            text(s ? 62 : 56, y + 5, 42, s ? INK : W, MAIN_[i].label);
        }
        return;
    }
    if (screen == SC_RESULT) {
        bool win = score[0] > score[1];
        rect(-40, 120, 1400, 230, rgba(win ? C_BLUE : C_ORANGE), 0);
        text(640, 120, 110, W, win ? "VICTORY" : "DEFEAT", 1);
        snprintf(t, sizeof t, "%d - %d", score[0], score[1]);
        text(640, 236, 86, INK, t, 1);
        for (int i = 0; i < 2; i++) {
            float y = 400 + i * 72.f;
            rect(480, y, 330, 60, i == sel ? Y : rgba(C_INK, 235), -16);
            text(638, y + 6, 42, i == sel ? INK : W, RESULT_[i].label, 1);
        }
        return;
    }

    rect(150, 0, 980, 720, rgba(C_INK, 240), 0);
    if (screen == SC_BINDS) {
        text(200, 44, 60, W, "CHANGE BUTTONS");
        static const char* const cols[BIND_SLOTS] = {"GAMEPAD", "KEYBOARD", "TV REMOTE"};
        for (int k = 0; k < BIND_SLOTS; k++) text(610 + k * 190.f, 122, 22, DIM, cols[k], 1);
        for (int r = 0; r < BIND_ROWS; r++) {
            int a = r + scroll;
            float y = 154 + r * 52.f;
            bool s = a == sel;
            rect(190, y, 320, 46, s ? rgba(0x3a2f7d) : rgba(0x221c4c), -10);
            text(204, y + 6, 30, s ? Y : W, ACTION_NAMES[a]);
            for (int k = 0; k < BIND_SLOTS; k++) {
                bool c = s && k == bindSlot;
                rect(520 + k * 190.f, y, 182, 46, c ? Y : s ? rgba(0x3a2f7d) : rgba(0x221c4c), -10);
                bindName(cfg.bind[a][k], t, sizeof t);
                text(607 + k * 190.f, y + 8, 26, c ? INK : W, c && waitBind > 0 ? "..." : t, 1);
            }
        }
        float h = 468.f * BIND_ROWS / int(A_COUNT);
        rect(1100, 154, 6, 468, rgba(0x221c4c));
        rect(1100, 154 + 468.f * scroll / int(A_COUNT), 6, h, Y);
        if (waitBind > 0) {
            rect(330, 290, 620, 120, Y, -20);
            text(640, 300, 46, INK, "PRESS A BUTTON OR MOVE A STICK", 1);
            snprintf(t, sizeof t, "Back clears it.  Keeps the old one in %d", int(waitBind) + 1);
            text(640, 356, 28, INK, t, 1);
        } else text(640, 646, 24, DIM, "OK to change     Left / right picks the column     Back when done", 1);
        return;
    }

    Page p = pageOf(screen);
    text(200, 44, 68, W, p.title);
    rect(200, 126, 90, 7, Y, -2);
    if (screen == SC_HELP) {
        static const char* const rows[][4] = {{"", "GAMEPAD", "KEYBOARD", "TV REMOTE"}, {"Drive / reverse", "R2 / L2", "W / S", "Drives itself / Down"},
            {"Steer, tilt in the air", "Left stick", "A D W S", "Left / Right"}, {"Jump, again to dodge", "A", "Space", "OK"},
            {"Boost", "B", "Shift", "Up"}, {"Powerslide, air roll", "X", "Ctrl", "-"}, {"Ball camera", "Y", "C", "Menu"}, {"Pause", "Start", "Esc", "Back"}};
        for (int i = 0; i < 8; i++)
            for (int k = 0; k < 4; k++)
                text(k ? 420 + k * 180.f : 200, 158 + i * 46.f, i ? 30 : 22, !i ? DIM : k ? W : Y, rows[i][k], k ? 1 : 0);
        text(200, 542, 26, DIM, "These are the defaults. Change any of them in Settings > Controls.");
        rect(200, 596, 200, 56, Y, -14);
        text(292, 601, 42, INK, "BACK", 1);
        return;
    }
    for (int i = 0; i < p.n; i++) {
        const Item& it = p.items[i];
        float y = 166 + i * 56.f;
        bool s = i == sel;
        rect(190, y, 900, 50, s ? Y : rgba(0x221c4c), -12);
        const uint32_t fg = s ? INK : W;
        text(212, y + 6, 34, fg, it.label);
        if (it.kind == SLIDER) {
            float v = cfg.v[it.id], f = (v - it.lo) / (it.hi - it.lo);
            rect(600, y + 20, 340, 10, s ? rgba(0xb8950a) : rgba(0x3a2f7d), 0);
            rect(600, y + 20, 340 * f, 10, s ? INK : rgba(C_BLUE), 0);
            rect(600 + 340 * f - 7, y + 10, 14, 30, fg, -3);
            snprintf(t, sizeof t, it.fmt, double(v == 0 ? 0.f : v));
            text(1062, y + 6, 34, fg, t, 2);
        } else if (it.kind == CHOICE) {
            text(860, y + 6, 34, fg, it.names[cfg.i(Setting(it.id))], 1);
            if (s) { text(664, y + 6, 34, INK, "<"); text(1046, y + 6, 34, INK, ">"); }
        }
    }
    if (screen == SC_PLAY) {  // plates behind the three cars that Game::render draws
        static const char* const about[3] = {"Tall and quick to turn", "Long and flat for big hits", "Low, wide and stable"};
        for (int i = 0; i < 3; i++) {
            bool on = i == cfg.i(S_BODY);
            float x = 190 + i * 304.f;
            if (on) rect(x - 5, 461, 302, 238, Y, 0);
            rect(x, 466, 292, 228, on ? rgba(0x4a3cb0) : rgba(0x2b2459), 0);
            rect(x, 640, 292, 54, on ? Y : rgba(0x221c4c), 0);
            text(x + 146, 640, 28, on ? INK : W, BODY[i], 1);
            text(x + 146, 668, 20, on ? INK : DIM, about[i], 1);
        }
    }
    if (screen == SC_VIDEO) {
        const char* n = !cfg.on(S_VSYNC) ? "Frames are shown as soon as they are ready. Physics stays at 120 ticks a second."
                                         : "Frames wait for the TV. Physics stays at 120 ticks a second.";
        text(200, 470, 26, DIM, n);
        text(200, 502, 26, DIM, "Lower resolution and anti-aliasing use less memory.");
    }
}
