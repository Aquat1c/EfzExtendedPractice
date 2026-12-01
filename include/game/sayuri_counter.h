#pragma once

namespace SayuriCounter {

enum MemoryChoice {
    MEMORY_OFF          = 0,
    MEMORY_NOTHING      = 1,
    MEMORY_LAST_BLOCKED = 2,
    kFirstMoveChoice    = 3
};

enum CutterMode {
    CUTTER_NORMAL       = 0,
    CUTTER_ALWAYS_READY = 1,
    CUTTER_COUNT        = 2
};

enum AutoCutterMode {
    AUTO_CUTTER_OFF   = 0,
    AUTO_CUTTER_ON    = 1,
    AUTO_CUTTER_COUNT = 2
};

// Picker list is owned by the menu/render thread; Tick() only uses the ID set through SetMemory().

void RefreshMoveChoices();

// playerNum is 1 or 2 and names the side SAYURI is on.
const char* const* MoveChoiceItems(int playerNum);
int  MoveChoiceCount(int playerNum);
int  MoveIdForChoice(int playerNum, int idx);
bool OpponentListAvailable(int playerNum);
bool MoveListTruncated(int playerNum);
int  ValidateChoiceIndex(int playerNum, int idx);

void SetMemory(int playerNum, int choiceIndex, int resolvedMoveId);
void SetCutter(int playerNum, int mode);
void SetAutoCutter(int playerNum, int mode);
void SetAutoCutterDelay(int playerNum, int visualFrames);
int  GetMemory(int playerNum);
int  GetCutter(int playerNum);
int  GetAutoCutter(int playerNum);
int  GetAutoCutterDelay(int playerNum);
constexpr int kAutoCutterDelayMax = 60;

void Tick();

void ResetState();

}
