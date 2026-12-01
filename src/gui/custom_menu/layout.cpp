#include "../include/gui/custom_menu/layout.h"
#include "../include/gui/custom_menu/fonts.h"
#include "../include/gui/custom_menu/scale.h"
#include "../include/utils/i18n.h"
#include "../3rdparty/imgui/imgui.h"

#include <algorithm>
#include <cstring>

namespace CustomMenu::Layout {

namespace {

constexpr ImU32 kSessionRowRule    = IM_COL32(255, 255, 255, 78);
constexpr ImU32 kSessionRowRuleHot = IM_COL32(255, 255, 255, 210);

float PxFromFont(ImFont* font) {
    return (font && font->FontSize > 0.0f) ? font->FontSize : Scale::Get().bodyPx;
}

float CenterTextY(float y, float h, float textPx) {
    return Scale::Snap(y + (h - textPx) * 0.5f);
}

void DrawRowDisabledOverlay(ImDrawList* dl, float x, float y, float w, float h = 0.0f) {
    using namespace Theme;
    const Scale::Metrics& metrics = Scale::Get();
    if (h <= 0.0f) h = metrics.rowHeight;
    dl->AddRectFilled(ImVec2(Scale::Snap(x - metrics.panelPadX), Scale::Snap(y)),
                      ImVec2(Scale::Snap(x + w + metrics.panelPadX), Scale::Snap(y + h)),
                      kDisabledFill);
}

void DrawMenuStrip(ImDrawList* dl, float x, float y, float w, float h, bool strong = false) {
    using namespace Theme;
    const Scale::Metrics& metrics = Scale::Get();
    const float sx = Scale::Snap(x - metrics.panelPadX);
    const float sy = Scale::Snap(y);
    const float sw = Scale::Snap(w + metrics.panelPadX * 2.0f);
    const float sh = Scale::Snap(h);
    dl->AddRectFilled(ImVec2(sx, sy), ImVec2(sx + sw, sy + sh), strong ? kStripStrong : kStrip);
    dl->AddLine(ImVec2(sx, sy), ImVec2(sx + sw, sy), kRule, 1.0f);
    dl->AddLine(ImVec2(sx, sy + sh - 1.0f), ImVec2(sx + sw, sy + sh - 1.0f), kRule, 1.0f);
}

void DrawOutlinedString(ImDrawList* dl, ImFont* font, float px, float x, float y,
                        ImU32 textCol, ImU32 outlineCol, const char* text) {
    if (!dl || !text || !*text) return;
    DrawString(dl, font, px, x - 1.0f, y,        outlineCol, text);
    DrawString(dl, font, px, x + 1.0f, y,        outlineCol, text);
    DrawString(dl, font, px, x,        y - 1.0f, outlineCol, text);
    DrawString(dl, font, px, x,        y + 1.0f, outlineCol, text);
    DrawString(dl, font, px, x + 1.0f, y + 1.0f, IM_COL32(0, 0, 0, 150), text);
    DrawString(dl, font, px, x,        y,        textCol, text);
}

void DrawRowChromeFocused(ImDrawList* dl, float x, float y, float w, bool disabled, float h = 0.0f) {
    using namespace Theme;
    const Scale::Metrics& metrics = Scale::Get();
    const float sx = Scale::Snap(x - metrics.panelPadX);
    const float sy = Scale::Snap(y);
    const float sw = Scale::Snap(w + metrics.panelPadX * 2.0f);
    if (h <= 0.0f) h = metrics.rowHeight;
    const ImU32 fill = disabled ? kDisabledFocus : kRowFocusFill;
    const ImU32 cursorCol = disabled ? kCursorDisabled : kTextActive;
    dl->AddRectFilled(ImVec2(sx, sy + 2.0f), ImVec2(sx + sw, sy + h - 2.0f), fill);
    if (!disabled) {
        dl->AddLine(ImVec2(sx, sy + h - 3.0f),
                    ImVec2(sx + sw, sy + h - 3.0f),
                    kRowFocusLine, 1.0f);
    }
    ImFont* f  = Fonts::Body();
    const float px = PxFromFont(f);
    const float textY = CenterTextY(sy, h, px);
    if (dl && f) {
        dl->AddText(f, px, ImVec2(Scale::Snap(x + 5.0f), textY), cursorCol, ">");
    } else if (dl) {
        dl->AddText(ImVec2(Scale::Snap(x + 5.0f), textY), cursorCol, ">");
    }
    if (disabled) {
        dl->AddRect(
            ImVec2(sx + 0.5f, sy + 0.5f),
            ImVec2(sx + sw - 0.5f, sy + h - 0.5f),
            kRuleDim, 0.0f, 0, 1.0f);
    }
}

}

ImFont* BodyFont()   { return Fonts::Body(); }
ImFont* HeaderFont() { return Fonts::Header(); }

void DrawString(ImDrawList* dl, ImFont* font, float px, float x, float y, ImU32 col, const char* text,
                const ImVec4* clip) {
    if (!dl || !text || !*text) return;
    text = I18n::Tr(text);
    const float sx = Scale::Snap(x);
    const float sy = Scale::Snap(y);
    if (font) {
        const float sizePx = Scale::Snap((px > 0.0f) ? px : font->FontSize);
        dl->AddText(font, sizePx, ImVec2(sx, sy), col, text, nullptr, 0.0f, clip);
    } else {
        dl->AddText(ImVec2(sx, sy), col, text);
    }
}

float MeasureTextW(ImFont* font, float px, const char* text) {
    if (!text || !*text) return 0.0f;
    text = I18n::Tr(text);
    if (font) {
        const float sizePx = Scale::Snap((px > 0.0f) ? px : font->FontSize);
        ImVec2 sz = font->CalcTextSizeA(sizePx, FLT_MAX, 0.0f, text);
        return sz.x;
    }
    return ImGui::CalcTextSize(text).x;
}

ImVec2 DrawPanel(ImDrawList* dl, const char* title) {
    using namespace Theme;
    const Scale::Metrics& metrics = Scale::Get();

    dl->AddRectFilled(ImVec2(0, 0), ImVec2(kCanvasW, kCanvasH), kBackdrop);

    const ImVec2 tl = PanelTopLeft();
    const ImVec2 br = PanelBottomRight();
    dl->AddRectFilled(tl, br, kPanel);

    ImFont* hFont = HeaderFont();
    const float hPx = PxFromFont(hFont);

    DrawMenuStrip(dl, tl.x + metrics.panelPadX, tl.y, kPanelW - metrics.panelPadX * 2.0f, metrics.titleRowHeight, true);

    if (title && *title) {
        const float tw = MeasureTextW(hFont, hPx, title);
        const float tx = Scale::Snap(tl.x + (kPanelW - tw) * 0.5f);
        const float titleY = CenterTextY(tl.y, metrics.titleRowHeight, hPx);
        DrawString(dl, hFont, hPx, tx, titleY, kTextActive, title);
    }

    (void)br;
    return ImVec2(Scale::Snap(tl.x + metrics.panelPadX),
                  Scale::Snap(tl.y + metrics.titleRowHeight + metrics.panelPadY));
}

void DrawSectionRule(ImDrawList* dl, float panelX, float y, float panelW, ImU32 col) {
    using namespace Theme;
    const Scale::Metrics& metrics = Scale::Get();
    dl->AddLine(
        ImVec2(Scale::Snap(panelX + kRuleInsetX - metrics.panelPadX), Scale::Snap(y)),
        ImVec2(Scale::Snap(panelX + panelW - kRuleInsetX - metrics.panelPadX), Scale::Snap(y)),
        col, 1.0f);
}

float TabBarWidth(const char* const* labels, int count) {
    ImFont* bFont = BodyFont();
    const float bPx = PxFromFont(bFont);
    float totalW = 0.0f;
    for (int i = 0; i < count; ++i) {
        totalW += MeasureTextW(bFont, bPx, labels[i]);
        if (i + 1 < count) totalW += Scale::Get().tabGapX;
    }
    return totalW;
}

static float TabBarStartX(float x, float w, const char* const* labels, int count) {
    const float startX = Scale::Snap(x + (w - TabBarWidth(labels, count)) * 0.5f);
    return startX < x ? x : startX;
}

static ImVec4 TabBarItemBounds(float x, float textY, float textW, float textPx) {
    const float pad = Scale::Snap(7.0f * Scale::Get().layoutScale);
    return ImVec4(x - pad, Scale::Snap(textY - 4.0f),
                  x + textW + pad, Scale::Snap(textY + textPx + 4.0f));
}

int TabBarIndexAt(float x, float y, float w, const char* const* labels, int count, const ImVec2& point) {
    if (!labels || count <= 0) return -1;
    ImFont* bFont = BodyFont();
    const float bPx = PxFromFont(bFont);
    const float textY = CenterTextY(y, Scale::Get().tabBarHeight, bPx);
    float cursorX = TabBarStartX(x, w, labels, count);
    for (int i = 0; i < count; ++i) {
        const float tw = MeasureTextW(bFont, bPx, labels[i]);
        const ImVec4 bounds = TabBarItemBounds(cursorX, textY, tw, bPx);
        if (point.x >= bounds.x && point.x < bounds.z &&
            point.y >= bounds.y && point.y < bounds.w) return i;
        cursorX = Scale::Snap(cursorX + tw + Scale::Get().tabGapX);
    }
    return -1;
}

void DrawTabBar(ImDrawList* dl, float x, float y, float w,
                const char* const* labels, int count, int activeIdx,
                int focusedIdx)
{
    using namespace Theme;
    if (!labels || count <= 0) return;
    const Scale::Metrics& metrics = Scale::Get();

    ImFont* bFont = BodyFont();
    const float bPx = PxFromFont(bFont);

    float cursorX = TabBarStartX(x, w, labels, count);

    const float textY = CenterTextY(y, metrics.tabBarHeight, bPx);

    for (int i = 0; i < count; ++i) {
        const float tw = MeasureTextW(bFont, bPx, labels[i]);
        const bool isActive  = (i == activeIdx);
        const bool isFocused = (i == focusedIdx);
        const ImU32 col = isActive ? kTextActive : kTextInactive;
        const ImVec4 bounds = TabBarItemBounds(cursorX, textY, tw, bPx);
        const float boxTop = bounds.y;
        const float boxBottom = bounds.w;

        if (isActive) {
            dl->AddRectFilled(ImVec2(bounds.x, boxTop),
                              ImVec2(bounds.z, boxBottom),
                              IM_COL32(0, 0, 0, 118));
            dl->AddRect(ImVec2(bounds.x + 0.5f, boxTop + 0.5f),
                        ImVec2(bounds.z - 0.5f, boxBottom - 0.5f),
                        isFocused ? kTextActive : kRuleDim, 0.0f, 0, 1.0f);
            const float underlineY = Scale::Snap(y + metrics.tabBarHeight - 5.0f);
            dl->AddLine(ImVec2(cursorX - 3.0f, underlineY),
                        ImVec2(cursorX + tw + 3.0f, underlineY),
                        kTextActive, 1.0f);
            dl->AddLine(ImVec2(cursorX - 3.0f, underlineY + 2.0f),
                        ImVec2(cursorX + tw + 3.0f, underlineY + 2.0f),
                        kSelectedLine, 1.0f);
        } else if (isFocused) {
            dl->AddRectFilled(ImVec2(bounds.x, boxTop),
                              ImVec2(bounds.z, boxBottom),
                              IM_COL32(0, 0, 0, 96));
            dl->AddRect(ImVec2(bounds.x + 0.5f, boxTop + 0.5f),
                        ImVec2(bounds.z - 0.5f, boxBottom - 0.5f),
                        kRuleDim, 0.0f, 0, 1.0f);
            const float underlineY = Scale::Snap(y + metrics.tabBarHeight - 6.0f);
            dl->AddLine(ImVec2(cursorX - 2.0f, underlineY),
                        ImVec2(cursorX + tw + 2.0f, underlineY),
                        kRuleDim, 1.0f);
        }

        DrawOutlinedString(dl, bFont, bPx, cursorX, textY, col, IM_COL32(0, 0, 0, 230), labels[i]);

        cursorX = Scale::Snap(cursorX + tw + metrics.tabGapX);
    }
}

void TabBarHints(ImDrawList* dl, float x, float y, float w, const char* const* labels, int count,
                 const char* prev, const char* next, int hovered, ImVec4 bounds[2]) {
    using namespace Theme;
    bounds[0] = bounds[1] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    if (!labels || count <= 0) return;
    const Scale::Metrics& metrics = Scale::Get();
    ImFont* font = Fonts::Hint();
    const float px = PxFromFont(font);
    const float textY = CenterTextY(y, metrics.tabBarHeight, px);
    const float startX = TabBarStartX(x, w, labels, count);
    const float endX = startX + TabBarWidth(labels, count);
    const float gap = Scale::Snap(12.0f * metrics.layoutScale);
    const float pad = Scale::Snap(3.0f * metrics.layoutScale);
    const float unit = metrics.layoutScale < 1.5f ? 1.0f : Scale::Snap(metrics.layoutScale);
    const float arrowW = 5.0f * unit;
    const float arrowGap = 3.0f * unit;
    const float midY = Scale::Snap(textY + px * 0.5f);
    const char* const caps[2] = { prev, next };
    for (int i = 0; i < 2; ++i) {
        if (!caps[i] || !*caps[i]) continue;
        const float room = (i == 0 ? startX - gap - x : (x + w) - (endX + gap)) - pad * 2.0f;
        const float tw = MeasureTextW(font, px, caps[i]);
        const bool named = arrowW + arrowGap + tw <= room;
        if (!named && arrowW > room) continue;
        const float content = named ? arrowW + arrowGap + tw : arrowW;
        const float stripW = Scale::Snap(content + pad * 2.0f);
        const float x0 = i == 0 ? startX - gap - stripW : endX + gap;
        const float x1 = x0 + stripW;
        const float y0 = textY;
        const float y1 = Scale::Snap(textY + px);
        bounds[i] = ImVec4(x0, y0, x1, y1);
        if (!dl) continue;
        const bool hot = hovered == i;
        const ImU32 col = hot ? kTextActive : kTextHeader;
        dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), hot ? kHintStripHot : kHintStrip);
        const float cx0 = x0 + pad;
        const float ax = i == 0 ? cx0 : cx0 + content - arrowW;
        for (int k = 0; k < 2; ++k) {
            const float cx = i == 0 ? ax + k * unit : ax + arrowW - (k + 1) * unit;
            dl->AddRectFilled(ImVec2(cx, midY - (k + 1) * unit), ImVec2(cx + unit, midY + (k + 1) * unit), col);
        }
        const float shaftX = i == 0 ? ax + 2.0f * unit : ax;
        dl->AddRectFilled(ImVec2(shaftX, midY - unit), ImVec2(shaftX + 3.0f * unit, midY + unit), col);
        if (named) DrawString(dl, font, px, i == 0 ? ax + arrowW + arrowGap : cx0, textY, col, caps[i]);
    }
}

void DrawHeader(ImDrawList* dl, float x, float y, float w, const char* text) {
    using namespace Theme;
    if (!text || !*text) return;
    const Scale::Metrics& metrics = Scale::Get();

    ImFont* bFont = BodyFont();
    const float bPx = PxFromFont(bFont);

    DrawMenuStrip(dl, x, y, w, metrics.rowHeight, true);

    const float stripLeft = Scale::Snap(x - metrics.panelPadX);
    dl->AddRectFilled(
        ImVec2(stripLeft,        Scale::Snap(y + 1.0f)),
        ImVec2(stripLeft + 3.0f, Scale::Snap(y + metrics.rowHeight - 1.0f)),
        kTextActive);

    const float headerTextX = Scale::Snap(stripLeft + 8.0f);
    const float textY = CenterTextY(y, metrics.rowHeight, bPx);
    DrawString(dl, bFont, bPx, headerTextX, textY, kTextHeader, text);
}

void DrawRowSelectedBg(ImDrawList* dl, float x, float y, float w, float h) {
    dl->AddRectFilled(ImVec2(Scale::Snap(x), Scale::Snap(y)),
                      ImVec2(Scale::Snap(x + w), Scale::Snap(y + h)),
                      Theme::kSelectedFill);
}

void DrawRowLabelValue(
    ImDrawList* dl, float x, float y, float w,
    const char* label, const char* value,
    bool focused, bool disabled)
{
    using namespace Theme;
    const Scale::Metrics& metrics = Scale::Get();

    DrawMenuStrip(dl, x, y, w, metrics.rowHeight);
    if (disabled) DrawRowDisabledOverlay(dl, x, y, w);
    if (focused) DrawRowChromeFocused(dl, x, y, w, disabled);

    ImFont* bFont = BodyFont();
    const float bPx = PxFromFont(bFont);
    const float textY = CenterTextY(y, metrics.rowHeight, bPx);

    const ImU32 labelCol = disabled ? kTextDisabled : (focused ? kTextActive : kTextInactive);
    const ImU32 valueCol = disabled ? kTextDisabled : kTextActive;

    DrawString(dl, bFont, bPx, x + metrics.rowPadX, textY, labelCol, label);

    if (value && *value) {
        const float vw = MeasureTextW(bFont, bPx, value);
        DrawString(dl, bFont, bPx, x + w - metrics.rowPadX - vw, textY, valueCol, value);
    }
}

void DrawRowInlineChoices(
    ImDrawList* dl, float x, float y, float w,
    const char* label,
    const char* const* choices, int choiceCount, int currentIdx,
    bool focused, bool disabled)
{
    using namespace Theme;
    const Scale::Metrics& metrics = Scale::Get();

    DrawMenuStrip(dl, x, y, w, metrics.rowHeight);
    if (disabled) DrawRowDisabledOverlay(dl, x, y, w);
    if (focused) DrawRowChromeFocused(dl, x, y, w, disabled);

    ImFont* bFont = BodyFont();
    const float bPx = PxFromFont(bFont);
    const float textY = CenterTextY(y, metrics.rowHeight, bPx);

    const ImU32 labelCol = disabled ? kTextDisabled : (focused ? kTextActive : kTextInactive);
    DrawString(dl, bFont, bPx, x + metrics.rowPadX, textY, labelCol, label);

    if (!choices || choiceCount <= 0) return;

    const float kChoiceGapX = Scale::Snap(14.0f * metrics.layoutScale);
    float totalW = 0.0f;
    for (int i = 0; i < choiceCount; ++i) {
        totalW += MeasureTextW(bFont, bPx, choices[i]);
        if (i + 1 < choiceCount) totalW += kChoiceGapX;
    }

    float cursorX = Scale::Snap(x + w - metrics.rowPadX - totalW);
    for (int i = 0; i < choiceCount; ++i) {
        const float cw = MeasureTextW(bFont, bPx, choices[i]);
        const bool selected = (i == currentIdx);
        const ImU32 col = disabled ? (selected ? kTextLockedValue : kTextDisabled)
                         : (selected ? kTextActive : kTextInactive);
        DrawString(dl, bFont, bPx, cursorX, textY, col, choices[i]);
        cursorX = Scale::Snap(cursorX + cw + kChoiceGapX);
    }
}

void DrawRowToggle(
    ImDrawList* dl, float x, float y, float w,
    const char* label, bool value,
    bool focused, bool disabled)
{
    const char* v = value ? "[ON]" : "[OFF]";
    DrawRowLabelValue(dl, x, y, w, label, v, focused, disabled);
}

void DrawRowNumber(
    ImDrawList* dl, float x, float y, float w,
    const char* label, const char* valueText,
    bool focused, bool disabled)
{
    using namespace Theme;
    const Scale::Metrics& metrics = Scale::Get();

    DrawMenuStrip(dl, x, y, w, metrics.rowHeight);
    if (disabled) DrawRowDisabledOverlay(dl, x, y, w);
    if (focused) DrawRowChromeFocused(dl, x, y, w, disabled);

    ImFont* bFont = BodyFont();
    const float bPx = PxFromFont(bFont);
    const float textY = CenterTextY(y, metrics.rowHeight, bPx);

    const ImU32 labelCol = disabled ? kTextDisabled : (focused ? kTextActive : kTextInactive);
    DrawString(dl, bFont, bPx, x + metrics.rowPadX, textY, labelCol, label);

    if (!valueText) valueText = "";
    const char* left  = focused ? "<" : " ";
    const char* right = focused ? ">" : " ";
    const ImU32 bracketCol = disabled ? kTextDisabled : kTextActive;
    const ImU32 valueCol   = disabled ? kTextDisabled : kTextActive;

    const float vw   = MeasureTextW(bFont, bPx, valueText);
    const float bw   = MeasureTextW(bFont, bPx, "<");
    constexpr float gap = 8.0f;
    const float totalW = bw + gap + vw + gap + bw;

    float cursorX = Scale::Snap(x + w - metrics.rowPadX - totalW);
    DrawString(dl, bFont, bPx, cursorX, textY, bracketCol, left);
    cursorX += bw + gap;
    DrawString(dl, bFont, bPx, cursorX, textY, valueCol, valueText);
    cursorX += vw + gap;
    DrawString(dl, bFont, bPx, cursorX, textY, bracketCol, right);
}

void DrawRowDrill(
    ImDrawList* dl, float x, float y, float w,
    const char* label, const char* valueText,
    bool focused, bool disabled, bool labelFirst)
{
    using namespace Theme;
    const Scale::Metrics& metrics = Scale::Get();

    DrawMenuStrip(dl, x, y, w, metrics.rowHeight);
    if (disabled) DrawRowDisabledOverlay(dl, x, y, w);
    if (focused) DrawRowChromeFocused(dl, x, y, w, disabled);

    ImFont* bFont = BodyFont();
    const float bPx = PxFromFont(bFont);
    const float textY = CenterTextY(y, metrics.rowHeight, bPx);

    const ImU32 labelCol = disabled ? kTextDisabled : (focused ? kTextActive : kTextInactive);
    const ImU32 valueCol = disabled ? kTextDisabled : kTextActive;
    const ImU32 arrowCol = disabled ? kTextDisabled : kTextActive;

    const char* arrow = ">";
    const float aw = MeasureTextW(bFont, bPx, arrow);

    float cursorX = Scale::Snap(x + w - metrics.rowPadX - aw);
    constexpr float gap = 10.0f;
    const float labelEnd = x + metrics.rowPadX + MeasureTextW(bFont, bPx, label);
    if (labelFirst && labelEnd + gap > cursorX) {
        cursorX = x + w;
    } else {
        DrawString(dl, bFont, bPx, cursorX, textY, arrowCol, arrow);
        if (valueText && *valueText) {
            const float valueX = cursorX - gap - MeasureTextW(bFont, bPx, valueText);
            if (!labelFirst || labelEnd + gap <= valueX) {
                cursorX = valueX;
                DrawString(dl, bFont, bPx, cursorX, textY, valueCol, valueText);
            }
        }
    }
    const ImVec4 clip(x, y, cursorX - gap, y + metrics.rowHeight);
    DrawString(dl, bFont, bPx, x + metrics.rowPadX, textY, labelCol, label, &clip);
}

void DrawRowDrillSegments(
    ImDrawList* dl, float x, float y, float w,
    const char* label,
    const TextSegment* valueSegments, int valueSegmentCount,
    bool focused, bool disabled)
{
    using namespace Theme;
    const Scale::Metrics& metrics = Scale::Get();

    DrawMenuStrip(dl, x, y, w, metrics.rowHeight);
    if (disabled) DrawRowDisabledOverlay(dl, x, y, w);
    if (focused) DrawRowChromeFocused(dl, x, y, w, disabled);

    ImFont* bFont = BodyFont();
    const float bPx = PxFromFont(bFont);
    const float textY = CenterTextY(y, metrics.rowHeight, bPx);

    const ImU32 labelCol = disabled ? kTextDisabled : (focused ? kTextActive : kTextInactive);
    const ImU32 arrowCol = disabled ? kTextDisabled : kTextActive;

    DrawString(dl, bFont, bPx, x + metrics.rowPadX, textY, labelCol, label);

    const char* arrow = ">";
    const float aw = MeasureTextW(bFont, bPx, arrow);

    float cursorX = Scale::Snap(x + w - metrics.rowPadX - aw);
    DrawString(dl, bFont, bPx, cursorX, textY, arrowCol, arrow);

    if (!valueSegments || valueSegmentCount <= 0) {
        return;
    }

    float valueW = 0.0f;
    for (int i = 0; i < valueSegmentCount; ++i) {
        if (!valueSegments[i].text || !*valueSegments[i].text) continue;
        valueW += MeasureTextW(bFont, bPx, valueSegments[i].text);
    }
    if (valueW <= 0.0f) {
        return;
    }

    constexpr float gap = 10.0f;
    cursorX = Scale::Snap(cursorX - (gap + valueW));
    for (int i = 0; i < valueSegmentCount; ++i) {
        const char* text = valueSegments[i].text;
        if (!text || !*text) continue;
        const ImU32 col = disabled ? kTextDisabled : valueSegments[i].color;
        DrawString(dl, bFont, bPx, cursorX, textY, col, text);
        cursorX += MeasureTextW(bFont, bPx, text);
    }
}

ImVec4 SliderTrackRect(float x, float y, float w, const char* widestValue) {
    const Scale::Metrics& metrics = Scale::Get();
    ImFont* bFont = BodyFont();
    const float valueW = (widestValue && *widestValue) ? MeasureTextW(bFont, PxFromFont(bFont), widestValue) : 0.0f;
    const float right = Scale::Snap(x + w - metrics.rowPadX - valueW - (valueW > 0.0f ? 12.0f : 0.0f));
    return ImVec4(Scale::Snap(right - metrics.sliderTrackW),
                  Scale::Snap(y + (metrics.rowHeight - metrics.sliderTrackH) * 0.5f),
                  metrics.sliderTrackW, metrics.sliderTrackH);
}

void DrawRowTall(ImDrawList* dl, float x, float y, float w, float h,
                 const char* label, const char* valueText, bool focused, bool disabled) {
    using namespace Theme;
    const Scale::Metrics& metrics = Scale::Get();
    DrawMenuStrip(dl, x, y, w, h);
    if (disabled) DrawRowDisabledOverlay(dl, x, y, w, h);
    if (focused) DrawRowChromeFocused(dl, x, y, w, disabled, h);

    ImFont* bFont = BodyFont();
    const float bPx = PxFromFont(bFont);
    const float textY = CenterTextY(y, h, bPx);
    DrawString(dl, bFont, bPx, x + metrics.rowPadX, textY,
               disabled ? kTextDisabled : (focused ? kTextActive : kTextInactive), label);
    if (valueText && *valueText) {
        const float valueW = MeasureTextW(bFont, bPx, valueText);
        DrawString(dl, bFont, bPx, Scale::Snap(x + w - metrics.rowPadX - valueW), textY,
                   disabled ? kTextDisabled : kTextActive, valueText);
    }
}

void DrawGaugeFrame(ImDrawList* dl, float x, float y, float w, float h, bool focused, bool disabled) {
    using namespace Theme;
    const ImU32 edge = disabled ? kTextDisabled : (focused ? kTextActive : kTextInactive);
    dl->AddRectFilled(ImVec2(x - 2.0f, y - 2.0f), ImVec2(x + w + 2.0f, y + h + 2.0f), edge);
    dl->AddRectFilled(ImVec2(x - 1.0f, y - 1.0f), ImVec2(x + w + 1.0f, y + h + 1.0f), IM_COL32(0, 0, 0, 255));
}

void DrawGaugeKnob(ImDrawList* dl, float x, float y, float h, bool focused) {
    using namespace Theme;
    dl->AddRectFilled(ImVec2(x - 2.0f, y - 4.0f), ImVec2(x + 2.0f, y + h + 4.0f), IM_COL32(0, 0, 0, 255));
    dl->AddRectFilled(ImVec2(x - 1.0f, y - 3.0f), ImVec2(x + 1.0f, y + h + 3.0f), focused ? kTextActive : kTextInactive);
}

void DrawRowSlider(
    ImDrawList* dl, float x, float y, float w,
    const char* label, const char* valueText, const char* widestValue, float progress01,
    bool focused, bool disabled)
{
    using namespace Theme;
    const Scale::Metrics& metrics = Scale::Get();

    DrawMenuStrip(dl, x, y, w, metrics.rowHeight);
    if (disabled) DrawRowDisabledOverlay(dl, x, y, w);
    if (focused) DrawRowChromeFocused(dl, x, y, w, disabled);

    ImFont* bFont = BodyFont();
    const float bPx = PxFromFont(bFont);
    const float textY = CenterTextY(y, metrics.rowHeight, bPx);

    const ImU32 labelCol = disabled ? kTextDisabled : (focused ? kTextActive : kTextInactive);
    DrawString(dl, bFont, bPx, x + metrics.rowPadX, textY, labelCol, label);

    if (progress01 < 0.0f) progress01 = 0.0f;
    if (progress01 > 1.0f) progress01 = 1.0f;

    const ImVec4 track = SliderTrackRect(x, y, w, (widestValue && *widestValue) ? widestValue : valueText);
    DrawGaugeFrame(dl, track.x, track.y, track.z, track.w, focused, disabled);
    const float onRight = Scale::Snap(track.x + track.z * progress01);
    if (onRight > track.x) {
        dl->AddRectFilled(ImVec2(track.x, track.y), ImVec2(onRight, track.y + track.w),
                          disabled ? kTextDisabled : kSliderTrackOn);
    }
    if (!disabled) DrawGaugeKnob(dl, onRight, track.y, track.w, focused);

    if (valueText && *valueText) {
        const float valueW = MeasureTextW(bFont, bPx, valueText);
        DrawString(dl, bFont, bPx, Scale::Snap(x + w - metrics.rowPadX - valueW), textY,
                   disabled ? kTextDisabled : kTextActive, valueText);
    }
}

void DrawButton(
    ImDrawList* dl, float x, float y, float w, float h,
    const char* label, bool focused, bool disabled)
{
    using namespace Theme;
    x = Scale::Snap(x);
    y = Scale::Snap(y);
    w = Scale::Snap(w);
    h = Scale::Snap(h);

    ImU32 bg = focused ? (disabled ? kDisabledFocus : kButtonActiveBg) : IM_COL32(0,0,0,0);
    if (bg & 0xFF000000) {
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), bg);
    }
    if (disabled) {
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), kDisabledFill);
    }

    const ImU32 frame = disabled ? kTextDisabled : (focused ? kTextActive : kRule);
    dl->AddRect(ImVec2(x + 0.5f, y + 0.5f), ImVec2(x + w - 0.5f, y + h - 0.5f), frame, 0.0f, 0, 1.0f);

    ImFont* bFont = BodyFont();
    const float bPx = PxFromFont(bFont);
    const float tw = MeasureTextW(bFont, bPx, label);
    const float tx = Scale::Snap(x + (w - tw) * 0.5f);
    const float ty = CenterTextY(y, h, bPx);
    const ImU32 textCol = disabled ? kTextDisabled : (focused ? kTextActive : kTextInactive);
    DrawString(dl, bFont, bPx, tx, ty, textCol, label);
}

void DrawOutlinedText(ImDrawList* dl, ImFont* font, float px, float x, float y,
                      ImU32 col, const char* text) {
    if (!dl || !text || !*text) return;
    DrawOutlinedString(dl, font, px, x, y, col, Theme::kTextOutline, text);
}

void DrawSessionRowChrome(ImDrawList* dl, float x, float y, float w, float h,
                          bool selected) {
    using namespace Theme;
    if (!dl || w <= 0.0f || h <= 0.0f) return;
    const float sx = Scale::Snap(x);
    const float sy = Scale::Snap(y);
    const float ex = Scale::Snap(x + w);
    const float ey = Scale::Snap(y + h);

    dl->AddRectFilled(ImVec2(sx, sy), ImVec2(ex, ey), kStripStrong);
    if (selected) {
        dl->AddRectFilled(ImVec2(sx, sy), ImVec2(ex, ey), kRowFocusFill);
        dl->AddRectFilled(ImVec2(sx, sy), ImVec2(sx + 2.0f, ey),
                          kSessionRowRuleHot);
    }
    dl->AddLine(ImVec2(sx, ey - 1.0f), ImVec2(ex, ey - 1.0f),
                selected ? kSessionRowRuleHot : kSessionRowRule, 1.0f);
}

void DrawNativeBar(ImDrawList* dl, float x, float y, float w, float h,
                   bool selected, bool disabled) {
    using namespace Theme;
    if (!dl || w <= 0.0f || h <= 0.0f) return;
    const float sx = Scale::Snap(x);
    const float sy = Scale::Snap(y);
    const float ex = Scale::Snap(x + w);
    const float ey = Scale::Snap(y + h);
    const float my = Scale::Snap(y + h * 0.42f);
    const ImU32 top = disabled ? kBarDisTop : (selected ? kBarSelTop : kBarTop);
    const ImU32 mid = disabled ? kBarDisMid : (selected ? kBarSelMid : kBarMid);
    const ImU32 bot = disabled ? kBarDisBot : (selected ? kBarSelBot : kBarBot);
    dl->AddRectFilledMultiColor(ImVec2(sx, sy), ImVec2(ex, my), top, top, mid, mid);
    dl->AddRectFilledMultiColor(ImVec2(sx, my), ImVec2(ex, ey), mid, mid, bot, bot);
    dl->AddLine(ImVec2(sx, sy), ImVec2(ex, sy), kBarEdgeLight, 1.0f);
    dl->AddLine(ImVec2(sx, ey - 1.0f), ImVec2(ex, ey - 1.0f), kBarEdgeDark, 1.0f);
}

void DrawNativeBarCentered(ImDrawList* dl, float x, float y, float w, float h,
                           const char* label, bool selected, bool disabled) {
    using namespace Theme;
    DrawNativeBar(dl, x, y, w, h, selected, disabled);
    if (!label || !*label) return;
    ImFont* f = Fonts::Body();
    const float px = PxFromFont(f);
    const float tw = MeasureTextW(f, px, label);
    const ImU32 col = disabled ? kBarTextDis : (selected ? kBarTextSel : kBarText);
    DrawOutlinedText(dl, f, px, x + (w - tw) * 0.5f, CenterTextY(y, h, px), col, label);
}

float DrawTitleBand(ImDrawList* dl, const char* title, const char* rightStatus, float y) {
    using namespace Theme;
    const Scale::Metrics& metrics = Scale::Get();
    const float h = Scale::Snap(kBandH * metrics.layoutScale);
    const float y1 = y + h;
    dl->AddRectFilled(ImVec2(0.0f, Scale::Snap(y)), ImVec2(kCanvasW, Scale::Snap(y1)), kBandFill);
    dl->AddLine(ImVec2(0.0f, Scale::Snap(y1) - 1.0f), ImVec2(kCanvasW, Scale::Snap(y1) - 1.0f),
                kBoxBorder, 1.0f);
    ImFont* hf = Fonts::Header();
    const float hpx = (hf && hf->FontSize > 0.0f) ? hf->FontSize : metrics.headerPx;
    if (title && *title) {
        const float tw = MeasureTextW(hf, hpx, title);
        DrawOutlinedText(dl, hf, hpx, (kCanvasW - tw) * 0.5f, CenterTextY(y, h, hpx),
                         kTextActive, title);
    }
    if (rightStatus && *rightStatus) {
        ImFont* bf = Fonts::Body();
        const float bpx = PxFromFont(bf);
        const float sw = MeasureTextW(bf, bpx, rightStatus);
        DrawOutlinedText(dl, bf, bpx, kCanvasW - 14.0f - sw, CenterTextY(y, h, bpx),
                         kTextStatus, rightStatus);
    }
    return y1;
}

void DrawInfoBox(ImDrawList* dl, float x, float y, float w, float h) {
    using namespace Theme;
    const float sx = Scale::Snap(x);
    const float sy = Scale::Snap(y);
    const float ex = Scale::Snap(x + w);
    const float ey = Scale::Snap(y + h);
    dl->AddRectFilled(ImVec2(sx, sy), ImVec2(ex, ey), kBoxFill);
    dl->AddRect(ImVec2(sx + 0.5f, sy + 0.5f), ImVec2(ex - 0.5f, ey - 0.5f), kBoxBorder, 0.0f, 0, 1.0f);
}

}
