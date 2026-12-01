#pragma once

#include <cstddef>
#include <cstdint>
#include "input_poll_attack_edge_journal.h"
#include "normal_input_policy.h"

namespace InputHookPolicy {

enum class TailCleanupPhase { Idle, NeutralOnly, NeutralThenCleanup, AwaitingStableHead };
constexpr TailCleanupPhase AfterTokenNeutralize(TailCleanupPhase phase) {
    return phase == TailCleanupPhase::NeutralOnly ? TailCleanupPhase::Idle
        : phase == TailCleanupPhase::NeutralThenCleanup ? TailCleanupPhase::AwaitingStableHead
        : phase;
}

enum class TutorialP2InputSource : uint8_t {
    Neutral,
    MotionQueue,
    ImmediatePress,
    BufferFreeze,
};

enum class ProcessRoute : uint8_t {
    NativePoll,
    BufferedBypass,
};

constexpr ProcessRoute TutorialP2Route(TutorialP2InputSource) {
    return ProcessRoute::NativePoll;
}

constexpr bool TutorialP2AllowsNormalPulse(TutorialP2InputSource source) {
    return source == TutorialP2InputSource::Neutral;
}

constexpr int LogicalPollPlayer(int processPlayer, int polledPlayer) {
    return processPlayer == 1 || processPlayer == 2
        ? processPlayer
        : polledPlayer;
}

constexpr bool P1StartupNeutralApplies(bool gateActive,
                                       int processPlayer,
                                       int) {
    return gateActive && processPlayer == 1;
}

}

void InstallInputHook();

void SetP1StartupNeutralGate(bool active);
bool IsP1StartupNeutralGateActive();

enum class AutoActionNormalPulseOutcome : uint8_t {
    Unknown,
    Pending,
    Accepted,
    Failed,
    Cancelled,
};

NormalInputPolicy::SubmitResult QueueAutoActionNormalPulse(
    int playerNum,
    const NormalInputPolicy::Intent& intent,
    NormalInputPolicy::Timing timing = NormalInputPolicy::Timing::WhenActionable,
    uint64_t* generationOut = nullptr);
NormalInputPolicy::SubmitResult QueueAutoActionNormalPulse(
    int playerNum,
    int motionType,
    NormalInputPolicy::Timing timing = NormalInputPolicy::Timing::WhenActionable,
    uint64_t* generationOut = nullptr);
bool IsAutoActionNormalPulseActive(int playerNum);
AutoActionNormalPulseOutcome GetAutoActionNormalPulseOutcome(
    int playerNum, uint64_t generation);
// True while a normal transport owns player +392..397.
bool IsAutoActionNormalPulseOwningImmediateRegisters(int playerNum);
// Pair a successful acquire with Release; on false the writer must retry without touching memory.
bool TryAcquireImmediateInputWriteLease(int playerNum);
void ReleaseImmediateInputWriteLease(int playerNum);
void CancelAutoActionNormalPulse(int playerNum);
void CancelAllAutoActionNormalPulses();
// The caller holds the offline->netplay barrier.
bool DrainAutoActionNormalPulsesForOwnershipBoundary();
struct EfzTmEntryV1;
uint32_t RetireNativeInputOwners(const EfzTmEntryV1& world);

void SetInputHookActive(bool active);

void RemoveInputHook();

bool SetVanillaSwapInputRouting(bool enable);

void ResetInputPollOverrideHitCount(int playerNum);
uint32_t GetInputPollOverrideHitCount(int playerNum);

using InputPollAttackEdgeEvent = InputPollAttackEdgeJournalPolicy::Event;
using InputPollAttackEdgeDrainResult =
    InputPollAttackEdgeJournalPolicy::DrainResult;
constexpr std::size_t kInputPollAttackEdgeJournalCapacity = 128;

InputPollAttackEdgeDrainResult DrainInputPollAttackEdgeJournal(
    int playerNum,
    InputPollAttackEdgeEvent* eventsOut,
    std::size_t eventCapacity);
void ResetInputPollAttackEdgeJournal(int playerNum);

uint8_t ConsumeInputPollAttackEdges(int playerNum);
uint8_t ConsumeInputPollAttackEdgeBatch(int playerNum, uint32_t& serialOut);
uint32_t GetInputPollSerial(int playerNum);

void SetPollOverridePhysicalObservation(int playerNum, bool enabled);
bool IsPollOverridePhysicalObservationEnabled(int playerNum);
uint8_t GetLastObservedPhysicalPollMask(int playerNum);
bool TryGetLastObservedPhysicalPoll(int playerNum, uint8_t& maskOut,
                                    uint32_t* serialOut = nullptr);

void InputHook_ArmTokenNeutralize(int playerNum, bool alsoDoFullCleanup);
