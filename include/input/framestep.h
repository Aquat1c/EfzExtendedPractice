#pragma once

namespace Framestep {
    enum class StepMode {
        Subframe = 1,
        FullFrame = 3
    };

    void Initialize();

    void Update();

    bool IsPaused();

    unsigned int GetStepCounter();

    void ResetStepCounter();

    void CancelActiveState(const char* reason = nullptr);

    bool OwnsPauseState();

    bool HoldsEnginePause();

    void FinishSavestateRestore(bool restoreStartedFromOwnedPause);

    void TogglePause();

    void RequestFrameStep();

    bool IsEnabled();

    bool ShouldSuppressRevivalHotkey(void* practiceController, int key);

    void UpdateOverlayStatus();

    StepMode GetStepMode();
    void SetStepMode(StepMode mode);

    int GetSubframesPerStep();
}
