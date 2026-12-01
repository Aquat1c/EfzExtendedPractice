#pragma once

namespace DoppelTech {

enum Mode {
    MODE_OFF    = 0,
    MODE_NEVER  = 1,
    MODE_TECH_B = 2,
    MODE_TECH_C = 3,
    MODE_ALWAYS = 4,
    MODE_RANDOM = 5,
    MODE_COUNT  = 6
};

enum Stage {
    STAGE_ALL = 0,
    STAGE_1   = 1,
    STAGE_2   = 2,
    STAGE_3   = 3,
    STAGE_COUNT = 4
};

void SetMode(int playerNum, int mode);
void SetStage(int playerNum, int stage);
int  GetMode(int playerNum);
int  GetStage(int playerNum);

void Tick();

void ResetState();

}
