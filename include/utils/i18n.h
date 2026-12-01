#pragma once

#include <string>

namespace I18n {

enum Language : int {
    English = 0,
    Japanese = 1,
};

void SetLanguage(Language language);
Language GetLanguage();

const char* Tr(const char* en);

// Translations must keep the same format specifiers in the same order.
std::string TrFormat(const char* enFormat, ...);

const unsigned short* JapaneseGlyphRanges();

}
