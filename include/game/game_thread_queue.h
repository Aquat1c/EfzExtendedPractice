#pragma once
#include <cstdint>

namespace GameThread {
    using Command = void (*)(uintptr_t arg);

    bool Post(Command cmd, uintptr_t arg = 0);
    void Drain();
    void Clear();

    int SyncPracticePatches(const char* reason);
}
