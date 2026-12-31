// Our own skybase: where everything stands (OWN-BASE.md, own-base-plan.png). THE one table of positions: change a place here and nowhere else.
// Measure: metres from the middle of the lower floor, z = 0 on it. x runs along the base, y to the open view, z up. Looking at the shops (from the arrival,
// along -y) the plan's LEFT is +x and its RIGHT is -x. yaw: 0 looks to the view (+y), 90 to -x (the ramp), 180 to the shops (-y), 270 to +x.
constexpr float kOwnX = 22.0f, kOwnY = 13.0f;   // the lower floor: x -22..22, y -13..13
constexpr float kOwnUp = 5.00f;                 // the upper floor's top; it covers y -13..kOwnUpFront
constexpr float kOwnUpFront = 0.0f;
constexpr float kOwnRoof = 9.85f;               // the roof's top, over the whole hall; x -22.5..22.5, y -13.4..14.6
constexpr float kOwnCeil = 4.05f;               // the underside of the beams above the upper floor
struct OwnArea { const char* name; float x0, x1, y0, y1, z; };
constexpr OwnArea kOwnAreas[] = {
    // lower floor, back wall, left to right on the plan
    {"locker",   16.3f,  21.7f, -5.4f, -4.0f, 0},        // gun locker, ammo, parachutes
    {"guns",      6.4f,  15.2f, -12.7f, -4.5f, 0},        // open front at y = -4.5
    {"clothes",  -5.1f,   5.4f, -12.7f, -4.8f, 0},        // two stores side by side, both open; the clerk and the buying in the left one
    {"looks",   -15.5f,  -5.2f, -12.7f, -4.4f, 0},        // barber and tattooist
    {"portals",  18.6f,  21.9f,  -4.0f, 11.0f, 0},        // a row of them along the end wall, opposite the ramp; the way to them stays free
    {"stairs",  -21.7f, -17.6f, -11.0f, -2.6f, 0},        // foot at y -2.6, top at y -11.0, landing up to y -12.8, off it to +x
    {"lane",    -17.0f,  20.0f,   0.0f,  5.6f, 0},        // kept free: the cars drive out along it to -x
    {"ramp",    -36.4f, -22.4f,  -0.4f,  5.6f, 0},        // off the edge: two of prop_am_racing_ramp_papa_vicecity_01a side by side, tilted 13 degrees down: 14 m long, 4.2 m up
    // upper floor
    {"range",     9.6f,  21.7f, -12.7f, -1.4f, kOwnUp},
    {"couches",  -2.6f,   8.8f, -12.7f, -1.4f, kOwnUp},   // couches and the TV with the games
    {"pool",    -10.6f,  -3.2f, -12.7f, -1.4f, kOwnUp},
    {"bar",     -16.6f, -11.2f, -12.7f, -1.4f, kOwnUp},   // bar with four stools, jukebox
};
struct OwnSpot { const char* name; float x, y, z, yaw; };
constexpr OwnSpot kOwnSpots[] = {
    {"arrival",       0.0f,   9.6f, 0, 180},
    // show cars: middles; noses to the lane, turned towards the ramp
    {"car0",         14.7f,  -2.2f, 0,  45}, {"car1",  6.5f, -2.9f, 0, 45}, {"car2", -1.0f, -2.9f, 0, 45}, {"car3", -14.5f, 8.3f, 0, 135},
    {"car4",         14.5f,   8.3f, 0, 135}, {"car5",  8.0f,  8.3f, 0, 135}, {"car6", -8.5f, 8.3f, 0, 135},
    // lower floor
    {"locker",       19.85f, -5.2f, 0,  0},
    {"gun clerk",    11.73f, -11.03f, 0, 0}, {"clothes clerk", 1.07f, -11.19f, 0, 0},
    {"barber",       -6.78f, -7.15f, 0,   0}, {"tattooist",   -11.57f, -7.05f, 0,   0},
    // upper floor
    {"tv",            3.1f, -12.4f, kOwnUp,   0},         // the screen on the back wall, looking to the view
    {"couch",         3.1f,  -8.2f, kOwnUp, 180},         // the long one, facing the TV
    {"couch left",    6.4f, -10.2f, kOwnUp,  90}, {"couch right", -0.2f, -10.2f, kOwnUp, 270},
    {"cal",           4.2f,  -8.2f, kOwnUp, 180},         // sits on the long couch, a place free beside him
    {"pool table",   -6.9f,  -7.0f, kOwnUp,   0},         // its long side along y; 1.6 m free all round
    {"bar",         -13.9f, -10.6f, kOwnUp,   0},         // the counter's middle, its length along x, guests on the +y side
    {"bartender",   -13.9f, -11.6f, kOwnUp,   0},
    {"stool0",      -12.3f,  -9.7f, kOwnUp, 180}, {"stool1", -13.4f, -9.7f, kOwnUp, 180}, {"stool2", -14.5f, -9.7f, kOwnUp, 180}, {"stool3", -15.6f, -9.7f, kOwnUp, 180},
    {"jukebox",     -11.7f,  -2.0f, kOwnUp, 180},         // beside the pool, its back to the rail
    {"kodak",       -10.0f,  -9.3f, kOwnUp, 300}, {"sexyy", -11.9f, -8.4f, kOwnUp, 200},
    {"guest pool",   -4.2f,  -4.2f, kOwnUp, 120}, {"guest couch", 0.0f, -4.6f, kOwnUp, 0}, {"guest rail", 7.0f, -1.6f, kOwnUp, 0},
    {"range line",   11.0f,  -7.0f, kOwnUp, 270},         // you shoot along +x
    // roof
    {"helipad",       9.0f,   0.0f, kOwnRoof, 90},
};
