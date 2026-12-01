#pragma once
#include "../include/utils/utilities.h"

#include <string>

namespace CharacterSettings {
    std::string GetCharacterName(int charID);

    std::string GetCharacterInternalName(int charID);
    
    int GetCharacterID(const std::string& name);
    
    bool IsCharacter(const std::string& name, int charID);
    
    void UpdateCharacterIDs(DisplayData& data);
    
    void ReadCharacterValues(uintptr_t base, DisplayData& data, bool forceRead = false);
    
    void ApplyCharacterValues(uintptr_t base, const DisplayData& data, bool forceApply = false);

    void TickCharacterEnforcements(uintptr_t base, const DisplayData& data);

    void ApplyRumiModeNow(int playerIndex, bool barehanded);

    void InvalidateAllCharacterPointerCaches();
}
