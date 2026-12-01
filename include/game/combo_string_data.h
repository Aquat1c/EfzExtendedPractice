#pragma once

namespace ComboString {

enum class ActionKind : unsigned char {
    None,
    Fold,
    Route,
    Attack,
    Attempt,
};

struct NoteOverride {
    const char* character;
    short move;
    ActionKind kind;
    const char* note;
};

struct InPlaceRestart {
    const char* character;
    short move;
};

struct ContinuationEntry {
    const char* character;
    short move;
    short frame;
};

struct FrameLabel {
    const char* character;
    short move;
    short frame;
    const char* label;
};

struct HitstopLabel {
    const char* character;
    short move;
    short minHitstop;
    const char* label;
};

inline constexpr InPlaceRestart kInPlaceRestarts[] = {
    {"akiko", 258},
};

inline constexpr ContinuationEntry kContinuationEntries[] = {
    {"exnanase", 4, 7},
    {"nayuki", 268, 8},
    {"mizukab", 179, 7},
};

inline constexpr FrameLabel kFrameLabels[] = {
    {"akiko", 254, 3, "clean hit"},
    {"akiko", 254, 4, "partial clean hit"},
    {"akiko", 254, 5, "no clean hit"},
    {"akiko", 259, 4, "clean hit"},
    {"akiko", 259, 5, "no clean hit"},
};

inline constexpr HitstopLabel kHitstopLabels[] = {
    {"nanase", 252, 72, "clean hit"},
    {"nanase", 252, 1, "partial clean hit"},
    {"nanase", 306, 72, "clean hit"},
    {"nanase", 306, 1, "partial clean hit"},
};

inline constexpr NoteOverride kNoteOverrides[] = {
    {"akane", 211, ActionKind::Attack, "j.6C"},
    {"akane", 265, ActionKind::Attack, "C"},

    {"ayu", 40, ActionKind::Route, "j.S"},
    {"ayu", 210, ActionKind::Attack, "6B"},
    {"ayu", 211, ActionKind::Attack, "6C"},
    {"ayu", 212, ActionKind::Attack, "j.2C"},
    {"ayu", 213, ActionKind::Fold, ""},
    {"ayu", 214, ActionKind::Fold, ""},

    {"exnanase", 210, ActionKind::Attack, "6C"},
    {"exnanase", 320, ActionKind::None, ""},

    {"ikumi", 263, ActionKind::Attack, "41236C"},
    {"ikumi", 266, ActionKind::Attack, "236B"},
    {"ikumi", 267, ActionKind::Attack, "236C"},
    {"ikumi", 269, ActionKind::Attack, "236B"},
    {"ikumi", 270, ActionKind::Attack, "236C"},
    {"ikumi", 279, ActionKind::Attack, "214A"},
    {"ikumi", 282, ActionKind::Attack, "214A"},

    {"kanna", 17, ActionKind::Route, "j.6"},
    {"kanna", 18, ActionKind::Route, "j.3"},
    {"kanna", 19, ActionKind::Route, "j.4"},
    {"kanna", 20, ActionKind::Route, "j.1"},
    {"kanna", 165, ActionKind::Route, "j.6"},
    {"kanna", 166, ActionKind::Route, "j.4"},
    {"kanna", 306, ActionKind::Attack, "j.236236B"},

    {"kaori", 250, ActionKind::Route, "66"},
    {"kaori", 251, ActionKind::Route, "66"},
    {"kaori", 259, ActionKind::Attack, "66A"},
    {"kaori", 263, ActionKind::Attack, "66B"},
    {"kaori", 260, ActionKind::Attack, "66C"},
    {"kaori", 261, ActionKind::Attack, "662C"},

    {"mai", 210, ActionKind::Attack, "6A"},
    {"mai", 211, ActionKind::Attack, "6B"},
    {"mai", 212, ActionKind::Attack, "6C"},
    {"mai", 213, ActionKind::Attack, "6A"},
    {"mai", 214, ActionKind::Attack, "6B"},
    {"mai", 215, ActionKind::Attack, "6C"},
    {"mai", 216, ActionKind::Attack, "4C"},
    {"mai", 250, ActionKind::Attack, "j.623A"},
    {"mai", 251, ActionKind::Attack, "j.623B"},
    {"mai", 252, ActionKind::Attack, "j.623C"},

    {"makoto", 209, ActionKind::Attack, "j.2C"},
    {"makoto", 210, ActionKind::Attack, "6B"},
    {"makoto", 211, ActionKind::Attack, "j.C"},

    {"mayu", 210, ActionKind::Attack, "6B"},
    {"mayu", 211, ActionKind::Attack, "1B"},
    {"mayu", 262, ActionKind::Attack, "A"},
    {"mayu", 290, ActionKind::Attack, "236A"},

    {"mio", 17, ActionKind::Route, "j.S"},
    {"mio", 210, ActionKind::Attack, "5A"},
    {"mio", 242, ActionKind::Attack, "5A"},
    {"mio", 211, ActionKind::Attack, "5B"},
    {"mio", 213, ActionKind::Attack, "5C"},
    {"mio", 214, ActionKind::Attack, "2A"},
    {"mio", 243, ActionKind::Attack, "2A"},
    {"mio", 215, ActionKind::Attack, "2B"},
    {"mio", 216, ActionKind::Attack, "2C"},
    {"mio", 217, ActionKind::Attack, "j.A"},
    {"mio", 218, ActionKind::Attack, "j.B"},
    {"mio", 219, ActionKind::Attack, "j.C"},
    {"mio", 223, ActionKind::Attack, "j.2C"},
    {"mio", 224, ActionKind::Fold, ""},
    {"mio", 225, ActionKind::Attack, "6C"},
    {"mio", 227, ActionKind::Attack, "j.2B"},
    {"mio", 228, ActionKind::Attack, "4B"},
    {"mio", 229, ActionKind::Attack, "j.2C"},
    {"mio", 247, ActionKind::Attempt, "j.throw"},
    {"mio", 248, ActionKind::Attempt, "j.throw"},

    {"mishio", 262, ActionKind::Attack, "8X"},
    {"mishio", 263, ActionKind::Attack, "7X/9X"},
    {"mishio", 264, ActionKind::Attack, "4X/6X"},
    {"mishio", 265, ActionKind::Attack, "1X/3X"},
    {"mishio", 266, ActionKind::Attack, "2X"},
    {"mishio", 306, ActionKind::Attack, "8X"},
    {"mishio", 307, ActionKind::Attack, "7X/9X"},
    {"mishio", 308, ActionKind::Attack, "4X/6X"},
    {"mishio", 309, ActionKind::Attack, "1X/3X"},
    {"mishio", 310, ActionKind::Attack, "2X"},

    {"misuzu", 211, ActionKind::Attack, "6C"},
    {"misuzu", 255, ActionKind::Attack, "236C"},
    {"misuzu", 317, ActionKind::Fold, ""},

    {"mizukab", 162, ActionKind::Attack, "22S"},
    {"mizukab", 179, ActionKind::Route, "5S"},
    {"mizukab", 210, ActionKind::Attack, "j.6C"},
    {"mizukab", 235, ActionKind::Route, "662C"},

    {"nagamori", 215, ActionKind::Attack, "2C"},
    {"nagamori", 216, ActionKind::Attack, "6B"},
    {"nagamori", 278, ActionKind::Attack, "236A"},
    {"nagamori", 279, ActionKind::Attack, "236B"},

    {"nanase", 307, ActionKind::Attack, "4123641236S"},

    {"nayuki", 214, ActionKind::Attack, "C"},
    {"nayuki", 230, ActionKind::Attack, "66A"},
    {"nayuki", 231, ActionKind::Attack, "66B"},
    {"nayuki", 232, ActionKind::Attack, "66C"},

    {"sayuri", 256, ActionKind::Attack, "214A/B/C"},
    {"sayuri", 258, ActionKind::Attack, "A/B/C"},
    {"sayuri", 259, ActionKind::Attack, "j.412A"},
    {"sayuri", 260, ActionKind::Attack, "j.412B"},
    {"sayuri", 261, ActionKind::Attack, "j.412C"},

    {"shiori", 319, ActionKind::Fold, ""},
};

}
