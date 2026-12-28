// Playing with other homes, over the internet. The host gets a short code from a small online service (codes/), and whoever types it in
// is brought together with it. After that the packets go straight from one home to the other, and the service sees none of them.
//
// Most routers let that happen once both sides have called out to each other at the same time. libjuice does this (it is known as ICE).
// Where a router does not, the host gets an address at a relay, and the guest sends there. Only the host asks for one, because
// Cloudflare counts what the relay sends to whoever has asked: the few bytes of a guest's buttons, and not the whole match.
//
// To Session, somebody far away is an Address like any other: ip is FAR, and port says which link.
#pragma once
#include "web.h"
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>
struct juice_agent;

namespace lan {
struct Address;
constexpr uint32_t FAR = 0xf0000001;          // an address that no device can have
constexpr int CODE = 5;                       // letters in a code
extern const char LETTERS[21];                // that a code is made of: none that look alike, and none that make words
extern char stunHost[64];                     // tells everybody their address outside
extern uint16_t stunPort;
extern char service[128];                     // where the codes are kept, as https://... Empty: there is no playing with other homes

class Far {
public:
    enum State : uint8_t { OFF, ASKING, OPEN, JOINING, LINKED, FAILED };
    enum Trouble : uint8_t { NONE, NO_SERVICE, NO_CODE, OTHER_VERSION, NO_WAY, BUSY };
    ~Far() { stop(); }
    void open(uint8_t game, uint16_t version);                    // for a host: gets a code
    void join(const char* code, uint8_t game, uint16_t version);  // for a guest. Once it is LINKED, the host is at Address{FAR, 1}
    void stop();
    void update(int64_t now, bool playing);
    void send(const void* b, int n, uint16_t link);
    int receive(void* b, int n, uint16_t& link);                  // -1: nothing there
    State state = OFF;
    Trouble trouble = NONE;
    char code[CODE + 1] = "";
    int links() const { int n = 0; for (const Link& l : link) n += l.agent != nullptr; return n; }
    bool relayed(uint16_t k) const;           // for tests and the frame counter
    bool onlyRelay = false;                   // for tests: as if no router let anything through
private:
    static constexpr int LINKS = 8;           // the first is not used
    static constexpr int64_t SEC = 1000000000;
    struct Link {
        Far* far = nullptr;
        juice_agent* agent = nullptr;
        int id = 0;                           // that the service knows it by
        std::atomic<bool> gathered{false}, up{false}, failed{false};
        std::atomic<bool> heard{false};
        int64_t began = 0, last = 0;
        bool told = false;                    // the other side has our description
    } link[LINKS];
    struct Packet { uint16_t link; std::vector<char> b; };
    std::mutex lock;
    std::deque<Packet> in;
    std::shared_ptr<web::Answer> asked;
    uint8_t game = 0;
    uint16_t version = 0;
    bool host = false;
    std::string key, turnHost, turnUser, turnPass;
    int turnPort = 0;
    int64_t next = 0, began = 0, clock = 0;
    int missed = 0, step = 0;
    std::vector<int> refused;                 // guests that there is no room for
    void ask(const char* what, const std::string& body);
    void fail(Trouble t);
    bool start(Link& l);
    void close(Link& l);
    std::string describe(Link& l);
    void hostHears(const std::string& text);
    void guestHears(const std::string& text);
};
}  // namespace lan
