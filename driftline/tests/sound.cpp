// Writes the music and every effect to WAV files, to listen to and to measure.
#include "../src/audio.h"
#include "../src/songs.h"
#include <cstdio>
#include <cstring>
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
    std::vector<float> all;
    float quiet = 9, loud = 0;
    for (int s = 0; s < NUM_SONGS; s++) {  // each from the start to the last lap, with a boost on the way
        const Song& o = SONGS[s];
        auto fit = [&](const char* p, size_t n) { if (p && strlen(p) != n) printf("FAIL %s: %s\n", o.name, p); };
        for (int i = 0; i < 4; i++) { fit(o.chords[i], i == 1 ? 8 : 16); fit(o.verse[i], 32); fit(o.hook[i], 32); fit(o.bridge[i], 32); fit(o.solo[i], 32); }
        for (int i = 0; i < 2; i++) { fit(o.walk[i], 32); fit(o.comp[i], 32); fit(o.build[i], 32); }
        audio::Score c;
        c.song = s;
        a.clear();
        audio::score(c); go(1);
        a.clear();
        const clock_t t = clock();
        c.racing = 1; audio::score(c); go(40);
        c.heat = 1; audio::score(c); go(3); c.heat = 0; c.front = 1; audio::score(c); go(12); c.urgent = 1; audio::score(c); go(15);
        const float cost = float(clock() - t) / CLOCKS_PER_SEC / 70 * 100;
        level(SONGS[s].name);
        float sum = 0; for (float x : a) sum += x * x;
        quiet = fminf(quiet, sqrtf(sum / a.size())); loud = fmaxf(loud, sqrtf(sum / a.size()));
        if (cost > 3) printf("FAIL costs %.1f%% of one core\n", cost);
        all.insert(all.end(), a.begin(), a.end());
    }
    printf("%s the loudest song is %.1f times the quietest\n", loud > quiet * 1.6f ? "FAIL" : "ok  ", loud / quiet);
    a.clear(); all.swap(a);
    wav("/tmp/shots/music.wav", a);
}
