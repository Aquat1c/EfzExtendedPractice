#include "gui/framebar_model.h"

#include <cstdio>
#include <string>

using namespace FrameBar::Model;

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++g_failures;
    }
}

struct Script {
    Ring ring;
    uint32_t tick = 0;
    void Push(Kind k0, uint16_t f0, Kind k1, uint16_t f1, short m0 = 0, short m1 = 0, bool flash = false) {
        Tick t;
        t.screenFlash = flash;
        t.side[0] = {k0, f0, m0};
        t.side[1] = {k1, f1, m1};
        ring.Push(t);
        ++tick;
    }
    void Repeat(int n, Kind k0, uint16_t f0, Kind k1, uint16_t f1, short m0 = 0, short m1 = 0, bool flash = false) {
        for (int i = 0; i < n; ++i) Push(k0, f0, k1, f1, m0, m1, flash);
    }
};

void TestEmptyAndIdle() {
    Script s;
    Check(BuildView(s.ring, true).count == 0, "empty ring has no cells");
    s.Repeat(30, Kind::Free, kFree, Kind::Free, kFree);
    Check(BuildView(s.ring, true).count == 0, "idle only has no cells");
}

void TestWhiffFoldsToFrames() {
    Script s;
    s.Repeat(9, Kind::Free, kFree, Kind::Free, kFree);
    s.Repeat(15, Kind::Startup, 0, Kind::Free, kFree, 200);
    s.Repeat(6, Kind::Active, 0, Kind::Free, kFree, 200);
    s.Repeat(12, Kind::Recovery, 0, Kind::Free, kFree, 200);
    s.Repeat(30, Kind::Free, kFree, Kind::Free, kFree);
    const View v = BuildView(s.ring, true);
    Check(v.count == 12, "whiff is 11 frames plus one free cell");
    Check(v.cells[0].kind[0] == Kind::Startup && v.cells[4].kind[0] == Kind::Startup, "startup cells");
    Check(v.cells[5].kind[0] == Kind::Active && v.cells[6].kind[0] == Kind::Active, "active cells");
    Check(v.cells[7].kind[0] == Kind::Recovery && v.cells[10].kind[0] == Kind::Recovery, "recovery cells");
    Check(v.cells[11].kind[0] == Kind::Free, "bar ends one cell after the move");
    Check(v.cells[0].kind[1] == Kind::Free, "idle opponent row is free");
    Check(RunEnd(v, 0, 0) == 5 && RunLabelled(v, 0, 0, 5) && RunLength(v, 0, 0, 5) == 5, "startup run label");
    Check(!v.number.shown, "a whiff has no number");
    const View ticks = BuildView(s.ring, false);
    Check(ticks.count == 34, "tick cells are one per logic step");
}

void TestHitStopKeepsMoveTime() {
    Script s;
    s.Repeat(18, Kind::Startup, 0, Kind::Free, kFree, 200);
    s.Push(Kind::Active, kContact, Kind::HitStun, 0, 200, 50);
    s.Repeat(10, Kind::Active, kFrozen, Kind::HitStun, kFrozen, 200, 50);
    s.Repeat(20, Kind::Active, 0, Kind::HitStun, 0, 200, 50);
    s.Repeat(24, Kind::Recovery, 0, Kind::HitStun, 0, 200, 50);
    s.Repeat(30, Kind::Free, kFree, Kind::Free, kFree);
    const View v = BuildView(s.ring, true);
    int active = 0;
    for (int i = 0; i < v.count; ++i) active += v.cells[i].kind[0] == Kind::Active;
    Check(active == 7, "a collapsed hit stop does not add an active cell");
    const int first = 6;
    const int end = RunEnd(v, 0, first);
    Check(v.cells[first].kind[0] == Kind::Active && RunLength(v, 0, first, end) == 7, "active run label in move time");
}

void TestBlockAdvantageAndCollapse() {
    Script s;
    s.Repeat(3, Kind::Free, kFree, Kind::Free, kFree);
    s.Repeat(12, Kind::Startup, 0, Kind::Free, kFree, 200);
    s.Push(Kind::Active, kContact, Kind::GuardStun, 0, 200, 151);
    s.Repeat(15, Kind::Active, kFrozen, Kind::GuardStun, kFrozen, 200, 151);
    s.Repeat(9, Kind::Recovery, 0, Kind::GuardStun, 0, 200, 151);
    s.Repeat(6, Kind::Free, kFree, Kind::GuardStun, 0, 0, 151);
    s.Repeat(30, Kind::Free, kFree, Kind::Free, kFree);
    const View v = BuildView(s.ring, true);
    Check(v.number.shown && !v.number.gap, "a block gives a number");
    Check(v.number.attacker == 0 && v.number.contact == 6, "attacker is free 6 ticks first");
    Check(FormatNumber(v.number, true) == "+2", "number in frames");
    bool seam = false;
    for (int i = 0; i < v.count; ++i) seam = seam || v.cells[i].seam;
    Check(seam, "shared hit stop is collapsed behind a seam");
}

void TestRecoveryAndLanding() {
    Script s;
    s.Repeat(30, Kind::Busy, 0, Kind::Free, kFree, 300);
    s.Repeat(60, Kind::Free, kFree, Kind::Free, kFree);
    s.Push(Kind::Free, kFree | kContact | kProjectile, Kind::HitStun, 0, 0, 50);
    s.Repeat(21, Kind::Free, kFree, Kind::HitStun, 0, 0, 50);
    s.Repeat(6, Kind::Free, kFree, Kind::Free, kFree | kAirborne, 0, 9);
    s.Repeat(6, Kind::Free, kFree, Kind::Landing, 0, 0, 10);
    s.Repeat(30, Kind::Free, kFree, Kind::Free, kFree);
    const View v = BuildView(s.ring, true);
    Check(v.number.shown && v.number.contact == 22, "counted from contact");
    Check(v.number.hasRecovery && v.number.recovery == 82, "counted from the attacker's recovery");
    Check(v.number.hasLanding && v.number.landing == 34, "ground-only count");
    Check(FormatNumber(v.number, true) == "+7.33 (+27.33) / +11.33", "three part number");
}

void TestGap() {
    Script s;
    s.Repeat(3, Kind::Startup, 0, Kind::Free, kFree, 200);
    s.Repeat(12, Kind::Recovery, 0, Kind::GuardStun, 0, 200, 151);
    s.Repeat(4, Kind::Startup, 0, Kind::Free, kFree, 201);
    s.Repeat(6, Kind::Active, 0, Kind::GuardStun, 0, 201, 151);
    const View v = BuildView(s.ring, false);
    Check(v.number.shown && v.number.gap && v.number.gapTicks == 4, "a hole in a block string");
    Check(FormatNumber(v.number, true) == "Gap 1.33", "gap text");
    int hole = -1;
    for (int i = 1; i < v.count; ++i)
        if (v.cells[i].kind[1] == Kind::Free && v.cells[i - 1].kind[1] == Kind::GuardStun) { hole = i; break; }
    const int end = RunEnd(v, 1, hole);
    Check(hole > 0 && RunLabelled(v, 1, hole, end), "a hole is labelled however short");
}

void TestFlashSkipsCount() {
    Script s;
    s.Push(Kind::Active, kContact, Kind::HitStun, 0, 210, 50);
    s.Repeat(6, Kind::Recovery, 0, Kind::HitStun, kFrozen, 210, 50, true);
    s.Repeat(3, Kind::Free, kFree, Kind::HitStun, 0, 0, 50);
    s.Repeat(3, Kind::Free, kFree, Kind::Free, kFree);
    const View v = BuildView(s.ring, false);
    Check(v.number.shown && v.number.contact == 3, "super flash ticks do not count");
    bool flashSeam = false;
    for (int i = 0; i < v.count; ++i) flashSeam = flashSeam || v.cells[i].flashSeam;
    Check(flashSeam, "flash start is marked");
}

void TestIdleClears() {
    Script s;
    s.Repeat(9, Kind::Startup, 0, Kind::Free, kFree, 200);
    s.Repeat(kIdleClearFrames * kTicksPerFrame, Kind::Free, kFree, Kind::Free, kFree);
    Check(BuildView(s.ring, true).count == 0, "a long idle clears the bar");
}

void TestTradeAndBarEnd() {
    Script s;
    s.Repeat(6, Kind::Startup, 0, Kind::Startup, 0, 200, 200);
    s.Push(Kind::Active, kContact, Kind::Active, kContact, 200, 200);
    s.Repeat(9, Kind::HitStun, 0, Kind::HitStun, 0, 50, 50);
    s.Repeat(3, Kind::HitStun, 0, Kind::Free, kFree, 50, 0);
    s.Repeat(3, Kind::Free, kFree, Kind::Free, kFree);
    const View v = BuildView(s.ring, true);
    Check(v.number.shown && v.number.attacker == 0 && v.number.contact == -3, "a trade is read from P1");
    Ring r;
    Tick t;
    t.side[0] = {Kind::Startup, 0, 200};
    t.side[1] = {Kind::Free, kFree, 0};
    for (int i = 0; i < 3; ++i) r.Push(t);
    t.side[0] = {Kind::Free, kFree, 0};
    for (int i = 0; i < 6; ++i) r.Push(t);
    Check(BuildView(r, true).count == 2, "the bar ends one cell after the last busy one");
}

void TestFromPattern() {
    const View v = FromPattern("SSAa", "GGGG", "I...", nullptr);
    Check(v.count == 4 && v.cells[2].kind[0] == Kind::Active && v.cells[3].frozen[0], "pattern kinds and frozen cells");
    Check((v.cells[0].flags[0] & kStrikeInvuln) && v.cells[1].kind[1] == Kind::GuardStun, "pattern flags");
}

void TestPartsAndFormat() {
    const Parts p = ToFrames(7, 4, 18);
    Check(p.startup == 3 && p.active == 2 && p.recovery == 6, "ticks to frames by boundaries");
    Check(FormatTicks(-1, true) == "-0.33" && FormatTicks(0, true) == "0" && FormatTicks(8, true) == "+2.66", "tick formatting");
    View v;
    v.count = 10;
    Check(PickCell(v, kBarX + 0.5f, kBarY + 1.0f) == 0, "first cell pick");
    Check(PickCell(v, kBarX + 9 * kPitch + 1.0f, kBarY + kRowPitch + 1.0f) == 9, "second row pick");
    Check(PickCell(v, kBarX + 10 * kPitch + 1.0f, kBarY + 1.0f) == -1, "past the last cell");
    Check(PickCell(v, kBarX + 1.0f, kBarY - 5.0f) == -1, "above the bar");
}

}

int main() {
    TestEmptyAndIdle();
    TestWhiffFoldsToFrames();
    TestHitStopKeepsMoveTime();
    TestBlockAdvantageAndCollapse();
    TestRecoveryAndLanding();
    TestGap();
    TestFlashSkipsCount();
    TestIdleClears();
    TestTradeAndBarEnd();
    TestFromPattern();
    TestPartsAndFormat();
    std::printf("framebar model: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
