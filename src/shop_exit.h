// Barber Here, Nails Here and Tattoo Here: keeps the player where they stand when the menu closes.
// The game's exit puts the session's end place (the salon chair the shop record names) into the player's
// transform-sync component (+0x70..+0x7C: x, y relative to a map sector, z, sector) and the engine's per-entity sync
// (game+0x5557E0) moves the player there. While armed, the hook leaves out a placement that goes to another map sector
// or more than 5 m away. Build 1.0.2.1 only.
#pragma once
#include <cstdint>

namespace barberSync {
bool install(uintptr_t gameBase);  // once; false when the hook can't be placed (you're put back instead)
void arm(uint64_t playerEntity);   // far placements of this entity are left out from now on
void disarm();
bool takeReplaced();               // true once after one was left out
void shutdown();                   // DLL detach: our code out of the game (no natives)
}
