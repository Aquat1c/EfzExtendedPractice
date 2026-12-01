#pragma once

#include "framebar_model.h"

#include <atomic>
#include <string>

struct ImDrawList;

namespace FrameBar {

extern std::atomic<bool> g_enabled;

void TickSample();
void FrameEnd();

struct DrawCtx {
    float ox;
    float oy;
    float scale;
};
void Render(const DrawCtx& ctx);
void Draw(ImDrawList* dl, const DrawCtx& ctx, const Model::View& view, bool perFrame,
          const std::string& left, const std::string& right, int detailOverride = -1);
uint32_t CellColor(Model::Kind kind, bool frozen);

void Reset();

void ResetTimeline();

}
