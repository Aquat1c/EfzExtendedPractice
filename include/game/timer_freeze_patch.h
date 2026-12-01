#pragma once

namespace TimerFreeze {

enum Timer {
    AkikoCurse        = 0,
    AkikoTimeslow     = 1,
    MizukaFinalMemory = 2,
    kTimerCount       = 3
};

void SetRequested(Timer timer, int player, bool enabled);

bool IsRequested(Timer timer);

bool IsInstalled(Timer timer);

int SyncForCurrentMode(const char* reason = nullptr);

int ForceRestore(const char* reason = nullptr);

}
