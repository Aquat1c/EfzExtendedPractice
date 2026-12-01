#pragma once

#include "../core/constants.h"

namespace KaoriRecoilDuckPolicy {

constexpr short kBackdashMove = GROUND_BACKWARD_DASH_ID;
constexpr short kDestinationMove = KAORI_RECOIL_DUCK_ID;
constexpr short kFirstWindowFrame = 4;
constexpr short kLastWindowFrame = 5;

inline bool IsBackdash(short move) {
    return move == kBackdashMove;
}

inline bool IsForwardInputWindow(short move, short frame) {
    return IsBackdash(move) &&
           frame >= kFirstWindowFrame && frame <= kLastWindowFrame;
}

inline bool IsExactDestination(short move) {
    return move == kDestinationMove;
}

}
