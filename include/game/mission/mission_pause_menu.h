#pragma once
#include <string>

struct ImDrawList;

namespace Mission::PauseMenu {

bool IsOpen();

bool Open();
void Close();

void Toggle();

void NotifyRecorderEnteredReview();

void Tick();

bool WantsDraw();
void Draw(ImDrawList* dl);

}
