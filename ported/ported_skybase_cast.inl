#ifndef NOCAT_SKYBASE_CAST
#define NOCAT_SKYBASE_CAST
// Who works and who visits in the skybase: names and numbers only. To have somebody else, change the one line: the model, and which of its outfits (that number
// always gives the same person: face, hair and clothes). The second pair stands in when the first model doesn't come. Included by _lounge2_parts and _looks_data.
struct Cast { const char* model; int outfit; const char* spare; int spareOutfit; };
enum CastRole { kCastGuns, kCastClothes, kCastBarber, kCastTattoo, kCastBar, kCastGuests, kCastCount = kCastGuests + 6 };
constexpr Cast kCast[kCastCount] = {
    /* gun clerk     */ {"s_f_x_aa_bartenderdive_00", 4, "s_f_x_aa_ammunationcity_00", 4},
    /* clothes clerk */ {"s_f_x_aa_shopkeeperclothingstorefashion_00", 0, "s_f_x_aa_shopkeeperclothinghigh_00", 4},
    /* barber        */ {"s_f_x_sy_clipfade_00", 3, "s_f_x_ha_kurtsbarber_00", 2},
    /* tattooist     */ {"s_f_x_ob_tattooparlour_casual_mixed_low_00", 1, "s_f_x_ct_tattooparlour_casual_mixed_low_00", 1},
    /* bartender     */ {"s_f_x_aa_barstaffthevault_00", 0, "s_f_x_aa_barstaffformal_00", 6},
    /* at the bar    */ {"a_f_m_aa_corporate_formal_mixed_high_00", 8, nullptr, -1},                  // woman 2
    /* TV corner     */ {"a_f_x_aa_localrefined_nightlife_mixed_high_00", 8, nullptr, -1},            // woman 1
    /* pool table    */ {"a_f_x_aa_shopping_mixed_mixed_high_00", 12, nullptr, -1},                   // woman 3
    /* purple car    */ {"a_f_x_aa_promotergirl_nightlife_mixed_mid_00", 0, nullptr, -1},             // woman 4
    /* with her      */ {"a_m_x_aa_internationalbros_nightlife_mixed_mid_00", 6, nullptr, -1},        // man 1
    /* black car     */ {"a_f_x_aa_entrepreneurbohemianrefined_mixed_mixed_mid_00", 4, nullptr, -1},  // woman 6
};
// The rest of the sheet: gun clerk 3 s_f_x_aa_ammunationcity_00 4 (2, s_f_x_aa_clubdj_00 8, has no greeting); clothes 2 s_f_x_aa_shopkeeperclothinghigh_00 4, 3
// s_f_x_aa_shopkeeperclothingstorefashion_00 6; barber 2 s_f_x_ha_kurtsbarber_00 2, 3 s_f_x_wb_oomph_00 1; tattooist 2 s_f_x_ob_tattooparlour_casual_mixed_low_00 3,
// 3 s_f_x_ct_tattooparlour_casual_mixed_low_00 1; bartender 2 s_f_x_aa_barstaffformal_00 6, 3 s_f_x_aa_bartenderdive_00 12; woman 5
// a_f_x_aa_hiphop_nightlife_mixed_mid_00 0; man 2 s_m_x_aa_barhipsterstaff_00 0, man 3 s_m_x_aa_barstaffformal_00 24.
constexpr unsigned kCastHello = 0x816ACEDFu;  // the greeting all of the staff's voices have
constexpr int castOutfit(int role, int which) { return which == 0 ? kCast[role].outfit : which == 1 ? kCast[role].spareOutfit : -1; }  // -1: as the game makes them
#endif
