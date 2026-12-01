namespace HelpMoves {

namespace PA = ::PaletteEditor;
namespace M = FrameBar::Model;
namespace P = MoveList;

constexpr int kMaxMoves = 256;
constexpr int kMaxRows = kMaxMoves * 2 + MoveList::kGroupCount + 4;
constexpr int kMaxSteps = 6144;
constexpr int kMaxObjects = 1024;
constexpr float kStageHalf = 300.0f;
constexpr float kOpponentX = 160.0f;
constexpr const char* kDummy = "akane";
constexpr const char* kEffects = "#effect";
const char* const kGroupNames[MoveList::kGroupCount] = {
    "NORMALS", "COMMAND NORMALS", "DASH NORMALS", "THROWS", "SPECIALS", "SUPERS", "MOVEMENT", "OTHER"};
const char* const kSides[] = {"P1", "P2"};
const char* const kRumiWeapon[] = {"SHINAI", "BARE"};
const char* const kIkumiForm[] = {"NORMAL", "GENOCIDE"};
const char* const kDoppelForm[] = {"NORMAL", "GOLD"};
const char* const kSpeeds[] = {"1/1", "1/2", "1/4"};

struct Cast {
    const char* resource;
    const PA::CharacterAssets* assets;
};

struct Track {
    std::vector<short> anim, frame, tick;
    std::vector<signed char> facing;
    std::vector<char> held;
    std::vector<unsigned char> look;
    std::vector<ImVec2> pos;
    std::vector<std::array<float, 4>> shared;
    bool cut = false;
    int size() const { return static_cast<int>(anim.size()); }
    void Resize(int n) {
        anim.resize(n);
        frame.resize(n);
        tick.resize(n);
        facing.resize(n);
        held.resize(n);
        look.resize(n);
        pos.resize(n);
        shared.resize(n);
    }
};

struct Opponent {
    std::vector<short> anim, frame;
    std::vector<signed char> facing;
    std::vector<ImVec2> pos;
    int size() const { return static_cast<int>(anim.size()); }
};

struct Data {
    int startup = 0, active = 0, recovery = 0, total = 0, damage = 0, steps = 0;
    std::string pattern, invuln;
    std::vector<char> hit;
};

struct Object {
    int start = 0;
    bool effect = false, screen = false;
    Track track;
};

struct Scene {
    bool ready = false;
    int mainStart = 0, length = 0, frozenSteps = 0;
    Track player;
    Opponent held, dummy;
    std::vector<Object> objects;
    std::vector<int> statuses, ghosts;
    Data data;
    int shot = -1, shotStart = -1;
    Data shotData;
    std::string flags;
};

struct Entry {
    int anim = 0;
    const char* label = "";
    const char* sub = nullptr;
    const char* version = "";
    const char* note = nullptr;
    MoveList::Group group = MoveList::Group::Other;
    bool ready = false;
    Scene whiff, hit;
    int startup = 0, active = 0, recovery = 0;
    std::string value;
};

struct State {
    int side = 0, loadedSide = -1, table = 0, loadedTable = -1, gold = 0, loadedGold = -1;
    DWORD lastCheck = 0;
    std::string resource, error;
    PA::CharacterAssets assets, dummy, effects;
    PA::Palette256 colors{}, dummyColors{}, effectColors{};
    std::vector<Entry> moves;
    std::vector<std::vector<int>> rows;
    std::vector<char> open;
    int rowMove[kMaxRows]{};
    bool rowHead[kMaxRows]{}, onHead = false;
    int generation = 0, selected = -1, frameShown = 1, lastDetail = -100, lastAdvance = -1;
    double clock = 0;
    int speed = 0;
    bool playing = true, boxes = true, scrubbing = false, withDummy = false;
} g;

struct Texture {
    IDirect3DTexture9* value = nullptr;
    void* device = nullptr;
    int width = 0, height = 0;
    void Release() { if (value) value->Release(); value = nullptr; device = nullptr; }
};
std::map<std::pair<const void*, int>, Texture> s_cache;

void ReleaseCache() {
    for (auto& entry : s_cache) entry.second.Release();
    s_cache.clear();
}

const char* Intern(const std::string& text) {
    static std::set<std::string> pool;
    return pool.insert(text).first->c_str();
}

bool Empty(const PA::AnimationFrame::Box& b) { return b.right <= b.left || b.bottom <= b.top; }
bool Attacks(const PA::AnimationFrame& f) {
    for (int k : {3, 7, 8, 9}) if (!Empty(f.boxes[k])) return true;
    return false;
}
bool StrikeInvulnerable(const PA::AnimationFrame& f) { return (f.flags2 & 0x20) != 0; }
int Steps(const PA::AnimationFrame& f) { return (std::max)(1, f.durationFrames * 3); }

int AnimIndex(const PA::CharacterAssets& assets, int id) {
    for (int i = 0; i < static_cast<int>(assets.animations.size()); ++i)
        if (assets.animations[i].id == id && !assets.animations[i].frames.empty()) return i;
    return -1;
}

const P::Program* FindProgram(const char* resource, int kind, int id) {
    const P::Program* fallback = nullptr;
    for (const auto& p : P::kPrograms) {
        if (p.kind != kind || p.id != id || std::strcmp(p.resource, resource) != 0) continue;
        if (p.table == g.table) return &p;
        fallback = &p;
    }
    return fallback;
}

struct Sim;
struct Request {
    int kind = 0, index = 0;
    Sim* actor = nullptr;
};

unsigned long long g_written = 0;
int g_become = -1;
long g_stepBudget = 0;
Sim* g_actor = nullptr;
ImVec2 g_target{kOpponentX, 0};
std::vector<Request> g_requests;

void Apply(unsigned start, unsigned count, float* v) {
    for (unsigned i = start; i < start + count; ++i) {
        const auto& op = P::kProgramOps[i];
        if (op.kind == 3) { g_become = static_cast<int>(op.value); continue; }
        if (op.kind == 4 || op.kind == 5) {
            if (g_actor) g_requests.push_back(Request{op.kind, static_cast<int>(op.value), g_actor});
            continue;
        }
        const float value = op.src < P::kVarCount ? v[op.src] : op.value;
        if (op.kind == 0) v[op.var] = value;
        else if (op.kind == 1) v[op.var] += value;
        else v[op.var] *= value;
        g_written |= 1ull << op.var;
    }
}

bool Holds(const P::ProgramRule& r, const float* v) {
    for (unsigned i = r.condStart; i < r.condStart + r.condCount; ++i) {
        const auto& c = P::kProgramConds[i];
        const float a = v[c.var];
        const bool ok = c.op == 0 ? a == c.value : c.op == 1 ? a != c.value : c.op == 2 ? a < c.value
                      : c.op == 3 ? a <= c.value : c.op == 4 ? a > c.value : a >= c.value;
        if (!ok) return false;
    }
    return true;
}

void Trim(const Cast& cast, Track& track) {
    int lastChange = 0, lastHit = -1;
    for (int t = 0; t < track.size(); ++t) {
        if (t && (track.anim[t] != track.anim[t - 1] || track.frame[t] != track.frame[t - 1])) lastChange = t;
        if (Attacks(cast.assets->animations[track.anim[t]].frames[track.frame[t]])) lastHit = t;
    }
    const bool stalled = lastChange < track.size() - 1;
    const int keep = stalled ? lastChange + 30 : (std::max)(lastHit + 60, 192);
    track.Resize((std::min)(track.size(), (std::max)(1, keep)));
    track.cut = true;
}

struct RunIn {
    Cast cast;
    int kind = 0;
    std::vector<int> chain;
    ImVec2 start{0, 0}, velocity{0, 0};
    float facing = 1.0f;
    const Track* owner = nullptr;
    int ownerStep = 0, maxSteps = kMaxSteps;
    Opponent* opponent = nullptr;
    int* mainStart = nullptr;
    float originX = 0.0f, mapFacing = 1.0f;
    bool ignoreFlash = false, idle = false;
    int effectType = -1, index = 0, blend = 0, layer = 1;
};

struct Sim {
    RunIn in;
    const PA::CharacterAssets* A = nullptr;
    float v[MoveList::kVarCount] = {};
    const P::Program* p = nullptr;
    size_t link = 0;
    int animIndex = -1, t = 0, otick = 0, freeze = 0, blend = 0, layer = 1;
    std::vector<const P::ProgramLook*> looks;
    bool done = false;
    Track out;

    explicit Sim(const RunIn& input) : in(input), A(input.cast.assets), blend(input.blend), layer(input.layer) {
        using namespace MoveList;
        v[kX] = in.start.x;
        v[kY] = in.start.y;
        v[kVx] = in.velocity.x;
        v[kVy] = in.velocity.y;
        v[kFacing] = in.facing;
        v[kOp] = -1.0f;
        v[kOfacing] = -1.0f;
        v[kGold] = g.gold ? 1.0f : 0.0f;
        animIndex = in.chain.empty() ? -1 : in.chain[0];
        if (in.mainStart) *in.mainStart = 0;
        p = animIndex >= 0 ? FindProgram(in.cast.resource, in.kind, A->animations[animIndex].id) : nullptr;
        Enter();
        done = animIndex < 0;
    }

    void Enter() {
        using namespace MoveList;
        v[kHit] = p && p->assumeHit ? 1.0f : 0.0f;
        v[kLatch] = 0;
        v[kTrim] = 0;
        if (!p || !p->writesHits) v[kHits] = 1;
        g_actor = this;
        if (p) Apply(p->initStart, p->initCount, v);
        looks.clear();
        if (animIndex < 0) return;
        Looks(A->animations[animIndex].id, false, [&](const P::ProgramLook& l) { looks.push_back(&l); });
        if (in.kind != 0) return;
        bool kept = !looks.empty();
        Looks(A->animations[animIndex].id, true, [&](const P::ProgramLook& l) { kept = true; blend = l.blend; });
        if (!kept) blend = 0;
    }
    template <typename F> void Looks(int id, bool morph, F&& f) const {
        if (in.kind == 2) return;
        for (const auto& l : P::kProgramLooks)
            if (l.kind == in.kind && l.morph == morph && l.id == id && !std::strcmp(l.resource, in.cast.resource)) f(l);
    }
    bool Become(int id) {
        using namespace MoveList;
        animIndex = AnimIndex(*A, id);
        p = FindProgram(in.cast.resource, in.kind, id);
        v[kFrame] = 0;
        v[kTick] = 0;
        Enter();
        Looks(id, true, [&](const P::ProgramLook& l) {
            if (l.blend >= 0) blend = l.blend;
            if (l.layer >= 0) layer = l.layer;
        });
        return animIndex >= 0;
    }
    bool ChainNext(int step) {
        using namespace MoveList;
        if (link + 1 >= in.chain.size()) return false;
        animIndex = in.chain[++link];
        p = FindProgram(in.cast.resource, in.kind, A->animations[animIndex].id);
        for (int k : {kFrame, kTick, kVx, kVy, kAx, kAy, kC0, kC1, kC2, kC3, kLoops}) v[k] = 0;
        if (in.mainStart && link + 1 == in.chain.size()) *in.mainStart = step;
        Enter();
        return true;
    }
    bool Rules(int phase) {
        bool advance = true;
        g_become = -1;
        g_actor = this;
        if (!p) return advance;
        for (unsigned r = p->ruleStart; r < p->ruleStart + p->ruleCount; ++r) {
            const auto& rule = MoveList::kProgramRules[r];
            if (rule.phase != phase || !Holds(rule, v)) continue;
            Apply(rule.opStart, rule.opCount, v);
            if (rule.noAdvance) advance = false;
        }
        return advance;
    }
    int Morph() {
        if (g_become < 0) return 0;
        const int id = g_become;
        g_become = -1;
        return Become(id) ? 2 : 1;
    }
    float AbsX(float x) const { return in.originX + in.mapFacing * x; }
    ImVec2 WorldPos() const { return ImVec2(AbsX(v[MoveList::kX]), v[MoveList::kY]); }
    void Nudge(float dx) {
        v[MoveList::kX] += dx * in.mapFacing;
        ClampStage();
    }
    void ClampStage() {
        using namespace MoveList;
        const float ax = AbsX(v[kX]);
        const float cx = (std::clamp)(ax, -kStageHalf, kStageHalf);
        if (cx != ax) v[kX] = (cx - in.originX) * in.mapFacing;
    }
    int Leave() {
        using namespace MoveList;
        const int frame = static_cast<int>(v[kFrame]);
        if (frame >= 0 && frame < 999) return 0;
        const int end = p && p->exit != 255 ? p->exit : (p ? p->end : kNeutral);
        const int arg = p && p->exit != 255 ? p->exitArg : (p ? p->arg : 0);
        if (frame < 0 || end != kNext) return 1;
        return Become(arg) ? 2 : 1;
    }
    bool Finish() {
        done = true;
        return false;
    }
    bool EndOrChain() { return ChainNext(t) ? true : Finish(); }

    const PA::AnimationFrame& Frame() const {
        const auto& frames = A->animations[animIndex].frames;
        return frames[(std::clamp)(static_cast<int>(v[MoveList::kFrame]), 0, static_cast<int>(frames.size()) - 1)];
    }

    void Record(bool heldStep) {
        using namespace MoveList;
        const int count = static_cast<int>(A->animations[animIndex].frames.size());
        v[kFrame] = static_cast<float>((std::clamp)(static_cast<int>(v[kFrame]), 0, count - 1));
        out.anim.push_back(static_cast<short>(animIndex));
        out.frame.push_back(static_cast<short>(v[kFrame]));
        out.tick.push_back(static_cast<short>((std::min)(v[kTick], 32767.0f)));
        out.facing.push_back(static_cast<signed char>(v[kFacing] < 0 ? -1 : 1));
        out.held.push_back(heldStep ? 1 : 0);
        const size_t n = out.frame.size();
        const bool entered = n < 2 || out.frame[n - 1] != out.frame[n - 2] || out.anim[n - 1] != out.anim[n - 2];
        for (const P::ProgramLook* l : looks) {
            const bool now = l->when == 0 ? entered && out.frame[n - 1] == (l->arg < 0 ? count - 1 : l->arg)
                           : l->when == 1 ? v[kTick] > l->arg
                           : v[kY] >= 0 && !out.pos.empty() && out.pos.back().y < 0;
            if (!now) continue;
            if (l->blend >= 0) blend = l->blend;
            if (l->layer >= 0) layer = l->layer;
        }
        out.look.push_back(static_cast<unsigned char>(blend | layer << 4));
        out.pos.push_back(ImVec2(v[kX], v[kY]));
        out.shared.push_back({v[kG0], v[kG1], v[kG2], v[kG3]});
        if (in.opponent) {
            const int oa = v[kOp] >= 0 ? AnimIndex(g.dummy, static_cast<int>(v[kOp])) : -1;
            const int of = oa >= 0 ? (std::clamp)(static_cast<int>(v[kOf]), 0,
                                                  static_cast<int>(g.dummy.animations[oa].frames.size()) - 1) : 0;
            in.opponent->anim.push_back(static_cast<short>(oa));
            in.opponent->frame.push_back(static_cast<short>(of));
            in.opponent->facing.push_back(static_cast<signed char>(v[kOfacing] < 0 ? -1 : 1));
            in.opponent->pos.push_back(ImVec2(v[kOx], v[kOy]));
        }
    }

    bool Hold() {
        if (done || animIndex < 0) return false;
        Record(true);
        ++t;
        return true;
    }

    bool Step() {
        using namespace MoveList;
        if (done || animIndex < 0 || t >= in.maxSteps || (in.kind != 2 && --g_stepBudget < 0)) return Finish();
        const int step = t++;
        const auto& anim = A->animations[animIndex];
        const int count = static_cast<int>(anim.frames.size());
        v[kT] = static_cast<float>(step);
        if (in.owner && in.owner->size()) {
            const int o = (std::min)(in.ownerStep + step, in.owner->size() - 1);
            v[kPx] = in.owner->pos[o].x;
            v[kPy] = in.owner->pos[o].y;
            for (int k = 0; k < 4; ++k) v[kG0 + k] = in.owner->shared[o][k];
        } else {
            v[kPx] = v[kX];
            v[kPy] = v[kY];
        }
        const float ax = AbsX(v[kX]);
        v[kSx] = ax;
        v[kTx] = (g_target.x - ax) * in.mapFacing;
        v[kTy] = g_target.y;
        v[kGoal] = static_cast<float>(A->animations[in.chain.back()].id);
        v[kWall] = ax <= -kStageHalf ? -1.0f : (ax >= kStageHalf ? 1.0f : 0.0f);
        Record(false);
        g_written = 0;
        const bool advance = Rules(0);
        int left = Morph();
        if (left == 1) return Finish();
        if (left == 2) return true;
        left = Leave();
        if (left == 1) return EndOrChain();
        if (left == 2) return true;
        if (advance) {
            int frame = static_cast<int>(v[kFrame]);
            int tick = static_cast<int>((std::min)(v[kTick], 1.0e6f)) + 1;
            const bool next = frame < count && tick >= (std::max)(1, Steps(anim.frames[frame]) - static_cast<int>(v[kTrim]));
            if (next) { tick = 0; ++frame; }
            v[kTick] = static_cast<float>(tick);
            v[kFrame] = static_cast<float>(frame);
            if (next) {
                Rules(1);
                left = Morph();
                if (left == 1) return Finish();
                if (left == 2) return true;
                left = Leave();
                if (left == 1) return EndOrChain();
                if (left == 2) return true;
            }
        }
        if (static_cast<int>(v[kFrame]) >= count) {
            const int end = p ? p->end : (in.kind == 0 ? kNeutral : kDespawn);
            if (end == kNeutral || end == kDespawn) {
                if (!in.idle) return EndOrChain();
                v[kFrame] = 0;
                v[kTick] = 0;
            } else if (end == kLoop) {
                v[kLoops] += 1.0f;
                if (p->times >= 0 && v[kLoops] > p->times) return EndOrChain();
                v[kFrame] = 0;
                v[kTick] = 0;
            } else if (end == kHold) {
                v[kFrame] = static_cast<float>(count - 1);
                v[kTick] = 0;
            } else if (end == kGoto) {
                v[kFrame] = static_cast<float>(p->arg);
                v[kTick] = 0;
            } else if (!Become(p->arg)) {
                return Finish();
            }
        }
        if (p && p->physics) {
            v[kX] += v[kVx];
            v[kY] += v[kVy];
            if (in.kind == 0 && v[kY] > 0) v[kY] = 0;
        }
        if (in.kind == 0) ClampStage();
        if (in.opponent && v[kOp] >= 0) {
            const int oa = AnimIndex(g.dummy, static_cast<int>(v[kOp]));
            if (g_written & ((1ull << kOp) | (1ull << kOf))) otick = 0;
            if (oa >= 0 && !(g_written & ((1ull << kOp) | (1ull << kOf)))) {
                const auto& frames = g.dummy.animations[oa].frames;
                int of = (std::clamp)(static_cast<int>(v[kOf]), 0, static_cast<int>(frames.size()) - 1);
                if (++otick >= Steps(frames[of])) { otick = 0; of = (of + 1) % static_cast<int>(frames.size()); }
                v[kOf] = static_cast<float>(of);
            }
            if (!(g_written & ((1ull << kOx) | (1ull << kOy)))) {
                v[kOx] += v[kOvx];
                v[kOy] += v[kOvy];
            }
            if (v[kOy] > 0) v[kOy] = 0;
            v[kOx] = (std::clamp)(v[kOx], -kStageHalf, kStageHalf);
        }
        Rules(2);
        left = Morph();
        if (left == 1) return Finish();
        if (left == 2) return true;
        left = Leave();
        if (left == 1) return EndOrChain();
        return true;
    }
};

struct Rect { int l, t, r, b; };

void Boxes(const PA::AnimationFrame& f, ImVec2 at, int facing, std::initializer_list<int> which, std::vector<Rect>& out) {
    out.clear();
    for (int i : which) {
        const auto& b = f.boxes[i];
        if (Empty(b)) continue;
        Rect r;
        if (facing >= 0) {
            r.l = static_cast<int>(at.x - 0.5f - f.originX + b.left);
            r.r = static_cast<int>(at.x - 0.5f - f.originX + b.right);
        } else {
            r.l = static_cast<int>(at.x + 0.5f + f.originX - b.right);
            r.r = static_cast<int>(at.x + 0.5f + f.originX - b.left);
        }
        r.t = static_cast<int>(at.y - f.originY + b.top);
        r.b = static_cast<int>(at.y - f.originY + b.bottom);
        out.push_back(r);
    }
}

bool Overlap(const std::vector<Rect>& a, const std::vector<Rect>& b) {
    for (const Rect& x : a)
        for (const Rect& y : b)
            if (x.l <= y.r && y.l <= x.r && x.t <= y.b && y.t <= x.b) return true;
    return false;
}

struct World {
    Scene& scene;
    Cast cast;
    std::unique_ptr<Sim> player, dummy;
    std::vector<std::unique_ptr<Sim>> objects;
    std::vector<int> objectScene;
    int dummyFreeze = 0;

    World(Scene& s, const Cast& c) : scene(s), cast(c) {}

    ImVec2 DummyPos() const {
        if (!dummy || dummy->out.size() == 0) return ImVec2(kOpponentX, 0);
        return dummy->WorldPos();
    }

    unsigned seed = 1;
    float angleA = 0, angleB = 0;

    int Rand() {
        seed = seed * 214013u + 2531011u;
        return static_cast<int>((seed >> 16) & 0x7fff);
    }

    void AddEffect(int type, ImVec2 at, bool side, int blend, int layer, bool screen, int step, int index = 0) {
        if (static_cast<int>(objects.size()) >= kMaxObjects || blend > 2) return;
        const int anim = AnimIndex(g.effects, type);
        if (anim < 0) return;
        RunIn in;
        in.cast = Cast{kEffects, &g.effects};
        in.kind = 2;
        in.chain = {anim};
        in.facing = side ? -1.0f : 1.0f;
        in.start = at;
        in.effectType = type;
        in.index = index;
        in.blend = blend;
        in.layer = layer;
        objects.push_back(std::make_unique<Sim>(in));
        Object o;
        o.start = step;
        o.effect = true;
        o.screen = screen;
        objectScene.push_back(static_cast<int>(scene.objects.size()));
        scene.objects.push_back(std::move(o));
    }

    void Children(const Sim& e, int step, int count, int type, bool pairs) {
        const ImVec2 at(std::trunc(e.v[P::kX]), std::trunc(e.v[P::kY]));
        for (int i = 0; i < count; ++i) {
            AddEffect(type, at, e.in.facing < 0, 2, 0, false, step, i);
            if (pairs) AddEffect(type, at, e.in.facing < 0, 2, 1, false, step, i);
        }
    }

    void EffectFrame(Sim& e, int step) {
        if (e.done || e.t % 3) return;
        const float kPi = 3.14159265f;
        const int type = e.in.effectType;
        const float sign = e.in.facing < 0 ? 1.0f : -1.0f;
        float& vx = e.v[P::kVx];
        float& vy = e.v[P::kVy];
        const auto unit = [&] { return Rand() / 32768.0f; };
        const auto burst = [&](float speed) {
            const float angle = unit() * 2.0f * kPi;
            vx = std::cos(angle) * speed;
            vy = std::sin(angle) * speed;
        };
        const auto fan = [&](int spread, int base) {
            const float angle = static_cast<float>(Rand() * spread / 32768 + (Rand() < 16384 ? 180 : 0) + base) * kPi / 180.0f;
            const float speed = Rand() / 13000.0f;
            vx = sign * std::cos(angle) * speed;
            vy = std::sin(angle) * speed;
        };
        const auto ring = [&](float scale, float degrees) {
            const float theta = e.in.index * 9.0f * kPi / 180.0f, turn = degrees * kPi / 180.0f;
            const float tx = std::cos(theta) * 3.0f * scale, ty = std::sin(theta) * scale;
            vx = std::cos(turn) * tx - std::sin(turn) * ty;
            vy = sign * (std::cos(turn) * ty + std::sin(turn) * tx);
        };
        if (e.t == 0) {
            switch (type) {
            case 0: Children(e, step, 3, 10, true); Children(e, step, 3, 35, true);
                    Children(e, step, 8, 36, true); Children(e, step, 2, 47, true); break;
            case 2: Children(e, step, 8, 39, true); break;
            case 11: Children(e, step, 5, 34, true); break;
            case 12: Children(e, step, 8, 34, true); break;
            case 13: Children(e, step, 8, 37, true); Children(e, step, 5, 34, true); break;
            case 14: Children(e, step, 16, 42, true); break;
            case 15: Children(e, step, 8, 44, true); break;
            case 16: Children(e, step, 8, 43, true); break;
            case 33: Children(e, step, 40, 38, false); break;
            case 52:
                Children(e, step, 16, 46, true);
                angleA = std::floor(Rand() / 91.02f);
                angleB = angleA + 30.0f + std::floor(Rand() / 273.07f);
                Children(e, step, 40, 53, false);
                Children(e, step, 40, 54, false);
                break;
            case 10: burst(static_cast<float>(Rand() / 2000)); break;
            case 34: case 35: burst(Rand() / 20000.0f); break;
            case 36: case 37: burst(Rand() / 13000.0f); break;
            case 38: ring(1.0f, -25.0f); break;
            case 39: {
                const float angle = unit() * 2.0f * kPi, speed = Rand() / 13000.0f;
                vx = sign * std::cos(angle / 2.0f - kPi / 2.0f) * speed;
                vy = std::sin(angle) * speed;
                break;
            }
            case 42: fan(20, 35); break;
            case 43: fan(40, 25); break;
            case 44: fan(20, -10); break;
            case 45: fan(40, -20); break;
            case 46: vx = std::sin(static_cast<float>(Rand())) * 6.0f; vy = -Rand() / 4000.0f - 2.0f; break;
            case 47: vx = sign * -std::fabs(std::sin(static_cast<float>(Rand())) * 4.0f); vy = -Rand() / 7000.0f - 2.0f; break;
            case 53: ring(5.0f, angleA); break;
            case 54: ring(5.0f, angleB); break;
            }
            return;
        }
        if (type == 46 || type == 47) {
            vy += 0.2f;
            if (Rand() < 16384) e.v[P::kTick] += 3.0f;
            if (e.v[P::kY] + vy >= 0.0f) vy = -vy * (0.9f - unit() * 0.3f);
        } else if (type == 53 || type == 54) {
            vx *= 0.94f;
            vy *= 0.94f;
        }
        e.v[P::kX] += vx;
        e.v[P::kY] += vy;
    }

    void Spawn(const Request& r, int step) {
        if (!r.actor) return;
        const Sim& a = *r.actor;
        const bool fromDummy = r.actor == dummy.get();
        if (r.kind == 5) {
            if (fromDummy) return;
            scene.statuses.push_back(r.index);
            return;
        }
        const auto& s = P::kProgramSpawns[r.index];
        const float lx = s.xVar < P::kVarCount ? a.v[s.xVar] : s.x;
        const float ly = s.yVar < P::kVarCount ? a.v[s.yVar] : s.y;
        const float face = a.v[P::kFacing] < 0 ? -1.0f : 1.0f;
        ImVec2 at = s.abs ? ImVec2(lx, ly) : ImVec2(a.v[P::kX] + face * lx, a.v[P::kY] + ly);
        const bool screen = s.screen && s.abs;
        if (fromDummy) {
            if (!s.effect || s.abs) return;
            at.x = a.AbsX(at.x);
        }
        if (s.effect) {
            AddEffect(s.id, at, (s.side != 0) != fromDummy, s.blend, s.layer, screen, step);
            return;
        }
        const int anim = AnimIndex(g.assets, s.id);
        if (anim < 0 || static_cast<int>(objects.size()) >= kMaxObjects) return;
        RunIn in;
        in.cast = cast;
        in.kind = 1;
        in.chain = {anim};
        in.facing = face * s.facing;
        in.owner = &player->out;
        in.ownerStep = step;
        in.start = at;
        in.ignoreFlash = s.ignoreFlash != 0;
        in.blend = s.blend;
        in.layer = s.layer;
        objects.push_back(std::make_unique<Sim>(in));
        Object o;
        o.start = step;
        o.screen = screen;
        objectScene.push_back(static_cast<int>(scene.objects.size()));
        scene.objects.push_back(std::move(o));
    }

    void Hit(Sim& attacker, bool fighter) {
        if (!dummy || dummy->done) return;
        const auto& f = attacker.Frame();
        if (!Attacks(f) || (f.flags1 & 0x40) || attacker.v[P::kLatch] != 0 || attacker.v[P::kHits] <= 0) return;
        const auto& d = dummy->Frame();
        if (StrikeInvulnerable(d)) return;
        std::vector<Rect> hit, hurt;
        const ImVec2 apos(attacker.AbsX(attacker.v[P::kX]), attacker.v[P::kY]);
        Boxes(f, apos, attacker.v[P::kFacing] < 0 ? -1 : 1, {3, 7, 8, 9}, hit);
        Boxes(d, DummyPos(), -1, {1, 2, 4, 5, 6}, hurt);
        if (!Overlap(hit, hurt)) return;
        attacker.v[P::kLatch] = 3;
        attacker.v[P::kHits] -= 1;
        attacker.v[P::kHit] = 1;
        attacker.freeze = f.attackerStop;
        dummyFreeze = f.defenderStop;
        int pattern;
        if (dummy->v[P::kY] < 0) {
            pattern = f.airForce > 0 ? f.airForce : 59;
        } else if (f.groundForce > 0) {
            pattern = f.groundForce;
        } else if ((d.flags2 & 3) == 3) {
            pattern = 59;
        } else if (d.flags2 & 1) {
            pattern = 50 + 3 * ((f.flags1 & 0x8) ? 1 : 0) + ((f.flags1 & 0x10) ? 1 : 0) + 2 * ((f.flags1 & 0x20) ? 1 : 0);
        } else if (d.flags2 & 2) {
            pattern = 56 + ((f.flags1 & 0x10) ? 1 : 0) + 2 * ((f.flags1 & 0x20) ? 1 : 0);
        } else {
            pattern = g.dummy.animations[dummy->animIndex].id;
        }
        (void)fighter;
        if (dummy->Become(pattern)) {
            dummy->v[P::kVx] = static_cast<short>((f.knockback >> 16) & 0xffff) / -100.0f;
            dummy->v[P::kVy] = static_cast<short>(f.knockback & 0xffff) / 100.0f;
        }
    }

    void Push(float playerShare) {
        if (!dummy || dummy->done || player->animIndex < 0 || player->v[P::kOp] >= 0) return;
        std::vector<Rect> a, b;
        Boxes(player->Frame(), player->WorldPos(), player->v[P::kFacing] < 0 ? -1 : 1, {0}, a);
        Boxes(dummy->Frame(), dummy->WorldPos(), -1, {0}, b);
        if (a.empty() || b.empty() || !Overlap(a, b)) return;
        const float sep = static_cast<float>(a[0].l + a[0].r > b[0].l + b[0].r ? b[0].r - a[0].l : b[0].l - a[0].r);
        const float before = dummy->WorldPos().x;
        dummy->Nudge(-sep * (1.0f - playerShare));
        player->Nudge(sep + dummy->WorldPos().x - before);
    }

    void Run(const RunIn& playerIn, bool withDummy) {
        player = std::make_unique<Sim>(playerIn);
        if (companion >= 0) {
            RunIn in;
            in.cast = cast;
            in.kind = 1;
            in.chain = {companion};
            in.owner = &player->out;
            in.start = ImVec2(0, -17);
            objects.push_back(std::make_unique<Sim>(in));
            objectScene.push_back(static_cast<int>(scene.objects.size()));
            scene.objects.push_back(Object{});
        }
        if (withDummy && !g.dummy.animations.empty() && AnimIndex(g.dummy, 0) >= 0) {
            RunIn din;
            din.cast = Cast{kDummy, &g.dummy};
            din.chain = {AnimIndex(g.dummy, 0)};
            din.originX = placement;
            din.mapFacing = -1.0f;
            dummy = std::make_unique<Sim>(din);
            Push(0.0f);
        }
        int idleSince = -1;
        for (int t = 0; t < kMaxSteps; ++t) {
            g_target = player->v[P::kOp] >= 0 ? ImVec2(player->v[P::kOx], player->v[P::kOy]) : DummyPos();
            g_requests.clear();
            bool alive = false;
            if (!player->done) {
                if (player->freeze > 0) { player->Hold(); --player->freeze; }
                else player->Step();
                alive = alive || (!player->done && companion < 0);
            }
            const bool ownFlash = player->v[P::kFlash] > 0;
            for (size_t i = 0; i < objects.size(); ++i) {
                Sim& o = *objects[i];
                if (o.done) continue;
                if (o.in.kind == 2) EffectFrame(o, t);
                if (o.freeze > 0) { o.Hold(); --o.freeze; }
                else if (o.in.kind == 1 && ownFlash && !o.in.ignoreFlash) o.Hold();
                else o.Step();
                if (o.in.kind == 1 && o.v[P::kFlash] > 0) {
                    player->v[P::kFlash] = (std::max)(player->v[P::kFlash], o.v[P::kFlash]);
                    o.v[P::kFlash] = 0;
                }
                alive = alive || !o.done;
            }
            if (dummy && !dummy->done) {
                const bool flash = player->v[P::kFlash] > 0;
                if (flash || dummyFreeze > 0) {
                    dummy->Hold();
                    if (!flash && dummyFreeze > 0) --dummyFreeze;
                    if (flash) ++scene.frozenSteps;
                } else {
                    dummy->Step();
                }
                Hit(*player, true);
                for (auto& o : objects) if (!o->done && o->in.kind == 1) Hit(*o, false);
                Push(player->done ? 0.0f : 0.5f);
            } else if (player->v[P::kFlash] > 0) {
                ++scene.frozenSteps;
            }
            if (player->v[P::kFlash] > 0) player->v[P::kFlash] -= 1;
            const std::vector<Request> requests = g_requests;
            for (const Request& r : requests) Spawn(r, t + 1);
            alive = alive || !requests.empty();
            if (!alive) {
                if (!dummy || dummy->done) break;
                if (dummy->animIndex == AnimIndex(g.dummy, 0) && dummyFreeze <= 0) {
                    if (idleSince < 0) idleSince = t;
                    if (t - idleSince > 30) break;
                } else {
                    idleSince = -1;
                }
                if (t > player->out.size() + 900) break;
            }
        }
        scene.player = std::move(player->out);
        if (scene.player.size() >= kMaxSteps) Trim(cast, scene.player);
        for (size_t i = 0; i < objects.size(); ++i) {
            Track& tr = scene.objects[objectScene[i]].track;
            tr = std::move(objects[i]->out);
            if (tr.size() >= kMaxSteps) Trim(objects[i]->in.cast, tr);
        }
        if (dummy) {
            const Track& d = dummy->out;
            for (int t = 0; t < d.size(); ++t) {
                scene.dummy.anim.push_back(d.anim[t]);
                scene.dummy.frame.push_back(d.frame[t]);
                scene.dummy.facing.push_back(-1);
                scene.dummy.pos.push_back(ImVec2(dummy->in.originX - d.pos[t].x, d.pos[t].y));
            }
        }
    }

    float placement = kOpponentX;
    int companion = -1;
};

Data Measure(const Track& track, int from, const PA::CharacterAssets& assets) {
    Data d;
    std::vector<char> inv, held;
    for (int t = from; t < track.size(); ++t) {
        const auto& f = assets.animations[track.anim[t]].frames[track.frame[t]];
        if (f.damage > d.damage) d.damage = f.damage;
        d.hit.push_back(Attacks(f) ? 1 : 0);
        inv.push_back(StrikeInvulnerable(f) ? 1 : 0);
        held.push_back(t < static_cast<int>(track.held.size()) ? track.held[t] : 0);
    }
    d.steps = static_cast<int>(d.hit.size());
    d.total = (d.steps + 2) / 3;
    int first = -1, last = -1;
    for (int c = 0; c < d.total; ++c) {
        bool a = false, i = false, frozen = true;
        for (int t = c * 3; t < (std::min)(d.steps, c * 3 + 3); ++t) {
            a = a || d.hit[t];
            i = i || inv[t];
            frozen = frozen && held[t];
        }
        if (a) { if (first < 0) first = c; last = c; ++d.active; }
        if (c < M::kCells) {
            char letter = a ? 'A' : (first >= 0 ? 'R' : 'S');
            if (frozen) letter = static_cast<char>(letter - 'A' + 'a');
            d.pattern += letter;
            d.invuln += i ? 'I' : '.';
        }
    }
    d.startup = first >= 0 ? first + 1 : 0;
    d.recovery = first >= 0 ? d.total - last - 1 : 0;
    return d;
}

bool AnyHit(const Data& d) {
    for (char h : d.hit) if (h) return true;
    return false;
}

constexpr int kGhosts = 6;

void Trails(Scene& s) {
    const Track& tr = s.player;
    std::vector<const P::ProgramTrail*> all;
    for (const auto& e : P::kProgramTrails)
        if (g.resource == e.resource) all.push_back(&e);
    if (all.empty()) return;
    int len = 0, stride = 0, fade = 0, head = 0, since = 0, hist[60] = {};
    bool any = false;
    std::vector<int> ghosts(static_cast<size_t>(tr.size() / 3 + 1) * kGhosts, -1);
    for (int t = 0; t < tr.size(); ++t) {
        const bool moved = t > 0 && tr.anim[t] != tr.anim[t - 1];
        if (moved) { fade = len * 3; len = 0; }
        if (moved || t == 0 || tr.frame[t] != tr.frame[t - 1]) since = 0;
        else if (!tr.held[t]) ++since;
        const int id = g.assets.animations[tr.anim[t]].id;
        bool own = false;
        for (const auto* e : all) own = own || (e->id == id && e->table == g.table);
        for (const auto* e : all) {
            if (e->id != id || e->table != (own ? g.table : 0)) continue;
            if ((e->frame >= 0 && e->frame != tr.frame[t]) || (e->tick >= 0 && (e->tick != since || tr.held[t]))) continue;
            if (len == 0 && fade == 0) std::fill(std::begin(hist), std::end(hist), t);
            len = stride = e->length;
        }
        if (t % 3 != 2) continue;
        if (len > 0) { hist[head] = t; head = (head + 1) % 60; fade = 0; }
        else if (fade > 0) --fade;
        int at = head - (len * 3 + fade), n = 0;
        for (int i = 0; stride > 0 && i < len * 3 + fade && n < kGhosts; i += stride, at += stride, ++n) {
            ghosts[static_cast<size_t>(t / 3) * kGhosts + n] = hist[((at % 60) + 60) % 60];
            any = true;
        }
    }
    if (any) s.ghosts = std::move(ghosts);
}

void FinishScene(Scene& s) {
    s.data = Measure(s.player, s.mainStart, g.assets);
    Trails(s);
    s.length = s.player.size();
    s.length = (std::max)(s.length, s.held.size());
    s.length = (std::max)(s.length, s.dummy.size());
    for (size_t i = 0; i < s.objects.size(); ++i) {
        const Object& o = s.objects[i];
        if (o.effect) continue;
        s.length = (std::max)(s.length, (std::min)(o.start + o.track.size(), s.player.size() + 600));
        const Data d = Measure(o.track, 0, g.assets);
        if (!AnyHit(d)) continue;
        int first = 0;
        while (first < d.steps && !d.hit[first]) ++first;
        if (s.shot < 0 || o.start + first < s.shotStart) {
            s.shot = static_cast<int>(i);
            s.shotStart = o.start + first;
            s.shotData = d;
        }
    }
    std::string row = s.data.pattern;
    s.flags = s.data.invuln;
    const int cells = (std::min)((s.length - s.mainStart + 2) / 3, static_cast<int>(M::kCells));
    row.resize((std::max)(static_cast<int>(row.size()), cells), 'F');
    s.flags.resize(row.size(), '.');
    for (const Object& o : s.objects) {
        if (o.effect) continue;
        for (int t = 0; t < o.track.size(); ++t) {
            const int at = o.start + t - s.mainStart;
            if (at < 0) continue;
            const int c = at / 3;
            if (c >= static_cast<int>(row.size())) break;
            char& f = s.flags[c];
            if (f == 'I') continue;
            if (Attacks(g.assets.animations[o.track.anim[t]].frames[o.track.frame[t]])) f = 'P';
            else if (f == '.') f = 'p';
        }
    }
    s.data.pattern = row;
    s.ready = true;
}

float Reach(const Track& track, int from) {
    std::vector<Rect> boxes;
    for (int t = (std::max)(0, from); t < track.size(); ++t) {
        const auto& f = g.assets.animations[track.anim[t]].frames[track.frame[t]];
        if (!Attacks(f)) continue;
        Boxes(f, track.pos[t], track.facing[t], {3, 7, 8, 9}, boxes);
        int right = -100000;
        for (const Rect& r : boxes) right = (std::max)(right, r.r);
        return static_cast<float>(right);
    }
    return -100000.0f;
}

float Placement(const Scene& whiff) {
    float reach = Reach(whiff.player, whiff.mainStart);
    if (reach < -50000.0f && whiff.shot >= 0) reach = Reach(whiff.objects[whiff.shot].track, 0);
    if (reach < -50000.0f) return kOpponentX;
    const int idle = AnimIndex(g.dummy, 0);
    if (idle < 0) return kOpponentX;
    std::vector<Rect> hurt;
    Boxes(g.dummy.animations[idle].frames[0], ImVec2(0, 0), -1, {1, 2, 4, 5, 6}, hurt);
    int left = 0;
    for (const Rect& r : hurt) left = (std::min)(left, r.l);
    return (std::clamp)(reach - static_cast<float>(left) - 4.0f, 20.0f, kStageHalf);
}

void BuildScene(Entry& e, Scene& s, bool withDummy) {
    s = Scene{};
    const Cast cast{Intern(g.resource), &g.assets};
    const int id = g.assets.animations[e.anim].id;
    RunIn in;
    in.cast = cast;
    if (const P::Program* p = FindProgram(cast.resource, 0, id)) {
        for (unsigned k = p->preludeStart; k < p->preludeStart + p->preludeCount; ++k) {
            const int pre = AnimIndex(g.assets, P::kProgramPreludes[k]);
            if (pre >= 0) in.chain.push_back(pre);
        }
    }
    const bool companion = id >= 400;
    in.idle = companion;
    in.chain.push_back(companion ? AnimIndex(g.assets, 0) : e.anim);
    in.opponent = g.dummy.animations.empty() ? nullptr : &s.held;
    in.mainStart = &s.mainStart;
    g_stepBudget = 200000;
    World world(s, cast);
    if (withDummy) world.placement = Placement(e.whiff);
    if (companion) world.companion = e.anim;
    world.Run(in, withDummy);
    FinishScene(s);
}

void Simulate(Entry& e) {
    if (e.ready) return;
    e.ready = true;
    BuildScene(e, e.whiff, false);
    const Scene& s = e.whiff;
    e.startup = s.data.startup;
    e.active = s.data.active;
    e.recovery = s.data.recovery;
    if (!s.data.startup && s.shot >= 0) {
        const int rel = s.shotStart - s.mainStart;
        if (rel >= 0) {
            e.startup = rel / 3 + 1;
            e.active = s.shotData.active;
            e.recovery = (std::max)(0, s.data.total - rel / 3);
        }
    }
    char text[48];
    if (e.startup) _snprintf_s(text, sizeof(text), _TRUNCATE, "%d / %d / %d", e.startup, e.active, e.recovery);
    else _snprintf_s(text, sizeof(text), _TRUNCATE, "%d", s.data.total);
    e.value = text;
}

const Scene& Shown(Entry& e) {
    Simulate(e);
    if (!g.withDummy) return e.whiff;
    if (!e.hit.ready) BuildScene(e, e.hit, true);
    return e.hit;
}

void Pump(double budgetMs) {
    LARGE_INTEGER freq, start, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);
    if (g.selected >= 0 && g.selected < static_cast<int>(g.moves.size())) Simulate(g.moves[g.selected]);
    for (Entry& e : g.moves) {
        if (e.ready) continue;
        QueryPerformanceCounter(&now);
        if ((now.QuadPart - start.QuadPart) * 1000.0 / freq.QuadPart >= budgetMs) return;
        Simulate(e);
    }
}

bool ReadFileBytes(const std::filesystem::path& path, std::vector<uint8_t>& out) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    out.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    return !out.empty();
}

int ReadI32(const std::vector<uint8_t>& b, size_t at) {
    if (at + 4 > b.size()) return 0;
    return static_cast<int>(b[at] | (b[at + 1] << 8) | (b[at + 2] << 16) | (static_cast<uint32_t>(b[at + 3]) << 24));
}

void LoadEffects(const std::filesystem::path& gameDirectory, const PA::Palette256& shared) {
    g.effects = {};
    std::vector<uint8_t> pat, dat, object;
    const auto dir = gameDirectory / "system";
    if (!ReadFileBytes(dir / "effect" / "effect.pat", pat) || !ReadFileBytes(dir / "effect" / "effect.dat", dat)) return;
    size_t o = 4;
    const int count = ReadI32(pat, 0);
    for (int i = 0; i < count && o + 16 <= pat.size(); ++i) {
        PA::Animation anim;
        anim.id = i;
        const int frames = ReadI32(pat, o + 12);
        o += 16;
        for (int f = 0; f < frames && o + 240 <= pat.size(); ++f, o += 240) {
            PA::AnimationFrame fr{};
            fr.durationFrames = ReadI32(pat, o);
            fr.spriteId = ReadI32(pat, o + 4);
            fr.width = ReadI32(pat, o + 8);
            fr.height = ReadI32(pat, o + 12);
            fr.originX = ReadI32(pat, o + 16);
            fr.originY = ReadI32(pat, o + 20);
            anim.frames.push_back(fr);
        }
        g.effects.animations.push_back(std::move(anim));
    }
    size_t d = 1 + static_cast<size_t>(dat[0]) * 3;
    while (d + 4 <= dat.size()) {
        PA::IndexedSprite sprite;
        sprite.width = dat[d] | (dat[d + 1] << 8);
        sprite.height = dat[d + 2] | (dat[d + 3] << 8);
        d += 4;
        const size_t total = static_cast<size_t>(sprite.width) * sprite.height;
        sprite.indices.reserve(total);
        uint8_t previous = 0;
        while (sprite.indices.size() < total && d < dat.size()) {
            const uint8_t b = dat[d++];
            if (b <= 81) {
                previous = static_cast<uint8_t>(b + 175);
                sprite.indices.push_back(previous);
            } else {
                for (int k = 0; k < b - 81 && sprite.indices.size() < total; ++k) sprite.indices.push_back(previous);
            }
        }
        g.effects.sprites.push_back(std::move(sprite));
    }
    g.effects.transparentKey = 0;
    if (ReadFileBytes(dir / "object.dat", object) && !object.empty()) {
        const size_t head = 1 + static_cast<size_t>(object[0]) * 3;
        if (head + 4 <= object.size()) {
            const int w = object[head] | (object[head + 1] << 8);
            const int h = object[head + 2] | (object[head + 3] << 8);
            const size_t first = head + 4 + static_cast<size_t>(h > 0 ? h - 1 : 0) * w;
            if (first < object.size()) g.effects.transparentKey = static_cast<uint8_t>(object[first] + 175);
        }
    }
    g.effectColors = shared;
}

void LoadDummy(const PaletteEditorPanel::Context& context, const PA::Palette256& shared) {
    std::string error;
    if (!PA::LoadCharacterAssets(context.gameDirectory, kDummy, g.dummy, error, PA::AnimationVariant::Standard)) {
        g.dummy = {};
        return;
    }
    const int slot = context.resourceName == kDummy ? (context.stockSlot + 1) % 6 : 0;
    g.dummyColors = PA::BuildPreviewColors(g.dummy.stockPalettes[slot], shared);
}

void Load(const PaletteEditorPanel::Context& context) {
    ReleaseCache();
    g.moves.clear();
    g.rows.clear();
    g.selected = -1;
    ++g.generation;
    g.resource = context.resourceName;
    if (g.table && !PA::HasAlternateAnimations(context.resourceName)) g.table = 0;
    g.loadedTable = g.table;
    g.loadedGold = g.gold;
    if (!PA::LoadCharacterAssets(context.gameDirectory, context.resourceName, g.assets, g.error,
                                 g.table ? PA::AnimationVariant::Alternate : PA::AnimationVariant::Standard)) {
        g.assets = {};
        return;
    }
    PA::Palette256 shared{};
    std::string ignored;
    PA::LoadSharedBattlePalette(context.gameDirectory, shared, ignored);
    g.colors = PA::BuildPreviewColors(g.assets.stockPalettes[context.stockSlot], shared);
    LoadDummy(context, shared);
    LoadEffects(context.gameDirectory, shared);
    Mission::MoveData::EnsureLoaded(context.characterId);
    for (int i = 0; i < static_cast<int>(g.assets.animations.size()); ++i) {
        const auto& animation = g.assets.animations[i];
        if (animation.frames.empty()) continue;
        const char* label = MoveList::ListLabel(context.resourceName, g.table, animation.id);
        if (!label || !MoveList::StartsInTable(context.resourceName, g.table, animation.id)) continue;
        Entry e;
        e.anim = i;
        e.label = Intern(label);
        const MoveList::Move* move = MoveList::FindMove(context.resourceName.c_str(), g.table, animation.id);
        if (move) {
            e.sub = move->sub;
            e.version = move->version;
            e.note = move->note;
        }
        e.group = move && move->group >= 0 ? static_cast<MoveList::Group>(move->group)
            : MoveList::Classify(label, Mission::MoveData::GetClass(context.characterId, animation.id));
        e.value = "...";
        g.moves.push_back(std::move(e));
    }
    std::stable_sort(g.moves.begin(), g.moves.end(),
        [](const Entry& a, const Entry& b) { return static_cast<int>(a.group) < static_cast<int>(b.group); });
    if (g.moves.size() > static_cast<size_t>(kMaxMoves)) g.moves.resize(kMaxMoves);
    for (int i = 0; i < static_cast<int>(g.moves.size()); ++i) {
        const Entry& e = g.moves[i];
        const auto row = std::find_if(g.rows.begin(), g.rows.end(), [&](const std::vector<int>& r) {
            const Entry& head = g.moves[r[0]];
            return *e.version && head.label == e.label && head.group == e.group;
        });
        if (row == g.rows.end()) g.rows.push_back({i});
        else row->push_back(i);
    }
    const auto tildes = [](const char* v) { return std::count(v, v + std::strlen(v), '~'); };
    for (std::vector<int>& row : g.rows)
        std::stable_sort(row.begin(), row.end(), [&](int a, int b) {
            const char* va = g.moves[a].version;
            const char* vb = g.moves[b].version;
            return tildes(va) != tildes(vb) ? tildes(va) < tildes(vb) : std::strcmp(va, vb) < 0;
        });
    g.open.assign(g.rows.size(), 0);
    g.error.clear();
}

void Refresh() {
    if (ImGui::GetFrameCount() - g.lastDetail < 3) return;
    const DWORD now = GetTickCount();
    if (g.loadedSide == g.side && g.loadedTable == g.table && g.loadedGold == g.gold && now - g.lastCheck < 500) return;
    g.lastCheck = now;
    PaletteEditorPanel::Context context;
    std::string error;
    if (!IsMatchPhase() || !ReadPaletteContext(g.side + 1, context, error)) {
        g.moves.clear();
        g.assets = {};
        g.resource.clear();
        g.loadedSide = g.side;
        g.error = "Open this page in an offline Practice match to see the move list.";
        return;
    }
    if (g.loadedSide == g.side && g.loadedTable == g.table && g.loadedGold == g.gold && context.resourceName == g.resource) return;
    if (context.resourceName != g.resource) g.table = g.gold = 0;
    g.loadedSide = g.side;
    Load(context);
}

void OnSide() { g.loadedSide = -1; }

Entry* Selected() {
    if (g.selected < 0 || g.selected >= static_cast<int>(g.moves.size())) return nullptr;
    Simulate(g.moves[g.selected]);
    return &g.moves[g.selected];
}

void Select(int index) {
    if (index == g.selected) return;
    g.selected = index;
    g.clock = 0;
    g.frameShown = 1;
}

int Tick(const Scene& s, bool playing) {
    const int length = (std::max)(1, s.length);
    if (playing && ImGui::GetFrameCount() != g.lastAdvance) {
        g.lastAdvance = ImGui::GetFrameCount();
        g.clock += (std::min)(static_cast<double>(ImGui::GetIO().DeltaTime), 0.25) * 192.0 / (1 << g.speed);
        g.clock = std::fmod(g.clock, static_cast<double>(length));
    }
    const int step = (std::clamp)(static_cast<int>(g.clock), 0, length - 1);
    if (playing) g.frameShown = (std::max)(0, step - s.mainStart) / 3 + 1;
    return step;
}

Texture* Upload(IDirect3DDevice9* device, const PA::CharacterAssets& assets, const PA::Palette256& colors, int spriteId) {
    if (spriteId < 0 || spriteId >= static_cast<int>(assets.sprites.size())) return nullptr;
    Texture& t = s_cache[{&assets, spriteId}];
    if (t.value && t.device == device) return &t;
    t.Release();
    const auto& sprite = assets.sprites[spriteId];
    if (sprite.width <= 0 || sprite.height <= 0) return nullptr;
    int width = 1, height = 1;
    while (width < sprite.width) width *= 2;
    while (height < sprite.height) height *= 2;
    if (FAILED(device->CreateTexture(width, height, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t.value, nullptr)))
        return nullptr;
    t.device = device;
    t.width = width;
    t.height = height;
    D3DLOCKED_RECT lock{};
    if (FAILED(t.value->LockRect(0, &lock, nullptr, 0))) { t.Release(); return nullptr; }
    for (int y = 0; y < height; ++y) {
        auto* pixels = reinterpret_cast<DWORD*>(static_cast<char*>(lock.pBits) + y * lock.Pitch);
        for (int x = 0; x < width; ++x) {
            if (x >= sprite.width || y >= sprite.height) { pixels[x] = 0; continue; }
            const auto index = sprite.indices[static_cast<size_t>(y) * sprite.width + x];
            const auto c = colors[index];
            pixels[x] = index == assets.transparentKey ? 0 : D3DCOLOR_ARGB(255, c.r, c.g, c.b);
        }
    }
    t.value->UnlockRect(0);
    return &t;
}

void PointSampler(const ImDrawList*, const ImDrawCmd* cmd) {
    auto* device = static_cast<IDirect3DDevice9*>(cmd->UserCallbackData);
    device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
}

void BlendAdd(const ImDrawList*, const ImDrawCmd* cmd) {
    static_cast<IDirect3DDevice9*>(cmd->UserCallbackData)->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
}

void BlendNormal(const ImDrawList*, const ImDrawCmd* cmd) {
    static_cast<IDirect3DDevice9*>(cmd->UserCallbackData)->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
}

struct Sprite {
    const PA::CharacterAssets* assets;
    const PA::Palette256* colors;
    const PA::AnimationFrame* frame;
    bool mirrored;
    bool boxes = true;
    int blend = 0;
};

struct Painter {
    ImDrawList* dl;
    IDirect3DDevice9* device;
    float ox, ground, k;
    bool boxes = false, additive = false;

    void Blend(bool add) {
        if (add == additive) return;
        additive = add;
        dl->AddCallback(add ? BlendAdd : BlendNormal, device);
    }

    void Draw(const Sprite& s, ImVec2 at) {
        const PA::AnimationFrame& frame = *s.frame;
        if (frame.spriteId < 0 || frame.spriteId >= static_cast<int>(s.assets->sprites.size())) return;
        const auto& sprite = s.assets->sprites[frame.spriteId];
        const float w = static_cast<float>(sprite.width);
        const ImVec2 top(ox + (std::trunc(at.x) - (s.mirrored ? w - frame.originX : frame.originX)) * k,
                         ground + (std::trunc(at.y) - frame.originY) * k);
        if (!boxes) {
            Texture* texture = s.blend > 2 ? nullptr : Upload(device, *s.assets, *s.colors, frame.spriteId);
            if (!texture) return;
            Blend(s.blend == 2);
            const float u = w / texture->width;
            dl->AddImage(reinterpret_cast<ImTextureID>(texture->value), top,
                         ImVec2(top.x + w * k, top.y + sprite.height * k), ImVec2(s.mirrored ? u : 0.0f, 0),
                         ImVec2(s.mirrored ? 0.0f : u, static_cast<float>(sprite.height) / texture->height),
                         s.blend == 1 ? IM_COL32(255, 255, 255, 128) : IM_COL32_WHITE);
            return;
        }
        if (!g.boxes || !s.boxes) return;
        using HelpScreenPages::Box;
        const auto draw = [&](int i, uint32_t rgb) {
            const auto& b = frame.boxes[i];
            if (Empty(b)) return;
            const float left = s.mirrored ? w - b.right : static_cast<float>(b.left);
            const float right = s.mirrored ? w - b.left : static_cast<float>(b.right);
            HelpScreenPages::DrawBox(dl, top.x, top.y, k, Box{left, static_cast<float>(b.top),
                right, static_cast<float>(b.bottom), rgb, 255, 1.0f, false});
        };
        if (!StrikeInvulnerable(frame))
            for (int i : {1, 2, 4, 5, 6}) draw(i, HelpScreenPages::kHurt);
        draw(0, HelpScreenPages::kPush);
        for (int i : {3, 7, 8, 9}) draw(i, HelpScreenPages::kHit);
    }
};

struct Extent { float left = -1, right = 1, up = 1; };

void Grow(Extent& x, const PA::AnimationFrame& f, ImVec2 at) {
    x.left = (std::min)(x.left, at.x - f.originX);
    x.right = (std::max)(x.right, at.x + f.width - f.originX);
    x.up = (std::max)(x.up, f.originY - at.y);
}

void GrowTrack(Extent& x, const PA::CharacterAssets& assets, const std::vector<short>& anim,
               const std::vector<short>& frame, const std::vector<ImVec2>& pos) {
    for (size_t t = 0; t < anim.size(); t += 3) {
        const ImVec2 p = pos[t];
        if (anim[t] < 0 || std::fabs(p.x) > 320.0f || p.y < -240.0f || p.y > 60.0f) continue;
        Grow(x, assets.animations[anim[t]].frames[frame[t]], p);
    }
}

const PA::AnimationFrame* IdleFrame(const PA::CharacterAssets& assets, int step) {
    const int idle = AnimIndex(assets, 0);
    if (idle < 0) return nullptr;
    const auto& frames = assets.animations[idle].frames;
    int total = 0;
    for (const auto& f : frames) total += Steps(f);
    step %= (std::max)(1, total);
    for (const auto& f : frames) {
        step -= Steps(f);
        if (step < 0) return &f;
    }
    return &frames.back();
}

ImVec2 Airborne(ImVec2 at) { return ImVec2(at.x, at.y < 0.0f ? at.y - 1.0f : at.y); }

void DrawObjects(Painter& painter, const Scene& s, int step, bool effects, int layer, float camera) {
    for (const Object& o : s.objects) {
        if (o.effect != effects || (painter.boxes && o.effect)) continue;
        const int local = step - o.start;
        if (local < 0 || local >= o.track.size() || (o.track.look[local] >> 4) != layer) continue;
        const PA::CharacterAssets& assets = o.effect ? g.effects : g.assets;
        const Sprite sprite{&assets, o.effect ? &g.effectColors : &g.colors,
                            &assets.animations[o.track.anim[local]].frames[o.track.frame[local]],
                            o.track.facing[local] < 0, !o.effect, o.track.look[local] & 15};
        ImVec2 p = o.track.pos[local];
        if (o.screen) p.x += 160.0f + camera;
        painter.Draw(sprite, p);
    }
}

void DrawScene(ImDrawList* dl, float x, float y, float w, float h, const Scene& s, int step) {
    auto* device = static_cast<IDirect3DDevice9*>(HelpScreenPages::Device());
    if (!device || s.player.size() == 0) return;
    Extent ext;
    GrowTrack(ext, g.assets, s.player.anim, s.player.frame, s.player.pos);
    for (const Object& o : s.objects)
        if (!o.effect && !o.screen) GrowTrack(ext, g.assets, o.track.anim, o.track.frame, o.track.pos);
    if (s.held.size()) GrowTrack(ext, g.dummy, s.held.anim, s.held.frame, s.held.pos);
    if (s.dummy.size()) GrowTrack(ext, g.dummy, s.dummy.anim, s.dummy.frame, s.dummy.pos);
    const float k = (std::min)({Scale::Get().layoutScale, h * 0.85f / ext.up, w * 0.94f / (ext.right - ext.left)});
    const float ground = y + h * 0.92f;
    const float ox = x + w * 0.5f - (ext.left + ext.right) * 0.5f * k;
    dl->PushClipRect(ImVec2(x, y), ImVec2(x + w, y + h), true);
    dl->AddRectFilled(ImVec2(x + w * 0.04f, ground), ImVec2(x + w * 0.96f, ground + 1.0f), Theme::kRuleDim);
    const int self = (std::min)(step, s.player.size() - 1);
    const bool thrown = self < s.held.size() && s.held.anim[self] >= 0;
    const Opponent& opp = thrown ? s.held : s.dummy;
    const int o = (std::min)(step, opp.size() - 1);
    const bool other = o >= 0 && opp.anim[o] >= 0;
    const ImVec2 at = s.player.pos[self];
    const PA::AnimationFrame* frame = &g.assets.animations[s.player.anim[self]].frames[s.player.frame[self]];
    if (step >= s.player.size() && at.y >= 0)
        if (const PA::AnimationFrame* idle = IdleFrame(g.assets, step - s.player.size())) frame = idle;
    const float camera = (std::clamp)((at.x + (other ? opp.pos[o].x : kOpponentX)) * 0.5f, -160.0f, 160.0f);
    Painter painter{dl, device, ox, ground, k};
    dl->AddCallback(PointSampler, device);
    for (int pass = 0; pass < 2; ++pass) {
        painter.boxes = pass == 1;
        DrawObjects(painter, s, step, true, 0, camera);
        DrawObjects(painter, s, step, false, 0, camera);
        if (other)
            painter.Draw(Sprite{&g.dummy, &g.dummyColors, &g.dummy.animations[opp.anim[o]].frames[opp.frame[o]],
                                opp.facing[o] < 0}, Airborne(opp.pos[o]));
        for (int i = 0; pass == 0 && !s.ghosts.empty() && self >= 2 && step < s.player.size() && i < kGhosts; ++i) {
            const int h = s.ghosts[static_cast<size_t>((self + 1) / 3 - 1) * kGhosts + i];
            if (h < 0) break;
            painter.Draw(Sprite{&g.assets, &g.colors, &g.assets.animations[s.player.anim[h]].frames[s.player.frame[h]],
                                s.player.facing[h] < 0, false, 1}, Airborne(s.player.pos[h]));
        }
        painter.Draw(Sprite{&g.assets, &g.colors, frame, s.player.facing[self] < 0, true,
                            step < s.player.size() ? s.player.look[self] & 15 : 0}, Airborne(at));
        DrawObjects(painter, s, step, false, 1, camera);
        for (int layer = 1; layer <= 3; ++layer) DrawObjects(painter, s, step, true, layer, camera);
        if (pass == 0) dl->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
    }
    dl->PopClipRect();
}

void DrawTimeline(ImDrawList* dl, float x, float y, float w, float h) {
    Entry* e = Selected();
    if (!e) return;
    const Scene& s = Shown(*e);
    if (s.data.pattern.empty()) return;
    const M::View view = M::FromPattern(s.data.pattern.c_str(), "", s.flags.empty() ? nullptr : s.flags.c_str());
    const int cell = (std::clamp)((Tick(s, g.playing) - s.mainStart) / 3, 0, view.count - 1);
    const HelpFig::Mark mark{cell, true, cell + 1};
    FrameBar::DrawCtx ctx{};
    HelpFig::DrawFrameBar(dl, x, y, w, h, view, &mark, 1, 0, nullptr, nullptr, &ctx);
    const Input::MousePos mouse = Input::GetMouse();
    if (Input::MouseClickedIn(x, y, w, h)) g.scrubbing = true;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) g.scrubbing = false;
    if (!g.scrubbing || !mouse.valid || ctx.scale <= 0.0f) return;
    const float local = ((mouse.x - ctx.ox) / ctx.scale - M::kBarX) / M::kPitch;
    const int picked = (std::clamp)(static_cast<int>(std::floor(local)), 0, view.count - 1);
    g.playing = false;
    g.clock = s.mainStart + picked * 3;
    g.frameShown = picked + 1;
}

float TextLines(ImDrawList* dl, ImFont* font, float x, float y, float w, ImU32 col, const char* text) {
    const float px = font->FontSize;
    const float step = std::floor(px * 1.2f);
    std::string line;
    size_t lastSpace = std::string::npos;
    const auto flush = [&](const std::string& out) {
        if (dl) Layout::DrawOutlinedText(dl, font, px, Scale::Snap(x), Scale::Snap(y), col, out.c_str());
        y += step;
    };
    for (const char* p = text; *p;) {
        int len = 1;
        const unsigned char c = static_cast<unsigned char>(*p);
        if (c >= 0xF0) len = 4; else if (c >= 0xE0) len = 3; else if (c >= 0xC0) len = 2;
        const std::string next = line + std::string(p, len);
        if (!line.empty() && Layout::MeasureTextW(font, px, next.c_str()) > w) {
            if (lastSpace != std::string::npos && c != ' ') {
                flush(line.substr(0, lastSpace));
                line = line.substr(lastSpace + 1);
            } else {
                flush(line);
                line.clear();
            }
            lastSpace = std::string::npos;
            if (c == ' ') { p += len; continue; }
        }
        if (c == ' ') lastSpace = line.size();
        line.append(p, len);
        p += len;
    }
    if (!line.empty()) flush(line);
    return y;
}

float Line(ImDrawList* dl, ImFont* font, float x, float y, float w, const std::string& text) {
    return TextLines(dl, font, x, y, w, Theme::kTextActive, text.c_str());
}

float Text(ImDrawList* dl, const Entry* e, ImFont* header, ImFont* body, float x, float ty, float textW, float pad) {
    ty = TextLines(dl, header, x, ty, textW, Theme::kTextHeader, I18n::Tr(e->label));
    if (*e->version) ty = TextLines(dl, body, x, ty, textW, Theme::kTextActive, I18n::Tr(e->version));
    if (e->sub) ty = TextLines(dl, body, x, ty, textW, Theme::kTextActive, I18n::Tr(e->sub));
    if (e->startup) {
        ty = Line(dl, body, x, ty, textW, I18n::TrFormat("Startup: %d", e->startup));
        ty = Line(dl, body, x, ty, textW, I18n::TrFormat("Active: %d", e->active));
        ty = Line(dl, body, x, ty, textW, I18n::TrFormat("Recovery: %d", e->recovery));
    }
    const Scene& w0 = e->whiff;
    ty = Line(dl, body, x, ty, textW, I18n::TrFormat(w0.player.cut ? "Total: %d+" : "Total: %d", w0.data.total));
    const int damage = (std::max)(w0.data.damage, w0.shot >= 0 ? w0.shotData.damage : 0);
    if (damage > 0) ty = Line(dl, body, x, ty, textW, I18n::TrFormat("Damage: %d", damage));
    if (w0.shot >= 0 && w0.shotStart >= w0.mainStart)
        ty = Line(dl, body, x, ty, textW, I18n::TrFormat("Projectile: frame %d", (w0.objects[w0.shot].start - w0.mainStart) / 3 + 1));
    if (w0.frozenSteps > 0)
        ty = Line(dl, body, x, ty, textW, I18n::TrFormat("Opponent frozen: %d", (w0.frozenSteps + 2) / 3));
    std::set<int> shownStatus;
    for (int index : w0.statuses) {
        if (!shownStatus.insert(index).second) continue;
        ty = TextLines(dl, body, x, ty, textW, Theme::kTextStatus, I18n::Tr(P::kProgramStatuses[index].text));
    }
    const char* rowNote = g.onHead ? MoveList::FindRowNote(g.resource.c_str(), g.table, e->label) : nullptr;
    if (const char* note = rowNote ? rowNote : e->note) {
        ty += pad * 0.5f;
        ty = TextLines(dl, body, x, ty, textW, Theme::kTextInactive, I18n::Tr(note));
    }
    return ty;
}

void Side(ImDrawList* dl, float x, float y, float w, float h) {
    Entry* e = Selected();
    ImFont* body = Layout::BodyFont();
    ImFont* header = Layout::HeaderFont();
    if (!e || !body || !header) return;
    const Scene& s = Shown(*e);
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), Theme::kStrip);
    const float pad = Scale::Snap(8.0f * Scale::Get().layoutScale);
    const bool detail = IsSubmenuActive();
    const int step = detail && !g.playing
        ? (std::clamp)(s.mainStart + (g.frameShown - 1) * 3, 0, (std::max)(0, s.length - 1))
        : Tick(s, detail ? g.playing : true);
    const float textW = w - pad * 2.0f;
    const float textH = Text(nullptr, e, header, body, 0.0f, 0.0f, textW, pad);
    const float sceneH = std::floor((std::clamp)(h - textH - pad * 2.0f, h * 0.25f, h * 0.45f));
    dl->PushClipRect(ImVec2(x, y), ImVec2(x + w, y + h), true);
    DrawScene(dl, x, y, w, sceneH, s, step);
    Text(dl, e, header, body, x + pad, y + sceneH + pad, textW, pad);
    dl->PopClipRect();
}

void OnFrame() {
    g.playing = false;
    if (Entry* e = Selected()) g.clock = Shown(*e).mainStart + (g.frameShown - 1) * 3;
}

void OnDummy() { g.clock = 0; g.frameShown = 1; }

Row* Detail(int index, int& count) {
    static Row s_rows[8];
    int n = 0;
    g.lastDetail = ImGui::GetFrameCount();
    Select(index);
    Entry* e = Selected();
    if (!e) {
        s_rows[n++] = Info("This move is no longer loaded.");
        count = n;
        return s_rows;
    }
    const Scene& s = Shown(*e);
    s_rows[n++] = Toggle("PLAY", &g.playing);
    s_rows[n++] = IntNum("FRAME", &g.frameShown, 1, (std::max)(1, (s.length - s.mainStart + 2) / 3), 1, 5, OnFrame);
    s_rows[n++] = ChoicesRow("SPEED", &g.speed, kSpeeds, 3, nullptr);
    s_rows[n++] = Toggle("HITBOXES", &g.boxes);
    s_rows[n++] = Toggle("DUMMY", &g.withDummy, OnDummy);
    s_rows[n++] = Custom(44.0f, DrawTimeline);
    count = n;
    return s_rows;
}

template <int I> Row* DetailAt(int& count) { return Detail(I, count); }
template <int I> const char* ValueAt() {
    return I < static_cast<int>(g.moves.size()) ? g.moves[I].value.c_str() : "";
}
template <int I> void UnfoldAt() {
    if (I < static_cast<int>(g.open.size())) g.open[I] = !g.open[I];
}
template <int I> const char* FoldMarkAt() {
    return I < static_cast<int>(g.open.size()) && g.open[I] ? "-" : "+";
}
template <int... I>
constexpr std::array<RowListBuilder, sizeof...(I)> Builders(std::integer_sequence<int, I...>) { return {{DetailAt<I>...}}; }
template <int... I>
constexpr std::array<const char* (*)(), sizeof...(I)> Values(std::integer_sequence<int, I...>) { return {{ValueAt<I>...}}; }
constexpr auto kBuilders = Builders(std::make_integer_sequence<int, kMaxMoves>{});
template <int... I>
constexpr std::array<void (*)(), sizeof...(I)> Unfolds(std::integer_sequence<int, I...>) { return {{UnfoldAt<I>...}}; }
template <int... I>
constexpr std::array<const char* (*)(), sizeof...(I)> FoldMarks(std::integer_sequence<int, I...>) { return {{FoldMarkAt<I>...}}; }
constexpr auto kValues = Values(std::make_integer_sequence<int, kMaxMoves>{});
constexpr auto kUnfolds = Unfolds(std::make_integer_sequence<int, kMaxMoves>{});
constexpr auto kFoldMarks = FoldMarks(std::make_integer_sequence<int, kMaxMoves>{});

Row* List(int& count) {
    static Row s_rows[kMaxRows];
    int n = 0;
    std::fill(std::begin(g.rowMove), std::end(g.rowMove), -1);
    std::fill(std::begin(g.rowHead), std::end(g.rowHead), false);
    Refresh();
    Pump(4.0);
    s_rows[n++] = ChoicesRow("PLAYER", &g.side, kSides, 2, OnSide);
    if (g.resource == "nanase") s_rows[n++] = ChoicesRow("WEAPON", &g.table, kRumiWeapon, 2, nullptr);
    if (g.resource == "ikumi") s_rows[n++] = ChoicesRow("FORM", &g.table, kIkumiForm, 2, nullptr);
    if (g.resource == "exnanase") s_rows[n++] = ChoicesRow("FORM", &g.gold, kDoppelForm, 2, nullptr);
    if (g.moves.empty()) {
        s_rows[n++] = Info(g.error.empty() ? "No moves found for this character." : Intern(g.error));
        count = n;
        return s_rows;
    }
    int group = -1;
    for (int r = 0; r < static_cast<int>(g.rows.size()); ++r) {
        const Entry& e = g.moves[g.rows[r][0]];
        if (static_cast<int>(e.group) != group) {
            group = static_cast<int>(e.group);
            s_rows[n++] = Header(kGroupNames[group]);
        }
        const std::vector<int>& members = g.rows[r];
        g.rowMove[n] = members[0];
        if (members.size() == 1) {
            s_rows[n++] = Submenu(e.label, e.label, kBuilders[members[0]], kValues[members[0]]);
            continue;
        }
        g.rowHead[n] = true;
        s_rows[n] = Action(e.label, kUnfolds[r], kFoldMarks[r]);
        s_rows[n++].helpText = "Shows or hides the versions and follow-ups of this move.";
        if (!g.open[r]) continue;
        for (int m : members) {
            if (n >= kMaxRows) break;
            const char* version = g.moves[m].version;
            g.rowMove[n] = m;
            s_rows[n++] = Submenu(Intern(std::string("      ") + I18n::Tr(version)), version, kBuilders[m], kValues[m]);
        }
    }
    count = n;
    return s_rows;
}

void Follow(int focusRow) {
    if (IsSubmenuActive() || focusRow < 0 || focusRow >= kMaxRows) return;
    if (g.rowMove[focusRow] >= 0) Select(g.rowMove[focusRow]);
    g.onHead = g.rowHead[focusRow];
    if (g.selected < 0 && !g.moves.empty()) Select(0);
}

}

Row* HelpPage_Moves(int& count) { return HelpMoves::List(count); }
bool HelpMovesHasPreview() { return !HelpMoves::g.moves.empty(); }
void HelpMovesSide(ImDrawList* dl, float x, float y, float w, float h, int focusRow) {
    HelpMoves::Follow(focusRow);
    HelpMoves::Side(dl, x, y, w, h);
}
void ReleaseHelpMoveTexture() { HelpMoves::ReleaseCache(); }
