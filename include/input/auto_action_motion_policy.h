#pragma once

#include <cstddef>
#include <cstdint>

#include "motion_constants.h"
#include "../core/constants.h"

namespace AutoActionMotionPolicy {

// The consumer is the character's vtable slot 4; updateEntityState returns before it while a freeze lane is non-zero.
inline bool GenericConsumerGateOpen(uint16_t ownBlockOrHitstop,
                                    uint16_t ownSuperflash,
                                    uint16_t opponentSuperflash) {
    return ownBlockOrHitstop == 0 && ownSuperflash == 0 &&
           opponentSuperflash == 0;
}

struct RingPlacement {
    bool valid{false};
    uint16_t prefixStart{0};
    uint16_t prefixLength{0};
    uint16_t ownedStart{0};
    uint16_t ownedLength{0};
    uint16_t expectedHeadAfterPoll{0};
};

inline RingPlacement PlanRingPlacement(uint16_t head,
                                       size_t patternLength,
                                       uint16_t ringSize) {
    RingPlacement result;
    if (ringSize == 0 || head >= ringSize || patternLength == 0 ||
        patternLength > ringSize) {
        return result;
    }

    result.valid = true;
    result.prefixLength = static_cast<uint16_t>(patternLength - 1);
    result.prefixStart = static_cast<uint16_t>(
        (head + ringSize - result.prefixLength) % ringSize);
    result.ownedStart = 0;
    result.ownedLength = ringSize;
    result.expectedHeadAfterPoll = static_cast<uint16_t>((head + 1) % ringSize);
    return result;
}

inline bool ActionInstanceChanged(short beforeMove, short beforeFrame,
                                  short afterMove, short afterFrame) {
    return afterMove != beforeMove ||
           (beforeFrame >= 0 && afterFrame >= 0 && afterFrame < beforeFrame);
}

inline bool OwnsCancellationGeneration(bool transactionActive,
                                       uint64_t activeGeneration,
                                       uint64_t requestedGeneration) {
    return transactionActive && requestedGeneration != 0 &&
           activeGeneration == requestedGeneration;
}

inline bool ConsumerAccepted(int motionType,
                             short beforeMove, short beforeFrame,
                             short afterMove, short afterFrame,
                             uint16_t tokenBefore,
                             uint16_t noMotionToken) {
    if (!ActionInstanceChanged(beforeMove, beforeFrame,
                               afterMove, afterFrame)) {
        return false;
    }

    if (motionType == MOTION_FORWARD_DASH ||
        motionType == MOTION_BACK_DASH) {
        if (tokenBefore > 1) return false;
        if (motionType == MOTION_FORWARD_DASH) {
            if (afterMove == KAORI_RECOIL_DUCK_ID) {
                return beforeMove == GROUND_BACKWARD_DASH_ID &&
                       beforeFrame >= 4 && beforeFrame <= 5;
            }
            return afterMove == GROUND_FORWARD_DASH_ID ||
                   afterMove == AIR_FORWARD_DASH_ID ||
                   afterMove == KAORI_FORWARD_DASH_START_ID;
        }
        return afterMove == GROUND_BACKWARD_DASH_ID ||
               afterMove == AIR_BACKWARD_DASH_ID;
    }

    if (motionType == MOTION_22C) {
        return tokenBefore != noMotionToken &&
               (afterMove == GROUND_IC_ID || afterMove == AIR_IC_ID);
    }

    return tokenBefore != noMotionToken && afterMove >= 200;
}

}
