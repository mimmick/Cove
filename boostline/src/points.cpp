// Points during a match, and the table after it.
#include "game.h"
#include <cstdio>

void Game::award(int car, int points, const char* what) {
    if (mode != M_MATCH || car < 0 || (net.guest && !net.telling)) return;
    if (!net.guest) tally[car].points += points;  // a guest gets the whole table from the host
    if (!what) return;
    netSay(Say::AWARD, car, -1, points, what);
    for (int p = 0; p < numPlayers; p++) {
        Player& k = players[p];
        if (k.car != car) continue;
        for (int i = 2; i > 0; i--) k.awards[i] = k.awards[i - 1];
        k.awards[0] = {what, points, 2.3f};
    }
}

void Game::saved(int by, bool epic) {
    using namespace points;
    const bool keeper = cur.cars[by].keeper || prev.cars[by].keeper;
    award(by, keeper ? epic ? KEEPER_EPIC : KEEPER_SAVE : epic ? EPIC : SAVE, keeper ? epic ? "EPIC KEEPER SAVE" : "KEEPER SAVE" : epic ? "EPIC SAVE" : "SAVE");
    if (++tally[by].saves == 3) award(by, TRIPLE, "SAVIOR");
}

// What a touch is worth. `was` is where the ball would have gone without it, `now` where it goes
void Game::judge(int by, const BallPath& was, const BallPath& now) {
    using namespace points;
    const CarView& c = cur.cars[by];
    const int team = c.team, other = 1 - team;
    const float side = team ? -1.f : 1.f;
    const V3 b = prev.ballPos;
    auto due = [&](int64_t (&last)[MAX_CARS], float wait) {
        if (tickCount - last[by] < wait * TICK_HZ) return false;
        last[by] = tickCount;
        return true;
    };
    if (due(hitTime, 1)) award(by, HIT);
    const CarBits bit = CarBits(1 << by);
    auto mark = [&](CarBits& set, bool on) { set = CarBits(on ? set | bit : set & ~bit); };
    mark(aerial, !c.onGround && c.pos.z > 400);
    mark(distant, b.y * side < 0);
    if (ev.hit) mark(backwards, ev.hit == HIT_GOLD);
    if (cur.holder >= 0) return;
    if (now.goal == other) {
        if (was.goal != other && due(shotTime, 3)) { tally[by].shots++; award(by, SHOT, "SHOT ON GOAL"); }
        return;
    }
    const float home = b.y * side + field::Y;  // from its own goal line
    if (home < 2600 && was.goal != team && now.goal < 0 && now.p[14].y * side + field::Y > fmaxf(4200, home + 1800) && due(clearTime, 4)) { award(by, CLEAR, "CLEARED BALL"); return; }
    if (b.y * side > field::Y - 4200 && fabsf(b.x) > 1500)
        for (int i = 2; i < 20; i++)
            if (fabsf(now.p[i].x) < 800 && now.p[i].z < 900 && now.p[i].y * side > field::Y - 3000) {
                if (due(centreTime, 4)) award(by, CENTRE, "CENTERED BALL");
                break;
            }
}

// After a goal by `scorer`, with `helper` for the pass
void Game::scored(int) {
    using namespace points;
    if (scorer >= 0) {
        Tally& t = tally[scorer];
        const CarBits bit = CarBits(1 << scorer);
        award(scorer, GOAL, "GOAL");
        if (tickCount - shotTime[scorer] > 5 * TICK_HZ) t.shots++;  // it goes in, so it was one
        if (aerial & bit) award(scorer, FANCY, "AERIAL GOAL");
        else if (backwards & bit) award(scorer, FANCY, "BACKWARDS GOAL");
        else if (distant & bit) award(scorer, FANCY, "LONG GOAL");
        if (overtime) award(scorer, OVERTIME, "OVERTIME GOAL");
        if (++t.goals == 3) award(scorer, TRIPLE, "HAT TRICK");
    }
    if (helper >= 0) {
        award(helper, ASSIST, "ASSIST");
        if (++tally[helper].assists == 3) award(helper, TRIPLE, "PLAYMAKER");
    }
}

void Game::results() {
    using namespace gfx;
    const uint32_t W = rgba(C_WHITE), INK = rgba(C_INK), Y = rgba(C_YELLOW), DIM = rgba(0xa9a5cc);
    char t[40];
    const bool blue = score[0] > score[1];
    const int us = side(), won = blue ? 0 : 1;
    rect(-40, 26, 1400, 104, rgba(blue ? C_BLUE : C_ORANGE), 0);
    text(600, 34, 84, W, us < 0 ? blue ? "BLUE WINS" : "ORANGE WINS" : us == won ? "VICTORY" : "DEFEAT", 2);
    snprintf(t, sizeof t, "%d - %d", score[0], score[1]);
    text(680, 34, 84, INK, t);
    int best = -1;  // the most valuable player: most points on the winning side
    for (int i = 0; i < cur.numCars; i++) if (cur.cars[i].team == won && (best < 0 || tally[i].points > tally[best].points)) best = i;
    static const char* const HEAD[] = {"SCORE", "GOALS", "ASSISTS", "SAVES", "SHOTS", "DEMOS", "TARGETS"};
    constexpr float COL = 104, X0 = 510;
    const float row = cur.numCars > 6 ? 39 : cur.numCars > 4 ? 46 : 52;
    float y = 152;
    for (int k = 0; k < 7; k++) text(X0 + k * COL, y, 22, DIM, HEAD[k], 1);
    y += 32;
    for (int side = 0; side < 2; side++) {
        const int team = side ? 1 - won : won;
        int order[MAX_CARS], n = 0;
        for (int i = 0; i < cur.numCars; i++) {
            if (cur.cars[i].team != team) continue;
            int k = n++;
            for (; k > 0 && tally[order[k - 1]].points < tally[i].points; k--) order[k] = order[k - 1];
            order[k] = i;
        }
        for (int r = 0; r < n; r++, y += row) {
            const int i = order[r], who = autopilot ? -1 : this->who[i] - 1;
            const Tally& a = tally[i];
            rect(100, y, 1080, row - 5, rgba(who >= 0 ? 0x3a2f7d : 0x201b4d, 240), -8);
            rect(100, y, 10, row - 5, rgba(NEON[team]), -8);
            const float ty = y + (row - 5 - 32) / 2 - 2;
            const float wide = text(126, ty, 30, who >= 0 ? rgba(PLAYER_COLOR[who]) : W, names[i]);
            if (i == best) { rect(140 + wide, ty + 4, 58, 26, Y, -5); text(166 + wide, ty + 5, 22, INK, "MVP", 1); }
            const int v[] = {a.points, a.goals, a.assists, a.saves, a.shots, a.demos, a.targets};
            for (int k = 0; k < 7; k++) { snprintf(t, sizeof t, "%d", v[k]); text(X0 + k * COL, ty, 30, k ? v[k] ? W : DIM : Y, t, 1); }
        }
        y += 16;
    }
    static const char* const DO[][2] = {{"REMATCH", "MAIN MENU"}, {"REMATCH", "LOBBY"}, {"STAY", "LEAVE"}};
    const auto& words = DO[!net.on ? 0 : net.guest ? 2 : 1];
    if (net.guest) text(640, 676, 24, W, "The host decides what comes next", 1);
    for (int i = 0; i < 2; i++) {
        const float x = 330 + i * 330.f;
        rect(x, 610, 300, 58, i == sel ? Y : rgba(C_INK, 235), -16);
        text(x + 142, 615, 40, i == sel ? INK : W, words[i], 1);
    }
}
