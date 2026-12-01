#pragma once

namespace MoveTiming {

struct Record {
    short moveId = 0;
    const char* label = nullptr;
    int startup = 0;
    int active = 0;
    int recovery = 0;
    bool valid = false;
    bool hasActive = false;
    bool interrupted = false;
};

struct Tick {
    bool inAttack = false;
    bool interrupted = false;
    short moveId = 0;
    const char* label = nullptr; // must outlive the tracker
    bool isCommand = false;
    bool hitActive = false;
    bool boxesPresent = false;
    bool contact = false;
};

inline bool ActiveThisTick(bool hitActive, bool contact, bool contactedEarlier, bool boxesPresent) {
    return hitActive || contact || (contactedEarlier && boxesPresent);
}

inline bool SideFrozen(short ownHitstop, short opponentFlash) {
    return ownHitstop > 0 || opponentFlash > 0;
}

inline bool StartsNewRecord(bool hasRow, bool rowIsInput, bool attackClass) {
    return hasRow ? rowIsInput : attackClass;
}

inline bool ReadsAsThrown(int contactLatch, bool thrownMove, bool attacking) {
    return thrownMove || (contactLatch == 6 && !attacking);
}

class Tracker {
public:
    void Reset() { *this = Tracker{}; }

    void Feed(const Tick& t) {
        if (!t.inAttack) {
            if (running_) Finish(t.interrupted);
            return;
        }
        if (running_ && t.moveId != currentMove_) {
            currentMove_ = t.moveId;
            currentLabel_ = t.label;
            if (t.isCommand) Finish(false);
        }
        if (!running_) Begin(t);

        const bool active = ActiveThisTick(t.hitActive, t.contact, contacted_, t.boxesPresent);
        if (t.contact) contacted_ = true;
        if (active) {
            if (!current_.hasActive) {
                current_.hasActive = true;
                current_.moveId = t.moveId;
                current_.label = t.label;
                current_.startup = elapsed_ + 1;
                current_.active = 1;
                current_.valid = true;
            } else {
                ++current_.active;
                current_.recovery = 0;
            }
            latest_ = current_;
        } else if (current_.hasActive) {
            ++current_.recovery;
            latest_ = current_;
        } else {
            ++elapsed_;
        }
    }

    const Record& Latest() const { return latest_; }

private:
    void Begin(const Tick& t) {
        running_ = true;
        current_ = Record{};
        current_.moveId = t.moveId;
        current_.label = t.label;
        currentMove_ = t.moveId;
        currentLabel_ = t.label;
        elapsed_ = 0;
        contacted_ = false;
    }

    void Finish(bool interrupted) {
        running_ = false;
        if (current_.hasActive) {
            current_.interrupted = interrupted;
            latest_ = current_;
        } else if (!interrupted && elapsed_ > 0) {
            current_.recovery = elapsed_;
            current_.valid = true;
            latest_ = current_;
        }
    }

    Record latest_{};
    Record current_{};
    short currentMove_ = 0;
    const char* currentLabel_ = nullptr;
    int elapsed_ = 0;
    bool running_ = false;
    bool contacted_ = false;
};

}
