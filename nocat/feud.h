// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// People made each other's enemies: Street War, Riot Mode, Zombie Mode (ported/ported_corefix.cpp). Each has groups of its own, as this game lets nobody be
// the enemy of someone without a group, and an order to fight somebody who isn't an enemy is dropped. Who is let go gets their own group back.
#pragma once
#include "kerosene.h"
namespace nocat::feud {
enum Team { kWar, kRiot, kZombies, kTeams };
constexpr int kSides[kTeams] = {2, 4, 2};
enum You { kLeaveYou, kNearestYou, kSometimesYou };  // never you; you when you're the nearest; one order in four
// In Zombie World its zombies are one side of a war or a riot, everybody else the others. They get no gun and no order from here: nocat::ported_zworld::hunt.
void join(const Ped& p, int team, int side, bool fights);  // side -1: the one with the fewest living people; fights: goes for the nearest of another side; else only somebody's enemy
void leave(const Ped& p, int team);
int teamOf(const Ped& p);  // -1: none
void round(int team, double now, You you);  // every second or two: groups and enemies as they should be, and orders for who needs one
void end(int team);                         // everyone let go, the groups gone
}  // namespace nocat::feud
