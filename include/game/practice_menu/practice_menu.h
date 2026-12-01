#pragma once

#include "mission_title_screen.h"

namespace PracticeMenu {

bool Install();

void Uninstall();

bool IsSubmenuActive();

void RequestTitleReopen(TitleScreen::Screen screen);

}
