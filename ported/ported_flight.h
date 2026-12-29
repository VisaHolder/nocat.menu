// The metal saucer (ported_flight.cpp), for extras_fun.cpp.
#pragma once
#include "kerosene.h"
namespace nocat::ported_flight {
struct SaucerLook { float colour[3] = {1.f, 1.f, 1.f}, lamps = 1.f, step = 0.f; bool wild = false, beam = false; };
void saucer(const Entity& ship, const SaucerLook& look);  // every frame, script thread
void saucerSoon();
bool saucerSeen();
}
