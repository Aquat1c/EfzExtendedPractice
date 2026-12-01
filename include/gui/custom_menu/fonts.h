#pragma once

struct ImFont;

namespace CustomMenu::Fonts {

bool Rebuild(float uiScale);

// Call immediately before any path invokes io.Fonts->Clear(), including rebuilds outside this menu.
void InvalidateAtlasReferences();

ImFont* Body();
ImFont* Header();
ImFont* Hint();

void SetDensity(float density);
bool DensityStale();

ImFont* TutorialReadable();
ImFont* TutorialHeader();

bool IsLoaded();

}
