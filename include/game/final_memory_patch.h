#pragma once

// FM low-HP check: [this+0x108] HP CMP 3333 -> 10000. Returns the number of patched sites.
int ApplyFinalMemoryHPBypass();

int RevertFinalMemoryHPBypass();

int SetFinalMemoryBypass(bool enabled);

bool IsFinalMemoryBypassEnabled();

bool IsFinalMemoryBypassInstalled();

int SyncFinalMemoryBypassForCurrentMode(const char* reason = nullptr);

int ForceRestoreFinalMemoryHPBypass(const char* reason = nullptr);
