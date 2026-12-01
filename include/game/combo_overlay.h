#pragma once

#include "per_frame_sample.h"

struct ImDrawList;

namespace ComboOverlay {
    void Tick(const PerFrameSample& sample);
    bool WantsHistoryDraw();
    // Render thread only.
    void DrawHistory(void* device, ImDrawList* dl, float ox, float oy, float scale);
    void ClearDisplay();
    void ResetState(const char* reason);
    void ResetForStateLoad();
}
