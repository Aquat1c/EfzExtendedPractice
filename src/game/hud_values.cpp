#include "../include/game/hud_values.h"
#include "../include/game/per_frame_sample.h"
#include "../include/game/hud_disable.h"
#include "../include/core/constants.h"
#include "../include/core/memory.h"
#include "../include/gui/custom_menu/layout.h"
#include "../include/gui/custom_menu/theme.h"
#include "../include/utils/config.h"
#include "../include/utils/utilities.h"
#include "../3rdparty/imgui/imgui.h"
#include <atomic>
#include <cstdio>

namespace HudValues {
namespace {

std::atomic<bool> g_live{false};
std::atomic<unsigned long> g_tick{0};
std::atomic<int> g_hp[2], g_meter[2], g_rf[2];
// Index into kGauges, -1 = nothing to print.
std::atomic<int> g_gauge[2], g_gaugeValue[2], g_gaugeExtra[2];

// 640x480 anchors, P1 side; P2 mirrors around x = 320. The text ends at x.
struct Spot { std::atomic<int>* value; unsigned element; float x; float y; };
const Spot kSpots[] = {
    { g_hp,    HudDisable::ElemHpBars,  272.0f,  37.0f },
    { g_meter, HudDisable::ElemSpMeter, 276.0f, 433.0f },
    { g_rf,    HudDisable::ElemRfGauge, 152.0f, 460.0f },
};
// Under the inner end of the character gauge frame (320x240 dest 45,27,74,16).
constexpr float kGaugeX = 236.0f;
constexpr float kGaugeY = 88.0f;

// Offsets are ints on the player object.
// First row of a character whose `shown` field is positive wins; shown == 0 always matches.
struct Gauge { int character; int shown; int value; int extra; bool extraOnFoe; const char* format; };
const Gauge kGauges[] = {
    { CHAR_ID_AKIKO,   0x3148, 0x3148, 0x015C, true,  "%d L%d" },  // curse timer, level on the victim
    { CHAR_ID_IKUMI,   0x3150, 0x3150, 0,      false, "%d" },      // genocide timer
    { CHAR_ID_IKUMI,   0,      0x314C, 0x3148, false, "%d+%d" },   // blood level + progress 0..99
    { CHAR_ID_KANO,    0x3150, 0x3150, 0,      false, "%d" },
    { CHAR_ID_MAI,     0x3148, 0x3148, 0,      false, "%d" },
    { CHAR_ID_MISHIO,  0x3168, 0x3168, 0,      false, "%d" },
    { CHAR_ID_MISUZU,  0x3460, 0x345C, 0x3460, false, "%d L%d" },  // poison timer, level
    { CHAR_ID_MIZUKA,  0x3150, 0x3150, 0,      false, "%d" },
    { CHAR_ID_NANASE,  0x3148, 0x3148, 0,      false, "%d" },
    { CHAR_ID_NAYUKIB, 0x314C, 0x3150, 0x314C, false, "%d L%d" },  // snowbunny timer, level
    { CHAR_ID_SHIORI,  0x314C, 0x314C, 0,      false, "%d" },
};

int ReadInt(uintptr_t address) {
    int value = 0;
    SafeReadMemory(address, &value, sizeof(value));
    return value;
}

void ReadGauge(int side, int character, uintptr_t self, uintptr_t foe) {
    int found = -1;
    for (int i = 0; i < static_cast<int>(sizeof(kGauges) / sizeof(kGauges[0])); ++i) {
        const Gauge& gauge = kGauges[i];
        if (gauge.character != character) continue;
        if (gauge.shown && ReadInt(self + gauge.shown) <= 0) continue;
        g_gaugeValue[side].store(ReadInt(self + gauge.value), std::memory_order_relaxed);
        g_gaugeExtra[side].store(gauge.extra ? ReadInt((gauge.extraOnFoe ? foe : self) + gauge.extra) : 0,
                                 std::memory_order_relaxed);
        found = i;
        break;
    }
    g_gauge[side].store(found, std::memory_order_relaxed);
}

void DrawLabel(ImDrawList* dl, ImFont* font, float px, float ox, float oy, float scale,
               int side, float anchorX, float anchorY, const char* text) {
    const float x = side == 0 ? anchorX * scale - CustomMenu::Layout::MeasureTextW(font, px, text)
                              : (640.0f - anchorX) * scale;
    CustomMenu::Layout::DrawOutlinedText(dl, font, px, ox + x, oy + anchorY * scale,
                                         CustomMenu::Theme::kTextActive, text);
}

}

void Tick(const PerFrameSample& sample) {
    bool live = Config::GetSettings().showHudValues && sample.mode == GameMode::Practice &&
                sample.phase == GamePhase::Match && sample.charsInitialized && !sample.online;
    const uintptr_t players[2] = { sample.p1Ptr, sample.p2Ptr };
    const int characters[2] = { displayData.p1CharID, displayData.p2CharID };
    for (int side = 0; live && side < 2; ++side) {
        int hp = 0; unsigned short meter = 0; double rf = 0.0;
        live = players[side] && players[side ^ 1] &&
               SafeReadMemory(players[side] + HP_OFFSET, &hp, sizeof(hp)) &&
               SafeReadMemory(players[side] + METER_OFFSET, &meter, sizeof(meter)) &&
               SafeReadMemory(players[side] + RF_OFFSET, &rf, sizeof(rf));
        if (!live) break;
        g_hp[side].store(hp, std::memory_order_relaxed);
        g_meter[side].store(meter, std::memory_order_relaxed);
        g_rf[side].store(static_cast<int>(rf), std::memory_order_relaxed);
        ReadGauge(side, characters[side], players[side], players[side ^ 1]);
    }
    g_tick.store(GetTickCount(), std::memory_order_relaxed);
    g_live.store(live, std::memory_order_relaxed);
}

bool WantsDraw() {
    return g_live.load(std::memory_order_relaxed) &&
           GetTickCount() - g_tick.load(std::memory_order_relaxed) < 250;
}

void Draw(ImDrawList* dl, float ox, float oy, float scale) {
    if (!dl || !WantsDraw() || HudDisable::IsHidden()) return;
    ImFont* font = CustomMenu::Layout::BodyFont();
    if (!font) return;
    const float px = 11.0f * scale;
    char text[24];
    for (int side = 0; side < 2; ++side) {
        for (const Spot& spot : kSpots) {
            if (HudDisable::IsElementDisabled(spot.element)) continue;
            _snprintf_s(text, sizeof(text), _TRUNCATE, "%d", spot.value[side].load(std::memory_order_relaxed));
            DrawLabel(dl, font, px, ox, oy, scale, side, spot.x, spot.y, text);
        }
        const int gauge = g_gauge[side].load(std::memory_order_relaxed);
        if (gauge < 0) continue;
        _snprintf_s(text, sizeof(text), _TRUNCATE, kGauges[gauge].format,
                    g_gaugeValue[side].load(std::memory_order_relaxed),
                    g_gaugeExtra[side].load(std::memory_order_relaxed));
        DrawLabel(dl, font, px, ox, oy, scale, side, kGaugeX, kGaugeY, text);
    }
}

}
