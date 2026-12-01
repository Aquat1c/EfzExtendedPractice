#pragma once
#include <windows.h>
#include <atomic>

extern std::atomic<bool> g_airtechP1Active;
extern std::atomic<bool> g_airtechP2Active;
extern std::atomic<bool> g_airtechP1Airtechable;
extern std::atomic<bool> g_airtechP2Airtechable;
extern std::atomic<bool> g_airtechP1FacingRight;
extern std::atomic<bool> g_airtechP2FacingRight;

bool IsPlayerAirtechable(short moveID, int playerNum);
bool IsAirtechAnimation(short moveID);

void MonitorAutoAirtech(short moveID1, short moveID2);

void ApplyAirtechPatches();
void RemoveAirtechPatches();