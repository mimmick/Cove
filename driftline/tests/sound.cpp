// Writes the music and every effect to WAV files, to listen to and to measure.
#include "../src/audio.h"
#include <cstdio>
#include <ctime>
#include <vector>
static void wav(const char* f, const std::vector<float>& a) {
    FILE* o = fopen(f, "wb");
    const uint32_t n = uint32_t(a.size() * 2), h[11] = {0x46464952, 36 + n, 0x45564157, 0x20746d66, 16, 0x10001, 48000, 96000, 0x100002, 0x61746164, n};
    fwrite(h, 4, 11, o);
    for (float x : a) { const int16_t s = int16_t(clampf(x, -1, 1) * 32767); fwrite(&s, 2, 1, o); }
    fclose(o);
}
int main() {
    std::vector<float> a;
    auto go = [&](float sec) { const size_t at = a.size(), n = size_t(sec * 48000); a.resize(at + n); for (size_t i = 0; i < n; i += 256) audio::render(&a[at + i], int(n - i < 256 ? n - i : 256), 48000); };
    auto level = [&](const char* what) {
        float peak = 0, sum = 0; bool bad = false;
        for (float x : a) { peak = fmaxf(peak, fabsf(x)); sum += x * x; bad |= !(x == x); }
        printf("%s %-14s peak %.2f  rms %.3f\n", bad || peak > 1 || peak < .02f ? "FAIL" : "ok  ", what, peak, sqrtf(sum / a.size()));
    };
    audio::volumes({.8f, .55f, 1, 0});
    for (int s = 0; s < SFX_TOTAL; s++) { a.clear(); audio::play(Sfx(s)); go(.6f); char n[20]; snprintf(n, sizeof n, "effect %d", s); level(n); go(1); }
    a.clear();
    for (int s = 0; s < SFX_TOTAL; s++) { audio::play(Sfx(s)); go(1.1f); }
    wav("/tmp/shots/effects.wav", a);
    audio::volumes({.8f, .55f, 1, .65f});
    a.clear(); audio::score(0, 0, 0, 0, 0); go(20); level("menu music");
    const clock_t t = clock();
    audio::score(3, 1, 1, 0, 0); audio::engine({.7f, 1, 0, 0, 0, 0, true}); go(24);
    audio::engine({.8f, 1, 0, 1, 0, 2, true}); go(2); audio::play(SFX_KICK); audio::engine({1, 1, 1, 0, 0, 0, true}); go(3); audio::engine({1, 1, 1, 0, 1, 0, true}); go(2); audio::engine({.8f, 1, 0, 0, 0, 0, true});
    audio::play(SFX_FINAL); audio::score(3, 1, 1, 1, 0); go(16);
    printf("ok   costs %.1f%% of one core here\n", double(clock() - t) / CLOCKS_PER_SEC / 47 * 100);
    level("race music");
    wav("/tmp/shots/music.wav", a);
}
