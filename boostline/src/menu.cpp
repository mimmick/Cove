#include "audio.h"
#include "game.h"
#include <cstdio>

namespace {
enum Kind : uint8_t { ACT, SLIDER, CHOICE };
enum Act { AC_NONE, AC_PLAY, AC_START, AC_FREE, AC_START_FREE, AC_SETTINGS, AC_HELP, AC_QUIT, AC_VIDEO, AC_CAMERA, AC_CONTROLS, AC_AUDIO,
           AC_BINDS, AC_RESUME, AC_LEAVE, AC_BACK, AC_REMATCH, AC_RESET_CAM, AC_RESET_CTL, AC_JOIN, AC_START_SPLIT,
           AC_CAM, AC_DRILLS, AC_SWAP, AC_DEVICES, AC_WINDOW, AC_STORE, AC_DRILL,  // AC_DRILL + 0 to 4
           AC_LAN = AC_DRILL + 5, AC_HOST, AC_START_LAN, AC_LOBBY, AC_HOST_CODE, AC_JOIN_CODE, AC_FOUND };  // AC_FOUND + which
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
#ifdef _WIN32
    , "1440p", "Full"
#endif
};
const char* const AA[] = {"Off", "2x", "4x"};
const char* const HDR[] = {"Off", "OLED", "Mini-LED"};
const char* const TEAMS[] = {"1 v 1", "2 v 2", "3 v 3", "4 v 4", "5 v 5"};
const char* const SKILL[] = {"Rookie", "Pro", "All-out", "Legend", "Mythic"};
const char* const FREE_BOOST[] = {"Normal", "Unlimited"};
const char* const BODY[] = {"Extra Life", "Final Boss", "Egg Hunter", "Level Six", "Gatecrasher", "Disc Jockey", "Glowdillo", "Third Key", "Insert Coin", "Glitchzilla",
                            "Solo Queue", "Side Quest", "Lag Spike", "Steam Punk'd", "Beta Build", "Rage Quit"};
static_assert(sizeof BODY / sizeof *BODY == NUM_BODIES);
const char* const ARENA[ARENAS] = {"Eclipse", "Last Level"};
#define PICK(label, set, names, ...) {label, CHOICE, set, 0, 0, 0, nullptr, names, int(sizeof names / sizeof *names) __VA_OPT__(,) __VA_ARGS__}
#define SLIDE(label, set, lo, hi, step, fmt, ...) {label, SLIDER, set, lo, hi, step, fmt, nullptr, 0 __VA_OPT__(,) __VA_ARGS__}
#define DO(label, act, ...) {label, ACT, act, 0, 0, 0, nullptr, nullptr, 0 __VA_OPT__(,) __VA_ARGS__}
#ifndef VERSION_NAME
#define VERSION_NAME dev
#endif
#define TEXT_(x) #x
#define TEXT(x) TEXT_(x)

Item MAIN_[] = {DO("PLAY", AC_PLAY), DO("SPLIT SCREEN", AC_JOIN), DO("SAME WI-FI", AC_LAN), DO("FREE PLAY", AC_FREE), DO("SETTINGS", AC_SETTINGS), DO("HOW TO PLAY", AC_HELP), DO("QUIT", AC_QUIT)};
const Item PLAY_[] = {DO("START MATCH", AC_START), PICK("Teams", S_TEAM_SIZE, TEAMS), PICK("Bots", S_BOT_SKILL, SKILL),
                      SLIDE("Match length", S_MATCH_MIN, 1, 10, 1, "%.0f min"), PICK("Arena", S_ARENA, ARENA), PICK("Car", S_BODY, BODY)};
const char* const SPLIT[] = {"Stacked", "Side by side"};
const Item SPLIT_[] = {DO("START MATCH", AC_START_SPLIT), PICK("Teams", S_TEAM_SIZE, TEAMS, "Bots take the empty places. Teams grow if more of you are on one side."),
                       PICK("Bots", S_BOT_SKILL, SKILL, "They also adapt a little to how well you play."), SLIDE("Match length", S_MATCH_MIN, 1, 10, 1, "%.0f min"),
                       PICK("Arena", S_ARENA, ARENA, "Same field, another world."),
                       PICK("Screen", S_SPLIT, SPLIT, "How two or three views share the screen. Four are always quarters.")};
const Item LAN_MATCH_[] = {DO("START MATCH", AC_START_LAN), PICK("Teams", S_TEAM_SIZE, TEAMS, "Bots take the empty places. Whoever comes later takes over from one of them."),
                           PICK("Bots", S_BOT_SKILL, SKILL, "They also adapt a little to how well you play."), SLIDE("Match length", S_MATCH_MIN, 1, 10, 1, "%.0f min"),
                           PICK("Arena", S_ARENA, ARENA, "Same field, another world."), PICK("Screen", S_SPLIT, SPLIT, "If more than one of you play on this screen.")};
const Item FREE_[] = {DO("START", AC_START_FREE), PICK("Boost", S_FREE_BOOST, FREE_BOOST), PICK("Arena", S_ARENA, ARENA), PICK("Car", S_BODY, BODY)};
const Item SETTINGS_[] = {DO("CONTROLS", AC_CONTROLS, "Buttons, sensitivity and deadzones"), DO("CAMERA", AC_CAMERA, "The same sliders as Rocket League"),
                          DO("VIDEO", AC_VIDEO, "V-sync, frame rate, resolution and nameplates"), DO("AUDIO", AC_AUDIO, "Volume")
#ifdef _WIN32
                          , DO("FULL SCREEN", AC_WINDOW, "From the whole screen to a window and back. F11 does the same.")
                          , DO("MICROSOFT STORE", AC_STORE, "Updates, and a place to rate the game")  // the last: see pageOf
#endif
                          };
const Item VIDEO_[] = {PICK("V-sync", S_VSYNC, VSYNC, "Off shows each frame as soon as it is ready. Physics stays at 120 ticks a second either way."),
                       PICK("FPS limit", S_FPS_LIMIT, LIMIT, "The physics speed never changes with the frame rate."),
                       PICK("Resolution", S_RESOLUTION, RES, "Lower is faster and uses less memory."),
                       PICK("Anti-aliasing", S_MSAA, AA, "Smooths edges. Off is faster and uses less memory."), PICK("Keep it smooth", S_SMOOTH, OFF_ON, "Lowers the resolution a little by itself if a match can't keep up."),
#ifndef _WIN32
                       PICK("HDR", S_HDR, HDR, "Real blacks and lights that glow. Pick the kind of screen you have."),
#endif
                       PICK("Show FPS", S_SHOW_FPS, OFF_ON),
                       PICK("Nameplates", S_NAMEPLATES, OFF_ON, "Names above the other cars."),
                       PICK("Goal replays", S_REPLAYS, OFF_ON, "From the cameras of those who made the goal. Jump skips one.")};
const Item CAMERA_[] = {SLIDE("Field of view", S_FOV, 60, 110, 1, "%.0f", "Widens a little as you speed up."), SLIDE("Distance", S_CAM_DIST, 100, 400, 10, "%.0f"),
                        SLIDE("Height", S_CAM_HEIGHT, 40, 200, 10, "%.0f"), SLIDE("Angle", S_CAM_ANGLE, -15, 0, 1, "%.0f"),
                        SLIDE("Stiffness", S_CAM_STIFF, 0, 1, .05f, "%.2f", "Lower lets the camera fall back at speed. 1 keeps it fixed to the car."),
                        SLIDE("Swivel speed", S_CAM_SWIVEL, 1, 10, .1f, "%.1f", "How fast the right stick turns the camera."),
                        SLIDE("Transition speed", S_CAM_TRANSITION, 1, 2, .1f, "%.1f", "How fast ball camera switches on and off."),
                        PICK("Camera shake", S_CAM_SHAKE, OFF_ON), DO("Reset camera", AC_RESET_CAM)};
const Item CONTROLS_[] = {DO("CHANGE BUTTONS", AC_BINDS), DO("CONNECTED CONTROLLERS", AC_DEVICES, TV_PC("Everything the TV reports.", "Everything the PC reports.") " Press a button to see which is which."), SLIDE("Steering sensitivity", S_STEER_SENS, .1f, 10, .05f, "%.2f", "Multiplies the stick on the ground."),
                          SLIDE("Aerial sensitivity", S_AIR_SENS, .1f, 10, .05f, "%.2f", "Multiplies the stick in the air."),
                          SLIDE("Controller deadzone", S_DEADZONE, 0, .9f, .01f, "%.2f", "How far the stick moves before anything happens."),
                          SLIDE("Free look deadzone", S_LOOK_DEADZONE, 0, .9f, .01f, "%.2f", "The same for the right stick."),
                          SLIDE("Dodge deadzone", S_DODGE_DEADZONE, .05f, 1, .01f, "%.2f", "How far the stick must be for a second jump to be a dodge."),
#ifndef _WIN32
                          PICK("TV remote auto-drive", S_REMOTE_ASSIST, OFF_ON, "Drives forward by itself when you play with a TV remote."),
#endif
                          DO("Reset controls", AC_RESET_CTL)};
const Item AUDIO_[] = {SLIDE("Master", S_VOL_MASTER, 0, 100, 5, "%.0f"), SLIDE("Engine", S_VOL_ENGINE, 0, 100, 5, "%.0f"), SLIDE("Effects", S_VOL_SFX, 0, 100, 5, "%.0f"),
                       SLIDE("Music", S_VOL_MUSIC, 0, 100, 5, "%.0f"), SLIDE("Crowd", S_VOL_CROWD, 0, 100, 5, "%.0f"),
                       PICK("Music in matches", S_MATCH_MUSIC, OFF_ON, "The menus and free play always have music.")};
const Item PAUSE_[] = {DO("RESUME", AC_RESUME), DO("BALL CAMERA", AC_CAM), DO("SETTINGS", AC_SETTINGS), DO("HOW TO PLAY", AC_HELP), DO("LEAVE MATCH", AC_LEAVE)};
const Item PAUSE_FREE_[] = {DO("RESUME", AC_RESUME), DO("BALL DRILLS", AC_DRILLS), DO("BALL CAMERA", AC_CAM), DO("SETTINGS", AC_SETTINGS), DO("HOW TO PLAY", AC_HELP), DO("LEAVE", AC_LEAVE)};
const Item DRILLS_[] = {DO("Bring the ball back", AC_DRILL + 4), DO("Lob", AC_DRILL, "Up for an aerial."), DO("Ball on the roof", AC_DRILL + 1), DO("Pass", AC_DRILL + 2, "Across the far goal."),
                        DO("Shot to save", AC_DRILL + 3)};
const Item PAUSE_SPLIT_[] = {DO("RESUME", AC_RESUME), DO("BALL CAMERA", AC_CAM), DO("SWAP CONTROLLERS", AC_SWAP), DO("SETTINGS", AC_SETTINGS), DO("HOW TO PLAY", AC_HELP), DO("LEAVE MATCH", AC_LEAVE)};
const Item RESULT_[] = {DO("REMATCH", AC_REMATCH), DO("MAIN MENU", AC_LEAVE)};
const Item PAUSE_HOST_[] = {DO("RESUME", AC_RESUME), DO("BALL CAMERA", AC_CAM), DO("SETTINGS", AC_SETTINGS), DO("HOW TO PLAY", AC_HELP), DO("END MATCH", AC_LOBBY)};
const Item RESULT_HOST_[] = {DO("REMATCH", AC_START_LAN), DO("LOBBY", AC_LOBBY)}, RESULT_GUEST_[] = {DO("STAY", AC_NONE), DO("LEAVE", AC_LEAVE)};
Item LAN_[11] = {DO("HOST A MATCH", AC_HOST), DO("HOST WITH A CODE", AC_HOST_CODE), DO("JOIN WITH A CODE", AC_JOIN_CODE)};  // and those of others, see Game::menuTick
int lans = 1;
int own() { return lan::service[0] ? 3 : 1; }  // of LAN_ are there without anybody else
const Item HELP_[] = {DO("BACK", AC_BACK)};

struct Page { const char* title; const Item* items; int n; };
template <int N> constexpr Page page(const char* t, const Item (&i)[N]) { return {t, i, N}; }
Mode pausedIn = M_MATCH;
bool shared = false;
enum { ALONE, HOSTS, VISITS } part = ALONE;  // in a match between devices
Page pageOf(Screen s) {
    switch (s) {
    case SC_MAIN: MAIN_[2].label = lan::service[0] ? "PLAY TOGETHER" : "SAME WI-FI"; return page("", MAIN_);
    case SC_PLAY: return page("MATCH", PLAY_);
    case SC_SPLIT: return page("SPLIT SCREEN", SPLIT_);
    case SC_FREE: return page("FREE PLAY", FREE_);
    case SC_SETTINGS: { Page p = page("SETTINGS", SETTINGS_); if (PC && !pc::store) p.n--; return p; }
    case SC_VIDEO: return page("VIDEO", VIDEO_);
    case SC_CAMERA: return page("CAMERA", CAMERA_);
    case SC_CONTROLS: return page("CONTROLS", CONTROLS_);
    case SC_AUDIO: return page("AUDIO", AUDIO_);
    case SC_LAN: return {lan::service[0] ? "PLAY TOGETHER" : "SAME WI-FI", LAN_, lans};
    case SC_LAN_MATCH: return page(lan::service[0] ? "PLAY TOGETHER" : "SAME WI-FI", LAN_MATCH_);
    case SC_PAUSE: return part == HOSTS ? page("MATCH GOES ON", PAUSE_HOST_) : part == VISITS ? page("MATCH GOES ON", PAUSE_) : shared ? page("PAUSED", PAUSE_SPLIT_) : pausedIn == M_FREE ? page("PAUSED", PAUSE_FREE_) : page("PAUSED", PAUSE_);
    case SC_DRILLS: return page("BALL DRILLS", DRILLS_);
    case SC_DEVICES: return page("CONNECTED CONTROLLERS", HELP_);
    case SC_RESULT: return part == HOSTS ? page("", RESULT_HOST_) : part == VISITS ? page("", RESULT_GUEST_) : page("", RESULT_);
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
    pausedIn = mode;
    shared = numPlayers > 1;
    part = !net.on ? ALONE : net.guest ? VISITS : HOSTS;
    if (s == SC_DEVICES) input.check();
    sel = scroll = bindSlot = 0;
    waitBind = 0;
    enter = 1;
    deaf = net.on && s == SC_RESULT ? .8f : 0;
    held = deaf > 0;
}
void Game::back() {
    if (settingsDirty) { cfg.save(); settingsDirty = false; }
    if (screen == SC_LAN) { net.s.leave(); net.word[0] = 0; }
    if (screen == SC_CODE) net.s.far.stop();
    if (depth) { screen = stack[--depth]; sel = selOf[screen]; enter = -1; }
    else if (screen == SC_PAUSE) { screen = SC_NONE; for (Player& p : players) p.jumpBlocked = true; }
    else if (screen == SC_RESULT && part == VISITS) sel = 1;  // the second press decides
    else if (screen == SC_RESULT) activate(part == HOSTS ? AC_LOBBY : AC_LEAVE);
    else if (screen == SC_MAIN) sel = int(sizeof MAIN_ / sizeof *MAIN_) - 1;  // highlight Quit
}

void Game::activate(int act) {
    switch (act) {
    case AC_PLAY: open(SC_PLAY); break;
    case AC_START: case AC_REMATCH: if (settingsDirty) { cfg.save(); settingsDirty = false; } screen = SC_NONE; depth = 0; if (act == AC_START) numPlayers = 1; start(M_MATCH); break;
    case AC_JOIN:
        for (int p = 0; p < MAX_PLAYERS; p++) { players[p] = Player(); input.assign(p, Input::NOBODY); }
        input.playing = 0;
        open(SC_JOIN);
        break;
    case AC_START_SPLIT: {  // close the gaps, in case someone in the middle left
        if (settingsDirty) { cfg.save(); settingsDirty = false; }
        numPlayers = 0;
        for (int p = 0; p < MAX_PLAYERS; p++)
            if (players[p].in) {
                const int32_t d = input.dev[p];
                if (p != numPlayers) { players[numPlayers] = players[p]; players[p] = Player(); input.assign(p, Input::NOBODY); }
                input.assign(numPlayers++, d);
            }
        screen = SC_NONE;
        depth = 0;
        start(M_MATCH);
        break;
    }
    case AC_FREE: open(SC_FREE); break;
    case AC_START_FREE: if (settingsDirty) { cfg.save(); settingsDirty = false; } screen = SC_NONE; depth = 0; numPlayers = 1; start(M_FREE); break;
    case AC_SETTINGS: open(SC_SETTINGS); break;
    case AC_HELP: open(SC_HELP); break;
    case AC_QUIT: quit = true; break;
    case AC_VIDEO: open(SC_VIDEO); break;
    case AC_CAMERA: open(SC_CAMERA); break;
    case AC_CONTROLS: open(SC_CONTROLS); break;
    case AC_AUDIO: open(SC_AUDIO); break;
    case AC_BINDS: open(SC_BINDS); break;
    case AC_DEVICES: open(SC_DEVICES); break;
    case AC_WINDOW: if (pc::fullscreen) pc::fullscreen(); break;
    case AC_STORE: if (pc::store) pc::store(); break;
    case AC_DRILLS: open(SC_DRILLS); break;
    case AC_DRILL: case AC_DRILL + 1: case AC_DRILL + 2: case AC_DRILL + 3: case AC_DRILL + 4:
        drillWait = act - AC_DRILL;
        depth = 0;
        screen = SC_PAUSE;
        back();
        break;
    case AC_CAM: { Player& p = players[menuBy]; p.ballCam = !p.ballCam; p.blend = 1; break; }
    case AC_SWAP:  // everyone presses a button again, in order
        for (int p = 0; p < numPlayers; p++) { input.assign(p, Input::NOBODY); input.lost[p] = true; }
        gone = true;
        break;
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
        if (f.version != Online::VERSION) { audio::play(SFX_WARN); snprintf(net.word, sizeof net.word, "%s has another version of Boostline. Update both.", f.name); break; }
        net.s.join(f.at);
        netEnter();
        break;
    }
    case AC_START_LAN: netStart(); break;
    case AC_LOBBY: netEnd(); break;
    case AC_LEAVE:
        if (net.on) { netLeave(); break; }
        numPlayers = 1; input.playing = 0; start(M_MENU); screen = SC_NONE; open(SC_MAIN); break;
    case AC_RESET_CAM: { Settings d; d.defaults(); for (int i = S_FOV; i <= S_CAM_SHAKE; i++) cfg.v[i] = d.v[i]; settingsDirty = true; break; }
    case AC_RESET_CTL: { Settings d; d.defaults(); for (int i = S_STEER_SENS; i <= S_REMOTE_ASSIST; i++) cfg.v[i] = d.v[i]; cfg.defaultBinds(); settingsDirty = true; break; }
    }
}

void Game::menuKey(const InputEvent& press) {
    using namespace key;
    InputEvent e = press;
    if (screen == SC_CODE && codeKey(e)) return;
    if (screen != SC_NONE && waitBind <= 0)  // WASD moves too
        e.code = e.code == W ? DPAD_UP : e.code == S ? DPAD_DOWN : e.code == A ? DPAD_LEFT : e.code == D ? DPAD_RIGHT : e.code;
    if (screen == SC_NONE) {
        if (e.code == BTN_START || e.code == BACK || e.code == ESCAPE) { open(SC_PAUSE); audio::play(SFX_BACK); }
        else if (mode == M_FREE) drill(e);
        return;
    }
    if (waitBind > 0) {
        const bool none = e.code == BACK || e.code == ESCAPE || e.code == BTN_START;  // these always pause
        cfg.bind[sel][bindSlot] = none ? 0 : e.code == BTN_L2 ? axisCode(AX_LT, 1) : e.code == BTN_R2 ? axisCode(AX_RT, 1) : e.code;
        waitBind = 0;
        settingsDirty = true;
        audio::play(SFX_SELECT);
        return;
    }
    menuBy = std::max(0, input.owner(e.dev));
    if (menuBy >= numPlayers) menuBy = 0;
    if (gone && numPlayers == 1) gone = false;
    if ((screen == SC_JOIN || screen == SC_LOBBY) && joinKey(e)) return;
    if (deaf > 0) return;
    if (e.code >= DPAD_UP && e.code <= DPAD_RIGHT) {  // move on the press itself, so a quick tap is never missed
        navX = (e.code == DPAD_RIGHT) - (e.code == DPAD_LEFT);
        navY = (e.code == DPAD_DOWN) - (e.code == DPAD_UP);
        navTime = .26f;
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
    Page p = pageOf(screen);
    if (!p.n) return;
    if (screen == SC_RESULT && dx) dy = dx;  // its buttons stand side by side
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
    if (it.id == S_VSYNC || it.id == S_RESOLUTION || it.id == S_MSAA || it.id == S_SMOOTH) { videoChanged = true; cfg.v[S_STEP] = 0; }
    if (it.id == S_ARENA) gfx::arena(cfg.i(S_ARENA));
    if (it.id == S_HDR) { videoChanged = true; hdrSlow = false; }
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
            if (yes && net.s.active()) { audio::play(SFX_PAD_BIG); netAdd(e.dev); }
            return true;
        }
        if (no) return false;  // someone who is not in goes back to the menu
        if (!yes) return true;
        for (int i = 0; i < MAX_PLAYERS; i++)
            if (!players[i].in) {
                int blue = 0, orange = 0;
                for (const Player& k : players) if (k.in) (k.team ? orange : blue)++;
                players[i] = Player();
                players[i].in = true;
                players[i].team = orange < blue;
                players[i].body = uint8_t((cfg.i(S_BODY) + i) % NUM_BODIES);
                input.assign(i, e.dev);
                audio::play(SFX_PAD_BIG);
                break;
            }
        return true;
    }
    Player& k = players[p];
    if (yes) {
        if (allReady() && (!lobby || net.s.role == lan::HOST)) { audio::play(SFX_SELECT); open(lobby ? SC_LAN_MATCH : SC_SPLIT); }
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
    else {
        int there = 0;
        if (p.team > 1) return;  // the host has yet to answer
        if (screen == SC_LOBBY) there = net.s.inTeam(!p.team); else for (const Player& k : players) there += k.in && k.team != p.team;
        if (there >= MAX_CARS / 2) return;  // that team is full
        p.team = !p.team;
    }
    audio::play(SFX_MOVE);
}
void Game::joinTick() {
    using namespace key;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        Player& p = players[i];
        const Pad& k = input.player[i];
        if (!p.in) continue;
        int x = k.navX();
        const int y = k.navY();
        if (y) x = 0;
        if (x != p.navX || y != p.navY) {
            p.navX = x; p.navY = y;
            p.navTime = .3f;
            joinMove(p, x, y);
        } else if (x && (p.navTime -= TICK_DT) <= 0) { p.navTime = .16f; joinMove(p, x, 0); }
    }
}

// The size at which text fits a width
static float fitted(float size, const char* s, float w) { const float k = gfx::textWidth(size, s); return k > w ? size * w / k : size; }

// How many controllers the TV reports, since it is the TV that tells them apart
static void reported(float y) {
    if (input.pads < 0) return;
    char t[128];
    if (input.folded) snprintf(t, sizeof t, "The TV treats two of your controllers as one. Connect one of them by cable, or use another model.");
    else snprintf(t, sizeof t, TV_PC("The TV", "The PC") " reports %d gamepad%s", input.pads, input.pads == 1 ? "" : "s");
    gfx::text(640, y, 22, rgba(input.folded ? C_YELLOW : 0x8d86c4), t, 1);
}

void Game::joinDraw() {
    using namespace gfx;
    const uint32_t W = rgba(C_WHITE), INK = rgba(C_INK), Y = rgba(C_YELLOW), DIM = rgba(0xa9a5cc), ROW = rgba(0x2b2566);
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
            text(mid, y + 306, 40, W, "PRESS  A", 1);
            text(mid, y + 350, 22, DIM, TV_PC("on a controller to join, or OK", "on a controller to join,"), 1);
            text(mid, y + 376, 22, DIM, TV_PC("on a remote, Enter on a keyboard", "or Enter on the keyboard"), 1);
            continue;
        }
        const uint32_t team = p.team ? C_ORANGE : C_BLUE;
        if (p.ready) rect(x - 5, y - 5, w + 10, h + 10, rgba(own));
        rect(x, y, w, h, ROW);
        rect(x, y, w, 96, rgba(own));
        text(mid, y + 2, 84, INK, t, 1);
        rect(x + 6, y + 108, w - 12, 156, rgba(p.team ? 0x5a2c4e : 0x2a3c92));
        text(mid, y + 270, 40, W, BODY[p.body], 1);
        if (!p.ready) { text(x + 24, y + 270, 40, rgba(own), "<"); text(x + w - 24, y + 270, 40, rgba(own), ">", 2); }
        rect(x + 40, y + 324, w - 80, 40, rgba(team), 0);
        text(mid, y + 327, 30, W, p.team ? "ORANGE TEAM" : "BLUE TEAM", 1);
        DeviceInfo d;
        if (deviceInfo && deviceInfo(input.dev[i], d)) text(mid, y + 365, fitted(20, d.name, w - 16), DIM, d.name, 1);
        rect(x, y + h - 52, w, 52, p.ready ? rgba(own) : rgba(0x1f1a4e));
        text(mid, y + h - 50, 38, p.ready ? INK : DIM, p.ready ? "READY!" : input.player[i].kind == GAMEPAD ? "A when ready" : input.player[i].kind == KEYBOARD ? "Enter when ready" : "OK when ready", 1);
    }
    if (allReady()) {
        const float k = 6 * sinf(time * 5);
        rect(340 - k, 612, 600 + 2 * k, 62, Y, -16);
        text(636, 618, 44, INK, input.kind == GAMEPAD ? "PRESS  A  TO GO ON" : input.kind == KEYBOARD ? "PRESS  ENTER  TO GO ON" : "PRESS  OK  TO GO ON", 1);
    } else text(640, 616, 26, DIM, joined() ? "Left / right  changes car     Up / down  changes team     B or " TV_PC("Back", "Esc") "  leaves" : TV_PC("Up to four can play. Each needs a controller, a keyboard or a remote.", "Up to four can play. One can use the keyboard, the others need a controller."), 1);
    reported(684);
}

// The code of a match in another home. Letters go up and down like on the wheels of a lock, or a keyboard types them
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
    const uint32_t W = rgba(C_WHITE), INK = rgba(C_INK), Y = rgba(C_YELLOW), DIM = rgba(0xa9a5cc);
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
        rect(x - 62, 270, 124, 140, s ? Y : rgba(0x2b2566), 0);
        text(x, 282, 110, s ? INK : W, now, 1);
        if (s) { text(x, 212, 44, DIM, above, 1); text(x, 420, 44, DIM, below, 1); }
    }
    static const char* const WHY[] = {"", "The internet can't be reached right now.", "There is no match with this code.", "The host has another version of Boostline. Update both.",
                                      "No way to that home was found. Try again, or let the other side host.", "That match is full, or there were too many tries. Wait a minute."};
    if (busy) { snprintf(t, sizeof t, "Connecting%.*s", int(time * 3) % 4, "..."); text(640, 510, 40, W, t, 1); }
    else if (f.state == lan::Far::FAILED) text(640, 510, 32, Y, WHY[f.trouble], 1);
    text(640, 614, 26, W, "The host sees the code at the top of their lobby, and in the menu during a match.", 1);
    text(640, 648, 26, DIM, TV_PC("Up and down change the letter     OK goes on     A keyboard types it", "Type the letters, then Enter     On a controller, up and down change the letter"), 1);
}

// Everyone who is in, on every device: the blue team above the orange one
void Game::lobbyDraw() {
    using namespace gfx;
    const uint32_t W = rgba(C_WHITE), INK = rgba(C_INK), Y = rgba(C_YELLOW), DIM = rgba(0xa9a5cc);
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
    text(1236, 62, 26, DIM, t, 2);
    int column[2] = {};
    for (int k = 0; k < 2; k++) {
        const float y = 126 + k * 236.f;
        rect(44, y, 8, 220, rgba(NEON[k]), 0);
        for (int i = 0; i < MAX_CARS / 2; i++) rect(62 + i * 236.f, y, 226, 220, rgba(0x1f1a4e), 0);
    }
    for (int i = 0; i < r.seats; i++) {
        const lan::Seat& a = r.seat[i];
        const int team = a.is.team & 1, col = column[team]++;
        const bool ours = a.machine == s.mine;
        const uint32_t own = PLAYER_COLOR[i];
        const float x = 62 + col * 236.f, y = 126 + team * 236.f, mid = x + 113;
        if (ours) rect(x - 4, y - 4, 234, 228, rgba(own), 0);
        rect(x, y, 226, 220, rgba(0x2b2566), 0);
        rect(x, y, 226, 34, rgba(own, ours ? 255 : 170), 0);
        snprintf(t, sizeof t, "PLAYER %d", i + 1);
        text(mid, y + 2, 28, INK, t, 1);
        rect(x + 5, y + 39, 216, 104, rgba(team ? 0x5a2c4e : 0x2a3c92), 0);
        const int body = std::min<int>(a.is.body, NUM_BODIES - 1);
        text(mid, y + 142, 26, W, BODY[body], 1);
        if (ours && !a.is.ready) { text(x + 12, y + 142, 26, rgba(own), "<"); text(x + 214, y + 142, 26, rgba(own), ">", 2); }
        text(mid, y + 168, fitted(18, r.name[a.machine], 210), DIM, r.name[a.machine], 1);
        rect(x, y + 190, 226, 30, a.is.ready ? rgba(own) : rgba(0x1f1a4e), 0);
        text(mid, y + 190, 25, a.is.ready ? INK : DIM, a.is.ready ? "READY" : ours ? "A when ready" : "choosing", 1);
    }
    const char* const key = input.kind == GAMEPAD ? "A" : input.kind == KEYBOARD ? "ENTER" : "OK";
    if (s.role == lan::HOST && allReady()) {
        const float k = 6 * sinf(time * 5);
        rect(340 - k, 606, 600 + 2 * k, 56, Y, -16);
        snprintf(t, sizeof t, "PRESS  %s  TO GO ON", key);
        text(636, 610, 40, INK, t, 1);
        text(640, 670, 22, DIM, "You don't have to wait for the others. Whoever comes later takes over from a bot.", 1);
        return;
    }
    if (r.match) text(640, 612, 32, Y, "A match is on, and it is full. You play in the next one.", 1);
    else if (s.role == lan::GUEST && allReady()) text(640, 612, 32, Y, "Waiting for the host to start", 1);
    text(640, 656, 24, DIM, "Left / right  changes car     Up / down  changes team     B or " TV_PC("Back", "Esc") "  leaves     Another controller joins with " TV_PC("A or OK", "A"), 1);
}

void Game::menuTick() {
    using namespace key;
    int x = 0, y = 0;
    if (screen == SC_JOIN || screen == SC_LOBBY) { joinTick(); if (screen == SC_LOBBY) netPicks(); return; }
    if (screen == SC_LAN) {  // the others that are open
        lans = std::min(own() + net.s.numFound, 9);
        for (int i = own(); i < lans; i++) LAN_[i] = DO(net.s.found[i - own()].name, AC_FOUND + i - own());
        sel = std::min(sel, lans - 1);
    }
    if (screen == SC_CODE && (input.keyDown(W) || input.keyDown(A) || input.keyDown(S) || input.keyDown(D))) return;  // W, A, S and D are letters here
    if (screen != SC_NONE) {
        x = input.navX();
        y = input.navY();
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
    deaf = fmaxf(0, deaf - TICK_DT);
    held &= deaf > 0 || x || y;
    if (held) { navX = x; navY = y; return; }
    if (x != navX || y != navY) {
        navX = x; navY = y;
        navTime = .26f;
        if (x || y) menuMove(x, y, false);
    } else if ((x || y) && (navTime -= TICK_DT) <= 0) {
        navTime = x ? .03f : .07f;
        bool slider = false;
        if (screen != SC_BINDS) { Page p = pageOf(screen); slider = p.n && p.items[sel].kind == SLIDER; }
        if (y || slider) menuMove(x, y, true);
    }
}

// Pages other than the pause and result screens cover everything, so the arena
// behind them is not drawn at all. Menus cost next to nothing to run.
bool Game::menuCovers() const { return screen != SC_NONE && screen != SC_PAUSE && screen != SC_RESULT; }

void Game::menuDraw() {
    using namespace gfx;
    const uint32_t W = rgba(C_WHITE), INK = rgba(C_INK), Y = rgba(C_YELLOW), DIM = rgba(0xa9a5cc), ROW = rgba(0x2b2566);
    char t[64];
    // Motion is only for show: input always acts at once, whatever is still sliding
    static float bar = 0;
    const float from = enter;
    enter *= expf(-frameDt * 22);
    bump *= expf(-frameDt * 14);
    if (fabsf(enter) < .01f) enter = 0;
    const float in = enter * 40;
    auto glide = [&](float y) { return bar = fabsf(from) == 1 ? y : y + (bar - y) * expf(-frameDt * 40); };

    if (menuCovers()) {  // the screen is already cleared to the backdrop colour
        if (screen == SC_MAIN) {  // a grid of light running to the horizon
            const float HZ = 452;
            rect(0, HZ, 1280, 720 - HZ, rgba(0x15144a));
            const float roll = fmodf(time * .35f, 1);
            for (int i = -13; i <= 13; i++) {
                const float x0 = 850 + i * 26.f, x1 = 850 + i * 190.f;
                const V3 q[4] = {{x0 - .7f, HZ, 0}, {x0 + .7f, HZ, 0}, {x1 - 3, 720, 0}, {x1 + 3, 720, 0}};
                quad(q, i < 0 ? rgba(0x2f6fdc) : rgba(0xa8489e));
            }
            for (int i = 0; i < 8; i++) {
                const float y = HZ + 268 / (1 + (7 - i + 1 - roll) * .85f);
                const float h = 1 + (y - HZ) * .012f, a = clampf((y - HZ) / 40, 0, 1);
                rect(0, y, 850, h, rgba(0x2f6fdc, int(255 * a)));
                rect(850, y, 430, h, rgba(0xa8489e, int(255 * a)));
            }
            rect(0, HZ - 3, 850, 4, rgba(NEON[0]));
            rect(850, HZ - 3, 430, 4, rgba(NEON[1]));
        } else {
            rect(1130, 0, 56, 720, rgba(0x1f4fc4), 190);
            rect(1186, 0, 6, 720, rgba(NEON[0]), 190);
            rect(1204, 0, 56, 720, rgba(0x9a2fb8), 190);
            rect(1260, 0, 6, 720, rgba(NEON[1]), 190);
            rect(1112, 0, 3, 720, rgba(NEON[0], 120), 190);
        }
    } else rect(0, 0, 1280, 720, rgba(C_INK, 150));
    if (screen == SC_JOIN) { joinDraw(); return; }
    if (screen == SC_LOBBY) { lobbyDraw(); return; }
    if (screen == SC_CODE) { codeDraw(); return; }

    if (screen == SC_MAIN || screen == SC_PAUSE) {
        const Page p = pageOf(screen);
        if (screen == SC_MAIN) {
            text(48 + text(48, 34, 84, W, "BOOST"), 34, 84, Y, "LINE");
            text(52, 676, 20, DIM, "VERSION " TEXT(VERSION_NAME));
            // A big wheel: the choice stands still in the middle and the others roll past it, smaller the further off they are
            static float at = 0;
            const float n = float(p.n);
            float off = remainderf(sel - at, n);
            at = fabsf(from) == 1 || fabsf(off) < .004f ? float(sel) : at + off * (1 - expf(-frameDt * 26));
            off = remainderf(sel - at, n);
            const V3 panel[4] = {{800, 0, 0}, {1280, 0, 0}, {620, 720, 0}, {1280, 720, 0}}, edge[4] = {{792, 0, 0}, {800, 0, 0}, {612, 720, 0}, {620, 720, 0}};
            const V3 band[4] = {{800 - 180 * 228 / 720.f, 228, 0}, {1280, 228, 0}, {800 - 180 * 408 / 720.f, 408, 0}, {1280, 408, 0}};
            quad(panel, INK);
            quad(edge, rgba(NEON[0]));
            quad(band, Y);
            for (int i = 0; i < p.n; i++) {
                float d = remainderf(i - at, n);
                if (d < .5f - n / 2) d += n;  // two above, three below
                const float away = fabsf(d), side = d < 0 ? -1.f : 1.f, one = fminf(away, 1), end = clampf(4 * fminf(d + n / 2 - .5f, n / 2 + .5f - d), 0, 1);  // it changes ends unseen
                const float size = fminf(lerpf(150, lerpf(70, 44, clampf(away - 1, 0, 1)), one), lerpf(480, 420, one) / textWidth(1, p.items[i].label));
                const float mid = 318 + side * (one * 134 + clampf(away - 1, 0, 1) * 74 + clampf(away - 2, 0, 1) * 60);
                const int a = int(255 * end * lerpf(1, .6f, clampf(away - 1, 0, 1)));
                text(1232, mid - size * .56f, size, away < .5f ? INK : rgba(0xd6d0fa, a), p.items[i].label, 2);
                if (p.items[i].id == AC_JOIN && input.pads > 1 && away < .5f) { snprintf(t, sizeof t, "%d CONTROLLERS READY", input.pads); text(1232, 372, 24, INK, t, 2); }
            }
            return;
        }
        rect(-60, 0, 540, 720, rgba(C_INK, 235), 90);
        text(66, 130, 96, W, p.title);
        rect(70, 246, 120, 8, Y, -2);
        rect(46 - in * (1 + sel * .3f), glide(316 + sel * 58.f), 400, 56, Y, -14);
        for (int i = 0; i < p.n; i++) {
            const Item& it = p.items[i];
            text(72 - in * (1 + i * .3f), 316 + i * 58.f + 5, 42, i == sel ? INK : W, it.label);
            if (it.id == AC_CAM) text(424, 316 + i * 58.f + 5, 42, i == sel ? INK : Y, players[menuBy].ballCam ? "ON" : "OFF", 2);
        }
        if (screen == SC_PAUSE && part == HOSTS && net.s.far.state == lan::Far::OPEN) {
            snprintf(t, sizeof t, "CODE  %s", net.s.far.code);
            text(72, 640, 34, Y, t);
        }
        if (screen == SC_PAUSE && (gone || input.anyLost())) {  // a controller switched off, ran flat or is being swapped
            rect(520, 250, 700, 150, rgba(C_INK, 235), -20);
            rect(520, 250, 8, 150, Y, -20);
            if (numPlayers == 1) { text(866, 270, 44, Y, "CONTROLLER DISCONNECTED", 1); text(866, 334, 28, W, "Carry on with it, or with anything else.", 1); }
            else for (int k = 0; k < numPlayers; k++) if (input.lost[k]) {
                snprintf(t, sizeof t, "PLAYER %d HAS NO CONTROLLER", k + 1);
                text(866, 270, 44, rgba(PLAYER_COLOR[k]), t, 1);
                text(866, 334, 28, W, TV_PC("Press A or OK on the one to use.", "Press A or Enter on the one to use."), 1);
                break;
            }
        }
        return;
    }
    if (screen == SC_RESULT) {
        results();
        return;
    }

    if (screen == SC_BINDS) {
        text(200, 44, 60, W, "CHANGE BUTTONS");
        static const char* const cols[BIND_SLOTS] = {"GAMEPAD", "KEYBOARD", TV_PC("TV REMOTE", "ARROW KEYS")};
        for (int k = 0; k < BIND_SLOTS; k++) text(610 + k * 190.f, 122, 22, DIM, cols[k], 1);
        for (int r = 0; r < BIND_ROWS; r++) {
            int a = r + scroll;
            float y = 154 + r * 52.f;
            bool s = a == sel;
            rect(190, y, 320, 46, s ? rgba(0x3a2f7d) : ROW, -10);
            text(204, y + 6, 30, s ? Y : W, ACTION_NAMES[a]);
            for (int k = 0; k < BIND_SLOTS; k++) {
                bool c = s && k == bindSlot;
                rect(520 + k * 190.f, y, 182, 46, c ? Y : s ? rgba(0x3a2f7d) : ROW, -10);
                bindName(cfg.bind[a][k], t, sizeof t);
                text(607 + k * 190.f, y + 8, 26, c ? INK : W, c && waitBind > 0 ? "..." : t, 1);
            }
        }
        float h = 468.f * BIND_ROWS / int(A_COUNT);
        rect(1100, 154, 6, 468, ROW);
        rect(1100, 154 + 468.f * scroll / int(A_COUNT), 6, h, Y);
        if (waitBind > 0) {
            rect(330, 290, 620, 120, Y, -20);
            text(640, 300, 46, INK, "PRESS A BUTTON OR MOVE A STICK", 1);
            snprintf(t, sizeof t, TV_PC("Back", "Esc") " or Start clears it.  Keeps the old one in %d", int(waitBind) + 1);
            text(640, 356, 28, INK, t, 1);
        } else text(640, 646, 24, DIM, TV_PC("OK to change     Left / right picks the column     Back when done", "Enter or A to change     Left / right picks the column     Esc or B when done"), 1);
        return;
    }

    Page p = pageOf(screen);
    text(200 - in, 40, 72, W, p.title);
    rect(200 - in, 126, 90, 7, Y, -2);
    if (screen == SC_DEVICES) {
        int32_t id[32];
        const int n = deviceList ? deviceList(id, 32) : 0;
        int row = 0;
        for (int i = 0; i < n && row < 8; i++) {
            DeviceInfo d;
            if (!deviceInfo(id[i], d) || (!d.pads && !input.known(id[i]))) continue;  // TVs list many things nobody can press
            const bool on = input.active(id[i]);
            const float y = 158 + row++ * 50.f;
            rect(190, y, 900, 44, on ? Y : ROW, -10);
            text(212, y + 5, 30, on ? INK : W, d.name[0] ? d.name : "No name");
            const DeviceKind k = d.pads ? GAMEPAD : input.kindOf(id[i]);
            if (d.pads > 1) snprintf(t, sizeof t, "%d gamepads as one", d.pads);
            else snprintf(t, sizeof t, "%s", k == GAMEPAD ? "Gamepad" : k == KEYBOARD ? "Keyboard" : "Remote");
            text(1066, y + 5, 30, on ? INK : DIM, t, 2);
        }
        if (!row) text(200, 170, 30, DIM, "Nothing to show yet. Press a button on each controller.");
        reported(568);
        rect(200, 606, 200, 56, Y, -14);
        text(292, 611, 42, INK, "BACK", 1);
        return;
    }
    if (screen == SC_HELP) {
#ifdef _WIN32
        static const char* const rows[][4] = {{"", "GAMEPAD", "KEYBOARD", "ARROW KEYS"}, {"Drive / reverse", "R2 / L2", "W / S", "Up / Down"},
            {"Steer, tilt in the air", "Left stick", "A D W S", "Arrows"}, {"Jump, again to dodge", "A", "Space", "Enter"},
            {"Boost", "R1", "Shift", "R-Shift"}, {"Powerslide, air roll", "L1", "Ctrl", "R-Ctrl"}, {"Ball camera", "Y", "C", "M"}, {"Pause", "Start", "Esc", "Esc"},
            {"Free play drills", "D-pad", "1 2 3 4", "1 2 3 4"}};
#else
        static const char* const rows[][4] = {{"", "GAMEPAD", "KEYBOARD", "TV REMOTE"}, {"Drive / reverse", "R2 / L2", "W / S", "Drives itself / Down"},
            {"Steer, tilt in the air", "Left stick", "A D W S", "Left / Right"}, {"Jump, again to dodge", "A", "Space", "OK"},
            {"Boost", "R1 / RB", "Shift", "Up"}, {"Powerslide, air roll", "L1 / LB", "Ctrl", "-"}, {"Ball camera", "Y", "C", "Menu, or pause"}, {"Pause", "Start", "Esc", "Back"},
            {"Free play drills", "D-pad", "1 2 3 4", "Back"}};
#endif
        for (int i = 0; i < 9; i++)
            for (int k = 0; k < 4; k++)
                text(k ? 420 + k * 180.f : 200, 158 + i * 42.f, i ? 30 : 22, !i ? DIM : k ? W : Y, rows[i][k], k ? 1 : 0);
        text(200, 536, 24, W, "Boosting while supersonic leaves a light wall. It wrecks opponents and stops team-mates.");
        text(200, 664, 22, W, "Hit all three targets on the wall you attack and the other team burns its boost, then reboots for six seconds.");
        text(200, 690, 22, W, "Wall bumpers aim at a target, floor ones go high. BOOMER: bigger car, double hit. Two at once: team pinch.");
        text(200, 564, 22, DIM, "These are the default buttons. Change any of them in Settings > Controls.");
        rect(200, 596, 200, 56, Y, -14);
        text(292, 601, 42, INK, "BACK", 1);
        return;
    }
    const float pitch = screen == SC_PLAY ? 51 : 56, top = screen == SC_PLAY ? 158 : 166;  // six rows above the cars
    for (int i = 0; i < p.n; i++) {
        rect(190 - in * (1 + i * .3f), top + i * pitch, 900, 50, ROW, -12);
        rect(190 - in * (1 + i * .3f), top + i * pitch, 5, 50, rgba(NEON[0]), -12);
    }
    rect(190 - in * (1 + sel * .3f), glide(top + sel * pitch), 900, 50, Y, -12);
    for (int i = 0; i < p.n; i++) {
        const Item& it = p.items[i];
        const float y = top + i * pitch, x = -in * (1 + i * .3f);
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
            if (f.version != Online::VERSION) snprintf(t, sizeof t, "Other version"); else snprintf(t, sizeof t, "%d %s", f.people, f.playing ? "playing" : "in the lobby");
            text(1062 + x, y + 6, 34, s ? INK : DIM, t, 2);
        } else text(1046 + x, y + 6, 34, s ? INK : rgba(0x6d63b8), ">");
    }
    const char* tip = p.items[sel].kind == CHOICE && p.items[sel].id == S_HDR && (!hdrScreen || hdrSlow) ? hdrScreen ? "Turned off, because it was too slow on this device. You can pick it again." : "Not here: it needs Android 14 and a screen that takes HLG." : p.items[sel].tip;
    if (tip) text(200, top + 12 + p.n * pitch, 26, DIM, tip);
    if (screen == SC_LAN) {
        const float y = top + 16 + std::max(p.n, own() + 1) * pitch;
        if (p.n == own()) {
            snprintf(t, sizeof t, "Looking for others%.*s", int(time * 2) % 4, "...");
            text(212, top + own() * pitch + 6, 34, DIM, t);
        }
        if (net.word[0]) text(200, y, 28, Y, net.word);
        text(200, 614, 26, W, "Android TVs and Windows PCs can play together. One hosts, the others join.");
        text(200, 648, 26, DIM, lan::service[0] ? "On the same Wi-Fi, others see your match here. Friends elsewhere join with a code." : "Everyone needs to be on the same Wi-Fi or cable network, with this page open. No internet or account needed.");
    }
    if (screen == SC_PLAY || screen == SC_FREE) {  // plates behind the cars that Game::render draws
        static const char* const about[NUM_BODIES] = {"Quick to turn", "Flat, big hits", "Low and stable", "All-rounder", "Tall and heavy", "Long and sharp",
                                                        "Cycle, long reach", "Cycle, quick to turn", "Cycle, all-rounder", "Cycle, big hits",
                                                        "One wheel, long reach", "With a sidecar", "Needle, big hits", "Roller, tall", "Half done, stable", "Tiny, quick to turn"};
        const int first = firstPlate();
        if (first > 0) text(48, 548, 44, Y, "<", 1);
        if (first + PLATES < NUM_BODIES) text(1232, 548, 44, Y, ">", 1);
        for (int k = 0, i = first; k < PLATES; k++, i++) {
            bool on = i == cfg.i(S_BODY);
            float x = 67 + k * 192.f;
            if (on) rect(x - 5, 473, 196, 204, Y, 0);
            rect(x, 478, 186, 194, on ? rgba(0x5546c4) : ROW, 0);
            rect(x, 618, 186, 54, on ? Y : ROW, 0);
            text(x + 93, 618, 28, on ? INK : W, BODY[i], 1);
            text(x + 93, 646, 20, on ? INK : DIM, about[i], 1);
        }
    }
}
