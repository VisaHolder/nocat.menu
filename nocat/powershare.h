// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// What of this menu the other players should see (powershare.cpp). In a multiplayer game its client asks for it.
#pragma once
#include "kerosene.h"
namespace nocat::powershare {
struct Powers {
    bool tornado = false, hole = false, swallow = false;
    int tAffect = 0, hAffect = 0;  // 0 all, 1 people, 2 cars (so in all of them)
    unsigned collapses = 0;        // black hole collapses so far
    Vector3 tAt{}, hAt{};          // the funnel's foot, the hole's centre (it stays after a collapse)
    float tRadius = 0, tHeight = 0, tSpin = 0, tLift = 0, hRadius = 0, hPull = 0, hSwirl = 0, hCore = 0;
    bool quake = false, field = false, invert = false, light = false;
    float qStrength = 0, qRadius = 0, fRadius = 0, fStrength = 0, iRadius = 0, iCeiling = 0, iLift = 0, lRadius = 0;
    int fAffect = 0, iAffect = 0, lShare = 0;  // lShare: how much of their weight the cars keep, in percent
    bool flame = false;
    Vector3 way{};  // where the jet goes
    float reach = 0;
    bool ufo = false, ufoShow = false, ufoExtra = false, ufoBeam = false;
    float ufoLow = 0;  // where its beam ends
};
enum Event { kWave = 1, kBolt, kLift, kMeteor };  // things that happen once
void event(int type, const Vector3& at, int a, int b, int c, int d, int e, double when = 0);
bool theirs(const Entity& e);  // another player, or what another player's game moves: ours leaves it alone
void tick(double now);         // UI fiber, every frame: nothing at all until the multiplayer client has asked
void off();                    // the menu unloads
}  // namespace nocat::powershare
namespace sandbox { void powers(nocat::powershare::Powers& p); }
namespace world { int nocatGravity(); }
// Whether this menu itself moves the sea now, and by how much (m). Never true for a level some other script set.
namespace nocat::extrasn2 { bool movesSea(float* level); void powers(nocat::powershare::Powers& p); }  // Tsunami, Flood; Flamethrower, UFO
namespace nocat::extrasn { bool movesSea(float* level); }   // Water Level
namespace nocat::portalfx { bool door(int which, Vector3* at, Vector3* right, Vector3* up, float* radius); }
namespace nocat::portalscene { int allowTint(); }
namespace game { const std::vector<Entity>& nocatMade(); bool nocatQuiet(const Entity& e); }
