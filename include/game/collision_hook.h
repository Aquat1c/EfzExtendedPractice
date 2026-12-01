#pragma once
#include <cstdint>
#include <cstddef>

#include "mission/contact_event.h"

void InstallCollisionHook();
void SetCollisionHookActive(bool active);
void RemoveCollisionHook();

uintptr_t GetCachedAttackDataForPlayer(int playerNum);

int GetAttackDataOffsetForPlayer(int playerNum);
enum class CollisionLayoutStatus : uint8_t {NotAvailableYet,UnsupportedLayout,Ready};
CollisionLayoutStatus GetCollisionLayoutStatusForPlayer(int playerNum);

void ResetCollisionHookSessionCaches(const char* reason);

// Resolver hooks: direct 0x767F60, entity 0x7697D0.
bool IsDirectContactHookReady();
bool IsEntityContactHookReady();
uint32_t GetContactEventEpoch();
uint32_t GetContactEventWatermark();
void ResetContactEventJournal(const char* reason);
Mission::Contact::ReadResult ReadCommittedContactEvents(
    uint32_t afterSequence, uint32_t expectedEpoch, uint32_t closedBatch,
    Mission::Contact::Event* out, size_t outCapacity);
