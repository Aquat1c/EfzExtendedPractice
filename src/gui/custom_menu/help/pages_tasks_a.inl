}
}
#include "../include/game/mission/mission_render.h"
namespace CustomMenu::Screens {
namespace {

void QueueMenuNav(int pane, int focusRow, RowListBuilder sub, const char* subTitle, int subFocus);
Row* HelpPage_ComboStats(int& count);
Row* HelpPage_ComboString(int& count);
Row* HelpPage_FrameBarNumbers(int& count);
Row* HelpPage_LabCombo(int& count);
Row* HelpPage_ResetRetry(int& count);
Row* HelpPage_SetValues(int& count);
Row* HelpPage_BlockString(int& count);
Row* HelpPage_MoveDummy(int& count);
Row* HelpPage_FindGap(int& count);
Row* HelpPage_Reversal(int& count);

namespace HelpTaskPagesA {

namespace M = FrameBar::Model;

const char* ValOpen() { return "OPEN"; }
const char* ValSee() { return "SEE"; }

IDirect3DDevice9* Device() {
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    auto* tex = atlas ? reinterpret_cast<IDirect3DTexture9*>(static_cast<uintptr_t>(atlas->TexID)) : nullptr;
    IDirect3DDevice9* dev = nullptr;
    if (tex && SUCCEEDED(tex->GetDevice(&dev)) && dev) dev->Release();
    return dev;
}

float RichWidth(void* dev, ImFont* font, const char* text, float maxW) {
    return ::Mission::Render::MeasureRichText(dev, font, font->FontSize, text, maxW).width;
}

int RowIndex(int pane, const char* label) {
    int n = 0;
    const Row* hit = HelpFig::FindRows(pane, nullptr, 0, label, 1, n);
    RowListBuilder builder = PaneRowBuilder(pane);
    if (!hit || !builder) return 0;
    int total = 0;
    return static_cast<int>(hit - builder(total));
}

struct Preview { int pane; const char* sub; const char* first; int rows; int focus; };
const Preview kPreviews[] = {
    {MenuPane::Display,         nullptr,     "COMBO STATISTICS",        2, 1},
    {MenuPane::Display,         nullptr,     "COMBO STRING",            3, 1},
    {MenuPane::SettingsHotkeys, "GAMEPLAY",  "TELEPORT",                2, -1},
    {MenuPane::SettingsHotkeys, "SAVESTATE", "SAVE PRACTICE SNAPSHOT",  2, -1},
    {MenuPane::Values,          nullptr,     "PLAYER VALUES",           2, 0},
    {MenuPane::Values,          nullptr,     "FREEZE RF",               3, 1},
    {MenuPane::Values,          nullptr,     "CONTINUOUS RECOVERY",     1, 0},
    {MenuPane::Values,          nullptr,     "VANILLA REGENERATION",    5, -1},
    {MenuPane::SettingsGeneral, "RECOVERY",  "CR: BOTH NEUTRAL REQD",   2, 0},
    {MenuPane::Opponent,        nullptr,     "DEFENSE",                 7, 1},
    {MenuPane::SettingsGeneral, "PRACTICE",  "AUTO-BLOCK TIMEOUT (MS)", 1, 0},
    {MenuPane::Opponent,        nullptr,     "AUTO-AIRTECH",            2, 0},
    {MenuPane::Opponent,        nullptr,     "AUTO-JUMP",               3, 0},
    {MenuPane::Opponent,        nullptr,     "ENABLE P2 CONTROL",       1, 0},
    {MenuPane::SettingsHotkeys, "GAMEPLAY",  "SWITCH PLAYERS",          1, -1},
    {MenuPane::Options,         nullptr,     "FINAL MEMORY AT ANY HP",  1, 0},
    {MenuPane::Opponent,        nullptr,     "DUMMY AUTO-BLOCK",        1, 0},
    {MenuPane::Display,         nullptr,     "SHOW FRAME BAR",          1, 0},
    {MenuPane::Triggers,        nullptr,     "TRIGGER",                 9, 0},
    {MenuPane::Triggers,        nullptr,     "RANDOMIZE TRIGGERS",      2, -1},
};
enum PreviewId {
    kLabStats, kLabString, kResetKeys, kResetSnapshot, kValPlayer, kValFreeze, kValCr, kValVanilla,
    kValCrNeutral, kBlockDefense, kBlockTimeout, kDummyAirtech, kDummyJump, kDummyP2, kDummySwitch,
    kDummyFm, kGapBlock, kGapBar, kRevTrigger, kRevGlobal,
};

const Row* PreviewRows(int i, int& n) {
    const Preview& p = kPreviews[i];
    const char* const path[1] = {p.sub};
    return HelpFig::FindRows(p.pane, path, p.sub ? 1 : 0, p.first, p.rows, n);
}

template <int I>
void DrawPreviewAt(ImDrawList* dl, float x, float y, float w, float h) {
    int n = 0;
    HelpFig::DrawPreview(dl, x, y, w, h, PreviewRows(I, n), n, kPreviews[I].focus);
}

template <int I>
bool PreviewMissing() { int n = 0; return !PreviewRows(I, n); }

template <int I>
Row PreviewRow() {
    int n = 0;
    const Row* rows = PreviewRows(I, n);
    return Custom(HelpFig::PreviewHeight(rows, n), DrawPreviewAt<I>, HelpFig::HideMirror);
}

Row Go(const char* label, void (*fn)(), const char* caption) {
    Row r = Action(label, fn, ValOpen);
    r.helpText = caption;
    return r;
}

Row See(const char* title, void (*fn)()) { return Action(title, fn, ValSee); }

void GoComboDisplay() { QueueMenuNav(MenuPane::Display, RowIndex(MenuPane::Display, "SHOW COMBO STRING"), nullptr, nullptr, 0); }
void GoFrameBar() { QueueMenuNav(MenuPane::Display, RowIndex(MenuPane::Display, "SHOW FRAME BAR"), nullptr, nullptr, 0); }
void GoValues() { QueueMenuNav(MenuPane::Values, RowIndex(MenuPane::Values, "PLAYER VALUES"), nullptr, nullptr, 0); }
void GoDefense() { QueueMenuNav(MenuPane::Opponent, RowIndex(MenuPane::Opponent, "DUMMY AUTO-BLOCK"), nullptr, nullptr, 0); }
void GoMovement() { QueueMenuNav(MenuPane::Opponent, RowIndex(MenuPane::Opponent, "AUTO-AIRTECH"), nullptr, nullptr, 0); }
void GoTriggers() { QueueMenuNav(MenuPane::Triggers, RowIndex(MenuPane::Triggers, "TRIGGER"), nullptr, nullptr, 0); }
void GoHotkeys() {
    QueueMenuNav(MenuPane::SettingsHotkeys, RowIndex(MenuPane::SettingsHotkeys, "GAMEPLAY"),
                 BuildHotkeysGameplayRows, "GAMEPLAY HOTKEYS", 1);
}

void SeeReset() { QueueMenuNav(MenuPane::HelpGuide, 0, HelpPage_ResetRetry, "RESET AND RETRY", 0); }
void SeeBlock() { QueueMenuNav(MenuPane::HelpGuide, 0, HelpPage_BlockString, "BLOCK A STRING", 0); }
void SeeGap() { QueueMenuNav(MenuPane::HelpGuide, 0, HelpPage_FindGap, "FIND A GAP", 0); }
void SeeMove() { QueueMenuNav(MenuPane::HelpGuide, 0, HelpPage_MoveDummy, "MOVE THE DUMMY", 0); }
void SeeStats() { QueueMenuNav(MenuPane::HelpResources, 0, HelpPage_ComboStats, "COMBO STATISTICS", 0); }
void SeeString() { QueueMenuNav(MenuPane::HelpResources, 0, HelpPage_ComboString, "COMBO STRING", 0); }
void SeeNumbers() { QueueMenuNav(MenuPane::HelpResources, 0, HelpPage_FrameBarNumbers, "FRAME BAR: NUMBERS", 0); }

const char kComboLine[] = "{input:2A} > {input:2B} > {input:236C}(3) > ({input:2C})";

void DrawComboLine(ImDrawList* dl, float x, float y, float w, float h) {
    void* dev = Device();
    ImFont* font = Layout::BodyFont();
    if (!dev || !font) return;
    const float s = HelpFig::Unit(w);
    const float maxW = w - 28.0f * s;
    const float tx = Scale::Snap(x + 14.0f * s), ty = Scale::Snap(y + 18.0f * s);
    const auto size = ::Mission::Render::MeasureRichText(dev, font, font->FontSize, kComboLine, maxW);
    dl->AddRectFilled(ImVec2(tx - 6.0f * s, ty - 3.0f * s), ImVec2(tx + size.width + 6.0f * s, ty + size.height + 3.0f * s),
                      IM_COL32(0, 0, 0, 165), 3.0f * s);
    ::Mission::Render::DrawRichText(dev, dl, font, font->FontSize, tx, ty, IM_COL32(245, 245, 245, 255), kComboLine, maxW);
    static const char* const kMarks[3][2] = {
        {"{input:2A} > {input:2B}", "{input:2B}"},
        {"{input:2A} > {input:2B} > {input:236C}(3)", "(3)"},
        {kComboLine, "({input:2C})"},
    };
    for (int i = 0; i < 3; ++i) {
        const float cx = tx + RichWidth(dev, font, kMarks[i][0], maxW) - RichWidth(dev, font, kMarks[i][1], maxW) * 0.5f;
        HelpFig::DrawMarker(dl, i + 1, cx, y + 2.0f * s);
    }
}

void DrawPositions(ImDrawList* dl, float x, float y, float w, float h) {
    const float s = HelpFig::Unit(w);
    static const float kP[5][2] = {{30, 52}, {38, 56}, {3, 13}, {79, 89}, {24, 68}};
    const float floorY = Scale::Snap(y + 56.0f * s);
    for (int i = 0; i < 5; ++i) {
        const float px = x + i * 112.0f * s;
        dl->AddRectFilled(ImVec2(Scale::Snap(px), floorY), ImVec2(Scale::Snap(px + 100.0f * s), floorY + 1.0f), Theme::kRuleDim);
        for (float wx : {px, px + 100.0f * s - 1.0f})
            dl->AddRectFilled(ImVec2(Scale::Snap(wx), Scale::Snap(floorY - 16.0f * s)), ImVec2(Scale::Snap(wx) + 1.0f, floorY), Theme::kRuleDim);
        for (int p = 0; p < 2; ++p) {
            const ImVec2 a(Scale::Snap(px + kP[i][p] * s), Scale::Snap(floorY - 20.0f * s));
            const ImVec2 b(Scale::Snap(px + (kP[i][p] + 8.0f) * s), floorY);
            const ImU32 col = p == 0 ? Theme::kTextActive : Theme::kTextInactive;
            if (i == 0) dl->AddRect(a, b, col);
            else dl->AddRectFilled(a, b, col);
        }
        HelpFig::DrawMarker(dl, i + 1, px + 50.0f * s, y + 4.0f * s);
    }
}

float GaugesHeight() {
    const Scale::Metrics& m = Scale::Get();
    return 3.0f * m.rowHeight / m.layoutScale + 4.0f;
}

void DrawGauges(ImDrawList* dl, float x, float y, float w, float h) {
    const Scale::Metrics& m = Scale::Get();
    ImFont* font = Layout::BodyFont();
    const float px = font ? font->FontSize : 13.0f;
    const float valueW = Layout::MeasureTextW(font, px, "9999") + 2.0f * (Layout::MeasureTextW(font, px, "<") + 8.0f);
    const float left = Scale::Snap(x + w - m.rowPadX - valueW - 10.0f - HudGauge::Size(HudGauge::Kind::Hp).x);
    static const char* const kLabels[3] = {"HP", "METER", "RF"};
    for (int i = 0; i < 3; ++i) {
        const HudGauge::Kind kind = static_cast<HudGauge::Kind>(i);
        const double value = i == 0 ? 7500.0 : i == 1 ? HudGauge::Max(kind) * 2.0 / 3.0 : HudGauge::Max(kind) * 0.5;
        char text[16];
        _snprintf_s(text, sizeof(text), _TRUNCATE, "%.0f", value);
        const float ry = Scale::Snap(y + 2.0f + i * m.rowHeight);
        Layout::DrawRowNumber(dl, x, ry, w, kLabels[i], text, false, false);
        HudGauge::Draw(dl, kind, left, Scale::Snap(ry + (m.rowHeight - HudGauge::Size(kind).y) * 0.5f),
                       value, false, false, false);
    }
}

void DrawBlockStrips(ImDrawList* dl, float x, float y, float w, float h) {
    const float s = HelpFig::Unit(w);
    ImFont* font = Layout::BodyFont();
    const float px = font ? font->FontSize : 11.0f;
    static const char* const kModes[4] = {"OFF", "ALL", "FIRST HIT", "AFTER HIT"};
    static const char kHits[4][4] = {"HHH", "GGG", "GHH", "HGG"};
    for (int r = 0; r < 4; ++r) {
        const float ry = y + (4.0f + r * 19.0f) * s;
        Layout::DrawString(dl, font, px, Scale::Snap(x + 10.0f * s), Scale::Snap(ry + (14.0f * s - px) * 0.5f),
                           Theme::kTextInactive, kModes[r]);
        float cx = x + 120.0f * s;
        for (int hit = 0; hit < 3; ++hit) {
            const uint32_t col = HelpFig::KindColor(kHits[r][hit] == 'G' ? M::Kind::GuardStun : M::Kind::HitStun);
            for (int c = 0; c < 8; ++c) {
                if (hit == 2 && c >= 6) break;
                const uint32_t cell = c < 6 ? col : HelpFig::KindColor(M::Kind::Free);
                dl->AddRectFilled(ImVec2(Scale::Snap(cx), Scale::Snap(ry)), ImVec2(Scale::Snap(cx + 9.0f * s), Scale::Snap(ry + 14.0f * s)), cell);
                cx += 10.0f * s;
            }
        }
    }
}

void DrawDirs(ImDrawList* dl, float x, float y, float w, float h) {
    void* dev = Device();
    ImFont* font = Layout::BodyFont();
    if (!dev || !font) return;
    const float s = HelpFig::Unit(w);
    static const char* const kGroups[2] = {"{dir:4} {dir:6}", "{dir:7} {dir:8} {dir:9}"};
    float tx = Scale::Snap(x + 14.0f * s);
    for (int i = 0; i < 2; ++i) {
        const float gw = RichWidth(dev, font, kGroups[i], w);
        ::Mission::Render::DrawRichText(dev, dl, font, font->FontSize, tx, Scale::Snap(y + 18.0f * s),
                                        Theme::kTextActive, kGroups[i], w);
        HelpFig::DrawMarker(dl, i + 1, tx + gw * 0.5f, y + 2.0f * s);
        tx = Scale::Snap(tx + gw + 60.0f * s);
    }
}

const M::View& GapView() {
    static const M::View view = [] {
        M::View v = M::FromPattern("FFFFFFFFSSSSAARRRRRRSSSAARRRRRRRRRFFFFFFFFFF",
                                   "FFFFFFFFFFFFGGGGGGGGFFFGGGGGGGGGGGFFFFFFFFFF");
        v.number.shown = true;
        v.number.gap = true;
        v.number.gapTicks = 9;
        return v;
    }();
    return view;
}

void DrawGap(ImDrawList* dl, float x, float y, float w, float h) {
    static const HelpFig::Mark kMarks[] = {{21, true, 1}};
    const M::View& view = GapView();
    HelpFig::DrawFrameBar(dl, x, y, w, h, view, kMarks, 1, 0, nullptr, nullptr);
    ImFont* font = Layout::BodyFont();
    const float sf = 2.0f * HelpFig::Unit(w);
    const float ox = x + (w - view.count * M::kPitch * sf) * 0.5f - M::kBarX * sf;
    const float oy = y + h * 0.5f - (M::kRowPitch + M::kCellH) * sf * 0.5f - M::kBarY * sf;
    const float markH = font ? font->FontSize : 11.0f;
    HelpFig::DrawMarker(dl, 2, ox + 294.0f * sf, oy + (M::kTextY + M::kTextH * 0.5f) * sf - markH * 0.5f);
}

const M::View& TriggerView() {
    static const M::View view = [] {
        M::View v = M::FromPattern("FFSSSAARRRRRRRRFFFFFFFFFFFFFFFFFFFFFFFFFFFFF",
                                   "FFFFFFHHHHHHHHHHHHHHFFFSSSSAARRRRRRFFFFFFFFF");
        v.cells[20].seam = true;
        return v;
    }();
    return view;
}

void DrawTrigger(ImDrawList* dl, float x, float y, float w, float h) {
    static const HelpFig::Mark kMarks[] = {{19, true, 1}, {21, true, 2}, {23, true, 3}};
    HelpFig::DrawFrameBar(dl, x, y, w, h, TriggerView(), kMarks, 3, 0, nullptr, nullptr);
}

Row* LabCombo(int& count) {
    static const char* const kCaption = "Do the combo, then read what landed and how much it did.";
    static Row s_rows[24];
    int n = 0;
    s_rows[n++] = Header("LAB A COMBO");
    s_rows[n++] = Custom(44.0f, DrawComboLine);
    s_rows[n++] = Info(kCaption);
    s_rows[n++] = Info("1  Each move of the combo, in order, as its input.");
    s_rows[n++] = Info("2  (3) after a move: it hit 3 times.");
    s_rows[n++] = Info("3  A move in brackets missed.");
    s_rows[n++] = Info("ENABLE OVERLAY shows the damage. SHOW COMBO STRING shows the moves.");
    s_rows[n++] = PreviewRow<kLabStats>();
    s_rows[n++] = PreviewRow<kLabString>();
    s_rows[n++] = Go("MAIN > DISPLAY", GoComboDisplay, kCaption);
    s_rows[n++] = Info("Steps: 1. Save the position. 2. Turn on CONTINUOUS RECOVERY. 3. Do the combo. 4. TELEPORT and repeat.");
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("DISPLAY TIME and SUMMARY TIME are one setting.");
    s_rows[n++] = Info("COMBO STRING works on its own. COMBO STATISTICS can stay off.");
    s_rows[n++] = See("COMBO STATISTICS", SeeStats);
    s_rows[n++] = See("COMBO STRING", SeeString);
    s_rows[n++] = See("RESET AND RETRY", SeeReset);
    count = n;
    return s_rows;
}

Row* ResetRetry(int& count) {
    static const char* const kCaption = "Put both fighters back in place without leaving the match.";
    static Row s_rows[24];
    int n = 0;
    s_rows[n++] = Header("RESET AND RETRY");
    s_rows[n++] = Custom(60.0f, DrawPositions);
    s_rows[n++] = Info(kCaption);
    s_rows[n++] = PreviewRow<kResetKeys>();
    s_rows[n++] = Info("1  Tap TELEPORT: back to the spot SAVE POSITION stored.");
    s_rows[n++] = Info("2  TELEPORT + Down: both fighters to the center.");
    s_rows[n++] = Info("3  TELEPORT + Left: left corner.  4  TELEPORT + Right: right corner.");
    s_rows[n++] = Info("5  TELEPORT + Down + A: round start spacing.");
    s_rows[n++] = Info("TELEPORT + D, or the controller swap button, swaps sides. On a pad hold the direction, then press TELEPORT.");
    s_rows[n++] = Go("SETTINGS > HOTKEYS", GoHotkeys, kCaption);
    s_rows[n++] = Header("WHOLE MATCH");
    s_rows[n++] = Info("A Practice snapshot saves the whole match through EfzRevival, not just positions.");
    s_rows[n++] = PreviewRow<kResetSnapshot>();
    s_rows[n++] = Info("There is one snapshot. Saving again replaces it.");
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("Snapshots work only in a Practice match on a supported EfzRevival.");
    count = n;
    return s_rows;
}

Row* SetValues(int& count) {
    static const char* const kCaption = "Give each side the life and resources your drill needs.";
    static Row s_rows[24];
    int n = 0;
    s_rows[n++] = Header("SET HP, METER, RF");
    s_rows[n++] = Custom(GaugesHeight(), DrawGauges);
    s_rows[n++] = Info(kCaption);
    s_rows[n++] = Info("PLAYER VALUES sets each number. PRESETS set HP, meter and RF in one step.");
    s_rows[n++] = PreviewRow<kValPlayer>();
    s_rows[n++] = Info("FREEZE RF holds a side's RF where it is. COLOR picks red or blue.");
    s_rows[n++] = PreviewRow<kValFreeze>();
    s_rows[n++] = Info("CONTINUOUS RECOVERY refills chosen values each time a side returns to neutral.");
    s_rows[n++] = PreviewRow<kValCr>();
    s_rows[n++] = Info("F4 and F5 are the game's own refills. Set them under VANILLA REGENERATION.");
    s_rows[n++] = PreviewRow<kValVanilla>();
    s_rows[n++] = Go("MAIN > VALUES", GoValues, kCaption);
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("While F4, F5 or CONTINUOUS RECOVERY runs, HP, meter, RF and IC are locked in PLAYER VALUES.");
    s_rows[n++] = Info("F4 is locked while F5 is on.");
    s_rows[n++] = Info("Under Settings > General > Recovery, CONTINUOUS RECOVERY can wait until both sides are neutral.");
    s_rows[n++] = PreviewRow<kValCrNeutral>();
    count = n;
    return s_rows;
}

Row* BlockString(int& count) {
    static const char* const kCaption = "Yellow is a blocked hit, orange a hit that landed.";
    static Row s_rows[24];
    int n = 0;
    s_rows[n++] = Header("BLOCK A STRING");
    s_rows[n++] = Custom(80.0f, DrawBlockStrips);
    s_rows[n++] = Info(kCaption);
    s_rows[n++] = Info("DUMMY AUTO-BLOCK picks which hits of a string the dummy blocks.");
    s_rows[n++] = PreviewRow<kBlockDefense>();
    s_rows[n++] = Info("ADAPTIVE STANCE stands against air attacks and overheads, crouches against the rest.");
    s_rows[n++] = Info("RANDOM BLOCK lets some hits through, for hit confirm practice.");
    s_rows[n++] = Info("ALWAYS RECOIL GUARD turns every allowed block into RG. RANDOM RECOIL GUARD does some.");
    s_rows[n++] = Info("COUNTER RG makes the dummy RG back after you RG.");
    s_rows[n++] = Go("MAIN > OPPONENT", GoDefense, kCaption);
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("RANDOM BLOCK, ALWAYS and RANDOM RECOIL GUARD switch each other off. COUNTER RG locks while ALWAYS is on.");
    s_rows[n++] = Info("DUMMY STANCE is locked while ADAPTIVE STANCE and DUMMY AUTO-BLOCK are both on.");
    s_rows[n++] = Info("FIRST HIT and AFTER HIT start over once the dummy is hit or stays neutral this long:");
    s_rows[n++] = PreviewRow<kBlockTimeout>();
    s_rows[n++] = See("FIND A GAP", SeeGap);
    count = n;
    return s_rows;
}

Row* MoveDummy(int& count) {
    static const char* const kCaption = "Directions as seen from a fighter facing right.";
    static Row s_rows[24];
    int n = 0;
    s_rows[n++] = Header("MOVE THE DUMMY");
    s_rows[n++] = Custom(44.0f, DrawDirs);
    s_rows[n++] = Info(kCaption);
    s_rows[n++] = Info("1  AUTO-AIRTECH: FORWARD or BACK techs that way. OFF turns it off.");
    s_rows[n++] = Info("AIRTECH DELAY waits that many frames, for late techs.");
    s_rows[n++] = PreviewRow<kDummyAirtech>();
    s_rows[n++] = Info("2  AUTO-JUMP makes P1, P2 or both jump back, straight up or forward whenever they can.");
    s_rows[n++] = PreviewRow<kDummyJump>();
    s_rows[n++] = Go("MAIN > OPPONENT", GoMovement, kCaption);
    s_rows[n++] = Info("ENABLE P2 CONTROL lets you play P2. The game's F6 and F7 keys stop while it is on.");
    s_rows[n++] = PreviewRow<kDummyP2>();
    s_rows[n++] = Info("SWITCH PLAYERS moves your controls to the other side.");
    s_rows[n++] = PreviewRow<kDummySwitch>();
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("FINAL MEMORY AT ANY HP removes the HP rule for Final Memory.");
    s_rows[n++] = PreviewRow<kDummyFm>();
    count = n;
    return s_rows;
}

Row* FindGap(int& count) {
    static const char* const kCaption = "Block your string on the dummy and look for free cells between the yellow.";
    static Row s_rows[24];
    int n = 0;
    s_rows[n++] = Header("FIND A GAP");
    s_rows[n++] = Custom(104.0f, DrawGap);
    s_rows[n++] = Info(kCaption);
    s_rows[n++] = Info("1  Grey cells inside the yellow: the defender was free. That is a hole in your string.");
    s_rows[n++] = Info("2  Gap shows how many frames the hole lasted.");
    s_rows[n++] = Info("Steps: 1. Set DUMMY AUTO-BLOCK to ALL. 2. Turn on SHOW FRAME BAR. 3. Do the string and read the bar.");
    s_rows[n++] = PreviewRow<kGapBlock>();
    s_rows[n++] = PreviewRow<kGapBar>();
    s_rows[n++] = Go("MAIN > DISPLAY", GoFrameBar, kCaption);
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("A true blockstring shows no grey between the yellow.");
    s_rows[n++] = Info("The FRAME ADVANTAGE OVERLAY shows a yellow Gap too.");
    s_rows[n++] = Info("A frame is one of 64 drawn frames a second, with 3 logic steps, so a Gap can read 2.33 or 2.66.");
    s_rows[n++] = See("FRAME BAR: NUMBERS", SeeNumbers);
    s_rows[n++] = See("BLOCK A STRING", SeeBlock);
    count = n;
    return s_rows;
}

Row* Reversal(int& count) {
    static const char* const kCaption = "Make the dummy answer your setup the same way every time.";
    static Row s_rows[24];
    int n = 0;
    s_rows[n++] = Header("PRACTICE A REVERSAL");
    s_rows[n++] = Custom(104.0f, DrawTrigger);
    s_rows[n++] = Info(kCaption);
    s_rows[n++] = Info("1  The TRIGGER fires: ON WAKEUP, AFTER BLOCK, AFTER HITSTUN, AFTER AIRTECH or ON RECOIL GUARD.");
    s_rows[n++] = Info("2  DELAY: frames it waits first.  3  The ACTION starts.");
    s_rows[n++] = PreviewRow<kRevTrigger>();
    s_rows[n++] = Go("AUTO > TRIGGERS", GoTriggers, kCaption);
    s_rows[n++] = Info("MACRO SLOT plays a recording. RANDOM POOL picks from the moves ticked in ACTION POOL.");
    s_rows[n++] = Info("AFTER MOVE adds an IC once the move connects, or uses the move's FIC window.");
    s_rows[n++] = Info("RANDOMIZE TRIGGERS skips each trigger half the time, to test if your setup is safe.");
    s_rows[n++] = PreviewRow<kRevGlobal>();
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("Wakeup actions aim for the last wakeup frame. Use PRE-BUFFER WAKEUP when the action is a macro.");
    s_rows[n++] = Info("AFTER AIRTECH needs AUTO-AIRTECH on.");
    s_rows[n++] = Info("Actions run on the side you are not playing, P2 by default.");
    s_rows[n++] = See("MOVE THE DUMMY", SeeMove);
    count = n;
    return s_rows;
}

}

Row* HelpPage_LabCombo(int& count) { return HelpTaskPagesA::LabCombo(count); }
Row* HelpPage_ResetRetry(int& count) { return HelpTaskPagesA::ResetRetry(count); }
Row* HelpPage_SetValues(int& count) { return HelpTaskPagesA::SetValues(count); }
Row* HelpPage_BlockString(int& count) { return HelpTaskPagesA::BlockString(count); }
Row* HelpPage_MoveDummy(int& count) { return HelpTaskPagesA::MoveDummy(count); }
Row* HelpPage_FindGap(int& count) { return HelpTaskPagesA::FindGap(count); }
Row* HelpPage_Reversal(int& count) { return HelpTaskPagesA::Reversal(count); }
