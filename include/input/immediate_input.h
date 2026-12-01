#pragma once

#include <atomic>
#include <cstdint>
struct EfzTmEntryV1;

namespace ImmediateInput {

void Start();
void Stop();
void RetireWorker();
bool BindPracticeWorld(const EfzTmEntryV1& world);
bool RetireWorker(const EfzTmEntryV1& heldWorld);
void CancelWork();
bool IsRunning();

bool Set(int playerNum, uint8_t mask);

// ticks are visual frames; ticks <= 0 is ignored.
bool PressFor(int playerNum, uint8_t mask, int ticks);

void Clear(int playerNum);

uint8_t GetCurrentDesired(int playerNum);
int GetRemainingTicks(int playerNum);

bool RetireCompletedBookkeeping(int playerNum);

bool AcquireTutorialLease(int playerNum, uint64_t& tokenOut);
bool PressForTutorial(int playerNum, uint64_t token, uint8_t mask, int ticks);
void ReleaseTutorialLease(int playerNum, uint64_t token);
bool TutorialLeaseActive(int playerNum);

}
