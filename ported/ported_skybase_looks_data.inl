// The skybase: the barber's and tattooist's corner, as plain data: no code of the menu is needed to read it, so another program can build the same corner.
// Every model is what the game's own barber shops and tattoo parlours are furnished with (ss24_har_1_gfa, ss10_tat_1_gfa, sn27_tat_1_gf).
// The corner's own measure: its zero is at the foot of the wall behind it, in the middle; x along the wall, y INTO the wall, so what stands before the wall has
// a y below 0; z up. That is how the game's props stand too: their front looks to -y. Metres and degrees.
// To move the whole corner only kLooksCorner is changed: where its zero is in the room, and how it is turned (0: before the back wall, looking at the view;
// -90: at the right wall; 90: at the left wall). It takes 3.3 m of wall and 2.2 m before it, and you stand 0.6 m further out.
struct LooksCorner { float x, y, yaw; };
constexpr LooksCorner kLooksCorner = {kOwn ? -11.60f : -13.67f, kOwn ? -12.65f : 6.95f, kOwn ? 180.f : 173.f};
enum LooksPart { kLookWorktop, kLookBarberChair, kLookHairDye, kLookNailSet, kLookTattooChair, kLookCart, kLookInk, kLookNeedles, kLookSheetA, kLookSheetB, kLookSheetC, kLookTaskLamp, kLooksParts };
struct LooksThing { const char* model; float lo[3], hi[3]; float x, y, z, yaw; bool solid; };  // its box as the game's files have it; where its own zero stands
constexpr LooksThing kLooksThings[kLooksParts] = {
    // the barber's place: worktop with its mirror, the chair with its back to it, as in the shops
    {"mint_worktop_barber_01a", {-0.767f, -0.719f, 0.000f}, {0.735f, 0.002f, 2.051f}, -0.830f, 0.000f, 0.000f, 0.f, true},
    {"prop_am_chair_barber_01a", {-0.365f, -0.625f, 0.000f}, {0.365f, 0.528f, 1.350f}, -0.820f, -1.480f, 0.000f, 0.f, true},
    {"prop_am_barber_hairdye_01a", {-0.034f, -0.034f, 0.000f}, {0.034f, 0.034f, 0.223f}, -1.420f, -0.160f, 0.900f, 35.f, false},
    {"prop_am_varnish_nail_01a", {-0.165f, -0.155f, 0.000f}, {0.088f, 0.155f, 0.228f}, -0.330f, -0.300f, 0.900f, 0.f, false},
    // the tattooist's: chair, cart with inks and machine, a lamp over the chair, three sheets of the parlours' drawings on the wall
    {"prop_am_chair_tattoo_01a", {-0.395f, -0.789f, 0.000f}, {0.395f, 0.695f, 1.550f}, 0.960f, -1.300f, 0.000f, 0.f, true},
    {"prop_am_cart_metal_02a", {-0.362f, -0.224f, 0.000f}, {0.353f, 0.220f, 0.818f}, 0.900f, -0.270f, 0.000f, 0.f, true},
    {"prop_am_tattoo_ink_03a", {-0.226f, -0.113f, 0.000f}, {0.229f, 0.112f, 0.261f}, 0.790f, -0.200f, 0.818f, 0.f, false},
    {"prop_am_tattoo_clutter_01c", {-0.180f, -0.160f, 0.000f}, {0.084f, 0.213f, 0.057f}, 1.150f, -0.290f, 0.818f, 0.f, false},
    {"mint_2d_tattoo_flashsheet_07a", {-0.234f, -0.003f, -0.166f}, {0.234f, 0.003f, 0.166f}, 0.420f, -0.006f, 1.720f, 0.f, false},
    {"mint_2d_tattoo_flashsheet_04a", {-0.172f, -0.001f, -0.221f}, {0.172f, 0.001f, 0.221f}, 0.900f, -0.006f, 1.720f, 0.f, false},
    {"mint_2d_tattoo_flashsheet_09a", {-0.229f, -0.002f, -0.172f}, {0.229f, 0.002f, 0.172f}, 1.375f, -0.006f, 1.720f, 0.f, false},
    {"prop_am_light_floor_task_01a", {-0.130f, -0.500f, 0.000f}, {0.130f, 0.170f, 1.500f}, 0.290f, -0.270f, 0.000f, 0.f, true},
};
struct LooksLight { float x, y; };                                    // a spot in the ceiling, one of the room's own kind
constexpr LooksLight kLooksLight = {0.05f, -1.75f};
#include "ported_skybase_cast.inl"
// Who works there (who exactly: _cast): people of the game's own shops, the first whose model comes. In place of a counter they do what the shops' staff does ("Stand Shopkeeper").
struct LooksPerson { const char* name; const char* models[3]; float x, y, yaw; };  // yaw: where they look, 0 out into the room
constexpr unsigned kLooksStaffDoes = 0x2380A8BFu;
constexpr LooksPerson kLooksPeople[2] = {  // our own building: behind the counters of the two shops there (own_places)
    {"Barber", {kCast[kCastBarber].model, kCast[kCastBarber].spare, "s_f_x_ha_sarasunisexsalon_00"}, kOwn ? -4.82f : -0.020f, kOwn ? -5.50f : -1.450f, 0.f},
    {"Tattooist", {kCast[kCastTattoo].model, kCast[kCastTattoo].spare, "s_f_x_dt_tattooparlour_casual_mixed_low_00"}, kOwn ? -0.03f : 1.750f, kOwn ? -5.60f : -1.350f, 0.f},
};
// Where you stand, looking at the corner: hair, nails, tattoos; and beside the mirror, to go back to the look you came with
struct LooksPlace { float x, y, reach; };
enum { kLookHair, kLookNails, kLookTattoo, kLookUndo, kLookPlaces };
constexpr LooksPlace kLooksPlaces[kLookPlaces] = {
    kOwn ? LooksPlace{-4.82f, -7.50f, 0.75f} : LooksPlace{-1.05f, -2.80f, 0.62f}, kOwn ? LooksPlace{-3.22f, -7.25f, 0.60f} : LooksPlace{0.10f, -3.00f, 0.50f},
    kOwn ? LooksPlace{0.07f, -7.75f, 0.75f} : LooksPlace{1.25f, -2.80f, 0.62f}, kOwn ? LooksPlace{-2.92f, -5.55f, 0.55f} : LooksPlace{-1.62f, -1.35f, 0.45f}};
