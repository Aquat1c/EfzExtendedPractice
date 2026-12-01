#include "../include/gui/framebar.h"
#include "../include/gui/framebar_model.h"
#include "../include/gui/custom_menu/fonts.h"
#include "../include/game/game_state.h"
#include "../include/gui/imgui_impl.h"
#include "../include/utils/utilities.h"
#include "../include/utils/config.h"
#include "../include/utils/i18n.h"
#include "../include/core/constants.h"
#include "../include/core/memory.h"
#include "../include/game/character_settings.h"
#include "../include/game/collision_box_policy.h"
#include "../include/game/collision_hook.h"
#include "../include/game/frame_advantage.h"
#include "../include/game/mission/move_notation_tables.h"
#include "../include/game/move_timing_policy.h"
#include "../include/game/frame_monitor.h"
#include "../3rdparty/imgui/imgui.h"

#include <windows.h>
#include <atomic>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

namespace FrameBar {

std::atomic<bool> g_enabled{false};

namespace {

enum class Cat : uint8_t {
    None = 0,
    Neutral,
    WalkFwd,
    WalkBack,
    PreJump,
    JumpNeutral,
    JumpFwd,
    JumpBack,
    DoubleJumpNeutral,
    DoubleJumpFwd,
    DoubleJumpBack,
    Falling,
    Landing,
    Crouch,
    DashFwd,
    DashBack,
    AirDashNeutral,
    AirDashFwd,
    AirDashBack,
    AttackStartup,
    AttackActive,
    AttackRecovery,
    Blockstun,
    Hitstun,
    Launched,
    AirtechFwd,
    AirtechBack,
    Groundtech,
    SpecialStun,
    Thrown,
    RG,
    SuperFlash,
    HitstopShared,
    COUNT_
};

struct Cell {
    Cat   cat       = Cat::None;
    short moveID    = 0;
    // +0x14A state timer: hit-hitstop on the attacker, block/hit freeze on the defender.
    // Holds both despite the name; rendered as ST.
    short blockstun = 0;
    // +0x124 untech counter, set on hit from attack_data+178 and combo damage scaling.
    short untech    = 0;
    // +0x0A: frame index within the active move's animation.
    short frameIdx  = 0;
    // +0x14C superflash freeze, despite the name: only the IC/super activator has it > 0.
    // While set on either player the flash counter (+0x30C4) pauses. Rendered as SF.
    short hitstop   = 0;
    // +0x14E - frames since leaving ground. RG locks at >= 30 internal.
    short airTime   = 0;
    // +0x174 - combo length the attacker has on opponent.
    short combo     = 0;
    // +0x104: combo drop window, counts 180 to 0.
    short comboTimer= 0;
    // +0x138: RG-attempt cooldown (the engine's 10F lock-out).
    short rgCooldown= 0;
    // +0x130 / +0x140: collision and air-interaction lockouts.
    unsigned char frameLockout = 0;
    short collisionLockout = 0;
    // +0x16C - attacker move countdown; engine decrements after each resolve.
    short attackTimer = 0;
    // +0x168 - raw collision/result latch; its values are not typed outcomes.
    int   hitState  = 0;
    // +0x170 - guard / RC-marked flag (defender in guard, or attacker
    // marked-as-RGd by defender's RG).
    int   guardFlag = 0;
    // +0x144 - counter-hit confirmed this frame (set when both attack flag
    // 0x2000 and defender hit-flag 0x2000 align).
    int   counterHit= 0;
    // +0x134 - Guard Gauge (0..360).
    float guardGauge= 0;
    // +0x30C4 - flash overlay visual counter (counts down per non-frozen
    // frame). Different from `hitstop` above.
    int   superflash= 0;
    // frame_data + 0xAA / + 0xB0 - attack and hit property bitfields read
    // from the current 200-byte frame data block.
    unsigned short atkFlags = 0;
    unsigned short hitFlags = 0;
    unsigned short guardFlags = 0;
    short stateLockout = 0;      // +0x13A, blocks normal guard/RG in collision code
    short specialState = 0;      // +0x13C, collision early-out / special lockout
    short baseDamage = 0;        // frame_data +0xA0, attack-data presence check
    short chipDamage = 0;        // frame_data +0xA8, block chip / guard data
    short attackerFreeze = 0;    // frame_data +0xC2, copied into attacker +0x14A on contact
    short defenderFreeze = 0;    // frame_data +0xC4, copied into defender +0x14A on contact
    unsigned char airMobility1 = 0;
    unsigned char airMobility2 = 0;
    char  attackBoxes = 0;       // 0..4 non-empty character attack boxes at frame_data+80
    short projectileBoxes = 0;
    char  projectiles = 0;
    bool  activeHitbox = false;
    bool  projectileHitbox = false;
    bool  inHitstop   = false;   // this side's scripts held by own +0x14A, not superflash
    bool  attackData  = false;
    bool  engineBusy  = false;
    bool  canBlockNow = false;
    bool  canRGNow    = false;
    bool  firstActiveMarker = false;
    int   firstActive = -1;
    int   activeCount = 0;
    int   totalBusyFrames = 0;
};

struct Side {
    short prevMoveID = 0;
    bool  prevAirborne = false;
    bool  dashSequenceActive = false;
    bool  dashSequenceStartedAirborne = false;
    int   activeRunFrames = 0;
    bool  haveSeenActiveBox = false;
    bool  contacted = false;
    short prevHitstop = 0;
    short prevOppFlash = 0;
    int   activeCounter = 0;
    int   firstActiveCounter = 0;
    int   firstActive = -1;
    int   totalBusyCounter = 0;
    int   totalBusyMemory = 0;
    bool  firstActiveCaptured = false;
    bool  firstActiveEdge = false;
    MoveTiming::Tracker timing;
    short noteMoveId = -1;
    const char* moveNote = nullptr;
    bool moveIsCommand = false;
    Model::Kind prevKind = Model::Kind::Blank;
};

Side g_p1;
Side g_p2;
Cell g_raw[2][Model::kRingTicks];

Model::Ring g_ring;
bool g_endSampled = false;
std::mutex g_lock;
std::atomic<uint32_t> g_contactCursor{0};

// Collision gate: low byte of player+0x168 == 0 and short at player+0x16C > 0.
// Projectiles: 64 entries at player+0x4D0, frame data through player+0x164.
constexpr uintptr_t kAnimVisualTableOffset        = 0x10;
constexpr uintptr_t kVisualFrameStride            = 12;
constexpr uintptr_t kVisualFrameOriginOffset      = 4;    // two shorts: x-origin, y-origin
constexpr uintptr_t kSpecialCollisionBoxOffset    = 144;  // defender body/special box
constexpr uintptr_t kProjectileHeadOffset         = 0x2CC;
constexpr uintptr_t kProjectileTailOffset         = 0x2CA;
constexpr uintptr_t kProjectileAliveFlagsOffset   = 0x3D0;
constexpr uintptr_t kProjectileEntryBaseOffset    = 0x4D0;
constexpr uintptr_t kProjectileEntryStride        = 0x98;
constexpr uintptr_t kProjectilePatternOffset      = 0x00;
constexpr uintptr_t kProjectileFrameOffset        = 0x02;
constexpr uintptr_t kProjectileVisualTableOffset  = 0x08;
constexpr uintptr_t kProjectileXOffset            = 0x18;
constexpr uintptr_t kProjectileYOffset            = 0x20;
constexpr uintptr_t kProjectileFacingOffset       = 0x48;
constexpr uintptr_t kProjectileDestroyedOffset    = 0x80;
constexpr uintptr_t kProjectileLifeOffset         = 0x84;
constexpr int       kProjectileSlotCount          = 64;
constexpr int       kAttackBoxCount               = 4;
constexpr int       kHurtBoxCount                 = 5;
constexpr int       kProjectileThreatFlagCapacity = 16;

struct RawBox {
    int l = 0;
    int t = 0;
    int r = 0;
    int b = 0;
};

struct RectI {
    int l = 0;
    int t = 0;
    int r = 0;
    int b = 0;
};

struct VisualPose {
    short originX = 0;
    short originY = 0;
    bool ok = false;
};

struct ProjectileActivity {
    int slots = 0;
    int boxes = 0;
    unsigned short atkFlags = 0;
    unsigned short threatFlags[kProjectileThreatFlagCapacity]{};
    int threatFlagCount = 0;
};

struct Sample {
    uintptr_t base = 0;
    uintptr_t frameData = 0;
    short moveID = 0;
    short frameIdx = 0;
    short stateTimer = 0;
    short untech = 0;
    short superFreeze = 0;
    short airTime = 0;
    short combo = 0;
    short comboTimer = 0;
    short rgCooldown = 0;
    unsigned char frameLockout = 0;
    short stateLockout = 0;
    short specialState = 0;
    short cooldown3 = 0;
    short cooldown4 = 0;
    short attackTimer = 0;
    int hitState = 0;
    int guardFlag = 0;
    int counterHit = 0;
    int superflash = 0;
    float guardGauge = 0.0f;
    double x = 0.0;
    double y = 0.0;
    double xVel = 0.0;
    double yVel = 0.0;
    signed char facing = 1;
    signed char blockDir = 0;
    unsigned char blockStance = 0;
    unsigned char airMobility1 = 0;
    unsigned char airMobility2 = 0;
    unsigned short atkFlags = 0;
    unsigned short hitFlags = 0;
    unsigned short guardFlags = 0;
    short baseDamage = 0;
    short chipDamage = 0;
    short attackerFreeze = 0;
    short defenderFreeze = 0;
    int attackBoxes = 0;
    int projectileBoxes = 0;
    int projectiles = 0;
    unsigned short projectileAtkFlags = 0;
    unsigned short projectileThreatFlags[kProjectileThreatFlagCapacity]{};
    int projectileThreatFlagCount = 0;
    bool activeHitbox = false;
    bool projectileHitbox = false;
    bool contact = false;
    bool entityContact = false;
    bool attackData = false;
    bool engineBusy = false;
    bool canBlockOpponent = false;
    bool canRGOpponent = false;
};

enum class MoveDir : uint8_t {
    Neutral,
    Forward,
    Back
};

bool IsDoubleJumpState(short m) {
    return m == DOUBLE_JUMP_NEUTRAL_ID ||
           m == DOUBLE_JUMP_FWD_ID ||
           m == DOUBLE_JUMP_BACK_ID;
}

bool IsJumpState(short m) {
    return m == STRAIGHT_JUMP_ID ||
           m == FORWARD_JUMP_ID ||
           m == BACKWARD_JUMP_ID;
}

bool IsLandingState(short m) {
    return m == LANDING_ID ||
           m == LANDING_1_ID ||
           m == LANDING_2_ID ||
           m == LANDING_3_ID;
}

bool IsDashMoveID(short m) {
    return IsDashState(m) ||
           m == FORWARD_DASH_RECOVERY_SENTINEL_ID ||
           m == KAORI_FORWARD_DASH_START_ID;
}

bool IsAirborneForMovement(const Sample& s) {
    return s.y < 0.0;
}

MoveDir MoveDirectionFromVelocity(const Sample& s) {
    const signed char facing = (s.facing < 0) ? -1 : 1;
    if (s.xVel > 0.001 || s.xVel < -0.001) {
        return (s.xVel * (double)facing > 0.0) ? MoveDir::Forward : MoveDir::Back;
    }
    return MoveDir::Neutral;
}

MoveDir MoveDirectionFromState(const Sample& s) {
    switch (s.moveID) {
        case WALK_FWD_ID:
        case FORWARD_JUMP_ID:
        case DOUBLE_JUMP_FWD_ID:
        case FORWARD_DASH_START_ID:
        case AIR_FORWARD_DASH_ID:
        case FORWARD_DASH_RECOVERY_SENTINEL_ID:
        case KAORI_FORWARD_DASH_START_ID:
            return MoveDir::Forward;
        case WALK_BACK_ID:
        case BACKWARD_JUMP_ID:
        case DOUBLE_JUMP_BACK_ID:
        case GROUND_BACKWARD_DASH_ID:
        case AIR_BACKWARD_DASH_ID:
            return MoveDir::Back;
        default:
            return MoveDir::Neutral;
    }
}

MoveDir MoveDirectionFromInput(const Sample& s) {
    const signed char facing = (s.facing < 0) ? -1 : 1;
    if (s.blockDir == 0) return MoveDir::Neutral;
    return (s.blockDir * facing > 0) ? MoveDir::Forward : MoveDir::Back;
}

MoveDir MovementDirection(const Sample& s) {
    const MoveDir byState = MoveDirectionFromState(s);
    if (byState != MoveDir::Neutral) return byState;
    const MoveDir byVelocity = MoveDirectionFromVelocity(s);
    if (byVelocity != MoveDir::Neutral) return byVelocity;
    return MoveDirectionFromInput(s);
}

Cat DashCatFor(Side& side, const Sample& s) {
    const MoveDir d = MovementDirection(s);
    if (!side.dashSequenceActive || !IsDashMoveID(side.prevMoveID)) {
        side.dashSequenceActive = true;
        side.dashSequenceStartedAirborne = IsAirborneForMovement(s) && side.prevAirborne;
    }

    const bool airborne = side.dashSequenceStartedAirborne;
    if (airborne) {
        if (d == MoveDir::Forward) return Cat::AirDashFwd;
        if (d == MoveDir::Back) return Cat::AirDashBack;
        return Cat::AirDashNeutral;
    }
    return d == MoveDir::Back ? Cat::DashBack : Cat::DashFwd;
}

Cat ClassifySample(Side& side, const Sample& s) {
    const short m = s.moveID;

    if (!IsDashMoveID(m)) {
        side.dashSequenceActive = false;
        side.dashSequenceStartedAirborne = false;
    }

    if (s.superFreeze > 0 || m == GROUND_IC_ID || m == AIR_IC_ID) return Cat::SuperFlash;

    if (IsRecoilGuard(m))    return Cat::RG;
    if (m == FORWARD_AIRTECH) return Cat::AirtechFwd;
    if (m == BACKWARD_AIRTECH) return Cat::AirtechBack;
    if (IsGroundtech(m))     return Cat::Groundtech;
    if (MoveTiming::ReadsAsThrown(s.hitState, IsThrown(m), s.attackData || IsAttackMove(m))) return Cat::Thrown;
    if (m == STAND_GUARD_ID || m == CROUCH_GUARD_ID || m == AIR_GUARD_ID
        || m == CROUCH_GUARD_STUN1 || m == CROUCH_GUARD_STUN2)
        return Cat::Blockstun;
    if (IsBlockstun(m))      return Cat::Blockstun;
    if (IsHitstun(m))        return Cat::Hitstun;
    if (IsLaunched(m))       return Cat::Launched;
    if (IsSpecialStun(m))    return Cat::SpecialStun;

    if (IsDashMoveID(m)) {
        return DashCatFor(side, s);
    }

    if (s.stateTimer > 0 && s.guardFlag && !s.attackData && !IsAttackMove(m)) {
        return Cat::Blockstun;
    }
    if ((s.stateTimer > 0 || s.untech > 0) &&
        !s.guardFlag && !s.attackData && !IsAttackMove(m)) {
        return IsAirborneForMovement(s) ? Cat::Launched : Cat::Hitstun;
    }

    if (s.attackData || IsAttackMove(m)) return Cat::AttackStartup;

    if (m == PREJUMP_ID) return Cat::PreJump;
    if (m == STRAIGHT_JUMP_ID) return Cat::JumpNeutral;
    if (m == FORWARD_JUMP_ID) return Cat::JumpFwd;
    if (m == BACKWARD_JUMP_ID) return Cat::JumpBack;
    if (m == DOUBLE_JUMP_NEUTRAL_ID) return Cat::DoubleJumpNeutral;
    if (m == DOUBLE_JUMP_FWD_ID) return Cat::DoubleJumpFwd;
    if (m == DOUBLE_JUMP_BACK_ID) return Cat::DoubleJumpBack;
    if (m == FALLING_ID) return Cat::Falling;
    if (IsLandingState(m)) return Cat::Landing;
    if (m == WALK_FWD_ID) return Cat::WalkFwd;
    if (m == WALK_BACK_ID) return Cat::WalkBack;
    if (m == CROUCH_ID || m == CROUCH_TO_STAND_ID) return Cat::Crouch;
    if (m == IDLE_MOVE_ID) return Cat::Neutral;
    if (IsActionable(m))   return Cat::Neutral;
    return Cat::Neutral;
}

const char* CatName(Cat c) {
    switch (c) {
        case Cat::Neutral:        return "NEUTRAL";
        case Cat::WalkFwd:        return "WALK-F";
        case Cat::WalkBack:       return "WALK-B";
        case Cat::PreJump:        return "PREJUMP";
        case Cat::JumpNeutral:    return "JUMP";
        case Cat::JumpFwd:        return "JUMP-F";
        case Cat::JumpBack:       return "JUMP-B";
        case Cat::DoubleJumpNeutral:return "DJUMP";
        case Cat::DoubleJumpFwd:  return "DJUMP-F";
        case Cat::DoubleJumpBack: return "DJUMP-B";
        case Cat::Falling:        return "FALL";
        case Cat::Landing:        return "LAND";
        case Cat::Crouch:         return "CROUCH";
        case Cat::DashFwd:        return "DASH-F";
        case Cat::DashBack:       return "DASH-B";
        case Cat::AirDashNeutral: return "ADASH";
        case Cat::AirDashFwd:     return "ADASH-F";
        case Cat::AirDashBack:    return "ADASH-B";
        case Cat::AttackStartup:  return "STARTUP";
        case Cat::AttackActive:   return "ACTIVE";
        case Cat::AttackRecovery: return "RECOVERY";
        case Cat::Blockstun:      return "BLOCK";
        case Cat::Hitstun:        return "HIT";
        case Cat::Launched:       return "LAUNCH";
        case Cat::AirtechFwd:     return "TECH-F";
        case Cat::AirtechBack:    return "TECH-B";
        case Cat::Groundtech:     return "GND-TECH";
        case Cat::SpecialStun:    return "STUN";
        case Cat::Thrown:         return "THROWN";
        case Cat::RG:             return "RG";
        case Cat::SuperFlash:     return "FLASH";
        case Cat::HitstopShared:  return "HITSTOP";
        default:                  return "";
    }
}

short ReadBlockstun(uintptr_t base) {
    if (!base) return 0;
    short v = 0;
    if (!SafeReadMemory(base + BLOCKSTUN_OFFSET, &v, sizeof(v))) return 0;
    return v;
}

short ReadUntech(uintptr_t base) {
    if (!base) return 0;
    short v = 0;
    if (!SafeReadMemory(base + UNTECH_OFFSET, &v, sizeof(v))) return 0;
    return v;
}

short ReadMoveId(uintptr_t base) {
    if (!base) return 0;
    short v = 0;
    if (!SafeReadMemory(base + MOVE_ID_OFFSET, &v, sizeof(v))) return 0;
    return v;
}

short ReadFrameIdx(uintptr_t base) {
    if (!base) return 0;
    short v = 0;
    if (!SafeReadMemory(base + CURRENT_FRAME_INDEX_OFFSET, &v, sizeof(v))) return 0;
    return v;
}

short ReadShort(uintptr_t base, uintptr_t off) {
    if (!base) return 0;
    short v = 0;
    if (!SafeReadMemory(base + off, &v, sizeof(v))) return 0;
    return v;
}

int ReadDword(uintptr_t base, uintptr_t off) {
    if (!base) return 0;
    int v = 0;
    if (!SafeReadMemory(base + off, &v, sizeof(v))) return 0;
    return v;
}

float ReadFloat(uintptr_t base, uintptr_t off) {
    if (!base) return 0.0f;
    float v = 0.0f;
    if (!SafeReadMemory(base + off, &v, sizeof(v))) return 0.0f;
    return v;
}

double ReadDouble(uintptr_t base, uintptr_t off) {
    if (!base) return 0.0;
    double v = 0.0;
    if (!SafeReadMemory(base + off, &v, sizeof(v))) return 0.0;
    return v;
}

unsigned char ReadByte(uintptr_t base, uintptr_t off) {
    if (!base) return 0;
    unsigned char v = 0;
    if (!SafeReadMemory(base + off, &v, sizeof(v))) return 0;
    return v;
}

signed char ReadSignedByte(uintptr_t base, uintptr_t off) {
    if (!base) return 0;
    signed char v = 0;
    if (!SafeReadMemory(base + off, &v, sizeof(v))) return 0;
    return v;
}

unsigned short ReadFrameWord(uintptr_t frameData, uintptr_t off) {
    if (!frameData) return 0;
    unsigned short v = 0;
    if (!SafeReadMemory(frameData + off, &v, sizeof(v))) return 0;
    return v;
}

short ReadFrameShort(uintptr_t frameData, uintptr_t off) {
    if (!frameData) return 0;
    short v = 0;
    if (!SafeReadMemory(frameData + off, &v, sizeof(v))) return 0;
    return v;
}

unsigned char ReadFrameByte(uintptr_t frameData, uintptr_t off) {
    if (!frameData) return 0;
    unsigned char v = 0;
    if (!SafeReadMemory(frameData + off, &v, sizeof(v))) return 0;
    return v;
}

bool ReadRawBox(uintptr_t frameData, uintptr_t off, RawBox& out) {
    if (!frameData) return false;
    return SafeReadMemory(frameData + off, &out, sizeof(out));
}

bool BoxNonEmpty(const RawBox& box) {
    return box.r > box.l && box.b > box.t;
}

bool RectIntersects(const RectI& a, const RectI& b) {
    if (a.r <= a.l || a.b <= a.t || b.r <= b.l || b.b <= b.t) return false;
    return a.b > b.t && b.b > a.t && a.r > b.l && b.r > a.l;
}

int ToCollisionCoord(double value) {
    return static_cast<int>(value);
}

bool ReadVisualPoseFromTable(uintptr_t visualTable,
                             unsigned short patternId,
                             unsigned short frameIdx,
                             VisualPose& pose) {
    pose = VisualPose{};
    if (!visualTable) return false;
    uintptr_t framesArr = 0;
    const uintptr_t entry = visualTable + ANIM_ENTRY_STRIDE * (uintptr_t)patternId
                          + ANIM_ENTRY_FRAMES_PTR_OFFSET;
    if (!SafeReadMemory(entry, &framesArr, sizeof(framesArr)) || !framesArr) return false;
    const uintptr_t visualFrame = framesArr + kVisualFrameStride * (uintptr_t)frameIdx;
    if (!SafeReadMemory(visualFrame + kVisualFrameOriginOffset,
                        &pose.originX,
                        sizeof(pose.originX))) {
        return false;
    }
    if (!SafeReadMemory(visualFrame + kVisualFrameOriginOffset + sizeof(short),
                        &pose.originY,
                        sizeof(pose.originY))) {
        return false;
    }
    pose.ok = true;
    return true;
}

bool ReadCharacterVisualPose(uintptr_t base,
                             unsigned short patternId,
                             unsigned short frameIdx,
                             VisualPose& pose) {
    if (!base) return false;
    uintptr_t visualTable = 0;
    if (!SafeReadMemory(base + kAnimVisualTableOffset, &visualTable, sizeof(visualTable))) {
        return false;
    }
    return ReadVisualPoseFromTable(visualTable, patternId, frameIdx, pose);
}

bool BuildCharacterRect(const Sample& sample, const RawBox& box, RectI& out) {
    if (!BoxNonEmpty(box)) return false;
    VisualPose pose{};
    if (!ReadCharacterVisualPose(sample.base,
                                 static_cast<unsigned short>(sample.moveID),
                                 static_cast<unsigned short>(sample.frameIdx),
                                 pose)) {
        return false;
    }
    if (sample.facing == 1) {
        out.l = ToCollisionCoord(sample.x - 0.5 - (double)pose.originX + (double)box.l);
        out.r = ToCollisionCoord(sample.x - 0.5 - (double)pose.originX + (double)box.r);
    } else {
        out.l = ToCollisionCoord(sample.x + 0.5 + (double)pose.originX - (double)box.r);
        out.r = ToCollisionCoord(sample.x + 0.5 + (double)pose.originX - (double)box.l);
    }
    out.t = ToCollisionCoord(sample.y - (double)pose.originY + (double)box.t);
    out.b = ToCollisionCoord(sample.y - (double)pose.originY + (double)box.b);
    return out.r > out.l && out.b > out.t;
}

bool ReadProjectileVisualPose(uintptr_t entryBase,
                              unsigned short patternId,
                              unsigned short frameIdx,
                              VisualPose& pose) {
    uintptr_t visualTable = 0;
    if (!SafeReadMemory(entryBase + kProjectileVisualTableOffset, &visualTable, sizeof(visualTable))) {
        return false;
    }
    return ReadVisualPoseFromTable(visualTable, patternId, frameIdx, pose);
}

bool BuildProjectileRect(uintptr_t entryBase,
                         unsigned short patternId,
                         unsigned short frameIdx,
                         const RawBox& box,
                         RectI& out) {
    if (!BoxNonEmpty(box)) return false;
    VisualPose pose{};
    if (!ReadProjectileVisualPose(entryBase, patternId, frameIdx, pose)) return false;
    double x = 0.0;
    double y = 0.0;
    signed char facing = 1;
    if (!SafeReadMemory(entryBase + kProjectileXOffset, &x, sizeof(x))) return false;
    if (!SafeReadMemory(entryBase + kProjectileYOffset, &y, sizeof(y))) return false;
    if (!SafeReadMemory(entryBase + kProjectileFacingOffset, &facing, sizeof(facing))) return false;

    if (facing == 1) {
        out.l = ToCollisionCoord(x - 0.5 - (double)pose.originX + (double)box.l);
        out.r = ToCollisionCoord(x - 0.5 - (double)pose.originX + (double)box.r);
    } else {
        out.l = ToCollisionCoord(x + 0.5 + (double)pose.originX - (double)box.r);
        out.r = ToCollisionCoord(x + 0.5 + (double)pose.originX - (double)box.l);
    }
    out.t = ToCollisionCoord(y - (double)pose.originY + (double)box.t);
    out.b = ToCollisionCoord(y - (double)pose.originY + (double)box.b);
    return out.r > out.l && out.b > out.t;
}

// 200-byte frame block: bytes 0..79 5 hurtboxes, 80..143 4 attack boxes (16 bytes each:
// int l, t, r, b), word 170 attack flags.
uintptr_t LookupFrameDataPtr(uintptr_t base) {
    if (!base) return 0;
    uintptr_t animTable = 0;
    if (!SafeReadMemory(base + ANIM_TABLE_OFFSET, &animTable, sizeof(animTable)) || !animTable) return 0;

    short patternId = 0;
    short frameIdx  = 0;
    if (!SafeReadMemory(base + MOVE_ID_OFFSET, &patternId, sizeof(patternId))) return 0;
    if (!SafeReadMemory(base + CURRENT_FRAME_INDEX_OFFSET, &frameIdx, sizeof(frameIdx))) return 0;

    const uintptr_t entry = animTable + ANIM_ENTRY_STRIDE * (uintptr_t)(unsigned short)patternId
                          + ANIM_ENTRY_FRAMES_PTR_OFFSET;
    uintptr_t framesArr = 0;
    if (!SafeReadMemory(entry, &framesArr, sizeof(framesArr)) || !framesArr) return 0;

    return framesArr + (uintptr_t)FRAME_BLOCK_STRIDE * (uintptr_t)(unsigned short)frameIdx;
}

int CountAttackBoxes(uintptr_t frameData) {
    if (!frameData) return 0;
    int n = 0;
    for (int i = 0; i < kAttackBoxCount; ++i) {
        RawBox box{};
        if (ReadRawBox(frameData, 80 + 16 * (uintptr_t)i, box) && BoxNonEmpty(box)) ++n;
    }
    return n;
}

void AddProjectileThreatFlags(ProjectileActivity& out, unsigned short atkFlags) {
    out.atkFlags |= atkFlags;
    if ((atkFlags & FRAME_ATTACK_FLAG_BLOCK_DISABLE) != 0) return;
    for (int i = 0; i < out.threatFlagCount; ++i) {
        if (out.threatFlags[i] == atkFlags) return;
    }
    if (out.threatFlagCount < kProjectileThreatFlagCapacity) {
        out.threatFlags[out.threatFlagCount++] = atkFlags;
    }
}

ProjectileActivity ReadProjectileActivity(uintptr_t base) {
    ProjectileActivity out{};
    if (!base) return out;
    short head = 0, tail = 0;
    if (!SafeReadMemory(base + kProjectileHeadOffset, &head, sizeof(head))) return out;
    if (!SafeReadMemory(base + kProjectileTailOffset, &tail, sizeof(tail))) return out;
    if (head < 0 || tail < 0 || head >= kProjectileSlotCount || tail >= kProjectileSlotCount) return out;

    uintptr_t animTable = 0;
    SafeReadMemory(base + ANIM_TABLE_OFFSET, &animTable, sizeof(animTable));

    int i = head;
    int safety = kProjectileSlotCount;
    while (i != tail && safety-- > 0) {
        unsigned int alive = 0;
        const bool slotAlive =
            SafeReadMemory(base + kProjectileAliveFlagsOffset + 4 * i, &alive, sizeof(alive)) && alive != 0;
        if (slotAlive) {
            ++out.slots;
        }

        const uintptr_t entryBase = base + kProjectileEntryBaseOffset
                                  + kProjectileEntryStride * (uintptr_t)i;
        unsigned int destroyed = 0;
        short life = 0;
        unsigned short patternId = 0;
        unsigned short frameIdx = 0;
        if (slotAlive && animTable &&
            SafeReadMemory(entryBase + kProjectileDestroyedOffset, &destroyed, sizeof(destroyed)) &&
            SafeReadMemory(entryBase + kProjectileLifeOffset, &life, sizeof(life)) &&
            SafeReadMemory(entryBase + kProjectilePatternOffset, &patternId, sizeof(patternId)) &&
            SafeReadMemory(entryBase + kProjectileFrameOffset, &frameIdx, sizeof(frameIdx)) &&
            destroyed == 0 && life > 0) {
            uintptr_t framesArr = 0;
            const uintptr_t animEntry = animTable + ANIM_ENTRY_STRIDE * (uintptr_t)patternId
                                      + ANIM_ENTRY_FRAMES_PTR_OFFSET;
            if (SafeReadMemory(animEntry, &framesArr, sizeof(framesArr)) && framesArr) {
                const uintptr_t frameData = framesArr + (uintptr_t)FRAME_BLOCK_STRIDE * (uintptr_t)frameIdx;
                const int boxes = CountAttackBoxes(frameData);
                if (boxes > 0) {
                    const unsigned short atkFlags = ReadFrameWord(frameData, FRAME_ATTACK_PROPS_OFFSET);
                    out.boxes += boxes;
                    AddProjectileThreatFlags(out, atkFlags);
                }
            }
        }
        i = (i + 1) & (kProjectileSlotCount - 1);
    }
    return out;
}

bool IsSpecialBlockState(short moveID) {
    return (moveID >= STANDING_BLOCK_LVL1 && moveID <= AIR_GUARD_ID) ||
           (moveID >= RG_STAND_ID && moveID <= AIR_IC_ID);
}

bool FrameHasAttackData(const Sample& s) {
    if (s.attackBoxes > 0) return true;
    if (s.baseDamage > 0 || s.chipDamage > 0) return true;
    if (s.guardFlags != 0) return true;
    if (s.attackerFreeze > 0 || s.defenderFreeze > 0) return true;
    const unsigned short attackBits =
        FRAME_ATTACK_FLAG_STAND_BLOCKABLE |
        FRAME_ATTACK_FLAG_CROUCH_BLOCKABLE |
        FRAME_ATTACK_FLAG_THROW_ATTACK |
        FRAME_ATTACK_FLAG_WALLBOUNCE |
        FRAME_ATTACK_FLAG_GROUND_BOUNCE |
        FRAME_ATTACK_FLAG_COUNTER_MOVE |
        FRAME_ATTACK_FLAG_BLOCK_DISABLE;
    return (s.atkFlags & attackBits) != 0;
}

bool ValidateBlockStanceLikeEFZ(const Sample& defender, const Sample& attacker, unsigned short attackFlags) {
    // Matches validateBlockStance: signed direction (+0x188) vs 1 - 2 * (opponentX > selfX).
    // Guard/RG states keep blocking if the direction byte is momentarily neutral.
    const signed char requiredDirection =
        static_cast<signed char>(1 - 2 * (attacker.x - defender.x > 0.0));
    if (defender.blockDir != requiredDirection &&
        (!IsSpecialBlockState(defender.moveID) || defender.blockDir == 0)) {
        return false;
    }

    const bool standBlockable  = (attackFlags & FRAME_ATTACK_FLAG_STAND_BLOCKABLE) != 0;
    const bool crouchBlockable = (attackFlags & FRAME_ATTACK_FLAG_CROUCH_BLOCKABLE) != 0;
    if (defender.y == 0.0) {
        if (!crouchBlockable && defender.blockStance == 1) return false;
        if (!standBlockable && defender.blockStance != 1) return false;
    }
    return true;
}

bool CollisionCanReachDefenderLikeEFZ(const Sample& defender, unsigned short attackFlags) {
    if ((defender.hitFlags & FRAME_HIT_FLAG_DEFENDER_IMMUNE) != 0) return false;
    if (defender.frameLockout > 0 && (attackFlags & FRAME_ATTACK_FLAG_AIRBORNE) != 0) return false;
    if (defender.specialState != 0) return false;
    return true;
}

bool CharacterAttackIntersectsDefenderLikeEFZ(const Sample& attacker, const Sample& defender) {
    if (!attacker.activeHitbox) return false;
    if (!CollisionCanReachDefenderLikeEFZ(defender, attacker.atkFlags)) return false;

    const bool useSpecialBox = (attacker.atkFlags & FRAME_ATTACK_FLAG_AIRBORNE) != 0;
    RawBox defenderSpecial{};
    RectI defenderSpecialRect{};
    bool defenderSpecialValid = false;
    if (useSpecialBox) {
        defenderSpecialValid =
            ReadRawBox(defender.frameData, kSpecialCollisionBoxOffset, defenderSpecial) &&
            BuildCharacterRect(defender, defenderSpecial, defenderSpecialRect);
    }

    for (int i = 0; i < kAttackBoxCount; ++i) {
        RawBox attackBox{};
        RectI attackRect{};
        if (!ReadRawBox(attacker.frameData, 80 + 16 * (uintptr_t)i, attackBox) ||
            !BuildCharacterRect(attacker, attackBox, attackRect)) {
            continue;
        }

        if (useSpecialBox) {
            if (defenderSpecialValid && RectIntersects(attackRect, defenderSpecialRect)) return true;
            continue;
        }

        for (int j = 0; j < kHurtBoxCount; ++j) {
            RawBox hurtBox{};
            RectI hurtRect{};
            if (ReadRawBox(defender.frameData, 16 * (uintptr_t)j, hurtBox) &&
                BuildCharacterRect(defender, hurtBox, hurtRect) &&
                RectIntersects(attackRect, hurtRect)) {
                return true;
            }
        }
    }
    return false;
}

bool ProjectileAttackIntersectsDefenderLikeEFZ(const Sample& defender,
                                               uintptr_t entryBase,
                                               uintptr_t projectileFrameData,
                                               unsigned short patternId,
                                               unsigned short frameIdx,
                                               unsigned short attackFlags) {
    if (!CollisionCanReachDefenderLikeEFZ(defender, attackFlags)) return false;

    const bool useSpecialBox = (attackFlags & FRAME_ATTACK_FLAG_AIRBORNE) != 0;
    RawBox defenderSpecial{};
    RectI defenderSpecialRect{};
    bool defenderSpecialValid = false;
    if (useSpecialBox) {
        defenderSpecialValid =
            ReadRawBox(defender.frameData, kSpecialCollisionBoxOffset, defenderSpecial) &&
            BuildCharacterRect(defender, defenderSpecial, defenderSpecialRect);
    }

    for (int i = 0; i < kAttackBoxCount; ++i) {
        RawBox attackBox{};
        RectI attackRect{};
        if (!ReadRawBox(projectileFrameData, 80 + 16 * (uintptr_t)i, attackBox) ||
            !BuildProjectileRect(entryBase, patternId, frameIdx, attackBox, attackRect)) {
            continue;
        }

        if (useSpecialBox) {
            if (defenderSpecialValid && RectIntersects(attackRect, defenderSpecialRect)) return true;
            continue;
        }

        for (int j = 0; j < kHurtBoxCount; ++j) {
            RawBox hurtBox{};
            RectI hurtRect{};
            if (ReadRawBox(defender.frameData, 16 * (uintptr_t)j, hurtBox) &&
                BuildCharacterRect(defender, hurtBox, hurtRect) &&
                RectIntersects(attackRect, hurtRect)) {
                return true;
            }
        }
    }
    return false;
}

bool CanBlockThreatLikeEFZ(const Sample& defender, const Sample& attacker, unsigned short attackFlags) {
    if ((attackFlags & FRAME_ATTACK_FLAG_BLOCK_DISABLE) != 0) return false;
    return defender.guardFlag != 0 &&
           defender.airTime >= 30 &&
           defender.stateLockout <= 0 &&
           ValidateBlockStanceLikeEFZ(defender, attacker, attackFlags);
}

bool CanRecoilGuardThreatLikeEFZ(const Sample& defender, const Sample& attacker, unsigned short attackFlags) {
    if (defender.stateLockout > 0) return false;
    if ((attackFlags & FRAME_ATTACK_FLAG_BLOCK_DISABLE) != 0) return false;
    if ((defender.hitFlags & FRAME_HIT_FLAG_BLOCKABLE) == 0) return false;
    if ((attackFlags & FRAME_ATTACK_FLAG_SPECIAL_ANIM) == 0 &&
        defender.y < 0.0 &&
        defender.airTime < 30) {
        return false;
    }
    return ValidateBlockStanceLikeEFZ(defender, attacker, attackFlags);
}

enum class ThreatCheckKind : uint8_t {
    Block,
    RecoilGuard
};

bool AnyProjectileThreatMatchesLikeEFZ(const Sample& defender,
                                       const Sample& attacker,
                                       ThreatCheckKind kind) {
    if (!attacker.base || !attacker.projectileHitbox) return false;
    short head = 0, tail = 0;
    if (!SafeReadMemory(attacker.base + kProjectileHeadOffset, &head, sizeof(head))) return false;
    if (!SafeReadMemory(attacker.base + kProjectileTailOffset, &tail, sizeof(tail))) return false;
    if (head < 0 || tail < 0 || head >= kProjectileSlotCount || tail >= kProjectileSlotCount) return false;

    uintptr_t animTable = 0;
    if (!SafeReadMemory(attacker.base + ANIM_TABLE_OFFSET, &animTable, sizeof(animTable)) || !animTable) {
        return false;
    }

    int i = head;
    int safety = kProjectileSlotCount;
    while (i != tail && safety-- > 0) {
        unsigned int alive = 0;
        const bool slotAlive =
            SafeReadMemory(attacker.base + kProjectileAliveFlagsOffset + 4 * i, &alive, sizeof(alive)) &&
            alive != 0;
        const uintptr_t entryBase = attacker.base + kProjectileEntryBaseOffset
                                  + kProjectileEntryStride * (uintptr_t)i;
        unsigned int destroyed = 0;
        short life = 0;
        unsigned short patternId = 0;
        unsigned short frameIdx = 0;
        if (slotAlive &&
            SafeReadMemory(entryBase + kProjectileDestroyedOffset, &destroyed, sizeof(destroyed)) &&
            SafeReadMemory(entryBase + kProjectileLifeOffset, &life, sizeof(life)) &&
            SafeReadMemory(entryBase + kProjectilePatternOffset, &patternId, sizeof(patternId)) &&
            SafeReadMemory(entryBase + kProjectileFrameOffset, &frameIdx, sizeof(frameIdx)) &&
            destroyed == 0 && life > 0) {
            uintptr_t framesArr = 0;
            const uintptr_t animEntry = animTable + ANIM_ENTRY_STRIDE * (uintptr_t)patternId
                                      + ANIM_ENTRY_FRAMES_PTR_OFFSET;
            if (SafeReadMemory(animEntry, &framesArr, sizeof(framesArr)) && framesArr) {
                const uintptr_t frameData = framesArr + (uintptr_t)FRAME_BLOCK_STRIDE * (uintptr_t)frameIdx;
                const int boxes = CountAttackBoxes(frameData);
                if (boxes > 0) {
                    const unsigned short atkFlags = ReadFrameWord(frameData, FRAME_ATTACK_PROPS_OFFSET);
                    const bool eligible =
                        (kind == ThreatCheckKind::Block)
                            ? CanBlockThreatLikeEFZ(defender, attacker, atkFlags)
                            : CanRecoilGuardThreatLikeEFZ(defender, attacker, atkFlags);
                    if (eligible &&
                        ProjectileAttackIntersectsDefenderLikeEFZ(defender, entryBase, frameData,
                                                                  patternId, frameIdx, atkFlags)) {
                        return true;
                    }
                }
            }
        }
        i = (i + 1) & (kProjectileSlotCount - 1);
    }
    return false;
}

bool CanBlockLikeEFZ(const Sample& defender, const Sample& attacker) {
    if (attacker.activeHitbox &&
        CharacterAttackIntersectsDefenderLikeEFZ(attacker, defender) &&
        CanBlockThreatLikeEFZ(defender, attacker, attacker.atkFlags)) {
        return true;
    }
    return AnyProjectileThreatMatchesLikeEFZ(defender, attacker, ThreatCheckKind::Block);
}

bool CanRecoilGuardLikeEFZ(const Sample& defender, const Sample& attacker) {
    if (attacker.activeHitbox &&
        CharacterAttackIntersectsDefenderLikeEFZ(attacker, defender) &&
        CanRecoilGuardThreatLikeEFZ(defender, attacker, attacker.atkFlags)) {
        return true;
    }
    return AnyProjectileThreatMatchesLikeEFZ(defender, attacker, ThreatCheckKind::RecoilGuard);
}

bool IsEngineBusy(const Sample& s) {
    return s.attackData ||
           s.attackBoxes > 0 ||
           s.activeHitbox ||
           s.projectileHitbox ||
           s.projectiles > 0 ||
           s.stateTimer > 0 ||
           s.superFreeze > 0 ||
           s.superflash > 0 ||
           s.hitState != 0 ||
            s.frameLockout > 0 ||
            s.rgCooldown > 0 ||
           s.stateLockout > 0 ||
           s.specialState > 0 ||
           s.cooldown3 > 0 ||
           s.cooldown4 > 0 ||
           !IsActionable(s.moveID);
}

Sample ReadSample(uintptr_t base) {
    Sample s{};
    s.base = base;
    s.moveID = ReadMoveId(base);
    s.frameIdx = ReadFrameIdx(base);
    s.frameData = LookupFrameDataPtr(base);
    s.attackBoxes = CountAttackBoxes(s.frameData);
    s.activeHitbox = CollisionBoxPolicy::CharacterHitCanConnect(
        s.attackBoxes,
        ReadByte(base, PLAYER_HIT_STATE_OFFSET),
        ReadShort(base, PLAYER_ATTACK_TIMER_OFFSET));
    const ProjectileActivity projectiles = ReadProjectileActivity(base);
    s.projectiles = projectiles.slots;
    s.projectileBoxes = projectiles.boxes;
    s.projectileAtkFlags = projectiles.atkFlags;
    s.projectileThreatFlagCount = projectiles.threatFlagCount;
    for (int i = 0; i < s.projectileThreatFlagCount; ++i) {
        s.projectileThreatFlags[i] = projectiles.threatFlags[i];
    }
    s.projectileHitbox = s.projectileBoxes > 0;
    s.stateTimer = ReadShort(base, BLOCKSTUN_OFFSET);
    s.untech = ReadShort(base, UNTECH_OFFSET);
    s.superFreeze = ReadShort(base, SUPERFLASH_FREEZE_OFFSET);
    s.airTime = ReadShort(base, AIRTIME_OFFSET);
    s.combo = ReadShort(base, PLAYER_COMBO_COUNTER_OFFSET);
    s.comboTimer = ReadShort(base, PLAYER_COMBO_TIMER_OFFSET);
    s.frameLockout = ReadByte(base, PLAYER_FRAME_LOCKOUT_OFFSET);
    s.rgCooldown = ReadShort(base, PLAYER_RG_COOLDOWN_OFFSET);
    s.stateLockout = ReadShort(base, PLAYER_STATE_LOCKOUT_OFFSET);
    s.specialState = ReadShort(base, PLAYER_SPECIAL_STATE_OFFSET);
    s.cooldown3 = ReadShort(base, PLAYER_STATE_COOLDOWN3_OFFSET);
    s.cooldown4 = ReadShort(base, PLAYER_STATE_COOLDOWN4_OFFSET);
    s.attackTimer = ReadShort(base, PLAYER_ATTACK_TIMER_OFFSET);
    s.hitState = ReadDword(base, PLAYER_HIT_STATE_OFFSET);
    s.guardFlag = ReadDword(base, PLAYER_GUARD_FLAG_OFFSET);
    s.counterHit = ReadDword(base, PLAYER_COUNTER_HIT_FLAG_OFFSET);
    s.guardGauge = ReadFloat(base, PLAYER_GUARD_GAUGE_OFFSET);
    s.superflash = ReadDword(base, PLAYER_SUPERFLASH_COUNTER_OFFSET);
    s.x = ReadDouble(base, XPOS_OFFSET);
    s.y = ReadDouble(base, YPOS_OFFSET);
    s.xVel = ReadDouble(base, XVEL_OFFSET);
    s.yVel = ReadDouble(base, YVEL_OFFSET);
    s.facing = ReadSignedByte(base, FACING_DIRECTION_OFFSET);
    s.blockDir = ReadSignedByte(base, BLOCK_DIRECTION_OFFSET);
    s.blockStance = ReadByte(base, BLOCK_STANCE_OFFSET);
    s.airMobility1 = ReadByte(base, AIR_MOBILITY_COUNTER1_OFFSET);
    s.airMobility2 = ReadByte(base, AIR_MOBILITY_COUNTER2_OFFSET);
    s.atkFlags = ReadFrameWord(s.frameData, FRAME_ATTACK_PROPS_OFFSET);
    s.hitFlags = ReadFrameWord(s.frameData, FRAME_HIT_PROPS_OFFSET);
    s.guardFlags = ReadFrameWord(s.frameData, FRAME_GUARD_PROPS_OFFSET);
    s.baseDamage = ReadFrameShort(s.frameData, ATTACK_DATA_BASE_DAMAGE_OFFSET);
    s.chipDamage = ReadFrameShort(s.frameData, ATTACK_DATA_CHIP_DAMAGE_OFFSET);
    s.attackerFreeze = ReadFrameShort(s.frameData, ATTACK_DATA_ATTACKER_HITSTOP);
    s.defenderFreeze = ReadFrameShort(s.frameData, ATTACK_DATA_DEFENDER_HITSTOP);
    s.attackData = FrameHasAttackData(s);
    s.engineBusy = IsEngineBusy(s);
    return s;
}

Cat RefineAttackerCat(Side& self, Cat selfCat, const Sample& sample) {
    if (selfCat != Cat::AttackStartup) return selfCat;
    if (sample.activeHitbox || sample.projectileHitbox) {
        self.haveSeenActiveBox = true;
        return Cat::AttackActive;
    }
    return self.haveSeenActiveBox ? Cat::AttackRecovery : Cat::AttackStartup;
}

void ResetSideTracking(Side& s) {
    s.prevMoveID = 0;
    s.prevAirborne = false;
    s.dashSequenceActive = false;
    s.dashSequenceStartedAirborne = false;
    s.activeRunFrames = 0;
    s.haveSeenActiveBox = false;
    s.contacted = false;
    s.prevHitstop = 0;
    s.prevOppFlash = 0;
    s.activeCounter = 0;
    s.firstActiveCounter = 0;
    s.firstActive = -1;
    s.totalBusyCounter = 0;
    s.totalBusyMemory = 0;
    s.firstActiveCaptured = false;
    s.firstActiveEdge = false;
}

void UpdateSideCounters(Side& s, Sample& sample, Cat rawCat, bool frozen) {
    s.firstActiveEdge = false;
    const bool isAttackState =
        rawCat == Cat::AttackStartup ||
        rawCat == Cat::AttackActive ||
        rawCat == Cat::AttackRecovery;
    const bool newMove = sample.moveID != s.prevMoveID;

    if (s.noteMoveId != sample.moveID) {
        s.noteMoveId = sample.moveID;
        s.moveNote = nullptr;
        s.moveIsCommand = false;
        char charName[16] = {};
        if (SafeReadMemory(sample.base + CHARACTER_NAME_OFFSET, charName, sizeof(charName) - 1)) {
            namespace Names = Mission::MoveNames;
            const std::string internalName = CharacterSettings::GetCharacterInternalName(
                CharacterSettings::GetCharacterID(charName));
            const auto* note = Names::Find(internalName.c_str(), sample.moveID);
            if (note) s.moveNote = note->note;
            s.moveIsCommand = MoveTiming::StartsNewRecord(
                note != nullptr,
                note && Names::HasRole(note->role, Names::MoveRole::DirectInput | Names::MoveRole::InputFollowup),
                IsAttackMove(sample.moveID));
        }
    }

    if (newMove && (!isAttackState || s.moveIsCommand)) {
        s.activeRunFrames = 0;
        s.haveSeenActiveBox = false;
        s.contacted = false;
        if (isAttackState || sample.engineBusy) {
            s.activeCounter = 0;
            s.firstActiveCounter = 0;
            s.firstActive = -1;
            s.firstActiveCaptured = false;
        }
    }

    const bool gateOpen = sample.activeHitbox;
    sample.activeHitbox = MoveTiming::ActiveThisTick(gateOpen, sample.contact, s.contacted, sample.attackBoxes > 0);
    if (sample.contact) s.contacted = true;

    const bool ticked = !frozen || sample.contact;
    if (ticked) {
        const bool stunned = rawCat == Cat::Hitstun || rawCat == Cat::Blockstun ||
                             rawCat == Cat::Launched || rawCat == Cat::SpecialStun ||
                             rawCat == Cat::Thrown || rawCat == Cat::RG;
        MoveTiming::Tick tick;
        tick.inAttack = isAttackState;
        tick.interrupted = stunned;
        tick.moveId = sample.moveID;
        tick.label = s.moveNote;
        tick.isCommand = s.moveIsCommand;
        tick.hitActive = gateOpen;
        tick.boxesPresent = sample.attackBoxes > 0;
        tick.contact = sample.contact;
        s.timing.Feed(tick);
    }

    if (!isAttackState && !sample.engineBusy) {
        s.activeRunFrames = 0;
        s.haveSeenActiveBox = false;
        s.contacted = false;
        s.activeCounter = 0;
        s.firstActiveCounter = 0;
        s.firstActiveCaptured = false;
        s.firstActive = -1;
        s.totalBusyCounter = 0;
    } else if (ticked) {
        if (sample.engineBusy) {
            ++s.totalBusyCounter;
            s.totalBusyMemory = s.totalBusyCounter;
            if (!s.firstActiveCaptured) ++s.firstActiveCounter;
        } else {
            s.totalBusyCounter = 0;
        }

        if (isAttackState) ++s.activeRunFrames;
    }

    const bool activeNow = sample.activeHitbox || sample.projectileHitbox;
    if (ticked && activeNow) {
        ++s.activeCounter;
        if (!s.firstActiveCaptured) {
            s.firstActive = s.firstActiveCounter;
            s.firstActiveCaptured = true;
            s.firstActiveEdge = true;
        }
    } else if (!isAttackState && !sample.projectileHitbox) {
        s.activeCounter = 0;
    }

}

Model::Kind KindFor(Cat c, short moveID) {
    using K = Model::Kind;
    switch (c) {
        case Cat::Neutral: case Cat::WalkFwd: case Cat::WalkBack: case Cat::Crouch:
            return IsActionable(moveID) ? K::Free : K::Busy;
        case Cat::PreJump: case Cat::JumpNeutral: case Cat::JumpFwd: case Cat::JumpBack:
        case Cat::DoubleJumpNeutral: case Cat::DoubleJumpFwd: case Cat::DoubleJumpBack: case Cat::Falling:
            return K::Jump;
        case Cat::Landing: return K::Landing;
        case Cat::AttackStartup: return K::Startup;
        case Cat::AttackActive: return K::Active;
        case Cat::AttackRecovery: return K::Recovery;
        case Cat::Blockstun: case Cat::RG: return K::GuardStun;
        case Cat::Hitstun: case Cat::Launched: case Cat::SpecialStun: case Cat::Thrown: return K::HitStun;
        case Cat::None: return K::Blank;
        default: return K::Busy;
    }
}

bool IsAttackKind(Model::Kind k) {
    return k == Model::Kind::Startup || k == Model::Kind::Active || k == Model::Kind::Recovery;
}

ImU32 KindColor(Model::Kind k, bool frozen) {
    uint32_t rgb = 0;
    switch (k) {
        case Model::Kind::Free:      rgb = 0x545454; break;
        case Model::Kind::Startup:   rgb = 0x40E070; break;
        case Model::Kind::Active:    rgb = 0xFF4040; break;
        case Model::Kind::Recovery:  rgb = 0x3C8CFF; break;
        case Model::Kind::GuardStun: rgb = 0xFFD740; break;
        case Model::Kind::HitStun:   rgb = 0xFF9020; break;
        case Model::Kind::Busy:      rgb = 0xA070E0; break;
        case Model::Kind::Jump:      rgb = 0xF080C0; break;
        case Model::Kind::Landing:   rgb = 0x6F9F8F; break;
        default: return 0;
    }
    if (frozen) rgb = (rgb >> 1) & 0x7F7F7F;
    return IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 255);
}

std::string MoveText(const MoveTiming::Record& r, bool perFrame) {
    if (!r.valid) return {};
    char id[16] = {};
    const char* name = r.label;
    if (!name) {
        _snprintf_s(id, sizeof(id), _TRUNCATE, "#%d", static_cast<int>(r.moveId));
        name = id;
    }
    Model::Parts p{r.startup, r.active, r.recovery};
    if (perFrame) p = Model::ToFrames(r.startup, r.active, r.recovery);
    char line[96] = {};
    if (!r.hasActive)
        _snprintf_s(line, sizeof(line), _TRUNCATE, "%s  %d", name, perFrame ? Model::ToFrames(1, 1, r.recovery).recovery : r.recovery);
    else if (r.interrupted)
        _snprintf_s(line, sizeof(line), _TRUNCATE, "%s  %d / %d / -", name, p.startup, p.active);
    else
        _snprintf_s(line, sizeof(line), _TRUNCATE, "%s  %d / %d / %d", name, p.startup, p.active, p.recovery);
    return line;
}

void OutlinedText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const char* text) {
    const ImU32 shade = IM_COL32(0, 0, 0, 230);
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if (dx || dy) dl->AddText(font, size, ImVec2(pos.x + dx, pos.y + dy), shade, text);
    dl->AddText(font, size, pos, col, text);
}

void ClearNoLock() {
    g_ring.Clear();
    ResetSideTracking(g_p1);
    ResetSideTracking(g_p2);
    g_p1.prevKind = g_p2.prevKind = Model::Kind::Blank;
    g_endSampled = false;
}

}

void Reset() {
    std::lock_guard<std::mutex> lock(g_lock);
    ClearNoLock();
    g_p1.timing.Reset();
    g_p2.timing.Reset();
    g_p1.noteMoveId = -1;
    g_p2.noteMoveId = -1;
    g_contactCursor.store(GetContactEventWatermark(), std::memory_order_release);
}

void ResetTimeline() {
    std::lock_guard<std::mutex> lock(g_lock);
    ClearNoLock();
    g_contactCursor.store(GetContactEventWatermark(), std::memory_order_release);
}

void SampleNow(bool frameEnd) {
    if (!g_enabled.load()) {
        g_contactCursor.store(GetContactEventWatermark(), std::memory_order_relaxed);
        return;
    }

    const uintptr_t b1 = GetPlayerBase(1);
    const uintptr_t b2 = GetPlayerBase(2);
    if (!b1 || !b2) {
        Reset();
        return;
    }

    Sample p1 = ReadSample(b1);
    Sample p2 = ReadSample(b2);
    p1.canBlockOpponent = CanBlockLikeEFZ(p1, p2);
    p2.canBlockOpponent = CanBlockLikeEFZ(p2, p1);
    p1.canRGOpponent = CanRecoilGuardLikeEFZ(p1, p2);
    p2.canRGOpponent = CanRecoilGuardLikeEFZ(p2, p1);

    std::lock_guard<std::mutex> lock(g_lock);
    Mission::Contact::Event events[16];
    const auto read = ReadCommittedContactEvents(
        g_contactCursor.load(std::memory_order_relaxed), GetContactEventEpoch(), 0xFFFFFFFFu,
        events, sizeof(events) / sizeof(events[0]));
    g_contactCursor.store(read.consumedThrough, std::memory_order_relaxed);
    for (size_t i = 0; i < read.count; ++i) {
        Sample* attacker = events[i].attacker == 1 ? &p1 : (events[i].attacker == 2 ? &p2 : nullptr);
        if (!attacker) continue;
        if (events[i].source == Mission::Contact::Source::DirectPlayer) attacker->contact = true;
        else if (events[i].source == Mission::Contact::Source::Entity) {
            attacker->projectileHitbox = true;
            attacker->entityContact = true;
        }
    }

    const bool frozen1 = MoveTiming::SideFrozen(g_p1.prevHitstop, g_p1.prevOppFlash);
    const bool frozen2 = MoveTiming::SideFrozen(g_p2.prevHitstop, g_p2.prevOppFlash);
    const bool screenFlash = (g_p1.prevOppFlash > 0 && !IsRecoilGuard(g_p2.prevMoveID)) ||
                             (g_p2.prevOppFlash > 0 && !IsRecoilGuard(g_p1.prevMoveID));
    g_p1.prevHitstop = p1.stateTimer;
    g_p1.prevOppFlash = p2.superFreeze;
    g_p2.prevHitstop = p2.stateTimer;
    g_p2.prevOppFlash = p1.superFreeze;

    auto classify = [](Side& side, const Sample& s) {
        Sample plain = s;
        plain.superFreeze = 0;
        return ClassifySample(side, plain);
    };
    const Cat raw1 = classify(g_p1, p1);
    const Cat raw2 = classify(g_p2, p2);
    UpdateSideCounters(g_p1, p1, raw1, frozen1);
    UpdateSideCounters(g_p2, p2, raw2, frozen2);
    const Cat cat1 = RefineAttackerCat(g_p1, raw1, p1);
    const Cat cat2 = RefineAttackerCat(g_p2, raw2, p2);

    Model::Tick tick;
    tick.screenFlash = screenFlash;
    g_endSampled = frameEnd;

    const uint32_t serial = g_ring.Count();
    auto fill = [&](int i, Side& side, const Sample& s, Cat cat, bool frozen) {
        Model::TickSide& out = tick.side[i];
        out.kind = KindFor(cat, s.moveID);
        const bool rgWindow = cat == Cat::RG && (s.hitFlags & 0x0008u) != 0;
        if (rgWindow) out.kind = Model::Kind::Free;
        out.moveId = s.moveID;
        uint16_t f = 0;
        if (rgWindow || ((out.kind == Model::Kind::Free || (out.kind == Model::Kind::Jump && s.moveID == FALLING_ID))
                         && IsActionable(s.moveID))) f |= Model::kFree;
        if (frozen) f |= Model::kFrozen;
        if (s.contact || s.entityContact) f |= Model::kContact;
        if (IsAirborneForMovement(s)) f |= Model::kAirborne;
        if (s.projectiles > 0) f |= Model::kProjectile;
        if (s.projectileHitbox) f |= Model::kProjectileHit;
        if (!CollisionBoxPolicy::CharacterHurtBoxesShown(static_cast<uint8_t>(s.hitFlags), s.specialState))
            f |= Model::kStrikeInvuln;
        const bool newMove = s.moveID != side.prevMoveID;
        if (IsAttackKind(side.prevKind) &&
            ((newMove && side.moveIsCommand && IsAttackKind(out.kind)) ||
             (out.kind == Model::Kind::Jump && s.moveID != FALLING_ID && side.prevKind != Model::Kind::Jump)))
            f |= Model::kCancelled;
        out.flags = f;
        side.prevKind = out.kind;

        Cell& c = g_raw[i][serial % Model::kRingTicks];
        c = Cell{};
        c.cat = cat;
        c.moveID = s.moveID;
        c.frameIdx = s.frameIdx;
        c.attackBoxes = static_cast<char>(s.attackBoxes);
        c.projectileBoxes = static_cast<short>(s.projectileBoxes);
        c.projectiles = static_cast<char>(s.projectiles);
        c.activeHitbox = s.activeHitbox;
        c.projectileHitbox = s.projectileHitbox;
        c.blockstun = s.stateTimer;
        c.untech = s.untech;
        c.hitstop = s.superFreeze;
        c.inHitstop = frozen;
        c.canBlockNow = s.canBlockOpponent;
        c.canRGNow = s.canRGOpponent;
        c.guardGauge = s.guardGauge;
    };
    fill(0, g_p1, p1, cat1, frozen1);
    fill(1, g_p2, p2, cat2, frozen2);
    g_ring.Push(tick);

    g_p1.prevMoveID = p1.moveID;
    g_p1.prevAirborne = IsAirborneForMovement(p1);
    g_p2.prevMoveID = p2.moveID;
    g_p2.prevAirborne = IsAirborneForMovement(p2);
}

uint32_t CellColor(Model::Kind kind, bool frozen) {
    return KindColor(kind, frozen);
}

void Draw(ImDrawList* dl, const DrawCtx& ctx, const Model::View& view, bool perFrame,
          const std::string& left, const std::string& right, int detailOverride) {
    const int detail = detailOverride >= 0 ? detailOverride : Config::GetSettings().frameBarDetailMode;
    const bool strips = detail == 0;
    const bool labels = detail != 2;
    const bool moveData = labels && Config::GetSettings().frameBarMoveData;
    auto tx = [&](float x) { return ctx.ox + x * ctx.scale; };
    auto ty = [&](float y) { return ctx.oy + y * ctx.scale; };
    auto rect = [&](float x0, float y0, float x1, float y1, ImU32 col) {
        dl->AddRectFilled(ImVec2(tx(x0), ty(y0)), ImVec2(tx(x1), ty(y1)), col);
    };

    const float top = labels ? Model::kPlateY0 : Model::kBarY - 2.0f;
    rect(Model::kPlateX0, top, Model::kPlateX1, Model::kPlateY1, IM_COL32(0, 0, 0, 170));

    for (int row = 0; row < 2; ++row) {
        const float y = Model::kBarY + row * Model::kRowPitch;
        for (int i = 0; i < view.count; ++i) {
            const Model::ViewCell& cell = view.cells[i];
            const ImU32 col = KindColor(cell.kind[row], cell.frozen[row]);
            if (!col) continue;
            const float x = Model::kBarX + i * Model::kPitch;
            rect(x, y, x + Model::kCellW, y + Model::kCellH, col);
            const uint16_t f = cell.flags[row];
            if (strips && (f & Model::kStrikeInvuln))
                rect(x, y, x + Model::kCellW, y + 1.0f, IM_COL32(255, 255, 255, 255));
            if (strips && (f & (Model::kProjectile | Model::kProjectileHit)))
                rect(x, y + Model::kCellH - 1.0f, x + Model::kCellW, y + Model::kCellH,
                     (f & Model::kProjectileHit) ? IM_COL32(255, 255, 64, 255) : IM_COL32(150, 150, 40, 255));
            if (f & Model::kCancelled)
                rect(x - 1.0f, y, x, y + Model::kCellH, IM_COL32(255, 192, 0, 255));
        }
    }
    for (int i = 0; i < view.count; ++i) {
        const Model::ViewCell& cell = view.cells[i];
        if (!cell.seam && !cell.flashSeam) continue;
        const float x = Model::kBarX + i * Model::kPitch - 1.0f;
        rect(x, Model::kBarY - 1.0f, x + 1.0f, Model::kBarY + Model::kRowPitch + Model::kCellH + 1.0f,
             cell.flashSeam ? IM_COL32(96, 200, 255, 255) : IM_COL32(255, 255, 255, 255));
    }

    ImFont* digitFont = CustomMenu::Fonts::Hint();
    ImFont* text = CustomMenu::Fonts::Body();
    if (!digitFont) digitFont = ImGui::GetFont();
    if (!text) text = ImGui::GetFont();
    if (labels) {
        const float px = 8.0f * ctx.scale;
        for (int row = 0; row < 2; ++row) {
            const float y = Model::kBarY + row * Model::kRowPitch;
            for (int first = 0, end; first < view.count; first = end) {
                end = Model::RunEnd(view, row, first);
                if (!Model::RunLabelled(view, row, first, end)) continue;
                char label[16];
                _snprintf_s(label, sizeof(label), _TRUNCATE, "%d", Model::RunLength(view, row, first, end));
                const ImVec2 size = digitFont->CalcTextSizeA(px, FLT_MAX, 0.0f, label);
                const float width = (end - first) * Model::kPitch * ctx.scale;
                const float x = tx(Model::kBarX + first * Model::kPitch) + (width - size.x) * 0.5f;
                OutlinedText(dl, digitFont, px, ImVec2(std::floor(x), std::floor(ty(y) + (Model::kCellH * ctx.scale - size.y) * 0.5f)),
                             IM_COL32(255, 255, 255, 255), label);
            }
        }

        const float textPx = 11.0f * ctx.scale;
        const float textY = ty(Model::kTextY) + (Model::kTextH * ctx.scale - textPx) * 0.5f;
        const std::string number = Model::FormatNumber(view.number, perFrame);
        if (!number.empty()) {
            std::string shown = view.number.gap ? number : (view.number.attacker ? "P2 " : "P1 ") + number;
            const float w = text->CalcTextSizeA(textPx, FLT_MAX, 0.0f, shown.c_str()).x;
            OutlinedText(dl, text, textPx, ImVec2(std::floor(tx(320.0f) - w * 0.5f), std::floor(textY)),
                         IM_COL32(255, 255, 255, 255), shown.c_str());
        }
        if (moveData) {
            if (!left.empty())
                OutlinedText(dl, text, textPx, ImVec2(std::floor(tx(Model::kBarX)), std::floor(textY)),
                             IM_COL32(200, 200, 200, 255), left.c_str());
            if (!right.empty()) {
                const float w = text->CalcTextSizeA(textPx, FLT_MAX, 0.0f, right.c_str()).x;
                OutlinedText(dl, text, textPx,
                             ImVec2(std::floor(tx(Model::kBarX + Model::kCells * Model::kPitch - 1.0f) - w), std::floor(textY)),
                             IM_COL32(200, 200, 200, 255), right.c_str());
            }
        }
    }

}

void TickSample() {
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (g_endSampled) {
            g_endSampled = false;
            return;
        }
    }
    SampleNow(false);
}

void FrameEnd() {
    SampleNow(true);
}

void Render(const DrawCtx& ctx) {
    if (!g_enabled.load()) return;
    if (!AreCharactersInitialized()) return;
    if (!GetPlayerBase(1) || !GetPlayerBase(2)) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (!dl) return;

    const bool perFrame = Config::GetSettings().frameBarCellStep == 0;

    std::lock_guard<std::mutex> lock(g_lock);
    const Model::View view = Model::BuildView(g_ring, perFrame);
    if (!view.count) return;

    Draw(dl, ctx, view, perFrame, MoveText(g_p1.timing.Latest(), perFrame), MoveText(g_p2.timing.Latest(), perFrame));

    auto tx = [&](float x) { return ctx.ox + x * ctx.scale; };
    auto ty = [&](float y) { return ctx.oy + y * ctx.scale; };
    const ImGuiIO& io = ImGui::GetIO();
    const bool inspect = !ImGuiImpl::IsVisible() && !io.WantCaptureMouse &&
        !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) &&
        !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    if (!inspect || ctx.scale <= 0.0f) return;
    const int hovered = Model::PickCell(view, (io.MousePos.x - ctx.ox) / ctx.scale, (io.MousePos.y - ctx.oy) / ctx.scale);
    if (hovered < 0) return;
    const float hx = Model::kBarX + hovered * Model::kPitch;
    dl->AddRect(ImVec2(tx(hx - 1.0f), ty(Model::kBarY - 1.0f)),
                ImVec2(tx(hx + Model::kCellW + 1.0f), ty(Model::kBarY + Model::kRowPitch + Model::kCellH + 1.0f)),
                IM_COL32(255, 255, 255, 255));
    const uint32_t slot = view.cells[hovered].newest % Model::kRingTicks;
    if (!ImGui::BeginTooltip()) return;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 560.0f);
    auto inspectSide = [&](int player, const Cell& cell) {
        if (player == 2) ImGui::Separator();
        ImGui::Text("P%d %s  ID:%d  F:%d", player, I18n::Tr(CatName(cell.cat)),
                    static_cast<int>(cell.moveID), static_cast<int>(cell.frameIdx));
        ImGui::Text(I18n::Tr("Boxes: %d/%d  Projectile boxes: %d  Projectiles: %d"),
                    cell.activeHitbox ? static_cast<int>(cell.attackBoxes) : 0,
                    static_cast<int>(cell.attackBoxes), static_cast<int>(cell.projectileBoxes),
                    static_cast<int>(cell.projectiles));
        ImGui::Text(I18n::Tr("State timer: %d  Untech: %d  Hitstop: %d  Superflash: %d"),
                    static_cast<int>(cell.blockstun), static_cast<int>(cell.untech),
                    cell.inHitstop ? 1 : 0, static_cast<int>(cell.hitstop));
        ImGui::Text(I18n::Tr("Can block: %d  Can RG: %d  Guard gauge: %.1f"),
                    cell.canBlockNow ? 1 : 0, cell.canRGNow ? 1 : 0, cell.guardGauge);
    };
    inspectSide(1, g_raw[0][slot]);
    inspectSide(2, g_raw[1][slot]);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

}
