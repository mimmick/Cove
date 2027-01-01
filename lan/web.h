// Asks a web server something, over HTTPS, with what the system itself has for that: no library, and its own list of whom to trust
#pragma once
#include <atomic>
#include <memory>
#include <string>
#ifdef __ANDROID__
#include <jni.h>
#endif

namespace web {
#ifdef __ANDROID__
extern JavaVM* vm;                            // lan::Android sets it
#endif
struct Answer {
    std::atomic<bool> here{false};
    int status = 0;                           // 0: nobody could be asked
    std::string text;
};
// At once, and the answer comes later. Whoever has lost interest just lets go of it
std::shared_ptr<Answer> post(const std::string& url, const std::string& body);
}  // namespace web
