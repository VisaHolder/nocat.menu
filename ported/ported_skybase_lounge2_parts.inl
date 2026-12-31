// The skybase: everything that stands, sits or is played with in the lounge, as plain data: names and numbers only, nothing of the menu, so that another
// program can read the same table. Included by ported_skybase_room.inl.
// To move a corner, change its one line in kPlaces: its pieces, people, seats, prompts, cameras and the pool game all go along.
//   a place    where it is in the room (x right, y to the open front, z up from the floor, metres) and how it is turned
//   the rest   in its place's own measure. A piece at yaw 0 shows its front to -y; its x, y, z are the middle of its box
//   people     yaw 0 looks along +y, 90 to the left. A standing one's z is the middle of the body, a sitting one's the height of the seat
#include "ported_skybase_cast.inl"
// Where the corners are: from the room's one table (ported_skybase_own_places.inl), by name. The room includes that file before this one.
constexpr bool sameName(const char* a, const char* b) { while (*a && *a == *b) ++a, ++b; return *a == *b; }
constexpr const OwnSpot& ownSpot(const char* n) { for (const OwnSpot& s : kOwnSpots) if (sameName(s.name, n)) return s; throw "no such spot"; }
constexpr const OwnArea& ownArea(const char* n) { for (const OwnArea& s : kOwnAreas) if (sameName(s.name, n)) return s; throw "no such area"; }
constexpr float kLoungeCeil = kOwnCeil;  // the underside of the ceiling over the lounge's floor: what the lamps hang from
constexpr float kBarDeep = 4.70f;     // from the wall to the middle of the stools: the bar is one piece of the game, 4.2 m deep with the way behind the counter
struct PlaceRow { float x, y, z, yaw; };
enum Place { kAtBar, kAtJuke, kAtTv, kAtPool, kAtCues, kAtShell, kAtCars, kPlacesCount };
constexpr PlaceRow kPlaces[kPlacesCount] = {
    {ownSpot("bar").x, ownArea("bar").y0 + kBarDeep, kOwnUp, 0.f},                             // the bar: the middle of the four stools, the counter before them
    {ownSpot("jukebox").x, ownSpot("jukebox").y, kOwnUp, ownSpot("jukebox").yaw + 180.f},      // the jukebox
    {ownSpot("tv").x, ownArea("couches").y0, kOwnUp, 180.f},                                   // the TV corner: the foot of the wall it hangs on; it reaches 5 m into the room
    {ownSpot("pool table").x, ownSpot("pool table").y, kOwnUp, ownSpot("pool table").yaw + 180.f},  // the pool table: its middle; it wants 1.6 m of floor all round
    {ownSpot("pool table").x, ownArea("pool").y0, kOwnUp, 180.f},                              // the cues, on the wall behind it, with a bench and a picture on each side
    {ownSpot("guest rail").x, ownSpot("guest rail").y - 1.0f, kOwnUp, 0.f},                    // two chairs at the rail, looking down on the cars
    {ownSpot("arrival").x, ownSpot("arrival").y, 0.f, 0.f},                                    // the lower floor: where you arrive, the cars before you
};
struct PartRow { const char* name; float lo[3], hi[3]; };  // its box as the game's files have it
constexpr PartRow kPartRows[] = {
    {"prop_am_jukebox_01a", {-0.458f, -0.324f, 0.000f}, {0.457f, 0.357f, 1.601f}},
    {"prop_am_tv_11a", {-1.483f, -0.166f, -0.835f}, {1.483f, 0.000f, 0.840f}},
    {"prop_am_bench_26a", {-1.151f, -0.225f, 0.000f}, {1.151f, 0.225f, 0.450f}},
    {"prop_am_game_console_01a", {-0.129f, -0.168f, 0.000f}, {0.129f, 0.168f, 0.087f}},
    {"prop_am_game_controller_01a", {-0.086f, -0.046f, 0.000f}, {0.087f, 0.068f, 0.064f}},
    {"prop_am_pool_table_01a", {-0.832f, -1.447f, 0.000f}, {0.833f, 1.447f, 0.799f}},
    {"prop_am_pooltable_light_02a", {-0.245f, -0.648f, -1.562f}, {0.240f, 0.648f, 0.000f}},
    {"prop_am_pool_rack_01a", {-0.324f, -0.069f, -0.793f}, {0.324f, 0.000f, 0.792f}},
    {"prop_am_pool_cue_01a", {-0.016f, -0.016f, -0.749f}, {0.016f, 0.016f, 0.749f}},
    {"prop_am_pool_cue_01a", {-0.016f, -0.016f, -0.749f}, {0.016f, 0.016f, 0.749f}},  // those in the rack, so that the one you play with is always found
    {"prop_am_pool_table_top_01a", {-0.761f, -1.344f, 0.648f}, {0.761f, 1.344f, 0.800f}},
#define NOCAT_BALL(n) {"prop_am_pool_ball_" n, {-0.0356f, -0.0356f, -0.0356f}, {0.0356f, 0.0356f, 0.0356f}}
    NOCAT_BALL("cue"), NOCAT_BALL("01a"), NOCAT_BALL("02a"), NOCAT_BALL("03a"), NOCAT_BALL("04a"), NOCAT_BALL("05a"), NOCAT_BALL("06a"), NOCAT_BALL("07a"),
    NOCAT_BALL("08a"), NOCAT_BALL("09a"), NOCAT_BALL("10a"), NOCAT_BALL("11a"), NOCAT_BALL("12a"), NOCAT_BALL("13a"), NOCAT_BALL("14a"), NOCAT_BALL("15a"),
#undef NOCAT_BALL
    // The bar and what makes the lounge: all of it the game's own, mostly what stands in this very building.
    {"bk04_sky1b_furniture", {-7.086f, -13.783f, -4.045f}, {-2.009f, -9.059f, -1.041f}},
    {"prop_am_chair_stool_50a", {-0.227f, -0.237f, 0.000f}, {0.227f, 0.235f, 0.900f}},
    {"prop_am_bk04_light_pendant_01a", {-1.674f, -0.251f, -1.745f}, {1.674f, 0.288f, 0.039f}},
    {"prop_am_glass_03a", {-0.042f, -0.042f, 0.000f}, {0.042f, 0.042f, 0.104f}},
    {"prop_am_glass_champagne_01a", {-0.029f, -0.029f, 0.000f}, {0.029f, 0.029f, 0.231f}},
    {"prop_am_glass_cocktail_01a", {-0.057f, -0.057f, 0.000f}, {0.057f, 0.057f, 0.181f}},
    {"prop_am_glass_cocktail_02a", {-0.037f, -0.037f, 0.000f}, {0.037f, 0.037f, 0.190f}},
    {"prop_am_glass_wine_01a", {-0.045f, -0.045f, 0.000f}, {0.045f, 0.045f, 0.210f}},
    {"prop_am_rum_saltysquid_bottle_01a", {-0.053f, -0.055f, 0.000f}, {0.053f, 0.055f, 0.236f}},
    {"prop_am_rum_saltysquid_bottle_01b", {-0.053f, -0.054f, 0.000f}, {0.053f, 0.054f, 0.236f}},
    {"prop_am_vodka_pilok_bottle_01a", {-0.042f, -0.042f, 0.000f}, {0.042f, 0.042f, 0.349f}},
    {"prop_am_whiskey_johnsamuels_bottle_01a", {-0.053f, -0.030f, 0.000f}, {0.053f, 0.030f, 0.241f}},
    {"prop_am_whiskey_richards_bottle_01a", {-0.042f, -0.042f, -0.000f}, {0.042f, 0.042f, 0.328f}},
    {"prop_am_whiskey_satanspit_bottle_01a", {-0.065f, -0.029f, 0.000f}, {0.065f, 0.029f, 0.246f}},
    {"prop_am_whiskey_thirdleg_bottle_01a", {-0.066f, -0.066f, 0.000f}, {0.066f, 0.066f, 0.307f}},
    {"prop_am_wine_chateaurosenburg_bottle_01a", {-0.042f, -0.043f, 0.000f}, {0.042f, 0.042f, 0.336f}},
    {"prop_am_wine_chateauvezelay_bottle_01b", {-0.048f, -0.049f, 0.000f}, {0.048f, 0.050f, 0.341f}},
    {"prop_am_shaker_bar_01a", {-0.046f, -0.046f, 0.000f}, {0.046f, 0.046f, 0.179f}},
    {"prop_am_ice_cooler_01a", {-0.091f, -0.091f, 0.000f}, {0.091f, 0.080f, 0.216f}},
    {"prop_am_bowl_fruit_01a", {-0.108f, -0.108f, 0.007f}, {0.108f, 0.108f, 0.140f}},
    {"prop_am_coffee_machine_02b", {-0.313f, -0.210f, 0.000f}, {0.315f, 0.226f, 0.569f}},
    {"veg_pot_orchid_int_03", {-0.493f, -0.572f, 0.000f}, {0.389f, 0.547f, 0.884f}},
    {"prop_am_chair_stool_38a", {-0.742f, -0.211f, 0.000f}, {0.742f, 0.211f, 0.450f}},
    {"prop_am_book_art_01b", {-0.113f, -0.151f, 0.000f}, {0.113f, 0.151f, 0.024f}},
    {"veg_pot_birdofparadise_med_02", {-0.629f, -0.615f, 0.000f}, {0.604f, 0.546f, 1.938f}},
    {"veg_pot_moneytree_lrg_01", {-0.626f, -0.575f, 0.000f}, {0.665f, 0.530f, 1.992f}},
    {"prop_am_game_controller_01a", {-0.086f, -0.046f, -0.000f}, {0.087f, 0.068f, 0.064f}},  // the one in his hands
};
enum Part2 { kJukebox, kTv, kTvBench, kConsole, kPadProp, kPoolTable, kPoolLight, kCueRack, kCue, kRackCue, kPoolTop, kBall0, kBarSet = kBall0 + 16, kBarStool, kBarLamp, kGlassLow, kGlassFlute, kGlassMartini, kGlassLong, kGlassWine, kRumA, kRumB, kVodka2, kWhiskeyA, kWhiskeyB, kWhiskeyC, kWhiskeyD, kWineA, kWineB, kShaker, kIce, kFruit, kCoffee, kOrchid, kBenchSoft, kArtBook, kPlantTall, kPlantTree, kCalPad, kParts2Count };
static_assert(sizeof(kPartRows) / sizeof(kPartRows[0]) == size_t(kParts2Count));
struct ThingRow { int part, place; float x, y, z, pitch, yaw; bool solid, lamp, unseen = false; };
constexpr ThingRow kThings[] = {  // the sixteen balls are not here: rackSpot() has them
    {kJukebox, kAtJuke, 0.f, 0.f, 0.8005f, 0, 0, true, true},
    {kTv, kAtTv, 0.f, -0.115f, 1.720f, 0, 0, false, false},
    {kTvBench, kAtTv, 0.f, -0.270f, 0.225f, 0, 0, true, false},
    {kConsole, kAtTv, -0.55f, -0.280f, 0.4935f, 0, 0, false, false},
    {kCalPad, kAtTv, 0.18f, -2.800f, 0.482f, 0, 195, false, false},    // on the round table until Cal takes it
    {kPadProp, kAtTv, -0.28f, -2.680f, 0.482f, 0, 160, false, false},
    {kPoolTable, kAtPool, 0.f, 0.f, 0.3995f, 0, 0, true, false},
    {kPoolTop, kAtPool, 0.f, 0.f, 0.7460f, 0, 0, false, false},        // clean cloth and rails: on the table's own lies a note, out of order, its corners 2 cm up
    {kPoolLight, kAtPool, 0.f, 0.f, kLoungeCeil - 0.783f, 0, 0, false, true},
    {kCueRack, kAtCues, 0.f, -0.040f, 1.500f, 0, 0, false, false},
    {kRackCue, kAtCues, -0.200f, -0.0355f, 1.480f, 0, 0, false, false}, {kRackCue, kAtCues, -0.070f, -0.0355f, 1.480f, 0, 0, false, false},
    {kRackCue, kAtCues, 0.070f, -0.0355f, 1.480f, 0, 0, false, false}, {kRackCue, kAtCues, 0.200f, -0.0355f, 1.480f, 0, 0, false, false},
    {kCue, kAtPool, 0.730f, 0.f, 0.8385f, -90, 0, false, false},        // on the edge until somebody plays
};
// What only stands there, by the point the game's files count from (its foot), in its place's own measure. kSetRows are of kPartRows, kLoungeRows of kLounge.
struct SetRow { int part, place; float x, y, z, yaw; bool solid, lamp; };
constexpr SetRow kSetRows[] = {
    // the bar: counter with the lit stone, the wall with its shelves, in one piece; the four stools
    {kBarSet, kAtBar, 3.298f, 9.363f, 4.045f, 7.0f, true, false}, {kBarStool, kAtBar, 1.466f, 0.000f, 0.000f, 0.0f, true, false}, {kBarStool, kAtBar, 0.410f, 0.000f, 0.000f, 0.0f, true, false},
    {kBarStool, kAtBar, -0.645f, 0.000f, 0.000f, 0.0f, true, false}, {kBarStool, kAtBar, -1.701f, 0.000f, 0.000f, 0.0f, true, false}, {kBarLamp, kAtBar, -0.100f, -0.930f, kLoungeCeil - 0.040f, 0.0f, false, true},
    // on its shelves and its counter: as the game sets its own
    {kGlassLow, kAtBar, 0.140f, -4.538f, 1.364f, -27.0f, false, false}, {kGlassLow, kAtBar, 0.025f, -4.538f, 1.364f, -27.0f, false, false}, {kGlassLow, kAtBar, -0.093f, -4.538f, 1.364f, -27.0f, false, false},
    {kGlassMartini, kAtBar, -1.283f, -4.535f, 1.364f, 24.0f, false, false}, {kGlassMartini, kAtBar, -1.155f, -4.535f, 1.364f, 24.0f, false, false}, {kGlassMartini, kAtBar, -1.024f, -4.535f, 1.364f, 24.0f, false, false},
    {kGlassLong, kAtBar, -0.700f, -4.539f, 1.364f, 24.0f, false, false}, {kGlassLong, kAtBar, -0.609f, -4.539f, 1.364f, 24.0f, false, false}, {kGlassLong, kAtBar, -0.516f, -4.539f, 1.364f, 24.0f, false, false},
    {kGlassWine, kAtBar, -1.853f, -4.534f, 1.364f, -49.0f, false, false}, {kGlassWine, kAtBar, -1.733f, -4.534f, 1.364f, -49.0f, false, false}, {kGlassWine, kAtBar, -1.615f, -4.534f, 1.364f, -49.0f, false, false},
    {kRumA, kAtBar, 0.920f, -4.554f, 1.364f, -179.0f, false, false}, {kRumB, kAtBar, 0.793f, -4.538f, 1.364f, -179.0f, false, false}, {kVodka2, kAtBar, 1.128f, -4.572f, 1.364f, -4.0f, false, false},
    {kWhiskeyA, kAtBar, 1.290f, -4.519f, 1.364f, -4.0f, false, false}, {kWhiskeyB, kAtBar, 1.415f, -4.573f, 1.364f, -4.0f, false, false}, {kWhiskeyC, kAtBar, 1.663f, -4.513f, 1.364f, -179.0f, false, false},
    {kWhiskeyD, kAtBar, 1.957f, -4.522f, 1.364f, 1.0f, false, false}, {kWineA, kAtBar, 0.346f, -4.561f, 1.364f, -179.0f, false, false}, {kWineB, kAtBar, 0.461f, -4.568f, 1.364f, -179.0f, false, false},
    {kFruit, kAtBar, 0.534f, -4.524f, 0.899f, 7.0f, false, false}, {kShaker, kAtBar, 0.762f, -4.488f, 0.899f, -27.0f, false, false}, {kIce, kAtBar, 0.945f, -4.492f, 0.899f, 125.0f, false, false},
    {kCoffee, kAtBar, -1.047f, -4.187f, 0.899f, 180.0f, false, false}, {kOrchid, kAtBar, -2.106f, -0.923f, 1.054f, 112.0f, false, false},
    // on the tables, the benches and the plants
    {kGlassLow, kAtTv, -0.460f, -2.320f, 0.450f, 0.0f, false, false}, {kGlassLong, kAtTv, 0.500f, -2.620f, 0.450f, 0.0f, false, false}, {kArtBook, kAtTv, 0.360f, -2.180f, 0.450f, 25.0f, false, false},
    {kGlassMartini, kAtTv, 2.000f, -4.360f, 0.600f, 0.0f, false, false}, {kGlassFlute, kAtShell, -0.130f, 0.020f, 0.600f, 0.0f, false, false}, {kGlassFlute, kAtShell, 0.020f, -0.120f, 0.600f, 0.0f, false, false},
    {kBenchSoft, kAtCues, -1.750f, -0.360f, 0.000f, 0.0f, true, false}, {kBenchSoft, kAtCues, 1.750f, -0.360f, 0.000f, 0.0f, true, false}, {kGlassLong, kAtCues, 2.820f, -0.440f, 0.600f, 0.0f, false, false},
    {kPlantTall, kAtTv, -3.850f, -0.750f, 0.000f, 0.0f, true, false}, {kPlantTall, kAtTv, 3.850f, -0.750f, 0.000f, 130.0f, true, false}, {kPlantTree, kAtCues, -3.150f, -0.750f, 0.000f, 40.0f, true, false},
};
constexpr SetRow kLoungeRows[] = {
    // the TV corner: light stone behind the screen, the black sofa and two chairs on a rug round the marble table, a lamp over it and one at each end
    {kStone, kAtTv, -2.500f, -0.003f, 1.575f, 0.0f, false, false}, {kStone, kAtTv, -1.250f, -0.003f, 1.575f, 0.0f, false, false}, {kStone, kAtTv, 0.000f, -0.003f, 1.575f, 0.0f, false, false},
    {kStone, kAtTv, 1.250f, -0.003f, 1.575f, 0.0f, false, false}, {kStone, kAtTv, 2.500f, -0.003f, 1.575f, 0.0f, false, false}, {kSofaBlack, kAtTv, 0.000f, -4.350f, 0.000f, 180.0f, true, false},
    {kChairTufted, kAtTv, -2.000f, -2.850f, 0.000f, 144.0f, true, false}, {kChairTufted, kAtTv, 2.000f, -2.850f, 0.000f, -144.0f, true, false}, {kTableRound, kAtTv, 0.000f, -2.450f, 0.000f, 0.0f, true, false},
    {kRugSquare, kAtTv, 0.000f, -3.000f, 0.000f, 0.0f, false, false}, {kTableSide, kAtTv, -2.000f, -4.400f, 0.000f, 0.0f, true, false}, {kTableSide, kAtTv, 2.000f, -4.400f, 0.000f, 0.0f, true, false},
    {kLampCube, kAtTv, -2.550f, -4.750f, 0.000f, 0.0f, true, true}, {kLampCube, kAtTv, 2.550f, -4.750f, 0.000f, 0.0f, true, true}, {kPendant, kAtTv, 0.000f, -2.450f, kLoungeCeil - 0.042f, 0.0f, false, true},
    // beside the cues: pictures
    {kArtSun, kAtCues, -1.750f, -0.002f, 1.050f, 0.0f, false, false}, {kArtRust, kAtCues, 1.800f, -0.002f, 0.950f, 0.0f, false, false}, {kTableSide, kAtCues, 2.850f, -0.400f, 0.000f, 0.0f, true, false},
    // at the rail: two chairs, a table between them, a lamp behind
    {kChairShell, kAtShell, -0.950f, 0.000f, 0.000f, 160.0f, true, false}, {kChairShell, kAtShell, 0.950f, 0.000f, 0.000f, 200.0f, true, false}, {kTableSide, kAtShell, 0.000f, 0.050f, 0.000f, 0.0f, true, false},
    {kCooler, kAtShell, 0.050f, 0.080f, 0.600f, 0.0f, false, false}, {kLampWide, kAtShell, 0.000f, -1.000f, 0.000f, 180.0f, true, true},
};
// The light its lamps give, drawn (ported_skybase_beam.inl): place, x, y, z, colour, how far, how strong by day and by night.
struct GlowRow { int place; float x, y, z; unsigned char r, g, b; float range, day, night; };
constexpr GlowRow kGlowRows[] = {
    {kAtBar, 0.f, 1.60f, 2.60f, 255, 222, 190, 6.0f, 14000.f, 11900.f},
    {kAtBar, -1.30f, -0.93f, 2.10f, 255, 226, 196, 5.0f, 11000.f, 9350.f}, {kAtBar, 1.10f, -0.93f, 2.10f, 255, 226, 196, 5.0f, 11000.f, 9350.f}, {kAtBar, 0.f, -2.90f, 3.30f, 255, 232, 208, 4.5f, 11000.f, 9350.f},
    {kAtPool, 0.f, -0.45f, 2.35f, 255, 238, 212, 5.5f, 16000.f, 13600.f}, {kAtPool, 0.f, 0.45f, 2.35f, 255, 238, 212, 5.5f, 16000.f, 13600.f},
    {kAtCues, -1.75f, -1.70f, 3.50f, 255, 230, 204, 5.0f, 13000.f, 11050.f}, {kAtCues, 1.75f, -1.70f, 3.50f, 255, 230, 204, 5.0f, 13000.f, 11050.f},
    {kAtTv, -2.40f, -1.70f, 3.60f, 255, 230, 204, 5.0f, 12000.f, 10200.f}, {kAtTv, 2.40f, -1.70f, 3.60f, 255, 230, 204, 5.0f, 12000.f, 10200.f}, {kAtTv, 0.f, -2.45f, 2.15f, 255, 226, 196, 5.5f, 13000.f, 11050.f},
    {kAtTv, -2.55f, -4.75f, 1.45f, 255, 214, 170, 4.0f, 6000.f, 5100.f}, {kAtTv, 2.55f, -4.75f, 1.45f, 255, 214, 170, 4.0f, 6000.f, 5100.f},
    {kAtShell, 0.f, -0.95f, 1.75f, 255, 214, 170, 4.5f, 8000.f, 6800.f}, {kAtJuke, 0.f, -0.75f, 1.20f, 255, 158, 96, 3.0f, 4500.f, 3825.f},
};
struct GuestRow {
    const char* who;
    const char* models[3];   // the first the game has; the last there is is asked for again and again. Who is meant by name has no other: nobody stands in for them
    unsigned does[3];        // the game's scenarios: the first that takes
    unsigned music;          // instead, while the jukebox plays; 0: the same
    int place;
    bool sits;
    float seat[4], stand[4];  // where the seat is, and where to stand beside it (or stand at all): x, y, z, yaw
};
constexpr unsigned kSitBarDrink = 0x016476CCu, kSitStool = 0x65CCB4C3u, kSitSofaTv = 0xA16BAC02u, kSitSofaMid = 0xDCB81ADDu, kSitBench = 0xC5704764u, kSitArmDrink = 0x00F53088u, kSitChair = 0xC14878EDu,
                   kStandDrink = 0x68AA60CBu, kStandVibe = 0xC5F4E955u, kNod = 0x24B4D1A8u, kCleanGlass = 0x65DD0BBCu, kBehindCounter = 0x42F05C9Bu;
constexpr int kNamed = 7, kLoungePeople = kNamed + kCastCount - kCastGuests, kShark = 5, kCal = 6;
constexpr GuestRow kGuestRows[kLoungePeople] = {
    {"Bartender", {kCast[kCastBar].model, kCast[kCastBar].spare, "s_m_x_aa_bartenderdive_00"}, {kCleanGlass, kBehindCounter, kBehindCounter}, 0, kAtBar, false, {}, {0.10f, -2.20f, 1.02f, 0.f}},
    {"Kodak Black", {"cs_tal_kb", nullptr, nullptr}, {kStandDrink, kStandVibe, kStandVibe}, kStandVibe, kAtBar, false, {}, {3.00f, -0.55f, 1.02f, -14.f}},  // at the counter's end, the two of them talking
    {"Sexyy Red", {"cs_tal_sr", nullptr, nullptr}, {kStandDrink, kStandVibe, kStandVibe}, kNod, kAtBar, false, {}, {3.25f, 0.50f, 1.02f, 160.f}},
    {"Boobie Ike", {"cs_boobie_ike", "cs_tal_dj_sj", nullptr}, {kSitBench, kSitChair, kStandDrink}, 0, kAtTv, true, {1.838f, -2.628f, 0.50f, 36.f}, {3.00f, -3.40f, 1.02f, 40.f}},  // the right one of the two chairs, on the point of its file
    {"Dre'Quan", {"cs_drequan", "cs_tal_dj_bd", nullptr}, {kSitArmDrink, kSitChair, kSitBench}, 0, kAtShell, true, {-0.915f, 0.097f, 0.50f, -20.f}, {-1.90f, 0.30f, 1.02f, 0.f}},
    {"The Pool Shark", {"cs_pool_shark", "cs_tal_sk", nullptr}, {kStandVibe, kStandDrink, kStandDrink}, 0, kAtPool, false, {}, {1.95f, 0.85f, 1.02f, 105.f}},
    {"Cal", {"cs_cal", nullptr, nullptr}, {kSitBench, kSitChair, kSitSofaMid}, 0, kAtTv, true, {0.75f, -4.151f, 0.50f, 0.f}, {1.20f, -5.45f, 1.02f, 0.f}},  // on the sofa, the other side of it is yours
    // The new guests: on top of the others, and the first to stay away when the game has little room left. Who they are: _cast.
    {"Guest at the jukebox", {kCast[kCastGuests].model, nullptr, nullptr}, {kStandDrink, kStandVibe, kStandVibe}, kStandVibe, kAtJuke, false, {}, {1.20f, -0.80f, 1.02f, 57.f}},
    {"Guest at the rail", {kCast[kCastGuests + 1].model, nullptr, nullptr}, {kSitArmDrink, kSitChair, kStandDrink}, 0, kAtShell, true, {0.915f, 0.097f, 0.50f, 20.f}, {1.90f, 0.30f, 1.02f, 0.f}},
    {"Guest at the pool", {kCast[kCastGuests + 2].model, nullptr, nullptr}, {kStandDrink, kStandVibe, kStandVibe}, 0, kAtPool, false, {}, {-2.30f, -2.10f, 1.02f, -48.f}},
    {"Guest by the cars", {kCast[kCastGuests + 3].model, nullptr, nullptr}, {kStandDrink, kStandVibe, kStandVibe}, 0, kAtCars, false, {}, {5.70f, 0.20f, 1.02f, -120.f}},
    {"The man with her", {kCast[kCastGuests + 4].model, nullptr, nullptr}, {kStandVibe, kStandDrink, kStandDrink}, 0, kAtCars, false, {}, {5.20f, -0.65f, 1.02f, -32.f}},
    {"Guest by the last car", {kCast[kCastGuests + 5].model, nullptr, nullptr}, {kStandDrink, kStandVibe, kStandVibe}, 0, kAtCars, false, {}, {-5.20f, -1.20f, 1.02f, 93.f}},
};
constexpr float kStools[4][3] = {{1.466f, 0.f, 0.f}, {0.410f, 0.f, 0.f}, {-0.645f, 0.f, 0.f}, {-1.701f, 0.f, 0.f}};  // of the bar's place: x, y, turn; all four are yours
constexpr float kStoolSeat[2] = {-0.050f, 0.750f};  // its seat by the game's file, in the stool's own measure: y, z
constexpr float kPoolYou[4] = {-1.95f, -0.60f, 1.02f, -90.f};  // where you wait while you play
// ---- the end of the data ----
constexpr int kLoungePieces = int(sizeof(kThings) / sizeof(kThings[0]) + sizeof(kSetRows) / sizeof(kSetRows[0]) + sizeof(kLoungeRows) / sizeof(kLoungeRows[0])) + 16 + 5;  // with the balls and the picture on the TV
static_assert(kLoungePieces <= 120);
constexpr int kParts2From = 900;
static_assert(kParts2Count <= 60);  // the looks' pieces begin at 960
constexpr int part2(int p) { return kParts2From + p; }
const Model& model2(int p) {
    static const std::vector<Model> all = [] { std::vector<Model> v; for (const PartRow& r : kPartRows) v.push_back({r.name, game::vec(r.lo[0], r.lo[1], r.lo[2]), game::vec(r.hi[0], r.hi[1], r.hi[2])}); return v; }();
    return all[size_t(p)];
}
void loungePlan();
