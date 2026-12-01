#pragma once
#include "../utils/utilities.h"

void OpenMenu();

// Pass allowOutOfContext=true only from a pause surface that owns the screen during setup/restore.
bool OpenPracticeMenuDirect(bool allowOutOfContext = false);
