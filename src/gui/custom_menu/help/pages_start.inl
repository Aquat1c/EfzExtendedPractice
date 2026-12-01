void QueueMenuNav(int pane, int focusRow, RowListBuilder sub, const char* subTitle, int subFocus);

namespace HelpStartPages {

void DrawTabsFigure(ImDrawList* dl, float x, float y, float w, float h) {
    static const char* const kTop[] = {"MAIN", "AUTO", "CHARS", "PALETTE", "SETTINGS", "HELP"};
    static const char* const kSub[] = {"MENU", "VALUES", "OPPONENT", "DISPLAY", "OPTIONS"};
    const float barH = Scale::Get().tabBarHeight;
    dl->PushClipRect(ImVec2(x, y), ImVec2(x + w, y + h), true);
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), Theme::kTabBand);
    Layout::DrawTabBar(dl, x, y, w, kTop, 6, 0, -1);
    Layout::DrawTabBar(dl, x, y + barH, w, kSub, 5, 0, -1);
    ImFont* font = Layout::BodyFont();
    const float px = font ? font->FontSize : 11.0f;
    const float mx = x + 10.0f * HelpFig::Unit(w);
    HelpFig::DrawMarker(dl, 1, mx, y + (barH - px) * 0.5f);
    HelpFig::DrawMarker(dl, 2, mx, y + barH + (barH - px) * 0.5f);
    dl->PopClipRect();
}

struct Preview { int pane; const char* path; const char* first; int rows; int focus; };
const Preview kPreviews[] = {
    {MenuPane::Menu,            nullptr,        "EXIT",              3,  -1},
    {MenuPane::SettingsGeneral, nullptr,        "GENERAL MENUS",     5,  1},
    {MenuPane::SettingsHotkeys, "GAMEPLAY",     "GAMEPLAY HOTKEYS",  6,  -1},
    {MenuPane::SettingsHotkeys, "SAVESTATE",    "SAVESTATE HOTKEYS", 3,  -1},
    {MenuPane::SettingsHotkeys, "MACROS",       "MACROS",            5,  -1},
    {MenuPane::SettingsHotkeys, "MENU CONTROL", "FRAMESTEP PAUSE",   2,  -1},
    {MenuPane::SettingsHotkeys, "CONTROLLER",   "GAMEPLAY",          5,  -1},
    {MenuPane::SettingsGeneral, "INTERFACE",    "INTERFACE",         9,  -1},
    {MenuPane::SettingsGeneral, nullptr,        "SAVE ALL TO DISK",  2,  -1},
    {MenuPane::SettingsDebug,   nullptr,        "DEBUG MENUS",       6,  -1},
    {MenuPane::Options,         nullptr,        "FRAMESTEP",         2,  -1},
};
enum { kExit, kGeneral, kGameplay, kSavestate, kMacros, kFramestep, kPad, kInterface, kFiles, kDebug, kFramestepOn };

const Row* PreviewRows(int i, int& count) {
    const Preview& p = kPreviews[i];
    const char* const path[] = {p.path};
    return HelpFig::FindRows(p.pane, path, p.path ? 1 : 0, p.first, p.rows, count);
}

template <int I>
void DrawPreview(ImDrawList* dl, float x, float y, float w, float h) {
    int n = 0;
    const Row* rows = PreviewRows(I, n);
    HelpFig::DrawPreview(dl, x, y, w, h, rows, n, kPreviews[I].focus);
}

template <int I>
Row PreviewRow() {
    int n = 0;
    const Row* rows = PreviewRows(I, n);
    return Custom(HelpFig::PreviewHeight(rows, n), DrawPreview<I>);
}

void GoHotkeys()    { QueueMenuNav(MenuPane::SettingsHotkeys, 0, nullptr, nullptr, 0); }
void GoController() { QueueMenuNav(MenuPane::SettingsHotkeys, 6, BuildHotkeysControllerRows, "CONTROLLER BINDINGS", 1); }
void GoInterface()  { QueueMenuNav(MenuPane::SettingsGeneral, 1, BuildSettingsInterfaceRows, "INTERFACE", 1); }
void GoDebug()      { QueueMenuNav(MenuPane::SettingsDebug, 0, nullptr, nullptr, 0); }

}

Row* HelpPage_YourKeys(int& count);
Row* HelpPage_Settings(int& count);

Row* HelpPage_Start(int& count) {
    namespace P = HelpStartPages;
    static Row s_rows[24];
    int n = 0;
    s_rows[n++] = Header("START HERE");
    s_rows[n++] = Custom(Theme::kTabBarHeight * 2.0f + 2.0f, P::DrawTabsFigure);
    s_rows[n++] = Info("The menu pauses Practice. Set up a drill, close the menu, and play.");
    s_rows[n++] = Info(g_helpToggleOverlay);
    s_rows[n++] = Info("1  Top tabs. Number keys 1 to 6 jump straight to one.");
    s_rows[n++] = Info(g_helpTopTabs);
    s_rows[n++] = Info("2  Subtabs under each top tab.");
    s_rows[n++] = Info(g_helpSubTabs);
    s_rows[n++] = Spacer();
    s_rows[n++] = Header("MOVING AROUND");
    s_rows[n++] = Info("Up / Down picks a row. Left / Right changes it. Hold Shift for big steps.");
    s_rows[n++] = Info("Enter or A opens a row with >. Esc or B goes back. Shift + Up / Down jumps between headers.");
    s_rows[n++] = Info("The mouse works too: click a row or tab, scroll with the wheel.");
    s_rows[n++] = Info("The bottom line explains the row you are on.");
    s_rows[n++] = Spacer();
    s_rows[n++] = Header("GOOD TO KNOW");
    s_rows[n++] = Info("Most rows apply the moment you change them. Typed values apply when you confirm.");
    s_rows[n++] = Info("Practice hotkeys wait a moment after the menu closes, so a menu press never reaches the match.");
    s_rows[n++] = Info("Main > Menu exits to Character Select or the Title Screen.");
    s_rows[n++] = Spacer();
    s_rows[n++] = Submenu("YOUR KEYS", "YOUR KEYS", HelpPage_YourKeys);
    count = n;
    return s_rows;
}

Row* HelpPage_YourKeys(int& count) {
    namespace P = HelpStartPages;
    static Row s_rows[24];
    int n = 0;
    s_rows[n++] = Header("YOUR KEYS");
    s_rows[n++] = Info("Your current keys. They work in a Practice match with the menu closed.");
    s_rows[n++] = Action("SETTINGS > HOTKEYS", P::GoHotkeys, ValWiki);
    s_rows[n++] = P::PreviewRow<P::kGameplay>();
    s_rows[n++] = Info("Tap Teleport by itself to return to your saved spot.");
    s_rows[n++] = Info("Teleport + Down centers both players. Teleport + Left or Right puts both of them in the corner you pressed.");
    s_rows[n++] = Info(g_helpSwapPos);
    s_rows[n++] = P::PreviewRow<P::kSavestate>();
    s_rows[n++] = Info("There is one snapshot. Saving again replaces it, and loading always restores the latest save.");
    s_rows[n++] = P::PreviewRow<P::kMacros>();
    s_rows[n++] = Info("MACRO RECORD records inputs for the dummy. MACRO PLAY plays the current slot.");
    s_rows[n++] = P::PreviewRow<P::kFramestep>();
    s_rows[n++] = Info("FRAMESTEP PAUSE freezes the match. FRAMESTEP STEP moves it forward while frozen.");
    s_rows[n++] = P::PreviewRow<P::kFramestepOn>();
    s_rows[n++] = Info("Both only work with ENABLE FRAMESTEP on in Main > Options.");
    s_rows[n++] = Spacer();
    s_rows[n++] = Header("CONTROLLER");
    s_rows[n++] = P::PreviewRow<P::kPad>();
    s_rows[n++] = Info("Button names are shown with Xbox labels. On many PlayStation-style pads, read A / B / X / Y as Cross / Circle / Square / Triangle.");
    s_rows[n++] = Action("SETTINGS > HOTKEYS > CONTROLLER", P::GoController, ValWiki);
    count = n;
    return s_rows;
}

Row* HelpPage_About(int& count) {
    static Row s_rows[24];
    int n = 0;
    s_rows[n++] = Custom(26.0f, DrawUpdateNotice, UpdateNoticeHidden);
    s_rows[n++] = Header("EFZ TRAINING MODE");
    s_rows[n++] = Info(g_helpVersionStr);
    s_rows[n++] = Info(g_helpBuildStr);
    s_rows[n++] = Info(g_helpUpdateStr);
    s_rows[n++] = Action("OPEN GITHUB RELEASES", OpenGithubReleases, ValWiki);
    s_rows[n++] = Spacer();
    s_rows[n++] = Header("YOUR GAME");
    s_rows[n++] = Info(g_helpDetectedVersion);
    s_rows[n++] = Info("On an unsupported EfzRevival build some tools stop working and others can misbehave.");
    s_rows[n++] = Spacer();
    s_rows[n++] = Header("LINKS");
    s_rows[n++] = Info("Each link below opens in your default browser, outside the game.");
    s_rows[n++] = Action("EFZ WIKI",           OpenEternalFighterZeroWiki, ValWiki);
    s_rows[n++] = Action("TRAINING MODE WIKI", OpenTrainingModeWiki,       ValWiki);
    s_rows[n++] = Action("EFZ GLOBAL DISCORD", OpenEfzDiscord,             ValWiki);
    s_rows[n++] = Action(g_helpP1WikiLabel[0] ? g_helpP1WikiLabel : "OPEN P1 WIKI", OpenP1Wiki, ValWiki, P1WikiDisabled);
    s_rows[n++] = Action(g_helpP2WikiLabel[0] ? g_helpP2WikiLabel : "OPEN P2 WIKI", OpenP2Wiki, ValWiki, P2WikiDisabled);
    s_rows[n++] = Spacer();
    s_rows[n++] = Submenu("SETTINGS", "SETTINGS", HelpPage_Settings);
    s_rows[n++] = Spacer();
    s_rows[n++] = Header("OBLIGATORY MICHIRU");
    s_rows[n++] = Custom(216.0f, DrawMichiruInline);
    count = n;
    return s_rows;
}

Row* HelpPage_Settings(int& count) {
    namespace P = HelpStartPages;
    static Row s_rows[24];
    int n = 0;
    s_rows[n++] = Info("UI SCALE sizes the menu. LANGUAGE switches English and Japanese.");
    s_rows[n++] = Info("SHARP TEXT draws menus at your window's resolution instead of the game's.");
    s_rows[n++] = Info("MENU ANIMATIONS fades and slides like the game's menus. Off is instant.");
    s_rows[n++] = Info("USE CUSTOM MENU off switches to the advanced ImGui menu.");
    s_rows[n++] = Info("PRACTICE OVERLAY HINT shows how to open the menu when Practice starts.");
    s_rows[n++] = Info("CHECK FOR UPDATES asks GitHub for a newer release.");
    s_rows[n++] = Action("SETTINGS > GENERAL > INTERFACE", P::GoInterface, ValWiki);
    s_rows[n++] = Spacer();
    s_rows[n++] = Header("FILES AND DEBUG");
    s_rows[n++] = Info("SAVE ALL TO DISK writes your settings now. RELOAD FROM DISK reads the file back.");
    s_rows[n++] = P::PreviewRow<P::kDebug>();
    s_rows[n++] = Info("LOGGING writes a log file for bug reports.");
    s_rows[n++] = Info("OVERLAYS holds STATS DISPLAY and the GAME HUD switches.");
    s_rows[n++] = Info("INPUT / RUNTIME shows RF FREEZE STATUS and who controls each side.");
    s_rows[n++] = Info("BGM plays any track. FINAL MEMORY starts one for either side.");
    s_rows[n++] = Action("SETTINGS > DEBUG", P::GoDebug, ValWiki);
    count = n;
    return s_rows;
}
