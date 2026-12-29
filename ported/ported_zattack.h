// The game's own zombie attacks (ported_zattack.cpp), for Zombie World.
#pragma once
#include "kerosene.h"
namespace nocat::zattack {
void ready(const Ped& zombie, bool runner = false);    // once, when it appears: its walk, its way of fighting, no human voice. Kept up by tick
bool strike(const Ped& zombie, const Ped& victim);     // true: an attack has begun (or is still on) and does its own harm. false: not from here. From 2.9 m on
void tick(double now, float dt);                       // every frame
void drop(const Ped& zombie);                          // before it is removed, or when it is one no longer
void off();
}
