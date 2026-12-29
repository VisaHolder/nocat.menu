// Dark City (ported_darkcity.cpp): everything of artificial light goes off but the lights of cars and people.
#pragma once
namespace nocat::darkcity {
void want(int mode);  // 0 normal, 1 all off, 2 almost all off (one street lamp in thirty stays lit). Script thread; the same again costs nothing
bool on();
void off();           // everything back at once
}
