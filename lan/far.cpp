#include "far.h"
#include "lan.h"
#include "third_party/libjuice/include/juice/juice.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <sstream>
#ifndef CODES_URL
#define CODES_URL ""
#endif

namespace lan {
const char LETTERS[21] = "BCDFGHJKLMNPQRSTVWXZ";
char service[128] = CODES_URL, stunHost[64] = "stun.cloudflare.com";
uint16_t stunPort = 3478;

// A description of how to reach one side is several lines. On its way it is one word
static std::string line(std::string s) {
    std::string o;
    for (char c : s) if (c == '\n') o += '|'; else if (c == ' ') o += '~'; else if (c != '\r') o += c;
    return o;
}
static std::string lines(const std::string& s) {
    std::string o;
    for (char c : s) if (c == '|') o += "\r\n"; else o += c == '~' ? ' ' : c;
    return o;
}

void Far::ask(const char* what, const std::string& body) { asked = web::post(std::string(service) + "/v1/" + what, body); }
void Far::fail(Trouble t) {
    stop();
    state = FAILED;
    trouble = t;
}
void Far::open(uint8_t g, uint16_t v) {
    stop();
    if (!service[0]) { fail(NO_SERVICE); return; }
    game = g; version = v; host = true;
    state = ASKING;
    next = 0;
}
void Far::join(const char* c, uint8_t g, uint16_t v) {
    stop();
    if (!service[0]) { fail(NO_SERVICE); return; }
    game = g; version = v; host = false;
    snprintf(code, sizeof code, "%s", c);
    state = JOINING;
    step = 0;
    next = 0;
    began = clock;
}
void Far::stop() {
    if (host && state == OPEN && service[0]) web::post(std::string(service) + "/v1/close", std::string(code) + " " + key + "\n");
    for (Link& l : link) close(l);
    asked.reset();
    in.clear();
    refused.clear();
    state = OFF;
    trouble = NONE;
    code[0] = 0;
    missed = 0;
    turnHost.clear();
    host = false;
}

bool Far::start(Link& l) {
    juice_set_log_level(JUICE_LOG_LEVEL_NONE);
    l.far = this;
    l.gathered = l.up = l.failed = l.heard = false;
    l.told = false;
    l.began = l.last = clock;
    juice_config_t c{};
    c.concurrency_mode = JUICE_CONCURRENCY_MODE_POLL;
    c.stun_server_host = stunHost;
    c.stun_server_port = stunPort;
    juice_turn_server_t t{};
    if (!turnHost.empty()) {
        t.host = turnHost.c_str(); t.username = turnUser.c_str(); t.password = turnPass.c_str(); t.port = uint16_t(turnPort);
        c.turn_servers = &t;
        c.turn_servers_count = 1;
    }
    c.user_ptr = &l;
    // All of these come from another thread
    c.cb_state_changed = [](juice_agent_t*, juice_state_t s, void* p) {
        Link& l = *static_cast<Link*>(p);
        l.up = s == JUICE_STATE_CONNECTED || s == JUICE_STATE_COMPLETED;
        if (s == JUICE_STATE_FAILED) l.failed = true;
    };
    c.cb_gathering_done = [](juice_agent_t*, void* p) { static_cast<Link*>(p)->gathered = true; };
    c.cb_recv = [](juice_agent_t*, const char* b, size_t n, void* p) {
        Link& l = *static_cast<Link*>(p);
        l.heard = true;
        std::lock_guard<std::mutex> hold(l.far->lock);
        if (l.far->in.size() < 256) l.far->in.push_back({uint16_t(&l - l.far->link), std::vector<char>(b, b + n)});
    };
    l.agent = juice_create(&c);
    return l.agent;
}
void Far::close(Link& l) {
    if (l.agent) juice_destroy(l.agent);  // no more calls after this
    l.agent = nullptr;
    l.id = 0;
    std::lock_guard<std::mutex> hold(lock);
    in.erase(std::remove_if(in.begin(), in.end(), [&](const Packet& p) { return p.link == &l - link; }), in.end());
}
std::string Far::describe(Link& l) {
    char b[JUICE_MAX_SDP_STRING_LEN] = "";
    juice_get_local_description(l.agent, b, sizeof b);
    std::istringstream all(b);
    std::string o, one;
    while (std::getline(all, one)) if (!onlyRelay || one.find("candidate") == std::string::npos || one.find("relay") != std::string::npos) o += one + "\n";
    return line(o);
}
bool Far::relayed(uint16_t k) const {
    char a[JUICE_MAX_CANDIDATE_SDP_STRING_LEN] = "", b[JUICE_MAX_CANDIDATE_SDP_STRING_LEN] = "";
    if (k >= LINKS || !link[k].agent || juice_get_selected_candidates(link[k].agent, a, sizeof a, b, sizeof b)) return false;
    return strstr(a, "typ relay") || strstr(b, "typ relay");
}
void Far::send(const void* b, int n, uint16_t k) { if (k < LINKS && link[k].agent && link[k].up) juice_send_diffserv(link[k].agent, (const char*)b, size_t(n), 0xb8 >> 2); }
int Far::receive(void* b, int n, uint16_t& k) {
    std::lock_guard<std::mutex> hold(lock);
    if (in.empty()) return -1;
    const Packet& p = in.front();
    const int got = std::min(n, int(p.b.size()));
    memcpy(b, p.b.data(), size_t(got));
    k = p.link;
    in.pop_front();
    return got;
}

// The guests that want in
void Far::hostHears(const std::string& text) {
    std::istringstream all(text);
    std::string one;
    while (std::getline(all, one)) {
        std::istringstream w(one);
        std::string what;
        w >> what;
        if (what == "code") { w >> one >> key; snprintf(code, sizeof code, "%s", one.c_str()); state = OPEN; }
        else if (what == "turn") w >> turnHost >> turnPort >> turnUser >> turnPass;
        else if (what == "guest") {
            int id = 0;
            std::string offer;
            w >> id >> offer;
            if (id <= 0 || offer.empty() || std::any_of(link, link + LINKS, [&](const Link& l) { return l.agent && l.id == id; })) continue;
            Link* free = std::find_if(link + 1, link + LINKS, [](const Link& l) { return !l.agent; });
            if (free == link + LINKS || !start(*free)) { refused.push_back(id); continue; }
            free->id = id;
            if (juice_set_remote_description(free->agent, lines(offer).c_str())) { close(*free); refused.push_back(id); continue; }
            juice_set_remote_gathering_done(free->agent);
            juice_gather_candidates(free->agent);
        }
    }
}
void Far::guestHears(const std::string& text) {
    std::istringstream all(text);
    std::string one;
    while (std::getline(all, one)) {
        std::istringstream w(one);
        std::string what;
        w >> what;
        if (what == "id") {
            w >> link[1].id >> key;
            const int id = link[1].id;
            if (!start(link[1])) { fail(NO_WAY); return; }
            link[1].id = id;
            juice_gather_candidates(link[1].agent);
            step = 1;
        } else if (what == "ok") step = 2;
        else if (what == "full") { fail(BUSY); return; }
        else if (what == "answer" && step == 2) {
            w >> one;
            if (juice_set_remote_description(link[1].agent, lines(one).c_str())) { fail(NO_WAY); return; }
            juice_set_remote_gathering_done(link[1].agent);
            step = 3;
        }
    }
}

void Far::update(int64_t now, bool playing) {
    clock = now;
    if (state == OFF || state == FAILED) return;
    if (asked && asked->here) {
        const auto a = asked;
        asked.reset();
        if (a->status == 200) { missed = 0; if (host) hostHears(a->text); else guestHears(a->text); }
        else if (a->status == 404 && (!host || state == OPEN)) {
            // No such code. A host whose code has been forgotten asks for a new one
            if (!host) { fail(NO_CODE); return; }
            state = ASKING;
            code[0] = 0;
        } else if (a->status == 409) { fail(OTHER_VERSION); return; }
        else if (a->status == 429) { if (!host || state == ASKING) { fail(BUSY); return; } }
        else if (++missed > 3 && state != OPEN) { fail(NO_SERVICE); return; }
    }
    if (state == FAILED || state == OFF) return;
    for (Link& l : link) {
        if (!l.agent) continue;
        if (l.heard.exchange(false)) l.last = now;
        if (host && (l.failed || now - l.last > 45 * SEC)) close(l);  // Session has given them up long before
    }
    const std::string who = std::string(code) + " " + key;
    // Asking a server for our address outside takes a moment, and forever if nothing comes through. So whatever is known by then will do
    const auto ready = [&](const Link& l) { return l.gathered || now - l.began > 4 * SEC; };
    if (host) {
        if (asked || now < next) return;
        if (state == ASKING) { next = now + 2 * SEC; ask("open", std::to_string(game) + " " + std::to_string(version) + "\n"); return; }
        std::string body = who + "\n";
        for (Link& l : link) if (l.agent && !l.told && ready(l)) { l.told = true; body += "answer " + std::to_string(l.id) + " " + describe(l) + "\n"; }
        for (int id : refused) body += "full " + std::to_string(id) + "\n";
        refused.clear();
        next = now + (playing ? 4 : 1) * SEC;
        for (const Link& l : link) if (l.agent && !l.told) next = now + SEC / 4;
        ask("poll", body);
        return;
    }
    if (state == LINKED) return;
    if (link[1].agent && link[1].up) { state = LINKED; return; }
    if (link[1].agent && link[1].failed) { fail(NO_WAY); return; }
    if (now - began > 40 * SEC) { fail(NO_WAY); return; }
    if (asked || now < next) return;
    next = now + SEC / 2;
    if (step == 0) ask("join", std::string(code) + " " + std::to_string(game) + " " + std::to_string(version) + "\n");
    else if (step == 1 && ready(link[1])) ask("offer", who + " " + std::to_string(link[1].id) + "\n" + describe(link[1]) + "\n");
    else if (step == 2) ask("answer", who + " " + std::to_string(link[1].id) + "\n");
}
}  // namespace lan
