// Tables of Engine n' Drivetrain Swaps (Tokochev23, 09caff5, MIT; see ported_engines.cpp), without its shop items, part ids and prices.
constexpr uint32_t HashName(const char* text) {
    uint32_t hash = 0;
    for (; *text; text++) {
        hash += (uint8_t)*text;
        hash += hash << 10;
        hash ^= hash >> 6;
    }
    hash += hash << 3;
    hash ^= hash >> 11;
    return hash + (hash << 15);
}

// The game has nine engine families. Every car comes with one of them, and workshops sell its four stages.
struct Family {
    uint32_t donor;     // the car we name the family after
    uint32_t stages[4]; // part ids, stage 1 to 4
};

enum EngineFamily : uint8_t { BANSHEE, TEMPESTA, STALLION, DEVANITY, SULTAN, TRANSGRESSOR, GRANGER, BLISTA, NEON, FAMILY_COUNT };

constexpr Family FAMILIES[FAMILY_COUNT] = {
    {HashName("banshee"),
     {0x1E8930A1, 0x1046941C, 0x04BF7D0E, 0xEE815092}},
    {HashName("tempesta"),
     {0xAD4B8624, 0x202B6BE6, 0x11EDCF6B, 0x05F7B77F}},
    {HashName("stallion"),
     {0xC0B22743, 0xB2780ACF, 0x194A586E, 0xAF0083DC}},
    {HashName("devanity"),
     {0x71F2D7BB, 0x84E1FD99, 0x55231E1C, 0x2894C4FC}},
    {HashName("sultan"),
     {0x1D07C02C, 0xA06346E5, 0x93CC2DB7, 0x83FD8E1A}},
    {HashName("transgressor"),
     {0xA6445F6C, 0xA80762F2, 0xC2FB98DA, 0xD4AA3C37}},
    {HashName("granger3600lx"),
     {0xE138DC3E, 0xEFEB79A3, 0x2711E7F7, 0xB46A82A2}},
    {HashName("blista2"),
     {0x77B196AF, 0x86EB3522, 0xA4136F72, 0x2D588206}},
    {HashName("neon"),
     {0xB5A62D4F, 0x8824D259, 0xBA45B69A, 0x659A0D44}},
};

// The engines. Power, gears and sound come from the donor. Sizes are from the real cars.
struct Engine {
    const char* name;   // in our file: never change these
    const char* title;  // in the menu
    uint32_t donor;
};

constexpr Engine ENGINES[] = {
    {"Vitello", "2010s V12 6.5L, Vitello", HashName("vitello")},
    {"Jubilee", "2010s V12 6.75L, Jubilee", HashName("jubilee")},
    {"Cheetah", "'90s Flat-12 4.9L, Cheetah Classic", HashName("cheetah2")},
    {"Tempesta", "2010s V10 5.2L, Tempesta", HashName("tempesta")},
    {"Banshee", "'90s V10 8.0L, Banshee", HashName("banshee")},
    {"Buffalo", "2010s V8 6.2L, Buffalo", HashName("buffalo6")},
    {"Dominator", "2010s V8 5.0L, Dominator GT", HashName("dominator9")},
    {"Jugular", "2010s Supercharged V8 5.0L, Jugular", HashName("jugular")},
    {"Granger", "2010s V8 5.3L, Granger 3600LX", HashName("granger3600lx")},
    {"Sandking", "2010s V8 Diesel 6.7L, Sandking XL", HashName("sandking_4dr")},
    {"Vamos", "'70s V8 5.7L, Vamos", HashName("vamos")},
    {"Stallion", "'60s V8 5.7L, Stallion", HashName("stallion")},
    {"Transgressor", "'60s V8 4.7L, Transgressor", HashName("transgressor")},
    {"Devanity", "'50s V8 6.4L, Devanity", HashName("devanity")},
    {"Comet", "2020s Flat-6 3.0L, Comet S2", HashName("comet7")},
    {"CometRetro", "'80s Flat-6 3.3L, Comet Retro", HashName("cometretro")},
    {"Elegy", "'90s I6 2.6L, Elegy", HashName("elegy")},
    {"FR36", "2000s V6 3.5L, FR36", HashName("fr36")},
    {"Grouse", "'90s I5 2.5L, Grouse", HashName("grouse")},
    {"Sultan", "'90s I4 2.0L, Sultan", HashName("sultan")},
    {"Futo", "'80s I4 1.6L, Futo", HashName("futo")},
    {"Blista", "'80s I4 1.5L, Blista", HashName("blista2")},
    {"Neon", "2020s Dual Motor Electric, Neon", HashName("neon")},
};
constexpr int ENGINE_COUNT = sizeof(ENGINES) / sizeof(ENGINES[0]);

// The family each car comes with.
struct Car {
    uint32_t model;
    EngineFamily family;
};

constexpr Car CARS[] = {
    {HashName("akane"), SULTAN},
    {HashName("aleutian"), TEMPESTA},
    {HashName("allander"), GRANGER},
    {HashName("animus"), SULTAN},
    {HashName("arcturus"), TRANSGRESSOR},
    {HashName("asterope2"), TRANSGRESSOR},
    {HashName("astron"), BANSHEE},
    {HashName("baller2"), SULTAN},
    {HashName("baller8"), TEMPESTA},
    {HashName("bandito"), GRANGER},
    {HashName("banshee"), BANSHEE},
    {HashName("bfinjection4"), GRANGER},
    {HashName("bison"), GRANGER},
    {HashName("bison1800"), GRANGER},
    {HashName("bison3800"), GRANGER},
    {HashName("bison4"), BLISTA},
    {HashName("bison900"), BLISTA},
    {HashName("blista2"), BLISTA},
    {HashName("bobcatxl"), BLISTA},
    {HashName("bogan"), SULTAN},
    {HashName("buccaneer"), STALLION},
    {HashName("buffalo"), BANSHEE},
    {HashName("buffalo6"), BANSHEE},
    {HashName("burrito"), STALLION},
    {HashName("caracara4x4"), GRANGER},
    {HashName("carbonizzare"), TEMPESTA},
    {HashName("cavalcade3"), TEMPESTA},
    {HashName("chavosxs"), TRANSGRESSOR},
    {HashName("cheetah2"), BLISTA},
    {HashName("chino"), DEVANITY},
    {HashName("comet7"), BANSHEE},
    {HashName("cometretro"), BLISTA},
    {HashName("contender"), GRANGER},
    {HashName("coquette"), BANSHEE},
    {HashName("coquette2"), STALLION},
    {HashName("coquette4"), TEMPESTA},
    {HashName("crawler"), BLISTA},
    {HashName("cypher"), BANSHEE},
    {HashName("declasse500"), STALLION},
    {HashName("devanity"), DEVANITY},
    {HashName("deviant"), STALLION},
    {HashName("dominator"), BANSHEE},
    {HashName("dominator7"), BANSHEE},
    {HashName("dominator9"), BANSHEE},
    {HashName("dominatorbuggy"), STALLION},
    {HashName("dominatorclassic"), STALLION},
    {HashName("dorado"), GRANGER},
    {HashName("drafter"), SULTAN},
    {HashName("dubsta"), GRANGER},
    {HashName("elegy"), SULTAN},
    {HashName("emerus"), TEMPESTA},
    {HashName("emperor"), DEVANITY},
    {HashName("feroci"), SULTAN},
    {HashName("fr36"), SULTAN},
    {HashName("furia"), TEMPESTA},
    {HashName("futo"), BLISTA},
    {HashName("ganado"), BLISTA},
    {HashName("gauntlet4"), BANSHEE},
    {HashName("gauntlet5"), STALLION},
    {HashName("granger"), GRANGER},
    {HashName("granger3600lx"), GRANGER},
    {HashName("gresleyxt"), STALLION},
    {HashName("greta"), SULTAN},
    {HashName("grouse"), TRANSGRESSOR},
    {HashName("growler"), BANSHEE},
    {HashName("hellion"), BLISTA},
    {HashName("hermes"), STALLION},
    {HashName("hustler"), STALLION},
    {HashName("impaler5"), STALLION},
    {HashName("impaler6"), DEVANITY},
    {HashName("infernus2"), BLISTA},
    {HashName("intruder"), SULTAN},
    {HashName("italirsx"), TEMPESTA},
    {HashName("jubilee"), TEMPESTA},
    {HashName("jugular"), BANSHEE},
    {HashName("kamacho"), GRANGER},
    {HashName("landstalker2"), GRANGER},
    {HashName("lasso"), BLISTA},
    {HashName("lowline"), SULTAN},
    {HashName("mambagt"), BLISTA},
    {HashName("manana"), DEVANITY},
    {HashName("marshall"), GRANGER},
    {HashName("meritlx"), TRANSGRESSOR},
    {HashName("mesa"), GRANGER},
    {HashName("minivan"), DEVANITY},
    {HashName("montagne"), GRANGER},
    {HashName("montagnepu"), GRANGER},
    {HashName("montagnexl"), GRANGER},
    {HashName("neon"), NEON},
    {HashName("outlaw"), GRANGER},
    {HashName("paragon"), TEMPESTA},
    {HashName("parkland"), STALLION},
    {HashName("penumbra"), SULTAN},
    {HashName("penumbraff"), SULTAN},
    {HashName("phoenix"), STALLION},
    {HashName("picador"), STALLION},
    {HashName("pmp700"), TRANSGRESSOR},
    {HashName("primo"), BLISTA},
    {HashName("raiden"), NEON},
    {HashName("rancher"), BLISTA},
    {HashName("rebel"), BLISTA},
    {HashName("reblagts"), SULTAN},
    {HashName("reclaimer"), GRANGER},
    {HashName("reclaimerclassic"), BLISTA},
    {HashName("riata"), GRANGER},
    {HashName("riataclassic"), BLISTA},
    {HashName("ruiner"), STALLION},
    {HashName("rumpo"), DEVANITY},
    {HashName("sandking_4dr"), GRANGER},
    {HashName("sandkingxt"), GRANGER},
    {HashName("schafter3"), BANSHEE},
    {HashName("schafters"), BANSHEE},
    {HashName("schutzen"), TEMPESTA},
    {HashName("sentinelclassic2"), BLISTA},
    {HashName("shifter"), DEVANITY},
    {HashName("shuttle"), DEVANITY},
    {HashName("slamvan"), STALLION},
    {HashName("speedo"), DEVANITY},
    {HashName("stallion"), STALLION},
    {HashName("stanier"), DEVANITY},
    {HashName("stanier55"), DEVANITY},
    {HashName("stanierg2"), STALLION},
    {HashName("sugoi"), SULTAN},
    {HashName("sultan"), SULTAN},
    {HashName("sungrazer"), DEVANITY},
    {HashName("tailgater2"), SULTAN},
    {HashName("tempesta"), TEMPESTA},
    {HashName("thrax"), TEMPESTA},
    {HashName("toros"), TEMPESTA},
    {HashName("transgressor"), TRANSGRESSOR},
    {HashName("tulip"), STALLION},
    {HashName("tulip2"), STALLION},
    {HashName("vamos"), STALLION},
    {HashName("vectre"), SULTAN},
    {HashName("vigero3"), BANSHEE},
    {HashName("vitello"), TEMPESTA},
    {HashName("vivanite"), DEVANITY},
    {HashName("vstr"), SULTAN},
    {HashName("walton"), BLISTA},
    {HashName("willard"), STALLION},
    {HashName("windsor2"), TEMPESTA},
    {HashName("woodland"), BLISTA},
    {HashName("wymankitcar"), STALLION},
    {HashName("xls"), GRANGER},
    {HashName("yosemite"), STALLION},
    {HashName("yosemite1500"), GRANGER},
    {HashName("youga2"), STALLION},
    {HashName("yougaxl"), STALLION},
    {HashName("zion2"), BANSHEE},
    {HashName("zorrusso"), TEMPESTA},
};

struct DriveType {
    const char* name;  // in our file: never change these
    const char* title; // in the menu
    float front;       // share of the power that goes to the front wheels
};

enum { FRONT_WHEEL, REAR_WHEEL, FOUR_BY_FOUR, ALL_WHEEL, DRIVE_TYPE_COUNT };

constexpr DriveType DRIVE_TYPES[DRIVE_TYPE_COUNT] = {
    {"FrontWheelDrive", "Front-Wheel Drive", 1.0f},
    {"RearWheelDrive", "Rear-Wheel Drive", 0.0f},
    {"FourByFour", "4x4", 0.5f},
    {"AllWheelDrive", "All-Wheel Drive", 0.4f},
};

// Which of these a car already has. The game's AWD cars send 10 to 70% to the front.
constexpr int FactoryDrive(float front) {
    if (front < 0.01f) return REAR_WHEEL;
    if (front > 0.99f) return FRONT_WHEEL;
    return front > 0.44f && front < 0.56f ? FOUR_BY_FOUR : ALL_WHEEL;
}
