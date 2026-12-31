// The game's own prompt: its button, its ring that fills while you hold, our words. One at a time. Zombie City Survival and the skybase use it.
#pragma once
#include <string>
namespace nocat::gameprompt {
enum Answer { kOurs, kShown, kDone };  // kOurs: it isn't there, draw your own and count yourself; kDone: held long enough, once
Answer hold(double now, const std::string& words, bool down, float seconds);  // every frame while you stand there; down: the button is held
bool key();              // the key the game shows on it is down (what the launcher has on the left face button: Space and X, unless changed); kept from the game
void gone();             // at once
bool shown();            // the game has it right now
void tick(double now);   // every frame: taken away as soon as nobody asked for it any more
}
