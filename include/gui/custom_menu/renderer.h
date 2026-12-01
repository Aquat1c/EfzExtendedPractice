#pragma once

namespace CustomMenu {

// Call before ImGui::NewFrame(): this may rebuild the shared font atlas.
void PrepareFrame();

void Render();

bool RequestAnimatedClose();

}
