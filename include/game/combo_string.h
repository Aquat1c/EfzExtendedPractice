#pragma once

#include "combo_string_data.h"
#include "mission/entity_notation_tables.h"
#include "mission/mission_sequence_policy.h"
#include "mission/move_notation_tables.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace ComboString {

struct MoveInfo {
    ActionKind kind = ActionKind::None;
    std::string note;
    bool quietWhiff = false;
};

inline bool IsRouteNote(const std::string& note) {
    static const char* const kRoute[] = {
        "7", "8", "9", "dj7", "dj8", "dj9", "66", "44", "j.66", "j.44", "IC", "j.IC",
    };
    for (const char* route : kRoute) {
        if (note == route) return true;
    }
    return false;
}

inline std::string OwnInput(const std::string& note) {
    std::string own = note;
    const size_t marker = own.find("follow-up: ");
    if (marker != std::string::npos) {
        own.erase(0, marker + 11);
    } else {
        const size_t tilde = own.rfind('~');
        if (tilde != std::string::npos) own.erase(0, tilde + 1);
    }
    const size_t space = own.find(' ');
    if (space != std::string::npos) own.erase(space);
    return own.empty() ? note : own;
}

inline MoveInfo Classify(const char* character, short move, bool unknownAttack) {
    if (!character) character = "";
    for (const NoteOverride& row : kNoteOverrides) {
        if (row.move == move && std::strcmp(row.character, character) == 0) {
            if (row.kind == ActionKind::Attempt) return {ActionKind::Attack, row.note, true};
            return {row.kind, row.note ? row.note : ""};
        }
    }
    const Mission::MoveNames::MoveNote* row = Mission::MoveNames::Find(character, move);
    if (!row) {
        if (!unknownAttack) return {};
        return {ActionKind::Attack, "#" + std::to_string(move)};
    }
    using Mission::MoveNames::MoveRole;
    if (Mission::MoveNames::HasRole(row->role, MoveRole::AutomaticPhase) ||
        Mission::MoveNames::HasRole(row->role, MoveRole::InternalPhase)) {
        return {ActionKind::Fold, {}};
    }
    std::string note = row->note ? row->note : "";
    if (Mission::MoveNames::HasRole(row->role, MoveRole::InputFollowup)) note = OwnInput(note);
    note.erase((std::min)(note.find(' '), note.size()));
    if (note.empty()) return {};
    return {IsRouteNote(note) ? ActionKind::Route : ActionKind::Attack, note, note == "j.throw"};
}

inline bool RestartsInPlace(const char* character, short move) {
    for (const InPlaceRestart& row : kInPlaceRestarts) {
        if (row.move == move && character && std::strcmp(row.character, character) == 0) return true;
    }
    return false;
}

inline bool IsContinuationEntry(const char* character, short move, short frame) {
    for (const ContinuationEntry& row : kContinuationEntries) {
        if (row.move == move && frame >= row.frame && character &&
            std::strcmp(row.character, character) == 0) {
            return true;
        }
    }
    return false;
}

inline const char* HitstopLabelFor(const char* character, short move, int hitstop) {
    for (const HitstopLabel& row : kHitstopLabels) {
        if (row.move == move && hitstop >= row.minHitstop && character &&
            std::strcmp(row.character, character) == 0) {
            return row.label;
        }
    }
    return nullptr;
}

inline const char* FrameLabelFor(const char* character, short move, short frame) {
    for (const FrameLabel& row : kFrameLabels) {
        if (row.move == move && row.frame == frame && character &&
            std::strcmp(row.character, character) == 0) {
            return row.label;
        }
    }
    return nullptr;
}

inline bool EntityNamesMove(const char* entityNote, const std::string& move) {
    if (!entityNote || move.empty()) return false;
    std::string head(entityNote);
    const size_t space = head.find(' ');
    if (space != std::string::npos) head.erase(space);
    bool airOptional = false;
    if (head.compare(0, 4, "(j.)") == 0) {
        airOptional = true;
        head.erase(0, 4);
    }
    std::string motion;
    size_t start = 0;
    while (start <= head.size()) {
        size_t slash = head.find('/', start);
        if (slash == std::string::npos) slash = head.size();
        std::string alt = head.substr(start, slash - start);
        const bool bareButton = alt.size() == 1 && std::strchr("ABCDS", alt[0]) != nullptr;
        if (bareButton && !motion.empty()) {
            alt = motion + alt;
        } else if (!alt.empty()) {
            motion = alt;
            while (!motion.empty() && std::strchr("ABCDS", motion.back()) != nullptr) motion.pop_back();
        }
        if (!alt.empty() && (alt == move || (airOptional && "j." + alt == move))) return true;
        start = slash + 1;
    }
    return false;
}

// Offsets are from the player object.
struct SideSample {
    short move = 0;             // +0x08
    short frame = 0;            // +0x0A
    int comboCount = 0;         // +0x174
    int foeHpComboStart = 0;    // opponent +0x10C
    int hitsRemaining = 0;      // +0x16C
    int hitstop = 0;            // +0x14A
    int airDashCount = 0;       // +0x159
    // +0x168 and +0x3138/+0x313C/+0x3140 all zero.
    bool fresh = true;
    bool unknownAttack = false;
    // Own entity slots (+0x4D0, 64 x 0x98): slots that went live this tick, and one whose
    // contact resolved as a hit this tick (slot +0x80 == 3 or 7).
    unsigned long long entitySpawned = 0;
    int entityHit = 0;          // its pattern ID (slot +0x00), 0 = none
    int entityHitSlot = 0;
};

struct Entry {
    std::string note;
    const char* label = nullptr;
    short move = 0;
    unsigned serial = 0;
    int hits = 0;
    bool attack = false;
    bool quietWhiff = false;
    bool bodyHit = false;
    bool connected = false;
};

class Tracker {
public:
    static constexpr size_t kMaxEntries = 64;
    static constexpr size_t kRecentAttacks = 4;

    void Reset() {
        const unsigned revision = revision_ + 1;
        *this = Tracker();
        revision_ = revision;
    }

    unsigned Revision() const { return revision_; }
    bool Live() const { return live_; }
    unsigned long long EndedMs() const { return endedMs_; }

    void Update(const char* const characters[2], const SideSample samples[2], unsigned long long nowMs) {
        for (int side = 0; side < 2; ++side) UpdateSide(side, characters[side], samples[side], nowMs);
    }

    std::string Format(const char* (*translate)(const char*) = nullptr) const {
        const std::vector<Entry>& source = live_ ? logs_[owner_] : final_;
        const size_t shown = live_ ? ShownCount(source) : source.size();
        std::string out;
        for (size_t index = live_ ? head_ : 0; index < shown; ++index) {
            const Entry& entry = source[index];
            const bool whiff = entry.attack && !entry.connected;
            if (entry.note.empty() || entry.note.find_first_of("{}|") != std::string::npos) continue;
            if (whiff && (entry.quietWhiff || entry.note[0] == '#')) continue;
            if (!out.empty()) out += " > ";
            if (whiff) out += "(";
            AppendNote(out, entry.note);
            if (whiff) out += ")";
            if (entry.hits > 1) out += "(" + std::to_string(entry.hits) + ")";
            if (entry.label) {
                out += " {tone:accent|";
                out += translate ? translate(entry.label) : entry.label;
                out += "}";
            }
        }
        return out;
    }

private:
    struct Side {
        bool seen = false;
        bool acting = false;
        SideSample previous;
        unsigned slotSerial[64] = {};
    };

    static size_t ShownCount(const std::vector<Entry>& log) {
        for (size_t index = log.size(); index > 0; --index) {
            if (log[index - 1].connected) return index;
        }
        return 0;
    }

    static void AppendNote(std::string& out, const std::string& note) {
        const bool split = note.find(' ') == std::string::npos;
        size_t start = 0;
        for (;;) {
            const size_t slash = split ? note.find('/', start) : std::string::npos;
            out += "{input:";
            out.append(note, start, slash == std::string::npos ? std::string::npos : slash - start);
            out += "}";
            if (slash == std::string::npos) break;
            out += "/";
            start = slash + 1;
        }
    }

    bool Owns(int side) const { return live_ && owner_ == side; }

    static int LastAttack(const std::vector<Entry>& log) {
        for (size_t index = log.size(); index > 0; --index) {
            if (log[index - 1].attack) return static_cast<int>(index - 1);
        }
        return -1;
    }

    void Push(int side, short move, const MoveInfo& info) {
        std::vector<Entry>& log = logs_[side];
        const bool attack = info.kind == ActionKind::Attack;
        if (attack && !log.empty()) {
            Entry& last = log.back();
            if (last.attack && last.move == move && !last.connected) return;
            if (!last.attack && last.note == "66" && info.note.compare(0, 2, "66") == 0) log.pop_back();
        }
        if (log.size() >= kMaxEntries) return;
        Entry entry;
        entry.note = info.note;
        entry.move = move;
        entry.serial = ++serial_;
        entry.attack = attack;
        entry.quietWhiff = info.quietWhiff;
        log.push_back(entry);
        if (!Owns(side)) {
            while (log.size() > kRecentAttacks) log.erase(log.begin());
        }
    }

    void EndCombo(unsigned long long nowMs) {
        std::vector<Entry>& log = logs_[owner_];
        const size_t shown = ShownCount(log);
        final_.assign(log.begin() + (std::min)(head_, shown), log.begin() + shown);
        log.erase(log.begin(), log.begin() + shown);
        log.erase(std::remove_if(log.begin(), log.end(), [](const Entry& entry) { return !entry.attack; }),
                  log.end());
        while (log.size() > kRecentAttacks) log.erase(log.begin());
        live_ = false;
        endedMs_ = nowMs;
        ++revision_;
    }

    int EntityTarget(const std::vector<Entry>& log, const char* character, int pattern, unsigned serial) const {
        const char* entityNote = Mission::EntityNames::Lookup(character, pattern);
        for (size_t index = log.size(); index > 0; --index) {
            const Entry& entry = log[index - 1];
            if (entry.attack && EntityNamesMove(entityNote, entry.note)) return static_cast<int>(index - 1);
        }
        for (size_t index = log.size(); serial && index > 0; --index) {
            if (log[index - 1].attack && log[index - 1].serial == serial) return static_cast<int>(index - 1);
        }
        for (size_t index = log.size(); index > 0; --index) {
            const Entry& entry = log[index - 1];
            if (entry.attack && !entry.bodyHit) return static_cast<int>(index - 1);
        }
        return LastAttack(log);
    }

    void UpdateSide(int side, const char* character, const SideSample& sample, unsigned long long nowMs) {
        Side& state = sides_[side];
        const bool first = !state.seen;
        const SideSample previous = state.previous;
        state.seen = true;
        state.previous = sample;
        std::vector<Entry>& log = logs_[side];

        const bool moveChanged = first || sample.move != previous.move;
        const bool restarted = !moveChanged &&
            Mission::SequencePolicy::IsMoveInstanceEdge(sample.move, sample.frame, previous.move, previous.frame) &&
            (sample.fresh || RestartsInPlace(character, sample.move));
        const bool airDashed = !moveChanged && sample.airDashCount > previous.airDashCount;
        if (moveChanged || restarted || airDashed) {
            MoveInfo info = Classify(character, sample.move, sample.unknownAttack);
            if (moveChanged && IsContinuationEntry(character, sample.move, sample.frame)) info = {ActionKind::Fold, {}};
            if (info.kind == ActionKind::Attack && (moveChanged || restarted)) {
                Push(side, sample.move, info);
            } else if (info.kind == ActionKind::Route && (moveChanged || airDashed) && Owns(side)) {
                Push(side, sample.move, info);
            }
            state.acting = info.kind == ActionKind::Attack || (info.kind == ActionKind::Fold && state.acting);
        }
        for (int slot = 0; sample.entitySpawned && slot < 64; ++slot) {
            if (sample.entitySpawned >> slot & 1) {
                state.slotSerial[slot] = (state.acting && !log.empty()) ? log.back().serial : 0;
            }
        }

        if (!log.empty() && log.back().move == sample.move) {
            const char* label = FrameLabelFor(character, sample.move, sample.frame);
            if (!label && !first && sample.hitstop > previous.hitstop) {
                label = HitstopLabelFor(character, sample.move, sample.hitstop);
            }
            if (label && log.back().label != label) {
                log.back().label = label;
                ++revision_;
            }
        }
        if (first) return;

        const bool grew = sample.comboCount > previous.comboCount;
        const bool restartedCount = sample.comboCount > 0 &&
            (previous.comboCount == 0 ||
             (sample.foeHpComboStart != previous.foeHpComboStart &&
              (sample.comboCount < previous.comboCount ||
               (sample.comboCount == 1 && previous.comboCount == 1))));
        if (grew || restartedCount) {
            const bool starting = restartedCount || !Owns(side);
            if (starting) {
                if (live_) EndCombo(nowMs);
                owner_ = side;
                live_ = true;
                final_.clear();
            }
            int hits = restartedCount ? sample.comboCount : sample.comboCount - previous.comboCount;
            const bool body = sample.hitstop > previous.hitstop ||
                              sample.hitsRemaining < previous.hitsRemaining;

            int entityTarget = -1;
            int bodyTarget = -1;
            int entityHits = 0;
            if (sample.entityHit) {
                entityTarget = EntityTarget(log, character, sample.entityHit,
                                            state.slotSerial[sample.entityHitSlot & 63]);
                entityHits = (body && hits > 1) ? 1 : hits;
                hits -= entityHits;
            }
            if (entityTarget < 0 || hits > 0) {
                bodyTarget = LastAttack(log);
                if (bodyTarget < 0) {
                    MoveInfo info = Classify(character, sample.move, true);
                    if (info.kind != ActionKind::Attack) info = {ActionKind::Attack, "#" + std::to_string(sample.move)};
                    Push(side, sample.move, info);
                    bodyTarget = LastAttack(log);
                }
                if (entityTarget < 0) {
                    hits += entityHits;
                    entityHits = 0;
                }
            }
            if (starting) head_ = log.size();
            if (entityTarget >= 0) head_ = (std::min)(head_, static_cast<size_t>(entityTarget));
            if (bodyTarget >= 0) head_ = (std::min)(head_, static_cast<size_t>(bodyTarget));
            if (entityTarget >= 0) {
                log[entityTarget].hits += entityHits;
                log[entityTarget].connected = true;
            }
            if (bodyTarget >= 0) {
                log[bodyTarget].hits += hits;
                log[bodyTarget].connected = true;
                log[bodyTarget].bodyHit = log[bodyTarget].bodyHit || body;
            }
            ++revision_;
        } else if (Owns(side)) {
            if (sample.comboCount == 0) {
                EndCombo(nowMs);
            } else if (sample.comboCount < previous.comboCount) {
                const int target = LastAttack(log);
                if (target >= 0) {
                    log[target].hits = (std::max)(0, log[target].hits - (previous.comboCount - sample.comboCount));
                    ++revision_;
                }
            }
        }
    }

    Side sides_[2];
    std::vector<Entry> logs_[2];
    std::vector<Entry> final_;
    int owner_ = 0;
    size_t head_ = 0;
    bool live_ = false;
    unsigned long long endedMs_ = 0;
    unsigned revision_ = 0;
    unsigned serial_ = 0;
};

}
