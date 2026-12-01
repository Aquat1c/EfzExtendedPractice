#pragma once

namespace FrameAdvantagePolicy {

inline bool DefenderFreeEdge(bool prevActionable, bool prevLanding, bool freeNow,
                             bool landingNow, bool stunnedNow) {
    if (landingNow) return false;
    if (prevLanding) return !stunnedNow;
    return !prevActionable && freeNow;
}

}
