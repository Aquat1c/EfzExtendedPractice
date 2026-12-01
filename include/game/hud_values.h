#pragma once

struct ImDrawList;
struct PerFrameSample;

namespace HudValues {
    void Tick(const PerFrameSample& sample);
    bool WantsDraw();
    void Draw(ImDrawList* dl, float ox, float oy, float scale);
}
