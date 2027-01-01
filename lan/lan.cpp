#include "lan.h"
#include <algorithm>
#include <cstdio>
#include <random>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#undef far  // words that Windows took in the days of 16 bits
#undef FAR
using socklen_t = int;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace lan {
char deviceName[NAME] = "";
uint32_t loopback = 0;
uint32_t dice() { static std::random_device d; uint32_t v; do v = d(); while (!v); return v; }

// ---- Sockets --------------------------------------------------------------
static bool ready() {
#ifdef _WIN32
    static const bool ok = [] { WSADATA d; return WSAStartup(MAKEWORD(2, 2), &d) == 0; }();
    return ok;
#else
    return true;
#endif
}
bool Socket::open(uint16_t port) {
    close();
    if (!ready()) return false;
#ifdef _WIN32
    const SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return false;
    u_long on = 1;
    ioctlsocket(s, FIONBIO, &on);
#else
    const int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (s < 0) return false;
    fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK);
    const int fast = 0xb8;  // asks Wi-Fi to send these before downloads
    setsockopt(s, IPPROTO_IP, IP_TOS, &fast, sizeof fast);
#endif
    fd = intptr_t(s);
    const int yes = 1, room = 1 << 18;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char*)&yes, sizeof yes);
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, (const char*)&room, sizeof room);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(loopback ? loopback : INADDR_ANY);
    if (bind(s, (const sockaddr*)&a, sizeof a)) { close(); return false; }
    return true;
}
void Socket::close() {
    if (fd == NONE) return;
#ifdef _WIN32
    closesocket(SOCKET(fd));
#else
    ::close(int(fd));
#endif
    fd = NONE;
}
int Socket::receive(void* b, int n, Address& from) {
    for (int tries = 0; fd != NONE && tries < 16; tries++) {
        sockaddr_in a{};
        socklen_t l = sizeof a;
#ifdef _WIN32
        const int r = recvfrom(SOCKET(fd), (char*)b, n, 0, (sockaddr*)&a, &l);
        // Windows reports here that an earlier packet found nobody, or that this one is too long. Neither says anything about the next
        if (r < 0 && (WSAGetLastError() == WSAECONNRESET || WSAGetLastError() == WSAEMSGSIZE)) continue;
#else
        const int r = int(recvfrom(int(fd), b, size_t(n), 0, (sockaddr*)&a, &l));
#endif
        if (r < 0) return -1;
        from = {ntohl(a.sin_addr.s_addr), ntohs(a.sin_port)};
        return r;
    }
    return -1;
}
void Socket::send(const void* b, int n, Address to) {
    if (fd == NONE) return;
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(to.port);
    a.sin_addr.s_addr = htonl(to.ip);
#ifdef _WIN32
    sendto(SOCKET(fd), (const char*)b, n, 0, (const sockaddr*)&a, sizeof a);
#else
    (void)!sendto(int(fd), b, size_t(n), MSG_NOSIGNAL, (const sockaddr*)&a, sizeof a);
#endif
}

// Only addresses that belong to a home. What goes to other homes goes through Far, and only to those who have typed in the code
static bool atHome(uint32_t ip) {
    return ip >> 24 == 10 || ip >> 20 == 0xac1 || ip >> 16 == 0xc0a8 || ip >> 16 == 0xa9fe || ip >> 24 == 127;
}
int networks(Net* out, int most) {
    int n = 0;
    if (loopback) { out[0] = {loopback, 0xffffffff}; return 1; }
    auto add = [&](uint32_t ip, uint32_t mask) { if (n < most && mask && atHome(ip) && ip >> 24 != 127) out[n++] = {ip, mask}; };
#ifdef _WIN32
    if (!ready()) return 0;
    const SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    INTERFACE_INFO all[24];
    DWORD got = 0;
    if (s != INVALID_SOCKET && !WSAIoctl(s, SIO_GET_INTERFACE_LIST, nullptr, 0, all, sizeof all, &got, nullptr, nullptr))
        for (unsigned i = 0; i < got / sizeof *all; i++)
            if (all[i].iiFlags & IFF_UP) add(ntohl(all[i].iiAddress.AddressIn.sin_addr.s_addr), ntohl(all[i].iiNetmask.AddressIn.sin_addr.s_addr));
    if (s != INVALID_SOCKET) closesocket(s);
#else
    ifaddrs* all = nullptr;
    if (getifaddrs(&all)) return 0;
    for (const ifaddrs* i = all; i; i = i->ifa_next)
        if (i->ifa_addr && i->ifa_netmask && i->ifa_addr->sa_family == AF_INET && i->ifa_flags & IFF_UP)
            add(ntohl(((const sockaddr_in*)i->ifa_addr)->sin_addr.s_addr), ntohl(((const sockaddr_in*)i->ifa_netmask)->sin_addr.s_addr));
    freeifaddrs(all);
#endif
    return n;
}
static void nameDevice() {
    if (deviceName[0]) return;
    char t[256] = "";
    if (!ready() || gethostname(t, sizeof t - 1) || !t[0]) snprintf(t, sizeof t, "SOMEBODY");
    snprintf(deviceName, NAME, "%.*s", NAME - 1, t);
}

// ---- Session ----------------------------------------------------------------
Wire Session::head(Type t) {
    Wire w(out, PACKET, false);
    uint32_t magic = 0x4e4c5643;  // "CVLN"
    uint8_t type = t;
    w(magic); w(kind); w(type); w(proto); w(self);
    return w;
}
void Session::post(const Wire& w, Address to) {
    if (!w.ok) return;
    sent += uint64_t(w.size());
    if (!bad.delay && !bad.jitter && bad.loss <= 0) { put(w.start, w.size(), to); return; }
    static std::minstd_rand r(1);
    if (r() % 10000 < unsigned(bad.loss * 10000)) return;
    constexpr int MOST = 512;
    if (!late) late = new Late[MOST];
    if (numLate == MOST) return;
    Late& l = late[numLate++];
    l.due = clock + bad.delay + (bad.jitter ? int64_t(r() % 1000) * bad.jitter / 1000 : 0);
    l.at = to;
    l.n = w.size();
    memcpy(l.b, w.start, size_t(l.n));
}
void Session::flush() {
    for (int i = 0; i < numLate;)
        if (late[i].due <= clock) { put(late[i].b, late[i].n, late[i].at); late[i] = late[--numLate]; } else i++;
}
void Session::ship(const Wire& w, int m) {
    if (!w.ok || !active() || (role == HOST && !machine[m].on)) return;
    const int n = w.size();
    head(GAME);
    post([&] { Wire all(out, PACKET, false); all.p += HEAD + n; return all; }(), machine[m].at);
}
void Session::bye(Address to, Type t, uint8_t reason) { Wire w = head(t); w(reason); post(w, to); }

bool Session::look() {
    leave();
    why = NONE;
    numFound = 0;
    nextAsk = 0;
    asked = sweep = 0;
    self = dice();
    if (!sock.open(0)) return false;
    role = LOOKING;
    return true;
}
bool Session::host() {
    leave();
    why = NONE;
    bool ok = false;
    for (int i = 0; i < PORTS && !ok; i++) ok = sock.open(uint16_t(PORT + i));
    if (!ok) return false;
    nameDevice();
    room = Room();
    room.id = self = dice();
    memcpy(room.name[0], deviceName, NAME);
    mine = 0;
    role = HOST;
    changed();
    return true;
}
void Session::join(const Address& a) {
    if (role != LOOKING) return;
    nameDevice();
    role = JOINING;
    room = Room();
    machine[0] = Machine();
    machine[0].at = a;
    began = clock;
    changed();
}
void Session::leave(Farewell reason) {
    if (role != OFF && role != LOOKING) {
        bad = {};
        for (int k = 0; k < 3; k++)  // in case one gets lost
            for (int m = role == HOST; m < MACHINES; m++) if (role == HOST ? machine[m].on : m == 0) bye(machine[m].at, BYE, HOST_LEFT);
    }
    sock.close();
    far.stop();
    for (Machine& m : machine) m = Machine();
    numLate = 0;
    role = OFF;
    why = reason;
}

void Session::ask() {
    Net net[8];
    const int n = networks(net, 8);
    const Wire w = head(ASK);
    for (int i = 0; i < n; i++)
        for (int k = 0; k < PORTS; k++) post(w, {net[i].ip | ~net[i].mask, uint16_t(PORT + k)});
    if (!loopback) for (int k = 0; k < PORTS; k++) post(w, {0xffffffff, uint16_t(PORT + k)});
    asked++;
}
// Some routers don't pass a call to everyone on. If nobody has answered, each address gets a call of its own, a few at a time
static bool nextOf(int& at, Address& to) {
    Net net[8];
    const int n = networks(net, 8), i = at / 254;
    if (i >= n) return false;
    const uint32_t ip = (net[i].ip & 0xffffff00) | uint32_t(at % 254 + 1);
    at++;
    to = {ip == net[i].ip || net[i].mask < 0xffff0000 ? 0 : ip, PORT};
    return true;
}
void Session::update(int64_t now, bool playing) {
    clock = now;
    flush();
    if (role == OFF) return;
    Address from;
    for (int i = 0; i < 400; i++) {
        const int n = sock.receive(buf, sizeof buf, from);
        if (n < 0) break;
        if (n >= HEAD && n <= PACKET && atHome(from.ip)) take(n, from);
        if (role == OFF) return;
    }
    far.update(now, playing);
    for (int i = 0; i < 400; i++) {
        from.ip = FAR;
        const int n = far.receive(buf, sizeof buf, from.port);
        if (n < 0) break;
        if (n >= HEAD && n <= PACKET) take(n, from);
        if (role == OFF) return;
    }
    if (role == LOOKING && far.state == Far::LINKED) { join({FAR, 1}); return; }
    if (role == LOOKING) {
        if (now >= nextAsk) { nextAsk = now + SEC / 2; ask(); }
        if (!numFound && asked > 4 && !loopback) {
            Address to;
            for (int i = 0; i < 4; i++) {
                if (!nextOf(sweep, to)) { sweep = 0; asked = -20; break; }
                if (to.ip) post(head(ASK), to);
            }
        }
        for (int i = 0; i < numFound;) if (now - found[i].seen > 3 * SEC) { for (int k = i; k + 1 < numFound; k++) found[k] = found[k + 1]; numFound--; } else i++;
        return;
    }
    if (role == JOINING && now - began > 5 * SEC) { leave(NO_ANSWER); return; }
    if (role == GUEST && now - machine[0].heard > 6 * SEC) { leave(LOST); return; }
    if (role == HOST) for (int m = 1; m < MACHINES; m++) if (machine[m].on && now - machine[m].heard > 6 * SEC) drop(m);
    if (now < nextRoom) return;
    nextRoom = now + (playing ? SEC / 3 : SEC / 12);
    if (role == HOST) { for (int m = 1; m < MACHINES; m++) if (machine[m].on) say(m); }
    else {
        Wire w = head(HELLO);
        w.text(deviceName);
        uint8_t n = uint8_t(locals);
        w(n);
        for (int i = 0; i < n; i++) { w(local[i].body); w(local[i].team); w(local[i].ready); w(local[i].extra); }
        post(w, machine[0].at);
    }
}
void Session::roomIo(Wire& w, Room& r) {
    w(r.id); w(r.serial); w(r.match); w(r.seats); w(r.rulesSize);
    if (r.seats > SEATS || r.rulesSize > RULES) { w.ok = false; return; }
    for (int i = 0; i < r.seats; i++) { Seat& s = r.seat[i]; w(s.machine); w(s.local); w(s.is.body); w(s.is.team); w(s.is.ready); w(s.is.extra); w(s.car); if (s.machine >= MACHINES || s.local >= LOCALS) w.ok = false; }
    for (auto& n : r.name) w.text(n);
    w.bytes(r.rules, r.rulesSize);
}
void Session::say(int m) {
    Wire w = head(ROOM);
    uint8_t you = uint8_t(m);
    room.serial++;
    w(you);
    roomIo(w, room);
    post(w, machine[m].at);
}

void Session::take(int n, Address from) {
    Wire w(buf, n, true);
    uint32_t magic, id;
    uint8_t game, type;
    uint16_t version;
    w(magic); w(game); w(type); w(version); w(id);
    if (magic != 0x4e4c5643 || game != kind) return;
    received += uint64_t(n);
    if (type == ASK) {
        if (role != HOST) return;
        Wire o = head(HERE);
        uint8_t people = room.seats, playing = room.match != 0;
        o(people); o(playing); o.text(room.name[0]);
        post(o, from);
        return;
    }
    if (type == HERE) {
        if (role != LOOKING) return;
        Found f;
        w(f.people); w(f.playing); w.text(f.name);
        if (!w.ok) return;
        f.at = from; f.id = id; f.version = version; f.seen = clock;
        int i = 0;
        while (i < numFound && found[i].id != id) i++;
        if (i == int(sizeof found / sizeof *found)) return;
        if (i == numFound) numFound++; else f.at = found[i].at;  // it may answer from more than one address. The first will do
        found[i] = f;
        return;
    }
    if (role == HOST) {
        int m = 1;
        while (m < MACHINES && !(machine[m].on && machine[m].id == id && machine[m].at == from)) m++;
        if (type == HELLO) {
            if (version != proto) { bye(from, NO, OTHER_VERSION); return; }
            char name[NAME];
            uint8_t k = 0;
            Choice c[LOCALS];
            w.text(name); w(k);
            if (k < 1 || k > LOCALS) return;
            for (int i = 0; i < k; i++) { w(c[i].body); w(c[i].team); w(c[i].ready); w(c[i].extra); }
            if (!w.ok) return;
            if (m == MACHINES) {
                for (m = 1; m < MACHINES && machine[m].on;) m++;
                if (m == MACHINES || room.seats >= SEATS) { bye(from, NO, FULL); return; }
                machine[m] = {true, from, id, clock};
                memcpy(room.name[m], name, NAME);
            }
            machine[m].heard = clock;
            place(m, c, k);
        } else if (m < MACHINES) {
            machine[m].heard = clock;
            if (type == BYE) drop(m);
            else if (type == GAME && version == proto && packet) packet(me, m, w);
        }
        return;
    }
    if ((role != GUEST && role != JOINING) || !(from == machine[0].at)) return;
    if (type == NO || type == BYE) {
        uint8_t reason;
        w(reason);
        leave(type == BYE ? HOST_LEFT : reason == FULL ? FULL : OTHER_VERSION);
        return;
    }
    if (version != proto) return;
    if (type == ROOM) {
        uint8_t you;
        Room r;
        w(you);
        roomIo(w, r);
        if (!w.ok || !you || you >= MACHINES || (role == GUEST && (r.id != room.id || int32_t(r.serial - room.serial) <= 0))) return;  // or an old one that took its time
        room = r;
        mine = you;
        role = GUEST;
        machine[0].heard = clock;
        machine[0].id = id;
    } else if (type == GAME && role == GUEST) {
        machine[0].heard = clock;
        if (packet) packet(me, 0, w);
    }
}

// Who sits where. Everyone keeps their seat for as long as they are there
void Session::order() {
    std::stable_sort(room.seat, room.seat + room.seats, [](const Seat& a, const Seat& b) { return a.machine != b.machine ? a.machine < b.machine : a.local < b.local; });
}
void Session::place(int m, const Choice* c, int n) {
    for (int i = 0; i < room.seats;) if (room.seat[i].machine == m && room.seat[i].local >= n) { for (int k = i; k + 1 < room.seats; k++) room.seat[k] = room.seat[k + 1]; room.seats--; changed(); } else i++;
    for (int l = 0; l < n; l++) {
        int i = seatOf(m, l);
        Choice is = c[l];
        const bool fresh = i < 0;
        if (is.team > 1) is.team = fresh ? inTeam(1) < inTeam(0) : room.seat[i].is.team;  // whichever has fewer
        if (fresh) {
            if (room.seats == SEATS) return;
            i = room.seats++;
            room.seat[i] = Seat();
            room.seat[i].machine = uint8_t(m);
            room.seat[i].local = uint8_t(l);
            room.seat[i].is.team = 2;  // in none yet
        }
        Seat& s = room.seat[i];
        if (room.match && s.car >= 0) continue;  // too late to change anything
        if (teamSize && is.team != s.is.team && inTeam(is.team) >= teamSize) is.team = s.is.team < 2 ? s.is.team : 1 - is.team;
        if (fresh || memcmp(&s.is, &is, sizeof is)) changed();
        s.is = is;
        if (fresh) order();
    }
}
void Session::sync() { if (role == HOST) place(0, local, locals); }
void Session::drop(int m) {
    place(m, nullptr, 0);
    machine[m] = Machine();
    room.name[m][0] = 0;
    changed();
}
}  // namespace lan
