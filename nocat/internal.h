// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Draw in Game Frame: ViceHook's own setting ([overlay] in_frame in ViceHook.ini), switched from the menu.
#pragma once
#include <string>
namespace internal {
bool supported();     // ViceHook 0.14.2 or later
bool on();            // what ViceHook.ini says now (off when the file or the line isn't there)
bool set(bool want);  // writes it; ViceHook reads it at the next game start. false: the file can't be written
int overlayWindow();  // ViceHook's see-through window: 1 on screen, 0 hidden, -1 not made yet
std::string status(); // what really happens now, for an info row or the log
}  // namespace internal
