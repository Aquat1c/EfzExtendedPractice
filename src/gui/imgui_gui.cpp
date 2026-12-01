#include "gui/custom_menu/palette_editor_integration.h"
#include "gui/custom_menu/palette_editor.h"
#include "game/practice_snapshots.h"
#include "../include/gui/imgui_gui.h"
#include "../include/gui/imgui_impl.h"
#include "../include/gui/imgui_tr.h"
#include "../include/gui/custom_menu/input.h"
#include "../include/gui/custom_menu/scale.h"
#include "../include/gui/custom_menu/screens.h"
#include "../include/gui/custom_menu/theme.h"
#include "../include/utils/utilities.h"

#include "../include/core/constants.h"
#include "../include/core/memory.h"
#include "../include/core/logger.h"
#include "../include/gui/settings_apply.h"
#include "../include/utils/config.h"
#include "../include/gui/overlay.h"
#include "../include/gui/framebar.h"
#include "../include/game/character_settings.h"
#include "../include/game/character_action_catalog.h"
#include "../include/game/collision_display.h"
#include "../include/game/combo_overlay.h"
#include "../include/game/frame_monitor.h"
#include "../include/game/per_frame_sample.h"
#include "../include/input/input_motion.h"
#include "../include/input/input_motion.h"
#include "../include/utils/bgm_control.h"
#include "../include/utils/xp_compat.h"
#include "../include/input/input_debug.h"
#include "../include/utils/xinput_shim.h"
#include <algorithm> 
#include <vector>
#include <string>
#include <sstream>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#include "../include/gui/gif_player.h"
extern void SpamAttackButton(uintptr_t playerBase, uint8_t button, int frames, const char* buttonName);
#include "../include/game/practice_patch.h"
#include "../include/game/final_memory_patch.h"
#include "../include/game/fm_commands.h"
#include "../include/game/always_rg.h"
#include "../include/game/random_rg.h"
#include "../include/game/doppel_tech.h"
#include "../include/game/sayuri_counter.h"
#include "../include/game/timer_freeze_patch.h"
#include "../include/game/random_block.h"
#include "../include/game/auto_action.h"
#include "../include/utils/switch_players.h"
#include "../include/game/macro_controller.h"
#include "../include/utils/pause_integration.h"
#include "../include/game/practice_offsets.h"
#include "../include/core/version.h"
#include "../include/utils/network.h"
#include "../include/input/framestep.h"

#define BUTTON_A    GAME_INPUT_A
#define BUTTON_B    GAME_INPUT_B
#define BUTTON_C    GAME_INPUT_C
#define BUTTON_D    GAME_INPUT_D

namespace ImGuiGui {
    constexpr float kGameClientWidth = 640.0f;
    constexpr float kGameClientHeight = 480.0f;

    static int s_settingsSubTab = 0;
    static bool s_requestInitialNavFocus = false;

    static void ClampMainWindowToClientBounds() {
        ImGuiViewport* viewport = ImGui::GetMainViewport();
        if (!viewport) return;

        ImVec2 pos = ImGui::GetWindowPos();
        ImVec2 size = ImGui::GetWindowSize();

        float minX = viewport->Pos.x;
        float minY = viewport->Pos.y;
        auto minf = [](float a, float b) { return (a < b) ? a : b; };
        float boundsWidth = minf(kGameClientWidth, viewport->Size.x);
        float boundsHeight = minf(kGameClientHeight, viewport->Size.y);

        float maxX = minX + boundsWidth - size.x;
        float maxY = minY + boundsHeight - size.y;
        if (maxX < minX) maxX = minX;
        if (maxY < minY) maxY = minY;

        auto clamp = [](float value, float minV, float maxV) {
            if (value < minV) return minV;
            if (value > maxV) return maxV;
            return value;
        };

        float clampedX = clamp(pos.x, minX, maxX);
        float clampedY = clamp(pos.y, minY, maxY);
        if (clampedX != pos.x || clampedY != pos.y) {
            ImGui::SetWindowPos(ImVec2(clampedX, clampedY), ImGuiCond_Always);
            ImGui::ResetMouseDragDelta(ImGuiMouseButton_Left);
        }
    }

    ImGuiGuiState guiState = {
        false,
        0,
        -1,
        0,
        0,
        0,
        -1,
        -1,
        -1,
        {}
    };

    void Initialize() {
        ResetForPracticeSession("Initialize");
        LogOut("[IMGUI_GUI] GUI state initialized", detailedLogging.load());
    }

    void RequestInitialNavFocus() {
        s_requestInitialNavFocus = true;
    }

    void ResetForPracticeSession(const char* reason, bool resetTabs) {
        guiState.localData = displayData;
        if (resetTabs) {
            guiState.currentTab = 0;
            guiState.requestedTab = -1;
            guiState.mainMenuSubTab = 0;
            guiState.autoActionSubTab = 0;
            guiState.helpSubTab = 0;
            guiState.requestedMainMenuSubTab = -1;
            guiState.requestedAutoActionSubTab = -1;
            guiState.requestedHelpSubTab = -1;
        }

        s_settingsSubTab = 0;

        std::ostringstream oss;
        oss << "[IMGUI][SESSION] Reset local state";
        if (reason && *reason) {
            oss << " reason=" << reason;
        }
        oss << " tabs=" << (resetTabs ? "1" : "0");
        LogOut(oss.str(), true);
    }

    namespace {
        void ApplyGameColors(ImGuiStyle& style) {
            namespace T = CustomMenu::Theme;
            const auto col = [](ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); };
            const auto white = [](int alpha) { return ImVec4(1.0f, 1.0f, 1.0f, alpha / 255.0f); };
            const ImVec4 none(0.0f, 0.0f, 0.0f, 0.0f);
            ImVec4* c = style.Colors;
            c[ImGuiCol_Text]                 = col(T::kTextActive);
            c[ImGuiCol_TextDisabled]         = col(T::kTextInactive);
            c[ImGuiCol_WindowBg]             = col(T::kStripStrong);
            c[ImGuiCol_ChildBg]              = none;
            c[ImGuiCol_PopupBg]              = ImVec4(0.0f, 0.0f, 0.0f, 0.96f);
            c[ImGuiCol_Border]               = col(T::kRuleDim);
            c[ImGuiCol_BorderShadow]         = none;
            c[ImGuiCol_FrameBg]              = col(T::kBarDisTop);
            c[ImGuiCol_FrameBgHovered]       = col(T::kBarDisMid);
            c[ImGuiCol_FrameBgActive]        = col(T::kBarTop);
            c[ImGuiCol_TitleBg]              = col(T::kBarDisBot);
            c[ImGuiCol_TitleBgActive]        = col(T::kBarBot);
            c[ImGuiCol_TitleBgCollapsed]     = col(T::kBarDisBot);
            c[ImGuiCol_MenuBarBg]            = col(T::kBarDisBot);
            c[ImGuiCol_ScrollbarBg]          = none;
            c[ImGuiCol_ScrollbarGrab]        = col(T::kBarTop);
            c[ImGuiCol_ScrollbarGrabHovered] = col(T::kBarMid);
            c[ImGuiCol_ScrollbarGrabActive]  = col(T::kBarSelMid);
            c[ImGuiCol_CheckMark]            = col(T::kTextActive);
            c[ImGuiCol_SliderGrab]           = col(T::kBarMid);
            c[ImGuiCol_SliderGrabActive]     = col(T::kBarSelMid);
            c[ImGuiCol_Button]               = col(T::kBarBot);
            c[ImGuiCol_ButtonHovered]        = col(T::kBarTop);
            c[ImGuiCol_ButtonActive]         = col(T::kBarSelBot);
            c[ImGuiCol_Header]               = col(T::kRowFocusFill);
            c[ImGuiCol_HeaderHovered]        = col(T::kButtonActiveBg);
            c[ImGuiCol_HeaderActive]         = white(70);
            c[ImGuiCol_Separator]            = col(T::kRuleDim);
            c[ImGuiCol_SeparatorHovered]     = col(T::kRule);
            c[ImGuiCol_SeparatorActive]      = col(T::kRule);
            c[ImGuiCol_ResizeGrip]           = white(40);
            c[ImGuiCol_ResizeGripHovered]    = white(110);
            c[ImGuiCol_ResizeGripActive]     = white(190);
            c[ImGuiCol_Tab]                  = col(T::kBarDisBot);
            c[ImGuiCol_TabHovered]           = col(T::kBarSelBot);
            c[ImGuiCol_TabSelected]          = col(T::kBarTop);
            c[ImGuiCol_TabSelectedOverline]  = col(T::kRule);
            c[ImGuiCol_TabDimmed]            = col(T::kBarDisBot);
            c[ImGuiCol_TabDimmedSelected]    = col(T::kBarTop);
            c[ImGuiCol_TabDimmedSelectedOverline] = col(T::kRuleDim);
            c[ImGuiCol_PlotHistogram]        = col(T::kBarMid);
            c[ImGuiCol_PlotHistogramHovered] = col(T::kBarSelMid);
            c[ImGuiCol_TableHeaderBg]        = col(T::kBarDisBot);
            c[ImGuiCol_TableBorderStrong]    = col(T::kRuleDim);
            c[ImGuiCol_TableBorderLight]     = white(48);
            c[ImGuiCol_TableRowBg]           = none;
            c[ImGuiCol_TableRowBgAlt]        = white(12);
            c[ImGuiCol_TextSelectedBg]       = white(70);
            c[ImGuiCol_NavCursor]            = col(T::kRowFocusLine);
            c[ImGuiCol_ModalWindowDimBg]     = ImVec4(0.0f, 0.0f, 0.0f, 0.47f);
        }

        using CustomMenu::Screens::Row;
        using CustomMenu::Screens::RowKind;
        using CustomMenu::Screens::RowListBuilder;
        namespace Pane = CustomMenu::Screens::MenuPane;

        struct PaneDef { const char* label; int pane; };
        const PaneDef kMainPanes[] = {
            {"MENU", Pane::Menu}, {"VALUES", Pane::Values}, {"OPPONENT", Pane::Opponent},
            {"DISPLAY", Pane::Display}, {"OPTIONS", Pane::Options},
        };
        const PaneDef kAutoPanes[] = { {"TRIGGERS", Pane::Triggers}, {"MACROS", Pane::Macros} };
        const PaneDef kCharPanes[] = { {"CHARS", Pane::Chars} };
        const PaneDef kSettingsPanes[] = {
            {"GENERAL", Pane::SettingsGeneral}, {"HOTKEYS", Pane::SettingsHotkeys}, {"DEBUG", Pane::SettingsDebug},
        };
        const PaneDef kHelpPanes[] = {
            {"START", Pane::HelpStart}, {"TASKS", Pane::HelpGuide}, {"SCREEN", Pane::HelpResources},
            {"MOVES", Pane::HelpMoves}, {"ABOUT", Pane::HelpAbout},
        };

        struct NavEntry { const char* label; int tab; const PaneDef* panes; int paneCount; };
        const NavEntry kNav[] = {
            {"MAIN", 0, kMainPanes, IM_ARRAYSIZE(kMainPanes)},
            {"AUTO", 1, kAutoPanes, IM_ARRAYSIZE(kAutoPanes)},
            {"CHARS", 2, kCharPanes, IM_ARRAYSIZE(kCharPanes)},
            {"PALETTE", 3, nullptr, 0},
            {"SETTINGS", 5, kSettingsPanes, IM_ARRAYSIZE(kSettingsPanes)},
            {"HELP", 4, kHelpPanes, IM_ARRAYSIZE(kHelpPanes)},
        };

        const NavEntry& ActiveNav() {
            for (const NavEntry& nav : kNav) {
                if (nav.tab == guiState.currentTab) return nav;
            }
            return kNav[0];
        }

        int& SubIndex(int tab) {
            static int unused = 0;
            switch (tab) {
                case 0: return guiState.mainMenuSubTab;
                case 1: return guiState.autoActionSubTab;
                case 4: return guiState.helpSubTab;
                case 5: return s_settingsSubTab;
                default: unused = 0; return unused;
            }
        }

        struct DrillLevel { RowListBuilder build; const char* title; };
        std::vector<DrillLevel> s_drill;
        DrillLevel s_pendingDrill{};
        bool s_scrollToTop = false;
        int s_shownTab = -1;
        int s_shownSub = -1;
        bool s_valuesDirty = false;
        std::string s_help;

        void GoToPane(int pane, RowListBuilder submenu, const char* title) {
            for (const NavEntry& nav : kNav) {
                for (int s = 0; s < nav.paneCount; ++s) {
                    if (nav.panes[s].pane != pane) continue;
                    guiState.currentTab = nav.tab;
                    SubIndex(nav.tab) = s;
                    s_drill.clear();
                    if (submenu) s_drill.push_back({submenu, title});
                    s_shownTab = nav.tab;
                    s_shownSub = s;
                    s_scrollToTop = true;
                    return;
                }
            }
        }

        const char* TrLabel(const char* label) {
            if (!label) return "";
            const char* translated = I18n::Tr(label);
            if (translated != label) return translated;
            while (*label == ' ' || *label == '\t') ++label;
            return I18n::Tr(label);
        }

        void NoteHelp(const Row& r) {
            if (!r.helpText || !*r.helpText) return;
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) || ImGui::IsItemFocused()) {
                s_help = I18n::Tr(r.helpText);
            }
        }

        void Fire(const Row& r) {
            if (r.onChange) r.onChange();
        }

        struct TabState { int reported = -1; int requested = -1; };
        int TabStrip(const char* id, const char* const* labels, int count, int wanted, TabState& state) {
            int reported = -1;
            const int request = (wanted != state.reported) ? wanted : -1;
            if (ImGui::BeginTabBar(id, ImGuiTabBarFlags_FittingPolicyScroll)) {
                for (int i = 0; i < count; ++i) {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(i == wanted ? ImGuiCol_Text : ImGuiCol_TextDisabled));
                    const bool open = Ui::BeginTabItem(labels[i], nullptr, i == request ? ImGuiTabItemFlags_SetSelected : 0);
                    ImGui::PopStyleColor();
                    if (open) {
                        reported = i;
                        ImGui::EndTabItem();
                    }
                }
                ImGui::EndTabBar();
            }
            const bool clicked = reported >= 0 && state.reported >= 0 && reported != state.reported &&
                                 reported != state.requested;
            state.reported = reported;
            state.requested = request;
            return clicked ? reported : wanted;
        }

        int Stepper(const char* text) {
            const float h = ImGui::GetFrameHeight();
            const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
            float mid = ImGui::GetContentRegionAvail().x - (h + gap) * 2.0f;
            if (mid < h) mid = h;
            int dir = 0;
            ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);
            if (ImGui::ArrowButton("##dec", ImGuiDir_Left)) dir = -1;
            ImGui::SameLine(0.0f, gap);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const ImVec2 q(p.x + mid, p.y + h);
            const char* shown = Ui::Tr(text);
            const ImVec2 size = ImGui::CalcTextSize(shown);
            ImDrawList* draw = ImGui::GetWindowDrawList();
            draw->AddRectFilled(p, q, ImGui::GetColorU32(ImGuiCol_FrameBg), ImGui::GetStyle().FrameRounding);
            ImGui::PushClipRect(p, q, true);
            draw->AddText(ImVec2(p.x + ((size.x < mid) ? floorf((mid - size.x) * 0.5f) : 2.0f), p.y + floorf((h - size.y) * 0.5f)),
                          ImGui::GetColorU32(ImGuiCol_Text), shown);
            ImGui::PopClipRect();
            ImGui::Dummy(ImVec2(mid, h));
            ImGui::SameLine(0.0f, gap);
            if (ImGui::ArrowButton("##inc", ImGuiDir_Right)) dir = +1;
            ImGui::PopItemFlag();
            return dir;
        }

        bool NumberField(ImGuiDataType type, void* value, const void* lo, const void* hi, const char* format, int& dir) {
            const float h = ImGui::GetFrameHeight();
            const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
            float mid = ImGui::GetContentRegionAvail().x - (h + gap) * 2.0f;
            if (mid < h) mid = h;
            dir = 0;
            ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);
            if (ImGui::ArrowButton("##dec", ImGuiDir_Left)) dir = -1;
            ImGui::PopItemFlag();
            ImGui::SameLine(0.0f, gap);
            ImGui::SetNextItemWidth(mid);
            const bool dragged = ImGui::DragScalar("##v", type, value, 1.0f, lo, hi, format, ImGuiSliderFlags_AlwaysClamp);
            ImGui::SameLine(0.0f, gap);
            ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);
            if (ImGui::ArrowButton("##inc", ImGuiDir_Right)) dir = +1;
            ImGui::PopItemFlag();
            return dragged;
        }

        const char* ChoiceText(const Row& r, int i) {
            if (i < 0 || i >= r.choiceCount) return "?";
            if (r.choiceValueFormatter) {
                const char* formatted = r.choiceValueFormatter(r, i);
                if (formatted && *formatted) return formatted;
            }
            return (r.choices && r.choices[i]) ? r.choices[i] : "";
        }

        bool Categorized(const Row& r) {
            return r.categoryChoices && r.choiceCategoryMap && r.categoryCount > 0 && r.choices && r.choiceCount > 0;
        }

        bool MaskBit(const Row& r, int i) {
            if (i < 0 || i >= 128) return false;
            if (r.maskLoPtr) {
                if (i < 64) return ((*r.maskLoPtr >> i) & 1ull) != 0;
                return r.maskHiPtr && ((*r.maskHiPtr >> (i - 64)) & 1ull) != 0;
            }
            return r.maskPtr && i < 32 && ((*r.maskPtr >> i) & 1u) != 0;
        }

        void ToggleMaskBit(const Row& r, int i) {
            if (i < 0 || i >= 128) return;
            if (r.maskLoPtr) {
                if (i < 64) *r.maskLoPtr ^= (1ull << i);
                else if (r.maskHiPtr) *r.maskHiPtr ^= (1ull << (i - 64));
            } else if (r.maskPtr && i < 32) {
                *r.maskPtr ^= (1u << i);
            }
        }

        int ChoiceItems(const Row& r, bool mask) {
            int picked = -1;
            const bool categorized = Categorized(r);
            const int groups = categorized ? r.categoryCount : 1;
            std::string lastGroup;
            for (int g = 0; g < groups; ++g) {
                bool headed = false;
                for (int i = 0; i < r.choiceCount; ++i) {
                    if (categorized && r.choiceCategoryMap[i] != g) continue;
                    if (r.choiceFilter && !r.choiceFilter(r, i)) continue;
                    if (categorized && !headed) {
                        Ui::SeparatorText(r.categoryChoices[g]);
                        headed = true;
                    }
                    if (r.choiceGroupFormatter) {
                        const char* group = r.choiceGroupFormatter(r, i);
                        if (group && *group && lastGroup != group) {
                            lastGroup = group;
                            Ui::TextDisabled("%s", Ui::Tr(group));
                        }
                    }
                    ImGui::PushID(i);
                    const bool selected = mask ? MaskBit(r, i) : (r.choiceIdxPtr && *r.choiceIdxPtr == i);
                    if (Ui::Selectable(ChoiceText(r, i), selected, mask ? ImGuiSelectableFlags_DontClosePopups : 0)) picked = i;
                    ImGui::PopID();
                }
            }
            return picked;
        }

        void LabelCell(const Row& r) {
            ImGui::TableNextColumn();
            const char* label = r.label ? r.label : "";
            float indent = 0.0f;
            for (const char* c = label; *c == ' '; ++c) indent += ImGui::GetFontSize() * 0.5f;
            if (indent > 0.0f) ImGui::Indent(indent);
            ImGui::AlignTextToFramePadding();
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(TrLabel(label));
            ImGui::PopTextWrapPos();
            if (indent > 0.0f) ImGui::Unindent(indent);
            NoteHelp(r);
        }

        bool DrillRow(const Row& r, const char* value, bool opens) {
            ImGui::TableNextColumn();
            const char* label = r.label ? r.label : "";
            float indent = 0.0f;
            for (const char* c = label; *c == ' '; ++c) indent += ImGui::GetFontSize() * 0.5f;
            if (indent > 0.0f) ImGui::Indent(indent);
            ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.0f, 0.5f));
            const std::string id = std::string(TrLabel(label)) + "###row";
            const bool pressed = ImGui::Selectable(id.c_str(), false,
                ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap,
                ImVec2(0.0f, ImGui::GetFrameHeight()));
            ImGui::PopStyleVar();
            if (indent > 0.0f) ImGui::Unindent(indent);
            NoteHelp(r);
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            const char* shown = (value && *value) ? Ui::Tr(value) : "";
            if (opens) {
                const float arrow = ImGui::CalcTextSize(">").x;
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - arrow - ImGui::GetStyle().ItemInnerSpacing.x);
                ImGui::TextUnformatted(shown);
                ImGui::PopTextWrapPos();
                ImGui::SameLine(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - arrow);
                ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_CheckMark), ">");
            } else {
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextUnformatted(shown);
                ImGui::PopTextWrapPos();
            }
            return pressed;
        }

        void ValueCell(Row& r) {
            ImGui::TableNextColumn();
            const bool shift = ImGui::GetIO().KeyShift;
            switch (r.kind) {
                case RowKind::Toggle: {
                    if (!r.boolPtr) break;
                    bool v = *r.boolPtr;
                    if (ImGui::Checkbox("##v", &v)) { *r.boolPtr = v; Fire(r); }
                    NoteHelp(r);
                    ImGui::SameLine();
                    Ui::TextDisabled(v ? "ON" : "OFF");
                    break;
                }
                case RowKind::IntNumber: {
                    if (!r.intPtr) break;
                    const int fine = r.intStepSmall > 0 ? r.intStepSmall : 1;
                    const int step = shift ? (r.intStepBig > 0 ? r.intStepBig : fine) : fine;
                    int v = *r.intPtr;
                    int dir = 0;
                    const char* formatted = r.valueFormatter ? r.valueFormatter(r) : nullptr;
                    if (formatted && *formatted) dir = Stepper(formatted);
                    else NumberField(ImGuiDataType_S32, &v, &r.intMin, &r.intMax, "%d", dir);
                    NoteHelp(r);
                    v += dir * step;
                    if (v < r.intMin) v = r.intMin;
                    if (v > r.intMax) v = r.intMax;
                    if (v != *r.intPtr) { *r.intPtr = v; Fire(r); }
                    break;
                }
                case RowKind::IntSlider: {
                    if (!r.intPtr) break;
                    int v = *r.intPtr;
                    std::string format = "%d";
                    const char* formatted = r.valueFormatter ? r.valueFormatter(r) : nullptr;
                    if (formatted && *formatted) {
                        format.clear();
                        for (const char* c = Ui::Tr(formatted); *c; ++c) { format += *c; if (*c == '%') format += '%'; }
                    }
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderInt("##v", &v, r.intMin, r.intMax, format.c_str(), ImGuiSliderFlags_AlwaysClamp) && v != *r.intPtr) {
                        *r.intPtr = v;
                        Fire(r);
                    }
                    NoteHelp(r);
                    break;
                }
                case RowKind::FloatNumber: {
                    if (!r.floatPtr) break;
                    const float step = shift ? (r.floatStepBig > 0.0f ? r.floatStepBig : r.floatStepSmall) : r.floatStepSmall;
                    float v = *r.floatPtr;
                    int dir = 0;
                    NumberField(ImGuiDataType_Float, &v, &r.floatMin, &r.floatMax, r.floatFmt ? r.floatFmt : "%.2f", dir);
                    NoteHelp(r);
                    v += dir * step;
                    if (v < r.floatMin) v = r.floatMin;
                    if (v > r.floatMax) v = r.floatMax;
                    if (v != *r.floatPtr) { *r.floatPtr = v; Fire(r); }
                    break;
                }
                case RowKind::DoubleNumber: {
                    if (!r.doublePtr) break;
                    const double step = shift ? (r.doubleStepBig > 0.0 ? r.doubleStepBig : r.doubleStepSmall) : r.doubleStepSmall;
                    double v = *r.doublePtr;
                    int dir = 0;
                    NumberField(ImGuiDataType_Double, &v, &r.doubleMin, &r.doubleMax, r.doubleFmt ? r.doubleFmt : "%.1f", dir);
                    NoteHelp(r);
                    v += dir * step;
                    if (v < r.doubleMin) v = r.doubleMin;
                    if (v > r.doubleMax) v = r.doubleMax;
                    if (v != *r.doublePtr) { *r.doublePtr = v; Fire(r); }
                    break;
                }
                case RowKind::Choices: {
                    if (!r.choiceIdxPtr || r.choiceCount <= 0 || !r.choices) break;
                    int v = *r.choiceIdxPtr;
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (Ui::Combo("##v", &v, r.choices, r.choiceCount) && v != *r.choiceIdxPtr) {
                        *r.choiceIdxPtr = v;
                        Fire(r);
                    }
                    NoteHelp(r);
                    break;
                }
                case RowKind::Dropdown: {
                    if (!r.choiceIdxPtr || r.choiceCount <= 0 || !r.choices) break;
                    const char* preview = r.valueFormatter ? r.valueFormatter(r) : nullptr;
                    if (!preview) preview = ChoiceText(r, *r.choiceIdxPtr);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (Ui::BeginCombo("##v", preview, ImGuiComboFlags_HeightLarge)) {
                        const int picked = ChoiceItems(r, false);
                        if (picked >= 0 && picked != *r.choiceIdxPtr) {
                            *r.choiceIdxPtr = picked;
                            Fire(r);
                        }
                        ImGui::EndCombo();
                    }
                    NoteHelp(r);
                    break;
                }
                case RowKind::MaskPicker: {
                    if ((!r.maskPtr && !r.maskLoPtr) || r.choiceCount <= 0 || !r.choices) break;
                    const char* preview = r.valueFormatter ? r.valueFormatter(r) : nullptr;
                    if (!preview) preview = CustomMenu::Screens::FormatMaskSelectionSummary(r);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (Ui::BeginCombo("##v", preview, ImGuiComboFlags_HeightLarge)) {
                        const int picked = ChoiceItems(r, true);
                        if (picked >= 0) {
                            ToggleMaskBit(r, picked);
                            Fire(r);
                        }
                        ImGui::EndCombo();
                    }
                    NoteHelp(r);
                    break;
                }
                case RowKind::TriggerButton: {
                    const char* shown = r.valueFormatter ? r.valueFormatter(r) : "(NONE)";
                    const int dir = Stepper(shown ? shown : "(NONE)");
                    NoteHelp(r);
                    if (dir != 0 && CustomMenu::Screens::AdjustTriggerButtonRow(r, dir)) Fire(r);
                    break;
                }
                default: {
                    const char* shown = r.valueFormatter ? r.valueFormatter(r) : nullptr;
                    ImGui::AlignTextToFramePadding();
                    Ui::TextUnformatted(shown ? shown : "");
                    break;
                }
            }
        }

        void RenderRows(Row* rows, int count) {
            bool table = false;
            const auto endTable = [&]() {
                if (table) { ImGui::EndTable(); table = false; }
            };
            bool spacerAllowed = false;
            for (int i = 0; i < count; ++i) {
                Row& r = rows[i];
                if (r.isHidden && r.isHidden()) continue;
                if (r.kind == RowKind::Spacer) {
                    if (!spacerAllowed) continue;
                    spacerAllowed = false;
                } else {
                    spacerAllowed = true;
                }

                if (r.kind == RowKind::Header || r.kind == RowKind::Info || r.kind == RowKind::Spacer ||
                    r.kind == RowKind::Custom) {
                    endTable();
                    if (r.kind == RowKind::Header) {
                        Ui::SeparatorText(TrLabel(r.label));
                    } else if (r.kind == RowKind::Info) {
                        ImGui::PushTextWrapPos(0.0f);
                        ImGui::TextUnformatted(TrLabel(r.label));
                        ImGui::PopTextWrapPos();
                        NoteHelp(r);
                    } else if (r.kind == RowKind::Spacer) {
                        ImGui::Dummy(ImVec2(0.0f, floorf(ImGui::GetFontSize() * 0.4f)));
                    } else {
                        const float h = r.customHeight > 0.0f
                            ? floorf(r.customHeight * CustomMenu::Scale::Get().layoutScale)
                            : ImGui::GetFrameHeight();
                        const ImVec2 pos = ImGui::GetCursorScreenPos();
                        const float w = ImGui::GetContentRegionAvail().x;
                        if (r.customDraw) r.customDraw(ImGui::GetWindowDrawList(), pos.x, pos.y, w, h);
                        ImGui::Dummy(ImVec2(w, h));
                    }
                    continue;
                }

                if (!table) {
                    char id[24];
                    _snprintf_s(id, sizeof(id), _TRUNCATE, "##rows%d", i);
                    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg |
                                                  ImGuiTableFlags_NoSavedSettings)) {
                        continue;
                    }
                    ImGui::TableSetupColumn("##label", ImGuiTableColumnFlags_WidthStretch, 0.54f);
                    ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch, 0.46f);
                    table = true;
                }

                ImGui::TableNextRow();
                ImGui::PushID(i);
                ImGui::BeginDisabled(r.isDisabled && r.isDisabled());
                if (r.kind == RowKind::Submenu) {
                    if (DrillRow(r, r.actionValue ? r.actionValue() : nullptr, true) && r.submenuBuilder) {
                        s_pendingDrill = {r.submenuBuilder, r.submenuTitle ? r.submenuTitle : r.label};
                    }
                } else if (r.kind == RowKind::Action) {
                    if (DrillRow(r, r.actionValue ? r.actionValue() : nullptr, false) && r.action) r.action();
                } else {
                    LabelCell(r);
                    ValueCell(r);
                }
                ImGui::EndDisabled();
                ImGui::PopID();
            }
            endTable();
        }

        bool BeginPlayerTable(const char* id, const char* const* labels, int labelCount) {
            if (!ImGui::BeginTable(id, 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg |
                                          ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_NoSavedSettings)) {
                return false;
            }
            float labelW = 0.0f;
            for (int i = 0; i < labelCount; ++i) {
                const float w = ImGui::CalcTextSize(TrLabel(labels[i])).x;
                if (w > labelW) labelW = w;
            }
            const float limit = ImGui::GetContentRegionAvail().x * 0.34f;
            if (labelW > limit) labelW = limit;
            ImGui::TableSetupColumn("##label", ImGuiTableColumnFlags_WidthFixed, labelW + ImGui::GetStyle().CellPadding.x);
            ImGui::TableSetupColumn("##p1", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("##p2", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TableNextColumn();
            Ui::TextColored(ImVec4(0.5f, 0.8f, 1.0f, 1.0f), "%s", guiState.localData.p1CharName[0] ? guiState.localData.p1CharName : "P1");
            ImGui::TableNextColumn();
            Ui::TextColored(ImVec4(1.0f, 0.5f, 0.5f, 1.0f), "%s", guiState.localData.p2CharName[0] ? guiState.localData.p2CharName : "P2");
            return true;
        }

        void PlayerRowLabel(const char* label) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(TrLabel(label));
            ImGui::PopTextWrapPos();
        }

        void RenderPlayerValuesEditor() {
            auto& d = guiState.localData;
            uint16_t paramA = 0, paramB = 0;
            EngineRegenMode regen = EngineRegenMode::Unknown;
            GetEngineRegenStatus(regen, paramA, paramB);
            const bool recoveryOwns =
                (d.p1ContinuousRecoveryEnabled && (d.p1RecoveryHpMode > 0 || d.p1RecoveryMeterMode > 0 || d.p1RecoveryRfMode > 0)) ||
                (d.p2ContinuousRecoveryEnabled && (d.p2RecoveryHpMode > 0 || d.p2RecoveryMeterMode > 0 || d.p2RecoveryRfMode > 0));
            const bool locked = regen == EngineRegenMode::F5_FullOrPreset || regen == EngineRegenMode::F4_FineTuneActive || recoveryOwns;
            if (locked) {
                Ui::TextWrapped("HP, meter and RF are managed by the game's F4/F5 recovery or by Continuous Recovery. Turn those off to edit them here.");
            }

            static const char* const kLabels[] = {"HP", "METER", "RF", "IC", "X", "Y"};
            static const char* const kColors[] = {"RED", "BLUE"};
            if (!BeginPlayerTable("##playerValues", kLabels, IM_ARRAYSIZE(kLabels))) return;

            struct Side {
                int player; int* hp; int* meter; double* rf; double* x; double* y; bool* blue;
                bool recovery; int rfMode; bool forceBlue;
            };
            Side sides[2] = {
                {1, &d.hp1, &d.meter1, &d.rf1, &d.x1, &d.y1, &d.p1BlueIC,
                 d.p1ContinuousRecoveryEnabled, d.p1RecoveryRfMode, d.p1RecoveryRfForceBlueIC},
                {2, &d.hp2, &d.meter2, &d.rf2, &d.x2, &d.y2, &d.p2BlueIC,
                 d.p2ContinuousRecoveryEnabled, d.p2RecoveryRfMode, d.p2RecoveryRfForceBlueIC},
            };
            bool changed = false;
            const auto cell = [](const Side& s, int row) {
                ImGui::TableNextColumn();
                ImGui::PushID(s.player * 16 + row);
                ImGui::SetNextItemWidth(-FLT_MIN);
            };

            ImGui::BeginDisabled(locked);
            PlayerRowLabel("HP");
            for (const Side& s : sides) {
                cell(s, 1);
                int v = *s.hp;
                if (ImGui::InputInt("##v", &v, 50, 500)) { *s.hp = CLAMP(v, 0, MAX_HP); changed = true; }
                ImGui::PopID();
            }
            PlayerRowLabel("METER");
            for (const Side& s : sides) {
                cell(s, 2);
                int v = *s.meter;
                if (ImGui::InputInt("##v", &v, 50, 500)) { *s.meter = CLAMP(v, 0, MAX_METER); changed = true; }
                ImGui::PopID();
            }
            PlayerRowLabel("RF");
            for (const Side& s : sides) {
                cell(s, 3);
                double v = *s.rf;
                if (ImGui::InputDouble("##v", &v, 10.0, 100.0, "%.0f")) { *s.rf = CLAMP(v, 0.0, (double)MAX_RF); changed = true; }
                ImGui::PopID();
            }
            PlayerRowLabel("IC");
            for (const Side& s : sides) {
                cell(s, 4);
                const bool managed = IsRFFreezeColorManaging(s.player) ||
                    (s.recovery && (s.rfMode == 3 || s.rfMode == 4 || (s.rfMode == 5 && s.forceBlue)));
                ImGui::BeginDisabled(managed);
                int color = *s.blue ? 1 : 0;
                if (Ui::Combo("##v", &color, kColors, 2)) { *s.blue = color == 1; changed = true; }
                ImGui::EndDisabled();
                ImGui::PopID();
            }
            ImGui::EndDisabled();

            PlayerRowLabel("X");
            for (const Side& s : sides) {
                cell(s, 6);
                if (ImGui::InputDouble("##v", s.x, 1.0, 10.0, "%.1f")) changed = true;
                ImGui::PopID();
            }
            PlayerRowLabel("Y");
            for (const Side& s : sides) {
                cell(s, 7);
                if (ImGui::InputDouble("##v", s.y, 1.0, 10.0, "%.1f")) changed = true;
                ImGui::PopID();
            }
            ImGui::EndTable();

            if (changed) s_valuesDirty = true;
            if (s_valuesDirty && !ImGui::IsAnyItemActive()) {
                s_valuesDirty = false;
                ApplyImGuiSettings();
            }
        }

        void RenderRecoveryEditor() {
            const char* labels[CustomMenu::Screens::CrEditorRowCount];
            for (int row = 0; row < CustomMenu::Screens::CrEditorRowCount; ++row) labels[row] = CustomMenu::Screens::CrRowLabel(row);
            if (!BeginPlayerTable("##recovery", labels, CustomMenu::Screens::CrEditorRowCount)) return;
            for (int row = 0; row < CustomMenu::Screens::CrEditorRowCount; ++row) {
                const bool hidden[2] = {CustomMenu::Screens::CrRowHidden(0, row), CustomMenu::Screens::CrRowHidden(1, row)};
                if (hidden[0] && hidden[1]) continue;
                PlayerRowLabel(labels[row]);
                for (int player = 0; player < 2; ++player) {
                    ImGui::TableNextColumn();
                    if (hidden[player]) continue;
                    ImGui::PushID(row * 2 + player);
                    char value[64];
                    CustomMenu::Screens::CrFormatCell(player, row, value, sizeof(value));
                    const int dir = Stepper(value);
                    if (dir != 0) CustomMenu::Screens::CrAdjustCell(player, row, dir, ImGui::GetIO().KeyShift);
                    ImGui::PopID();
                }
            }
            ImGui::EndTable();
        }

        void RenderPage(const NavEntry& nav) {
            if (s_requestInitialNavFocus) {
                ImGui::SetKeyboardFocusHere();
                s_requestInitialNavFocus = false;
            }
            if (!nav.panes) {
                if (CustomMenu::PaletteEditorPanel::IsHosted()) {
                    if (const char* help = CustomMenu::PaletteEditorPanel::RenderWidgets()) s_help = I18n::Tr(help);
                } else {
                    Ui::TextWrapped("Choose a character in Practice to open its palettes.");
                    if (Ui::Button("Open palette editor")) CustomMenu::OpenPaletteEditor(0, true);
                }
                return;
            }
            int& sub = SubIndex(nav.tab);
            if (sub < 0 || sub >= nav.paneCount) sub = 0;
            const PaneDef& pane = nav.panes[sub];

            CustomMenu::Screens::RefreshSecondaryScreenMirrors();
            CustomMenu::Screens::PreparePaneRows(pane.pane);

            const RowListBuilder build = s_drill.empty() ? CustomMenu::Screens::PaneRowBuilder(pane.pane) : s_drill.back().build;
            const CustomMenu::Screens::EmbeddedEditor editor = CustomMenu::Screens::EmbeddedEditorFor(build);
            if (editor == CustomMenu::Screens::EmbeddedEditor::PlayerValues) {
                RenderPlayerValuesEditor();
            } else if (editor == CustomMenu::Screens::EmbeddedEditor::ContinuousRecovery) {
                RenderRecoveryEditor();
            } else if (build) {
                int count = 0;
                Row* rows = build(count);
                if (rows && count > 0) RenderRows(rows, count);
            }

            CustomMenu::Screens::MenuNavigationRequest request{};
            if (CustomMenu::Screens::ConsumeMenuNavigation(request)) {
                s_pendingDrill = {};
                GoToPane(request.pane, request.submenuBuilder, request.submenuTitle);
            } else if (s_pendingDrill.build) {
                s_drill.push_back(s_pendingDrill);
                s_pendingDrill = {};
                s_scrollToTop = true;
            }
        }
    }

    void RenderGui() {
        if (!ImGuiImpl::IsVisible())
            return;

        ImGuiStyle& style = ImGui::GetStyle();
        const ImGuiStyle savedStyle = style;
        float scale = Config::GetSettings().uiScale;
        if (scale < 0.70f) scale = 0.70f;
        if (scale > 1.50f) scale = 1.50f;
        ApplyGameColors(style);
        style.ScaleAllSizes(scale);

        static bool lastVisible = false;
        static bool lastCharsInitialized = false;
        bool currentVisible = ImGuiImpl::IsVisible();
        bool charsInitializedNow = AreCharactersInitialized();
        if (currentVisible && !lastVisible) {
            RefreshLocalData();
            s_drill.clear();
            s_pendingDrill = {};
            s_valuesDirty = false;
            s_shownTab = -1;
            CustomMenu::Screens::CloseKeybind();
            CustomMenu::Screens::ResetTextEditor();
            CustomMenu::Screens::ClosePopup();
        } else if (currentVisible && charsInitializedNow && !lastCharsInitialized) {
            RefreshLocalData();

            auto crColorManaged = [&](int player)->bool {
                if (player == 1) {
                    if (!displayData.p1ContinuousRecoveryEnabled) return false;
                    if (displayData.p1RecoveryRfMode == 3 || displayData.p1RecoveryRfMode == 4) return true;
                    if (displayData.p1RecoveryRfMode == 5 && displayData.p1RecoveryRfForceBlueIC) return true;
                    return false;
                } else {
                    if (!displayData.p2ContinuousRecoveryEnabled) return false;
                    if (displayData.p2RecoveryRfMode == 3 || displayData.p2RecoveryRfMode == 4) return true;
                    if (displayData.p2RecoveryRfMode == 5 && displayData.p2RecoveryRfForceBlueIC) return true;
                    return false;
                }
            };
            bool p1Managed = IsRFFreezeColorManaging(1) || crColorManaged(1);
            bool p2Managed = IsRFFreezeColorManaging(2) || crColorManaged(2);
            if (!p1Managed || !p2Managed) {
                if (!p1Managed && !p2Managed) {
                    SetICColorDirect(displayData.p1BlueIC, displayData.p2BlueIC);
                } else if (!p1Managed) {
                    SetICColorPlayer(1, displayData.p1BlueIC);
                } else if (!p2Managed) {
                    SetICColorPlayer(2, displayData.p2BlueIC);
                }
            }
        }
        lastVisible = currentVisible;
        lastCharsInitialized = charsInitializedNow;

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const float boundsW = (viewport->Size.x < kGameClientWidth) ? viewport->Size.x : kGameClientWidth;
        const float boundsH = (viewport->Size.y < kGameClientHeight) ? viewport->Size.y : kGameClientHeight;
        const float margin = 12.0f;
        const float minW = (boundsW < 380.0f * scale) ? boundsW : 380.0f * scale;
        const float minH = (boundsH < 240.0f * scale) ? boundsH : 240.0f * scale;
        ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + margin, viewport->Pos.y + margin), ImGuiCond_Appearing);
        ImGui::SetNextWindowSize(ImVec2(boundsW - margin * 2.0f, boundsH - margin * 2.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSizeConstraints(ImVec2(minW, minH), ImVec2(boundsW, boundsH));
        if (s_requestInitialNavFocus) {
            ImGui::SetNextWindowFocus();
        }

        const ImGuiWindowFlags winFlags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        if (ImGui::Begin("EFZ Training Mode v" EFZ_TRAINING_MODE_VERSION "###EfzExtendedPractice", nullptr, winFlags)) {
            ImGui::SetWindowFontScale(1.0f);
            ClampMainWindowToClientBounds();

            const ImVec2 wpos = ImGui::GetWindowPos();
            const ImVec2 wsize = ImGui::GetWindowSize();
            ImGuiImpl::SetOverlayCenter(ImVec2(wpos.x + wsize.x * 0.5f, wpos.y + wsize.y * 0.5f));
            if (ImGuiImpl::ConsumeOverlayFocusRequest()) {
                ImGui::SetWindowFocus();
                s_requestInitialNavFocus = true;
            }

            if (guiState.requestedTab >= 0) {
                guiState.currentTab = guiState.requestedTab;
                guiState.requestedTab = -1;
            }
            if (guiState.currentTab < 0 || guiState.currentTab > 5) guiState.currentTab = 0;

            const bool dialogOpen = CustomMenu::Screens::IsKeybindActive() || CustomMenu::Screens::IsTextEditorActive();
            ImGui::BeginDisabled(dialogOpen);

            if (guiState.requestedMainMenuSubTab >= 0) { guiState.mainMenuSubTab = guiState.requestedMainMenuSubTab; guiState.requestedMainMenuSubTab = -1; }
            if (guiState.requestedAutoActionSubTab >= 0) { guiState.autoActionSubTab = guiState.requestedAutoActionSubTab; guiState.requestedAutoActionSubTab = -1; }
            if (guiState.requestedHelpSubTab >= 0) { guiState.helpSubTab = guiState.requestedHelpSubTab; guiState.requestedHelpSubTab = -1; }

            {
                const char* labels[IM_ARRAYSIZE(kNav)];
                int wanted = 0;
                for (int i = 0; i < IM_ARRAYSIZE(kNav); ++i) {
                    labels[i] = kNav[i].label;
                    if (kNav[i].tab == guiState.currentTab) wanted = i;
                }
                static TabState state;
                const int picked = TabStrip("##Tabs", labels, IM_ARRAYSIZE(kNav), wanted, state);
                if (picked != wanted) guiState.currentTab = kNav[picked].tab;
            }

            const NavEntry& nav = ActiveNav();
            int& sub = SubIndex(nav.tab);
            if (sub < 0 || sub >= nav.paneCount) sub = 0;
            if (nav.paneCount > 1) {
                const char* labels[8];
                for (int s = 0; s < nav.paneCount; ++s) labels[s] = nav.panes[s].label;
                static TabState states[6];
                char id[16];
                _snprintf_s(id, sizeof(id), _TRUNCATE, "##Sub%d", nav.tab);
                sub = TabStrip(id, labels, nav.paneCount, sub, states[nav.tab]);
            }

            if (s_shownTab != nav.tab || s_shownSub != sub) {
                if (s_shownTab != -1) { s_drill.clear(); s_scrollToTop = true; }
                s_shownTab = nav.tab;
                s_shownSub = sub;
                if (nav.tab == 3) CustomMenu::OpenPaletteEditor(0, true);
                else if (CustomMenu::PaletteEditorPanel::IsHosted()) CustomMenu::PaletteEditorPanel::Close();
            }

            if (!s_drill.empty()) {
                ImGuiIO& io = ImGui::GetIO();
                bool back = ImGui::ArrowButton("##back", ImGuiDir_Left);
                if (!dialogOpen && !io.WantTextInput && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) &&
                    (ImGui::IsKeyPressed(ImGuiKey_Backspace, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))) {
                    back = true;
                }
                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();
                Ui::TextDisabled("%s", Ui::Tr(nav.paneCount > 0 ? nav.panes[sub].label : nav.label));
                for (const DrillLevel& level : s_drill) {
                    ImGui::SameLine();
                    Ui::TextDisabled(">");
                    ImGui::SameLine();
                    if (&level == &s_drill.back()) ImGui::TextUnformatted(TrLabel(level.title));
                    else Ui::TextDisabled("%s", TrLabel(level.title));
                }
                if (back) {
                    s_drill.pop_back();
                    s_scrollToTop = true;
                }
            }

            const float helpH = floorf(ImGui::GetTextLineHeightWithSpacing() * 2.0f);
            const float below = helpH + ImGui::GetFrameHeight() + style.ItemSpacing.y * 3.0f + 1.0f;
            const std::string helpShown = s_help;
            s_help.clear();
            if (s_scrollToTop) ImGui::SetNextWindowScroll(ImVec2(0.0f, 0.0f));
            s_scrollToTop = false;
            if (ImGui::BeginChild("##MainContent", ImVec2(0.0f, -below), ImGuiChildFlags_Borders)) {
                RenderPage(nav);
            }
            ImGui::EndChild();

            if (ImGui::BeginChild("##Help", ImVec2(0.0f, helpH), ImGuiChildFlags_None,
                                  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav)) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextUnformatted(helpShown.c_str());
                ImGui::PopTextWrapPos();
                ImGui::PopStyleColor();
            }
            ImGui::EndChild();
            ImGui::Separator();

            bool doApply=false, doRefresh=false, doExit=false;
            const auto& cfg = Config::GetSettings();
            HWND hwnd = FindEFZWindow();
            if (hwnd && GetForegroundWindow()==hwnd && !dialogOpen && !ImGui::GetIO().WantTextInput) {
                static SHORT lastAccept=0, lastRefresh=0, lastExit=0;
                SHORT curAccept = GetAsyncKeyState(cfg.uiAcceptKey);
                SHORT curRefresh = GetAsyncKeyState(cfg.uiRefreshKey);
                SHORT curExit = GetAsyncKeyState(cfg.uiExitKey);
                if ((curAccept & 0x8000) && !(lastAccept & 0x8000)) doApply = true;
                if ((curRefresh & 0x8000) && !(lastRefresh & 0x8000)) doRefresh = true;
                if ((curExit & 0x8000) && !(lastExit & 0x8000)) doExit = true;
                lastAccept = curAccept; lastRefresh = curRefresh; lastExit = curExit;
            }

            const std::string applyLabel = I18n::TrFormat("Apply (%s)", GetKeyName(cfg.uiAcceptKey).c_str()) + "###footerApply";
            const std::string refreshLabel = I18n::TrFormat("Refresh (%s)", GetKeyName(cfg.uiRefreshKey).c_str()) + "###footerRefresh";
            const std::string exitLabel = I18n::TrFormat("Exit (%s)", GetKeyName(cfg.uiExitKey).c_str()) + "###footerExit";
            const bool bApply = ImGui::Button(applyLabel.c_str());
            if (bApply || doApply) { ApplyImGuiSettings(); DirectDrawHook::AddMessage("Applied", "FOOTER", RGB(180,255,180), 1000, 0, 60); }
            ImGui::SameLine();
            const bool bRefresh = ImGui::Button(refreshLabel.c_str());
            if (bRefresh || doRefresh) { RefreshLocalData(); DirectDrawHook::AddMessage("Refreshed", "FOOTER", RGB(180,220,255), 1000, 0, 60); }
            ImGui::SameLine();
            const bool bExit = ImGui::Button(exitLabel.c_str());
            if (bExit || doExit) { ImGuiImpl::ToggleVisibility(); }

            ImGui::SameLine();
            const char* backText = Ui::Tr("Return to custom menu");
            const float backX = wsize.x - style.WindowPadding.x - (ImGui::CalcTextSize(backText).x + style.FramePadding.x * 2.0f);
            if (backX > ImGui::GetCursorPosX()) ImGui::SetCursorPosX(backX);
            if (ImGui::Button((std::string(backText) + "###footerCustomMenu").c_str())) {
                if (CustomMenu::PaletteEditorPanel::IsHosted()) CustomMenu::PaletteEditorPanel::Close();
                Config::SetSetting("General", "useCustomMenu", "1");
                CustomMenu::Input::ResetEdges();
            }
            if (ImGui::IsItemHovered()) {
                Ui::SetTooltip("Switch back to the default EFZ-style menu.");
            }
            ImGui::EndDisabled();
        }
        ImGui::End();

        if (CustomMenu::Screens::IsKeybindActive() || CustomMenu::Screens::IsTextEditorActive()) {
            CustomMenu::Screens::ScreenLayout dialog{};
            dialog.panelX = viewport->Pos.x;
            dialog.contentX = viewport->Pos.x + 28.0f;
            dialog.contentW = kGameClientWidth - 56.0f;
            dialog.contentTopY = viewport->Pos.y + 40.0f;
            dialog.contentBottomY = viewport->Pos.y + boundsH - 40.0f;
            dialog.inputEnabled = true;
            CustomMenu::Screens::TickKeybindIfActive(ImGui::GetForegroundDrawList(), dialog);
            CustomMenu::Screens::TickTextDialogsIfActive(dialog);
        }

        style = savedStyle;
    }

    bool ShouldShowCharacterSettings() {
        bool p1IsIkumi = guiState.localData.p1CharID == CHAR_ID_IKUMI;
        bool p2IsIkumi = guiState.localData.p2CharID == CHAR_ID_IKUMI;
        
        return p1IsIkumi || p2IsIkumi;
    }

    void RefreshLocalData() {
        guiState.localData = displayData;

        uintptr_t base = GetEFZBase();
        if (!base) {
            LogOut("[IMGUI] RefreshLocalData: Couldn't get base address; using display defaults", true);
            return;
        }

        if (!AreCharactersInitialized()) {
            LogOut("[IMGUI] RefreshLocalData: Characters not initialized; using display defaults", true);
            return;
        }

        uintptr_t p1Base = 0, p2Base = 0;
        SafeReadMemory(base + EFZ_BASE_OFFSET_P1, &p1Base, sizeof(p1Base));
        SafeReadMemory(base + EFZ_BASE_OFFSET_P2, &p2Base, sizeof(p2Base));
        if (!p1Base || !p2Base) {
            LogOut("[IMGUI] RefreshLocalData: Player base ptr(s) unavailable; using display defaults", true);
            return;
        }

        {
            SafeReadMemory(p1Base + HP_OFFSET, &guiState.localData.hp1, sizeof(int));
            unsigned short m1 = 0; SafeReadMemory(p1Base + METER_OFFSET, &m1, sizeof(m1)); guiState.localData.meter1 = (int)m1;
            SafeReadMemory(p1Base + RF_OFFSET, &guiState.localData.rf1, sizeof(double));
            SafeReadMemory(p1Base + XPOS_OFFSET, &guiState.localData.x1, sizeof(double));
            SafeReadMemory(p1Base + YPOS_OFFSET, &guiState.localData.y1, sizeof(double));
            memset(guiState.localData.p1CharName, 0, sizeof(guiState.localData.p1CharName));
            SafeReadMemory(p1Base + CHARACTER_NAME_OFFSET, guiState.localData.p1CharName, sizeof(guiState.localData.p1CharName) - 1);
        }

        {
            SafeReadMemory(p2Base + HP_OFFSET, &guiState.localData.hp2, sizeof(int));
            unsigned short m2 = 0; SafeReadMemory(p2Base + METER_OFFSET, &m2, sizeof(m2)); guiState.localData.meter2 = (int)m2;
            SafeReadMemory(p2Base + RF_OFFSET, &guiState.localData.rf2, sizeof(double));
            SafeReadMemory(p2Base + XPOS_OFFSET, &guiState.localData.x2, sizeof(double));
            SafeReadMemory(p2Base + YPOS_OFFSET, &guiState.localData.y2, sizeof(double));
            memset(guiState.localData.p2CharName, 0, sizeof(guiState.localData.p2CharName));
            SafeReadMemory(p2Base + CHARACTER_NAME_OFFSET, guiState.localData.p2CharName, sizeof(guiState.localData.p2CharName) - 1);
        }

          LogOut("[IMGUI] Read character names: P1=" + std::string(guiState.localData.p1CharName) + 
              ", P2=" + std::string(guiState.localData.p2CharName), true);
        
          CharacterSettings::UpdateCharacterIDs(guiState.localData);
    
    CharacterSettings::ReadCharacterValues(base, guiState.localData);

    auto ScanMaiGhost = [&](int playerIdx){
        if (!((playerIdx==1 && guiState.localData.p1CharID==CHAR_ID_MAI) || (playerIdx==2 && guiState.localData.p2CharID==CHAR_ID_MAI))) return;
        uintptr_t pBase = ResolvePointer(base, (playerIdx==1)?EFZ_BASE_OFFSET_P1:EFZ_BASE_OFFSET_P2, 0);
        double nanv = std::numeric_limits<double>::quiet_NaN();
        double gx = nanv, gy = nanv;
        if (pBase) {
            for (int i=0;i<MAI_GHOST_SLOT_MAX_SCAN;i++) {
                uintptr_t slot = pBase + MAI_GHOST_SLOTS_BASE + (uintptr_t)i*MAI_GHOST_SLOT_STRIDE;
                unsigned short id=0; if (!SafeReadMemory(slot + MAI_GHOST_SLOT_ID_OFFSET, &id, sizeof(id))) break;
                if (id == 401) {
                    SafeReadMemory(slot + MAI_GHOST_SLOT_X_OFFSET, &gx, sizeof(double));
                    SafeReadMemory(slot + MAI_GHOST_SLOT_Y_OFFSET, &gy, sizeof(double));
                    break;
                }
            }
        }
        if (playerIdx==1) { guiState.localData.p1MaiGhostX = gx; guiState.localData.p1MaiGhostY = gy; }
        else { guiState.localData.p2MaiGhostX = gx; guiState.localData.p2MaiGhostY = gy; }
    }; ScanMaiGhost(1); ScanMaiGhost(2);

        auto ScanMichiru = [&](int playerIdx){
            if (!((playerIdx==1 && guiState.localData.p1CharID==CHAR_ID_MINAGI) || (playerIdx==2 && guiState.localData.p2CharID==CHAR_ID_MINAGI))) return;
            uintptr_t pBase = ResolvePointer(base, (playerIdx==1)?EFZ_BASE_OFFSET_P1:EFZ_BASE_OFFSET_P2, 0);
            double nanv = std::numeric_limits<double>::quiet_NaN();
            double mx = nanv, my = nanv;
            if (pBase) {
                for (int i=0;i<MINAGI_PUPPET_SLOT_MAX_SCAN;i++) {
                    uintptr_t slot = pBase + MINAGI_PUPPET_SLOTS_BASE + (uintptr_t)i*MINAGI_PUPPET_SLOT_STRIDE;
                    unsigned short id=0; if (!SafeReadMemory(slot + MINAGI_PUPPET_SLOT_ID_OFFSET, &id, sizeof(id))) break;
                    if (id == MINAGI_PUPPET_ENTITY_ID || id == 401) {
                        SafeReadMemory(slot + MINAGI_PUPPET_SLOT_X_OFFSET, &mx, sizeof(double));
                        SafeReadMemory(slot + MINAGI_PUPPET_SLOT_Y_OFFSET, &my, sizeof(double));
                        break;
                    }
                }
            }
            if (playerIdx==1) { guiState.localData.p1MinagiPuppetX = mx; guiState.localData.p1MinagiPuppetY = my; }
            else { guiState.localData.p2MinagiPuppetX = mx; guiState.localData.p2MinagiPuppetY = my; }
        }; ScanMichiru(1); ScanMichiru(2);

        int p1ICValue = 0, p2ICValue = 0;
        SafeReadMemory(ResolvePointer(base, EFZ_BASE_OFFSET_P1, IC_COLOR_OFFSET), &p1ICValue, sizeof(int));
        SafeReadMemory(ResolvePointer(base, EFZ_BASE_OFFSET_P2, IC_COLOR_OFFSET), &p2ICValue, sizeof(int));
        
        // IC color: 1=Blue, 0=Red.
        guiState.localData.p1BlueIC = (p1ICValue == 1);
        guiState.localData.p2BlueIC = (p2ICValue == 1);

        LogOut("[IMGUI] Refreshed local data from game memory. IC Colors: P1=" + 
               std::to_string(p1ICValue) + ", P2=" + std::to_string(p2ICValue), true);

    guiState.localData.triggerAfterBlock   = triggerAfterBlockEnabled.load();
    guiState.localData.triggerOnWakeup     = triggerOnWakeupEnabled.load();
    guiState.localData.triggerAfterHitstun = triggerAfterHitstunEnabled.load();
    guiState.localData.triggerAfterAirtech = triggerAfterAirtechEnabled.load();
    guiState.localData.triggerOnRG         = triggerOnRGEnabled.load();
    guiState.localData.randomizeTriggers   = triggerRandomizeEnabled.load();

    guiState.localData.autoAction = HasAnyAutoActionTriggerEnabled(guiState.localData);
    guiState.localData.autoActionPlayer = ResolveAutoActionTargetPlayer();

    guiState.localData.delayAfterBlock     = triggerAfterBlockDelay.load();
    guiState.localData.delayOnWakeup       = triggerOnWakeupDelay.load();
    guiState.localData.delayAfterHitstun   = triggerAfterHitstunDelay.load();
    guiState.localData.delayAfterAirtech   = triggerAfterAirtechDelay.load();
    guiState.localData.delayOnRG           = triggerOnRGDelay.load();

    guiState.localData.actionAfterBlock    = triggerAfterBlockAction.load();
    guiState.localData.actionOnWakeup      = triggerOnWakeupAction.load();
    guiState.localData.actionAfterHitstun  = triggerAfterHitstunAction.load();
    guiState.localData.actionAfterAirtech  = triggerAfterAirtechAction.load();
    guiState.localData.actionOnRG          = triggerOnRGAction.load();

    guiState.localData.chargeAfterBlock   = triggerAfterBlockCharge.load();
    guiState.localData.chargeOnWakeup     = triggerOnWakeupCharge.load();
    guiState.localData.chargeAfterHitstun = triggerAfterHitstunCharge.load();
    guiState.localData.chargeAfterAirtech = triggerAfterAirtechCharge.load();
    guiState.localData.chargeOnRG         = triggerOnRGCharge.load();

    guiState.localData.afterBlockActionPoolMask   = triggerAfterBlockActionPoolMask.load();
    guiState.localData.onWakeupActionPoolMask     = triggerOnWakeupActionPoolMask.load();
    guiState.localData.afterHitstunActionPoolMask = triggerAfterHitstunActionPoolMask.load();
    guiState.localData.afterAirtechActionPoolMask = triggerAfterAirtechActionPoolMask.load();
    guiState.localData.onRGActionPoolMask         = triggerOnRGActionPoolMask.load();
    guiState.localData.afterBlockActionPoolMaskLo   = triggerAfterBlockActionPoolMaskLo.load();
    guiState.localData.afterBlockActionPoolMaskHi   = triggerAfterBlockActionPoolMaskHi.load();
    guiState.localData.onWakeupActionPoolMaskLo     = triggerOnWakeupActionPoolMaskLo.load();
    guiState.localData.onWakeupActionPoolMaskHi     = triggerOnWakeupActionPoolMaskHi.load();
    guiState.localData.afterHitstunActionPoolMaskLo = triggerAfterHitstunActionPoolMaskLo.load();
    guiState.localData.afterHitstunActionPoolMaskHi = triggerAfterHitstunActionPoolMaskHi.load();
    guiState.localData.afterAirtechActionPoolMaskLo = triggerAfterAirtechActionPoolMaskLo.load();
    guiState.localData.afterAirtechActionPoolMaskHi = triggerAfterAirtechActionPoolMaskHi.load();
    guiState.localData.onRGActionPoolMaskLo         = triggerOnRGActionPoolMaskLo.load();
    guiState.localData.onRGActionPoolMaskHi         = triggerOnRGActionPoolMaskHi.load();
    guiState.localData.afterBlockUseActionPool    = triggerAfterBlockUsePool.load();
    guiState.localData.onWakeupUseActionPool      = triggerOnWakeupUsePool.load();
    guiState.localData.afterHitstunUseActionPool  = triggerAfterHitstunUsePool.load();
    guiState.localData.afterAirtechUseActionPool  = triggerAfterAirtechUsePool.load();
    guiState.localData.onRGUseActionPool          = triggerOnRGUsePool.load();
    for (int i = 0; i < MAX_ACTION_POOL_OPTIONS; ++i) {
        guiState.localData.afterBlockActionPoolDelays[i]   = g_afterBlockActionPoolDelays[i];
        guiState.localData.onWakeupActionPoolDelays[i]     = g_onWakeupActionPoolDelays[i];
        guiState.localData.afterHitstunActionPoolDelays[i] = g_afterHitstunActionPoolDelays[i];
        guiState.localData.afterAirtechActionPoolDelays[i] = g_afterAirtechActionPoolDelays[i];
        guiState.localData.onRGActionPoolDelays[i]         = g_onRGActionPoolDelays[i];
        guiState.localData.afterBlockActionPoolCharges[i]   = g_afterBlockActionPoolCharges[i];
        guiState.localData.onWakeupActionPoolCharges[i]     = g_onWakeupActionPoolCharges[i];
        guiState.localData.afterHitstunActionPoolCharges[i] = g_afterHitstunActionPoolCharges[i];
        guiState.localData.afterAirtechActionPoolCharges[i] = g_afterAirtechActionPoolCharges[i];
        guiState.localData.onRGActionPoolCharges[i]         = g_onRGActionPoolCharges[i];
    }

    guiState.localData.customAfterBlock    = triggerAfterBlockCustomID.load();
    guiState.localData.customOnWakeup      = triggerOnWakeupCustomID.load();
    guiState.localData.customAfterHitstun  = triggerAfterHitstunCustomID.load();
    guiState.localData.customAfterAirtech  = triggerAfterAirtechCustomID.load();
    guiState.localData.customOnRG          = triggerOnRGCustomID.load();

    guiState.localData.strengthAfterBlock    = triggerAfterBlockStrength.load();
    guiState.localData.strengthOnWakeup      = triggerOnWakeupStrength.load();
    guiState.localData.strengthAfterHitstun  = triggerAfterHitstunStrength.load();
    guiState.localData.strengthAfterAirtech  = triggerAfterAirtechStrength.load();
    guiState.localData.strengthOnRG          = triggerOnRGStrength.load();

    guiState.localData.macroSlotAfterBlock   = triggerAfterBlockMacroSlot.load();
    guiState.localData.macroSlotOnWakeup     = triggerOnWakeupMacroSlot.load();
    guiState.localData.macroSlotAfterHitstun = triggerAfterHitstunMacroSlot.load();
    guiState.localData.macroSlotAfterAirtech = triggerAfterAirtechMacroSlot.load();
    guiState.localData.macroSlotOnRG         = triggerOnRGMacroSlot.load();

    }

    void ApplyImGuiSettings() {
        if (g_featuresEnabled.load()) {
            bool charsInit = AreCharactersInitialized();
            LogOut("[IMGUI_GUI] Applying settings from ImGui interface (charsInit=" + std::string(charsInit ? "Y" : "N") +
                   ", P1CharID=" + std::to_string(guiState.localData.p1CharID) +
                   ", P2CharID=" + std::to_string(guiState.localData.p2CharID) + ")", detailedLogging.load());

            DisplayData updatedData = guiState.localData;
            if (updatedData.p1RumiInfiniteShinai) updatedData.p1RumiBarehanded = false;
            if (updatedData.p2RumiInfiniteShinai) updatedData.p2RumiBarehanded = false;
        if (updatedData.p1RumiInfiniteKimchi) { updatedData.p1RumiKimchiActive = true; updatedData.p1RumiKimchiTimer = RUMI_KIMCHI_TARGET; }
        if (updatedData.p2RumiInfiniteKimchi) { updatedData.p2RumiKimchiActive = true; updatedData.p2RumiKimchiTimer = RUMI_KIMCHI_TARGET; }
            displayData = updatedData;

         displayData.p1AkikoShowCleanHit = updatedData.p1AkikoShowCleanHit;
         displayData.p2AkikoShowCleanHit = updatedData.p2AkikoShowCleanHit;
         LogOut("[IMGUI_GUI] CleanHit flags applied: P1=" + std::to_string((int)displayData.p1AkikoShowCleanHit) +
             " P2=" + std::to_string((int)displayData.p2AkikoShowCleanHit), detailedLogging.load());

            displayData.p1RumiInfiniteShinai = updatedData.p1RumiInfiniteShinai;
            displayData.p2RumiInfiniteShinai = updatedData.p2RumiInfiniteShinai;
            
            DoppelTech::SetMode(1, displayData.p1DoppelTechMode);
            DoppelTech::SetMode(2, displayData.p2DoppelTechMode);
            DoppelTech::SetStage(1, displayData.p1DoppelTechStage);
            DoppelTech::SetStage(2, displayData.p2DoppelTechStage);

            {
                const int sayuriIdxP1 = SayuriCounter::ValidateChoiceIndex(1, displayData.p1SayuriMemoryChoice);
                const int sayuriIdxP2 = SayuriCounter::ValidateChoiceIndex(2, displayData.p2SayuriMemoryChoice);
                displayData.p1SayuriMemoryChoice = sayuriIdxP1;
                displayData.p2SayuriMemoryChoice = sayuriIdxP2;
                guiState.localData.p1SayuriMemoryChoice = sayuriIdxP1;
                guiState.localData.p2SayuriMemoryChoice = sayuriIdxP2;
                SayuriCounter::SetMemory(1, sayuriIdxP1, SayuriCounter::MoveIdForChoice(1, sayuriIdxP1));
                SayuriCounter::SetMemory(2, sayuriIdxP2, SayuriCounter::MoveIdForChoice(2, sayuriIdxP2));
            }
            SayuriCounter::SetCutter(1, displayData.p1SayuriCutterMode);
            SayuriCounter::SetCutter(2, displayData.p2SayuriCutterMode);
            SayuriCounter::SetAutoCutter(1, displayData.p1SayuriAutoCutter);
            SayuriCounter::SetAutoCutter(2, displayData.p2SayuriAutoCutter);
            SayuriCounter::SetAutoCutterDelay(1, displayData.p1SayuriAutoCutterDelay);
            SayuriCounter::SetAutoCutterDelay(2, displayData.p2SayuriAutoCutterDelay);
            TimerFreeze::SetRequested(TimerFreeze::AkikoCurse, 1, displayData.p1AkikoFreezeCurse);
            TimerFreeze::SetRequested(TimerFreeze::AkikoCurse, 2, displayData.p2AkikoFreezeCurse);
            TimerFreeze::SetRequested(TimerFreeze::AkikoTimeslow, 1, displayData.p1AkikoInfiniteTimeslow);
            TimerFreeze::SetRequested(TimerFreeze::AkikoTimeslow, 2, displayData.p2AkikoInfiniteTimeslow);
            TimerFreeze::SetRequested(TimerFreeze::MizukaFinalMemory, 1, displayData.p1MizukaFreezeFm);
            TimerFreeze::SetRequested(TimerFreeze::MizukaFinalMemory, 2, displayData.p2MizukaFreezeFm);

            autoAirtechEnabled.store(displayData.autoAirtech);
            autoAirtechDirection.store(displayData.airtechDirection);
            autoAirtechDelay.store(displayData.airtechDelay);
            autoJumpEnabled.store(displayData.autoJump);
            jumpDirection.store(displayData.jumpDirection);
            jumpTarget.store(displayData.jumpTarget);

            displayData.autoAction = HasAnyAutoActionTriggerEnabled(displayData);
            displayData.autoActionPlayer = ResolveAutoActionTargetPlayer();
            autoActionEnabled.store(displayData.autoAction);
            autoActionPlayer.store(displayData.autoActionPlayer);

            triggerAfterBlockEnabled.store(displayData.triggerAfterBlock);
            triggerOnWakeupEnabled.store(displayData.triggerOnWakeup);
            triggerAfterHitstunEnabled.store(displayData.triggerAfterHitstun);
            triggerAfterAirtechEnabled.store(displayData.triggerAfterAirtech);
            triggerOnRGEnabled.store(displayData.triggerOnRG);
            triggerRandomizeEnabled.store(displayData.randomizeTriggers);

            triggerAfterBlockDelay.store(displayData.delayAfterBlock);
            triggerOnWakeupDelay.store(displayData.delayOnWakeup);
            triggerAfterHitstunDelay.store(displayData.delayAfterHitstun);
            triggerAfterAirtechDelay.store(displayData.delayAfterAirtech);
            triggerOnRGDelay.store(displayData.delayOnRG);

            triggerAfterBlockAction.store(displayData.actionAfterBlock);
            triggerOnWakeupAction.store(displayData.actionOnWakeup);
            triggerAfterHitstunAction.store(displayData.actionAfterHitstun);
            triggerAfterAirtechAction.store(displayData.actionAfterAirtech);
            triggerOnRGAction.store(displayData.actionOnRG);

            triggerAfterBlockCharge.store(displayData.chargeAfterBlock);
            triggerOnWakeupCharge.store(displayData.chargeOnWakeup);
            triggerAfterHitstunCharge.store(displayData.chargeAfterHitstun);
            triggerAfterAirtechCharge.store(displayData.chargeAfterAirtech);
            triggerOnRGCharge.store(displayData.chargeOnRG);

            triggerAfterBlockActionPoolMask.store(displayData.afterBlockActionPoolMask);
            triggerOnWakeupActionPoolMask.store(displayData.onWakeupActionPoolMask);
            triggerAfterHitstunActionPoolMask.store(displayData.afterHitstunActionPoolMask);
            triggerAfterAirtechActionPoolMask.store(displayData.afterAirtechActionPoolMask);
            triggerOnRGActionPoolMask.store(displayData.onRGActionPoolMask);
            triggerAfterBlockActionPoolMaskLo.store(displayData.afterBlockActionPoolMaskLo);
            triggerAfterBlockActionPoolMaskHi.store(displayData.afterBlockActionPoolMaskHi);
            triggerOnWakeupActionPoolMaskLo.store(displayData.onWakeupActionPoolMaskLo);
            triggerOnWakeupActionPoolMaskHi.store(displayData.onWakeupActionPoolMaskHi);
            triggerAfterHitstunActionPoolMaskLo.store(displayData.afterHitstunActionPoolMaskLo);
            triggerAfterHitstunActionPoolMaskHi.store(displayData.afterHitstunActionPoolMaskHi);
            triggerAfterAirtechActionPoolMaskLo.store(displayData.afterAirtechActionPoolMaskLo);
            triggerAfterAirtechActionPoolMaskHi.store(displayData.afterAirtechActionPoolMaskHi);
            triggerOnRGActionPoolMaskLo.store(displayData.onRGActionPoolMaskLo);
            triggerOnRGActionPoolMaskHi.store(displayData.onRGActionPoolMaskHi);
            triggerAfterBlockUsePool.store(displayData.afterBlockUseActionPool);
            triggerOnWakeupUsePool.store(displayData.onWakeupUseActionPool);
            triggerAfterHitstunUsePool.store(displayData.afterHitstunUseActionPool);
            triggerAfterAirtechUsePool.store(displayData.afterAirtechUseActionPool);
            triggerOnRGUsePool.store(displayData.onRGUseActionPool);
            for (int i = 0; i < MAX_ACTION_POOL_OPTIONS; ++i) {
                g_afterBlockActionPoolDelays[i]   = displayData.afterBlockActionPoolDelays[i];
                g_onWakeupActionPoolDelays[i]     = displayData.onWakeupActionPoolDelays[i];
                g_afterHitstunActionPoolDelays[i] = displayData.afterHitstunActionPoolDelays[i];
                g_afterAirtechActionPoolDelays[i] = displayData.afterAirtechActionPoolDelays[i];
                g_onRGActionPoolDelays[i]         = displayData.onRGActionPoolDelays[i];
                g_afterBlockActionPoolCharges[i]   = displayData.afterBlockActionPoolCharges[i];
                g_onWakeupActionPoolCharges[i]     = displayData.onWakeupActionPoolCharges[i];
                g_afterHitstunActionPoolCharges[i] = displayData.afterHitstunActionPoolCharges[i];
                g_afterAirtechActionPoolCharges[i] = displayData.afterAirtechActionPoolCharges[i];
                g_onRGActionPoolCharges[i]         = displayData.onRGActionPoolCharges[i];
            }

            triggerAfterBlockCustomID.store(displayData.customAfterBlock);
            triggerOnWakeupCustomID.store(displayData.customOnWakeup);
            triggerAfterHitstunCustomID.store(displayData.customAfterHitstun);
            triggerAfterAirtechCustomID.store(displayData.customAfterAirtech);
            triggerOnRGCustomID.store(displayData.customOnRG);

            triggerAfterBlockStrength.store(displayData.strengthAfterBlock);
            triggerOnWakeupStrength.store(displayData.strengthOnWakeup);
            triggerAfterHitstunStrength.store(displayData.strengthAfterHitstun);
            triggerAfterAirtechStrength.store(displayData.strengthAfterAirtech);
            triggerOnRGStrength.store(displayData.strengthOnRG);

            triggerAfterBlockMacroSlot.store(displayData.macroSlotAfterBlock);
            triggerOnWakeupMacroSlot.store(displayData.macroSlotOnWakeup);
            triggerAfterHitstunMacroSlot.store(displayData.macroSlotAfterHitstun);
            triggerAfterAirtechMacroSlot.store(displayData.macroSlotAfterAirtech);
            triggerOnRGMacroSlot.store(displayData.macroSlotOnRG);

            PublishTriggerOptions(displayData);
            
            SyncFinalMemoryBypassForCurrentMode("ImGui Apply");

            if (displayData.p2ControlEnabled) {
                EnablePlayer2InPracticeMode();
            } else {
                DisablePlayer2InPracticeMode();
            }
            
            LogOut("[IMGUI_GUI] Applying character settings - Blood Mode: " + 
                   std::to_string(displayData.infiniteBloodMode) + 
                   ", Feather Mode: " + std::to_string(displayData.infiniteFeatherMode) +
                   ", Mishio Elem Inf: " + std::to_string(displayData.infiniteMishioElement) +
                   ", Mishio Awakened Inf: " + std::to_string(displayData.infiniteMishioAwakened) +
                   ", P1 Blue IC: " + std::to_string(displayData.p1BlueIC) + 
                   ", P2 Blue IC: " + std::to_string(displayData.p2BlueIC), detailedLogging.load());
            
            auto crColorManaged = [&](int player)->bool {
                if (player == 1) {
                    if (!displayData.p1ContinuousRecoveryEnabled) return false;
                    if (displayData.p1RecoveryRfMode == 3 || displayData.p1RecoveryRfMode == 4) return true;
                    if (displayData.p1RecoveryRfMode == 5 && displayData.p1RecoveryRfForceBlueIC) return true;
                    return false;
                } else {
                    if (!displayData.p2ContinuousRecoveryEnabled) return false;
                    if (displayData.p2RecoveryRfMode == 3 || displayData.p2RecoveryRfMode == 4) return true;
                    if (displayData.p2RecoveryRfMode == 5 && displayData.p2RecoveryRfForceBlueIC) return true;
                    return false;
                }
            };
            bool p1Managed = IsRFFreezeColorManaging(1) || crColorManaged(1);
            bool p2Managed = IsRFFreezeColorManaging(2) || crColorManaged(2);
            if (!p1Managed || !p2Managed) {
                if (!p1Managed && !p2Managed) {
                    SetICColorDirect(displayData.p1BlueIC, displayData.p2BlueIC);
                } else if (!p1Managed) {
                    SetICColorPlayer(1, displayData.p1BlueIC);
                } else if (!p2Managed) {
                    SetICColorPlayer(2, displayData.p2BlueIC);
                }
            }
            
            uintptr_t base = GetEFZBase();
            if (base) {
                bool deferred = false;
                if (displayData.p1CharID == CHAR_ID_NANASE) {
                    const PerFrameSample &uiSample = GetCurrentPerFrameSample();
                    short mv = uiSample.moveID1;
                    if (!uiSample.actionable1) deferred = true;
                }
                if (displayData.p2CharID == CHAR_ID_NANASE) {
                    const PerFrameSample &uiSample2 = GetCurrentPerFrameSample();
                    short mv = uiSample2.moveID2;
                    if (!uiSample2.actionable2) deferred = true;
                }
                LogOut("[IMGUI_GUI] Calling ApplyRuntimeSettings from ImGui (base!=0)", detailedLogging.load());
                ApplyRuntimeSettings(&displayData);

                CharacterSettings::TickCharacterEnforcements(base, displayData);
                if (deferred) {
                    LogOut("[IMGUI] Rumi mode change deferred; apply again when idle.", true);
                }
                UpdateTriggerOverlay();

                auto resolveTargets = [&](bool isP1){
                    struct T { int hp; int meter; double rf; bool bic; bool hpOn; bool meterOn; bool rfOn; bool wantRedIC; } t;
                    t = {0,0,0.0,false,false,false,false,false};
                    if (isP1) {
                        if (displayData.p1RecoveryHpMode > 0) {
                            t.hpOn = true;
                            if (displayData.p1RecoveryHpMode == 1) t.hp = MAX_HP;
                            else if (displayData.p1RecoveryHpMode == 2) t.hp = 3332;
                            else if (displayData.p1RecoveryHpMode == 3) t.hp = CLAMP(displayData.p1RecoveryHpCustom, 0, MAX_HP);
                        }
                        if (displayData.p1RecoveryMeterMode > 0) {
                            t.meterOn = true;
                            if (displayData.p1RecoveryMeterMode == 1) t.meter = 0;
                            else if (displayData.p1RecoveryMeterMode == 2) t.meter = 1000;
                            else if (displayData.p1RecoveryMeterMode == 3) t.meter = 2000;
                            else if (displayData.p1RecoveryMeterMode == 4) t.meter = 3000;
                            else if (displayData.p1RecoveryMeterMode == 5) t.meter = CLAMP(displayData.p1RecoveryMeterCustom, 0, MAX_METER);
                        }
                        if (displayData.p1RecoveryRfMode > 0) {
                            t.rfOn = true;
                            if (displayData.p1RecoveryRfMode == 1) t.rf = 0.0;
                            else if (displayData.p1RecoveryRfMode == 2) t.rf = 1000.0;
                            else if (displayData.p1RecoveryRfMode == 3) t.rf = 500.0;
                            else if (displayData.p1RecoveryRfMode == 4) t.rf = 999.0;
                            else if (displayData.p1RecoveryRfMode == 5) t.rf = (double)CLAMP((int)displayData.p1RecoveryRfCustom, 0, (int)MAX_RF);
                            if (displayData.p1RecoveryRfMode == 5) t.bic = displayData.p1RecoveryRfForceBlueIC; else t.bic = false;
                            t.wantRedIC = (displayData.p1RecoveryRfMode == 3 || displayData.p1RecoveryRfMode == 4);
                        }
                    } else {
                        if (displayData.p2RecoveryHpMode > 0) {
                            t.hpOn = true;
                            if (displayData.p2RecoveryHpMode == 1) t.hp = MAX_HP;
                            else if (displayData.p2RecoveryHpMode == 2) t.hp = 3332;
                            else if (displayData.p2RecoveryHpMode == 3) t.hp = CLAMP(displayData.p2RecoveryHpCustom, 0, MAX_HP);
                        }
                        if (displayData.p2RecoveryMeterMode > 0) {
                            t.meterOn = true;
                            if (displayData.p2RecoveryMeterMode == 1) t.meter = 0;
                            else if (displayData.p2RecoveryMeterMode == 2) t.meter = 1000;
                            else if (displayData.p2RecoveryMeterMode == 3) t.meter = 2000;
                            else if (displayData.p2RecoveryMeterMode == 4) t.meter = 3000;
                            else if (displayData.p2RecoveryMeterMode == 5) t.meter = CLAMP(displayData.p2RecoveryMeterCustom, 0, MAX_METER);
                        }
                        if (displayData.p2RecoveryRfMode > 0) {
                            t.rfOn = true;
                            if (displayData.p2RecoveryRfMode == 1) t.rf = 0.0;
                            else if (displayData.p2RecoveryRfMode == 2) t.rf = 1000.0;
                            else if (displayData.p2RecoveryRfMode == 3) t.rf = 500.0;
                            else if (displayData.p2RecoveryRfMode == 4) t.rf = 999.0;
                            else if (displayData.p2RecoveryRfMode == 5) t.rf = (double)CLAMP((int)displayData.p2RecoveryRfCustom, 0, (int)MAX_RF);
                            if (displayData.p2RecoveryRfMode == 5) t.bic = displayData.p2RecoveryRfForceBlueIC; else t.bic = false;
                            t.wantRedIC = (displayData.p2RecoveryRfMode == 3 || displayData.p2RecoveryRfMode == 4);
                        }
                    }
                    return t;
                };

                auto enforceForPlayer = [&](int p){
                    // CRITICAL: Never modify game memory during online mode
                    if (g_onlineModeActive.load()) return;
                    if (IsEngineRegenActive()) return;
                    bool enabled = (p==1) ? displayData.p1ContinuousRecoveryEnabled : displayData.p2ContinuousRecoveryEnabled;
                    if (!enabled) return;
                    uintptr_t p1B=0, p2B=0; SafeReadMemory(base + EFZ_BASE_OFFSET_P1, &p1B, sizeof(p1B)); SafeReadMemory(base + EFZ_BASE_OFFSET_P2, &p2B, sizeof(p2B));
                    if (!p1B || !p2B) return;
                    auto tg = resolveTargets(p==1);
                    bool wrote = false;
                    uintptr_t pB = (p==1)? p1B : p2B;
                    if (tg.hpOn) {
                        int tgt = CLAMP(tg.hp, 0, MAX_HP);
                        SafeWriteMemory(pB + HP_OFFSET, &tgt, sizeof(tgt));
                        SafeWriteMemory(pB + HP_BAR_OFFSET, &tgt, sizeof(tgt));
                        wrote = true;
                    }
                    if (tg.meterOn) {
                        WORD tgt = (WORD)CLAMP(tg.meter, 0, MAX_METER);
                        SafeWriteMemory(pB + METER_OFFSET, &tgt, sizeof(tgt));
                        wrote = true;
                    }
                    if (tg.rfOn && GetRFFreezeOrigin(p) != RFFreezeOrigin::ManualUI) {
                        double p1rf=0.0, p2rf=0.0;
                        SafeReadMemory(p1B + RF_OFFSET, &p1rf, sizeof(p1rf));
                        SafeReadMemory(p2B + RF_OFFSET, &p2rf, sizeof(p2rf));
                        if (p==1) p1rf = tg.rf; else p2rf = tg.rf;
                        (void)SetRFValuesDirect(p1rf, p2rf);
                        if (Config::GetSettings().freezeRFAfterContRec) {
                            StartRFFreezeOneFromCR(p, tg.rf);
                        }
                        if (tg.bic) {
                            int ic1=1, ic2=1; SafeReadMemory(p1B + IC_COLOR_OFFSET, &ic1, sizeof(ic1)); SafeReadMemory(p2B + IC_COLOR_OFFSET, &ic2, sizeof(ic2));
                            bool p1Blue = (p==1)? true : (ic1 != 0);
                            bool p2Blue = (p==2)? true : (ic2 != 0);
                            SetICColorDirect(p1Blue, p2Blue);
                        } else if (tg.wantRedIC) {
                            int ic1=0, ic2=0; SafeReadMemory(p1B + IC_COLOR_OFFSET, &ic1, sizeof(ic1)); SafeReadMemory(p2B + IC_COLOR_OFFSET, &ic2, sizeof(ic2));
                            bool p1Blue = (ic1 != 0), p2Blue = (ic2 != 0);
                            if ((p==1 && p1Blue) || (p==2 && p2Blue)) {
                                bool newP1Blue = (p==1) ? false : p1Blue;
                                bool newP2Blue = (p==2) ? false : p2Blue;
                                SetICColorDirect(newP1Blue, newP2Blue);
                            }
                        }
                    }
                    if (wrote) {
                        LogOut(std::string("[IMGUI][ContRec] One-shot restore for P") + (p==1?"1":"2"), detailedLogging.load());
                    }
                };

                if (!displayData.p1ContinuousRecoveryEnabled || displayData.p1RecoveryRfMode <= 0) { StopRFFreezeFromCR(1); }
                if (!displayData.p2ContinuousRecoveryEnabled || displayData.p2RecoveryRfMode <= 0) { StopRFFreezeFromCR(2); }

                enforceForPlayer(1);
                enforceForPlayer(2);
            } else {
                LogOut("[IMGUI_GUI] ApplyImGuiSettings: base=0; skipping ApplySettings/TickCharacterEnforcements", detailedLogging.load());
            }
        }
    }
}
    namespace ImGuiGui {
        static int TopTabLogicalToActual(int logicalIndex) {
            static const int map[6] = { 0, 1, 2, 3, 5, 4 };
            if (logicalIndex < 0) logicalIndex = 0; if (logicalIndex > 5) logicalIndex = 5;
            return map[logicalIndex];
        }
        static int TopTabActualToLogical(int actual) {
            switch (actual) {
                case 0: return 0;
                case 1: return 1;
                case 2: return 2;
                case 3: return 3;
                case 5: return 4;
                case 4: return 5;
                default: return 0;
            }
        }

        void RequestTopTabAbsolute(int logicalIndex) {
            if (logicalIndex < 0) logicalIndex = 0; if (logicalIndex > 5) logicalIndex = 5;
            guiState.requestedTab = TopTabLogicalToActual(logicalIndex);
        }

        void RequestTopTabCycle(int direction) {
            int curLogical = TopTabActualToLogical(guiState.currentTab);
            int next = (curLogical + (direction >= 0 ? 1 : -1));
            if (next < 0) next = 5; else if (next > 5) next = 0;
            guiState.requestedTab = TopTabLogicalToActual(next);
        }

        void RequestActiveSubTabCycle(int direction) {
            const NavEntry& nav = ActiveNav();
            if (nav.paneCount < 2) return;
            int& sub = SubIndex(nav.tab);
            sub = (sub + ((direction >= 0) ? 1 : nav.paneCount - 1)) % nav.paneCount;
        }
    }
