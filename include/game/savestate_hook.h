#pragma once

#include <cstdint>

namespace SavestateHook {
    bool Install();

    void Uninstall();

    bool TriggerSave();
    bool TriggerLoad();

    uint8_t BeginInlinePracticeHotkey(void* practiceController, int key);
    void EndInlinePracticeHotkey(uint8_t actionMask);

    bool IsInstalled();
    // Game thread only.
    void EnsureInstalled();

    unsigned int GetSaveCount();

    unsigned int GetLoadCount();
}
