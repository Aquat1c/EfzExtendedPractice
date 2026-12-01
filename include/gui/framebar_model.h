#pragma once

#include <cstdint>
#include <string>

namespace FrameBar::Model {

enum class Kind : uint8_t { Blank, Free, Startup, Active, Recovery, GuardStun, HitStun, Busy, Jump, Landing };

enum : uint16_t {
    kFree = 1,
    kFrozen = 2,
    kContact = 4,
    kAirborne = 8,
    kProjectile = 16,
    kProjectileHit = 32,
    kStrikeInvuln = 64,
    kCancelled = 128,
};

struct TickSide {
    Kind kind = Kind::Blank;
    uint16_t flags = 0;
    short moveId = 0;
};

struct Tick {
    bool screenFlash = false;
    TickSide side[2];
};

constexpr int kTicksPerFrame = 3;
constexpr uint32_t kRingTicks = 2048;
constexpr int kCells = 80;
constexpr int kStretchGapFrames = 20;
constexpr int kIdleClearFrames = 600;

class Ring {
public:
    void Clear() { next_ = 0; }
    void Push(const Tick& t) { ticks_[next_ % kRingTicks] = t; ++next_; }
    uint32_t Count() const { return next_; }
    const Tick* At(uint32_t serial) const {
        if (serial >= next_ || next_ - serial > kRingTicks) return nullptr;
        return &ticks_[serial % kRingTicks];
    }
private:
    Tick ticks_[kRingTicks]{};
    uint32_t next_ = 0;
};

inline bool Idle(const Tick& t) {
    for (const TickSide& s : t.side)
        if (s.kind != Kind::Free || (s.flags & (kAirborne | kProjectile | kContact))) return false;
    return true;
}

inline bool Collapsed(const Tick& t, const Tick* prev) {
    if (!prev) return false;
    for (int i = 0; i < 2; ++i) {
        const TickSide& s = t.side[i];
        if (!(s.flags & kFrozen) || (s.flags & kContact)) return false;
        if (s.moveId != prev->side[i].moveId || s.kind != prev->side[i].kind) return false;
    }
    return true;
}

inline int Priority(Kind k) {
    switch (k) {
        case Kind::Active: return 9;
        case Kind::HitStun: case Kind::GuardStun: return 8;
        case Kind::Startup: case Kind::Recovery: return 7;
        case Kind::Busy: return 6;
        case Kind::Jump: case Kind::Landing: return 5;
        case Kind::Free: return 4;
        default: return 0;
    }
}

struct ViewCell {
    Kind kind[2] = {Kind::Blank, Kind::Blank};
    bool frozen[2] = {false, false};
    uint8_t units[2] = {0, 0};
    uint16_t flags[2] = {0, 0};
    bool seam = false;
    bool flashSeam = false;
    uint32_t newest = 0;
    int ticks = 0;
};

struct Number {
    bool shown = false;
    int attacker = 0;
    int contact = 0;
    bool hasRecovery = false;
    int recovery = 0;
    bool hasLanding = false;
    int landing = 0;
    bool gap = false;
    int gapTicks = 0;
};

struct View {
    int count = 0;
    bool perFrame = true;
    bool clipped = false;
    ViewCell cells[kCells];
    Number number;
};

constexpr uint32_t kRecoveryLookback = 700;

namespace Detail {

inline int CountTicks(const Ring& ring, uint32_t from, uint32_t to) {
    int n = 0;
    for (uint32_t s = from; s < to; ++s) {
        const Tick* t = ring.At(s);
        if (t && !t->screenFlash) ++n;
    }
    return n;
}

inline int Between(const Ring& ring, uint32_t a, uint32_t b) {
    return b >= a ? CountTicks(ring, a, b) : -CountTicks(ring, b, a);
}

inline bool FirstWhere(const Ring& ring, uint32_t from, uint32_t end, int side, bool ground, uint32_t& out) {
    for (uint32_t s = from; s < end; ++s) {
        const Tick* t = ring.At(s);
        if (!t) return false;
        const TickSide& x = t->side[side];
        if ((x.flags & kFree) && (!ground || !(x.flags & kAirborne))) { out = s; return true; }
    }
    return false;
}

inline bool Exchange(const Ring& ring, uint32_t contact, int attacker, uint32_t end, Number& out, uint32_t& resolvedAt) {
    const int defender = 1 - attacker;
    uint32_t fa = 0, fd = 0;
    if (!FirstWhere(ring, contact, end, attacker, false, fa) || !FirstWhere(ring, contact, end, defender, false, fd))
        return false;
    out = Number{};
    out.shown = true;
    out.attacker = attacker;
    out.contact = Between(ring, fa, fd);
    resolvedAt = fa > fd ? fa : fd;
    const Tick* before = contact ? ring.At(contact - 1) : nullptr;
    if (before && (before->side[attacker].flags & kFree)) {
        uint32_t run = contact - 1;
        while (run > 0 && contact - run < kRecoveryLookback) {
            const Tick* t = ring.At(run - 1);
            if (!t || !(t->side[attacker].flags & kFree)) break;
            --run;
        }
        const Tick* edge = run ? ring.At(run - 1) : nullptr;
        if (edge && !(edge->side[attacker].flags & kFree)) {
            out.hasRecovery = true;
            out.recovery = Between(ring, run, fd);
        }
    }
    uint32_t ga = 0, gd = 0;
    if (FirstWhere(ring, contact, end, attacker, true, ga) && FirstWhere(ring, contact, end, defender, true, gd)) {
        const int landing = Between(ring, ga, gd);
        if (landing != out.contact) {
            out.hasLanding = true;
            out.landing = landing;
            if (ga > resolvedAt) resolvedAt = ga;
            if (gd > resolvedAt) resolvedAt = gd;
        }
    }
    return true;
}

}

inline View BuildView(const Ring& ring, bool perFrame) {
    View view;
    const uint32_t count = ring.Count();
    if (!count) return view;
    const uint32_t head = count - 1;
    const int cellTicks = perFrame ? kTicksPerFrame : 1;

    uint32_t lastBusy = head;
    uint32_t idle = 0;
    for (;;) {
        const Tick* t = ring.At(lastBusy);
        if (!t) return view;
        if (!Idle(*t)) break;
        if (++idle >= static_cast<uint32_t>(kIdleClearFrames * kTicksPerFrame) || lastBusy == 0) return view;
        --lastBusy;
    }

    uint32_t start = lastBusy;
    uint32_t gap = 0;
    const uint32_t gapTicks = static_cast<uint32_t>(kStretchGapFrames * kTicksPerFrame);
    for (uint32_t s = lastBusy; s > 0;) {
        --s;
        const Tick* t = ring.At(s);
        if (!t) break;
        if (Idle(*t)) {
            if (++gap >= gapTicks) break;
        } else {
            gap = 0;
            start = s;
        }
    }

    ViewCell ringCells[kCells];
    int total = 0;
    ViewCell cur;
    bool open = false;
    bool pendingSeam = false;
    bool busyClosed = false;
    bool prevFlash = false;
    auto close = [&]() {
        if (!open) return false;
        ringCells[total % kCells] = cur;
        ++total;
        open = false;
        const bool last = busyClosed;
        if (cur.newest >= lastBusy) busyClosed = true;
        return last;
    };
    for (uint32_t s = start; s <= head; ++s) {
        const Tick* t = ring.At(s);
        if (!t) break;
        const Tick* prev = s ? ring.At(s - 1) : nullptr;
        const bool flashStart = t->screenFlash && !prevFlash;
        prevFlash = t->screenFlash;
        if (Collapsed(*t, prev)) { pendingSeam = true; continue; }
        if (open && cur.ticks >= cellTicks && close()) break;
        if (!open) {
            cur = ViewCell{};
            cur.frozen[0] = cur.frozen[1] = true;
            cur.seam = pendingSeam;
            pendingSeam = false;
            open = true;
        }
        if (flashStart) cur.flashSeam = true;
        for (int i = 0; i < 2; ++i) {
            const TickSide& x = t->side[i];
            if (Priority(x.kind) > Priority(cur.kind[i])) cur.kind[i] = x.kind;
            if (!(x.flags & kFrozen)) { cur.frozen[i] = false; ++cur.units[i]; }
            cur.flags[i] = static_cast<uint16_t>((cur.flags[i] & ~kFree) | x.flags);
        }
        cur.newest = s;
        ++cur.ticks;
    }
    if (open) close();

    view.perFrame = perFrame;
    view.clipped = total > kCells;
    view.count = total < kCells ? total : kCells;
    const int first = total - view.count;
    for (int i = 0; i < view.count; ++i) view.cells[i] = ringCells[(first + i) % kCells];

    uint32_t resolvedAt = 0;
    bool haveNumber = false;
    for (uint32_t s = head + 1; s > start;) {
        --s;
        const Tick* t = ring.At(s);
        if (!t) break;
        const bool c0 = (t->side[0].flags & kContact) != 0, c1 = (t->side[1].flags & kContact) != 0;
        if (!c0 && !c1) continue;
        Number n;
        uint32_t at = 0;
        if (Detail::Exchange(ring, s, c0 ? 0 : 1, head + 1, n, at)) {
            view.number = n;
            resolvedAt = at;
            haveNumber = true;
            break;
        }
    }

    for (int side = 0; side < 2; ++side) {
        uint32_t holeStart = 0;
        int state = 0;
        for (uint32_t s = start; s <= head; ++s) {
            const Tick* t = ring.At(s);
            if (!t) break;
            const Kind k = t->side[side].kind;
            if (k == Kind::GuardStun) {
                if (state == 2 && (!haveNumber || s > resolvedAt)) {
                    view.number = Number{};
                    view.number.shown = true;
                    view.number.attacker = 1 - side;
                    view.number.gap = true;
                    view.number.gapTicks = Detail::CountTicks(ring, holeStart, s);
                    resolvedAt = s;
                    haveNumber = true;
                }
                state = 1;
            } else if (k == Kind::Free && !(t->side[side].flags & kAirborne)) {
                if (state == 1) { state = 2; holeStart = s; }
            } else if (state == 2 || state == 1) {
                state = 0;
            }
        }
    }
    return view;
}

inline std::string FormatTicks(int ticks, bool sign) {
    const int a = ticks < 0 ? -ticks : ticks;
    std::string out = ticks < 0 ? "-" : (sign && ticks > 0 ? "+" : "");
    out += std::to_string(a / kTicksPerFrame);
    if (a % kTicksPerFrame == 1) out += ".33";
    else if (a % kTicksPerFrame == 2) out += ".66";
    return out;
}

inline std::string FormatNumber(const Number& n, bool perFrame) {
    if (!n.shown) return {};
    auto fmt = [perFrame](int ticks) { return perFrame ? FormatTicks(ticks, true) : (ticks > 0 ? "+" : "") + std::to_string(ticks); };
    if (n.gap) return "Gap " + (perFrame ? FormatTicks(n.gapTicks, false) : std::to_string(n.gapTicks));
    std::string out = fmt(n.contact);
    if (n.hasRecovery && n.recovery != n.contact) out += " (" + fmt(n.recovery) + ")";
    if (n.hasLanding) out += " / " + fmt(n.landing);
    return out;
}

struct Parts { int startup = 0, active = 0, recovery = 0; };
inline Parts ToFrames(int startup, int active, int recovery) {
    auto f = [](int t) { return (t + kTicksPerFrame - 1) / kTicksPerFrame; };
    const int lastActive = startup + active - 1;
    return { f(startup), f(lastActive) - f(startup) + 1, f(lastActive + recovery) - f(lastActive) };
}

inline int RunEnd(const View& v, int row, int first) {
    int end = first + 1;
    while (end < v.count && v.cells[end].kind[row] == v.cells[first].kind[row]
           && !(v.cells[end].flags[row] & kCancelled)) ++end;
    return end;
}

inline bool RunLabelled(const View& v, int row, int first, int end) {
    const Kind k = v.cells[first].kind[row];
    if (k == Kind::Blank) return false;
    if (k == Kind::Free)
        return first > 0 && end < v.count && v.cells[first - 1].kind[row] == Kind::GuardStun
            && v.cells[end].kind[row] == Kind::GuardStun;
    return end - first >= 3;
}

inline int RunLength(const View& v, int row, int first, int end) {
    int n = 0;
    for (int i = first; i < end; ++i) n += v.cells[i].units[row];
    return v.perFrame ? (n + 1) / kTicksPerFrame : n;
}

constexpr float kBarX = 80.0f, kBarY = 382.0f, kCellW = 5.0f, kCellH = 9.0f, kPitch = 6.0f, kRowPitch = 11.0f;
constexpr float kTextY = 368.0f, kTextH = 13.0f;
constexpr float kPlateX0 = 76.0f, kPlateY0 = 366.0f, kPlateX1 = 564.0f, kPlateY1 = 404.0f;

inline Kind KindFromLetter(char c) {
    switch (c) {
        case 'F': return Kind::Free; case 'S': return Kind::Startup; case 'A': return Kind::Active;
        case 'R': return Kind::Recovery; case 'G': return Kind::GuardStun; case 'H': return Kind::HitStun;
        case 'B': return Kind::Busy; case 'J': return Kind::Jump; case 'L': return Kind::Landing;
        default: return Kind::Blank;
    }
}

inline View FromPattern(const char* p1, const char* p2, const char* f1 = nullptr, const char* f2 = nullptr) {
    View v;
    const char* rows[2] = {p1, p2};
    const char* flags[2] = {f1, f2};
    for (int r = 0; r < 2; ++r) {
        for (int i = 0; rows[r] && rows[r][i] && i < kCells; ++i) {
            const char c = rows[r][i];
            const bool frozen = c >= 'a' && c <= 'z';
            ViewCell& cell = v.cells[i];
            cell.kind[r] = KindFromLetter(frozen ? static_cast<char>(c - 'a' + 'A') : c);
            cell.frozen[r] = frozen;
            cell.units[r] = frozen ? 0 : kTicksPerFrame;
            cell.ticks = kTicksPerFrame;
            const char f = flags[r] && flags[r][i] ? flags[r][i] : '.';
            cell.flags[r] = f == 'I' ? kStrikeInvuln : f == 'p' ? kProjectile : f == 'P' ? kProjectileHit
                          : f == 'C' ? kCancelled : 0;
            if (i + 1 > v.count) v.count = i + 1;
        }
    }
    return v;
}

inline int PickCell(const View& v, float x, float y) {
    if (y < kBarY - 1.0f || y >= kBarY + kRowPitch + kCellH + 1.0f || x < kBarX) return -1;
    const int i = static_cast<int>((x - kBarX) / kPitch);
    return i >= 0 && i < v.count ? i : -1;
}

}
