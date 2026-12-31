// The skybase's show cars: the table, and nothing else. Plain data, read by ported_skybase_cars.inl here and by the multiplayer version. Included once.
//   at       a round plate of the lower floor (skybase-plan.md), in the room's measure; turn: 0 looks to the view (+y), 90 to the left (-x)
//   parts    the game's own tuning parts by their number: body, wheels, wraps, finish, tint. The slot each goes in is the game's own answer
//   paint    slot and colour: the nearest paint the game has for that slot
//   low      cm lower than it came, front and rear; under 0 is higher (the game's own height steps)
//   wheels   front, rear: degrees tipped in, cm out, cm offset, then times the size, the rim and the width (ported_stance.cpp). Never on a bike
//   dirt     0 as washed
//   rest     where it is put; there it is let down on its springs. A frozen car's wheels hang through the plate once you have been away and are back
//   neon     its light under the floor; 0, 0, 0: none. lights: the headlights are on. lamp: the soft light from above
struct ShowPaint { uint32_t slot; int r, g, b; };
struct ShowCar {
    const char *plate, *model, *name, *sign;
    float x, y, turn;
    uint32_t parts[40];
    ShowPaint paint[8];
    int low[2];
    float wheels[2][6];
    int neon[3];
    bool lights;
    int lamp[3];
    float dirt;
    float rest[2];  // how it stands on its plate, as measured: the height of its middle over the plate, degrees nose up
};
constexpr uint32_t kPaintMain = 0xFDB508CBu, kPaintSecond = 0x96853611u, kPaintPearl = 0x5A3D8325u, kPaintRims = 0xE3BFB1ACu;
constexpr float kStockWheel[6] = {0, 0, 0, 1, 1, 1};
#define SHOW_STOCK {{0, 0, 0, 1, 1, 1}, {0, 0, 0, 1, 1, 1}}
constexpr ShowCar kShowCars[] = {
    // the one you see first: an old Comet, matte dark purple, on the floor. Not the wide body 6840FEC1: it takes the rear bumper off, and none goes on with it
    {"G", "cometretro", "Midnight", "NOCAT", 0.0f, 5.2f, 150.f,
     {0x9875F59F, 0x851EE07C, 0x95E1648E, 0x09D2D315, 0x3F8F812B, 0xEAD43DD5, 0x67E3C6A3, 0x8F369D73, 0x4509D0D9, 0xC2E2726B, 0xD8194106, 0x3E0D1142, 0x23EC9125,
      0xBA1CCE2D, 0xAC499A0A, 0x1BAB7252, 0x630AF3E6, 0xF36E3644, 0xFE2C6D59},
     {{kPaintMain, 38, 14, 62}, {kPaintSecond, 10, 10, 12}, {kPaintPearl, 70, 20, 120}, {kPaintRims, 14, 14, 15}},
     {14, 10}, {{10.f, 1.f, 1.f, 0.98f, 1.10f, 1.05f}, {12.f, -3.f, 0.f, 0.98f, 1.10f, 1.05f}}, {80, 0, 255}, true, {255, 236, 214}, 0.f, {0.244f, 0.f}},
    // the rally car
    {"H", "sultan", "Gravel Queen", "RALLY 86", 8.9f, 3.7f, 140.f,
     {0x3854D4F0, 0xEA9E88A1, 0x76726415, 0x11B2FD34, 0xA211D6D4, 0x9BE91EFF, 0x43DC90D2, 0x9A81B301, 0x317212D1, 0x0E7FF8FD},
     {{kPaintMain, 235, 235, 230}, {kPaintSecond, 235, 235, 230}, {kPaintRims, 200, 150, 50}},
     {-6, -6}, {{2.f, 2.f, 0.f, 1.03f, 0.96f, 1.0f}, {1.f, 2.f, 0.f, 1.03f, 0.96f, 1.0f}}, {0, 0, 0}, true, {255, 240, 224}, 3.f, {0.481f, 0.f}},
    // the drift car
    {"I", "elegy", "Sideways", "DRFT 90", 14.4f, 6.3f, 140.f,
     {0x859FBD0B, 0x1C0855C8, 0x951D2E50, 0xA1F4735B, 0x11B61978, 0x736048BB, 0xB77DC794, 0x9EF04B6F, 0x1CA32B1A, 0x5C40E2AA, 0xCE924FF9, 0x2CF4CAFC},
     {{kPaintMain, 0, 170, 190}, {kPaintSecond, 12, 12, 14}, {kPaintPearl, 0, 170, 190}, {kPaintRims, 235, 60, 150}},
     {11, 10}, {{12.f, 5.f, 1.f, 1.0f, 1.08f, 1.10f}, {8.f, 5.f, 1.f, 1.0f, 1.08f, 1.25f}}, {0, 170, 255}, true, {255, 240, 226}, 0.f, {0.240f, 0.f}},
    // the hypercar
    {"J", "emerus", "Black Widow", "WIDOW", 19.8f, 8.9f, 140.f,
     {0xEAC248DA, 0xDD92B772, 0x32F73513, 0x7B2E0333, 0x953196AF, 0xACC7C1F6, 0x3830351A, 0xD8194106, 0xF1A7326B, 0xE81415E4,
      0xCFE696C5, 0x287C4416, 0x846CAE06, 0xFB76CEB1, 0x6FDFBF3F, 0xF33FD98E,   // the layers of its black: "Paint 1" alone leaves it in the colour it came with
      0x4747B671, 0x012658DF, 0x750F4083, 0x6E48E7FB, 0x2E64F7B5, 0xF25D3737},
     {{kPaintMain, 8, 8, 10}, {kPaintSecond, 90, 20, 160}, {kPaintPearl, 90, 20, 160}, {kPaintRims, 120, 30, 220}},
     {6, 5}, {{4.f, 1.f, 0.f, 1.0f, 1.06f, 1.05f}, {4.f, 1.f, 0.f, 1.0f, 1.06f, 1.10f}}, {110, 0, 255}, true, {255, 238, 224}, 0.f, {0.220f, -0.49f}},
    // the lowrider
    {"K", "buccaneer", "Violeta", "LAYLOW", 14.2f, -7.2f, 40.f,
     {0x37A61856, 0x1B25CD08, 0x25A4A9A4, 0x22AE6C97, 0x5E3EC4C7, 0x439F124C, 0x9F1644AE, 0x62D84715, 0xA8467D9F, 0xF9A0CBD1, 0x5171AB9D, 0x42467D4F,
      0x3D440475, 0xE055F681, 0x09466243, 0x602B7B9F, 0x48BFC8DF, 0x3B5236A3},  // the layers under the paint: every car of the street comes with its own, and some of them win
     {{kPaintMain, 130, 0, 50}, {kPaintSecond, 90, 0, 40}, {kPaintPearl, 255, 120, 40}},
     {-14, 12}, SHOW_STOCK, {255, 60, 0}, true, {255, 226, 190}, 0.f, {0.349f, 5.92f}},
    // the muscle car
    {"E", "gauntlet5", "Quarter Mile", "1320", 19.6f, -4.7f, 40.f,
     {0x44B5BD5B, 0x9349E448, 0x37A61856, 0xBA410191, 0x6B5B07F5, 0x73601E31, 0xCF649B99, 0x409A1440, 0x65CD5EF1, 0xE11D2BAD},
     {{kPaintMain, 200, 60, 0}, {kPaintSecond, 200, 60, 0}, {kPaintPearl, 230, 90, 0}},
     {5, -3}, {{2.f, -2.f, 0.f, 0.95f, 1.0f, 0.90f}, {2.f, 0.f, 0.f, 1.10f, 1.02f, 1.40f}}, {0, 0, 0}, true, {255, 232, 206}, 0.f, {0.347f, -3.77f}},
    // the bike
    {"F", "carbonrs", "Mecha", "RS", 25.0f, -2.1f, 40.f,
     {0xDE89F961, 0x5D63FE34, 0x4DB5E983, 0x83AC8D08, 0x744A525F, 0x6280CB59, 0x1C03735B, 0x9D8EE7CA, 0x7291F023,
      0x3FEE5791, 0xC3A8A3FB, 0xBE2AB100, 0xFB76CEB1, 0x6FDFBF3F, 0xF33FD98E},
     {{kPaintMain, 70, 15, 130}, {kPaintSecond, 10, 10, 12}, {kPaintPearl, 110, 30, 200}, {kPaintRims, 200, 150, 50}},
     {4, 2}, SHOW_STOCK, {80, 0, 255}, true, {255, 238, 224}, 0.f, {0.494f, -0.55f}},
};
constexpr int kShowCount = int(sizeof(kShowCars) / sizeof(kShowCars[0]));
static_assert(kShowCount <= 7, "the skybase keeps seven places for them");
