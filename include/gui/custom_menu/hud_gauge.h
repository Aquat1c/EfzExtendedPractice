#pragma once

#include "../3rdparty/imgui/imgui.h"

struct IDirect3DDevice9;

namespace CustomMenu::HudGauge {

enum class Kind { Hp, Meter, Rf };

void SetDevice(IDirect3DDevice9* device);

double Max(Kind kind);
ImVec2 Size(Kind kind);

// Render thread only. `rfActive` is player +0x120.
void Draw(ImDrawList* dl, Kind kind, float x, float y, double value, bool rfActive, bool focused, bool disabled);

struct CharGauge {
    const char* folder;
    int frame;
    int fill;
    int fullFrame;
    bool pips;
};

constexpr float kCharGaugeW = 148.0f;
constexpr float kCharGaugeH = 32.0f;
// Returns x, y, w, h.
ImVec4 CharFillRect(const CharGauge& gauge, float x, float y);
// Render thread only.
bool DrawChar(ImDrawList* dl, const CharGauge& gauge, float x, float y, int value, int min, int max, int aux,
              bool focused, bool disabled);

}
