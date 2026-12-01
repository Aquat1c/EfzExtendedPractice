void AddIkumiRows(Row* rows, int& n, DisplayData& d, int player);
void AddMisuzuRows(Row* rows, int& n, DisplayData& d, int player);
void AddMishioRows(Row* rows, int& n, DisplayData& d, int player);
void AddAkikoRows(Row* rows, int& n, DisplayData& d, int player);
void AddNayukiRows(Row* rows, int& n, DisplayData& d, int player);
void AddNeyukiRows(Row* rows, int& n, DisplayData& d, int player);
void AddKanoRows(Row* rows, int& n, DisplayData& d, int player);
void AddRumiRows(Row* rows, int& n, DisplayData& d, int player);
void AddDoppelRows(Row* rows, int& n, DisplayData& d, int player);
void AddSayuriRows(Row* rows, int& n, DisplayData& d, int player);
void AddMioRows(Row* rows, int& n, DisplayData& d, int player);
void AddMaiRows(Row* rows, int& n, DisplayData& d, int player);
void AddMinagiRows(Row* rows, int& n, DisplayData& d, int player);
void AddNagamoriRows(Row* rows, int& n, DisplayData& d, int player);

namespace HelpTaskPagesB {

namespace M = FrameBar::Model;

const char* ValOpen() { return "OPEN"; }

constexpr int kPalettePane = 14;

struct GoTarget { int pane; const char* label; int subFocus; };
enum GoId { GoMacros, GoSerialized, GoFramestep, GoChars, GoPalette, GoHotswap, GoHotkeys, GoRecovery, GoRuntime };
const GoTarget kGo[] = {
    {MenuPane::Macros, nullptr, 0},
    {MenuPane::Macros, "SERIALIZED MACRO", 2},
    {MenuPane::Options, "ENABLE FRAMESTEP", 0},
    {MenuPane::Chars, nullptr, 0},
    {kPalettePane, nullptr, 0},
    {MenuPane::Options, "HOTSWAP", 2},
    {MenuPane::SettingsHotkeys, nullptr, 0},
    {MenuPane::SettingsGeneral, "RECOVERY", 1},
    {MenuPane::SettingsDebug, "INPUT / RUNTIME", 10},
};

template <int I>
void GoTo() {
    const GoTarget& g = kGo[I];
    MenuNavigationRequest req{};
    req.pane = g.pane;
    RowListBuilder builder = PaneRowBuilder(g.pane);
    int n = 0;
    Row* rows = (builder && g.label) ? builder(n) : nullptr;
    for (int i = 0; i < n; ++i) {
        if (!rows[i].label || std::strcmp(rows[i].label, g.label) != 0) continue;
        req.focusRow = i;
        if (rows[i].submenuBuilder) {
            req.submenuBuilder = rows[i].submenuBuilder;
            req.submenuTitle = rows[i].submenuTitle;
            req.submenuFocusRow = g.subFocus;
        }
        break;
    }
    RequestMenuNavigation(req);
}

template <int I>
Row GoRow(const char* label, bool (*disabled)() = nullptr) { return Action(label, GoTo<I>, ValOpen, disabled); }

enum NoteId {
    NAkiko, NDoppel, NDoppelStage, NIkumi, NKano, NMai, NMinagi, NMio, NMishio, NMisuzu, NMizuka,
    NNayukiAsleep, NNayukiAwake, NRumi, NSayuri, NSayuriCutter, NShiori, NoteCount
};

enum PreviewId {
    PvMacros, PvSerialized, PvFramestep, PvStepKeys, PvChars, PvHotswap, PvMenuExit,
    PvGameplayKeys, PvController, PvRecovery, PvRuntime, PvNote0, PreviewCount = PvNote0 + NoteCount
};

struct Preview { Row rows[16]; int count; int focus; };
Preview g_previews[PreviewCount];

template <int I>
void DrawPreviewSlot(ImDrawList* dl, float x, float y, float w, float h) {
    const Preview& p = g_previews[I];
    HelpFig::DrawPreview(dl, x, y, w, h, p.rows, p.count, p.focus);
}

template <int I>
bool PreviewEmpty() { return g_previews[I].count == 0; }

template <int I>
Row PreviewRow() {
    const Preview& p = g_previews[I];
    return Custom(HelpFig::PreviewHeight(p.rows, p.count), DrawPreviewSlot<I>, HelpFig::HideMirror);
}

template <int I>
Row MenuPreview(int pane, const char* const* path, int depth, const char* first, int rows, int focus) {
    int n = 0;
    const Row* src = HelpFig::FindRows(pane, path, depth, first, rows, n);
    Preview& p = g_previews[I];
    p.count = 0;
    p.focus = focus;
    for (int i = 0; src && i < n && p.count < 16; ++i) p.rows[p.count++] = src[i];
    return PreviewRow<I>();
}

const char* const kPathSerialized[] = {"SERIALIZED MACRO"};
const char* const kPathMenuControl[] = {"MENU CONTROL"};
const char* const kPathHotswap[] = {"HOTSWAP"};
const char* const kPathGameplayKeys[] = {"GAMEPLAY"};
const char* const kPathController[] = {"CONTROLLER"};
const char* const kPathRecovery[] = {"RECOVERY"};
const char* const kPathRuntime[] = {"INPUT / RUNTIME"};

void Expand(const char* runs, char* out, int cap) {
    int o = 0;
    while (*runs) {
        const char c = *runs++;
        int k = 0;
        while (*runs >= '0' && *runs <= '9') k = k * 10 + (*runs++ - '0');
        for (k = k ? k : 1; k > 0 && o < cap - 1; --k) out[o++] = c;
    }
    out[o] = 0;
}

const M::View& StepFrameView() {
    static const M::View view = [] {
        char p1[64], p2[64];
        Expand("F16S6A3R12F8", p1, 64);
        Expand("F22G17F6", p2, 64);
        M::View v = M::FromPattern(p1, p2);
        v.number.shown = true;
        v.number.contact = 7;
        return v;
    }();
    return view;
}

const M::View& StepTickView() {
    static const M::View view = [] {
        char p1[64], p2[64];
        Expand("R21F24", p1, 64);
        Expand("G28F17", p2, 64);
        M::View v = M::FromPattern(p1, p2);
        v.perFrame = false;
        for (int i = 0; i < v.count; ++i) {
            v.cells[i].ticks = 1;
            for (int r = 0; r < 2; ++r) v.cells[i].units[r] = v.cells[i].frozen[r] ? 0 : 1;
        }
        return v;
    }();
    return view;
}

void DrawStepFrames(ImDrawList* dl, float x, float y, float w, float h) {
    static const HelpFig::Mark kMarks[] = {{44, false, 1}};
    HelpFig::DrawFrameBar(dl, x, y, w, h, StepFrameView(), kMarks, 1, 1, nullptr, nullptr);
}

void DrawStepTicks(ImDrawList* dl, float x, float y, float w, float h) {
    static const HelpFig::Mark kMarks[] = {{44, false, 2}};
    HelpFig::DrawFrameBar(dl, x, y, w, h, StepTickView(), kMarks, 1, 1, nullptr, nullptr);
}

void DrawCutter(ImDrawList* dl, float x, float y, float w, float h) {
    static const M::View view = M::FromPattern("FFAARRRRRRRRRRRRRRRRRRFF", "FFggGGGGGGSSSSAARRRRRRFF");
    static const HelpFig::Mark kMarks[] = {{4, true, 1}, {7, true, 2}, {10, true, 3}};
    HelpFig::DrawFrameBar(dl, x, y, w, h, view, kMarks, 3, 2, nullptr, nullptr);
}

ImVec2 Px(float x, float y) { return ImVec2(Scale::Snap(x), Scale::Snap(y)); }

void DrawRamp(ImDrawList* dl, float x, float y, float w, float) {
    const float s = HelpFig::Unit(w);
    for (int i = 0; i < 8; ++i) {
        const float t = i / 7.0f;
        const ImU32 col = IM_COL32(int(60 + 190 * t), int(40 + 170 * t), int(40 + 160 * t), 255);
        const float x0 = x + (20.0f + 28.0f * i) * s, y0 = y + 16.0f * s;
        dl->AddRectFilled(Px(x0, y0), Px(x0 + 24.0f * s, y0 + 24.0f * s), col);
        if (i == 5) dl->AddRect(Px(x0, y0), Px(x0 + 24.0f * s, y0 + 24.0f * s), Theme::kTextActive);
        const int mark = i == 0 ? 1 : i == 3 ? 2 : i == 5 ? 3 : 0;
        if (mark) HelpFig::DrawMarker(dl, mark, x0 + 12.0f * s, y);
    }
}

void DrawDoppelStages(ImDrawList* dl, float x, float y, float w, float) {
    const float s = HelpFig::Unit(w);
    const float kX[3] = {20.0f, 214.0f, 408.0f};
    for (int i = 0; i < 3; ++i) {
        const float x0 = x + kX[i] * s;
        dl->AddRectFilled(Px(x0, y + 16.0f * s), Px(x0 + 120.0f * s, y + 26.0f * s), Theme::kTextInactive);
        HelpFig::DrawMarker(dl, i + 1, x0 + 60.0f * s, y);
        if (i > 0) {
            dl->AddRectFilled(Px(x0, y + 32.0f * s), Px(x0 + 56.0f * s, y + 36.0f * s), Theme::kTextInactive);
            dl->AddRectFilled(Px(x0 + 64.0f * s, y + 32.0f * s), Px(x0 + 120.0f * s, y + 36.0f * s), Theme::kTextInactive);
        }
        if (i < 2) {
            const float a = x0 + 128.0f * s, b = x + kX[i + 1] * s - 8.0f * s, my = y + 21.0f * s;
            dl->AddLine(Px(a, my), Px(b, my), Theme::kTextInactive, 1.0f);
            dl->AddTriangleFilled(ImVec2(b, my), ImVec2(b - 5.0f * s, my - 3.0f * s), ImVec2(b - 5.0f * s, my + 3.0f * s),
                                  Theme::kTextInactive);
        }
    }
}

using AddRowsFn = void (*)(Row* rows, int& n, DisplayData& d, int player);

void AddIkumi(Row* rows, int& n, DisplayData& d, int player) {
    AddIkumiRows(rows, n, d, player);
    rows[n++] = Toggle("INFINITE IKUMI BLOOD", &g_mirrorInfiniteBlood);
}
void AddMisuzu(Row* rows, int& n, DisplayData& d, int player) {
    AddMisuzuRows(rows, n, d, player);
    rows[n++] = Toggle("INFINITE MISUZU FEATHER", &g_mirrorInfiniteFeather);
}
void AddMishio(Row* rows, int& n, DisplayData& d, int player) {
    AddMishioRows(rows, n, d, player);
    rows[n++] = Toggle("LOCK MISHIO ELEMENT", &g_mirrorInfiniteElement);
    rows[n++] = Toggle("INFINITE MISHIO AWAKEN", &g_mirrorInfiniteAwakened);
}
void AddMizuka(Row* rows, int& n, DisplayData& d, int player) {
    AddNagamoriRows(rows, n, d, player);
    auto& s = MutableSettings();
    rows[n++] = Toggle("NOTE TRIGGER RANGES", &s.collisionDisplayNagamoriRanges);
    rows[n++] = Toggle("AFFECTED NOTES", &s.collisionDisplayNagamoriAffected);
}
void AddShiori(Row* rows, int& n, DisplayData&, int) {
    rows[n++] = Toggle("INFINITE SHIORI SHIELD", &g_mirrorInfiniteShioriShield);
}

using FigureFn = void (*)(ImDrawList* dl, float x, float y, float w, float h);

struct Note {
    int charId;
    const char* name;
    RowListBuilder page;
    bool child;
    AddRowsFn add;
    bool liveOnly;
    FigureFn figure;
    float figH;
    const char* subLabel;
    RowListBuilder sub;
    const char* lines[7];
};

template <int I> Row* NotePage(int& count);

const Note kNotes[NoteCount] = {
    {CHAR_ID_AKIKO, "AKIKO", NotePage<NAkiko>, false, AddAkikoRows, false, nullptr, 0.0f, nullptr, nullptr, {
        "BULLET CYCLE picks her next bullets. FREEZE CYCLE holds the cycle in place.",
        "SHOW CLEAN HIT reports if her 623 last hit was clean. TIME-SLOW TRIGGER is a readout.",
        "INFINITE TIMESLOW stops her time slow from winding down.",
        "FREEZE CURSE TIMER holds the curse at its level once it lands.",
        "Curse A: no dashes. B: no specials or supers. C: no jumps.",
        "Turning either off lets the timer run again. A new round clears both."}},
    {CHAR_ID_EXNANASE, "DOPPEL", NotePage<NDoppel>, false, AddDoppelRows, false, nullptr, 0.0f,
     "DOPPEL: TECH STAGE", NotePage<NDoppelStage>, {
        "ENLIGHTENED puts her in her Final Memory state.",
        "FOLLOW-UP TECH decides if the opponent escapes after her command throw.",
        "OFF: the opponent's own input decides. NEVER: the chosen stages always connect.",
        "TECH B escapes the B follow-ups. TECH C escapes the A follow-ups.",
        "ALWAYS escapes whichever one she goes for. RANDOM picks B or C each time.",
        "This is the only throw in EFZ that can be escaped."}},
    {CHAR_ID_EXNANASE, "DOPPEL: TECH STAGE", NotePage<NDoppelStage>, true, nullptr, false, DrawDoppelStages, 40.0f,
     nullptr, nullptr, {
        "TECH STAGE picks where the escape is allowed.",
        "1  The grab's follow-ups.",
        "2  The follow-ups after Maiden Crash.",
        "3  The follow-ups after the two moves that come from Maiden Crash.",
        "The grab and the automatic follow-up can never be escaped.",
        "If the opponent inputs the escape first, their choice wins."}},
    {CHAR_ID_IKUMI, "IKUMI", NotePage<NIkumi>, false, AddIkumi, false, nullptr, 0.0f, nullptr, nullptr, {
        "BLOOD STOCK, GENOCIDE TIMER and LEVEL GAUGE set her resources.",
        "INFINITE IKUMI BLOOD keeps her stock full for the whole match."}},
    {CHAR_ID_KANO, "KANO", NotePage<NKano>, false, AddKanoRows, false, nullptr, 0.0f, nullptr, nullptr, {
        "MAGIC sets her stored magic. LOCK MAGIC keeps it from being spent."}},
    {CHAR_ID_MAI, "MAI", NotePage<NMai>, false, AddMaiRows, false, nullptr, 0.0f, nullptr, nullptr, {
        "STATUS sets Inactive, Active Ghost, Unsummon, Charging or Awakening.",
        "GHOST TIME, CHARGE TIMER and AWAKEN TIMER set each length. The INFINITE rows hold them.",
        "NO CHARGE COOLDOWN finishes a charge at once.",
        "FORCE SUMMON and FORCE DESPAWN call or remove the ghost.",
        "AGGRESSIVE SUMMON lets FORCE SUMMON work during Unsummon.",
        "GHOST TARGET X / Y with APPLY GHOST POSITION places the ghost."}},
    {CHAR_ID_MINAGI, "MINAGI", NotePage<NMinagi>, false, AddMinagiRows, false, nullptr, 0.0f, nullptr, nullptr, {
        "ALWAYS READIED keeps Michiru ready.",
        "MICHIRU TARGET X / Y with APPLY MICHIRU POSITION places her."}},
    {CHAR_ID_MIO, "MIO", NotePage<NMio>, false, AddMioRows, false, nullptr, 0.0f, nullptr, nullptr, {
        "STANCE picks Short or Long. LOCK STANCE keeps her in it."}},
    {CHAR_ID_MISHIO, "MISHIO", NotePage<NMishio>, false, AddMishio, false, nullptr, 0.0f, nullptr, nullptr, {
        "ELEMENT picks her element. AWAKEN TIMER sets how long awakening lasts.",
        "LOCK MISHIO ELEMENT and INFINITE MISHIO AWAKEN stop both from changing."}},
    {CHAR_ID_MISUZU, "MISUZU", NotePage<NMisuzu>, false, AddMisuzu, false, nullptr, 0.0f, nullptr, nullptr, {
        "FEATHERS sets her stock. INFINITE MISUZU FEATHER keeps it.",
        "POISON LEVEL 0 is no poison. POISON TIMER counts it down.",
        "INFINITE POISON holds the timer at its maximum."}},
    {CHAR_ID_MIZUKA, "MIZUKA", NotePage<NMizuka>, false, AddMizuka, false, nullptr, 0.0f, nullptr, nullptr, {
        "FREEZE FM TIMER holds her Final Memory once it runs. The opponent stays frozen.",
        "While held, her meter stays at 0 and no new poems appear.",
        "NOTE TRIGGER RANGES draws in orange where her notes can be set off.",
        "AFFECTED NOTES tints a note pale yellow once it has been set off.",
        "Both need MAIN > DISPLAY > DISPLAY OVERLAYS > PROJECTILE INTERACTIONS on."}},
    {CHAR_ID_NAYUKI, "NAYUKI (ASLEEP)", NotePage<NNayukiAsleep>, false, AddNeyukiRows, false, nullptr, 0.0f, nullptr, nullptr, {
        "JAM COUNT sets her stored jams. LOCK JAM COUNT refills it whenever she can act."}},
    {CHAR_ID_NAYUKIB, "NAYUKI (AWAKE)", NotePage<NNayukiAwake>, false, AddNayukiRows, false, nullptr, 0.0f, nullptr, nullptr, {
        "SNOWBUNNY TIMER sets how long the bunnies last. INFINITE SNOW holds it at max."}},
    {CHAR_ID_NANASE, "RUMI", NotePage<NRumi>, false, AddRumiRows, false, nullptr, 0.0f, nullptr, nullptr, {
        "BAREHANDED MODE drops the shinai. INFINITE SHINAI gives it back and wins over it.",
        "KIMCHI ACTIVE, KIMCHI TIMER and INFINITE KIMCHI control her Final Memory state."}},
    {CHAR_ID_SAYURI, "SAYURI", NotePage<NSayuri>, false, AddSayuriRows, true, nullptr, 0.0f,
     "SAYURI: MAGICAL CUTTER", NotePage<NSayuriCutter>, {
        "REMEMBERED MOVE is the attack she countered and now waits for.",
        "When she blocks it standing or crouching, she flashes white. A, B or C then cuts into Magical Cutter.",
        "OFF: her own counter decides. NOTHING: empty, to practice baits.",
        "LAST BLOCKED loads whatever she just blocked. A move picked from the list stays loaded.",
        "The cut needs a fresh press. A button held through the block freeze does nothing."}},
    {CHAR_ID_SAYURI, "SAYURI: MAGICAL CUTTER", NotePage<NSayuriCutter>, true, nullptr, false, DrawCutter, 104.0f,
     nullptr, nullptr, {
        "Let Sayuri cut out of blockstun on her own.",
        "1  The window opens once her block freeze ends.",
        "2  CUTTER DELAY: frames she waits.  3  Magical Cutter starts.",
        "ALWAYS READY opens the window on every standing or crouching block.",
        "AUTO CUTTER presses A for her. It is the only way a CPU Sayuri cuts.",
        "CUTTER DELAY 0 is faster than any reaction. If it outlasts blockstun, nothing comes out.",
        "Air blocks never open it. Akiko's stacked curse closes it."}},
    {CHAR_ID_SHIORI, "SHIORI", NotePage<NShiori>, false, AddShiori, false, nullptr, 0.0f, nullptr, nullptr, {
        "INFINITE SHIORI SHIELD keeps her shield for the whole match. It sits above the player menus."}},
};

template <int I>
bool NoteAbsent() { return !P1Or(kNotes[I].charId); }

int SideOf(int charId) {
    const auto& d = ImGuiGui::guiState.localData;
    return (d.p1CharID != charId && d.p2CharID == charId) ? 2 : 1;
}

template <int I>
Row* NotePage(int& count) {
    static Row s_rows[24];
    const Note& note = kNotes[I];
    int n = 0;
    s_rows[n++] = Header(note.name);
    if (note.figure) s_rows[n++] = Custom(note.figH, note.figure);
    if (note.add) {
        Preview& p = g_previews[PvNote0 + I];
        p.count = 0;
        p.focus = -1;
        if (!note.liveOnly || P1Or(note.charId))
            note.add(p.rows, p.count, ImGuiGui::guiState.localData, SideOf(note.charId));
        s_rows[n++] = PreviewRow<PvNote0 + I>();
    }
    for (const char* line : note.lines)
        if (line) s_rows[n++] = Info(line);
    if (note.sub) s_rows[n++] = Submenu(note.subLabel, note.subLabel, note.sub);
    s_rows[n++] = GoRow<GoChars>("CHARS", NoteAbsent<I>);
    count = n;
    return s_rows;
}

const Note* NoteFor(int charId) {
    for (const Note& note : kNotes)
        if (!note.child && note.charId == charId) return &note;
    return nullptr;
}

}

Row* HelpPage_NoteAkiko(int& count)        { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NAkiko>(count); }
Row* HelpPage_NoteDoppel(int& count)       { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NDoppel>(count); }
Row* HelpPage_NoteDoppelStage(int& count)  { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NDoppelStage>(count); }
Row* HelpPage_NoteIkumi(int& count)        { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NIkumi>(count); }
Row* HelpPage_NoteKano(int& count)         { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NKano>(count); }
Row* HelpPage_NoteMai(int& count)          { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NMai>(count); }
Row* HelpPage_NoteMinagi(int& count)       { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NMinagi>(count); }
Row* HelpPage_NoteMio(int& count)          { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NMio>(count); }
Row* HelpPage_NoteMishio(int& count)       { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NMishio>(count); }
Row* HelpPage_NoteMisuzu(int& count)       { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NMisuzu>(count); }
Row* HelpPage_NoteMizuka(int& count)       { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NMizuka>(count); }
Row* HelpPage_NoteNayukiAsleep(int& count) { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NNayukiAsleep>(count); }
Row* HelpPage_NoteNayukiAwake(int& count)  { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NNayukiAwake>(count); }
Row* HelpPage_NoteRumi(int& count)         { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NRumi>(count); }
Row* HelpPage_NoteSayuri(int& count)       { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NSayuri>(count); }
Row* HelpPage_NoteSayuriCutter(int& count) { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NSayuriCutter>(count); }
Row* HelpPage_NoteShiori(int& count)       { return HelpTaskPagesB::NotePage<HelpTaskPagesB::NShiori>(count); }

Row* HelpPage_WriteMacro(int& count) {
    namespace H = HelpTaskPagesB;
    static Row s_rows[16];
    int n = 0;
    s_rows[n++] = Header("WRITE A MACRO");
    s_rows[n++] = Info("Type inputs as text, one token per frame.");
    s_rows[n++] = H::MenuPreview<H::PvSerialized>(MenuPane::Macros, H::kPathSerialized, 1, "SERIALIZED MACRO", 6, 2);
    s_rows[n++] = H::GoRow<H::GoSerialized>("AUTO > MACROS > SERIALIZED MACRO");
    s_rows[n++] = Info("A direction from 1 to 9 as on a numpad. 5 or N is neutral.");
    s_rows[n++] = Info("Buttons A, B, C, D follow the direction: 6B is forward plus B.");
    s_rows[n++] = Info("5x3 repeats a token: three neutral frames.");
    s_rows[n++] = Info("{3: 6 6 6} puts up to three inputs inside one frame.");
    s_rows[n++] = Info("Write as if P1 faces right. P2 playback flips 4 and 6.");
    s_rows[n++] = Info("EDIT TEXT opens the text. APPLY TO SLOT saves it to the current slot.");
    s_rows[n++] = Spacer();
    s_rows[n++] = Header("EXAMPLE");
    s_rows[n++] = Info("5A 5x3 5B 5x3 5C 6 {3: 6 6 6} 2 {3: 2 2 2} 3 {3: 3 3 3} 5B");
    count = n;
    return s_rows;
}

Row* HelpPage_Record(int& count) {
    namespace H = HelpTaskPagesB;
    static Row s_rows[20];
    int n = 0;
    s_rows[n++] = Header("RECORD THE DUMMY");
    s_rows[n++] = H::MenuPreview<H::PvMacros>(MenuPane::Macros, nullptr, 0, "MACRO CONTROLLER", 8, 5);
    s_rows[n++] = Info("Press MACRO RECORD three times.");
    s_rows[n++] = H::GoRow<H::GoMacros>("AUTO > MACROS");
    s_rows[n++] = Info("1  First press: your controls now move P2. Nothing is recorded yet.");
    s_rows[n++] = Info("2  Second press: recording starts.");
    s_rows[n++] = Info("3  Third press: the recording is saved to the current slot.");
    s_rows[n++] = Info(g_helpMacroRecord);
    s_rows[n++] = Info(g_helpMacroPlay);
    s_rows[n++] = Info(g_helpMacroSlot);
    s_rows[n++] = Spacer();
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("Eight slots. MACRO RANDOM SLOT turns random play on and off.");
    s_rows[n++] = Info("Playback flips for P2 and follows side swaps. Play during step 1 cancels it.");
    s_rows[n++] = Submenu("WRITE A MACRO", "WRITE A MACRO", HelpPage_WriteMacro);
    count = n;
    return s_rows;
}

Row* HelpPage_Step(int& count) {
    namespace H = HelpTaskPagesB;
    static Row s_rows[20];
    int n = 0;
    s_rows[n++] = Header("STEP FRAME BY FRAME");
    s_rows[n++] = Custom(104.0f, H::DrawStepFrames);
    s_rows[n++] = Custom(104.0f, H::DrawStepTicks);
    s_rows[n++] = Info("EFZ draws 64 frames a second, each with 3 logic steps. +2.33 is 2 frames and 1 step.");
    s_rows[n++] = H::MenuPreview<H::PvFramestep>(MenuPane::Options, nullptr, 0, "FRAMESTEP", 4, 1);
    s_rows[n++] = H::GoRow<H::GoFramestep>("MAIN > OPTIONS");
    s_rows[n++] = Info("1  FULL FRAMES moves one drawn frame per press.  2  SUBFRAMES moves one logic step.");
    s_rows[n++] = H::MenuPreview<H::PvStepKeys>(MenuPane::SettingsHotkeys, H::kPathMenuControl, 1, "FRAMESTEP PAUSE", 2, -1);
    s_rows[n++] = Info("Bind the pause and step keys under SETTINGS > HOTKEYS > MENU CONTROL.");
    s_rows[n++] = Info("SUPPRESS REVIVAL STEP keeps EfzRevival's own step keys from doubling up.");
    s_rows[n++] = Spacer();
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("While stepping, the newest frame bar cell is the frame on screen.");
    s_rows[n++] = Info("Macros keep playing in step with the match.");
    count = n;
    return s_rows;
}

Row* HelpPage_AllCharacters(int& count) {
    static Row s_rows[20];
    int n = 0;
    s_rows[n++] = Header("ALL CHARACTERS");
    for (const auto& note : HelpTaskPagesB::kNotes)
        if (!note.child) s_rows[n++] = Submenu(note.name, note.name, note.page);
    count = n;
    return s_rows;
}

Row* HelpPage_Matchup(int& count) {
    namespace H = HelpTaskPagesB;
    static Row s_rows[20];
    static char s_noteLabels[2][64];
    int n = 0;
    s_rows[n++] = Header("TRAIN A MATCHUP");
    s_rows[n++] = H::MenuPreview<H::PvChars>(MenuPane::Chars, nullptr, 0, "CHARACTER CONTROLS", 12, -1);
    s_rows[n++] = Info("Set the character tools both fighters have in this match.");
    s_rows[n++] = H::GoRow<H::GoChars>("CHARS");
    s_rows[n++] = Info("CHARS shows only the characters in this match. Match-wide locks sit above the player menus.");
    const auto& d = ImGuiGui::guiState.localData;
    for (int p = 0; p < 2; ++p) {
        const int charId = p ? d.p2CharID : d.p1CharID;
        if (p && charId == d.p1CharID) continue;
        const H::Note* note = H::NoteFor(charId);
        if (!note) continue;
        _snprintf_s(s_noteLabels[p], sizeof(s_noteLabels[p]), _TRUNCATE, I18n::Tr(p ? "P2: %s" : "P1: %s"), I18n::Tr(note->name));
        s_rows[n++] = Submenu(s_noteLabels[p], note->name, note->page);
    }
    s_rows[n++] = Submenu("ALL CHARACTERS", "ALL CHARACTERS", HelpPage_AllCharacters);
    s_rows[n++] = Action(g_helpP1WikiLabel[0] ? g_helpP1WikiLabel : "OPEN P1 WIKI", OpenP1Wiki, ValWiki, P1WikiDisabled);
    s_rows[n++] = Action(g_helpP2WikiLabel[0] ? g_helpP2WikiLabel : "OPEN P2 WIKI", OpenP2Wiki, ValWiki, P2WikiDisabled);
    s_rows[n++] = Spacer();
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("These tools match the real game. Odd behavior you see here also happens in a match.");
    s_rows[n++] = Info("Wiki links open in your browser, outside the game.");
    count = n;
    return s_rows;
}

Row* HelpPage_Colors(int& count) {
    namespace H = HelpTaskPagesB;
    static Row s_rows[16];
    int n = 0;
    s_rows[n++] = Header("CHANGE COLORS");
    s_rows[n++] = Custom(44.0f, H::DrawRamp);
    s_rows[n++] = Info("A ramp is a row of shades that change together.");
    s_rows[n++] = H::GoRow<H::GoPalette>("PALETTE");
    s_rows[n++] = Info("1  Pick a ramp under RAMPS to recolor all its shades together.");
    s_rows[n++] = Info("2  Pick one shade under SHADES to edit it alone.  3  PIN keeps a shade out of ramp edits.");
    s_rows[n++] = Info("PREVIEW shows the colors on the fighter. APPLY keeps them for this match only.");
    s_rows[n++] = Info("SAVE, then a color, writes the palette as that color's custom palette.");
    s_rows[n++] = Info("Click a pixel in the sprite preview to pick its ramp or shade.");
    s_rows[n++] = Spacer();
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("Nothing is written to disk until you save. UNDO steps back one edit.");
    s_rows[n++] = Info("LOAD reads a .pal file into the draft. RESET COLORS returns everything to stock.");
    count = n;
    return s_rows;
}

Row* HelpPage_Swap(int& count) {
    namespace H = HelpTaskPagesB;
    static Row s_rows[16];
    int n = 0;
    s_rows[n++] = Header("SWAP THE MATCH");
    s_rows[n++] = H::MenuPreview<H::PvHotswap>(MenuPane::Options, H::kPathHotswap, 1, "PLAYER 1 CHARACTER", 9, 8);
    s_rows[n++] = Info("Change characters, colors, stage or music without going back to Character Select.");
    s_rows[n++] = H::GoRow<H::GoHotswap>("MAIN > OPTIONS > HOTSWAP");
    s_rows[n++] = Info("1  Pick each side's character and color, or a custom palette you saved.");
    s_rows[n++] = Info("2  Pick the stage and music.");
    s_rows[n++] = Info("3  APPLY SELECTIONS reloads the match with your picks. Music alone changes in place.");
    s_rows[n++] = Spacer();
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("MAIN > MENU goes back to Character Select or the Title Screen.");
    s_rows[n++] = H::MenuPreview<H::PvMenuExit>(MenuPane::Menu, nullptr, 0, "EXIT", 3, -1);
    count = n;
    return s_rows;
}

Row* HelpPage_Controls(int& count) {
    namespace H = HelpTaskPagesB;
    static Row s_rows[16];
    int n = 0;
    s_rows[n++] = Header("SET UP CONTROLS");
    s_rows[n++] = H::MenuPreview<H::PvGameplayKeys>(MenuPane::SettingsHotkeys, H::kPathGameplayKeys, 1, "GAMEPLAY HOTKEYS", 6, 1);
    s_rows[n++] = Info("Use a keyboard, an Xbox pad or most other pads.");
    s_rows[n++] = H::GoRow<H::GoHotkeys>("SETTINGS > HOTKEYS");
    s_rows[n++] = Info("Each kind of hotkey has its own page. Pad buttons are under CONTROLLER.");
    s_rows[n++] = H::MenuPreview<H::PvController>(MenuPane::SettingsHotkeys, H::kPathController, 1, "CONTROLLER BINDINGS", 2, 1);
    s_rows[n++] = Info("CONTROLLER FOR MOD INPUTS picks the pad the mod listens to.");
    s_rows[n++] = Info("XInput and DirectInput pads share one set of binds. SAVE CONTROLLER BINDS keeps them.");
    s_rows[n++] = Info("Names use Xbox labels. On PlayStation pads A, B, X, Y are Cross, Circle, Square, Triangle.");
    s_rows[n++] = Info("USE ESC TO OPEN MENU makes Esc open this menu. RAW VK CODES lets you type a key's code.");
    s_rows[n++] = Spacer();
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("Hotkeys do nothing while this menu is open, and for half a second after it closes.");
    count = n;
    return s_rows;
}

Row* HelpPage_Wrong(int& count) {
    namespace H = HelpTaskPagesB;
    static Row s_rows[24];
    int n = 0;
    s_rows[n++] = Header("VALUES LOOK WRONG");
    s_rows[n++] = Info("Values snap back: press F4 or F5 until the game shows Normal, then set them again.");
    s_rows[n++] = Info("Refills come too early: turn on SETTINGS > GENERAL > RECOVERY > CR: BOTH NEUTRAL REQD.");
    s_rows[n++] = Info("HP left at 0: AUTO-FIX HP<=0 in the same menu refills it once the fighter is neutral.");
    s_rows[n++] = H::MenuPreview<H::PvRecovery>(MenuPane::SettingsGeneral, H::kPathRecovery, 1, "RECOVERY", 4, 1);
    s_rows[n++] = H::GoRow<H::GoRecovery>("SETTINGS > GENERAL > RECOVERY");
    s_rows[n++] = Info("RF will not move: SETTINGS > DEBUG > INPUT / RUNTIME shows each side's RF freeze and cancels it.");
    RefreshDebugRuntimeMirrors();
    s_rows[n++] = H::MenuPreview<H::PvRuntime>(MenuPane::SettingsDebug, H::kPathRuntime, 1, "RF FREEZE STATUS", 5, -1);
    s_rows[n++] = H::GoRow<H::GoRuntime>("SETTINGS > DEBUG > INPUT / RUNTIME");
    s_rows[n++] = Spacer();
    s_rows[n++] = Header("A ROW IS GREY");
    s_rows[n++] = Info("Another setting is in charge of it. The line at the bottom usually says which.");
    s_rows[n++] = Info("Still wrong: leave Practice and enter it again.");
    s_rows[n++] = Spacer();
    s_rows[n++] = Header("UNSUPPORTED REVIVAL");
    s_rows[n++] = Info(g_helpDetectedVersion);
    s_rows[n++] = Info("On an unsupported EfzRevival some tools stop working.");
    s_rows[n++] = Info("Do not use it for netplay. If the game misbehaves, start efz.exe directly.");
    count = n;
    return s_rows;
}
