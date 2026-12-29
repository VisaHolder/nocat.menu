// The city of the game's own zombie arcade game (ported_zplace.cpp): a place of its own, far out over the sea, 380 by 310 m.
#pragma once
#include <string>
#include <vector>
namespace nocat::zplace {
enum Spot { kStreet, kGarage, kRoof, kSpots };
bool on();                              // you are there, or on the way there or back
bool there();                           // you are there, and nothing is under way
bool enter(int spot, std::string* why); // worker fiber only (waits, about 3 to 15 s). false: you are where you were, nothing is left loaded
bool leave(std::string* why);           // worker fiber only: exactly back, then the place is unloaded. Zombie World has to be over by then
void off();                             // at once, without waiting
// Night and fog, the same for the city, Zombie World and Survival: 22:30, the clock standing, the thickest fog the game has, and no other light or colour
// touched. false: the hour, the clock and the weather from before (the city keeps its night until you leave it). Any fiber, best behind a black screen:
// both come at once. The hour or weather you pick in the menu meanwhile stays. While Zombie World holds a mood of its own this steps aside.
void night(bool on);
// For Zombie World, while on(). Any fiber, but spots(). All heights are the ground's: a person's own coordinates are 1 m higher.
struct Bounds { float x0, y0, x1, y1, street; };  // the city's edges and the height of its streets; the sea is 150 m below
Bounds bounds();
bool within(const Vector3& p);                     // over the city, on a street or a roof
bool floor(float x, float y, float* z);            // a street, a yard or a floor at street level there, loaded and solid now (one ray)
bool spot(const Vector3& about, float from, float to, Vector3* out);  // in a street under the open sky, 1.2 m clear all round, so far from there. A few tries a call (at most 50 rays): false often, ask again
std::vector<Vector3> spots(int n);                 // worker fiber only (waits up to 20 frames): up to n of them all over the city, at least 9 m apart, mixed
}
