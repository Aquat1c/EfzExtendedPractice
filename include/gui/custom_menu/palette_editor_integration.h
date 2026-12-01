#pragma once
#include <string>

namespace CustomMenu {
namespace PaletteEditorPanel { struct Context; }
bool ReadPaletteContext(int player, PaletteEditorPanel::Context& context, std::string& error);
void OpenPaletteEditor(int player = 0, bool hosted = false);
void SyncPalettePreview();
void UpdatePalettePreview();
}
