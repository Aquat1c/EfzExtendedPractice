#pragma once
#include <cstdint>
#include <string>

enum class GameMode : uint8_t {
    Arcade = 0,
    Practice = 1,
    VsCpu = 3,
    VsHuman = 4,
    Replay = 5,
    AutoReplay = 6,
    Unknown = 255
};

GameMode GetCurrentGameMode(uint8_t* rawValueOut = nullptr);

std::string GetGameModeName(GameMode mode);
void DebugDumpScreenState();
bool IsInGameplayState();
bool IsInCharacterSelectScreen();

bool IsTrainingMenuContext();

bool IsPracticeContext();
bool IsPracticeWorldLive();
void ClearBattleFrontendRouting();

enum class FrontendExitTarget : uint8_t {
    CharacterSelect = 1,
    Loading = 2,
    Title = 0,
};

bool EnsureFrontendControlHooksInstalled();
bool AreFrontendControlHooksInstalled();

bool PracticeBattleHooksOpen();

using BattleUpdateCallback = void (*)(void* battleContext);
void SetBattleUpdateCallbacks(BattleUpdateCallback beforeUpdate, BattleUpdateCallback afterUpdate);

uint32_t GetCurrentBattleUpdateBatch();
uint32_t GetCompletedBattleUpdateBatch();

bool CanRequestFrontendExit(FrontendExitTarget target);
bool RequestFrontendExit(FrontendExitTarget target);
bool RequestBattleFrontendExit(FrontendExitTarget target,uintptr_t battleContext,uintptr_t gameSystem);

enum class GamePhase : uint8_t {
    Unknown = 0,
    Menu,          // Title / settings / replay select / win screen
    CharacterSelect,
    Loading,
    Match,
};

GamePhase GetCurrentGamePhase();

inline bool IsMatchPhase() { return GetCurrentGamePhase() == GamePhase::Match; }
void LogPhaseIfChanged();

uint8_t ConsumeBattleFrontendResult(uint8_t nativeResult,bool cleanupHeld,uintptr_t heldGameSystem);
