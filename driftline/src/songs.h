// The songs, one to a track and two for the menus: chords, rhythms and tunes as text. See Music in audio.cpp for how to read them.
#pragma once
#include <stdint.h>
// Drums. x is a hit, o a soft one, O an open cymbal. A pattern is one bar or two
struct Groove { const char *kick, *snare, *hat, *perc; };
enum { HOUSE, DISCO, BREAK, BIGBEAT, DNB, SWING, STOMP, LATIN, AMEN, ROCK, GALLOP, FACTORY, CLOCK, NUM_GROOVES };
static constexpr Groove GROOVES[NUM_GROOVES] = {
    {"x...x...x...x...", "....x.......x..o", "o.Ooo.Ooo.Ooo.Oo", "...x..x....x..x."},
    {"x...x...x...x..x", "....x..o.o..x..o", "xoOoxoOoxoOoxoOo", "..x...x...x..x.x"},
    {"x.x.......x..x..", "....x..o.o..x..o", "x.x.x.x.x.x.x.O.", "...x..x.....x..x"},
    {"x..x..x...x.....x..x....x.x...x.", "....x.......x...", "x.x.x.O.x.x.x.O.", "..x....x..x...x."},
    {"x.........x.....x..x......x.....", "....x..o.o..x..o", "x.x.x.x.x.x.x.xo", "......x.......x."},
    {"x...x...x...x...", "....x.......x...", "x...x.O.x...x.O.", "......o.......o."},
    {"x.....x...x.....x..x..x...x.x...", "........x......o", "x.x.x.xxx.x.x.O.", "x...x..x..x.x..x"},
    {"x..x..x.x..x..x.", "....x..o....x.oo", "x.xxx.xxx.xxx.Ox", "x..x..x...x.x..."},
    {"x.x.......xx....x.x.......x..x..", "....x..o.o..x..o....x..o.o....x.", "x.x.x.x.x.x.x.x.", "..x..x..x..x..x."},
    {"x.....x.x.x.....x.....x.x.x...x.", "....x.......x...", "x.x.x.x.x.x.x.O.", "..............x."},
    {"x.oox.oox.oox.oo", "....x.......x...", "x.x.x.O.x.x.x.O.", "......x.......x."},
    {"x...x...x...x.x.", "....x.......x...", "..O...O...O...Oo", "x..x..x..x..x.x."},
    {"x.......x.....x.x.......x...x...", "....x.......x...", "x.o.x.o.x.o.x.o.", "x...o...x...o.x."},
};
struct Song {
    const char* name;
    uint8_t bpm, swing, by;     // how much of a pair of eighths (by 8) or sixteenths (by 16) the first of them takes, in percent
    int8_t key;                 // semitones from A
    uint8_t scale, keys, lead, bass, kit;
    uint8_t groove[2];          // in the verse, and in the chorus and the solo
    const char* chords[4];      // verse, build-up (four bars), chorus and break (eight): how far the root is above the key (b is 11), and the kind of chord
    const char* walk[2];        // the bass over two bars, verse and chorus, by steps of the chord. n leads into the next one from just below
    const char* comp[2];        // and when the chords are played. X lets them ring
    // Two bars a line. 1 to 7, a to g and A to G are the steps of the scale over three octaves, n and N just below a and A, x and X
    // just below 5 and e, - holds, . rests. No text: the line before the last one again
    const char *verse[4], *build[2], *hook[4], *bridge[4], *solo[4];
};
static constexpr Song SONGS[] = {
    // The menus: a late night on the way to the grid
    {"Idle Animation", 112, 56, 16, 3, 1, 0, 0, 1, 1, {DISCO, HOUSE},
     {"0m0m5m5m8M8Ma7a7", "5m7m8Ma7", "8Ma77m0m8Ma70m0m", "5m5m8M8M0m0m7x7x"},
     {"r..r..8.r.7.5...r..r..8.5.7.8.n.", "r.8.r.8.r.8.r.8.r.8.r.8.r.8.7.n."}, {"..x..x....x...x...x..x..X-......", "x..x..x...x..x..x..x..x...X-...."},
     {"e...d.c.d...a.......c.d.e.......", "f...e.d.f...A.......g.f.d.......", "e...d.c.f...c.......c.d.f.......", "d...e.g...d.b...d.e.g...d......."},
     {"d---f---A---f---e---g---B---g---", "f---A---C---A---B-B-D-D-DDDD...."},
     {"A..g..A.e-..c...d..e..g.d-......", "B..A..g.e-..b...e..d..c.a-......", nullptr, "A..g..A.C-..A...g..e..d.e-......"},
     {"A-------f---d---f-----------e---", "A-------e---c---f-----------e---", "e-------c---a---c-----------d---", "b-------e---N---B---------------"},
     {"a.c.d.e.g.e.d.c.d.c.a.7.a.......", "d.f.A.f.d.f.g.A.C.A.g.f.d.......", "c.f.A.C.A.f.e.c.f.g.A.C.A.......", "B.g.d.g.B.D.B.g.A.g.e.d.b......."}},
    {"High Score Lounge", 120, 63, 8, -2, 6, 2, 1, 0, 0, {SWING, SWING},
     {"0M972m770M972m77", "2m2m7777", "5M4m2m775M4m2m77", "9m9m5M5M2m2m7777"},
     {"r...5.8...r.3.5.r...5.8...7.5.n.", "r.r.8.5.r.r.8.5.r.r.8.5.7.5.3.n."}, {"..x...x.......x...x...x...X-....", "x.....x...x.....x.....x...X-...."},
     {"e...c.e.f...e...c...c.b.c.......", "f...d.f.A...f...d...b.d.f.......", "g...e.g.A...g...e...c.e.g.......", "A...f.A.C...B...g...f.d.b......."},
     {"d.f.d.f.A...f...d.f.A.f.D.......", "g.B.g.B.D...B...g.B.D.B.F......."},
     {"A.g.e.A...e...g.e.d.g...b.......", "f.e.d.f...A...g.f.d.f...b.......", "C.B.A.C...A...g.B.g.B...e.......", "A.g.f.A...D...B.g.f.d.b........."},
     {"c-------e---f---A-----------g---", "A-------e---c---f-----------e---", "d-------f---A---C-----------A---", "B-------g---f---d---------------"},
     {"a.c.e.g.f.e.c.e.c.b.a.b.c.......", "d.f.A.C.B.A.f.d.f.d.b.d.f.......", "e.g.A.C.B.A.g.e.c.e.g.f.e.......", "A.f.d.f.A.C.A.f.g.f.d.b.d......."}},

    // Bitstream Speedway: a stadium full of light, and one long drift after another. French house with a rubber bass
    {"Drift Theory", 126, 56, 16, 0, 1, 0, 0, 1, 1, {DISCO, HOUSE},
     {"0m0m57570m0m577x", "5m7m8Ma7", "8Ma77m0m8Ma77m0m", "5m5m0m0m8M8M7x7x"},
     {"r..r..8.r.r8..7.r..r..8.5.7.8.n.", "r.8r.r8.r.8r.r8.r.8r.r8.r.8r.7n."}, {"...x..x....x..x....x..x...X-....", "x..x..x...x..x..x..x..x...x.x.x."},
     {"..a.a.7.a...c.a.......5.7.a.....", "..d.d.c.d...e.d.......c.a.7-a...", nullptr, "..d.d.c.d...e.d...e-d.b.d.b.n..."},
     {"a---..a.d-..f-..b---..b.e-..g-..", "c---..c.f-..A-..d.d.g.g.BBBB...."},
     {"e..d..c.e-..A...g..e..d.b-......", "e..d..b.e-..g...e..d..c.a-......", nullptr, "B..A..g.e-..g...A..g..e.A-......"},
     {"A-----g-f-------A-----g-f---d---", "e-----------d---c-------a-------", "c-----d-e-------A-----g-e-------", "b-------e-------N-----------e---"},
     {"e.e.dcacd.c.a...cdXe.d.c.a.7-a..", "d.d.Xeged.c.a...c.d.e.g.A.g.e.d.", "A..g..e.g..e..d.e..d..c.d-c-a...", "AAgeAAgegedcedcaN.B.N.e.d.b.n..."}},
    // Prism Harbor: water. Bells over a rolling, bubbling bass
    {"Slipwater", 124, 58, 16, -4, 6, 0, 5, 1, 1, {LATIN, HOUSE},
     {"5M4m9m9m5M4m2m7o", "2m4m5M7o", "5M7o4m9m5M7o0M0M", "9m9m5M5M2m2m7o7o"},
     {"r.r8..r.5.8...7.r.r8..r.5.7.5.n.", "r.8.r.85r.8.r.8.r.8.r.85r.8.7.n."}, {"x..x...x..x..x..x..x...x..X-....", "x.....x...x.....x.....x...X-...."},
     {"c.e.f...e.c.....b.c.e...c.b.....", "a.b.c...b.a.....f.e.c...e-......", nullptr, "d.f.A...f.d.....d.e.g...A-g-...."},
     {"d.f.....d.f.A...e.g.....e.g.B...", "f.A.....f.A.C...g.B.g.B.DDDD...."},
     {"A..A..g.e-..f...g..g..e.d-......", "g..g..e.c-..b...e..e..g.A-......", "A..A..g.e-..A...B..B..A.g-......", "e..e..f.g-..A...C..B..A.g-e-...."},
     {"c-------e---c---f-----------e---", "a-------c---e---f-----------e---", "d-------f---d---A-----------f---", "g-------B---g---D---------------"},
     {"c.f.A.f.c.f.A.C.B.g.e.g.B.g.e.b.", "a.c.e.A.g.f.e.f.A.C.A.f.e.c.e...", "A.f.c.f.A.C.E.C.B.g.b.e.g.A.B...", "D.C.A.f.d.f.A.D.C.B.g.d.g-B-D---"}},
    // Relay Canyon: a chase across the desert. Surf guitar over a breakbeat
    {"Dust Protocol", 142, 55, 16, 2, 5, 3, 3, 2, 3, {ROCK, BREAK},
     {"07071M1M07071Mam", "1M1Mamam", "5m5m07071Mam0707", "5m5m1M1Mamam0707"},
     {"r.rr..r.r.rr..5.r.rr..r.7.5.r.n.", "r.8.r.8.r.8.r.8.r.8.r.8.7.5.r.n."}, {"X---....x..x....X---....x..x.x..", "x..x..x.x..x..x.x..x..x.X-......"},
     {"a.a.b.c...c.b.a.b...c.b.a.......", "d.d.f...d.b...a.b.d...b.a.......", nullptr, "d.d.f...d.b...d.g.f.d...b-......"},
     {"b.b.d.d.b.b.f.f.b.b.d.d.f.f.A.A.", "d.d.g.g.d.d.B.B.g.g.B.B.DDDD...."},
     {"A-..g.f-..g.A-..f.......d.e.f...", "e-..d.c-..d.e-..c.......c.d.e...", "f-..e.d-..e.f-..d.g-..f.d-..b...", "c-..d.e-..f.e-..c...b...a......."},
     {"A-------f---d---f-----------d---", "f-------d---b---d-----------f---", "g-------d---B---g-----------f---", "e-------c---e---a---------------"},
     {"a.b.c.d.e.f.e.d.c.d.e.f.g.A.g.e.", "f.d.b.d.f.A.B.A.f.g.f.d.b.a.b...", "A.g.f.e.f.e.d.c.d.c.b.a.b.c.d.e.", "d.f.A.f.d.f.B.f.g.B.D.B.g.f.d.b."}},
    // Skyline Exchange: rush hour in a city that never slows down. Electro swing with a brass section
    {"Rush Hour Rag", 134, 65, 8, 5, 1, 0, 4, 1, 1, {SWING, HOUSE},
     {"0m0m5m0m0m0m8M7x", "5m5m7x7x", "0m8M3Ma70m8M7x0m", "8M8M0m0m5m5m7x7x"},
     {"r...8...5...8...r...8...5.7.8.n.", "r...8...r...8...r...8...5.7.8.n."}, {"....x.......x.......x.......x.x.", "....x.......x.......x.......x.x."},
     {"e...e.d.c.a...c.e.....d.c.......", "f...f.e.d.a...d.c.....a.c.......", nullptr, "c...c.d.e.f...e.N.....b.e......."},
     {"d...f...d...A...d.f.A.f.d.f.A...", "e...N...e...B...e.N.B.N.e.N.B..."},
     {"A...e.g...e.d...c...a.c.d.c.....", "g...e.g...e.d...b...7.b.d.......", "A...e.g...e.A...C...A.C.A.......", "B...N.B...N.e...A.e.c.e.A......."},
     {"c-------f---e---c-----------a---", "e-------A---g---e-----------c---", "d-------A---f---d-----------f---", "N-------B---N---e---------------"},
     {"a.c.e.A.g.e.c.e.d.X.e.c.a.7.a...", "d.f.A.f.d.c.a.c.e.c.a.c.e.g.A...", "A.g.e.g.A.C.A.g.e.X.d.c.a.c.d...", "C.A.f.c.f.A.C.A.B.N.e.N.B.D.B..."}},

    // Voltage Foundry: presses, belts and sparks. A riff that stamps like the machines
    {"Pressure Drop", 128, 54, 16, -3, 1, 3, 3, 2, 2, {FACTORY, BIGBEAT},
     {"0m0m8Ma70m0m3Ma7", "8M8Ma7a7", "0m8M3Ma70m8M5m7x", "0m0m8M8M5m5m7x7x"},
     {"r.r...7.r.r...3.r.r...7.5.7.8.n.", "r.rr.r8.r.rr.r8.r.rr.r8.7.5.7.n."}, {"x.x.....x.x.....x.x.....X-......", "x..x..x...x.....x..x..x...X-...."},
     {"a.a...7.a.a...c.a.a...7.5.......", "c.c...a.c.c...e.d-c-b-g-d.......", nullptr, "c.c...e.g.g...e.d-e-g-B-g......."},
     {"c.c.c.c.c.c.c.c.e.e.e.e.e.e.e.e.", "d.d.d.d.d.d.d.d.g.g.g.g.gggg...."},
     {"e-..e.d.e-..g.e.c-..c.d.c-a.....", "e-..e.d.e-..g.A.g-..g.f.d.......", nullptr, "d-..d.c.d-..f.A.B-..A.N.e......."},
     {"a---....c---....e-------d-c-....", "c---....e---....A-------e-c-....", "d---....f---....A-------g-f-....", "N-------b-------e---............"},
     {"a.7.a.c.a.7.5.7.a.c.d.c.a.7.5...", "c.a.c.f.c.a.c.f.d.b.d.g.d.b.d...", "e.d.e.g.e.d.c.d.e.g.A.g.e.d.c...", "C.g.CgegcegCB.g.dgBdBgBDg.f.d.b."}},
    // Ghost Sector: a haunted funfair in the dark. An organ, and something that wails over it
    {"Null Seance", 122, 60, 16, -5, 4, 1, 2, 2, 3, {BREAK, DISCO},
     {"0m0m5m7x0m0m8M7x", "5m5m7x7x", "0m5m7x0m8M5m2h7x", "5m5m0m0m2h2h7x7x"},
     {"r.....r8..r.5...r.....r8..7.5.n.", "r..r..8.r..r..8.r..r..8.r.7.5.n."}, {"..x...x...x...x...x...x...x..x..", "x.....x.....x...x.....x...X-...."},
     {"a..b..c...b.a...7..a..b.........", "d..e..f...e.d...g..f..e.........", nullptr, "c..b..a...b.c...d..c..b-7-......"},
     {"d---f---A---f---d.f.A.f.d.f.A.f.", "e---g---B---g---e.g.B.g.eg.BgB.."},
     {"e..e..f.e-..c...d..d..e.f-..d...", "b..b..c.b-..7...a..a..b.c-e-....", "A..A..f.e-..c...f..f..e.d-..f...", "d..d..e.f-..d...e.f.e.d.b.d.g..."},
     {"A-----------f---d-----------e---", "e-----------c---a---------------", "f-----------d---b-----------d---", "e-----------g---B---------------"},
     {"a.c.e.c.a.c.e.A.g.A.g.e.c.b.a...", "d.f.A.f.d.f.e.d.e.g.B.g.f.e.d.b.", "c.b.a.b.c.d.e.f.e.d.c.d.e.A.g.A.", "A.f.c.f.A.f.c.a.g.f.e.d.g.B.g.b."}},
    // Helix Tower: up and up. Every line starts higher than the last
    {"Endless Ascent", 138, 53, 16, 1, 1, 3, 0, 1, 1, {BREAK, HOUSE},
     {"0m0m3M3M5m5m8Ma7", "5m7m8Ma7", "8Ma70m3M5m7m8Ma7", "8M8Ma7a70m0m3M3M"},
     {"r.r.8.r.r.8.r.r.r.r.8.r.5.7.8.n.", "..r8..r8..r8..r8..r8..r8..r8..n."}, {"..x..x..x..x....x..x..x..x....x.", "x..x..x...x..x..x..x..x...x..x.."},
     {"a.c.e...a.c.e.d.c.d.e...g-e-....", "c.e.g...c.e.g.e.d.e.g...B-g-....", "d.f.A...d.f.A.g.f.g.A...C-A-....", "C.A.f...C.A.f.A.B.g.d...g-B-...."},
     {"d---..d.f---..f.e---..e.g---..g.", "f---..f.A---..A.g.g.B.B.DDDD...."},
     {"e-..f.e.c-..e...d-..e.d.b-..g...", "e-..g.e.c-..e...g-..A.g.e-......", "f-..g.f.d-..f...g-..A.g.e-..B...", "A-..B.A.f-..A...B-..C.B.D-......"},
     {"A-------g---e---c-------e-------", "B-------A---g---d-------g-------", "C-------B---A---e-------A-------", "E-------D---C---g-------C-------"},
     {"a.c.e.A.e.c.a.c.e.A.C.A.e.c.e.g.", "c.e.g.C.g.e.c.e.g.C.E.C.g.e.g.B.", "d.f.A.D.A.f.d.f.A.D.A.f.A.g.f.d.", "f.A.C.A.f.A.C.E.g.B.D.B.CBAgB-D-"}},
    // Eclipse Core: the sun goes out over the last race of the cup. Drum and bass with an orchestra's worth of brass
    {"Corona Suite", 172, 52, 16, -1, 1, 4, 3, 2, 3, {DNB, AMEN},
     {"0m0m8M8M5m5m7x7x", "5m5m7x7x", "0m8M3Ma70m8M5m7x", "0m0m5m5m8M8M7x7x"},
     {"r-----r---8-r---r-----r---5-7-n-", "r--r--r-8---r---r--r--r-8---7-n-"}, {"X-------....x...X-------..x.x...", "X-----x-....x...X-----x-..x.x..."},
     {"a...e...d.c.d...a...e...d.c.b...", "a...f...e.c.e...c...f...e.c.a...", "d...A...g.f.g...f...A...g.f.d...", "e...B...N.e.N...B...e...f.e.d.b."},
     {"d.d.f...d.d.A...f.f.A...f.f.D...", "e.e.N...e.e.B...N.N.B.N.BBBB...."},
     {"A-----g-e-----d-c-----d-e-------", "g-----f-e-----c-d-----e-d-b-----", "A-----g-e-----A-C-----B-A-------", "A-----g-f-----d-e---N---B-------"},
     {"e---------------c-------d---e---", "f---------------d-------e---f---", "A---------------f-------g---A---", "N---------------B---------------"},
     {"a.c.e.A.g.e.c.e.d.e.f.e.d.c.b...", "a.c.f.A.g.f.e.f.e.d.c.a.c.e.f...", "A.f.d.f.A.D.C.A.g.f.d.f.g.A.C...", "B.N.e.N.B.E.D.B.A.N.f.e.d.c.b.n."}},

    // Toybox Boulevard: wind-up toys with far too much power. A music box over electro swing
    {"Sock Drawer Swing", 140, 64, 8, 4, 6, 2, 5, 1, 1, {SWING, HOUSE},
     {"0M0M97972m2m7777", "2m2m7777", "0M972m774m972m77", "5M5M4m4m2m2m7777"},
     {"r...8...5...8...r...8...3.5.8.n.", "r.r.8...r.r.8...r.r.8...5.7.8.n."}, {"....x.......x.......x.......x.x.", "..x...x...x...x...x...x...X-...."},
     {"c...e.f...e.c...a...c.b.a.......", "c...e.g...f.e...c...e.f.........", "d...f.A...g.f...d...f.e.d.......", "d...f.B...A.g...f...d.b........."},
     {"d.f.d.f.A...f...d.f.A.f.D.......", "g.B.g.B.D...B...g.B.D.B.F......."},
     {"e.e.f.g...e...c.c.c.e.f...e.....", "d.d.e.f...d...b.b.b.d.g...f.....", "g.g.B.C...B...e.e.e.g.A...g.....", "A.A.B.C...A...B.g.f.d.b........."},
     {"A-------e---c---f-----------e---", "g-------c---b---e-----------c---", "f-------c---a---d-----------c---", "b-------d---g---f---------------"},
     {"a.c.e.g.f.e.X.e.c.b.a.c.e.......", "c.e.g.B.A.g.f.e.g.e.c.e.g.......", "d.f.A.C.B.A.g.f.A.f.d.f.A.......", "B.g.f.d.b.d.f.g.f.B.D.B.g......."}},
    // Lava Cache: everything boils. Latin funk with hot brass
    {"Magma Boogaloo", 128, 57, 16, -2, 1, 0, 4, 1, 0, {LATIN, LATIN},
     {"0x0x57570x0x577x", "8M8M7x7x", "0ma78M7x0ma78M7x", "5m5m0m0m8M8M7x7x"},
     {"r..5..8...r.7.5.r..5..8...5.7.n.", "r..r8..r5..r8.n.r..r8..r5..r7.n."}, {"x..x..x...x.x...x..x..x...x.x...", "..x..x..x..x..x...x..x..x..x.x.."},
     {"a..a..7.a.c...a.....7.5.7.a.....", "d..d..c.d.e...d.....c.a.c.a.....", nullptr, "d..d..c.d.e...d...e.d.b.n-......"},
     {"c..c..f..f..A...c..c..f..f..C...", "e..e..N..N..B...e..N..B..N.EEEE."},
     {"e..e..e.d.c.a...d..d..d.c.b.7...", "c..c..c.b.a.6...b..b..c.d.b-n-..", "A..A..A.g.e.c...g..g..g.f.d.b...", "f..f..f.e.c.a...e..e..f.e.N-B-.."},
     {"f---e-d---------A---g-f---------", "e---d-c---------g---e-c---------", "c---b-a---------f---e-c---------", "b---c-d---------N---B-----------"},
     {"a.c.d.X.e.X.d.c.a.7.a.c.d.c.a...", "d.a.c.d.X.e.A.e.d.c.a.c.d.c.a...", "A.A.g.e.g.A.C.A.g.e.d.X.e.d.c...", "A.g.X.d.c.d.X.d.N.B.N.e.d.b.n..."}},
    // Tilt Table: inside a pinball machine. The tune bounces off the walls, an octave at a time
    {"Multiball Bop", 164, 54, 16, 0, 1, 3, 3, 1, 3, {AMEN, DNB},
     {"0m0ma7a78M8M7x7x", "5m5m7x7x", "0m3Ma75m0m3M8Ma7", "8M8Ma7a70m0m3M3M"},
     {"r.r...8.r.r...8.r.r...8.5.7.8.n.", "r--r--8-r--r--8-r--r--8-r-7-5-n-"}, {"x.....x.....x...x.....x...x.x...", "x..x..x.....x...x..x..x...X-...."},
     {"a.a.....A.A.....a.a.e.a.g.e.....", "7.7.....g.g.....7.7.d.7.d.b.....", "c.c.....C.C.....c.c.f.c.A.f.....", "b.b.....B.B.....e.N.B.N.e.d.b..."},
     {"d.d.A.A.d.d.A.A.f.f.D.D.f.f.D.D.", "e.e.B.B.e.e.B.B.N.N.E.E.NENE...."},
     {"A.e.A.e.g.e.d.c.e-..g-..e.......", "g.d.g.d.B.g.d.b.d-..f-..A.......", "A.e.A.e.g.e.d.c.e-..g-..C.......", "A.f.A.f.C.A.f.c.B-..D-..B......."},
     {"A-------f-------e-------c-------", "B-------g-------f-------d-------", "C-------A-------g-------e-------", "E-------C-------B-------g-------"},
     {"a.A.e.A.c.A.e.A.a.A.e.A.d.A.e.A.", "7.g.d.g.b.g.d.g.7.g.d.g.f.g.d.g.", "c.C.f.C.a.C.f.C.c.C.A.C.f.C.A.C.", "b.B.N.B.e.B.N.B.DBNeDBNeBNebN-B-"}},
    // Titan Yard: machines as tall as towers go for a walk. Slow, heavy steps and a bass that growls
    {"Giants Walk", 104, 55, 16, -5, 1, 4, 3, 2, 2, {STOMP, BIGBEAT},
     {"0m0m8Ma70m0m8M7x", "5m5m7x7x", "0m0m8M8M3M3M7x7x", "8M8M5m5m0m0m7x7x"},
     {"r--.r.8.....7.5.r--.r.8.....5.n.", "r.rr..8r..r.7.5.r.rr..8r..5.7.n."}, {"X-----......x...X-----....x.x...", "x..x..X-....x...x..x..X-..x.x..."},
     {"a---..a.c-a-....a---..a.d-c-....", "c---..c.f-e-....d---..d.g-f-....", nullptr, "c---..c.f-A-....N---..e.b-e-...."},
     {"d---d---f---f---A-A-A-A-AAAA....", "e---e---N---N---B-B-B-B-BBBB...."},
     {"A-..A-..g.e.....A-..A-..C.A.....", "A-..A-..g.f.....e.f.e.c.a.......", "g-..g-..e.c.....g-..g-..A.g.....", "N-..N-..e.b.....e.N.B.N.e......."},
     {"c-----------e---f---------------", "d-----------f---A---------------", "e-----------g---A---------------", "N-----------B---e---------------"},
     {"a.acd.cac.a.7.5.a.acd.XeX.d.c.a.", "c.cfA.fcf.c.a.c.d.dgB.gdg.d.b.d.", "e.eAC.AeA.g.e.d.e.dcd.ege.d.c.a.", "f.fAC.AfA.f.c.f.NeNBE.BNB.N.e.b."}},

    // Cloud Save: high above it all. Fusion with a wide open sky
    {"Cloud Nine Sharp", 132, 56, 16, 2, 6, 0, 0, 1, 0, {DISCO, HOUSE},
     {"5M5M4m4m2m2m7o7o", "2m4m5M7o", "5M7o4m9m2m7o0M0M", "5M5M4m4m9m9m7o7o"},
     {"r.r.8.r..r8.5.7.r.r.8.r..r8.7.n.", "r.8r.r8.r.8r.r8.r.8r.r8.r.8r.7n."}, {"..x..x..x...X-....x..x..x.x.X-..", "x..x..x...x..x..x..x..x...X-...."},
     {"A.g.e...c.e...f-e-....c.e.......", "B.A.g...e.g...c-b-....e.g.......", "A.f.d...f.A...C-A-....f.A.......", "D.C.A...g.A...D-C-....A.g......."},
     {"f.f.A...f.f.A...g.g.B...g.g.B...", "A.A.C...A.A.C...A.A.D...AADD...."},
     {"e-f-A-..e...A...g-A-g-..d.......", "e-c-g-..B...g...A-g-e-..c.......", "d-e-f-..A...C...D-C-A-..g.......", "C---..B.g---..e.g-A-g-e-c......."},
     {"e-----------f---A-------f-e-----", "c-----------g---B-------g-e-----", "c-----------e---A-------f-e-----", "d-----------g---D---------------"},
     {"c.e.f.A.g.f.e.f.A.C.A.g.f.e.c...", "b.c.e.g.f.e.c.e.g.B.C.g.e.c.b...", "d.f.A.C.B.A.g.A.f.A.D.C.A.g.f...", "g.A.C.D.C.B.A.g.A.D.G.D.C.A.g..."}},
    // Gear Grinder: tick, tock, and every wheel turns the next
    {"Clockwork Shuffle", 144, 60, 8, 3, 4, 3, 4, 1, 2, {CLOCK, SWING},
     {"0m0m7x7x7x7x0m0m", "5m5m7x7x", "0m5m7x0m0m5m7x0m", "8M8M5m5m2h2h7x7x"},
     {"r...5...8...5...r...5...8.7.5.n.", "r.r.8.r.r.r.8.r.r.r.8.r.r.7.5.n."}, {"....x.......x.......x.......x.x.", "..x...x...x...x...x...x...x.x.x."},
     {"a.b.c.a.e...c...a.b.c.a.e.......", "7.a.b.7.e...b...7.a.b.7.d.......", "b.c.d.b.g...d...b.c.d.b.f.......", "c.d.e.c.A...e...A.g.A.e.c......."},
     {"d.f.d.f.d.f.d.f.f.A.f.A.f.A.f.A.", "e.g.e.g.e.g.e.g.g.B.g.B.gBgB...."},
     {"A.g.A.e.c.e.A...A.f.d.f.A.......", "g.f.g.e.b.e.g...A.e.c.e.A.......", "C.B.C.A.e.A.C...D.A.f.A.D.......", "B.A.B.g.e.g.B...C.B.A.g.A......."},
     {"c-------f---e---c-----------A---", "d-------f---e---d-----------A---", "d-------f---e---b-----------f---", "e-------g---B---g---------------"},
     {"a.c.b.d.c.e.d.f.e.g.f.A.g.B.A...", "B.g.e.g.B.D.B.g.f.d.b.d.f.e.d...", "e.g.f.A.g.B.A.C.B.D.C.B.A.g.f.e.", "A.e.c.e.A.C.A.e.A.g.A.B.C.B.A..."}},
    // Wireframe Woods: something moves between the trees. Jungle drums and a flute
    {"Undergrowth", 164, 54, 16, -4, 0, 0, 2, 2, 3, {AMEN, AMEN},
     {"0m0m0m0m3M3M5757", "5757a7a7", "0m57a73M0m57a7a7", "3M3M57570m0ma7a7"},
     {"r-----r-8-----5-r-----r---7-5-n-", "r--r----8--r----r--r----8-7-5-n-"}, {"X-------..x.....X-------..x..x..", "x.....x.....x...x.....x...X-...."},
     {"a..c..d.c.a.7.5...7..a..c.......", "a..c..d.c.a.d.e-..d..c..a.......", "e..g..A.g.e.d.c...d..e..g.......", "d..f..A.f.d.c.a...c..d..f......."},
     {"d.f.d.A.d.f.d.A.f.A.f.D.f.A.f.D.", "g.B.g.D.g.B.g.D.B.D.B.G.BDBD...."},
     {"e-d-c-d-e...A...A-f-d-f-A.......", "g-d-b-d-g...B...g-e-c-e-g.......", nullptr, "g-A-B-A-g...d...g.A.B.D.B......."},
     {"g-------e---g---c-----------d---", "f-------d---f---A---------------", "e-------c---e---A-----------g---", "d-------g---B---D---------------"},
     {"a.c.d.e.d.c.a.7.5.7.a.c.a.......", "e.d.c.d.e.g.A.g.e.d.c.d.e.......", "C.B.A.g.e.g.A.C.g.e.c.d.e.g.A...", "D.C.A.f.d.f.A.C.D.A.f.A.D......."}},
    // Unbeatable: the last boss. Everything at once, at a gallop
    {"Final Form", 166, 52, 16, -2, 4, 1, 3, 2, 2, {GALLOP, GALLOP},
     {"0m0m1M1M0m0m7x7x", "8M8M7x7x", "0m8M5m7x0m8M2h7x", "5m5m0m0m8M8M7x7x"},
     {"r.rrr.rrr.rrr.rrr.rrr.rrr.5.7.n.", "r.rrr.8rr.rrr.8rr.rrr.8rr.7.5.n."}, {"X-------X-------X-------X---x.x.", "x..x..x.x..x..x.x..x..x.X-......"},
     {"a.aaa.c.b.a.7...a.aaa.e.d.c.b...", "a.aaa.f.d.a.d...f.fff.A.f.d.a...", nullptr, "e.eee.g.f.e.d...b.bbb.d.f.e.g..."},
     {"c.ccc.f.c.ccc.A.c.ccc.f.A.AAA.C.", "e.eee.g.e.eee.B.g.ggg.B.BBBB...."},
     {"A---e---c---e---A-g-A-C-A---f---", "A---f---d---f---B-A-g-f-e---g---", "C---A---e---A---C-B-A-g-A---C---", "D---B---f---d---e-g-B-D-B-g-e-g-"},
     {"d-------f-------A-----------f---", "e-------A-------C-----------A---", "c-------f-------A-----------C---", "B-------g-------e---------------"},
     {"a.c.e.A.c.e.A.C.e.A.C.E.C.A.e.c.", "d.f.A.D.f.A.D.F.D.A.f.d.f.A.D.A.", "C.B.A.g.A.e.f.e.d.c.b.a.7.a.b.c.", "e.g.B.D.B.g.e.g.fefgfedbg-B-E---"}},
};
static constexpr int NUM_SONGS = int(sizeof SONGS / sizeof *SONGS);
