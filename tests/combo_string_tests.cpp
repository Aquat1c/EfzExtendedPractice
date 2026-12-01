#include "game/combo_string.h"

#include <iostream>
#include <stdexcept>
#include <string>

namespace {

void Require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

struct Bench {
    ComboString::Tracker tracker;
    ComboString::SideSample p1;
    ComboString::SideSample p2;
    const char* character = "akiko";
    unsigned long long now = 0;

    Bench() { Tick(); }

    void Tick() {
        const char* const names[2] = {character, "akane"};
        const ComboString::SideSample samples[2] = {p1, p2};
        tracker.Update(names, samples, ++now);
        p1.entityHit = 0;
    }

    void Move(short move, short frame = 0) {
        p1.move = move;
        p1.frame = frame;
        p1.hitsRemaining = 1;
        p1.hitstop = 0;
        Tick();
    }

    void Advance(short frame) {
        p1.frame = frame;
        Tick();
    }

    void BodyHit(int hits = 1) {
        if (p1.comboCount == 0) p1.foeHpComboStart += 100;
        p1.comboCount += hits;
        p1.hitsRemaining -= 1;
        p1.hitstop = 8;
        Tick();
        p1.hitstop = 0;
        Tick();
    }

    void EntityHit(int pattern) {
        if (p1.comboCount == 0) p1.foeHpComboStart += 100;
        p1.comboCount += 1;
        p1.entityHit = pattern;
        Tick();
    }

    void Drop() {
        p1.comboCount = 0;
        Tick();
    }

    std::string Text() const { return tracker.Format(); }
};

void MultiHitCountsOnOneEntry() {
    Bench bench;
    bench.Move(208);
    for (int hit = 0; hit < 4; ++hit) bench.BodyHit();
    Require(bench.Text() == "{input:j.B}(4)", "four hits of one j.B are one entry: " + bench.Text());
}

void RekkaStagesShowTheirOwnInput() {
    Bench bench;
    bench.Move(257);
    bench.BodyHit();
    bench.Move(258);
    bench.BodyHit();
    bench.Advance(9);
    bench.Advance(0);
    bench.BodyHit();
    bench.Move(254);
    bench.Advance(2);
    bench.Advance(4);
    bench.BodyHit();
    Require(bench.Text() ==
                "{input:623C} > {input:623C} > {input:623C} > {input:623C} {tone:accent|partial clean hit}",
            "rekka stages: " + bench.Text());

    Bench clean;
    clean.Move(254);
    clean.Advance(3);
    clean.BodyHit();
    Require(clean.Text() == "{input:623C} {tone:accent|clean hit}", "full clean hit: " + clean.Text());
    Bench none;
    none.Move(259);
    none.Advance(5);
    none.BodyHit();
    Require(none.Text() == "{input:623A}/{input:B} {tone:accent|no clean hit}", "A/B finisher: " + none.Text());
}

void HeldMovementAddsOneEntry() {
    Bench bench;
    bench.Move(203);
    bench.BodyHit();
    bench.Move(5);
    bench.p1.airDashCount = 1;
    bench.Move(165);
    for (int loop = 0; loop < 6; ++loop) {
        bench.Advance(5);
        bench.Advance(1);
    }
    bench.Move(209);
    bench.BodyHit();
    Require(bench.Text() == "{input:5C} > {input:9} > {input:j.66} > {input:j.C}",
            "held air dash: " + bench.Text());

    bench.p1.airDashCount = 2;
    bench.Move(165);
    bench.p1.airDashCount = 3;
    bench.Tick();
    bench.Move(208);
    bench.BodyHit();
    Require(bench.Text() ==
                "{input:5C} > {input:9} > {input:j.66} > {input:j.C} > {input:j.66} > {input:j.66} > {input:j.B}",
            "two air dashes: " + bench.Text());
}

void WhiffsAndTrailingActionsStayOut() {
    Bench bench;
    bench.Move(204);
    bench.Move(0);
    bench.Move(200);
    bench.BodyHit();
    bench.Move(204);
    bench.Move(0);
    bench.Move(203);
    bench.BodyHit();
    bench.Move(5);
    bench.Move(207);
    Require(bench.Text() == "{input:5A} > ({input:2A}) > {input:5C}", "whiffs: " + bench.Text());
    bench.Drop();
    bench.Move(165);
    bench.Move(209);
    Require(bench.Text() == "{input:5A} > ({input:2A}) > {input:5C}", "ended combo is frozen: " + bench.Text());

    bench.BodyHit();
    Require(bench.Text() == "{input:j.C}", "a new combo starts a new chain: " + bench.Text());
}

void DashNormalAbsorbsItsDash() {
    Bench bench;
    bench.character = "akane";
    bench.Move(200);
    bench.BodyHit();
    bench.Move(163);
    bench.Advance(4);
    bench.Advance(0);
    bench.Move(230);
    bench.BodyHit();
    Require(bench.Text() == "{input:5A} > {input:66A}", "dash normal: " + bench.Text());
}

void EntityHitsGoToTheirProducer() {
    Bench bench;
    bench.Move(250);
    bench.Move(0);
    bench.Move(163);
    bench.Move(200);
    bench.BodyHit();
    bench.EntityHit(402);
    Require(bench.Text() == "{input:236A} > {input:5A}", "late projectile: " + bench.Text());

    Require(ComboString::EntityNamesMove("236A/B/C (refrigerator helper)", "236C"), "button alternatives");
    Require(ComboString::EntityNamesMove("236B/236C (Tuna)", "236B"), "full alternatives");
    Require(ComboString::EntityNamesMove("(j.)214A readied Michiru hit", "j.214A"), "optional air prefix");
    Require(!ComboString::EntityNamesMove("236A (Sardine)", "236B"), "other strength");
    Require(!ComboString::EntityNamesMove("Assault/Trick Leap (needle)", "214A"), "descriptive head");
}

void ScriptedCounterChanges() {
    Bench bench;
    bench.Move(220);
    bench.p1.foeHpComboStart += 100;
    bench.p1.comboCount = 1;
    bench.Tick();
    bench.p1.comboCount = 3;
    bench.Tick();
    bench.p1.comboCount = 2;
    bench.Tick();
    Require(bench.Text() == "{input:throw}(2)", "scripted hits: " + bench.Text());

    bench.Move(200);
    bench.p1.foeHpComboStart += 50;
    bench.p1.comboCount = 1;
    bench.p1.hitstop = 8;
    bench.Tick();
    Require(bench.Text() == "{input:5A}", "in-place restart: " + bench.Text());
}

void LoopsAreNotRestarts() {
    Bench bench;
    bench.Move(204);
    bench.BodyHit();
    bench.Move(204, 3);
    bench.Advance(0);
    bench.BodyHit();
    Require(bench.Text() == "{input:2A} > {input:2A}", "self cancel: " + bench.Text());

    bench.Move(203);
    bench.BodyHit();
    bench.p1.fresh = false;
    bench.Advance(6);
    bench.Advance(0);
    bench.BodyHit();
    Require(bench.Text() == "{input:2A} > {input:2A} > {input:5C}(2)", "frame loop: " + bench.Text());
}

void AttemptsAndContinuations() {
    Bench bench;
    bench.Move(200);
    bench.BodyHit();
    bench.Move(240);
    bench.Move(209, 1);
    bench.BodyHit();
    Require(bench.Text() == "{input:5A} > {input:j.C}", "whiffed air throw: " + bench.Text());
    bench.Move(240);
    bench.BodyHit();
    Require(bench.Text() == "{input:5A} > {input:j.C} > {input:j.throw}", "air throw: " + bench.Text());

    Bench doppel;
    doppel.character = "exnanase";
    doppel.Move(208);
    doppel.BodyHit();
    doppel.Move(4, 7);
    doppel.Move(207);
    doppel.BodyHit();
    doppel.Move(4);
    doppel.Move(207);
    doppel.BodyHit();
    Require(doppel.Text() == "{input:j.B} > {input:j.A} > {input:8} > {input:j.A}",
            "automatic jump state: " + doppel.Text());
}

void HitstopVariant() {
    Bench bench;
    bench.character = "nanase";
    bench.Move(250);
    bench.BodyHit();
    bench.Move(252);
    bench.p1.comboCount += 1;
    bench.p1.hitstop = 40;
    bench.Tick();
    Require(bench.Text() == "{input:41236A} > {input:236B} {tone:accent|partial clean hit}",
            "partial: " + bench.Text());

    Bench clean;
    clean.character = "nanase";
    clean.Move(306);
    clean.p1.foeHpComboStart += 100;
    clean.p1.comboCount = 1;
    clean.p1.hitstop = 110;
    clean.Tick();
    Require(clean.Text() == "{input:236C} {tone:accent|clean hit}", "clean: " + clean.Text());
}

void UnnamedEntityGoesToItsSpawner() {
    Bench bench;
    bench.character = "sayuri";
    bench.Move(300);
    bench.p1.entitySpawned = 1ull << 9;
    bench.Tick();
    bench.p1.entitySpawned = 0;
    bench.Move(0);
    bench.Move(200);
    bench.BodyHit();
    bench.Move(204);
    bench.p1.entityHitSlot = 9;
    bench.EntityHit(499);
    Require(bench.Text() == "{input:2141236A} > {input:5A}", "spawn binding: " + bench.Text());
}

void FollowupNaming() {
    Require(ComboString::OwnInput("623C~623C finisher") == "623C", "finisher");
    Require(ComboString::OwnInput("412*~2C") == "2C", "tilde");
    Require(ComboString::OwnInput("214214* follow-up: 8 + any button") == "8", "follow-up marker");
    Require(ComboString::Classify("akiko", 264, false).kind == ComboString::ActionKind::Fold, "automatic phase");
    Require(ComboString::Classify("akiko", 163, false).kind == ComboString::ActionKind::Route, "dash");
    Require(ComboString::Classify("akiko", 999, true).note == "#999", "unknown attack");
    Require(ComboString::Classify("akiko", 999, false).kind == ComboString::ActionKind::None, "unknown state");
    Require(ComboString::Classify("mishio", 257, false).note == "214A", "description dropped");
    Require(ComboString::Classify("mishio", 262, false).kind == ComboString::ActionKind::Attack, "8X is not a jump");
    Require(ComboString::Classify("kaori", 250, false).note == "66", "step dash");
}

}

int main() {
    try {
        MultiHitCountsOnOneEntry();
        RekkaStagesShowTheirOwnInput();
        HeldMovementAddsOneEntry();
        WhiffsAndTrailingActionsStayOut();
        DashNormalAbsorbsItsDash();
        EntityHitsGoToTheirProducer();
        ScriptedCounterChanges();
        LoopsAreNotRestarts();
        AttemptsAndContinuations();
        HitstopVariant();
        UnnamedEntityGoesToItsSpawner();
        FollowupNaming();
    } catch (const std::exception& error) {
        std::cerr << "combo_string_tests: " << error.what() << "\n";
        return 1;
    }
    std::cout << "combo_string_tests passed\n";
    return 0;
}
