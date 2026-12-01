#pragma once

#include "auto_action_charge_policy.h"

bool ArmAutoActionChargeFollowup(
    int playerNum, AutoActionChargePolicy::Mode mode,
    int triggerType, int actionType,
    uint64_t* reservationTokenOut = nullptr,
    uint64_t primaryMotionGeneration = 0);

void TickAutoActionChargeFollowups();

bool IsAutoActionChargeFollowupActive(int playerNum);

void CancelAutoActionChargeFollowup(int playerNum, const char* reason);
bool CancelAutoActionChargeFollowupIfReservation(
    int playerNum, uint64_t reservationToken, const char* reason);
void CancelAllAutoActionChargeFollowups(const char* reason);
