}
}
#include "../include/game/mission/mission_render.h"
namespace CustomMenu::Screens {
namespace {

void QueueMenuNav(int pane, int focusRow, RowListBuilder sub, const char* subTitle, int subFocus);

Row* HelpPage_FrameBarColors(int& count);
Row* HelpPage_FrameBarMarks(int& count);
Row* HelpPage_FrameBarNumbers(int& count);
Row* HelpPage_FrameAdvantage(int& count);
Row* HelpPage_ComboStats(int& count);
Row* HelpPage_ComboString(int& count);
Row* HelpPage_HitBoxes(int& count);
Row* HelpPage_ProjectileBoxes(int& count);
Row* HelpPage_GameHud(int& count);

namespace HelpScreenPages {

namespace M = FrameBar::Model;

void* Device() {
    void* data = ImGui::GetIO().BackendRendererUserData;
    return data ? *static_cast<void**>(data) : nullptr;
}

const char* ValSee() { return "SEE"; }

int RowIndex(RowListBuilder builder, const char* label) {
    if (!builder) return 0;
    int n = 0;
    const Row* rows = builder(n);
    for (int i = 0; i < n; ++i)
        if (rows[i].label && std::strcmp(rows[i].label, label) == 0) return i;
    return 0;
}

void GoDisplay(const char* label) {
    QueueMenuNav(MenuPane::Display, RowIndex(PaneRowBuilder(MenuPane::Display), label), nullptr, nullptr, 0);
}
void GoOverlays(const char* label) {
    QueueMenuNav(MenuPane::Display, RowIndex(PaneRowBuilder(MenuPane::Display), "DISPLAY OVERLAYS"),
                 BuildDisplayOverlayRows, "DISPLAY OVERLAYS", RowIndex(BuildDisplayOverlayRows, label));
}
void GoFrameBar()     { GoDisplay("SHOW FRAME BAR"); }
void GoDetail()       { GoDisplay("  DETAIL"); }
void GoMoveData()     { GoDisplay("  MOVE DATA"); }
void GoFaOverlay()    { GoDisplay("FRAME ADVANTAGE OVERLAY"); }
void GoComboStats()   { GoDisplay("ENABLE OVERLAY"); }
void GoComboString()  { GoDisplay("SHOW COMBO STRING"); }
void GoHitBoxes()     { GoOverlays("SHOW COLLISION OVERLAY"); }
void GoProjectiles()  { GoOverlays("PROJECTILE INTERACTIONS"); }
void GoHudValues() {
    QueueMenuNav(MenuPane::Values, RowIndex(PaneRowBuilder(MenuPane::Values), "SHOW VALUES ON HUD"), nullptr, nullptr, 0);
}
void GoHudHide() {
    QueueMenuNav(MenuPane::SettingsDebug, RowIndex(PaneRowBuilder(MenuPane::SettingsDebug), "OVERLAYS"),
                 BuildHudDisableRows, "GAME HUD", 1);
}

void SeeColors()   { QueueMenuNav(MenuPane::HelpResources, 0, HelpPage_FrameBarColors, "FRAME BAR: COLORS", 1); }
void SeeMarks()    { QueueMenuNav(MenuPane::HelpResources, 0, HelpPage_FrameBarMarks, "FRAME BAR: MARKS", 1); }
void SeeNumbers()  { QueueMenuNav(MenuPane::HelpResources, 0, HelpPage_FrameBarNumbers, "FRAME BAR: NUMBERS", 1); }
void SeeFa()       { QueueMenuNav(MenuPane::HelpResources, 0, HelpPage_FrameAdvantage, "FRAME ADVANTAGE", 1); }
void SeeStats()    { QueueMenuNav(MenuPane::HelpResources, 0, HelpPage_ComboStats, "COMBO STATISTICS", 1); }
void SeeString()   { QueueMenuNav(MenuPane::HelpResources, 0, HelpPage_ComboString, "COMBO STRING", 1); }
void SeeHit()      { QueueMenuNav(MenuPane::HelpResources, 0, HelpPage_HitBoxes, "HIT BOXES", 1); }
void SeeProj()     { QueueMenuNav(MenuPane::HelpResources, 0, HelpPage_ProjectileBoxes, "PROJECTILE BOXES", 1); }

struct Preview { int pane; const char* path[2]; int depth; const char* first; int rows; int focus; };
const Preview kPreviews[] = {
    {MenuPane::Display,       {nullptr, nullptr},         0, "FRAME BAR",               5,  1},
    {MenuPane::Display,       {nullptr, nullptr},         0, "  DETAIL",                1,  0},
    {MenuPane::Display,       {nullptr, nullptr},         0, "  MOVE DATA",             1,  0},
    {MenuPane::Display,       {nullptr, nullptr},         0, "FRAME ADVANTAGE OVERLAY", 2,  0},
    {MenuPane::Display,       {nullptr, nullptr},         0, "COMBO STATISTICS",        10, 1},
    {MenuPane::Display,       {nullptr, nullptr},         0, "COMBO STRING",            3,  1},
    {MenuPane::Display,       {"DISPLAY OVERLAYS", nullptr}, 1, "SHOW COLLISION OVERLAY", 4, 1},
    {MenuPane::Display,       {"DISPLAY OVERLAYS", nullptr}, 1, "BOX FILL ALPHA",       1,  -1},
    {MenuPane::Display,       {"DISPLAY OVERLAYS", nullptr}, 1, "PROJECTILE INTERACTIONS", 7, 0},
    {MenuPane::Values,        {nullptr, nullptr},         0, "SHOW VALUES ON HUD",      1,  0},
    {MenuPane::SettingsDebug, {"OVERLAYS", "GAME HUD"},   2, "HIDE ENTIRE HUD",         12, 0},
};
enum { kFrameBarRows, kDetailRow, kMoveDataRow, kFaRows, kStatsRows, kStringRows,
       kHitRows, kAlphaRow, kProjRows, kHudValuesRow, kHudHideRows };

const Row* PreviewRows(int i, int& count) {
    const Preview& p = kPreviews[i];
    return HelpFig::FindRows(p.pane, p.path, p.depth, p.first, p.rows, count);
}

template <int I>
void DrawPreviewFig(ImDrawList* dl, float x, float y, float w, float h) {
    int n = 0;
    const Row* rows = PreviewRows(I, n);
    HelpFig::DrawPreview(dl, x, y, w, h, rows, n, kPreviews[I].focus);
}

template <int I>
bool PreviewMissing() {
    int n = 0;
    return PreviewRows(I, n) == nullptr;
}

template <int I>
Row PreviewRow() {
    int n = 0;
    const Row* rows = PreviewRows(I, n);
    return Custom(HelpFig::PreviewHeight(rows, n), DrawPreviewFig<I>, HelpFig::HideMirror);
}

Row Go(const char* path, void (*fn)()) { return Action(path, fn, ValWiki); }
Row See(const char* title, void (*fn)()) { return Action(title, fn, ValSee); }

ImU32 Rgb(uint32_t rgb, int alpha) {
    if (alpha < 0) alpha = 0;
    if (alpha > 255) alpha = 255;
    return IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, alpha);
}

void Label(ImDrawList* dl, float x, float y, ImU32 col, const char* text) {
    ImFont* font = Layout::BodyFont();
    if (!font) return;
    Layout::DrawOutlinedText(dl, font, font->FontSize, Scale::Snap(x), Scale::Snap(y), col, text);
}

float TextW(const char* text) {
    ImFont* font = Layout::BodyFont();
    return font ? Layout::MeasureTextW(font, font->FontSize, text) : 0.0f;
}

float BodyPx() {
    ImFont* font = Layout::BodyFont();
    return font ? font->FontSize : 11.0f;
}

const M::View& ColorsView() {
    static const M::View view = M::FromPattern(
        "FFSSSSSAAARRRRRRRRRFFFFBBBBBSSSSSAAARRRRRRRR",
        "FFFFFFFFGGGGGGGGGGGGFFFJJJJJJLLLFFHHHHHHHHHH");
    return view;
}

void DrawColorsFigure(ImDrawList* dl, float x, float y, float w, float h) {
    static const HelpFig::Mark kMarks[] = {
        {4, false, 1}, {8, false, 2}, {14, false, 3}, {20, false, 4}, {25, false, 5},
        {13, true, 6}, {25, true, 7}, {30, true, 8}, {39, true, 9},
    };
    HelpFig::DrawFrameBar(dl, x, y, w, h, ColorsView(), kMarks, 9, 2, nullptr, nullptr);
}

struct KindSwatch { M::Kind kind; M::Kind second; const char* text; };
const KindSwatch kKindSwatches[] = {
    {M::Kind::Startup,   M::Kind::Blank,   "1  Startup: the move has started but cannot hit yet."},
    {M::Kind::Active,    M::Kind::Blank,   "2  Active: the move can hit."},
    {M::Kind::Recovery,  M::Kind::Blank,   "3  Recovery: the move is over but the fighter cannot act yet."},
    {M::Kind::Free,      M::Kind::Blank,   "4  Free to act."},
    {M::Kind::Busy,      M::Kind::Blank,   "5  Busy: a dash, a tech and similar."},
    {M::Kind::GuardStun, M::Kind::Blank,   "6  Blockstun or Recoil Guard."},
    {M::Kind::Jump,      M::Kind::Landing, "7  Jump.  8  Landing."},
    {M::Kind::HitStun,   M::Kind::Blank,   "9  Hitstun, launched or thrown."},
};

template <int I>
void DrawKindSwatch(ImDrawList* dl, float x, float y, float w, float h) {
    const KindSwatch& sw = kKindSwatches[I];
    HelpFig::DrawSwatch(dl, x, y, w, h, HelpFig::KindColor(sw.kind),
                        sw.second == M::Kind::Blank ? 0u : HelpFig::KindColor(sw.second), sw.text);
}

M::View BuildMarksView() {
    M::View v = M::FromPattern("FFSSSSSSAAAARRRSSSSaaARRRRRFFF", "FFSSSSRRRRRRRRRRRRFFFFFFFFFFFF",
                               "..IIIIIIII.....C..............", "......ppppppPPPPPPpppp........");
    v.cells[12].seam = true;
    v.cells[19].flashSeam = true;
    return v;
}

void DrawMarksFigure(ImDrawList* dl, float x, float y, float w, float h) {
    static const M::View view = BuildMarksView();
    static const HelpFig::Mark kMarks[] = {
        {5, false, 1}, {12, false, 7}, {15, false, 5}, {19, false, 4},
        {8, true, 3}, {14, true, 2}, {19, true, 6},
    };
    HelpFig::DrawFrameBar(dl, x, y, w, h, view, kMarks, 7, 0, nullptr, nullptr);
}

constexpr float kBarTop = 18.0f;
constexpr float kBarFigH = kBarTop + (M::kPlateY1 - M::kPlateY0) * 2.0f + 18.0f;

void DrawNumbersFigure(ImDrawList* dl, float x, float y, float w, float h) {
    static const M::View view = [] {
        M::View v = M::FromPattern("FFSSSSSAAARRRRRRRRRRRRFFFFFF", "FFFFFFFFGGGGGGGGGGFFFFFFFFFF");
        v.number.shown = true;
        v.number.attacker = 0;
        v.number.contact = -12;
        return v;
    }();
    static const char* const kMove = "5B  6 / 3 / 12";
    const float s = HelpFig::Unit(w);
    const float sf = 2.0f * s;
    const FrameBar::DrawCtx ctx{x + 8.0f * s - M::kPlateX0 * sf, y + kBarTop * s - M::kPlateY0 * sf, sf};
    auto tx = [&](float v) { return ctx.ox + v * sf; };
    auto ty = [&](float v) { return ctx.oy + v * sf; };

    dl->PushClipRect(ImVec2(x, y), ImVec2(x + w, y + h), true);
    FrameBar::Draw(dl, ctx, view, true, kMove, "", 0);
    ImFont* text = Fonts::Body();
    const float textPx = 11.0f * sf;
    const float textY = ty(M::kTextY) + (M::kTextH * sf - textPx) * 0.5f;
    if (text && !Config::GetSettings().frameBarMoveData)
        Layout::DrawOutlinedText(dl, text, textPx, Scale::Snap(tx(M::kBarX)), Scale::Snap(textY),
                                 IM_COL32(200, 200, 200, 255), kMove);
    const float moveW = text ? Layout::MeasureTextW(text, textPx, kMove) : 0.0f;
    HelpFig::DrawMarker(dl, 1, tx(M::kBarX) + moveW * 0.5f, y + 2.0f * s);
    HelpFig::DrawMarker(dl, 3, tx(320.0f), y + 2.0f * s);
    HelpFig::DrawMarker(dl, 2, tx(M::kBarX + 12 * M::kPitch + M::kCellW * 0.5f), ty(M::kPlateY1) + 2.0f * s);
    dl->PopClipRect();
}

void DrawFaFigure(ImDrawList* dl, float x, float y, float w, float h) {
    const float s = HelpFig::Unit(w);
    const float px = BodyPx();
    const float stripY = y + 16.0f * s;
    const float stripH = px + 8.0f * s;
    const ImU32 green = IM_COL32(0, 255, 0, 255), red = IM_COL32(255, 0, 0, 255), yellow = IM_COL32(255, 255, 0, 255);
    const std::string gap = I18n::TrFormat("Gap: %d", 2);
    dl->PushClipRect(ImVec2(x, y), ImVec2(x + w, y + h), true);
    dl->AddRectFilled(ImVec2(x + 12.0f * s, stripY), ImVec2(x + w - 12.0f * s, stripY + stripH), Theme::kTabBand);
    const float ty = stripY + (stripH - px) * 0.5f;
    for (int i = 0; i < 4; ++i) {
        const float cx = x + w * (i + 0.5f) / 4.0f;
        HelpFig::DrawMarker(dl, i + 1, cx, y);
        if (i == 0) Label(dl, cx - TextW("+3") * 0.5f, ty, green, "+3");
        else if (i == 1) Label(dl, cx - TextW("-4") * 0.5f, ty, red, "-4");
        else if (i == 2) Label(dl, cx - TextW(gap.c_str()) * 0.5f, ty, yellow, gap.c_str());
        else {
            const float left = TextW("[+2]");
            const float x0 = cx - (left + TextW("/-5")) * 0.5f;
            Label(dl, x0, ty, green, "[+2]");
            Label(dl, x0 + left, ty, red, "/-5");
        }
    }
    dl->PopClipRect();
}

void DrawStatsFigure(ImDrawList* dl, float x, float y, float w, float h) {
    const float s = HelpFig::Unit(w);
    const float px = BodyPx();
    const float pitch = px + 4.0f * s;
    const std::string lines[] = {
        I18n::TrFormat("Move %s  Combo %d  Max %d", "520", 2841, 3120),
        "HP 9999 > 7158 (-2841)",
        I18n::TrFormat("YOU  M %s   RF %s", "+350", "+42.0"),
        I18n::TrFormat("OPP  M %s   RF %s", "+120", "+18.5"),
        I18n::TrFormat("PRORATION %.3f%%", 72.5),
    };
    static const ImU32 kColors[] = {
        IM_COL32(255, 235, 190, 255), IM_COL32(245, 245, 245, 255), IM_COL32(150, 215, 255, 255),
        IM_COL32(255, 170, 170, 255), IM_COL32(220, 220, 220, 255),
    };
    const float tx = x + 48.0f * s;
    dl->PushClipRect(ImVec2(x, y), ImVec2(x + w, y + h), true);
    for (int i = 0; i < 5; ++i) {
        const float ly = y + 2.0f * s + i * pitch;
        dl->AddRectFilled(ImVec2(tx - 4.0f * s, ly), ImVec2(tx + TextW(lines[i].c_str()) + 4.0f * s, ly + pitch - 1.0f),
                          IM_COL32(0, 0, 0, 84));
        Label(dl, tx, ly + (pitch - px) * 0.5f, kColors[i], lines[i].c_str());
        HelpFig::DrawMarker(dl, i + 1, x + 28.0f * s, ly + (pitch - px) * 0.5f);
    }
    dl->PopClipRect();
}

void DrawComboStringFigure(ImDrawList* dl, float x, float y, float w, float h) {
    void* device = Device();
    ImFont* font = Layout::BodyFont();
    if (!device || !font) return;
    static const std::string kFull = "{input:2A} > {input:5B} > ({input:5C}) > {input:236C}(3)";
    static const std::string kToWhiff = "{input:2A} > {input:5B} > ";
    static const std::string kWhiff = "({input:5C})";
    static const std::string kToHits = "{input:2A} > {input:5B} > ({input:5C}) > {input:236C}";
    const float s = HelpFig::Unit(w);
    const float px = font->FontSize;
    const float maxW = w - 40.0f * s;
    auto width = [&](const std::string& t) { return Mission::Render::MeasureRichText(device, font, px, t, maxW).width; };
    const Mission::Render::RichTextMetrics full = Mission::Render::MeasureRichText(device, font, px, kFull, maxW);
    const float tx = x + 20.0f * s;
    const float ty = y + 16.0f * s;
    dl->PushClipRect(ImVec2(x, y), ImVec2(x + w, y + h), true);
    dl->AddRectFilled(ImVec2(tx - 4.0f, ty - 2.0f), ImVec2(tx + full.width + 4.0f, ty + full.height + 2.0f),
                      IM_COL32(0, 0, 0, 165), 3.0f * s);
    Mission::Render::DrawRichText(device, dl, font, px, tx, ty, IM_COL32(245, 245, 245, 255), kFull, maxW);
    HelpFig::DrawMarker(dl, 1, tx + width("{input:2A}") * 0.5f, y);
    HelpFig::DrawMarker(dl, 2, tx + (width(kToHits) + full.width) * 0.5f, y);
    HelpFig::DrawMarker(dl, 3, tx + width(kToWhiff) + width(kWhiff) * 0.5f, y);
    dl->PopClipRect();
}

constexpr uint32_t kHit = 0xFF2828, kHurt = 0x00DC00, kPush = 0xFFDC00, kProj = 0x28C8FF, kMeet = 0xFF40FF;

int FillAlpha(float mult) {
    int percent = Config::GetSettings().collisionDisplayFillAlphaPercent;
    percent = percent < 0 ? 0 : (percent > 100 ? 100 : percent);
    return static_cast<int>(percent * 255.0f * mult / 100.0f + 0.5f);
}

void DottedRect(ImDrawList* dl, ImVec2 p0, ImVec2 p1, ImU32 col, float s) {
    const float on = (std::max)(1.0f, 4.0f * s);
    for (float x = p0.x; x < p1.x; x += 2.0f * on) {
        const float end = (std::min)(x + on, p1.x);
        dl->AddRectFilled(ImVec2(x, p0.y), ImVec2(end, p0.y + 1.0f), col);
        dl->AddRectFilled(ImVec2(x, p1.y - 1.0f), ImVec2(end, p1.y), col);
    }
    for (float y = p0.y; y < p1.y; y += 2.0f * on) {
        const float end = (std::min)(y + on, p1.y);
        dl->AddRectFilled(ImVec2(p0.x, y), ImVec2(p0.x + 1.0f, end), col);
        dl->AddRectFilled(ImVec2(p1.x - 1.0f, y), ImVec2(p1.x, end), col);
    }
}

struct Box { float x0, y0, x1, y1; uint32_t rgb; int outline; float fill; bool dotted; };

void DrawBox(ImDrawList* dl, float ox, float oy, float k, const Box& b) {
    const ImVec2 p0(Scale::Snap(ox + b.x0 * k), Scale::Snap(oy + b.y0 * k));
    const ImVec2 p1(Scale::Snap(ox + b.x1 * k), Scale::Snap(oy + b.y1 * k));
    dl->AddRectFilled(p0, p1, Rgb(b.rgb, FillAlpha(b.fill)));
    if (b.dotted) DottedRect(dl, p0, p1, Rgb(b.rgb, b.outline), k);
    else dl->AddRect(p0, p1, Rgb(b.rgb, b.outline), 0.0f, 0, 1.0f);
}

void DrawDot(ImDrawList* dl, float cx, float cy, float k) {
    dl->AddCircleFilled(ImVec2(cx, cy), 2.5f * k, IM_COL32(255, 255, 255, 255), 16);
    dl->AddCircle(ImVec2(cx, cy), 2.5f * k + 1.0f, IM_COL32(255, 255, 255, 255), 16, 1.0f);
}

constexpr float kBoxFigW = 200.0f;

void DrawBoxesFigure(ImDrawList* dl, float x, float y, float w, float h) {
    static const Box kBoxes[] = {
        {40, 8, 64, 28, kHurt, 255, 1.0f, false},
        {34, 26, 70, 70, kHurt, 255, 1.0f, false},
        {36, 68, 68, 100, kHurt, 255, 1.0f, false},
        {38, 36, 66, 100, kPush, 255, 1.0f, false},
        {70, 40, 132, 54, kHit, 255, 1.0f, false},
        {128, 26, 160, 100, kHurt, 255, 1.0f, false},
        {130, 36, 158, 100, kPush, 255, 1.0f, false},
        {104, 76, 128, 88, kHit, 255, 0.2f, true},
    };
    const float k = HelpFig::Unit(w);
    const float ox = x + (w - kBoxFigW * k) * 0.5f;
    const float oy = y + 2.0f * k;
    dl->PushClipRect(ImVec2(x, y), ImVec2(x + w, y + h), true);
    dl->AddRectFilled(ImVec2(ox, oy + 100.0f * k), ImVec2(ox + kBoxFigW * k, oy + 101.0f * k), Theme::kRuleDim);
    for (const Box& b : kBoxes) DrawBox(dl, ox, oy, k, b);
    HelpFig::DrawMarker(dl, 1, ox + 100.0f * k, oy + 24.0f * k);
    HelpFig::DrawMarker(dl, 2, ox + 22.0f * k, oy + 10.0f * k);
    HelpFig::DrawMarker(dl, 3, ox + 52.0f * k, oy + 103.0f * k);
    HelpFig::DrawMarker(dl, 4, ox + 94.0f * k, oy + 74.0f * k);
    dl->PopClipRect();
}

void DrawProjFigure(ImDrawList* dl, float x, float y, float w, float h) {
    static const Box kBoxes[] = {
        {20, 24, 80, 64, kProj, 255, 0.38f, false},
        {64, 34, 120, 74, kProj, 255, 0.38f, false},
        {64, 34, 80, 64, kMeet, 255, 1.25f, false},
        {150, 24, 190, 64, kProj, 0xAA, 0.16f, false},
    };
    const float k = HelpFig::Unit(w);
    const float ox = x + (w - kBoxFigW * k) * 0.5f;
    const float oy = y;
    dl->PushClipRect(ImVec2(x, y), ImVec2(x + w, y + h), true);
    for (const Box& b : kBoxes) DrawBox(dl, ox, oy, k, b);
    DrawDot(dl, ox + 24.0f * k, oy + 60.0f * k, k);
    DrawDot(dl, ox + 116.0f * k, oy + 70.0f * k, k);
    DrawDot(dl, ox + 154.0f * k, oy + 60.0f * k, k);
    HelpFig::DrawMarker(dl, 1, ox + 40.0f * k, oy + 8.0f * k);
    HelpFig::DrawMarker(dl, 2, ox + 170.0f * k, oy + 8.0f * k);
    HelpFig::DrawMarker(dl, 3, ox + 24.0f * k, oy + 66.0f * k);
    HelpFig::DrawMarker(dl, 4, ox + 72.0f * k, oy + 78.0f * k);
    dl->PopClipRect();
}

struct BoxSwatch { uint32_t rgb; int outline; float fill; bool dotted; bool dot; const char* text; };
const BoxSwatch kBoxSwatches[] = {
    {kHit,  255, 1.0f,  false, false, "1  Red: a hit box. It hits what it touches."},
    {kHurt, 255, 1.0f,  false, false, "2  Green: a hurt box. It can be hit."},
    {kPush, 255, 1.0f,  false, false, "3  Yellow: a collision box. It pushes the other fighter."},
    {kHit,  255, 0.2f,  true,  false, "4  Dotted red: a hit box that cannot hit right now."},
    {kProj, 255, 0.38f, false, false, "1  Bright blue: a projectile box that can interact now."},
    {kProj, 0xAA, 0.16f, false, false, "2  Faint blue: out, but it cannot interact now."},
    {0,     0,   0.0f,  false, true,  "3  White dot: the projectile's anchor, not its center."},
    {kMeet, 255, 1.25f, false, false, "4  Magenta: two active projectile boxes overlap."},
};

template <int I>
void DrawBoxSwatch(ImDrawList* dl, float x, float y, float w, float h) {
    const BoxSwatch& sw = kBoxSwatches[I];
    const float k = HelpFig::Unit(w);
    const float size = 10.0f * k;
    const float bx = x + 10.0f * k, by = y + (h - size) * 0.5f;
    if (sw.dot) DrawDot(dl, bx + size * 0.5f, by + size * 0.5f, k);
    else DrawBox(dl, bx, by, 1.0f, Box{0, 0, size, size, sw.rgb, sw.outline, sw.fill, sw.dotted});
    ImFont* font = Layout::BodyFont();
    if (!font) return;
    const float px = font->FontSize;
    Layout::DrawString(dl, font, px, Scale::Snap(x + 30.0f * k), Scale::Snap(y + (h - px) * 0.5f),
                       Theme::kTextInactive, I18n::Tr(sw.text));
}

void DrawGaugesFigure(ImDrawList* dl, float x, float y, float w, float h) {
    struct Gauge { HudGauge::Kind kind; double value; const char* text; };
    static const Gauge kGauges[] = {
        {HudGauge::Kind::Hp, 7500.0, "7500"},
        {HudGauge::Kind::Meter, 2000.0, "2000"},
        {HudGauge::Kind::Rf, 500.0, "500"},
    };
    const float s = HelpFig::Unit(w);
    const float px = BodyPx();
    const float pitch = (std::max)(18.0f * s, px + 4.0f);
    dl->PushClipRect(ImVec2(x, y), ImVec2(x + w, y + h), true);
    for (int i = 0; i < 3; ++i) {
        const ImVec2 size = HudGauge::Size(kGauges[i].kind);
        const float rowY = y + 2.0f * s + i * pitch;
        const float gx = Scale::Snap(x + 48.0f * s);
        const float gy = Scale::Snap(rowY + (pitch - size.y) * 0.5f);
        HudGauge::Draw(dl, kGauges[i].kind, gx, gy, kGauges[i].value, false, false, false);
        const float ty = rowY + (pitch - px) * 0.5f;
        Label(dl, gx + size.x + 10.0f * s, ty, Theme::kTextActive, kGauges[i].text);
        HelpFig::DrawMarker(dl, i + 1, x + 28.0f * s, ty);
    }
    dl->PopClipRect();
}

Row* Colors(int& count) {
    static Row s_rows[22];
    int n = 0;
    s_rows[n++] = Header("FRAME BAR: COLORS");
    s_rows[n++] = Custom(104.0f, DrawColorsFigure);
    s_rows[n++] = Info("P1 on top, P2 below. Each cell is one frame, newest on the right.");
    s_rows[n++] = Custom(HelpFig::kSwatchH, DrawKindSwatch<0>);
    s_rows[n++] = Custom(HelpFig::kSwatchH, DrawKindSwatch<1>);
    s_rows[n++] = Custom(HelpFig::kSwatchH, DrawKindSwatch<2>);
    s_rows[n++] = Custom(HelpFig::kSwatchH, DrawKindSwatch<3>);
    s_rows[n++] = Custom(HelpFig::kSwatchH, DrawKindSwatch<4>);
    s_rows[n++] = Custom(HelpFig::kSwatchH, DrawKindSwatch<5>);
    s_rows[n++] = Custom(HelpFig::kSwatchH, DrawKindSwatch<6>);
    s_rows[n++] = Custom(HelpFig::kSwatchH, DrawKindSwatch<7>);
    s_rows[n++] = Spacer();
    s_rows[n++] = Info("Turn it on and set it up here:");
    s_rows[n++] = PreviewRow<kFrameBarRows>();
    s_rows[n++] = Go("MAIN > DISPLAY", GoFrameBar);
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("A frame is one of the 64 drawn frames a second. Each frame has 3 logic steps.");
    s_rows[n++] = Info("Set Cell Step to Subframes to see the game's three logic steps inside each frame as separate cells.");
    s_rows[n++] = Info("The bar starts when either side acts. It clears after about ten idle seconds.");
    s_rows[n++] = See("FRAME BAR: MARKS", SeeMarks);
    s_rows[n++] = See("FRAME BAR: NUMBERS", SeeNumbers);
    count = n;
    return s_rows;
}

Row* Marks(int& count) {
    static Row s_rows[18];
    int n = 0;
    s_rows[n++] = Header("FRAME BAR: MARKS");
    s_rows[n++] = Custom(104.0f, DrawMarksFigure);
    s_rows[n++] = Info("A reversal through a projectile, cancelled into a super.");
    s_rows[n++] = Info("1  White top line: strikes cannot hit this fighter.");
    s_rows[n++] = Info("2  Bright yellow bottom line: this side's projectile can hit.");
    s_rows[n++] = Info("3  Dim yellow bottom line: a projectile is out but cannot hit.");
    s_rows[n++] = Info("4  Darker cell: frozen by hit stop or a super flash.");
    s_rows[n++] = Info("5  Amber line: a new move or a jump cut the last one short.");
    s_rows[n++] = Info("6  Light blue line: a super flash starts.");
    s_rows[n++] = Info("7  White line through both rows: shared hit stop was left out here.");
    s_rows[n++] = Spacer();
    s_rows[n++] = Info("FULL draws every line. COMPACT drops lines 1 to 3. BARS ONLY also drops the numbers.");
    s_rows[n++] = PreviewRow<kDetailRow>();
    s_rows[n++] = Go("MAIN > DISPLAY", GoDetail);
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("Point the mouse at a cell to see the raw values of that frame.");
    s_rows[n++] = See("FRAME BAR: COLORS", SeeColors);
    s_rows[n++] = See("FRAME BAR: NUMBERS", SeeNumbers);
    count = n;
    return s_rows;
}

Row* Numbers(int& count) {
    static Row s_rows[18];
    int n = 0;
    s_rows[n++] = Header("FRAME BAR: NUMBERS");
    s_rows[n++] = Custom(kBarFigH, DrawNumbersFigure);
    s_rows[n++] = Info("P1's 5B is blocked. P2 acts first.");
    s_rows[n++] = Info("1  Move data: startup / active / recovery. Startup counts the first active frame.");
    s_rows[n++] = Info("2  A run of three or more cells shows its length.");
    s_rows[n++] = Info("3  Advantage of the last exchange. P1 -4: P1 attacked, and P2 acts 4 frames first.");
    s_rows[n++] = Info("+3 (+8): the bracket counts from when that side recovered, as after a projectile.");
    s_rows[n++] = Info("+3 / -2: after the slash, frames on the ground only.");
    s_rows[n++] = Info("Gap 3: the defender was free for 3 frames inside a blockstring.");
    s_rows[n++] = Spacer();
    s_rows[n++] = PreviewRow<kMoveDataRow>();
    s_rows[n++] = Go("MAIN > DISPLAY", GoMoveData);
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("6 / 3 / -: the move was cut short before its recovery.");
    s_rows[n++] = Info("With CELL STEP on SUBFRAMES, these numbers count logic steps instead of frames.");
    s_rows[n++] = Info("Until the newest exchange is decided, the previous number stays.");
    s_rows[n++] = See("FRAME ADVANTAGE", SeeFa);
    count = n;
    return s_rows;
}

Row* Advantage(int& count) {
    static Row s_rows[22];
    int n = 0;
    s_rows[n++] = Header("FRAME ADVANTAGE");
    s_rows[n++] = Custom(46.0f, DrawFaFigure);
    s_rows[n++] = Info("After an exchange, a number near the bottom of the screen shows who acts first.");
    s_rows[n++] = Info("1  +3: the attacker acts 3 frames before the defender. Green is plus.");
    s_rows[n++] = Info("2  -4: the defender acts 4 frames first. Red is minus.");
    s_rows[n++] = Info("3  Gap: the defender was free for that many frames inside your blockstring.");
    s_rows[n++] = Info("4  After a Recoil Guard: two numbers, explained below.");
    s_rows[n++] = Info(".33 and .66 are one and two of the 3 logic steps in a frame.");
    s_rows[n++] = Info(g_helpFaDuration);
    s_rows[n++] = PreviewRow<kFaRows>();
    s_rows[n++] = Go("MAIN > DISPLAY", GoFaOverlay);
    s_rows[n++] = Header("AFTER A RECOIL GUARD");
    s_rows[n++] = Info("Both numbers are from the attacker's side. Plus means the attacker acts first.");
    s_rows[n++] = Info("In brackets: until the defender can first cancel the RG into an attack.");
    s_rows[n++] = Info("After the slash: until the defender can also walk, dash, jump or guard, 20 frames later.");
    s_rows[n++] = Info("A Recoil Guard holds the attacker for about 20 frames while the defender keeps moving.");
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("The number shows once both sides can act. A new hit replaces it.");
    s_rows[n++] = Info("After a tech, a fall or a landing, it waits 30 frames before showing.");
    s_rows[n++] = Info("The frame bar counts the RG cancel window as free, like the number in brackets.");
    s_rows[n++] = See("FRAME BAR: NUMBERS", SeeNumbers);
    count = n;
    return s_rows;
}

Row* Stats(int& count) {
    static Row s_rows[18];
    int n = 0;
    s_rows[n++] = Header("COMBO STATISTICS");
    s_rows[n++] = Custom(92.0f, DrawStatsFigure);
    s_rows[n++] = Info("Damage and resources of the current or last combo. The numbers are an example.");
    s_rows[n++] = Info("1  Move: last hit. Combo: total. Max: best this session.");
    s_rows[n++] = Info("2  HP: the defender's HP at the start, now, and lost.");
    s_rows[n++] = Info("3  YOU: your meter and RF change.  4  OPP: the opponent's.");
    s_rows[n++] = Info("5  PRORATION: how much later hits are scaled.");
    s_rows[n++] = Spacer();
    s_rows[n++] = PreviewRow<kStatsRows>();
    s_rows[n++] = Go("MAIN > DISPLAY", GoComboStats);
    s_rows[n++] = Info("SHOW DETAIL ROW adds the defender's untech time. DETAIL SOURCE picks where it comes from.");
    s_rows[n++] = Info("SHOW RF MULTIPLIER and SHOW RAW SCALE add the numbers behind proration.");
    s_rows[n++] = Info("HIDE WITH MENU and RESUME AFTER MENU control it while this menu is open.");
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("SUMMARY TIME and the combo string's DISPLAY TIME are one setting.");
    s_rows[n++] = Info("Max survives a state load, so reloading to drill a combo keeps it.");
    s_rows[n++] = See("COMBO STRING", SeeString);
    count = n;
    return s_rows;
}

Row* ComboStringPage(int& count) {
    static Row s_rows[14];
    int n = 0;
    s_rows[n++] = Header("COMBO STRING");
    s_rows[n++] = Custom(44.0f, DrawComboStringFigure);
    s_rows[n++] = Info("The inputs of the current combo, as the game's input icons.");
    s_rows[n++] = Info("1  Each move of the combo, as its input.");
    s_rows[n++] = Info("2  (3): the move hit 3 times.");
    s_rows[n++] = Info("3  In brackets: the move missed, but the combo went on.");
    s_rows[n++] = Spacer();
    s_rows[n++] = PreviewRow<kStringRows>();
    s_rows[n++] = Go("MAIN > DISPLAY", GoComboString);
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("It sits under Combo Statistics when that is on, else at the top left.");
    s_rows[n++] = Info("DISPLAY TIME is the same setting as SUMMARY TIME in Combo Statistics.");
    s_rows[n++] = See("COMBO STATISTICS", SeeStats);
    count = n;
    return s_rows;
}

Row* HitBoxes(int& count) {
    static Row s_rows[18];
    int n = 0;
    s_rows[n++] = Header("HIT BOXES");
    s_rows[n++] = Custom(110.0f, DrawBoxesFigure);
    s_rows[n++] = Info("When a box and the sprite disagree, the box is what the game uses.");
    s_rows[n++] = Custom(HelpFig::kSwatchH, DrawBoxSwatch<0>);
    s_rows[n++] = Custom(HelpFig::kSwatchH, DrawBoxSwatch<1>);
    s_rows[n++] = Custom(HelpFig::kSwatchH, DrawBoxSwatch<2>);
    s_rows[n++] = Custom(HelpFig::kSwatchH, DrawBoxSwatch<3>);
    s_rows[n++] = Spacer();
    s_rows[n++] = Info("HURTBOXES and COLLISION BOXES have the same P1 and P2 switches.");
    s_rows[n++] = PreviewRow<kHitRows>();
    s_rows[n++] = PreviewRow<kAlphaRow>();
    s_rows[n++] = Go("MAIN > DISPLAY > DISPLAY OVERLAYS", GoHitBoxes);
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("Box Fill Alpha changes only the fill. Outlines stay full strength so edges stay readable.");
    s_rows[n++] = Info("Hurt boxes vanish while the fighter cannot be hit.");
    s_rows[n++] = Info("Boxes draw only in a Practice match, never online.");
    s_rows[n++] = See("PROJECTILE BOXES", SeeProj);
    count = n;
    return s_rows;
}

Row* ProjectileBoxes(int& count) {
    static Row s_rows[16];
    int n = 0;
    s_rows[n++] = Header("PROJECTILE BOXES");
    s_rows[n++] = Custom(96.0f, DrawProjFigure);
    s_rows[n++] = Info("Two active projectiles clash. A third is out but not active.");
    s_rows[n++] = Custom(HelpFig::kSwatchH, DrawBoxSwatch<4>);
    s_rows[n++] = Custom(HelpFig::kSwatchH, DrawBoxSwatch<5>);
    s_rows[n++] = Custom(HelpFig::kSwatchH, DrawBoxSwatch<6>);
    s_rows[n++] = Custom(HelpFig::kSwatchH, DrawBoxSwatch<7>);
    s_rows[n++] = Spacer();
    s_rows[n++] = Info("Turns on the projectile overlay. The sub-layer rows below pick what it draws.");
    s_rows[n++] = PreviewRow<kProjRows>();
    s_rows[n++] = Go("MAIN > DISPLAY > DISPLAY OVERLAYS", GoProjectiles);
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("The blue box can be bigger or smaller than the sprite.");
    s_rows[n++] = Info("Mizuka's note displays also need PROJECTILE INTERACTIONS on.");
    s_rows[n++] = See("HIT BOXES", SeeHit);
    count = n;
    return s_rows;
}

Row* GameHud(int& count) {
    static Row s_rows[16];
    int n = 0;
    s_rows[n++] = Header("GAME HUD");
    s_rows[n++] = Custom(60.0f, DrawGaugesFigure);
    s_rows[n++] = Info("SHOW VALUES ON HUD writes each value as a number next to its gauge.");
    s_rows[n++] = Info("1  HP.  2  Meter.  3  RF.");
    s_rows[n++] = Info("Character gauges that the game draws without a number get one too.");
    s_rows[n++] = PreviewRow<kHudValuesRow>();
    s_rows[n++] = Go("MAIN > VALUES", GoHudValues);
    s_rows[n++] = Header("HIDE THE HUD");
    s_rows[n++] = Info("HIDE ENTIRE HUD clears the game's HUD, for clean footage.");
    s_rows[n++] = Info("PER ELEMENT hides single parts, such as the timer or the RF gauge.");
    s_rows[n++] = PreviewRow<kHudHideRows>();
    s_rows[n++] = Go("SETTINGS > DEBUG > OVERLAYS > GAME HUD", GoHudHide);
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("A hidden part loses its number too.");
    count = n;
    return s_rows;
}

}

Row* HelpPage_FrameBarColors(int& count) { return HelpScreenPages::Colors(count); }
Row* HelpPage_FrameBarMarks(int& count) { return HelpScreenPages::Marks(count); }
Row* HelpPage_FrameBarNumbers(int& count) { return HelpScreenPages::Numbers(count); }
Row* HelpPage_FrameAdvantage(int& count) { return HelpScreenPages::Advantage(count); }
Row* HelpPage_ComboStats(int& count) { return HelpScreenPages::Stats(count); }
Row* HelpPage_ComboString(int& count) { return HelpScreenPages::ComboStringPage(count); }
Row* HelpPage_HitBoxes(int& count) { return HelpScreenPages::HitBoxes(count); }
Row* HelpPage_ProjectileBoxes(int& count) { return HelpScreenPages::ProjectileBoxes(count); }
Row* HelpPage_GameHud(int& count) { return HelpScreenPages::GameHud(count); }
