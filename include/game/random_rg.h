#pragma once
#include <atomic>

namespace RandomRG {
    void SetEnabled(bool enabled);
    bool IsEnabled();
    void Tick(short p1MoveId, short p2MoveId);
}
