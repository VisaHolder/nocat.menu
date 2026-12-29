// Zombie World (ported_zworld.cpp), what other modes may ask of it.
#pragma once
namespace nocat::ported_zworld {
// No "Crime reported", whatever happens: while it's on you get no wanted level, no witness reports you, and the stars somebody sets in the menu are only
// drawn. Off again: six seconds more, the reports made meanwhile dropped, then the game's own way. who: your mode's name, each has its own switch.
// Any fiber, as often as you like. Zombie World does it for itself, in the zombie city too.
void noCrimeNotice(const char* who, bool on);
// The zombie city without Zombie World, for ported_zplace.cpp behind its black screen, once you stand there. Worker fiber. Nothing happens while Zombie World is
// on: that fills the streets itself.
#define ZWORLD_STREETS 1
void streetsAhead();                              // earlier, while the city loads: asks for the models, doesn't wait
int streetsFill(int want, double most);           // so many of ours round about you, walking; at most so many seconds, the rest comes later out of sight. How many
int streetsCount(float within, int* walking);     // the living ones of ours so near you, and how many of them get along right now
}
