// Playing together in one network, for Boostline and Driftline: finding each other, the room that everyone meets in, and packets.
// One device hosts and the others join it. There is no server, and nothing leaves the network at home. It is the same on Android,
// Windows and Linux: what goes over the wire is written byte by byte, so any of them can play with any other.
#pragma once
#include "far.h"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace lan {
constexpr uint16_t PORT = 27815;     // a host takes the first free one of these
constexpr int PORTS = 3;
constexpr int PACKET = 1400;         // the most bytes in one: what every network carries in one piece
constexpr int FARTHEST = 1200;        // and across the internet, where some connections carry less
constexpr int MACHINES = 8, SEATS = 10, LOCALS = 4, NAME = 20, RULES = 240;

// Reads or writes, with the same code for both. Reading past the end, or anything that is not a number, turns ok off and gives zeros
struct Wire {
    uint8_t* p;
    uint8_t* end;
    const bool in;       // whether it reads
    bool ok = true;
    uint8_t* const start;
    Wire(void* b, int n, bool reads) : p((uint8_t*)b), end(p + n), in(reads), start(p) {}
    int size() const { return int(p - start); }
    template <class T> void operator()(T& v) {
        static_assert(std::is_arithmetic_v<T>);
        using U = std::conditional_t<sizeof(T) == 1, uint8_t, std::conditional_t<sizeof(T) == 2, uint16_t, std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>>>;
        if (end - p < int(sizeof(T))) { ok = false; if (in) v = T(); return; }
        U u = 0;
        if (in) {
            for (unsigned i = 0; i < sizeof(T); i++) u = U(u | U(U(p[i]) << 8 * i));
            if constexpr (std::is_same_v<T, bool>) v = u & 1;
            else memcpy(&v, &u, sizeof v);
            if constexpr (std::is_floating_point_v<T>) if (!std::isfinite(v)) { ok = false; v = 0; }
        } else {
            memcpy(&u, &v, sizeof v);
            for (unsigned i = 0; i < sizeof(T); i++) p[i] = uint8_t(u >> 8 * i);
        }
        p += sizeof(T);
    }
    // A number in fewer bytes: as many steps of 1 / k as fit into T
    template <class T> void part(float& v, float k) {
        constexpr float LO = std::is_signed_v<T> ? -float((1 << (8 * sizeof(T) - 1)) - 1) : 0, HI = std::is_signed_v<T> ? -LO : float((1u << 8 * sizeof(T)) - 1);
        T t = 0;
        if (!in) { const float x = v * k; t = T(lrintf(x > LO ? x < HI ? x : HI : LO)); }
        (*this)(t);
        if (in) v = t / k;
    }
    template <int N> void text(char (&s)[N]) {
        for (int i = 0; i < N - 1; i++) (*this)(s[i]);
        if (!in) return;
        s[N - 1] = 0;
        for (char& c : s) if (c && (c < 32 || c > 126)) c = '?';  // what the font has
    }
    void bytes(uint8_t* b, int n) { for (int i = 0; i < n; i++) (*this)(b[i]); }
};

struct Address {
    uint32_t ip = 0;     // 192.168.1.2 is 0xc0a80102
    uint16_t port = 0;
    bool operator==(const Address&) const = default;
};
class Socket {
public:
    ~Socket() { close(); }
    bool open(uint16_t port);                      // 0: any free one
    void close();
    bool isOpen() const { return fd != NONE; }
    int receive(void* b, int n, Address& from);    // -1: nothing there
    void send(const void* b, int n, Address to);
private:
    static constexpr intptr_t NONE = -1;
    intptr_t fd = NONE;
};
struct Net { uint32_t ip, mask; };
int networks(Net* out, int most);                  // that this device is in
extern char deviceName[NAME];                      // what others see. The Android shell sets it. Otherwise the name of the computer
extern uint32_t loopback;                          // for tests: an address of this very device (127.x.x.x), to stay on it

struct Choice { uint8_t body = 0, team = 0, ready = 0, extra = 0; };  // what somebody picked before a match. Team 2: whichever has fewer
struct Seat { uint8_t machine = 0, local = 0; Choice is; int8_t car = -1; };
struct Room {
    uint32_t id = 0, serial = 0;                   // serial: the higher, the newer
    uint16_t match = 0;                            // which one is on. 0: none, everyone is in the lobby
    uint8_t seats = 0, rulesSize = 0;
    Seat seat[SEATS];
    char name[MACHINES][NAME] = {};                // 0 is the host
    uint8_t rules[RULES] = {};                     // of the game's own
};
struct Found { Address at; uint32_t id = 0; uint16_t version = 0; uint8_t people = 0, playing = 0; char name[NAME] = {}; int64_t seen = 0; };

enum Role : uint8_t { OFF, LOOKING, JOINING, GUEST, HOST };
enum Farewell : uint8_t { NONE, HOST_LEFT, LOST, FULL, OTHER_VERSION, NO_ANSWER };

// The host's room is the truth, sent to everyone over and over, and each guest keeps telling what its players picked. So a packet that
// gets lost does not matter: the next one says it all again
class Session {
public:
    // game tells the two apart, and version changes with whatever makes two copies unable to play together
    void setup(uint8_t game, uint16_t version) { kind = game; proto = version; }
    bool look();                                   // for hosts
    bool host();
    void join(const Address& a);
    void leave(Farewell why = NONE);               // tells the others
    void update(int64_t now, bool playing);        // on every frame, before the ticks
    // Packets of the game's own: the host's go to one guest, a guest's to the host. Write into body(), then ship()
    Wire body() { return Wire(out + HEAD, (far.links() ? FARTHEST : PACKET) - HEAD, false); }
    void ship(const Wire& w, int machine = 0);
    void (*packet)(void* me, int machine, Wire& w) = nullptr;
    void* me = nullptr;

    Far far;                                       // the way to other homes
    void openFar() { if (role == HOST) far.open(kind, proto); }          // a host lets others in from there as well
    void joinFar(const char* code) { if (role == LOOKING) far.join(code, kind, proto); }  // and goes on to join() by itself

    Role role = OFF;
    Farewell why = NONE;                           // it is over
    Room room;
    int mine = 0;                                  // which machine this is
    Choice local[LOCALS];
    int locals = 0;
    Found found[8];
    int numFound = 0;
    bool active() const { return role == GUEST || role == HOST; }
    bool here(int m) const { return m == 0 ? active() : m < MACHINES && machine[m].on; }
    int64_t heard(int m) const { return machine[role == HOST ? m : 0].heard; }
    int guests() const { int n = 0; for (int m = 1; m < MACHINES; m++) n += machine[m].on; return n; }
    int seatOf(int m, int l) const { for (int i = 0; i < room.seats; i++) if (room.seat[i].machine == m && room.seat[i].local == l) return i; return -1; }
    int inTeam(int team) const { int n = 0; for (int i = 0; i < room.seats; i++) n += room.seat[i].is.team == team; return n; }
    void changed() { nextRoom = 0; }               // send the room, or what was picked, at once
    void sync();                                   // host: puts its own players into the room
    int teamSize = 0;                              // the most in one team, or 0 if there are none
    uint64_t sent = 0, received = 0;               // bytes

    // For tests: how late packets arrive, how unevenly, and how many never do
    struct { int64_t delay = 0, jitter = 0; float loss = 0; } bad;
private:
    enum Type : uint8_t { ASK = 1, HERE, HELLO, ROOM, GAME, BYE, NO };
    static constexpr int HEAD = 12;
    static constexpr int64_t SEC = 1000000000;
    struct Machine { bool on = false; Address at; uint32_t id = 0; int64_t heard = 0; } machine[MACHINES];
    Socket sock;
    uint8_t kind = 0;
    uint16_t proto = 0;
    uint32_t self = 0;                             // made up anew for every session, so that nobody is taken for somebody else
    int64_t nextRoom = 0, nextAsk = 0, began = 0, clock = 0;
    int asked = 0, sweep = 0;
    uint8_t out[PACKET], buf[PACKET + 1];
    Wire head(Type t);
    void post(const Wire& w, Address to);
    void put(const void* b, int n, Address to) { if (to.ip == FAR) far.send(b, n, to.port); else sock.send(b, n, to); }
    void take(int n, Address from);
    void ask();
    void say(int m);
    void bye(Address to, Type t, uint8_t reason);
    void place(int m, const Choice* c, int n);
    void drop(int m);
    void order();
    static void roomIo(Wire& w, Room& r);
    struct Late { int64_t due; Address at; int n; uint8_t b[PACKET]; };
    Late* late = nullptr;
    int numLate = 0;
    void flush();
public:
    ~Session() { delete[] late; }
};
uint32_t dice();                                   // from the system: nobody can guess it
}  // namespace lan
