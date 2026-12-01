#pragma once

namespace CustomMenu::Input {

bool IsGameWindowActive();

void ResetEdges();

void SetSuspended(bool suspended);
bool IsSuspended();

bool NavUp();
bool NavDown();
bool NavLeft();
bool NavRight();
bool NavLeftHeld();
bool NavRightHeld();

bool Activate();

bool Back();

bool SwitchPlayer();

bool TopTabPrev();
bool TopTabNext();

bool SubTabPrev();
bool SubTabNext();

bool UsingGamepad();

int  SectionStep();

int  TopTabNumberEdge();

struct MousePos { float x, y; bool valid; };
MousePos GetMouse();
float MouseWheel();

bool MouseHovering(float x, float y, float w, float h);
bool MouseClickedIn(float x, float y, float w, float h);
bool MouseRightClickedIn(float x, float y, float w, float h);

bool MouseLeftEdge();

}
