#include "game/move_list_groups.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
int g_failures = 0;
void Check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL: %s\n", what); ++g_failures; }
}
MoveList::Group Of(const char* name, short id) {
    const auto* move = Mission::MoveNames::Find(name, id);
    return move ? MoveList::Classify(move->note, Mission::MoveData::Cls::Unknown) : MoveList::Group::Other;
}
}

int main() {
    using MoveList::Group;
    using Cls = Mission::MoveData::Cls;
    Check(Of("akane", 200) == Group::Normal, "akane 5A is a normal");
    Check(Of("akane", 163) == Group::Movement, "66 is movement");
    Check(Of("akane", 167) == Group::Movement, "IC is movement");
    Check(MoveList::Classify("6B (awk)", Cls::Unknown) == Group::Command, "suffix is stripped");
    Check(MoveList::Classify("j.6C", Cls::Special) == Group::Command, "notation wins over movedata class");
    Check(MoveList::Classify("662C", Cls::Special) == Group::Dash, "662C is a dash normal");
    Check(MoveList::Classify("66~j.B", Cls::Unknown) == Group::Dash, "hop dash normal");
    Check(MoveList::Classify("j.2C", Cls::Unknown) == Group::Command, "air down normal is a command normal");
    Check(MoveList::Classify("f.5B~C (Jam 5+)", Cls::Unknown) == Group::Command, "normal follow-up");
    Check(MoveList::Classify("2141236S (FM, during grounded Recoil Guard)", Cls::Unknown) == Group::Super, "FM stays a super");
    Check(std::string(MoveList::ListLabel("kaori", 0, 250)) == "66" && !MoveList::ListLabel("mayu", 0, 287), "table shows and hides rows");
    const MoveList::Move* shinai = MoveList::FindMove("nanase", 0, 250);
    Check(std::string(MoveList::ListLabel("nanase", 1, 250)) == "41236A/B/C" && shinai &&
          std::string(shinai->row) == "41236A/B/C" && std::string(shinai->version) == "41236A", "rows are per table");
    Check(!MoveList::ListLabel("kanna", 0, 221) && !MoveList::ListLabel("kanna", 0, 220), "Kanna has no throw row");
    Check(MoveList::Classify("5S (eat jam)", Cls::Unknown) == Group::Special, "S move is a special");
    const MoveList::Move* flight = MoveList::FindMove("kanna", 0, 165);
    Check(flight && std::string(flight->row) == MoveList::ListLabel("kanna", 0, 15) &&
          flight->group == static_cast<int>(Group::Movement), "Kanna flight directions share one row");
    const MoveList::Move* fm = MoveList::FindMove("mizukab", 0, 314);
    Check(fm && std::string(fm->row) == "FM" && std::string(fm->sub) == "C B 6 A A" &&
          fm->group == static_cast<int>(Group::Super), "FM row carries its input apart from the label");
    const MoveList::Move* finger = MoveList::FindMove("exnanase", 0, 302);
    const MoveList::Move* starter = MoveList::FindMove("exnanase", 0, 250);
    Check(finger && starter && std::string(finger->row) == starter->row &&
          std::string(finger->version) == "~236A~236A~236236A" && finger->group == static_cast<int>(Group::Special),
          "follow-ups sit in the row of the move they follow");
    const MoveList::Move* a = MoveList::FindMove("akane", 0, 250);
    const MoveList::Move* c = MoveList::FindMove("akane", 0, 252);
    Check(a && c && std::string(a->row) == "236A/B/C" && std::string(c->row) == a->row &&
          std::string(a->version) == "236A" && std::string(c->version) == "236C", "button versions share one row");
    Check(std::string(MoveList::ListLabel("mio", 0, 315)) == "FM (S)" && !MoveList::ListLabel("mio", 0, 320), "one row for a chained FM");
    Check(MoveList::ListLabel("akane", 0, 270) && !MoveList::ListLabel("ikumi", 1, 300), "shown phase rows");
    Check(std::string(MoveList::ListLabel("mai", 0, 431)) == "(j.)236S" &&
          MoveList::Classify("(j.)236S", Cls::Unknown) == Group::Special, "summon command row");
    for (const MoveList::Move& m : MoveList::kMoves) {
        if (!m.row) continue;
        Check(m.group >= 0 && m.group < MoveList::kGroupCount, "row has a group");
        Check(!m.note || std::strlen(m.note) <= 90, "note fits two lines");
        for (const MoveList::Move& o : MoveList::kMoves) {
            if (&o == &m || !o.row || o.table != m.table || std::strcmp(o.resource, m.resource) || std::strcmp(o.row, m.row)) continue;
            Check(o.group == m.group, "one group per row");
            Check(*m.version && std::strcmp(o.version, m.version), "versions in a row differ");
        }
    }
    Check(MoveList::Classify("41236C", Cls::Unknown) == Group::Special, "motion is a special");
    Check(MoveList::Classify("2141236C", Cls::Unknown) == Group::Super, "long motion is a super");
    Check(MoveList::Classify("6C (throw)", Cls::Command) == Group::Throw, "throw note is a throw");
    int other = 0, total = 0;
    for (int t = 0; t < Mission::MoveNames::kCharTableCount; ++t) {
        const auto& table = Mission::MoveNames::kCharTables[t];
        for (int i = 0; i < table.count; ++i) {
            if (!MoveList::Shown(table.entries[i])) continue;
            ++total;
            if (MoveList::Classify(table.entries[i].note, Cls::Unknown) == Group::Other) {
                ++other;
                std::printf("other: %s %d %s\n", table.name, table.entries[i].id, table.entries[i].note);
            }
        }
    }
    std::printf("%d of %d shown rows are Other\n", other, total);
    Check(total > 0 && other * 10 < total, "almost every shown row lands in a group");
    const auto forte = MoveList::LabelNotations("(j.)214214A Forte note");
    Check(forte.size() == 2 && forte[0] == "214214A" && forte[1] == "j.214214A", "optional air prefix gives both");
    const auto sword = MoveList::LabelNotations("236236A/B/C (launched sword)");
    Check(sword.size() == 3 && sword[2] == "236236C", "letter alternatives expand");
    const auto air = MoveList::LabelNotations("j.236C / j.214C enhanced note");
    Check(air.size() == 2 && air[0] == "j.236C" && air[1] == "j.214C", "air only stays air");
    Check(MoveList::LabelNotations("FM controller").front() == "FM", "FM label");
    Check(!MoveList::StartsInTable("nanase", 1, 256) && MoveList::StartsInTable("nanase", 1, 250), "bare Rumi keeps 41236A only");
    Check(!MoveList::StartsInTable("nanase", 1, 252) && MoveList::StartsInTable("nanase", 1, 299) && !MoveList::StartsInTable("nanase", 0, 299), "bare Rumi has no grab follow-ups and picks the shinai up");
    Check(MoveList::StartsInTable("nanase", 1, 303) && !MoveList::StartsInTable("nanase", 0, 303), "236236 needs bare hands");
    Check(MoveList::StartsInTable("akane", 1, 256), "other characters unfiltered");
    Check(!MoveList::StartsInTable("ikumi", 1, 321) && !MoveList::StartsInTable("ikumi", 0, 318), "Ikumi forms start their own moves");
    if (g_failures) return EXIT_FAILURE;
    std::printf("move_list_groups_tests passed\n");
    return EXIT_SUCCESS;
}
