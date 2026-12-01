#pragma once

#include <cstdint>

#include "../input/auto_action_motion_transaction.h"

namespace KaoriRecoilDuck {

AutoActionMotionSubmitResult Begin(int playerNum, int characterId,
                                   uint64_t* recipeGenerationOut = nullptr);

AutoActionMotionOutcome GetOutcome(int playerNum, uint64_t recipeGeneration);

void Tick();

bool IsActive(int playerNum);
void Cancel(int playerNum, const char* reason);
void CancelAll(const char* reason);

}
