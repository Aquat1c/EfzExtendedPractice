#pragma once
// Coordinates are native 320x240.

#include <cstdint>

namespace PracticeMenu::Render {

// Order must match the label rows baked into assets/title_ob2.dat.
enum Row : int {
    ROW_PRACTICE = 0,
    ROW_MISSION,
    ROW_TUTORIAL,
    ROW_COUNT
};

bool EnsureLoaded(uint32_t screenContext);

void Release(uint32_t screenContext);

bool IsLoaded();

void ApplyPalette(uint32_t screenContext);

void DrawBackground(uint32_t screenContext);

void DrawRows(uint32_t screenContext, int selectedRow, int slideOffsetX);

}
