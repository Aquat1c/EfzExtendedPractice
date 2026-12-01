#pragma once

// Render thread only: Label() hands out pointers into a small static ring.

#include "../3rdparty/imgui/imgui.h"
#include "../utils/i18n.h"

#include <cstdarg>
#include <cstring>
#include <string>
#include <vector>

namespace Ui {

inline const char* Tr(const char* text) { return text ? I18n::Tr(text) : text; }

// "Label##id" -> "<translation>###Label##id": the id stays the English label in every language.
inline const char* Label(const char* label) {
    if (!label || I18n::GetLanguage() == I18n::English) return label;
    const char* sep = std::strstr(label, "##");
    if (sep == label) return label;
    static std::string ring[16];
    static unsigned next = 0;
    std::string& out = ring[next++ & 15];
    const char* translated;
    if (sep) {
        out.assign(label, sep);
        translated = I18n::Tr(out.c_str());
        if (translated == out.c_str()) return label;
    } else {
        translated = I18n::Tr(label);
        if (translated == label) return label;
    }
    std::string built(translated);
    built += "###";
    built += label;
    out.swap(built);
    return out.c_str();
}

inline void Text(const char* fmt, ...) { va_list a; va_start(a, fmt); ImGui::TextV(Tr(fmt), a); va_end(a); }
inline void TextDisabled(const char* fmt, ...) { va_list a; va_start(a, fmt); ImGui::TextDisabledV(Tr(fmt), a); va_end(a); }
inline void TextWrapped(const char* fmt, ...) { va_list a; va_start(a, fmt); ImGui::TextWrappedV(Tr(fmt), a); va_end(a); }
inline void BulletText(const char* fmt, ...) { va_list a; va_start(a, fmt); ImGui::BulletTextV(Tr(fmt), a); va_end(a); }
inline void SetTooltip(const char* fmt, ...) { va_list a; va_start(a, fmt); ImGui::SetTooltipV(Tr(fmt), a); va_end(a); }
inline void TextColored(const ImVec4& col, const char* fmt, ...) {
    va_list a; va_start(a, fmt); ImGui::TextColoredV(col, Tr(fmt), a); va_end(a);
}
inline void TextUnformatted(const char* text, const char* textEnd = nullptr) {
    if (textEnd) ImGui::TextUnformatted(text, textEnd); else ImGui::TextUnformatted(Tr(text));
}
inline void SeparatorText(const char* label) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_CheckMark));
    ImGui::SeparatorText(Label(label));
    ImGui::PopStyleColor();
}

inline bool Button(const char* label, const ImVec2& size = ImVec2(0, 0)) { return ImGui::Button(Label(label), size); }
inline bool SmallButton(const char* label) { return ImGui::SmallButton(Label(label)); }
inline bool Checkbox(const char* label, bool* v) { return ImGui::Checkbox(Label(label), v); }
inline bool RadioButton(const char* label, bool active) { return ImGui::RadioButton(Label(label), active); }
inline bool RadioButton(const char* label, int* v, int vButton) { return ImGui::RadioButton(Label(label), v, vButton); }
inline bool Selectable(const char* label, bool selected = false, ImGuiSelectableFlags flags = 0,
                       const ImVec2& size = ImVec2(0, 0)) {
    return ImGui::Selectable(Label(label), selected, flags, size);
}
inline bool Selectable(const char* label, bool* selected, ImGuiSelectableFlags flags = 0,
                       const ImVec2& size = ImVec2(0, 0)) {
    return ImGui::Selectable(Label(label), selected, flags, size);
}
inline bool BeginTabItem(const char* label, bool* open = nullptr, ImGuiTabItemFlags flags = 0) {
    return ImGui::BeginTabItem(Label(label), open, flags);
}
inline bool BeginCombo(const char* label, const char* preview, ImGuiComboFlags flags = 0) {
    return ImGui::BeginCombo(Label(label), Tr(preview), flags);
}
inline bool Combo(const char* label, int* current, const char* const items[], int count, int height = -1) {
    static std::vector<const char*> translated;
    translated.resize(count > 0 ? static_cast<size_t>(count) : 0);
    for (int i = 0; i < count; ++i) translated[static_cast<size_t>(i)] = Tr(items[i]);
    return ImGui::Combo(Label(label), current, translated.data(), count, height);
}
inline bool SliderInt(const char* label, int* v, int lo, int hi, const char* format = "%d", ImGuiSliderFlags flags = 0) {
    return ImGui::SliderInt(Label(label), v, lo, hi, Tr(format), flags);
}
inline bool SliderFloat(const char* label, float* v, float lo, float hi, const char* format = "%.3f",
                        ImGuiSliderFlags flags = 0) {
    return ImGui::SliderFloat(Label(label), v, lo, hi, Tr(format), flags);
}
inline bool InputInt(const char* label, int* v, int step = 1, int stepFast = 100, ImGuiInputTextFlags flags = 0) {
    return ImGui::InputInt(Label(label), v, step, stepFast, flags);
}
inline bool InputFloat(const char* label, float* v, float step = 0.0f, float stepFast = 0.0f,
                       const char* format = "%.3f", ImGuiInputTextFlags flags = 0) {
    return ImGui::InputFloat(Label(label), v, step, stepFast, format, flags);
}
inline bool InputDouble(const char* label, double* v, double step = 0.0, double stepFast = 0.0,
                        const char* format = "%.6f", ImGuiInputTextFlags flags = 0) {
    return ImGui::InputDouble(Label(label), v, step, stepFast, format, flags);
}
inline bool InputText(const char* label, char* buf, size_t size, ImGuiInputTextFlags flags = 0) {
    return ImGui::InputText(Label(label), buf, size, flags);
}
inline void TableSetupColumn(const char* label, ImGuiTableColumnFlags flags = 0, float width = 0.0f, ImGuiID id = 0) {
    ImGui::TableSetupColumn(Label(label), flags, width, id);
}
inline void ProgressBar(float fraction, const ImVec2& size = ImVec2(-FLT_MIN, 0), const char* overlay = nullptr) {
    ImGui::ProgressBar(fraction, size, Tr(overlay));
}

}
