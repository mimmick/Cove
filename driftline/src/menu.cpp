#include "game.h"
#include "../../lan/menu_grid.h"
#include "cars.h"
#include "hud.h"
#include <algorithm>
#include <cstdio>

namespace {
enum Kind : uint8_t { ACT, SLIDER, CHOICE };
enum Act { AC_NONE, AC_CUP, AC_SINGLE, AC_TRIAL, AC_JOIN, AC_START, AC_SETTINGS, AC_HELP, AC_QUIT, AC_VIDEO, AC_CAMERA, AC_CONTROLS, AC_AUDIO,
           AC_BINDS, AC_RESUME, AC_AGAIN, AC_LEAVE, AC_BACK, AC_NEXT, AC_CHANGE, AC_PADS, AC_RESET_CAM, AC_RESET_CTL, AC_WINDOW, AC_STORE,
           AC_LAN, AC_HOST, AC_LOBBY, AC_HOST_CODE, AC_JOIN_CODE, AC_FOUND };  // AC_FOUND + which
struct Item {
    const char* label;
    Kind kind;
    int id;              // action or setting
    float lo, hi, step;  // slider
    const char* fmt;
    const char* const* names;  // choice
    int count;
    const char* tip = nullptr;  // shown under the list while the row is selected
};
const char* const OFF_ON[] = {"Off", "On"};
const char* const VSYNC[] = {"Off (immediate)", "On"};
const char* const LIMIT[] = {"30", "50", "60", "90", "120", "144", "165", "240", "Unlimited"};
const char* const RES[] = {"540p", "720p", "900p", "1080p"
#if defined(_WIN32) || defined(COVE_STEAMOS)
    , "1440p", "Full"
#endif
    , "800p"
};
const char* const AA[] = {"Off", "2x", "4x"};
const char* const HDR[] = {"Off", "OLED", "Mini-LED"};
const char* const SPEED[] = {"Cruise", "Rush", "Hyper"};
const char* const SKILL[] = {"Easy", "Normal", "Hard"};
const char* const WHO[] = {"Off", TV_PC("TV remote only", "On")
#if !defined(_WIN32) && !defined(COVE_STEAMOS)
    , "Always"
#endif
};
const char* const HINTS[] = {"Off", "When useful", "Always"};
const char* const CUP[] = {"Circuit Cup", "Eclipse Cup", "Arcade Cup", "Final Level Cup"};
const char* const TRACK[] = {"Bitstream Speedway", "Prism Harbor", "Relay Canyon", "Skyline Exchange", "Voltage Foundry", "Ghost Sector", "Helix Tower", "Eclipse Core",
                             "Toybox Boulevard", "Lava Cache", "Tilt Table", "Titan Yard", "Cloud Save", "Gear Grinder", "Wireframe Woods", "Unbeatable"};
static_assert(sizeof TRACK / sizeof *TRACK == NUM_TRACKS);
const char* const VEHICLE[] = {"Extra Life", "Final Boss", "Egg Hunter", "Level Six", "Gatecrasher", "Disc Jockey", "Glowdillo", "Third Key", "Insert Coin", "Glitchzilla",
                               "Solo Queue", "Side Quest", "Lag Spike", "Steam Punk'd", "Beta Build", "Rage Quit"};
static_assert(sizeof VEHICLE / sizeof *VEHICLE == NUM_BODIES);
const char* const COLOUR[] = {"Red", "Orange", "Gold", "Lemon", "Lime", "Leaf", "Green", "Teal", "Sky", "Cyan", "Indigo", "Violet", "Purple", "Magenta", "Pink", "Rose", "White"};
static_assert(sizeof COLOUR / sizeof *COLOUR == NUM_COLOURS);
const char* const SPLIT[] = {"Stacked", "Side by side"};
const char* const RACES[] = {"Grand Prix", "Single race"};
#define PICK(label, set, names, ...) {label, CHOICE, set, 0, 0, 0, nullptr, names, int(sizeof names / sizeof *names) __VA_OPT__(,) __VA_ARGS__}
#define SLIDE(label, set, lo, hi, step, fmt, ...) {label, SLIDER, set, lo, hi, step, fmt, nullptr, 0 __VA_OPT__(,) __VA_ARGS__}
#define DO(label, act, ...) {label, ACT, act, 0, 0, 0, nullptr, nullptr, 0 __VA_OPT__(,) __VA_ARGS__}
#ifndef VERSION_NAME
#define VERSION_NAME dev
#endif
#define TEXT_(x) #x
#define TEXT(x) TEXT_(x)

Item MAIN_[] = {DO("GRAND PRIX", AC_CUP), DO("SINGLE RACE", AC_SINGLE), DO("TIME TRIAL", AC_TRIAL), DO("SPLIT SCREEN", AC_JOIN), DO("SAME WI-FI", AC_LAN), DO("SETTINGS", AC_SETTINGS), DO("HOW TO PLAY", AC_HELP), DO("QUIT", AC_QUIT)};
#define RIVALS PICK("Rivals", S_BOT_SKILL, SKILL, "They adapt a little to how you drive, from race to race.")
#define COMMON PICK("Speed", S_CLASS, SPEED)
#define CAR PICK("Mirror", S_MIRROR, OFF_ON), PICK("Vehicle", S_BODY, VEHICLE), PICK("Colour", S_COLOUR, COLOUR)
const Item CUP_[] = {DO("START", AC_START), PICK("Cup", S_CUP, CUP), COMMON, RIVALS, CAR};
const Item SINGLE_[] = {DO("START", AC_START), PICK("Track", S_TRACK, TRACK), COMMON, RIVALS, CAR};
const Item TRIAL_[] = {DO("START", AC_START), PICK("Track", S_TRACK, TRACK), COMMON, CAR};
#define SHARED COMMON, RIVALS, PICK("Mirror", S_MIRROR, OFF_ON), PICK("Screen", S_SPLIT, SPLIT)
const Item SPLIT_CUP_[] = {DO("START", AC_START), PICK("Race", S_SPLIT_RACE, RACES), PICK("Cup", S_CUP, CUP), SHARED};
const Item SPLIT_ONE_[] = {DO("START", AC_START), PICK("Race", S_SPLIT_RACE, RACES), PICK("Track", S_TRACK, TRACK), SHARED};
const Item SETTINGS_[] = {DO("CONTROLS", AC_CONTROLS, "Buttons, steering help and deadzone"), DO("CAMERA", AC_CAMERA, "Distance, height and field of view"),
                          DO("VIDEO", AC_VIDEO, "V-sync, frame rate, resolution and nameplates"), DO("AUDIO", AC_AUDIO, "Volume, and music on or off")
#if defined(_WIN32) || defined(COVE_STEAMOS)
                          , DO("FULL SCREEN", AC_WINDOW, "From the whole screen to a window and back. F11 does the same.")
                          , DO("MICROSOFT STORE", AC_STORE, "Updates, and a place to rate the game")  // the last: see pageOf
#endif
                          };
const Item VIDEO_[] = {PICK("V-sync", S_VSYNC, VSYNC, "Off shows each frame as soon as it is ready. Physics stays at 60 ticks a second either way."),
                       PICK("FPS limit", S_FPS_LIMIT, LIMIT, "The game speed never changes with the frame rate." TV_PC(" Three or four players run at 30.", "")),
                       PICK("Resolution", S_RESOLUTION, RES, "Lower is faster and uses less memory."),
                       PICK("Keep it smooth", S_SMOOTH, OFF_ON, "Lowers the resolution a little by itself if a race can't keep up."),
#if !defined(_WIN32) && !defined(COVE_STEAMOS)
                       PICK("HDR", S_HDR, HDR, "Lights that glow, on a black that stays black. It turns itself off if races run slowly with it."),
#endif
                       PICK("Anti-aliasing", S_MSAA, AA, "Smooths edges. Off is faster and uses less memory."), PICK("Show FPS", S_SHOW_FPS, OFF_ON),
                       PICK("Nameplates", S_NAMEPLATES, OFF_ON, "Names above the other cars."), PICK("CRT screen", S_TUBE, OFF_ON, "Faint lines across the picture, like an old arcade screen.")};
const Item CAMERA_[] = {SLIDE("Field of view", S_FOV, 60, 110, 1, "%.0f", "Widens a little as you speed up."), SLIDE("Distance", S_CAM_DIST, 200, 500, 10, "%.0f"),
                        SLIDE("Height", S_CAM_HEIGHT, 60, 260, 10, "%.0f"), PICK("Camera shake", S_CAM_SHAKE, OFF_ON), DO("Reset camera", AC_RESET_CAM)};
const Item CONTROLS_[] = {DO("CHANGE BUTTONS", AC_BINDS), DO("CONTROLLERS", AC_PADS, "Everything that is connected, and who plays with it"), PICK("Automatic throttle", S_AUTO_GAS, WHO, "Drives forward by itself. Hold brake to slow down."),
                          PICK("Steering help", S_HELP, WHO, "Holds your lane, and starts a drift when you hold a direction through a bend."),
                          SLIDE("Steering sensitivity", S_STEER_SENS, .3f, 3, .05f, "%.2f"),
                          SLIDE("Controller deadzone", S_DEADZONE, 0, .9f, .01f, "%.2f", "How far the stick moves before anything happens."), PICK("Button tips", S_HINTS, HINTS, "Shows the buttons of whatever each player holds, as they are set."), DO("Reset controls", AC_RESET_CTL)};
const Item AUDIO_[] = {SLIDE("Master", S_VOL_MASTER, 0, 100, 5, "%.0f"), SLIDE("Engine", S_VOL_ENGINE, 0, 100, 5, "%.0f"), SLIDE("Effects", S_VOL_SFX, 0, 100, 5, "%.0f"),
                       SLIDE("Music", S_VOL_MUSIC, 0, 100, 5, "%.0f", "0 turns it off."),
                       PICK("Rivals' horns", S_HORNS, OFF_ON, "Your two rivals sound their horns and flash their lights at you.")};
const Item PAUSE_[] = {DO("RESUME", AC_RESUME), DO("RESTART", AC_AGAIN), DO("CONTROLLERS", AC_PADS), DO("SETTINGS", AC_SETTINGS), DO("HOW TO PLAY", AC_HELP), DO("LEAVE RACE", AC_LEAVE)};
const Item PAUSE_CUP_[] = {DO("RESUME", AC_RESUME), DO("CONTROLLERS", AC_PADS), DO("SETTINGS", AC_SETTINGS), DO("HOW TO PLAY", AC_HELP), DO("LEAVE CUP", AC_LEAVE)};
const Item RESULT_[] = {DO("RACE AGAIN", AC_AGAIN), DO("CHANGE RACE", AC_CHANGE), DO("MAIN MENU", AC_LEAVE)};
const Item RESULT_CUP_[] = {DO("NEXT", AC_NEXT)};
const Item PODIUM_[] = {DO("RACE AGAIN", AC_AGAIN), DO("MAIN MENU", AC_LEAVE)};
const Item HELP_[] = {DO("BACK", AC_BACK)};
// Between devices
const Item PAUSE_HOST_[] = {DO("RESUME", AC_RESUME), DO("CONTROLLERS", AC_PADS), DO("SETTINGS", AC_SETTINGS), DO("HOW TO PLAY", AC_HELP), DO("END FOR ALL", AC_LOBBY)};
const Item PAUSE_GUEST_[] = {DO("RESUME", AC_RESUME), DO("CONTROLLERS", AC_PADS), DO("SETTINGS", AC_SETTINGS), DO("HOW TO PLAY", AC_HELP), DO("LEAVE", AC_LEAVE)};
const Item RESULT_HOST_[] = {DO("RACE AGAIN", AC_AGAIN), DO("LOBBY", AC_LOBBY)};  // the podium as well
const Item RESULT_GUEST_[] = {DO("STAY", AC_NONE), DO("LEAVE", AC_LEAVE)};
Item LAN_[11] = {DO("HOST A RACE", AC_HOST), DO("HOST WITH A CODE", AC_HOST_CODE), DO("JOIN WITH A CODE", AC_JOIN_CODE)};  // and those of others, see Game::menuTick
int lans = 1;
int own() { return lan::service[0] ? 3 : 1; }  // of LAN_ are there without anybody else
enum { ALONE, HOSTS, VISITS } part = ALONE;

struct Page { const char* title; const Item* items; int n; };
template <int N> constexpr Page page(const char* t, const Item (&i)[N]) { return {t, i, N}; }
bool meeting = false;  // in a lobby
Page pageOf(Screen s, Mode setup, bool split, Mode mode) {
    const char* const together = lan::service[0] ? "PLAY TOGETHER" : "SAME WI-FI";
    const char* const title = meeting ? together : "SPLIT SCREEN";
    switch (s) {
    case SC_MAIN: MAIN_[4].label = together; return page("", MAIN_);
    case SC_SETUP: return split ? cfg.i(S_SPLIT_RACE) ? page(title, SPLIT_ONE_) : page(title, SPLIT_CUP_)
                                : setup == M_CUP ? page("GRAND PRIX", CUP_) : setup == M_SINGLE ? page("SINGLE RACE", SINGLE_) : page("TIME TRIAL", TRIAL_);
    case SC_SETTINGS: { Page p = page("SETTINGS", SETTINGS_); if (PC && !pc::store) p.n--; return p; }
    case SC_VIDEO: return page("VIDEO", VIDEO_);
    case SC_CAMERA: return page("CAMERA", CAMERA_);
    case SC_CONTROLS: return page("CONTROLS", CONTROLS_);
    case SC_AUDIO: return page("AUDIO", AUDIO_);
    case SC_LAN: return {together, LAN_, lans};
    case SC_PAUSE: return part == HOSTS ? page("RACE GOES ON", PAUSE_HOST_) : part == VISITS ? page("RACE GOES ON", PAUSE_GUEST_) : mode == M_CUP ? page("PAUSED", PAUSE_CUP_) : page("PAUSED", PAUSE_);
    case SC_RESULT: return part == VISITS ? page("", RESULT_GUEST_) : part == HOSTS && mode != M_CUP ? page("", RESULT_HOST_) : mode == M_CUP ? page("", RESULT_CUP_) : page("", RESULT_);
    case SC_PODIUM: return part == HOSTS ? page("", RESULT_HOST_) : part == VISITS ? page("", RESULT_GUEST_) : page("", PODIUM_);
    case SC_HELP: return page("HOW TO PLAY", HELP_);
    default: return {"", nullptr, 0};
    }
}
#define PAGE pageOf(screen, setup, setupSplit, mode)
constexpr int BIND_ROWS = 9;
bool actionGrid(Screen s){return s == SC_MAIN || s == SC_PAUSE || s == SC_SETTINGS;}
// The buttons that mean yes and no on whatever was used last
uint16_t yesKey(const Pad& p) { return p.onRemote ? key::DPAD_CENTER : p.onPad ? key::BTN_A : key::ENTER; }
uint16_t noKey(const Pad& p) { return p.onRemote ? key::BACK : p.onPad ? key::BTN_B : key::ESCAPE; }
struct Bit { uint16_t key; const char* text; };  // a button to draw, or else words
// A line of words with buttons among them, centred on x
void prompt(float x, float y, float h, uint32_t colour, uint8_t make, std::initializer_list<Bit> bits) {
    float w = 0;
    for (const Bit& b : bits) w += (b.key ? keyCap(0, 0, h, b.key, make, 0) : gfx::textWidth(h * .92f, b.text)) + 8;
    x -= (w - 8) / 2;
    for (const Bit& b : bits) x += (b.key ? keyCap(x, y, h, b.key, make) : gfx::text(x, y, h * .92f, colour, b.text)) + 8;
}
const char MERGED[] = "This " TV_PC("TV", "PC") " reports %d controllers as one, so it can't tell them apart. Use one with a cable, or of another kind.";
constexpr uint32_t DIM_ = 0xa9a5cc, ROW_ = 0x2b2566, NEON[2] = {0x55e6ff, 0xffa83d};
}  // namespace

void Game::open(Screen s) {
    if (screen != SC_NONE && depth < 6) { selOf[screen] = sel; stack[depth++] = screen; }
    if (s == SC_MAIN || s == SC_PAUSE || s == SC_RESULT || s == SC_PODIUM) depth = 0;
    screen = s;
    meeting = net.s.active();
    part = !net.on ? ALONE : net.guest ? VISITS : HOSTS;
    sel = scroll = bindSlot = 0;
    waitBind = 0;
    enter = 1;
    deaf = net.on && (s == SC_RESULT || s == SC_PODIUM) ? .8f : 0;
    held = deaf > 0;
}
void Game::close() {
    if (settingsDirty) { cfg.save(); settingsDirty = false; }
    screen = SC_NONE;
    depth = 0;
}
void Game::back() {
    if (settingsDirty) { cfg.save(); settingsDirty = false; }
    if (screen == SC_LAN) { net.s.leave(); net.word[0] = 0; }
    if (screen == SC_CODE) net.s.far.stop();
    if (depth) { screen = stack[--depth]; sel = selOf[screen]; enter = -1; }
    else if (screen == SC_PAUSE) { screen = SC_NONE; for (Player& p : players) p.blocked = true; }
    else if ((screen == SC_RESULT || screen == SC_PODIUM) && part == VISITS) sel = 1;  // the second press decides
    else if (screen == SC_RESULT) { if (mode == M_CUP) activate(AC_NEXT); else activate(part == HOSTS ? AC_LOBBY : AC_LEAVE); }
    else if (screen == SC_PODIUM) activate(part == HOSTS ? AC_LOBBY : AC_LEAVE);
    else if (screen == SC_MAIN) sel = int(sizeof MAIN_ / sizeof *MAIN_) - 1;  // highlight Quit
}

void Game::activate(int act) {
    const bool lobby = net.s.role == lan::HOST;
    auto race_ = [&](Mode m, int id) { if (lobby) netStart(m, id); else start(m, id); };
    switch (act) {
    case AC_CUP: case AC_SINGLE: case AC_TRIAL: setup = act == AC_CUP ? M_CUP : act == AC_SINGLE ? M_SINGLE : M_TRIAL; setupSplit = false; open(SC_SETUP); break;
    case AC_JOIN:
        for (int p = 0; p < MAX_PLAYERS; p++) { players[p] = Player(); input.assign(p, Input::NOBODY); }
        input.playing = 0;
        setupSplit = true;
        open(SC_JOIN);
        break;
    case AC_START: {
        Mode m = setup;
        if (lobby) m = cfg.i(S_SPLIT_RACE) ? M_SINGLE : M_CUP;
        else if (setupSplit) {  // close the gaps, in case someone in the middle left
            m = cfg.i(S_SPLIT_RACE) ? M_SINGLE : M_CUP;
            numPlayers = 0;
            for (int p = 0; p < MAX_PLAYERS; p++)
                if (players[p].in) {
                    const int32_t d = input.dev[p];
                    if (p != numPlayers) { players[numPlayers] = players[p]; players[p] = Player(); input.assign(p, Input::NOBODY); }
                    input.assign(numPlayers++, d);
                }
        } else { numPlayers = 1; players[0] = Player(); }
        close();
        cup = cfg.i(S_CUP);
        leg = 0;
        mode = M_MENU;
        race_(m, m == M_CUP ? cup * 4 : cfg.i(S_TRACK));
        break;
    }
    case AC_AGAIN: {  // a cup starts over from its first race
        const Mode m = mode;
        close();
        leg = 0;
        mode = M_MENU;
        race_(m, m == M_CUP ? cup * 4 : trackId);
        break;
    }
    case AC_NEXT:
        if (leg == 3) { screen = SC_NONE; net.podium = net.on; open(SC_PODIUM); audio::play(SFX_WIN); break; }
        leg++;
        close();
        race_(M_CUP, cup * 4 + leg);
        break;
    case AC_SETTINGS: open(SC_SETTINGS); break;
    case AC_HELP: open(SC_HELP); break;
    case AC_QUIT: quit = true; break;
    case AC_VIDEO: open(SC_VIDEO); break;
    case AC_CAMERA: open(SC_CAMERA); break;
    case AC_CONTROLS: open(SC_CONTROLS); break;
    case AC_AUDIO: open(SC_AUDIO); break;
    case AC_BINDS: open(SC_BINDS); break;
    case AC_PADS: open(SC_PADS); break;
    case AC_WINDOW: if (pc::fullscreen) pc::fullscreen(); break;
    case AC_STORE: if (pc::store) pc::store(); break;
    case AC_RESUME: case AC_BACK: back(); break;
    case AC_LAN: net.word[0] = 0; open(SC_LAN); netOpen(); break;
    case AC_HOST:
        if (net.s.host()) netEnter();
        else { snprintf(net.word, sizeof net.word, "This device can't host right now."); netOpen(); }
        break;
    case AC_HOST_CODE: activate(AC_HOST); net.s.openFar(); break;
    case AC_JOIN_CODE: net.word[0] = 0; open(SC_CODE); break;
    case AC_FOUND: case AC_FOUND + 1: case AC_FOUND + 2: case AC_FOUND + 3: case AC_FOUND + 4: case AC_FOUND + 5: case AC_FOUND + 6: case AC_FOUND + 7: {
        const lan::Found& f = net.s.found[act - AC_FOUND];
        if (act - AC_FOUND >= net.s.numFound) break;
        if (f.version != Online::VERSION) { audio::play(SFX_WARN); snprintf(net.word, sizeof net.word, "%s has another version of Driftline. Update both.", f.name); break; }
        net.s.join(f.at);
        netEnter();
        break;
    }
    case AC_LOBBY: netEnd(); break;
    case AC_CHANGE: case AC_LEAVE: {
        if (net.on) { netLeave(); break; }
        const bool split = numPlayers > 1;
        mode = M_MENU;
        phase = P_LOADING;
        race.cars = 0;
        input.playing = 0;
        screen = SC_NONE;
        open(SC_MAIN);
        if (act == AC_CHANGE) { setupSplit = split; if (split) { stack[depth++] = SC_MAIN; screen = SC_SETUP; sel = 2; } else { open(SC_SETUP); sel = 1; } }
        else numPlayers = 1;
        break;
    }
    case AC_RESET_CAM: { Settings d; d.defaults(); for (int i = S_FOV; i <= S_CAM_SHAKE; i++) cfg.v[i] = d.v[i]; settingsDirty = true; break; }
    case AC_RESET_CTL: { Settings d; d.defaults(); for (int i = S_STEER_SENS; i <= S_HELP; i++) cfg.v[i] = d.v[i]; cfg.defaultBinds(); settingsDirty = true; break; }
    }
}

void Game::menuKey(const InputEvent& ev) {
    using namespace key;
    InputEvent e = ev;
    if (screen == SC_CODE && codeKey(e)) return;
    if (screen != SC_NONE && waitBind <= 0 && !e.gamepad)  // letters steer in menus too
        e.code = e.code == W ? DPAD_UP : e.code == S ? DPAD_DOWN : e.code == A ? DPAD_LEFT : e.code == D ? DPAD_RIGHT : e.code;
    if (screen == SC_NONE) {
        if (e.code == BTN_START || e.code == BACK || e.code == ESCAPE) {
            if (phase == P_LOADING) return;
            open(SC_PAUSE);
            audio::play(SFX_BACK);
        }
        return;
    }
    if (waitBind > 0) {
        if (e.code == BTN_START) return;  // always pause
        cfg.bind[sel][bindSlot] = e.code == BACK || e.code == ESCAPE ? 0 : e.code == BTN_L2 ? axisCode(AX_LT, 1) : e.code == BTN_R2 ? axisCode(AX_RT, 1) : e.code;
        waitBind = 0;
        settingsDirty = true;
        audio::play(SFX_SELECT);
        return;
    }
    if ((screen == SC_JOIN || screen == SC_LOBBY) && joinKey(e)) return;
    if (deaf > 0) return;
    if (screen == SC_PADS && e.code >= DPAD_UP && e.code <= DPAD_RIGHT) return;  // see padsTick
    if (e.code >= DPAD_UP && e.code <= DPAD_RIGHT) {  // move on the press itself, so a quick tap is never missed
        navX = (e.code == DPAD_RIGHT) - (e.code == DPAD_LEFT);
        navY = (e.code == DPAD_DOWN) - (e.code == DPAD_UP);
        navTime = .26f;
        menuMove(navX, navY, false);
        return;
    }
    if (e.code == BACK || e.code == ESCAPE || e.code == BTN_B) {
        if (screen == SC_RESULT && overTime < 4.2f) return;
        audio::play(SFX_BACK); back(); return; }
    if (e.code == BTN_START && screen == SC_PAUSE) { back(); return; }
    if (e.code != DPAD_CENTER && e.code != ENTER && e.code != NUM_ENTER && e.code != BTN_A && e.code != SPACE) return;
    if (screen == SC_PADS) { audio::play(SFX_BACK); back(); return; }
    if (screen == SC_BINDS) { waitBind = 5; audio::play(SFX_SELECT); return; }
    if (screen == SC_RESULT && overTime < 4.2f) return;  // a button still held from the race
    const Item& it = PAGE.items[sel];
    if (it.kind == ACT) { audio::play(it.id == AC_BACK ? SFX_BACK : SFX_SELECT); activate(it.id); }
    else if (it.kind == CHOICE) menuMove(1, 0, false);
}

void Game::menuMove(int dx, int dy, bool repeat) {
    if (screen == SC_CODE) {
        constexpr int N = int(sizeof lan::LETTERS) - 1;
        if (net.s.far.state == lan::Far::JOINING || net.s.far.state == lan::Far::LINKED) return;
        if (!typed[0]) memset(typed, lan::LETTERS[0], lan::CODE);
        if (dy) typed[sel] = lan::LETTERS[(int(strchr(lan::LETTERS, typed[sel]) - lan::LETTERS) + dy + N) % N];
        if (dx && !repeat) sel = int(clampf(sel + dx, 0, lan::CODE - 1));
        audio::play(SFX_MOVE);
        return;
    }
    if (screen == SC_BINDS) {
        if (dy) sel = repeat ? int(clampf(sel + dy, 0, A_COUNT - 1)) : (sel + dy + A_COUNT) % A_COUNT;
        if (dx) bindSlot = (bindSlot + dx + BIND_SLOTS) % BIND_SLOTS;
        scroll = int(clampf(scroll, sel - BIND_ROWS + 1, sel));
        audio::play(SFX_MOVE);
        return;
    }
    const Page p = PAGE;
    if (!p.n) return;
    if (actionGrid(screen)) {
        const int next = lineup_menu::next(sel,p.n,dx,dy,repeat);
        if(next != sel){sel=next;audio::play(SFX_MOVE);}
        return;
    }
    if (screen == SC_RESULT || screen == SC_PODIUM) {  // these stand side by side
        dy = dx;
        dx = 0;
        if (!dy) return;
    }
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
    bump = 1;
    settingsDirty = true;
    audio::play(SFX_MOVE);
    if (it.kind == CHOICE && (it.id == S_VSYNC || it.id == S_RESOLUTION || it.id == S_MSAA || it.id == S_HDR || it.id == S_SMOOTH)) { videoChanged = true; if (it.id == S_HDR) hdrSlow = false; cfg.v[S_STEP] = 0; }
    applyVolumes();
}

// The join screen. Whoever presses a button gets the next free place, and from then on
// that controller moves only its own player.
bool Game::joinKey(const InputEvent& e) {
    using namespace key;
    const int p = input.owner(e.dev);
    const bool yes = e.code == BTN_A || e.code == DPAD_CENTER || e.code == ENTER || e.code == NUM_ENTER || e.code == SPACE || e.code == BTN_START;
    const bool no = e.code == BACK || e.code == ESCAPE || e.code == BTN_B;
    const bool lobby = screen == SC_LOBBY;
    if (p < 0) {
        if (lobby) {
            if (yes && net.s.active()) { audio::play(SFX_JOIN); netAdd(e.dev); }
            return true;
        }
        if (no) return false;  // someone who is not in goes back to the menu
        if (!yes) return true;
        for (int i = 0; i < MAX_PLAYERS; i++)
            if (!players[i].in) {
                players[i] = Player();
                players[i].in = true;
                for (int n = 0; n < NUM_COLOURS; n++) {  // the first colour nobody has
                    const int c = apart(n);
                    bool taken = false;
                    for (const Player& k : players) taken |= &k != &players[i] && k.in && k.colour == c;
                    if (!taken) { players[i].colour = uint8_t(c); break; }
                }
                players[i].body = uint8_t((cfg.i(S_BODY) + i) % NUM_BODIES);
                input.assign(i, e.dev);
                audio::play(SFX_JOIN);
                break;
            }
        return true;
    }
    Player& k = players[p];
    if (yes) {
        if (lobby ? k.ready && allReady(1) && net.s.role == lan::HOST : allReady()) { audio::play(SFX_SELECT); setupSplit = true; open(SC_SETUP); }
        else { k.ready = !k.ready || e.code == BTN_START; audio::play(k.ready ? SFX_COUNT_GO : SFX_BACK); }
    } else if (no) {
        if (k.ready) k.ready = false;
        else if (lobby) { netRemove(p); if (!joined()) { audio::play(SFX_BACK); netLeave(); return true; } }
        else { k = Player(); input.assign(p, Input::NOBODY); }
        audio::play(SFX_BACK);
    } else if (e.code >= DPAD_UP && e.code <= DPAD_RIGHT) {
        k.navX = (e.code == DPAD_RIGHT) - (e.code == DPAD_LEFT);
        k.navY = (e.code == DPAD_DOWN) - (e.code == DPAD_UP);
        k.navTime = .3f;
        joinMove(k, k.navX, k.navY);
    }
    if (lobby) netPicks();
    return true;
}
void Game::joinMove(Player& p, int dx, int dy) {
    if (p.ready || (!dx && !dy)) return;
    if (dx) p.body = uint8_t((p.body + dx + NUM_BODIES) % NUM_BODIES);
    else
        for (bool taken = true; taken;) {
            p.colour = uint8_t((p.colour + dy + NUM_COLOURS) % NUM_COLOURS);
            taken = false;
            if (screen == SC_LOBBY) taken = netTaken(p.colour, &p); else for (const Player& k : players) taken |= &k != &p && k.in && k.colour == p.colour;
        }
    audio::play(SFX_MOVE);
}
void Game::joinTick() {
    using namespace key;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        Player& p = players[i];
        const Pad& k = input.player[i];
        if (!p.in) continue;
        if (input.gone[i] && screen == SC_LOBBY) { audio::play(SFX_BACK); netRemove(i); if (!joined()) { netLeave(); return; } i--; continue; }
        if (input.gone[i]) { p = Player(); input.assign(i, Input::NOBODY); audio::play(SFX_BACK); continue; }  // its controller was switched off
        int x, y;
        k.nav(x, y, true);
        if (x != p.navX || y != p.navY) {
            p.navX = x; p.navY = y;
            p.navTime = .3f;
            joinMove(p, x, y);
        } else if (x && (p.navTime -= realDt) <= 0) { p.navTime = .16f; joinMove(p, x, 0); }
    }
}

void Game::joinDraw() {
    using namespace gfx;
    const uint32_t W = rgba(C_WHITE), INK = rgba(C_INK), Y = rgba(C_YELLOW), DIM = rgba(DIM_), ROW = rgba(ROW_);
    const float in = enter * 40;
    char t[32];
    text(44 - in, 30, 72, W, "WHO'S PLAYING?");
    rect(44 - in, 116, 90, 7, Y, -2);
    for (int i = 0; i < MAX_PLAYERS; i++) {
        const Player& p = players[i];
        const float x = 46 + i * 300.f - in * (1 + i * .3f), y = 146, w = 288, h = 440, mid = x + w / 2;
        const uint32_t own = PLAYER_COLOR[i];
        snprintf(t, sizeof t, "P%d", i + 1);
        if (!p.in) {
            rect(x, y, w, h, rgba(0x1f1a4e));
            rect(x, y, w, 5, rgba(own, 90));
            text(mid, y + 18, 78, rgba(own, 70), t, 1);
            // A gamepad, breathing
            const uint32_t c = rgba(0x6d63b8, int(150 + 100 * sinf(time * 3 + i)));
            const float cx = mid, cy = y + 210;
            arc(cx - 48, cy + 10, 0, 34, 0, 6.2832f, c);
            arc(cx + 48, cy + 10, 0, 34, 0, 6.2832f, c);
            rect(cx - 48, cy - 24, 96, 46, c);
            rect(cx - 58, cy - 10, 26, 8, rgba(0x1f1a4e)); rect(cx - 49, cy - 19, 8, 26, rgba(0x1f1a4e));
            arc(cx + 52, cy - 2, 0, 6, 0, 6.2832f, rgba(0x1f1a4e)); arc(cx + 38, cy - 12, 0, 6, 0, 6.2832f, rgba(0x1f1a4e));
            prompt(mid, y + 306, 40, W, input.make, {{0, "PRESS"}, {key::BTN_A, ""}, {key::DPAD_CENTER, ""}});
            prompt(mid, y + 356, 24, DIM, input.make, {{0, "RT / R2 or"}, {key::ENTER, ""}, {0, "to join"}});
            continue;
        }
        if (p.ready) rect(x - 5, y - 5, w + 10, h + 10, rgba(own));
        rect(x, y, w, h, ROW);
        rect(x, y, w, 96, rgba(own));
        text(mid, y + 2, 64, INK, t, 1);
        char deviceLabel[36];
        snprintf(deviceLabel, sizeof deviceLabel, "INPUT %d", int(input.dev[i]));
        text(mid, y + 68, 21, INK, deviceLabel, 1);
        rect(x + 6, y + 108, w - 12, 156, rgba(mix(COLOURS[p.colour].paint, 0x14122b, .72f)));
        text(mid, y + 270, 40, W, VEHICLE[p.body], 1);
        if (!p.ready) { text(x + 24, y + 270, 40, rgba(own), "<"); text(x + w - 24, y + 270, 40, rgba(own), ">", 2); }
        rect(x + 40, y + 324, w - 80, 40, rgba(COLOURS[p.colour].paint), 0);
        text(mid, y + 327, 30, W, COLOURS[p.colour].name, 1);
        rect(x, y + h - 62, w, 62, p.ready ? rgba(own) : rgba(0x1f1a4e));
        const Pad& k = input.player[i];
        if (p.ready) text(mid, y + h - 55, 42, INK, "READY!", 1);
        else prompt(mid, y + h - 50, 38, W, k.make, {{yesKey(k), ""}, {0, "when ready"}});
    }
    if (joined() == 1) {
        text(640, 620, 25, DIM, "Only P1 responds? Squeeze RT / R2 on the other pad to join. Squeeze again to ready.", 1);
    } else if (allReady()) {
        const float k = 6 * sinf(time * 5);
        rect(340 - k, 612, 600 + 2 * k, 62, Y, -16);
        prompt(640, 622, 42, INK, input.make, {{0, "PRESS"}, {yesKey(input), ""}, {0, "TO GO ON"}});
    } else if (joined()) prompt(640, 624, 28, DIM, input.make, {{0, "Left / right  changes vehicle     Up / down  changes colour    "}, {noKey(input), ""}, {0, "leaves"}});
    else text(640, 624, 26, DIM, TV_PC("Up to four can play. Each needs a controller, a keyboard or a remote.", "Up to four can play. One can use the keyboard, the others need a controller."), 1);
    const int pads = input.gamepads();
    int copies = 1;
    for (const Device& d : input.devices) if (d.id != Input::NOBODY && d.copies > copies) copies = d.copies;
    char m[160];
    if (copies > 1) snprintf(m, sizeof m, MERGED, copies);
    else if (pads) snprintf(m, sizeof m, pads == 1 ? "1 gamepad connected" : "%d gamepads connected", pads);
    else return;
    text(640, 682, 22, copies > 1 ? Y : DIM, m, 1);
}

// The code of a race in another home. Letters go up and down like on the wheels of a lock, or a keyboard types them
bool Game::codeKey(const InputEvent& e) {
    using namespace key;
    if (e.code == BACK || e.code == ESCAPE || e.code == BTN_B || net.s.role == lan::OFF) return false;
    if (!typed[0]) memset(typed, lan::LETTERS[0], lan::CODE);
    if (net.s.far.state == lan::Far::JOINING || net.s.far.state == lan::Far::LINKED) return true;  // it is on its way
    if (!e.gamepad && e.code >= A && e.code < A + 26) {
        const char c = char('A' + e.code - A);
        if (strchr(lan::LETTERS, c)) { typed[sel] = c; sel = std::min(sel + 1, lan::CODE - 1); bump = 1; audio::play(SFX_MOVE); } else audio::play(SFX_WARN);
        return true;
    }
    if (e.code == DPAD_CENTER || e.code == ENTER || e.code == NUM_ENTER || e.code == BTN_A || e.code == BTN_START) {
        audio::play(SFX_SELECT);
        if (sel < lan::CODE - 1 && e.code != BTN_START && e.code != ENTER) { sel++; return true; }
        net.s.joinFar(typed);
        return true;
    }
    if (e.code < DPAD_UP || e.code > DPAD_RIGHT) return true;
    navX = (e.code == DPAD_RIGHT) - (e.code == DPAD_LEFT);
    navY = (e.code == DPAD_DOWN) - (e.code == DPAD_UP);
    navTime = .26f;
    menuMove(navX, navY, false);
    return true;
}
void Game::codeDraw() {
    using namespace gfx;
    const uint32_t W = rgba(C_WHITE), INK = rgba(C_INK), Y = rgba(C_YELLOW), DIM = rgba(DIM_);
    const lan::Far& f = net.s.far;
    const bool busy = f.state == lan::Far::JOINING || f.state == lan::Far::LINKED;
    constexpr int N = int(sizeof lan::LETTERS) - 1;
    char t[96];
    text(200 - enter * 40, 40, 72, W, "JOIN WITH A CODE");
    rect(200 - enter * 40, 126, 90, 7, Y, -2);
    for (int i = 0; i < lan::CODE; i++) {
        const float x = 640 + (i - (lan::CODE - 1) * .5f) * 150;
        const bool s = i == sel && !busy;
        const char c = typed[0] ? typed[i] : lan::LETTERS[0];
        const int at = int(strchr(lan::LETTERS, c) - lan::LETTERS);
        const char now[2] = {c}, above[2] = {lan::LETTERS[(at + N - 1) % N]}, below[2] = {lan::LETTERS[(at + 1) % N]};
        rect(x - 62, 270, 124, 140, s ? Y : rgba(ROW_), 0);
        text(x, 282, 110, s ? INK : W, now, 1);
        if (s) { text(x, 212, 44, DIM, above, 1); text(x, 420, 44, DIM, below, 1); }
    }
    static const char* const WHY[] = {"", "The internet can't be reached right now.", "There is no race with this code.", "The host has another version of Driftline. Update both.",
                                      "No way to that home was found. Try again, or let the other side host.", "That lobby is full, or there were too many tries. Wait a minute."};
    if (busy) { snprintf(t, sizeof t, "Connecting%.*s", int(time * 3) % 4, "..."); text(640, 510, 40, W, t, 1); }
    else if (f.state == lan::Far::FAILED) text(640, 510, 32, Y, WHY[f.trouble], 1);
    text(640, 614, 26, W, "The host sees the code at the top of their lobby, and in the menu during a race.", 1);
    text(640, 648, 26, DIM, TV_PC("Up and down change the letter     OK goes on     A keyboard types it", "Type the letters, then Enter     On a controller, up and down change the letter"), 1);
}

// Everyone who is in, on every device
void Game::lobbyDraw() {
    using namespace gfx;
    const uint32_t W = rgba(C_WHITE), INK = rgba(C_INK), Y = rgba(C_YELLOW), DIM = rgba(DIM_);
    const lan::Session& s = net.s;
    const lan::Room& r = s.room;
    char t[96];
    const float in = enter * 40;
    text(44 - in, 26, 64, W, s.role == lan::HOST ? "YOUR LOBBY" : "LOBBY");
    rect(44 - in, 100, 90, 7, Y, -2);
    if (!s.active()) {
        snprintf(t, sizeof t, "Connecting%.*s", int(time * 3) % 4, "...");
        text(640, 320, 44, W, t, 1);
        return;
    }
    if (s.role == lan::HOST && s.far.state != lan::Far::OFF) {
        const bool open = s.far.state == lan::Far::OPEN;
        if (open) {
            char spaced[2 * lan::CODE] = "";
            for (int i = 0; i < lan::CODE; i++) { spaced[2 * i] = s.far.code[i]; if (i) spaced[2 * i - 1] = ' '; }
            text(536, 44, 34, DIM, "CODE");
            text(610, 24, 68, Y, spaced);
        } else if (s.far.state == lan::Far::FAILED) text(640, 48, 30, Y, "No code right now. The internet can't be reached.", 1);
        else { snprintf(t, sizeof t, "Getting a code%.*s", int(time * 3) % 4, "..."); text(536, 44, 34, DIM, t); }
    }
    if (s.role == lan::HOST) snprintf(t, sizeof t, "Others find it as \"%s\"", r.name[0]); else snprintf(t, sizeof t, "Hosted by \"%s\"", r.name[0]);
    text(1196, 62, 26, DIM, t, 2);
    for (int i = 0; i < lan::SEATS; i++) {
        const float x = 44 + i % 5 * 232.f, y = 126 + i / 5 * 236.f, mid = x + 112;
        if (i >= r.seats) { rect(x, y, 224, 220, rgba(0x1f1a4e), 0); continue; }
        const lan::Seat& a = r.seat[i];
        const bool ours = a.machine == s.mine;
        const uint32_t own = PLAYER_COLOR[i];
        const int body = a.is.body % NUM_BODIES, colour = a.is.extra % NUM_COLOURS;
        if (ours) rect(x - 4, y - 4, 232, 228, rgba(own), 0);
        rect(x, y, 224, 220, rgba(ROW_), 0);
        rect(x, y, 224, 34, rgba(own, ours ? 255 : 170), 0);
        snprintf(t, sizeof t, "PLAYER %d", i + 1);
        text(mid, y + 2, 28, INK, t, 1);
        rect(x + 5, y + 39, 214, 100, rgba(mix(COLOURS[colour].paint, 0x14122b, .72f)), 0);
        text(mid, y + 141, 26, W, VEHICLE[body], 1);
        if (ours && !a.is.ready) { text(x + 12, y + 141, 26, rgba(own), "<"); text(x + 212, y + 141, 26, rgba(own), ">", 2); }
        float h = 18;
        if (const float w = textWidth(h, r.name[a.machine]); w > 208) h *= 208 / w;
        text(mid, y + 168, h, DIM, r.name[a.machine], 1);
        rect(x, y + 190, 224, 30, a.is.ready ? rgba(own) : rgba(0x1f1a4e), 0);
        text(mid, y + 190, 25, a.is.ready ? INK : DIM, a.is.ready ? "READY" : ours ? "" : "choosing", 1);
        if (ours && !a.is.ready) { const Pad& k = input.player[a.local]; prompt(mid, y + 192, 24, W, k.make, {{yesKey(k), ""}, {0, "when ready"}}); }
    }
    if (s.role == lan::HOST && allReady(1)) {
        const float k = 6 * sinf(time * 5);
        rect(340 - k, 606, 600 + 2 * k, 56, Y, -16);
        prompt(640, 614, 38, INK, input.make, {{0, "PRESS"}, {yesKey(input), ""}, {0, "TO GO ON"}});
        text(640, 672, 22, DIM, "You don't have to wait for the others. Whoever comes later takes over from a bot.", 1);
        return;
    }
    if (r.match) text(640, 612, 32, Y, "A race is on. You are in the next one.", 1);
    else if (s.role == lan::GUEST && allReady(1)) text(640, 612, 32, Y, "Waiting for the host to start", 1);
    prompt(620, 660, 24, DIM, input.make, {{0, "Left / right  changes vehicle     Up / down  changes colour    "}, {noKey(input), ""}, {0, "leaves     Another controller joins with"}, {key::BTN_A, ""}});
}

// What is connected, and who plays with it. In split screen each device moves itself to another player
void Game::padsTick() {
    for (Device& d : input.devices) {
        if (d.id == Input::NOBODY) continue;
        int x, y;
        d.pad.nav(x, y, true);
        if (x != d.navX && x && input.playing) {
            const int p = input.owner(d.id), n = input.playing;
            input.swap(d.id, p < 0 ? (x > 0 ? 0 : n - 1) : (p + x + n) % n);
            audio::play(SFX_MOVE);
        }
        d.navX = x;
    }
}
void Game::padsDraw() {
    using namespace gfx;
    const uint32_t W = rgba(C_WHITE), INK = rgba(C_INK), Y = rgba(C_YELLOW), DIM = rgba(DIM_), ROW = rgba(ROW_);
    const float in = enter * 40;
    char t[160];
    text(200 - in, 40, 72, W, "CONTROLLERS");
    rect(200 - in, 126, 90, 7, Y, -2);
    int n = 0, copies = 1;
    for (const Device& d : input.devices) {
        if (d.id == Input::NOBODY || (!d.name[0] && !d.heard)) continue;
        if (d.copies > copies) copies = d.copies;
        if (n == 8) continue;
        const float y = 158 + n++ * 54.f;
        const int p = input.playing ? input.owner(d.id) : -1;
        const bool lit = !d.pad.idle();
        rect(190 - in, y, 900, 48, lit ? Y : ROW, -12);
        rect(190 - in, y, 5, 48, p >= 0 ? rgba(PLAYER_COLOR[p]) : rgba(NEON[0]), -12);
        const char* kind = d.gamepad ? "Gamepad" : d.pad.onRemote ? "TV remote" : "Keyboard";
        text(212 - in, y + 5, 32, lit ? INK : W, d.name[0] ? d.name : kind);
        text(790 - in, y + 11, 24, lit ? INK : DIM, d.heard ? kind : "Press a button", 1);
        if (!input.playing) continue;
        if (p >= 0) snprintf(t, sizeof t, "<  P%d  >", p + 1); else snprintf(t, sizeof t, "<  -  >");
        text(1000 - in, y + 5, 32, lit ? INK : p >= 0 ? rgba(PLAYER_COLOR[p]) : DIM, t, 1);
    }
    if (!n) text(200, 170, 30, DIM, "Press a button on each one");
    if (copies > 1) { snprintf(t, sizeof t, MERGED, copies); text(200, 598, 22, Y, t); }
    text(200, 628, 24, DIM, input.playing ? "Left / right on a controller gives it to another player. Two swap places."
                          : "Alone, use any of these at any time. To race each other, pick Split Screen in the main menu.");
    prompt(200 + 60, 664, 30, W, input.make, {{noKey(input), ""}, {0, "Back"}});
}

void Game::menuTick() {
    using namespace key;
    int x = 0, y = 0;
    if (screen == SC_JOIN) { joinTick(); return; }
    if (screen == SC_LOBBY) { joinTick(); if (screen == SC_LOBBY) netPicks(); return; }
    if (screen == SC_LAN) {  // the others that are open
        lans = std::min(own() + net.s.numFound, 9);
        for (int i = own(); i < lans; i++) LAN_[i] = DO(net.s.found[i - own()].name, AC_FOUND + i - own());
        sel = std::min(sel, lans - 1);
    }
    if (screen == SC_PADS) { padsTick(); return; }
    if (screen == SC_CODE && (input.keyDown(W) || input.keyDown(A) || input.keyDown(S) || input.keyDown(D))) return;  // W, A, S and D are letters here
    if (screen != SC_NONE) {
        input.nav(x, y);
    }
    if (waitBind > 0) {
        waitBind -= realDt;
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
    deaf = fmaxf(0, deaf - realDt);
    held &= deaf > 0 || x || y;
    if (held) { navX = x; navY = y; return; }
    if (x != navX || y != navY) {
        navX = x; navY = y;
        navTime = .26f;
        if (x || y) menuMove(x, y, false);
    } else if ((x || y) && (navTime -= realDt) <= 0) {
        navTime = x ? .03f : .07f;
        bool slider = false;
        if (screen != SC_BINDS) { const Page p = PAGE; slider = p.n && p.items[sel].kind == SLIDER; }
        if (y || slider) menuMove(x, y, true);
    }
}

void Game::menuDraw() {
    using namespace gfx;
    const uint32_t W = rgba(C_WHITE), INK = rgba(C_INK), Y = rgba(C_YELLOW), DIM = rgba(DIM_), ROW = rgba(ROW_);
    char t[64];
    // Motion is only for show: input always acts at once, whatever is still sliding
    static float bar = 0;
    const float from = enter;
    enter *= expf(-frameDt * 22);
    bump *= expf(-frameDt * 14);
    if (fabsf(enter) < .01f) enter = 0;
    const float in = enter * 40;
    auto glide = [&](float y) { return bar = fabsf(from) == 1 ? y : y + (bar - y) * expf(-frameDt * 40); };

    if (screen == SC_MAIN) {  // the track goes by behind the menu
        if (busy || !gfx::hasTrack()) rect(0, 0, 1280, 720, rgba(0x0a0a1e));
        const V3 q[4] = {{0, 0, 0}, {620, 0, 0}, {0, 720, 0}, {420, 720, 0}};
        quad(q, rgba(C_INK, 215));
        for (int i = 0; i < 2; i++) gfx::line(623 + i * 12.f, 0, 423 + i * 12.f, 720, i ? 3 : 6, rgba(NEON[i]));
    } else if (menuCovers()) {
        rect(1206, 0, 20, 720, rgba(0x1f4fc4), 190);
        rect(1228, 0, 5, 720, rgba(NEON[0]), 190);
        rect(1242, 0, 20, 720, rgba(0x9a4a18), 190);
        rect(1264, 0, 5, 720, rgba(NEON[1]), 190);
    } else rect(0, 0, 1280, 720, rgba(C_INK, screen == SC_RESULT ? 90 : 150));
    if (screen == SC_JOIN) { joinDraw(); return; }
    if (screen == SC_LOBBY) { lobbyDraw(); return; }
    if (screen == SC_CODE) { codeDraw(); return; }
    if (screen == SC_PADS) { padsDraw(); return; }

    if (screen == SC_MAIN || screen == SC_PAUSE) {
        const Page p = PAGE;
        rect(34, 28, screen == SC_MAIN ? 650 : 746, 658, rgba(C_INK, 235), -14);
        if (screen == SC_MAIN) {
            text(62 + text(62, 54, 82, W, "DRIFT"), 54, 82, Y, "LINE");
            text(62, 650, 20, DIM, "VERSION " TEXT(VERSION_NAME));
        } else text(62, 54, 66, W, p.title);
        rect(62, 150, 100, 5, rgba(NEON[0]), -2);
        lineup_menu::cards(p,sel,62,182,screen == SC_MAIN ? 594 : 690,80,INK,W,rgba(NEON[0]),DIM);
        if (screen == SC_PAUSE && part == HOSTS && net.s.far.state == lan::Far::OPEN) {
            snprintf(t, sizeof t, "CODE  %s", net.s.far.code);
            text(72, 640, 34, Y, t);
        }
        if (screen == SC_PAUSE)
            for (int i = 0, row = 0; i < input.playing; i++) if (input.gone[i]) {
                const float y = 150 + row++ * 74.f;
                rect(560, y, 660, 62, rgba(PLAYER_COLOR[i]), -14);
                snprintf(t, sizeof t, "P%d has no controller. Press a button on any free one.", i + 1);
                text(885, y + 16, 27, INK, t, 1);
            }
        return;
    }
    if (screen == SC_RESULT) { resultDraw(); return; }

    if (screen == SC_BINDS) {
        text(130, 44, 60, W, "CHANGE BUTTONS");
        static const char* const cols[BIND_SLOTS] = {"GAMEPAD", "GAMEPAD 2", "GAMEPAD 3", "KEYBOARD", TV_PC("TV REMOTE", "ARROW KEYS")};
        for (int k = 0; k < BIND_SLOTS; k++) text(520 + k * 144.f, 122, 22, DIM, cols[k], 1);
        for (int r = 0; r < BIND_ROWS; r++) {
            int a = r + scroll;
            float y = 154 + r * 52.f;
            bool s = a == sel;
            rect(120, y, 324, 46, s ? rgba(0x3a2f7d) : ROW, -10);
            text(134, y + 6, 30, s ? Y : W, ACTION_NAMES[a]);
            for (int k = 0; k < BIND_SLOTS; k++) {
                bool c = s && k == bindSlot;
                rect(454 + k * 144.f, y, 137, 46, c ? Y : s ? rgba(0x3a2f7d) : ROW, -10);
                bindName(cfg.bind[a][k], t, sizeof t);
                text(520 + k * 144.f, y + 11, 22, c ? INK : W, c && waitBind > 0 ? "..." : t, 1);
            }
        }
        float h = 468.f * BIND_ROWS / int(A_COUNT);
        rect(1176, 154, 6, 468, ROW);
        rect(1176, 154 + 468.f * scroll / int(A_COUNT), 6, h, Y);
        if (waitBind > 0) {
            rect(330, 290, 620, 120, Y, -20);
            text(640, 300, 46, INK, "PRESS A BUTTON OR MOVE A STICK", 1);
            snprintf(t, sizeof t, "%s clears it.  Keeps the old one in %d", !PC && (input.onRemote || input.onPad) ? "Back on a remote" : "Esc", int(waitBind) + 1);
            text(640, 356, 28, INK, t, 1);
        } else prompt(640, 644, 28, DIM, input.make, {{yesKey(input), ""}, {0, "changes it    Left / right picks the column   "}, {noKey(input), ""}, {0, "when done"}});
        return;
    }

    if (screen == SC_SETUP) { setupDraw(); return; }
    if (screen == SC_PODIUM) { podiumDraw(); return; }
    const Page p = PAGE;
    text(200 - in, 40, 72, W, p.title);
    rect(200 - in, 126, 90, 7, Y, -2);
    if(actionGrid(screen)){lineup_menu::cards(p,sel,190,166,900,92,INK,W,rgba(NEON[0]),DIM);return;}

    if (screen == SC_HELP) {
        // The buttons as they are set, drawn the way they look on each kind of controller
        static const struct { const char* what; Action a, with; const char* remote; } rows[] = {{"Accelerate", A_GAS, A_COUNT, "By itself"}, {"Brake, reverse", A_BRAKE, A_COUNT, nullptr},
            {"Steer", A_STEER_L, A_STEER_R, nullptr}, {"Drift, hop, trick", A_DRIFT, A_COUNT, "Hold Left / Right"}, {"Boost, hover in the air", A_BOOST, A_COUNT, nullptr},
            {"Use item", A_ITEM, A_COUNT, nullptr}, {"Throw it behind you", A_UP, A_ITEM, nullptr}, {"Look behind", A_REAR, A_COUNT, nullptr}};
        static const char* const heads[] = {"GAMEPAD", "KEYBOARD", TV_PC("TV REMOTE", "ARROW KEYS")};
        static constexpr int FROM[] = {0, 3, 4, 5};
        for (int k = 0; k < 3; k++) text(620 + k * 200.f, 138, 22, DIM, heads[k], 1);
        for (int i = 0; i < 9; i++) {
            const float y = 164 + i * 32.f;
            text(200, y, 27, Y, i < 8 ? rows[i].what : "Pause");
            for (int k = 0; k < 3; k++) {
                uint16_t c[6];
                int n = 0;
                if (i == 8) c[n++] = k == 0 ? key::BTN_START : k == 1 || PC ? key::ESCAPE : key::BACK;
                else for (Action a : {rows[i].a, rows[i].with}) if (a < A_COUNT) for (int b = FROM[k]; b < FROM[k + 1]; b++) if (cfg.bind[a][b] && n < 6) c[n++] = cfg.bind[a][b];
                if (!PC && k == 2 && i < 8 && rows[i].remote) text(620 + k * 200.f, y, 25, W, rows[i].remote, 1);
                else if (n) keyCaps(620 + k * 200.f - keyCaps(0, 0, 28, c, n, input.make, 0) / 2, y, 28, c, n, input.make);
            }
        }
        text(200, 456, 21, DIM, "One button can drift and brake: it drifts while you accelerate, and brakes or reverses when you don't.");
        static const char* const tips[] = {"In a drift, steer into the bend to tighten it, or away to run wide. The longer it lasts, the better: three lamps on the tail show it.",
            "Accelerate from the second light for a rocket start. Tricks give back boost. The stick picks one, another press chains the next.",
            "At top speed your car leaves a light wall. Glance off one for boost. Hit it head on and you spin. Boost in the air to hover.",
            "Boost across data sludge. Lit gates lead to other routes, green ones to a backdoor. Some open or close with every lap.",
            "Teal pads near the edges throw you into a trick. You can hold two items. Stick up throws Malware ahead."};
        for (int i = 0; i < 5; i++) text(200, 482 + i * 24.f, 21, W, tips[i]);
        rect(200, 614, 200, 56, Y, -14);
        text(292, 619, 42, INK, "BACK", 1);
        return;
    }
    for (int i = 0; i < p.n; i++) {
        rect(190 - in * (1 + i * .3f), 166 + i * 56.f, 900, 50, ROW, -12);
        rect(190 - in * (1 + i * .3f), 166 + i * 56.f, 5, 50, rgba(NEON[0]), -12);
    }
    rect(190 - in * (1 + sel * .3f), glide(166 + sel * 56.f), 900, 50, Y, -12);
    for (int i = 0; i < p.n; i++) {
        const Item& it = p.items[i];
        const float y = 166 + i * 56.f, x = -in * (1 + i * .3f);
        const bool s = i == sel;
        const uint32_t fg = s ? INK : W;
        const float big = s ? 34 + 7 * bump : 34;
        text(212 + x, y + 6, 34, fg, it.label);
        if (it.kind == SLIDER) {
            float v = cfg.v[it.id], f = (v - it.lo) / (it.hi - it.lo);
            rect(600 + x, y + 20, 340, 10, s ? rgba(0xb8950a) : rgba(0x453b8c), 0);
            rect(600 + x, y + 20, 340 * f, 10, s ? INK : rgba(NEON[0]), 0);
            rect(600 + x + 340 * f - 7, y + 10, 14, 30, fg, -3);
            snprintf(t, sizeof t, it.fmt, double(v == 0 ? 0.f : v));
            text(1062 + x, y + 23 - big / 2, big, fg, t, 2);
        } else if (it.kind == CHOICE) {
            text(860 + x, y + 23 - big / 2, big, fg, it.names[cfg.i(Setting(it.id))], 1);
            text(664 + x, y + 6, 34, s ? INK : rgba(0x6d63b8), "<");
            text(1046 + x, y + 6, 34, s ? INK : rgba(0x6d63b8), ">");
        } else if (screen == SC_LAN && i >= own()) {
            const lan::Found& f = net.s.found[i - own()];
            if (f.version != Online::VERSION) snprintf(t, sizeof t, "Other version"); else snprintf(t, sizeof t, "%d %s", f.people, f.playing ? "racing" : "in the lobby");
            text(1062 + x, y + 6, 34, s ? INK : DIM, t, 2);
        } else text(1046 + x, y + 6, 34, s ? INK : rgba(0x6d63b8), ">");
    }
    if (screen == SC_LAN) {
        if (p.n == own()) { snprintf(t, sizeof t, "Looking for others%.*s", int(time * 2) % 4, "..."); text(212, 172 + own() * 56.f, 34, DIM, t); }
        if (net.word[0]) text(200, 182 + std::max(p.n, own() + 1) * 56.f, 28, Y, net.word);
        text(200, 614, 26, W, "Android TVs and Windows PCs can race together. One hosts, the others join.");
        text(200, 648, 24, DIM, lan::service[0] ? "On the same Wi-Fi, others see your race here. Friends elsewhere join with a code." : "Everyone needs to be on the same Wi-Fi or cable network, with this page open. No internet or account needed.");
    }
    if (const char* tip = p.items[sel].kind == CHOICE && p.items[sel].id == S_HDR && (hdrSlow || !hdrScreen) ? hdrSlow ? "Races ran slowly with it here, so it was switched off." : "This device does not offer the kind of HDR that games can use." : p.items[sel].tip)
        text(200, 178 + p.n * 56.f, 26, DIM, tip);
}

// Everything about a race on one page: the rows on the left, and what they mean on the right
void Game::setupDraw() {
    using namespace gfx;
    const uint32_t W = rgba(C_WHITE), INK = rgba(C_INK), Y = rgba(C_YELLOW), DIM = rgba(DIM_), ROW = rgba(ROW_);
    const Page p = PAGE;
    char t[64];
    const float in = enter * 40;
    text(60 - in, 34, 68, W, p.title);
    rect(60 - in, 114, 90, 7, Y, -2);
    for (int i = 0; i < p.n; i++) {
        const Item& it = p.items[i];
        const bool s = i == sel;
        const float x = 50 - in * (1 + i * .3f), y = 146 + i * 60.f;
        rect(x, y, 600, 54, s ? Y : ROW, -12);
        rect(x, y, 5, 54, rgba(NEON[0]), -12);
        const uint32_t fg = s ? INK : W;
        const float big = s ? 34 + 6 * bump : 34;
        text(x + 22, y + 8, 34, fg, it.label);
        if (it.kind == CHOICE) {
            text(x + 412, y + 25 - big / 2, big, fg, it.names[cfg.i(Setting(it.id))], 1);
            text(x + 236, y + 8, 34, s ? INK : rgba(0x6d63b8), "<");
            text(x + 566, y + 8, 34, s ? INK : rgba(0x6d63b8), ">");
        } else text(x + 566, y + 8, 34, s ? INK : rgba(0x6d63b8), ">");
    }
    const bool isCup = setupSplit ? cfg.i(S_SPLIT_RACE) == 0 : setup == M_CUP, mir = cfg.on(S_MIRROR);
    const int cls = cfg.i(S_CLASS);
    // The track, or the four of a cup
    rect(690, 40, 540, 330, rgba(0x15144a));
    if (outline[0].w > 0) {
        if (isCup) {
            const int c = cfg.i(S_CUP);
            text(712, 48, 32, Y, CUPS[c]);
            if (records.cup[c][cls][mir]) { snprintf(t, sizeof t, "Best: %d%s", records.cup[c][cls][mir], PLACE_END[records.cup[c][cls][mir] - 1]); text(1212, 52, 26, W, t, 2); }
            for (int i = 0; i < 4; i++) {
                const float x = 758 + i * 134.f;
                map(x, 180, 104, nullptr, c * 4 + i, mir, 3);
                snprintf(t, sizeof t, "%d", i + 1);
                text(x, 268, 22, DIM, t, 1);
            }
            for (int i = 0; i < 4; i++) { snprintf(t, sizeof t, "%d  %s", i + 1, TRACKS[c * 4 + i].name); text(712 + (i & 1) * 262.f, 300 + i / 2 * 30.f, 24, W, t); }
        } else {
            const int id = cfg.i(S_TRACK);
            text(712, 48, 32, Y, TRACKS[id].name);
            text(712, 86, 22, DIM, TRACKS[id].about);
            map(850, 232, 200, nullptr, id, mir, 4);
            text(1000, 134, 24, DIM, "Difficulty");
            for (int i = 0; i < 5; i++) rect(1002 + i * 30.f, 166, 24, 12, i < TRACKS[id].stars ? Y : rgba(0x3a3580), -4);
            text(1000, 196, 24, DIM, "Cup"); text(1000, 222, 28, W, CUP[id / 4]);
            if (setup == M_TRIAL && !setupSplit) {
                text(1000, 262, 24, DIM, "Your best race and lap");
                timeText(records.race[id][cls][mir], t, sizeof t); text(1000, 288, 32, W, t);
                timeText(records.lap[id][cls][mir], t, sizeof t); text(1000, 322, 26, W, t);
            }
        }
    }
    if (setupSplit) return;
    // The car: its picture comes from previews()
    const int b = cfg.i(S_BODY);
    rect(690, 390, 540, 290, rgba(mix(COLOURS[cfg.i(S_COLOUR)].paint, 0x14122b, .78f)));
    text(712, 398, 32, Y, VEHICLE[b]);
    text(1212, 402, 24, DIM, b < FIRST_CYCLE ? "Car" : b < FIRST_ODD ? "Light cycle" : "One of a kind", 2);
    static const char* const NAMES[4] = {"Top speed", "Acceleration", "Grip", "Drift boost"};
    const Stats& st = STATS[b];
    const float val[4] = {(st.top - .985f) / .035f, (st.accel - .75f) / .45f, (st.grip - .82f) / .32f, (st.drift - .85f) / .33f};
    for (int i = 0; i < 4; i++) {
        const float y = 470 + i * 50.f;
        text(1010, y - 20, 22, DIM, NAMES[i]);
        rect(1010, y + 8, 196, 9, rgba(0x3a3580), 0);
        rect(1010, y + 8, 196 * clampf(val[i], .08f, 1), 9, rgba(NEON[0]), 0);
    }
}

void Game::resultDraw() {
    using namespace gfx;
    const uint32_t W = rgba(C_WHITE), INK = rgba(C_INK), Y = rgba(C_YELLOW), DIM = rgba(DIM_);
    char t[64];
    const Page p = PAGE;
    const float in = enter * 60;
    if (mode == M_TRIAL) {
        const Racer& r = race.racer[0];
        rect(340 - in, 130, 600, 330, rgba(C_INK, 225));
        rect(340 - in, 130, 600, 4, rgba(NEON[0])); rect(340 - in, 456, 600, 4, rgba(NEON[1]));
        text(640 - in, 142, 40, DIM, TRACKS[trackId].name, 1);
        timeText(r.time, t, sizeof t);
        text(640 - in, 190, 96, W, t, 1);
        if (newRace) text(640 - in, 294, 36, Y, "NEW RECORD!", 1);
        else { char b[24]; timeText(records.race[trackId][race.speedClass][mirror], b, sizeof b); snprintf(t, sizeof t, "Record  %s", b); text(640 - in, 296, 32, DIM, t, 1); }
        char b[24];
        timeText(r.best, b, sizeof b);
        snprintf(t, sizeof t, "Best lap  %s%s", b, newLap ? "  NEW!" : "");
        text(640 - in, 360, 34, newLap ? Y : W, t, 1);
    } else {
        const bool cup = mode == M_CUP;
        text(72 - in, 26, 54, W, cup ? CUPS[this->cup] : TRACKS[trackId].name);
        if (cup) { snprintf(t, sizeof t, "RACE %d OF 4", leg + 1); text(1210 - in, 42, 30, Y, t, 2); }
        for (int n = 0; n < race.cars; n++) {  // in two columns
            const int i = race.order[n], d = number(i);
            const bool own = driver(i) >= 0;
            const float x = (n < 8 ? 62 : 654) - in * (1 + n * .2f), y = 100 + n % 8 * 60.f;
            rect(x, y, 566, 52, d >= 0 ? rgba(numPlayers > 1 || net.on ? PLAYER_COLOR[d] : C_YELLOW, own ? 250 : 190) : rgba(C_INK, 215), -12);
            rect(x, y, 6, 52, rgba(COLOURS[colours[i]].neon), -12);
            const uint32_t fg = d >= 0 ? INK : W;
            snprintf(t, sizeof t, "%d", n + 1); text(x + 40, y + 6, 38, fg, t, 1);
            text(x + 80, y + 9, 32, fg, names[i]);
            if (!cup) text(x + 236, y + 14, 24, d >= 0 ? INK : DIM, VEHICLE[bodies[i]]);
            timeText(race.racer[i].time, t, sizeof t); text(x + (cup ? 392 : 536), y + 10, 30, fg, t, 2);
            if (cup) { snprintf(t, sizeof t, "+%d", gained[i]); text(x + 460, y + 13, 26, d >= 0 ? INK : DIM, t, 2); snprintf(t, sizeof t, "%d", points[i]); text(x + 536, y + 7, 36, fg, t, 2); }
        }
    }
    for (int i = 0; i < p.n; i++) {
        const float w = 250, x = 640 + (i - (p.n - 1) * .5f) * 270 - w / 2;
        if (!i && part == VISITS) text(640, 668, 24, W, mode == M_CUP ? "The host starts the next race" : "The host decides what comes next", 1);
        rect(x, 604, w, 58, i == sel ? Y : rgba(C_INK, 235), -14);
        text(x + w / 2 - 5, 611, 38, i == sel ? INK : W, p.items[i].label, 1);
    }
}

void Game::podiumDraw() {
    using namespace gfx;
    const uint32_t W = rgba(C_WHITE), INK = rgba(C_INK), Y = rgba(C_YELLOW), DIM = rgba(DIM_);
    char t[64];
    int by[MAX_CARS];
    for (int i = 0; i < MAX_CARS; i++) by[i] = i;
    std::sort(by, by + MAX_CARS, [&](int a, int b) { return points[a] != points[b] ? points[a] > points[b] : race.racer[a].place < race.racer[b].place; });
    text(640, 18, 64, W, CUPS[cup], 1);
    static const float X[3] = {640, 330, 950}, H[3] = {150, 104, 74};
    static const uint32_t C[3] = {0xffd21f, 0xb9d2ff, 0xff9a5c};
    for (int n = 0; n < 3; n++) {
        const int i = by[n];
        const float top = 470 - H[n];
        rect(X[n] - 140, top, 280, H[n], rgba(0x241f5e)); rect(X[n] - 140, top, 280, 6, rgba(C[n]));
        snprintf(t, sizeof t, "%d", n + 1);
        text(X[n], top + H[n] / 2 - 32, 66, rgba(C[n]), t, 1);
        text(X[n], 474, 32, number(i) >= 0 ? Y : W, names[i], 1);
        snprintf(t, sizeof t, "%d points", points[i]); text(X[n], 508, 24, DIM, t, 1);
    }
    for (int n = 3; n < MAX_CARS; n++) {
        const int i = by[n];
        const float x = (n < 10 ? 48 : 133) + (n - 3) % 7 * 170.f, y = n < 10 ? 538 : 574;
        rect(x, y, 162, 32, number(i) >= 0 ? Y : rgba(ROW_), -7);
        snprintf(t, sizeof t, "%d  %s", n + 1, names[i]); text(x + 12, y + 4, 21, number(i) >= 0 ? INK : W, t);
        snprintf(t, sizeof t, "%d", points[i]); text(x + 150, y + 4, 21, number(i) >= 0 ? INK : DIM, t, 2);
    }
    const Page p = PAGE;
    for (int i = 0; i < p.n; i++) {
        const float w = 250, x = 640 + (i - .5f) * 270 - w / 2;
        rect(x, 622, w, 58, i == sel ? Y : rgba(ROW_), -14);
        text(x + w / 2 - 5, 629, 38, i == sel ? INK : W, p.items[i].label, 1);
    }
    for (int i = 0; i < 15; i++) {  // light falling like confetti
        const float s = fmodf(sinf(i * 91.7f) * 437.5f, 1), y = fmodf(time * (90 + 60 * fabsf(s)) + i * 137.f, 760) - 20, x = 640 + 640 * sinf(i * 2.39f) + 14 * sinf(time * 2 + i);
        rect(x, y, 6, 12, rgba(COLOURS[apart(i)].neon, 170), -4);
    }
}

// Cars drawn over a finished page
void Game::previews() {
    const float w = time * .8f;
    if (screen == SC_LOBBY) {
        if (net.s.active()) for (int i = 0; i < net.s.room.seats; i++) { const lan::Choice& c = net.s.room.seat[i].is; gfx::preview(c.body % NUM_BODIES, c.extra % NUM_COLOURS, 2.5f + time * .7f, 52 + i % 5 * 232.f, 166 + i / 5 * 236.f, 208, 98, c.ready); }
    } else if (screen == SC_JOIN)
        for (int i = 0; i < MAX_PLAYERS; i++) { if (players[i].in) gfx::preview(players[i].body, players[i].colour, 2.5f + time * .7f, 52 + i * 300.f, 256, 276, 150, players[i].ready); }
    else if (screen == SC_SETUP && !setupSplit) gfx::preview(cfg.i(S_BODY), cfg.i(S_COLOUR), 2.5f + w, 700, 440, 300, 230, true);
    else if (screen == SC_MAIN) gfx::preview(cfg.i(S_BODY), cfg.i(S_COLOUR), 2.6f + .35f * sinf(time * .4f), 602, 330, 552, 334, true, .5f + .5f * sinf(time * .5f));
    else if (screen == SC_PODIUM) {
        int by[MAX_CARS];
        for (int i = 0; i < MAX_CARS; i++) by[i] = i;
        std::sort(by, by + MAX_CARS, [&](int a, int b) { return points[a] != points[b] ? points[a] > points[b] : race.racer[a].place < race.racer[b].place; });
        static const float X[3] = {640, 330, 950}, H[3] = {150, 104, 74};
        for (int n = 0; n < 3; n++) gfx::preview(bodies[by[n]], colours[by[n]], 2.5f + w * (n ? .6f : 1), X[n] - 150, 470 - H[n] - 200, 300, 210, n == 0);
    }
}
