// Zombie City Survival: every number that decides how hard, how long and how rich a run is. Included by ported_survive.cpp. Change them here only.
//
//  count    zombies in the wave, all together          heavies  of those, how many are heavy ones
//  health   what one of them takes, in the game's own damage (a pistol to the body is about 25 to 40)
//  runners  the share that runs, 0 to 1                pace     how fast the others walk: 1 a shuffle, 2 a jog
//  harm     what a blow costs, times the attack's own share (3 to 8 of 100)
struct Wave { int count, heavies, health; float runners, pace, harm; };
constexpr Wave kWaves[] = {
    //  count heavies health runners pace  harm
    {   6,    0,      80,    0.00f,  1.30f, 2.4f},  // 1
    {   9,    0,     100,    0.20f,  1.45f, 2.6f},  // 2  the first that run
    {  13,    0,     130,    0.30f,  1.55f, 2.8f},  // 3
    {  17,    0,     165,    0.36f,  1.60f, 3.0f},  // 4
    {  21,    0,     200,    0.42f,  1.65f, 3.2f},  // 5
    {  25,    1,     240,    0.47f,  1.70f, 3.4f},  // 6  the first heavy one
    {  29,    1,     285,    0.50f,  1.75f, 3.6f},  // 7
    {  33,    2,     335,    0.56f,  1.80f, 3.8f},  // 8
    {  37,    2,     390,    0.62f,  1.85f, 4.0f},  // 9
    {  36,    6,     445,    0.66f,  1.90f, 4.2f},  // 10 a heavy wave
    {  44,    2,     505,    0.70f,  1.90f, 4.3f},  // 11
    {  48,    3,     570,    0.73f,  1.95f, 4.4f},  // 12
    {  52,    3,     640,    0.76f,  1.95f, 4.5f},  // 13
    {  56,    4,     715,    0.78f,  2.00f, 4.6f},  // 14
    {  52,    9,     795,    0.80f,  2.00f, 4.7f},  // 15 a heavy wave
};
// Past the table: each wave a little more than the one before.
constexpr int kMoreCount = 3, kMostCount = 120;       // zombies a wave, and never more than this
constexpr float kMoreHealth = 1.085f, kMostRunners = 0.92f, kMorePace = 0.02f, kMostPace = 2.1f, kMoreHarm = 0.08f, kMostHarm = 6.0f;
constexpr int kHeavyEvery = 5, kHeavyFrom = 6;
constexpr float kHeavyHealth = 5.f, kHeavyPace = 1.25f, kRunnerPace = 2.6f;
// Normal, Hard, Nightmare: times the table's own.
struct Level { const char* name; float count, health, harm, runners; };
constexpr Level kLevels[] = {{"Normal", 1.f, 1.f, 1.f, 1.f}, {"Hard", 1.2f, 1.25f, 1.35f, 1.25f}, {"Nightmare", 1.4f, 1.55f, 1.8f, 1.6f}};
constexpr int kStartWaves[] = {1, 5, 10}, kStartPoints[] = {500, 3500, 9000};  // Starting Wave, and the points it brings

constexpr float kLabelFar = 35.f;                     // a shop's name is shown from here on
constexpr int kMostAlive = 28;                        // at once; the rest wait
constexpr double kFirstRest = 8.0, kRest = 9.0, kHeavyRest = 14.0;  // seconds between two waves
constexpr float kSpawnNear = 25.f, kSpawnFar = 45.f;  // how far from you they appear, always out of sight
constexpr float kFarOff = 60.f;                 // whoever is farther away than this comes from nearer instead, once nobody looks
constexpr float kHurryFar = 10.f, kHurryPace = 2.2f;  // beyond this they hurry, so that somebody is always coming; nearer they go at their own pace
constexpr double kNewWay = 8.0, kNewPlace = 15.0;     // no nearer to you for so long: another way; for so long: another place, once nobody looks
constexpr int kLastRun = 3;                           // the last ones of a wave come running
int groupOf(int wave) { return wave < 5 ? 2 + rand() % 2 : 3 + rand() % 2; }      // how many come together from one side
double groupEvery(int wave) { return std::max(1.5, 4.5 - 0.35 * wave); }           // seconds from one group to the next; at once when nobody stands

// You.
constexpr float kHealth = 100.f, kHealthThick = 180.f, kArmourMost = 100.f, kArmourTakes = 0.65f;  // armour takes this share of each blow
constexpr double kHealAfter = 5.5, kHealTime = 4.5;   // unhurt so long, then full again in so long
constexpr float kHead = 2.6f, kSharpRounds = 1.6f;    // a shot in the head; Heavy Rounds, once more for each one bought
constexpr int kSharpMost = 3;

// Points: this run's own, never the game's money.
constexpr int kForHit = 10, kForKill = 60, kForHead = 100, kForBlade = 130, kForHeavy = 250, kForClear = 300;

// What you can buy. ammo: rounds with it, and what a refill brings; the price of a refill is a third.
struct Gun { uint32_t hash; const char* name; int price, ammo; bool wall, crate; };
constexpr Gun kGuns[] = {
    {0x5875B5DCu, "Klose K17",          0,   75, false, false},  // the one you start with
    {0xF238661Cu, "Moreland 850",    700,   48, true,  false},
    {0x241C85A2u, "W-10",             950,  200, true,  false},
    {0x9B877501u, "VF5",             1300,  210, true,  false},
    {0x2E40179Cu, "AZ1200",          1700,   56, true,  true},
    {0x298D4E30u, "Duke 556",        2300,  210, true,  false},
    {0x5DD5E66Du, "Kozlov KZ-59",    2700,  210, true,  false},
    {0xD20C3144u, "FRA",             3400,  240, true,  true},
    {0x62315124u, "KVGA-12",            0,   80, false, true},   // only in the crate
    {0xD1882243u, "M350",               0,  300, false, true},
    {0xF6F083A9u, "FF-50",              0,   40, false, true},
    {0x77080F3Eu, "W-14",               0,  160, false, true},
    {0x42A2194Au, "DW-9",               0,  240, false, true},
};
constexpr uint32_t kKnife = 0x4969611Cu;
constexpr int kCratePrice = 950, kAmmoPrice = 750, kArmourPrice = 1000, kRoundsPrice = 5000;
enum Perk { kThick, kHands, kBreath, kFeet, kWind, kPerks };
struct PerkInfo { const char *name, *text; int price; };
constexpr PerkInfo kPerkList[kPerks] = {
    {"Thick Skin", "Nearly twice the health", 2500},
    {"Fast Hands", "You reload faster", 3000},
    {"Long Breath", "You sprint much longer", 2000},
    {"Steady Feet", "Heavy ones can't knock you down", 2000},
    {"Second Wind", "Gets you up again once", 1500}};

// Dropped now and then where one of them falls; you take it by walking over it.
enum Drop { kFull, kDouble, kOneHit, kClear, kDrops };
struct DropInfo { const char *name, *sign; uint32_t colour; float seconds; };
constexpr DropInfo kDropList[kDrops] = {{"Full Ammo", "A", 0x4FA36BFFu, 0.f}, {"Double Points", "x2", 0xD9A441FFu, 30.f}, {"One Hit", "1", 0xC24545FFu, 20.f}, {"Clear the Street", "0", 0x6C8FC7FFu, 0.f}};
constexpr float kDropChance = 0.03f;
constexpr int kDropMost = 4;       // a wave
constexpr double kDropStays = 28.0;

Wave waveOf(int n, int level) {
    constexpr int kRows = int(std::size(kWaves));
    Wave w = kWaves[std::clamp(n, 1, kRows) - 1];
    if (const int past = n - kRows; past > 0) {
        w.count = kWaves[kRows - 2].count + kMoreCount * past;
        w.health = int(float(w.health) * std::pow(kMoreHealth, float(std::min(past, 40))));
        w.runners += 0.02f * float(past), w.pace += kMorePace * float(past), w.harm += kMoreHarm * float(past);
        w.heavies = n % kHeavyEvery ? 4 + past / 4 : 9 + past / 2;
    }
    const Level& l = kLevels[std::clamp(level, 0, int(std::size(kLevels)) - 1)];
    w.count = std::min(kMostCount, int(float(w.count) * l.count + 0.5f));
    w.health = int(float(w.health) * l.health);
    w.runners = std::min(kMostRunners, w.runners * l.runners), w.pace = std::min(kMostPace, w.pace), w.harm = std::min(kMostHarm, w.harm) * l.harm;
    w.heavies = std::min(w.heavies, w.count / 2);
    return w;
}
bool heavyWave(int n) { return n >= kHeavyFrom && n % kHeavyEvery == 0; }
