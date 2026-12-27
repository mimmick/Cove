// Keeps a match smooth on a slow graphics chip: when frames keep coming late because of it, the picture gets a step coarser,
// and the display hardware still scales it to the full screen. The game itself runs at the same speed either way.
#pragma once

struct Governor {
    static constexpr int STEPS = 4;
    static constexpr float SCALE[STEPS] = {1, .84f, .7f, .6f};  // of the height that was chosen
    int slow = 0, rest = 0, tried = 0;  // tried: the finest step that was too slow since the start, plus one
    float most = 0;                     // the longest that a frame took in this match, as a share of the time there is for one

    // Twice a second in a match. want: frames a second there should be. cpu: milliseconds of processor for one. share: how much
    // of its time a frame took until the graphics chip was done with it, or 0 if nobody knows. Gives the step to be at
    int look(int step, float fps, float want, float cpu, float share) {
        if (rest > 0) { rest--; return step; }  // just changed, or just begun
        most = share > most ? share : most;
        if (fps < want * .92f && cpu < 700 / want) slow++;  // a coarser picture is no help to a busy processor
        else if (slow > 0) slow--;
        if (slow < 5 || step + 1 >= STEPS) return step;
        tried = tried > step + 1 ? tried : step + 1;
        begin();
        return step + 1;
    }
    // Back in the menus, where a change does not matter: a step finer again, if the last one went by with much time to spare
    int load(int step) {
        const bool easy = most > 0 && most < .55f && step > tried;
        begin();
        return easy ? step - 1 : step;
    }
    void begin() { slow = 0; rest = 3; most = 0; }
};
