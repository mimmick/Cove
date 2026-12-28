#include "web.h"
#include <thread>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#elif !defined(__ANDROID__)
#include <cstdlib>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace web {
static constexpr size_t MOST = 65536;         // no answer is longer than that

#ifdef _WIN32
static int ask(const std::string& url, const std::string& body, std::string& out) {
    const std::wstring wide(url.begin(), url.end());
    wchar_t host[256], path[1024];
    URL_COMPONENTS u{};
    u.dwStructSize = sizeof u;
    u.lpszHostName = host; u.dwHostNameLength = 256;
    u.lpszUrlPath = path; u.dwUrlPathLength = 1024;
    if (!WinHttpCrackUrl(wide.c_str(), 0, 0, &u)) return 0;
    struct Handle { HINTERNET h; ~Handle() { if (h) WinHttpCloseHandle(h); } };
    Handle s{WinHttpOpen(L"Cove games", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0)};
    if (!s.h) return 0;
    WinHttpSetTimeouts(s.h, 6000, 6000, 6000, 8000);
    Handle c{WinHttpConnect(s.h, host, u.nPort, 0)};
    if (!c.h) return 0;
    Handle r{WinHttpOpenRequest(c.h, L"POST", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)};
    if (!r.h || !WinHttpSendRequest(r.h, L"Content-Type: text/plain\r\n", DWORD(-1), (void*)body.data(), DWORD(body.size()), DWORD(body.size()), 0) || !WinHttpReceiveResponse(r.h, nullptr)) return 0;
    DWORD status = 0, n = sizeof status;
    WinHttpQueryHeaders(r.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &n, nullptr);
    char b[4096];
    while (out.size() < MOST && WinHttpReadData(r.h, b, sizeof b, &n) && n) out.append(b, n);
    return int(status);
}
#elif defined(__ANDROID__)
JavaVM* vm = nullptr;
static int askJava(JNIEnv* e, const std::string& url, const std::string& body, std::string& out) {
    auto bad = [&] { if (!e->ExceptionCheck()) return false; e->ExceptionClear(); return true; };
    jclass U = e->FindClass("java/net/URL"), C = e->FindClass("java/net/HttpURLConnection"), O = e->FindClass("java/io/OutputStream"), I = e->FindClass("java/io/InputStream");
    if (bad()) return 0;
    jobject u = e->NewObject(U, e->GetMethodID(U, "<init>", "(Ljava/lang/String;)V"), e->NewStringUTF(url.c_str()));
    if (bad()) return 0;
    jobject c = e->CallObjectMethod(u, e->GetMethodID(U, "openConnection", "()Ljava/net/URLConnection;"));
    if (bad() || !c) return 0;
    e->CallVoidMethod(c, e->GetMethodID(C, "setConnectTimeout", "(I)V"), 6000);
    e->CallVoidMethod(c, e->GetMethodID(C, "setReadTimeout", "(I)V"), 8000);
    e->CallVoidMethod(c, e->GetMethodID(C, "setRequestMethod", "(Ljava/lang/String;)V"), e->NewStringUTF("POST"));
    e->CallVoidMethod(c, e->GetMethodID(C, "setRequestProperty", "(Ljava/lang/String;Ljava/lang/String;)V"), e->NewStringUTF("Content-Type"), e->NewStringUTF("text/plain"));
    e->CallVoidMethod(c, e->GetMethodID(C, "setDoOutput", "(Z)V"), JNI_TRUE);
    if (bad()) return 0;
    jobject o = e->CallObjectMethod(c, e->GetMethodID(C, "getOutputStream", "()Ljava/io/OutputStream;"));
    if (bad() || !o) return 0;
    jbyteArray b = e->NewByteArray(jsize(body.size()));
    e->SetByteArrayRegion(b, 0, jsize(body.size()), (const jbyte*)body.data());
    e->CallVoidMethod(o, e->GetMethodID(O, "write", "([B)V"), b);
    if (bad()) return 0;
    e->CallVoidMethod(o, e->GetMethodID(O, "close", "()V"));
    if (bad()) return 0;
    const int status = e->CallIntMethod(c, e->GetMethodID(C, "getResponseCode", "()I"));
    if (bad()) return 0;
    if (status == 200) {
        jobject i = e->CallObjectMethod(c, e->GetMethodID(C, "getInputStream", "()Ljava/io/InputStream;"));
        if (bad() || !i) return 0;
        jbyteArray part = e->NewByteArray(4096);
        const jmethodID read = e->GetMethodID(I, "read", "([B)I");
        while (out.size() < MOST) {
            const int n = e->CallIntMethod(i, read, part);
            if (bad()) return 0;
            if (n < 0) break;
            const size_t at = out.size();
            out.resize(at + size_t(n));
            e->GetByteArrayRegion(part, 0, n, (jbyte*)&out[at]);
        }
    }
    e->CallVoidMethod(c, e->GetMethodID(C, "disconnect", "()V"));
    bad();
    return status;
}
static int ask(const std::string& url, const std::string& body, std::string& out) {
    JNIEnv* e = nullptr;
    if (!vm || vm->AttachCurrentThread(&e, nullptr) != JNI_OK) return 0;
    int status = 0;
    if (!e->PushLocalFrame(32)) { status = askJava(e, url, body, out); e->PopLocalFrame(nullptr); } else e->ExceptionClear();
    vm->DetachCurrentThread();
    return status;
}
#else
// The curl program, which any Linux has. The status comes on the last line
static int ask(const std::string& url, const std::string& body, std::string& out) {
    int to[2], from[2];
    if (pipe(to)) return 0;
    if (pipe(from)) { close(to[0]); close(to[1]); return 0; }
    const pid_t p = fork();
    if (!p) {
        dup2(to[0], 0); dup2(from[1], 1);
        for (int f : {to[0], to[1], from[0], from[1]}) close(f);
        execlp("curl", "curl", "-s", "--connect-timeout", "6", "-m", "10", "-H", "Content-Type: text/plain", "--data-binary", "@-", "-w", "\n%{http_code}", "--", url.c_str(), nullptr);
        _exit(1);
    }
    close(to[0]); close(from[1]);
    if (p > 0) (void)!write(to[1], body.data(), body.size());
    close(to[1]);
    char b[4096];
    for (ssize_t n; p > 0 && out.size() < MOST && (n = read(from[0], b, sizeof b)) > 0;) out.append(b, size_t(n));
    close(from[0]);
    if (p < 0) return 0;
    waitpid(p, nullptr, 0);
    const size_t line = out.rfind('\n');
    if (line == std::string::npos) return 0;
    const int status = atoi(out.c_str() + line);
    out.resize(line);
    return status;
}
#endif

std::shared_ptr<Answer> post(const std::string& url, const std::string& body) {
    auto a = std::make_shared<Answer>();
    std::thread([a, url, body] { a->status = ask(url, body, a->text); a->here = true; }).detach();
    return a;
}
}  // namespace web
