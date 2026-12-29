// carpaint.h: a car's paint, as the game's own files give it, for each of carbuild's materials. C++17, Windows, one thread.
//
//   carbuild::Source game;  carpaint::Painter paint;  std::string why;
//   game.open(folder, nullptr, &why);  paint.open(folder, &why);
//   ncar::Builder b; carbuild::Car car;  carbuild::build(game, line, &b, &car, &why);
//   std::vector<carpaint::Look> looks;  paint.paint(game, car, &b, &looks, &why);   // fills b.materials and b.textures
//
// What comes from the files (vehicle metadata and texture stores, nothing of the game shipped here): the zones' paint groups
// (6225734F component -> zones, 501FF112 group -> component), each group's colour, coat and surface records, palette rows, glass
// and lamp tints, wraps, the plate's picture, tyre maps and lettering. The numbers that turn the game's coat records into PBR
// values, and the defaults for zones no part paints, are this file's choices (paint/resolve.py and paint.py, the same rules).
// Records and members are read through vehmeta.h (render/parts/cpp); the textures through texstore.h.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "../../parts/cpp/carbuild.h"
#include "daylook.h"
#include "texstore.h"
#include "../../parts/cpp/speed.h"
#include "wear.h"

namespace carpaint {
using vehmeta::Hash;
using vehmeta::joaat;
using vehmeta::Record;

// ---- Names. A member or kind whose name is known is its joaat; the others are the game's hash as it stands. ----
enum : Hash {
    // kinds
    kZoneMap = 0x6225734F, kRoute = 0x501FF112, kBase = 0xB94308F5, kColour = 0xC328E66E, kFinish = 0x1F6C6730, kPearl = 0x84F5099B,
    kGlass = 0xEC982B65, kTintValue = 0x40F4FA58, kPalette = 0xF1379639, kSpecular = 0xE50EFCDE, kSurface = 0x307F162C,
    kCoat = 0x2B84F07E, kPreset = 0x9E4DE959, kLayerColour = 0x0DEEC613, kWrap = 0x44CC9D8C, kWrapPicture = 0xB07176AB,
    kLivery = 0xD62C0436, kWrapColour = 0x825D57AB, kPlate = 0x27118382, kPlateLook = 0xAF8B78F0, kTyreMaps = 0x41F487CD,
    kTyreSticker = 0x86CDF3DF, kSticker = 0xED9CF5DF, kLightSet = 0xDA592D57, kLightGroup = 0x865400AA, kFitting = 0xBA860A07, kSubPart = 0x51AAB7C1,
    mLightGroups = 0xDD466DFE, mFittings = 0x804FDCA7, mFittingBone = 0x079BABA7,
    // members
    mComponent = 0x662D9B79, mZones = 0xE9BF9F2D, mRouteGroup = 0x178CC382, mAlbedo = 0xC8D27281, mMaterial = 0x7A84E7BF,
    mPaletteOf = 0x2C89A8D2, mCoatOf = 0xA8167B82, mSpecularOf = 0xB2E15619, mSpecular = 0xA1F60489, mLayers = 0xC84340C4,
    mFinishCoat = 0xDB4BDEC4, mTintOf = 0x1D74B72B, mPaletteRow = 0x9BDD4C51, mPaletteSlice = 0x09714F5C, mSpecColour = 0x8D7D1121,
    mPresetAlbedo = 0x5CFFE5E0, mPresetSurface = 0x2CC72F7C, mPresetCoat = 0x96479496,
    mMetalLo = 0xF763652D, mMetalHi = 0x09DD33C1, mRoughLo = 0xE4BE3B70, mRoughHi = 0x26E5D460,
    mHasCoat = 0xF6D2A18E, mCoatAmount = 0xF0310A8B, mCoatRough = 0xC5CB49BA, mFlakes = 0x61E82F14, mFlakeSize = 0xEF79ABB2, mBaseRough = 0xC92019CC,
    mWrapPattern = 0x4363C5D0, mWrapRepeats = 0x8E53DD5E,
    mData = 0x5EB5E655, mWrapMask = 0x8AA8268C, mWrapArt = 0x5985B36D, mWrapColours = 0xD6E7BE1F, mWrapPalette = 0x328F860C, mWrapCoat = 0xA609A79A,
    mPlateLook = 0xA89914E5, mPlatePicture = 0x48D0CECA, mTyreMaps = 0xF3B8348A, mStickerOf = 0x22C10B34, mStickerMask = 0x3950A760,
    mStickerInk = 0x9DBBD803, mStickerLayout = 0x2F19C989,
    // texture slots of the vehicle shaders
    tPalette = 0x19DF25D7, tLampColours = 0x2F4646CF, tNormal = 0x84C69350, tBump = 0x1E77BF4C, tWallNormal = 0x58B6E707, tPacked = 0x346394EA, tDiffuse = 0xC8E8C282,
    // shaders
    sPaint = 0x4AA38282, sWheel = 0xC5CDBDD2, sTyre = 0x99AD6FC9, sDisc = 0xF3AD0561, sReflector = 0x03B27476, sCutout = 0x4D2B05E7,
    sDecal = 0x469EBE36, sPlain = 0x412DA645, sGauges = 0x5A693BBE, sAnimated = 0x29648098, sGlass = 0xFA9CC069, sLamp = 0x389206D1,
    sPlate = 0x0B11A70E, sWiper = 0xBD71BDBF,
    // slots and groups
    gMain = 0x7ED76B9F, slotWall = 0x17937B6A, slotLettering = 0x1E262ED5,
};
static_assert(joaat("group") == 0xCA2065A9 && joaat("priority") == 0x1470EDC0 && joaat("colour") == 0x5BDC13E3 && joaat("color") == 0xE953FD29, "names");
static_assert(joaat("albedo") == mAlbedo && joaat("specular") == mSpecular && joaat("material") == mMaterial && joaat("data") == mData, "names");
static_assert(joaat("standard_vehicle_2lyr") == sPaint && joaat("standard_vehicle_glass") == sGlass && joaat("standard_vehicle_alpha") == sLamp, "shaders");
static_assert(joaat("standard_vehicle_2lyr_wheel_inst") == sWheel && joaat("standard_vehicle_2lyr_tyre_inst") == sTyre && joaat("standard_vehicle_2lyr_cutout") == sCutout, "shaders");
static_assert(joaat("standard_vehicle_2lyr_reflector") == sReflector && joaat("standard_vehicle_2lyr_decal") == sDecal && joaat("standard_vehicle") == sPlain, "shaders");
static_assert(joaat("standard_vehicle_emissive_layer") == sGauges && joaat("standard_vehicle_emissive_animated_bones") == sAnimated, "shaders");
static_assert(joaat("standard_vehicle_2lyr_emissive_brakedisc_inst") == sDisc && joaat("standard_vehicle_2lyr_licenseplate") == sPlate, "shaders");
static_assert(joaat("tyres_wall") == slotWall && joaat("sticker") == mStickerOf && joaat("default") == 0xE4DF46D5 && joaat("gloss") == 0xB66AF745, "names");
constexpr Hash kDefault = 0xE4DF46D5;  // joaat("default"), as vicerpf prints "Default": a coat or preset of that name means "as it comes"
constexpr uint64_t kNoTexture = 0x5D7A3A87CC19967Dull;
constexpr Hash kUnsetColour = 0x9872324C;  // joaat("red"), named 'reD' in the livery lists: the unset second colour, not printed (paint.py)
constexpr uint64_t kNoPattern = 0x790E7AE74F998CD9ull;  // the flat livery pattern (4 x 4, index 0): no pattern (paint.py NOPAT, bytes as stored: d98c994fe77a0e79)
// paint.py's and resolve.py's numbers (their names there): fitted to the game's own pictures of saved cars, not read from the game
constexpr float kMetalK = 1.6f;          // METK: a metal-flake paint reads as its paint colour times this (the pearl left out)
constexpr float kGlassPasses = 3;        // GLASSPASS: the cabin is seen through the pane this many times
constexpr uint32_t kGlassDark = 0x222A3A; // GLASSDARK: the pane's own colour
constexpr float kMetal = 0.7f;            // MET
constexpr float kSheen = 0.04f;            // SHEEN: the pearl's share over a plain paint (linear)
constexpr float kPaletteGamma = 1.6f;    // PALGAMMA: a plain body paint's palette bytes read as this gamma, not sRGB
constexpr float kFlip[3] = {22, 2.6f, 1}, kFlipPower = 2;  // FLIP, FLIPPOW: see flipColours()
constexpr float kFlipSaturation = 1.5f, kPearlSaturation = .3f;  // resolve.py FLIPSAT (item 69), PEARLSAT (item 70)
// materials.json flipRamp: the game's colour shift as a ramp over N.V (1 .. 0) by finish record (renderer/cal/flip_ramp.json), else the default;
// strength = min(1, the finish's 85D188CC x kRampPerFlip)
struct FlipRamp { Hash finish; int rows; uint8_t colours[4][8][3]; float phase[4]; bool anchored; uint8_t anchor[3]; };  // rows > 1: a table by V.H; anchor: the face colour it was measured on (anchorFace, item 70)
constexpr FlipRamp kFlipRamps[] = {{0x14A3B5D3, 4, {{{0x66, 0x6f, 0xbc}, {0x70, 0x6c, 0xbe}, {0x5c, 0x70, 0xc7}, {0x3d, 0x75, 0xcf}, {0x58, 0x75, 0xaf}, {0x5d, 0x77, 0x9b}, {0x5d, 0x77, 0x9b}, {0x5d, 0x77, 0x9b}}, {{0x68, 0x6f, 0xbb}, {0x5a, 0x6c, 0xda}, {0x58, 0x73, 0xbb}, {0x4c, 0x79, 0x9a}, {0x30, 0x7e, 0x9d}, {0x3f, 0x7e, 0x8b}, {0x3f, 0x7e, 0x8b}, {0x3f, 0x7e, 0x8b}}, {{0x3f, 0x72, 0xd5}, {0x42, 0x71, 0xd8}, {0x3c, 0x73, 0xd5}, {0x2b, 0x78, 0xc6}, {0x55, 0x78, 0xa4}, {0x55, 0x78, 0xa4}, {0x55, 0x78, 0xa4}, {0x55, 0x78, 0xa4}}, {{0x63, 0x7a, 0x76}, {0x63, 0x7a, 0x76}, {0x00, 0x81, 0x99}, {0x00, 0x81, 0x9e}, {0x00, 0x81, 0x9e}, {0x00, 0x81, 0x9e}, {0x00, 0x81, 0x9e}, {0x00, 0x81, 0x9e}}}, {0.87f, 0.784f, 0.682f, 0.624f}, true, {0x3b, 0x50, 0x70}}, {0xEDE56853, 1, {{{0x5a, 0x7c, 0x80}, {0x58, 0x7d, 0x7b}, {0x56, 0x7e, 0x77}, {0x56, 0x7e, 0x77}, {0x5e, 0x7a, 0x8a}, {0x63, 0x77, 0x91}, {0x63, 0x77, 0x91}, {0x63, 0x77, 0x91}}}, {0}, true, {0x6d, 0x6d, 0x6d}}};  // materials.json flipRamp.byFinish, anchorFace
constexpr uint8_t kFlipRamp[8][3] = {{0x56, 0x74, 0xb9}, {0x6d, 0x6e, 0xba}, {0x70, 0x74, 0x92}, {0x50, 0x79, 0x9f}, {0x5b, 0x76, 0xa7}, {0x58, 0x78, 0x9d}, {0x58, 0x78, 0x9d}, {0x58, 0x78, 0x9d}};  // default
constexpr float kRampPerFlip = 0.5f;
constexpr float kPrintRough = .15f;     // PRINTROUGH: printed livery texels (gloss tape, metal rings)
constexpr bool kShipPrint = true;  // materials.json printFinish (a metallic colour-shift print's finish; paint.py item 55)
constexpr bool kLiveryEveryZone = true;   // paint.py items 51-52 (the livery on every zone with the bit, each keeping its own colour): off until
                                          // item 62 (a second UV set) lands: a wrapped zone loses its normal map. Off: item 44's zones only
constexpr bool kPaintStickers = true;  // paint.py item 60 (stickers on the paint shader)
constexpr bool kBoltedNoLivery = false;  // (off: it changes 1,765 looks in 76 recipes and the Elegy, where paint.py wraps) a bolted part (not the body model) whose zone takes the livery only through the catch-all route stays unwrapped:
                                       // paint.py leaves such parts' materials unwrapped (047 roof bars, 053 bull bar, 104 skirts); the game's patriot3 and kamacho bumpers are bare
constexpr float kPatGround = 0.55f;  // paint.py PATGROUND: under colour-shift prints a pattern's ground is the paint x .55 (sRGB, truncated)
constexpr float kPrintColour = 0.08f, kPrintMetallic = 0.f, kPrintRoughness = 0.35f, kPrintClearcoat = 0.f, kPrintFlipStrength = 1.f;  // on the garage stage and in 5 game pictures  // the Raiden's rings: a glossy, coated print, not a mirror (5 game pictures)  // materials.json printFinish (renderer, by eye on the Raiden)
constexpr float kLampSaturation = 1; // LAMPSAT
constexpr float kLetter = 0.42f;          // LETTER: the sidewall letters are a worn grey
constexpr uint32_t kRubber = 0x444040;   // materials.json rubber (dusty)

// ---- What one of carbuild's materials gets ----
struct Look {
    std::string role, from;                         // the shader's role; the component (or default) the colour came from
    float base[4] = {1, 1, 1, 1};                   // linear, times the base texture; [3] is the opacity
    float metallic = 0, roughness = .6f, clearcoat = 0, clearcoatRoughness = .05f, flake = 0, emissive[3] = {0, 0, 0}, alphaCut = 0;
    bool glass = false, blend = false, hide = false, keepTexture = true;  // keepTexture false: the model's own base texture isn't used
    bool wrapUvs = false;                           // the base texture is the wrap: it takes the mesh's vertex stream 30 (see wrapUvs)
    int baseTexture = -1, normalTexture = -1;       // in Painter::pictures
    uint8_t srgb[3] = {255, 255, 255};              // base colour as sRGB bytes, for comparing with paint/resolve.py
    int lit[3] = {-1, 0, 0};                        // a lamp: its colour when switched on (sRGB bytes), -1 when it has none
    int flip[3] = {-1, 0, 0};                       // a colour-shift paint: its colour at a grazing angle (sRGB bytes; base is face on), -1: none
    float flipPower = 0, flipTint[3] = {1, 1, 1};   // paint.py's flipPower and flipTint (grazing / face-on, linear)
    int metalRoughTexture = -1;                     // in Painter::pictures: G roughness, B metal (a wrap's printed layer); with it the factors are 1
    int emissiveTexture = -1;                       // in Painter::pictures: where it glows (times `emissive`)
    bool blackTrim = false;                         // made black metal as gloss black trim (paint.py item 13; item 29 may take it back)
    std::vector<std::array<uint8_t, 3>> flipRamp;   // the game's colour-shift ramp (renderer MATERIALS.md flipRamp: sRGB, N.V 1 .. 0), empty: none; with phases: rows of 8
    std::vector<float> flipRampPhase;               // a table's V.H per row (flipRampPhase), empty: one row
    float flipStrength = 1; bool flipMaskMetalRough = false;  // flipStrength; flipMask "metalRoughR" (the shift only where the metal-rough picture's red is)
    float metallicTex = 0, roughnessTex = 0;        // the zone's own metal and roughness, where that texture leaves the paint
    float uvTransform[4] = {1, 1, 0, 0};            // scale x, y, offset x, y of every map's UVs (a pattern livery's one tile, repeated)
    bool print = false; float printColour[3] = {1, 1, 1}, printMetallic = 1, printRoughness = .5f, printClearcoat = 0;  // a print's own finish where the metal-rough picture's red is (MATERIALS.md printColor ...)
    Hash group = 0;                                 // the paint group (paint.py's paintGroup)
};
struct Picture { std::string what; texstore::Image image; bool normal = false; int most = 512; };  // most: the biggest side the car's file keeps of it
// One of the car's own lights, for the renderer's materials JSON "lights" list (render/renderer/MATERIALS.md), in the Builder's frame.
struct Light {
    std::string kind;        // "underglow", "rim"
    std::string bone, colourFrom;
    Hash part = 0;           // the fitted part it comes from
    float position[3] = {0, 0, 0}, direction[3] = {0, 0, 0}, angle = 0, radius = 2.2f, intensity = 6;  // direction 0: all round
    uint8_t rgb[3] = {255, 255, 255};  // sRGB
};

namespace detail {
inline float half(uint16_t h) {
    const int e = h >> 10 & 31, m = h & 1023; const float s = h >> 15 ? -1.f : 1.f;
    if (!e) return s * std::ldexp(float(m), -24); if (e == 31) return s * 65504.f;
    return s * std::ldexp(float(m | 1024), e - 25);
}
inline float halfOf(const Record& r, Hash m) { return half(r.get<uint16_t>(m)); }
inline float toLinear(int c) { const float x = c / 255.f; return c <= 10 ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f); }
inline float toLinearF(float c) { const float x = c / 255.f; return c <= 10 ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f); }  // resolve.py s2l of a mix
inline int toSrgb(float x) { x = (std::min)((std::max)(x, 0.f), 1.f); return int(std::lround(255 * (x <= .0031308f ? 12.92f * x : 1.055f * std::pow(x, 1 / 2.4f) - .055f))); }
// An array of bytes, as Record::hashes gives 4-byte items: the first `count` bytes of them.
inline std::vector<int> bytes(const Record& r, Hash m) {
    const std::vector<Hash> w = r.hashes(m); std::vector<int> out; out.reserve(w.size());
    for (size_t i = 0; i < w.size(); ++i) out.push_back(int(w[i / 4] >> (8 * (i % 4)) & 255));
    return out;
}
struct Rgb { int r = -1, g = 0, b = 0; explicit operator bool() const { return r >= 0; } };
// The light colour parts by their names in the game's text (render/parts-names.txt: the underglow colour slots D0A6F538,
// 15CEB2AA, 52B492A1, 3997FAD5 and the LED bulbs of DBA01671). The light resource that holds the real numbers (Archetype
// 261bb69a5c2981e8 of the fittings) is not read: the colour for each name is our choice.
struct NamedColour { Hash part; int r, g, b; };
constexpr NamedColour kNamedColours[] = {
    {0x0E175337, 0, 220, 255},  // Cyan
    {0x0E648F6F, 255, 110, 10},  // Orange
    {0x1492985C, 225, 235, 255},  // Cool White LEDs
    {0x175266E7, 20, 60, 255},  // Blue
    {0x2A18A730, 255, 255, 255},  // White
    {0x2EC0E71F, 140, 40, 255},  // Purple
    {0x330F127E, 225, 235, 255},  // Cool White LEDs
    {0x3526364F, 140, 40, 255},  // Purple
    {0x36AB438A, 255, 20, 140},  // Hot Pink
    {0x3DA870D0, 255, 210, 20},  // Yellow LEDs
    {0x3FF528DF, 255, 20, 16},  // Red
    {0x43AB09B5, 20, 60, 255},  // Blue
    {0x469FDD01, 255, 255, 255},  // White
    {0x4B582EF5, 255, 20, 16},  // Red
    {0x4BDA2D28, 255, 210, 20},  // Yellow LEDs
    {0x4BEB02C6, 255, 255, 255},  // White LEDs
    {0x54132D00, 255, 210, 20},  // Yellow LEDs
    {0x592E305F, 60, 255, 160},  // Mint
    {0x59C886BD, 255, 255, 255},  // White LEDs
    {0x5E35A255, 225, 235, 255},  // Cool White LEDs
    {0x62813987, 255, 210, 20},  // Yellow LEDs
    {0x677C080C, 255, 210, 20},  // Yellow
    {0x6CA7E944, 255, 255, 255},  // White
    {0x785F13E4, 255, 20, 140},  // Hot Pink
    {0x7DA1FD65, 255, 170, 40},  // Gold
    {0x7DE955B9, 20, 60, 255},  // Blue
    {0x7EA2CFD7, 255, 20, 140},  // Hot Pink
    {0x7F011FA7, 255, 20, 16},  // Red
    {0x81764A1E, 255, 110, 10},  // Orange
    {0x924557AF, 140, 40, 255},  // Purple
    {0x9779FD10, 255, 255, 255},  // White LEDs
    {0xA1B65BC9, 255, 170, 40},  // Gold
    {0xAA305136, 255, 20, 16},  // Red LEDs
    {0xAB153B59, 255, 170, 40},  // Gold
    {0xACFAA807, 255, 255, 255},  // White LEDs
    {0xADC08DAD, 255, 210, 20},  // Yellow LEDs
    {0xADF26B77, 255, 210, 20},  // Yellow
    {0xC143F1C4, 225, 235, 255},  // Cool White LEDs
    {0xC2AE7761, 0, 220, 255},  // Cyan
    {0xC5DCA8A3, 225, 235, 255},  // Cool White LEDs
    {0xC93E3450, 255, 110, 10},  // Orange
    {0xC95F128B, 60, 255, 160},  // Mint
    {0xD5457B3F, 20, 255, 40},  // Green
    {0xD680A1A0, 0, 220, 255},  // Cyan
    {0xE33799D5, 20, 255, 40},  // Green
    {0xE811A2DF, 20, 255, 40},  // Green
    {0xEAB7C4E7, 255, 210, 20},  // Yellow
    {0xF07367D0, 255, 255, 255},  // White LEDs
    {0xF8AD47D5, 20, 60, 255},  // Blue LEDs
    {0xFEBAD218, 60, 255, 160},  // Mint
};
// Colours seen in the game on the neon slot E709E2D2 (nocat/neon-notes.md), as paint.py's SEEN
struct SeenNeon { Hash part; int r, g, b; };
constexpr SeenNeon kSeenNeons[] = {{0x9A2FFC41, 255, 255, 255}, {0xCCB1EBDE, 255, 40, 170}, {0x6B5C3311, 20, 60, 255}, {0xDF912DC6, 20, 255, 40}};
inline Rgb seenColour(Hash part) { for (const auto& c : kSeenNeons) if (c.part == part) return Rgb{c.r, c.g, c.b}; return {}; }
// Parts whose name in the game's text says siren, lightbar, light bar, roof bar or emergency (render/parts-names.txt), sorted:
// one of them with light fittings makes a car's other emergency lamps light up (paint.py EMERG)
// Liveries whose picture isn't decoded yet: drawn as no livery (the coordinator's call, by eye against the game's photos; sorted).
//   92F8FA4F  furia's "Dragon Gate" (rare shot 011): its pattern draws as grey camo, the game's is dark art with cranes
constexpr Hash kUndecodedLiveries[] = {0x92F8FA4F};
constexpr Hash kInteriorComponents[] = {0x4242D62B, 0x557FB18C, 0x72BD08B4, 0x77905B8A, 0x7A33015C, 0xA442A0B3, 0xB4DE557C, 0xB8AB3540, 0xBD72C341, 0xCA9AB4AB, 0xDA0A9C43, 0xFBEA9AB9};  // components named int_... (paint/crack.txt via names.py; sorted)
constexpr Hash kEmergencyParts[] = {0x00ACFE71, 0x00BC3751, 0x01CA339C, 0x02D60F44, 0x038ADF79, 0x03916D60, 0x03DC3889, 0x06469DB3, 0x09300AC8, 0x0A026BBF, 0x0CA10AAA, 0x0D44687E, 0x0D5FC557, 0x0E0F61FF, 0x0E9C0DE4, 0x0F21490E, 0x0F25024D, 0x0FA98A60, 0x10713A63, 0x10A8C813, 0x10F8BDC7, 0x11A7FE01, 0x12F59E32, 0x14DE7B46, 0x17C5CC54, 0x1A4B1354, 0x1AE22970, 0x1BD73B39, 0x1C406E62, 0x1DFB2FE6, 0x1ECB50C2, 0x20564B04, 0x227E465A, 0x22FDA8EF, 0x237CCE72, 0x24BEF7F4, 0x257D2351, 0x2641B4F5, 0x26F228CD, 0x27251FD3, 0x2757C47C, 0x285537B6, 0x299DEA85, 0x2AEC32E4, 0x2B895EC3, 0x2C0DA294, 0x2C1D6960, 0x2CB3495A, 0x2D16F82B, 0x2DB74E8B, 0x2E4FD121, 0x3041A8D8, 0x314499A9, 0x33BDE808, 0x3428E26B, 0x346BBDB0, 0x34D0CA11, 0x35BC5680, 0x37DE94DB, 0x384F43C5, 0x39F010A4, 0x3A4F2228, 0x3AF9DF74, 0x3B8CEA36, 0x3DBA9F95, 0x3FF10579, 0x407E202B, 0x40DB0227, 0x414B0455, 0x42701966, 0x44E84963, 0x454E6A7C, 0x46ACD5AE, 0x4B17F69F, 0x4BC9F5B3, 0x4C2C5CE7, 0x4D06EA84, 0x4DA498AB, 0x4EF11FC7, 0x4F0B53F2, 0x4F954F74, 0x4FDA645C, 0x50364680, 0x50503617, 0x51E134D1, 0x5439829F, 0x54AB1587, 0x562E879D, 0x579D2FAB, 0x5A0F8F11, 0x5A46033A, 0x5AF56631, 0x5B25ADD4, 0x5C245677, 0x5C7AE513, 0x5CBB2C26, 0x5D0AC2E5, 0x5D42BC6A, 0x5D95D924, 0x5EE36507, 0x6020A7FA, 0x614AA703, 0x62306035, 0x625F2BC9, 0x62FFEC98, 0x63260CE6, 0x642DFE0A, 0x644723CE, 0x650AA1EB, 0x65248902, 0x677E2224, 0x68AA58EC, 0x6C72C812, 0x6D8177FD, 0x6E3C57B1, 0x6EC5D8F7, 0x6F21A0C5, 0x71156BC1, 0x71C448A9, 0x72DBFA3D, 0x73160071, 0x7386D18C, 0x74ECD9B6, 0x753B08A0, 0x76125E75, 0x761CFABF, 0x77745815, 0x77F2209E, 0x78DE78D4, 0x79732183, 0x79DE72D8, 0x7B79E606, 0x7C5A3748, 0x7D2014C2, 0x7DCF2DBF, 0x7E6274D2, 0x7EA3C7C3, 0x7EFA68FB, 0x7F557C0C, 0x7F7484F0, 0x81CD9ED3, 0x81E38358, 0x82352C78, 0x82F23287, 0x837D95BD, 0x83FD2FE4, 0x84161DE5, 0x845FF360, 0x84A1EE64, 0x84F2CCDC, 0x857478C1, 0x85F66618, 0x862479D5, 0x87151D3A, 0x879816E3, 0x87C5E235, 0x87CD729B, 0x87F07FD7, 0x888D964B, 0x8925F1E2, 0x896B61BA, 0x89E3D280, 0x8A36744B, 0x8A7BA6FA, 0x8E6784BA, 0x8F11B5D9, 0x8F254CE7, 0x90FB0835, 0x91355FAF, 0x91A6B703, 0x940F3FD7, 0x94DC49CE, 0x96BC3061, 0x981D150E, 0x994D0807, 0x99EC928D, 0x9A5E8C92, 0x9AFC41BA, 0x9B0E09BF, 0x9B3BBBA7, 0x9B63F71C, 0x9C27CF52, 0x9D6FC9EB, 0x9E244CA3, 0x9E93ACE8, 0x9F189395, 0x9F5650AF, 0x9F8AFFDE, 0x9FCFE064, 0xA0A2F366, 0xA2851F13, 0xA3129562, 0xA560FCDA, 0xA5B0D5E8, 0xA689CA2C, 0xA6ADED71, 0xA74D9F62, 0xA8029EB2, 0xA9D293F9, 0xAA7E6BFF, 0xABA21994, 0xABA92635, 0xAC90439A, 0xACA2DEDB, 0xACB6B11C, 0xAD60EB1C, 0xADD14DE0, 0xAE009A94, 0xAEAB4F9C, 0xAEBDDFEE, 0xAF5954D8, 0xAF91FCD7, 0xAFBB6845, 0xAFDA4D44, 0xB10CB00C, 0xB1104B50, 0xB1177D66, 0xB1CBB8FB, 0xB1DBF970, 0xB36F7165, 0xB4474297, 0xB51F1235, 0xB7EC0DD7, 0xB8E384F7, 0xB91B5BBD, 0xBC2FA707, 0xBC40EFE6, 0xBDFDA6C4, 0xBE3BC7CC, 0xBF4AC2CC, 0xC0B4D918, 0xC1ECC65D, 0xC232A7F0, 0xC3DEFF51, 0xC4ABB67B, 0xC76221F4, 0xC8440E59, 0xC9977148, 0xCA6D4382, 0xCAC8519D, 0xCBDF2CF7, 0xCC22C052, 0xCC4CF24A, 0xCE6CE372, 0xCF79BD36, 0xD0A1242A, 0xD19514CF, 0xD6011CA2, 0xD6765781, 0xD6ED98E9, 0xD8FDA0F8, 0xD95A5271, 0xDA03DBDE, 0xDA316D9E, 0xDBD9D091, 0xDD535A17, 0xDD5C3626, 0xDD9DD3D2, 0xDEA3F45D, 0xDF00DD2C, 0xDFAEF548, 0xE1CE6FB5, 0xE2AC8285, 0xE32AAEAA, 0xE4C33E45, 0xE5ACAB9A, 0xE7EA4E32, 0xE840F03E, 0xE858EEB0, 0xE96BEB8F, 0xEA874D0D, 0xEA9E88A1, 0xECF9CED3, 0xED7C42B8, 0xEEEEFDC5, 0xEF9AF9B6, 0xEFB577FC, 0xF0328F07, 0xF03A5642, 0xF0827853, 0xF083280C, 0xF0BFAAAC, 0xF1CF69A4, 0xF224523D, 0xF25CA1FC, 0xF2B063BE, 0xF4368A91, 0xF53E6E64, 0xF5A4898B, 0xF62F9078, 0xF673D53C, 0xF7DCEA65, 0xF8A79891, 0xF9678BE7, 0xFC4F6D7E, 0xFCCD73B5, 0xFD217241, 0xFD9EB62E, 0xFDD52F0E, 0xFE5C6E1D, 0xFEFB9FC0};
inline bool emergencyPart(Hash part) { return std::binary_search(std::begin(kEmergencyParts), std::end(kEmergencyParts), part); }
inline Rgb namedColour(Hash part) { for (const auto& c : kNamedColours) if (c.part == part) return Rgb{c.r, c.g, c.b}; return {}; }
inline Rgb bytesOf(uint32_t v) { return Rgb{int(v & 255), int(v >> 8 & 255), int(v >> 16 & 255)}; }
}  // namespace detail

// ---- The look of a car ----
class Painter {
public:
    std::vector<Picture> pictures;  // the textures the looks name; paint() also puts them in the Builder
    std::vector<std::string> notes; // what couldn't be had (a texture of a format not read, ...); the looks are good without it

    // The sticker layouts (data.rpf's sticker_layout_presets, written by paint.py's reader as sticker_layouts.bin: "SLY1", count,
    // pool size, then 32-byte records sorted by hash {hash, width, height, u, v, turn (floats), area offset, area count}, then the
    // area numbers). No file: no stickers, no error. Kept across cars.
    bool stickerLayouts(const std::wstring& file) {
        layouts_.clear(); areaPool.clear();
        FILE* f = _wfopen(file.c_str(), L"rb"); if (!f) return false;
        char magic[4] = {}; uint32_t n = 0, pool = 0; bool ok = fread(magic, 1, 4, f) == 4 && !memcmp(magic, "SLY1", 4) && fread(&n, 4, 1, f) == 1 && fread(&pool, 4, 1, f) == 1 && n < 1000000 && pool < 64000000;
        if (ok) { layouts_.resize(n); areaPool.resize(pool); ok = fread(layouts_.data(), sizeof(Layout), n, f) == n && (!pool || fread(areaPool.data(), 1, pool, f) == pool); }
        fclose(f);
        if (ok) for (const Layout& l : layouts_) if (uint64_t(l.areaAt) + l.areaCount > areaPool.size()) { ok = false; break; }
        if (!ok) { layouts_.clear(); areaPool.clear(); }
        return ok;
    }
    bool open(const std::wstring& gameFolder, std::string* why) {
        return stores.open(gameFolder + L"\\data\\ttdb\\vehicles", {L"ttdb_vehicles.ttpf", L"ttdb_vehicles_loose_0_1.ttpf", L"ttdb_vehicles_loose_1_1.ttpf"}, why);
    }
    // The car's parts (its fitted parts, as carbuild::Car::parts has them). `palette`: the paint shader's palette texture.
    bool prepare(carbuild::Source& game, const std::string& vehicle, const std::vector<Hash>& parts, uint64_t palette, std::string* why) noexcept try {
        reset(); std::string w;
        if (!game.readMeta(vehicle + "/vehicleinfo", &own, &w)) own = {};
        if (!game.readMeta(vehicle + "/vehicleinfostr", &ownStrings, &w)) ownStrings = {};
        cat = vehmeta::Catalog{own.empty() ? nullptr : &own, game.shared(), nullptr};
        if (!cat.common) { *why = "no shared vehicle metadata"; return false; }
        if (palette && !stores.info(palette, &paletteInfo)) palette = 0;
        paletteKey = palette;
        std::unordered_map<uint64_t, bool> seen;
        for (Hash p : parts) { const Record r = cat.find(p, vehmeta::kPart); walk(p, r ? r.u32(vehmeta::mSlot) : 0, p, &seen, 0); }
        game.readMeta("_common/liverys", &liveries, &w);  // before take(): the wraps and livery colour parts are looked up there
        for (const Feature& f : features) take(f);
        collectFittings(parts);
        return true;
    } catch (const std::exception&) { *why = "out of memory"; return false; }

    // The look of one of carbuild's materials.
    Look look(const carbuild::Surface& s) {
        Look o; const auto role = roleOf(s.shader); o.role = role;
        const bool textured = std::any_of(s.textures.begin(), s.textures.end(), [](const carmodel::Texture& t) { return t.use == tDiffuse && t.name && t.name != kNoTexture; });
        auto set = [&](int r, int g, int b) { o.srgb[0] = uint8_t(r); o.srgb[1] = uint8_t(g); o.srgb[2] = uint8_t(b); o.base[0] = detail::toLinear(r); o.base[1] = detail::toLinear(g); o.base[2] = detail::toLinear(b); };
        auto hex = [&](uint32_t c) { set(int(c >> 16 & 255), int(c >> 8 & 255), int(c & 255)); };
        const int z = s.zone;
        if (role == "hide") { o.hide = true; return o; }
        if (role == "glass") {
            // the tint's bytes are percent absorbed a pass; the cabin is seen through two passes: cover 1 - (1 - a)^2 (paint.py)
            const detail::Rgb q = tint(z); const float a1 = q ? (q.r + q.g + q.b) / 300.f : 0,  // the mean of the three channels (paint.py)
                        a = q ? 1 - std::pow(1 - a1, kGlassPasses) : .1f;
            hex(kGlassDark); o.metallic = 0; o.roughness = .03f; o.glass = true; o.keepTexture = false; o.base[3] = (std::min)(.99f, (std::max)(.18f, a));
            if (q && (std::max)({q.r, q.g, q.b}) - (std::min)({q.r, q.g, q.b}) > 8) { const detail::Rgb gc = glassColour(z); auto t = [](int x, int c) { const float p = (std::max)(0, 100 - x) / 100.f; return int(p * p * c * .22f); }; set(t(q.r, gc.r), t(q.g, gc.g), t(q.b, gc.b)); }  // coloured glass: two passes x the tint's own colour x .22 (item 50)
            return o;
        }
        if (role == "lamp") {
            detail::Rgb c = lampColour(s, s.tint); const detail::Rgb q = tint(z); const float k = q ? (std::max)({q.r, q.g, q.b}) / 100.f : 0;
            o.metallic = 0; o.roughness = .05f; o.glass = true; o.keepTexture = false; o.base[3] = .18f;
            const bool coloured = c && (std::min)({c.r, c.g, c.b}) < 200;
            if (coloured && (z == 5 || z == 7 || z == 63)) {  // rear lenses, off as on the game's photos: the colour, deep; a faint glow of sun
                const float d = c.g < 60 ? 0.4f : 0.36f; const int mx = (std::max)({c.r, c.g, c.b});
                auto sat = [&](int x) { return (std::max)(0.f, mx - (mx - x) * kLampSaturation); };  // the game's red and amber are deeper than the texture row
                const float cs[3] = {sat(c.r), sat(c.g), sat(c.b)};
                set(int(cs[0] * d), int(cs[1] * d), int(cs[2] * d)); o.base[3] = .97f; o.roughness = .06f;
                for (int i = 0; i < 3; ++i) o.emissive[i] = .035f * detail::toLinear(int(cs[i]));
                o.lit[0] = int(cs[0]); o.lit[1] = int(cs[1]); o.lit[2] = int(cs[2]);
            } else if (coloured && (z == 4 || z == 6)) {  // the front indicator strip: clear when off (midnight-front.jpg); lit, amber
                hex(0x0C0C0E); o.base[3] = .1f + .5f * k; o.lit[0] = 255; o.lit[1] = 138; o.lit[2] = 28;
            } else if ((z == 5 || z == 7) && s.tint == 0 && !colouredLens(s) && ledColour(s)) {  // an LED strip: a clear rear lens with no coloured lens in its zone
                // its colour: the lamp shader's float FF11711D (the Raiden's 1, 0, 0), as paint.py
                const detail::Rgb e = ledColour(s); set(int(e.r * .22), int(e.g * .22), int(e.b * .22)); o.base[3] = .97f; o.roughness = .06f; float kk = .12f;
                uint64_t d = 0; for (const auto& t : s.textures) if (t.use == tDiffuse && t.name && t.name != kNoTexture) { d = t.name; break; }
                if (d) if (const int g = glowPicture(d); g >= 0) { o.emissiveTexture = g; hex(0x2A0C0C); o.base[3] = .35f; kk = .5f; }  // the lens clear: the reflector shows inside  // where it glows: the alpha of that texture (the Raiden's light guide)
                for (int i = 0; i < 3; ++i) o.emissive[i] = kk * detail::toLinear(i == 0 ? e.r : i == 1 ? e.g : e.b);
                o.lit[0] = e.r; o.lit[1] = e.g; o.lit[2] = e.b;
            } else if ((z == 5 || z == 7) && c && !cover(s)) {  // a white lens at the back (reverse lamp), not the clear cover over the lamp
                hex(0xB9BABD); o.base[3] = .55f; o.roughness = .18f; o.lit[0] = o.lit[1] = o.lit[2] = 255;
            } else { hex(0x0C0C0E); o.base[3] = .1f + .5f * k; }
            if ((z == 4 || z == 6) && !coloured && led) {  // LED bulbs: the front clear lenses glow in their colour (as paint.py, strength our choice)
                (void)0;  // strength 0 by day (paint.py: the game's lenses are clear and dark parked); the colour stays in `lit`
                o.lit[0] = led.r; o.lit[1] = led.g; o.lit[2] = led.b;
            }
            if (daylook::barsLit() && std::find(barParts.begin(), barParts.end(), s.part) != barParts.end()) {  // a light bar's lens, lit: red left, blue right (our choice)
                float x = 0; if (current >= 0 && size_t(current) < boxes.size()) x = (boxes[current][0] + boxes[current][3]) / 2;
                if (std::fabs(x) < .1f) x = s.shaderNumber % 2 ? -1.f : 1.f;
                const detail::Rgb c = x < 0 ? detail::Rgb{255, 24, 24} : detail::Rgb{30, 70, 255};
                set(x < 0 ? 120 : 20, x < 0 ? 20 : 30, x < 0 ? 20 : 120); o.base[3] = .9f;
                for (int i = 0; i < 3; ++i) o.emissive[i] = .8f * detail::toLinear(i == 0 ? c.r : i == 1 ? c.g : c.b);
                o.lit[0] = c.r; o.lit[1] = c.g; o.lit[2] = c.b;
            } else if (daylook::barsLit() && emergency && z == 255) {  // emergency lamps elsewhere (grille, dash strobes): lit, their plastic's colour, else red left, blue right
                detail::Rgb e = c;
                if (!e || (std::min)({e.r, e.g, e.b}) >= 200) { float x = 0; if (current >= 0 && size_t(current) < boxes.size()) x = (boxes[current][0] + boxes[current][3]) / 2; e = x < 0 ? detail::Rgb{255, 24, 24} : detail::Rgb{30, 70, 255}; }
                set(int(e.r * .45), int(e.g * .45), int(e.b * .45)); o.base[3] = .9f;
                for (int i = 0; i < 3; ++i) o.emissive[i] = .8f * detail::toLinear(i == 0 ? e.r : i == 1 ? e.g : e.b);
                o.lit[0] = e.r; o.lit[1] = e.g; o.lit[2] = e.b;
            }
            return o;
        }
        if (role == "animlight") {  // LED strips (day running lights, light guides): lit, glowing where their own picture is bright (paint.py)
            o.metallic = 0; o.roughness = .3f; set(255, 255, 255); for (float& e : o.emissive) e = .45f;
            for (const auto& t : s.textures) if (t.use == tDiffuse && t.name && t.name != kNoTexture) { o.emissiveTexture = colourPicture(t.name); break; }
            return o;
        }
        if (role == "textured" || role == "gauges" || role == "plate") {
            o.metallic = 0; o.roughness = role == "plate" ? .45f : role == "textured" ? .6f : .4f; set(255, 255, 255);
            if (role == "plate" && plateKey) o.baseTexture = picture("plate", plateKey, false);
            return o;
        }
        if (role == "rubber") {
            hex(kRubber); o.metallic = 0; o.roughness = .85f; const bool tread = s.tint == 1; const auto& maps = tread ? treadMaps : wallMaps;
            uint64_t n = maps[2]; if (!n) for (const auto& t : s.textures) if (t.use == (tread ? tNormal : tWallNormal)) n = t.name;
            o.normalTexture = normal(n);
            if (!tread && letters) if (const int l = lettering(); l >= 0) { o.baseTexture = l; set(255, 255, 255); }
            return o;
        }
        if (role == "disc") {
            hex(0x8F9196); o.metallic = 1; o.roughness = .34f;
            if (z == 255) if (const detail::Rgb c = rimLightColour(s.part)) {  // a rim light's glowing strip (caliper_rimlight): its light's colour, lit
                set(int(c.r * .45), int(c.g * .45), int(c.b * .45)); o.metallic = 0; o.roughness = .3f;
                for (int i = 0; i < 3; ++i) o.emissive[i] = .8f * detail::toLinear(i == 0 ? c.r : i == 1 ? c.g : c.b);
                o.lit[0] = c.r; o.lit[1] = c.g; o.lit[2] = c.b;
            }
            return o;
        }
        if (role == "reflector") { hex(0xD0D2D6); o.metallic = 0.5f; o.roughness = 0.25f; return o; }  // materials.json (half metal: bright inside a closed lamp)
        // painted by zone
        const Zone q = zoneOf(z, false); const Group* g = q.group ? group(q.group) : nullptr;
        if (g && !g->base && !groupColour(*g)) g = nullptr;  // resolve.py group(): no colour and no material preset is no look: the zone's default
        Pbr v = g ? pbr(*g, z) : unpainted(z); o.from = g ? hexName(q.component) : "default";
        if (g && std::binary_search(std::begin(detail::kInteriorComponents), std::end(detail::kInteriorComponents), q.component)) o.from = "int_" + o.from;  // paint.py: the component's name as its role; daylook leaves "int_..." (the cabin) alone
        set(v.rgb.r, v.rgb.g, v.rgb.b); o.metallic = v.metallic; o.roughness = v.roughness; o.clearcoat = v.clearcoat; o.clearcoatRoughness = v.clearcoatRoughness; o.flake = v.flake;
        for (int k = 0; k < 3; ++k) { o.flip[k] = v.flipRgb[k]; o.flipTint[k] = v.flipTint[k]; } o.flipPower = v.flipPower;
        if (v.flipRamp) { if (measuredRamp(v.finish)) { o.flipRamp = rampOf(v.finish, &o.flipRampPhase); moveRamp(&o.flipRamp, v.finish, v.face); } else o.flipRamp = rampFrom(v.face, v.flipAmount), o.flipRampPhase.clear();  // item 69: an unmeasured finish's own ramp
            o.flipStrength = o.flipRampPhase.empty() ? v.flipStrength : 1.f; }  // a table: strength 1 (resolve.py)
        if (textured && (role == "zone" || role == "decal")) {
            // a sheet of stickers (s3 of the body; 64 px a side or more, with see-through parts): its own colours, by its alpha. Else
            // (a 16 x 256 strip of the spoilers' and skirts' s1, or no see-through part) the zone's own paint, without the texture.
            uint64_t d = 0; for (const auto& t : s.textures) if (t.use == tDiffuse && t.name && t.name != kNoTexture) { d = t.name; break; }
            if (s.shaderNumber > 0 && sheet(d)) { set(255, 255, 255); o.flake = 0; o.blend = true; o.baseTexture = sheetPicture(d); } else o.keepTexture = false;  // the sheet's own picture in the file (the menu loads no game texture by its hash)  // item 66: never the main shader s0 (the kamacho's s0 has a see-through texture too)
        }
        o.group = g ? q.group : 0;
        // gloss black trim (window surrounds, badges): a black metal reflects ~1 %, a dielectric 4 % (paint.py)
        if (o.metallic < .5f && (std::max)({o.srgb[0], o.srgb[1], o.srgb[2]}) < 24 && o.roughness < .15f && !o.blend) o.metallic = 1, o.blackTrim = true;
        if (role == "decal") o.blend = true;
        if (role == "cutout") o.alphaCut = .4f;
        if (role == "plain") { o.metallic = 0; o.roughness = .6f; }
        // textures
        uint64_t n = 0, packed = 0; for (const auto& t : s.textures) { if (t.use == tNormal || (t.use == tBump && !n)) n = t.name; if (t.use == tPacked) packed = t.name; }
        if (role != "plain" && role != "gauges") o.normalTexture = normal(n);
        if (role == "cutout" && !textured) { o.baseTexture = holes(packed); if (o.baseTexture < 0) o.alphaCut = 0; }
        const bool boltedCatchAll = kBoltedNoLivery && !bodyParts.count(s.part) && !zoneOf(z, false).group;  // a bolted part's zone with no colour route of its own
        if (s.shader == sPaint && wrapped(z) && !boltedCatchAll && !o.blend) {  // a sticker sheet keeps its stickers
            o.baseTexture = wrapPicture();
            const bool mainPaint = !kLiveryEveryZone || (o.group && o.group == gMain);  // a zone outside the main paint keeps its own colour under the print (item 52)
            if (o.baseTexture >= 0 && !mainPaint) o.baseTexture = wrapOwnPicture(detail::Rgb{o.srgb[0], o.srgb[1], o.srgb[2]});
            if (o.baseTexture >= 0) {
                set(255, 255, 255); o.wrapUvs = true; o.keepTexture = true;  // items 62-63: the wrap's two pictures read the second UV set; the zone's normal map (set 0) stays
                if (wrapRepeat > 0) { o.uvTransform[0] = o.uvTransform[1] = wrapRepeat; }  // the pattern's one tile, repeated
                if (const int mr = wrapMetalRoughPicture(o.metallic, o.roughness, !o.flipRamp.empty(), mainPaint ? -1 : int(o.srgb[0]) << 16 | o.srgb[1] << 8 | o.srgb[2]); mr >= 0) {  // the printed layer is gloss paint, not metal flake
                    o.metalRoughTexture = mr; o.metallicTex = o.metallic; o.roughnessTex = o.roughness; o.metallic = 1; o.roughness = 1;
                    o.flipMaskMetalRough = true;  // the renderer's flipMask "metalRoughR": only where that picture's red says (sent with a ramp only)
                    if (o.flipRamp.empty() && wrapInkFlip > 0) { o.flipRamp = rampOf(wrapInkFinish, &o.flipRampPhase); if (wrapInkFace[0] >= 0) moveRamp(&o.flipRamp, wrapInkFinish, wrapInkFace); o.flipStrength = (std::min)(1.f, wrapInkFlip * kRampPerFlip); }
                    if (kShipPrint && wrapInkMetalFlip) { o.print = true; for (float& c : o.printColour) c = kPrintColour; o.printMetallic = kPrintMetallic; o.printRoughness = kPrintRoughness; o.printClearcoat = kPrintClearcoat; o.flipStrength = kPrintFlipStrength; o.flipMaskMetalRough = false; }  // the shift over the whole zone, paint and print alike (the game's sides are dark green, not grey)  // a colour-shift print is metal (item 45)
                }
            }
        }
        return o;
    }

    // Fills the Builder's materials (and textures) from the car's surfaces, and gives the full looks (clearcoat, flake, ...
    // that an ncar::Material has no room for) in `looks`, one for each material.
    bool paint(carbuild::Source& game, const carbuild::Car& car, ncar::Builder* b, std::vector<Look>* looks, std::string* why) noexcept try {
        if (car.surfaces.size() != b->materials.size()) { *why = "the car's surfaces and materials don't match"; return false; }
        uint64_t palette = 0;
        for (const auto& s : car.surfaces) for (const auto& t : s.textures) if (t.use == tPalette && !palette) palette = t.name;
        if (!prepare(game, car.vehicle, car.parts, palette, why)) return false;
        // a light bar is a part with a model of its own that carries its lights (paint.py: its lights placed on the part's bones),
        // or one named as a siren or light bar; the emergency lamps follow from those only
        barParts.erase(std::remove_if(barParts.begin(), barParts.end(), [&](Hash p) { return !detail::emergencyPart(p) && std::none_of(car.placed.begin(), car.placed.end(), [&](const carbuild::Placed& q) { return q.part == p && q.kind == carbuild::Kind::Part; }); }), barParts.end());
        emergency = !barParts.empty() || std::any_of(fittings.begin(), fittings.end(), [](const Fitting& f) { return detail::emergencyPart(f.top); });
        looks->clear(); std::vector<int> made; weatherNow = daylook::levels(cat, car.parts);  // daylook.h
        ground = b->lo[1];
        boxes.assign(b->materials.size(), {1e9f, 1e9f, 1e9f, -1e9f, -1e9f, -1e9f}); surfaces = &car.surfaces;
        bodyParts.clear(); for (const auto& pl : car.placed) if (pl.kind == carbuild::Kind::Body) bodyParts.insert(pl.part);
        for (const ncar::Part& q : b->parts) if (q.material < boxes.size()) for (int k = 0; k < 3; ++k) { boxes[q.material][k] = (std::min)(boxes[q.material][k], q.lo[k]); boxes[q.material][3 + k] = (std::max)(boxes[q.material][3 + k], q.lo[k] + q.size[k]); }
        auto tex = [&](int p) { if (p < 0) return -1; if (made.size() <= size_t(p)) made.resize(p + 1, -1); if (made[p] < 0) { const auto& im = pictures[p].image; made[p] = b->texture(im.rgba.data(), im.width, im.height, pictures[p].most); } return made[p]; };
        for (size_t i = 0; i < car.surfaces.size(); ++i) {
            current = int(i); Look o = look(car.surfaces[i]); daylook::weather(&o, weatherNow); fill(&b->materials[i], o, tex); looks->push_back(o);  // daylook.h: dirt and wear
        }
        current = -1; surfaces = nullptr;
        blackTrims(car, b, looks, tex);
        stickers(car, b, looks, tex);
        wear::rust(cat, stores, car, b, looks, &pictures, &notes, [&](ncar::Material* m, const Look& o) { fill(m, o, tex); });  // wear.h: rust patches (behind wear::kOn)
        // items 62-63: the wrap's UVs (vertex stream 30, carbuild's Car::wrapUvs) as every vertex's second UV set; a wrapped material's
        // base and metal-rough pictures read that set (Look::wrapUvs), its normal map its own. A vertex carbuild didn't give (the
        // stickers' and trims' added after it) keeps its own UVs there too.
        b->uv1.resize(b->vertices.size());
        for (size_t v = 0; v < b->vertices.size(); ++v) b->uv1[v] = v < car.wrapUvs.size() ? car.wrapUvs[v] : std::array<uint16_t, 2>{b->vertices[v].uv[0], b->vertices[v].uv[1]};
        if (car.wrapUvs.empty() && std::any_of(looks->begin(), looks->end(), [](const Look& o) { return o.wrapUvs; })) notes.push_back("wrap: carbuild gave no wrap UVs");
        return true;
    } catch (const std::exception&) { *why = "out of memory"; return false; }

    // The car's own lights, after paint() of the same car: underglow at the neon bones its colour parts name, rim lights at the
    // rim light models carbuild placed. Colours: seen in the game (kSeenNeons), the colour part's name (kNamedColours), else the main
    // paint's hue (a "Colormatch" rim light). At most 16, underglow first (the renderer's limit). Light bars and LED bulbs glow in their lenses (look()).
    bool lights(const carbuild::Car& car, std::vector<Light>* out, std::string* why) noexcept try {
        out->clear(); if (!cat.common) { *why = "paint() first"; return false; }
        const Group* g = group(gMain); detail::Rgb hue = g ? pbrColour(*g) : detail::Rgb{255, 255, 255};
        { const int m = (std::max)({hue.r, hue.g, hue.b, 1}); hue = detail::Rgb{(std::min)(255, hue.r * 255 / m), (std::min)(255, hue.g * 255 / m), (std::min)(255, hue.b * 255 / m)}; }
        std::vector<Light> rims;
        for (const auto& l : car.lights) {
            const Hash b = joaat(l.bone.c_str());
            for (const Fitting& f : fittings) {
                if (f.bone != b) continue;
                if (l.kind == carbuild::Kind::RimLight && l.part != f.top) continue;
                Light o; o.kind = l.kind == carbuild::Kind::RimLight ? "rim" : "underglow"; o.bone = l.bone; o.part = f.top;
                detail::Rgb c = detail::namedColour(f.colourPart); o.colourFrom = "the part's name";
                if (!c) c = detail::namedColour(f.top);
                if (const detail::Rgb sc = detail::seenColour(f.top)) { c = sc; o.colourFrom = "seen in the game"; }
                else for (const auto& x : seenLights) if (x.first == f.light) { c = x.second; o.colourFrom = "seen in the game (same light)"; }
                if (!c) { c = l.kind == carbuild::Kind::RimLight ? hue : detail::Rgb{255, 255, 255}; o.colourFrom = l.kind == carbuild::Kind::RimLight ? "the main paint's hue" : "white: no colour named"; }
                o.rgb[0] = uint8_t(c.r); o.rgb[1] = uint8_t(c.g); o.rgb[2] = uint8_t(c.b);
                for (int k = 0; k < 3; ++k) o.position[k] = float(l.place.t[k]);
                if (o.kind == "rim") { o.radius = .9f; o.intensity = 3; } else o.position[1] = (std::max)(o.position[1], ground + .04f);
                bool same = false; for (const auto& q : *out) same |= q.kind == o.kind && std::fabs(q.position[0] - o.position[0]) + std::fabs(q.position[1] - o.position[1]) + std::fabs(q.position[2] - o.position[2]) < 1e-3f;
                for (const auto& q : rims) same |= q.kind == o.kind && std::fabs(q.position[0] - o.position[0]) + std::fabs(q.position[1] - o.position[1]) + std::fabs(q.position[2] - o.position[2]) < 1e-3f;
                if (!same) (o.kind == "rim" ? rims : *out).push_back(o);
                break;
            }
        }
        // the renderer takes 16 (paint.py): past that, underglow first (4), then the others in turn by colour
        if (out->size() + rims.size() <= 16) { out->insert(out->end(), rims.begin(), rims.end()); return true; }
        if (out->size() > 4) out->resize(4);
        std::vector<std::vector<Light>> by; for (const auto& r : rims) { auto i = std::find_if(by.begin(), by.end(), [&](const std::vector<Light>& v) { return !std::memcmp(v[0].rgb, r.rgb, 3); }); if (i == by.end()) by.push_back({r}); else i->push_back(r); }
        for (size_t k = 0; out->size() < 16; ++k) { bool any = false; for (auto& v : by) if (k < v.size() && out->size() < 16) { out->push_back(v[k]); any = true; } if (!any) break; }
        return true;
    } catch (const std::exception&) { *why = "out of memory"; return false; }

    explicit Painter() = default;
    bool keepStickerPixels = false;  // tests: keep the sticker pictures' pixels after they went into the Builder
    // A look into one of the Builder's materials (`tex`: picture number -> the Builder's texture number).
    template <class Tex> static void fill(ncar::Material* m, const Look& o, Tex&& tex) {
        for (int k = 0; k < 4; ++k) m->color[k] = o.base[k];
        m->metal = o.metalRoughTexture >= 0 ? o.metallicTex : o.metallic; m->rough = o.metalRoughTexture >= 0 ? o.roughnessTex : o.roughness;  // ncar keeps no metal-rough texture
        for (int k = 0; k < 3; ++k) m->glow[k] = o.emissive[k];
        m->flags = 4 | (o.base[3] < 1 || o.blend || o.glass ? 1u : 0u) | (o.alphaCut > 0 ? 2u : 0u);
        m->colorTex = tex(o.baseTexture); m->normalTex = tex(o.normalTexture);
        if (!o.keepTexture || o.baseTexture >= 0) m->colorHash = 0;
        if (o.hide) m->color[3] = 0;
    }
    Painter(const Painter&) = delete; Painter& operator=(const Painter&) = delete;
    Painter& operator=(Painter&& o) noexcept { stores = std::move(o.stores); reset(); pictures = std::move(o.pictures); notes = std::move(o.notes); return *this; }

private:
    struct Feature { Hash slot, part, name; Record r; };
    struct Group { Record base, swatch, colour, finish, pearl, glass; };
    struct Zone { Hash component = 0, group = 0; };
    struct Pbr { detail::Rgb rgb; float metallic = 0, roughness = .6f, clearcoat = 0, clearcoatRoughness = .05f, flake = 0; int flipRgb[3] = {-1, 0, 0}; float flipPower = 0, flipTint[3] = {1, 1, 1}; bool flipRamp = false; float flipStrength = 1; Hash finish = 0; int face[3] = {0, 0, 0}; float flipAmount = 0; };  // face, flipAmount: a colour shift's face colour and 85D188CC (item 69's ramp)
    texstore::Stores stores; vehmeta::Pso own, ownStrings, liveries; vehmeta::Catalog cat; daylook::Weather weatherNow;
    std::vector<Feature> features; std::map<int, std::vector<std::pair<int, Hash>>> maps; std::unordered_map<Hash, std::vector<std::pair<int, Hash>>> routes;
    std::unordered_map<Hash, Group> groups; std::unordered_map<Hash, int> picked; texstore::Info paletteInfo; uint64_t paletteKey = 0, plateKey = 0, letters = 0;
    uint64_t treadMaps[3] = {}, wallMaps[3] = {}; detail::Rgb ink{232, 232, 232}; std::vector<Hash> layouts; std::vector<std::array<float, 6>> boxes; const std::vector<carbuild::Surface>* surfaces = nullptr; int current = -1; Record wrapRecord; detail::Rgb wrapInk; int wrapIndex = -2, wrapMetalRough = -2; std::vector<uint8_t> wrapPrinted, wrapFlip, wrapMetal, wrapGreen; int wrapAnyPrinted = -1; int wrapW = 0, wrapH = 0; bool wrapInkMetalFlip = false; float wrapInkFlip = 0, wrapRepeat = 0; Hash wrapInkFinish = 0; int wrapInkFace[3] = {-1, 0, 0}; std::unordered_set<uint64_t> liveryRoutes; std::unordered_set<Hash> liveryComponents; texstore::Image wrapFull; std::map<std::string, int> wrapPics;
    struct Layout { uint32_t hash; float w, h, u, v, turn; uint32_t areaAt; uint16_t areaCount, mode; };  // mode: 4D763AA5 (2: offsets from the box's top-left; else from its middle; 0 in an old file)
    std::vector<Layout> layouts_; std::vector<uint8_t> areaPool;
    struct StickerFit { Hash part, layout, sticker; }; std::vector<StickerFit> stickerFits;
    struct Fitting { Hash slot, top, colourPart, bone, light; }; std::vector<Fitting> fittings; std::vector<std::pair<Hash, detail::Rgb>> seenLights; bool emergency = false; detail::Rgb led; std::vector<Hash> barParts; float ground = 0; texstore::Image paletteImage[8]; bool paletteRead[8] = {}; texstore::Image lamps; bool lampsRead = false;

    explicit Painter(texstore::Stores&& s) : stores(std::move(s)) {}
    void reset() {  // everything but the stores (their indexes are read once, in open())
        pictures.clear(); notes.clear(); own = {}; ownStrings = {}; liveries = {}; cat = vehmeta::Catalog{}; features.clear(); maps.clear(); routes.clear();
        groups.clear(); picked.clear(); paletteInfo = {}; paletteKey = plateKey = letters = 0; for (auto& m : treadMaps) m = 0; for (auto& m : wallMaps) m = 0;
        wrapRecord = Record{}; wrapInk = {}; wrapIndex = -2; wrapMetalRough = -2; wrapPrinted.clear(); wrapAnyPrinted = -1; wrapFlip.clear(); wrapMetal.clear(); wrapGreen.clear(); wrapW = wrapH = 0; wrapInkFlip = 0; wrapRepeat = 0; wrapInkFinish = 0; wrapInkFace[0] = -1; wrapInkMetalFlip = false; liveryRoutes.clear(); liveryComponents.clear(); wrapFull = {}; wrapPics.clear(); stickerFits.clear(); for (auto& p : paletteImage) p = {}; for (auto& r : paletteRead) r = false; lamps = {}; lampsRead = false;
        ink = detail::Rgb{232, 232, 232}; sheets.clear(); sheetPics.clear(); layouts.clear(); boxes.clear(); surfaces = nullptr; current = -1; fittings.clear(); seenLights.clear(); emergency = false; led = {}; barParts.clear(); ground = 0;
    }

    static std::string hexName(Hash h) { char b[12]; snprintf(b, sizeof b, "%08X", h); return b; }
    static std::string roleOf(Hash shader) {
        switch (shader) {
        case sPaint: case sWheel: return "zone";
        case sTyre: return "rubber"; case sDisc: return "disc"; case sReflector: return "reflector"; case sCutout: return "cutout"; case sDecal: return "decal";
        case sPlain: return "textured"; case sGauges: return "gauges"; case sAnimated: return "animlight"; case sGlass: return "glass"; case sLamp: return "lamp";
        case sPlate: return "plate"; case sWiper: return "hide"; default: return "zone";
        }
    }
    // The features of a part, depth first: a part's features, a set's items, as paint/core.py walks them.
    void walk(Hash h, Hash slot, Hash part, std::unordered_map<uint64_t, bool>* seen, int depth) {
        if (depth > 12 || (depth && !seen->emplace(uint64_t(h) << 32 | part, true).second)) return;
        if (!depth) seen->emplace(uint64_t(h) << 32 | part, true);
        if (const Record r = cat.find(h, vehmeta::kPart)) { for (Hash f : r.hashes(vehmeta::mFeatures)) walk(f, slot, h, seen, depth + 1); return; }
        if (const Record r = cat.find(h, vehmeta::kSet)) { for (Hash f : r.hashes(vehmeta::mSetItems)) walk(f, slot, h, seen, depth + 1); return; }
        static const Hash kinds[] = {kZoneMap, kRoute, kBase, kColour, kFinish, kPearl, kGlass, kWrap, kPlate, kTyreMaps, kTyreSticker};
        for (Hash k : kinds) if (const Record r = cat.find(h, k)) features.push_back({slot, part, h, r});
    }
    // The light fittings of the fitted parts (a neon kit: through its colour parts, 51AAB7C1 type 0), as paint.py's lightParts().
    void collectFittings(const std::vector<Hash>& parts) {
        static const Hash heads[] = {0x8F403980, 0xE7ACEA50, 0x16EE16B2, 0xB1BBCC4F}, chassis = 0xD418625E;  // joaat headlight_l, _r, headlight_hi_l, _r, chassis
        static_assert(joaat("headlight_l") == 0x8F403980 && joaat("headlight_r") == 0xE7ACEA50 && joaat("headlight_hi_l") == 0x16EE16B2 && joaat("headlight_hi_r") == 0xB1BBCC4F && joaat("chassis") == chassis, "names");
        auto head = [&](Hash b) { return std::find(std::begin(heads), std::end(heads), b) != std::end(heads); };
        walkFittings(parts, &fittings);
        for (const Fitting& f : fittings) if (f.slot != chassis && head(f.bone) && !led) led = detail::namedColour(f.colourPart) ? detail::namedColour(f.colourPart) : detail::namedColour(f.top);
        // the neon parts' colours seen in the game, kept for every light (066532DD) their fittings use (paint.py SEEN, SEENIDX)
        { std::vector<Hash> seen; for (const auto& c : detail::kSeenNeons) seen.push_back(c.part); std::vector<Fitting> sf; walkFittings(seen, &sf);
          for (const Fitting& f : sf) if (f.light) if (const detail::Rgb c = detail::seenColour(f.top)) if (std::none_of(seenLights.begin(), seenLights.end(), [&](const auto& x) { return x.first == f.light; })) seenLights.push_back({f.light, c}); }
        for (const Fitting& f : fittings) emergency |= detail::emergencyPart(f.top);  // only bars and sirens: not underglow, LEDs or rim lights
        for (const Fitting& f : fittings) {
            if (f.slot == chassis || head(f.bone)) continue;  // (a bar found below also makes the car an emergency car)
            bool known = false; for (const char* n : {"neon_f", "neon_b", "neon_l", "neon_r", "caliper_lf", "caliper_rf", "caliper_lr", "caliper_rr"}) known |= joaat(n) == f.bone;
            if (!known && std::find(barParts.begin(), barParts.end(), f.top) == barParts.end()) barParts.push_back(f.top);
        }
    }
    void walkFittings(const std::vector<Hash>& parts, std::vector<Fitting>* out) {
        for (Hash p : parts) {
            const Record pr = cat.find(p, vehmeta::kPart); const Hash slot = pr ? pr.u32(vehmeta::mSlot) : 0;
            std::vector<std::pair<Hash, Hash>> todo{{p, p}}; std::vector<Hash> seen;
            for (size_t k = 0; k < todo.size() && k < 4096; ++k) {
                const auto [colour, h] = todo[k]; if (std::find(seen.begin(), seen.end(), h) != seen.end()) continue; seen.push_back(h);
                if (const Record r = cat.find(h, vehmeta::kPart)) for (Hash f : r.hashes(vehmeta::mFeatures)) todo.push_back({colour, f});
                if (const Record r = cat.find(h, vehmeta::kSet)) for (Hash f : r.hashes(vehmeta::mSetItems)) todo.push_back({colour, f});
                if (const Record r = cat.find(h, kSubPart)) if (r.u32(joaat("type")) == 0 && r.u32(mData)) todo.push_back({r.u32(mData), r.u32(mData)});
                if (const Record r = cat.find(h, kLightSet))
                    for (Hash g : r.hashes(mLightGroups)) if (const Record q = cat.find(g, kLightGroup))
                        for (const Record& f : q.records(mFittings, kFitting)) {
                            out->push_back({slot, p, colour, f.u32(mFittingBone), f.u32(0x066532DD)});
                        }
            }
        }
    }
    void take(const Feature& f) {
        const Record& r = f.r;
        switch (r.kind) {
        case kZoneMap: { const int pr = int(r.u32(vehmeta::mPriority)); const Hash c = r.u32(mComponent); for (int z : detail::bytes(r, mZones)) maps[z].push_back({pr, c}); break; }
        case kRoute: if (r.flag(mAlbedo)) { routes[r.u32(mComponent)].push_back({int(r.u32(vehmeta::mPriority)), r.u32(mRouteGroup)}); } if (r.flag(0xE2E82803)) { liveryComponents.insert(r.u32(mComponent)); if (r.flag(mAlbedo)) liveryRoutes.insert(uint64_t(r.u32(mComponent)) << 32 | r.u32(mRouteGroup)); } break;  // E2E82803: the component takes the livery (any route, colour bit or not: item 51)
        case kBase: { Group& g = groups[r.u32(joaat("group"))]; if (!r.u32(mMaterial)) { if (!g.swatch) g.swatch = r; } else if (!g.base) g.base = r; break; }
        case kColour: { Group& g = groups[r.u32(joaat("group"))]; if (!g.colour) g.colour = r; break; }
        case kFinish: { Group& g = groups[r.u32(joaat("group"))]; if (!g.finish) g.finish = r; break; }
        case kPearl: { Group& g = groups[r.u32(joaat("group"))]; if (!g.pearl) g.pearl = r; break; }
        case kGlass: { Group& g = groups[r.u32(joaat("group"))]; if (!g.glass) g.glass = r; break; }
        case kWrap: if (const Hash d = r.u32(mData)) {
            Record w;
            if (const Record z = ownStrings.empty() ? Record{} : ownStrings.find(d, kWrapPicture)) w = z;
            else if (const Record y = liveries.empty() ? Record{} : liveries.find(d, kLivery)) w = y;
            else if (const Record x = cat.find(d, kLivery)) w = x;
            if (w && (w.u64(mWrapMask) || w.u64(mWrapArt) || (w.u64(mWrapPattern) && w.u64(mWrapPattern) != kNoPattern))) { if (!std::binary_search(std::begin(detail::kUndecodedLiveries), std::end(detail::kUndecodedLiveries), w.name())) wrapRecord = w; }  // an undecoded picture: no livery
            else if (w) { const auto list = w.records(mWrapColours, kWrapColour); if (!list.empty() && list[0].u32(mWrapPalette) != kUnsetColour) wrapInk = palette(list[0].u32(mWrapPalette)); }  // item 74: not the 'reD' placeholder  // a livery colour part ("Licorice")
            } break;  // (a wrap without data used to fall into the plate's case)
        case kPlate: if (const Record q = cat.find(r.u32(mPlateLook), kPlateLook)) plateKey = q.get<uint64_t>(mPlatePicture, 24); break;
        case kTyreMaps: { uint64_t* to = f.slot == slotWall ? wallMaps : treadMaps; for (int k = 0; k < 3; ++k) to[k] = r.get<uint64_t>(mTyreMaps, 8 * k); break; }
        case kTyreSticker:
            if (f.slot != slotLettering && f.slot != 0xDDB76582 && f.slot != 0x07BE9004) stickerFits.push_back({f.part, r.u32(mStickerLayout), r.u32(mStickerOf)});  // window stickers and badges (paint.py SKIPSLOTS)
            if (f.slot == slotLettering) {
            if (std::find(layouts.begin(), layouts.end(), r.u32(mStickerLayout)) == layouts.end()) layouts.push_back(r.u32(mStickerLayout));
            if (!letters) if (const Record q = cat.find(r.u32(mStickerOf), kSticker)) { letters = q.u64(mStickerMask); if (const uint32_t c = q.u32(mStickerInk)) ink = detail::bytesOf(c); }
            } break;
        }
    }
    const Group* group(Hash g) const { const auto i = groups.find(g); return i == groups.end() ? nullptr : &i->second; }
    Zone zoneOf(int z, bool glass) const {
        Zone best; int bp = 0, br = 0; bool any = false; const auto m = maps.find(z); if (m == maps.end()) return best;
        for (const auto& [pr, c] : m->second) {
            const auto r = routes.find(c); if (r == routes.end()) continue;
            for (const auto& [rp, g] : r->second) {
                const Group* q = group(g); if ((q && q->glass) != glass) continue;
                if (!any || pr > bp || (pr == bp && rp > br)) { any = true; bp = pr; br = rp; best = {c, g}; }
            }
        }
        return best;
    }
    detail::Rgb glassColour(int z) const {  // the tint record's own colour (46405B99), white when it has none (resolve.py glasscolour)
        const Zone q = zoneOf(z, true); const Group* g = q.group ? group(q.group) : nullptr; if (!g || !g->glass) return detail::Rgb{255, 255, 255};
        const Record t = cat.find(g->glass.u32(mTintOf), kTintValue); return t && t.u32(0x46405B99) ? detail::bytesOf(t.u32(0x46405B99)) : detail::Rgb{255, 255, 255};
    }
    detail::Rgb tint(int z) const {
        const Zone q = zoneOf(z, true); const Group* g = q.group ? group(q.group) : nullptr; if (!g || !g->glass) return {};
        const Record t = cat.find(g->glass.u32(mTintOf), kTintValue); return t ? detail::bytesOf(t.u32(joaat("color"))) : detail::Rgb{};
    }
    // A palette entry: a flat colour, or a row of the palette texture read at 0.6 of its width.
    detail::Rgb palette(Hash h) {
        const Record r = cat.find(h, kPalette); if (!r) return {};
        const int row = int(r.u32(mPaletteRow)), slice = r.get<int8_t>(mPaletteSlice);
        if (row >= 0 && slice >= 0 && row < 256) {
            if (slice < 8 && paletteKey && !paletteRead[slice]) { std::string w; paletteRead[slice] = true; if (!stores.decode(paletteKey, slice, &paletteImage[slice], &w)) notes.push_back("palette: " + w); }
            const texstore::Image& p = paletteImage[slice < 8 ? slice : 0];
            if (slice < 8 && row < p.height && p.width > 0) { const int x = std::min(76, p.width - 1); const uint8_t* c = &p.rgba[(size_t(row) * p.width + x) * 4]; return detail::Rgb{c[0], c[1], c[2]}; }
        }
        return detail::bytesOf(r.u32(joaat("colour")));
    }
    detail::Rgb spec(Hash h) const { const Record r = cat.find(h, kSpecular); return r ? detail::bytesOf(r.u32(mSpecColour)) : detail::Rgb{}; }
    struct CoatV { float coat = 0, coatRough = .1f, flake = 0, rough = .7f, flip = 0; bool metallic = false; };
    // resolve.py ramp(): by the finish record, else the default; a table gives its rows (8 colours each, flattened) and their phases
    static std::vector<std::array<uint8_t, 3>> rampOf(Hash finish, std::vector<float>* phases = nullptr) {
        std::vector<std::array<uint8_t, 3>> out; if (phases) phases->clear();
        for (const auto& r : kFlipRamps) if (r.finish == finish) {
            for (int w = 0; w < r.rows; ++w) for (int k = 0; k < 8; ++k) out.push_back({r.colours[w][k][0], r.colours[w][k][1], r.colours[w][k][2]});
            if (phases && r.rows > 1) phases->assign(r.phase, r.phase + r.rows);
            return out;
        }
        for (int k = 0; k < 8; ++k) out.push_back({kFlipRamp[k][0], kFlipRamp[k][1], kFlipRamp[k][2]}); return out;
    }
    bool flipCoat(Hash h) const { CoatV c; return h && h != kDefault && coat(h, &c) && c.flip > 0; }
    bool coat(Hash h, CoatV* o) const {
        const Record r = cat.find(h, kCoat); if (!r) return false;
        o->coat = r.flag(mHasCoat) ? detail::halfOf(r, mCoatAmount) : 0; o->coatRough = detail::halfOf(r, mCoatRough); o->metallic = r.flag(mFlakes);
        o->flake = detail::halfOf(r, mFlakeSize); o->rough = r.f32(mBaseRough); o->flip = detail::halfOf(r, 0x85D188CC); return true;
    }
    static void toHsv(const int c[3], float* h, float* s, float* v) {  // as Python's colorsys
        const float r = c[0] / 255.f, g = c[1] / 255.f, b = c[2] / 255.f, mx = (std::max)({r, g, b}), mn = (std::min)({r, g, b}); *v = mx;
        if (mn == mx) { *h = 0; *s = 0; return; }
        *s = (mx - mn) / mx; const float rc = (mx - r) / (mx - mn), gc = (mx - g) / (mx - mn), bc = (mx - b) / (mx - mn);
        float x = r == mx ? bc - gc : g == mx ? 2 + rc - bc : 4 + gc - rc; x /= 6; *h = x - std::floor(x);
    }
    static void fromHsv(float h, float s, float v, int out[3]) {
        float r, g, b; if (s == 0) r = g = b = v;
        else { int i = int(h * 6); const float f = h * 6 - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f)); i %= 6;
            switch (i) { case 0: r = v; g = t; b = p; break; case 1: r = q; g = v; b = p; break; case 2: r = p; g = v; b = t; break; case 3: r = p; g = q; b = v; break; case 4: r = t; g = p; b = v; break; default: r = v; g = p; b = q; } }
        out[0] = int(std::lround(255 * r)); out[1] = int(std::lround(255 * g)); out[2] = int(std::lround(255 * b));
    }
    // resolve.py's flip(): face on, the pearl's hue turned by kFlip[0] degrees, its saturation times kFlip[1], at the brighter of
    // paint and pearl times kFlip[2]; grazing, the same turned back by the finish's flip as radians.
    static void flipColours(const detail::Rgb& paint, const detail::Rgb& pearl, float amount, int face[3], int grazing[3]) {
        const int pc[3] = {pearl.r, pearl.g, pearl.b}; float h, s, v; toHsv(pc, &h, &s, &v);
        v = (std::max)({paint.r, paint.g, paint.b, pearl.r, pearl.g, pearl.b}) / 255.f * kFlip[2]; s = (std::min)(1.f, (std::max)(s, .05f) * kFlip[1]);
        auto wrap = [](float x) { return x - std::floor(x); };
        fromHsv(wrap(h + kFlip[0] / 360), s, (std::min)(v, 1.f), face); fromHsv(wrap(h + kFlip[0] / 360 - amount / (2 * 3.14159265f)), s, (std::min)(v, 1.f), grazing);
    }
    // item 69, resolve.py flipface(): face on = .5 paint + .5 pearl (sRGB bytes), saturation x kFlipSat (HSV); grazing: that turned by
    // -27 degrees of hue per unit of 85D188CC. rampFrom(): 8 colours over N.V 1 .. 0 turning to that at grazing, (i / 7)^1.5 spaced.
    static void toHsvF(const float c[3], float* h, float* s, float* v) {
        const float r = c[0] / 255.f, g = c[1] / 255.f, b = c[2] / 255.f, mx = (std::max)({r, g, b}), mn = (std::min)({r, g, b}); *v = mx;
        if (mn == mx) { *h = 0; *s = 0; return; }
        *s = (mx - mn) / mx; const float rc = (mx - r) / (mx - mn), gc = (mx - g) / (mx - mn), bc = (mx - b) / (mx - mn);
        float x = r == mx ? bc - gc : g == mx ? 2 + rc - bc : 4 + gc - rc; x /= 6; *h = x - std::floor(x);
    }
    static void fromHsvRound(float h, float s, float v, int out[3]) { float r, g, b; if (s == 0) r = g = b = v; else { int i = int(h * 6); const float f = h * 6 - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f)); i %= 6;
            switch (i) { case 0: r = v; g = t; b = p; break; case 1: r = q; g = v; b = p; break; case 2: r = p; g = v; b = t; break; case 3: r = p; g = q; b = v; break; case 4: r = t; g = p; b = v; break; default: r = v; g = p; b = q; } }
        out[0] = int(std::nearbyint(255 * r)); out[1] = int(std::nearbyint(255 * g)); out[2] = int(std::nearbyint(255 * b)); }  // Python's round(): halves to even
    static void flipFace(const detail::Rgb& paint, const detail::Rgb& pearl, float amount, int face[3], int grazing[3]) {
        const float f[3] = {.5f * paint.r + .5f * pearl.r, .5f * paint.g + .5f * pearl.g, .5f * paint.b + .5f * pearl.b}; float h, s, v; toHsvF(f, &h, &s, &v);
        s = (std::min)(1.f, s * kFlipSaturation); auto wrap = [](float x) { return x - std::floor(x); };
        if ((std::max)({paint.r, paint.g, paint.b}) < 60) v = (std::max)({pearl.r, pearl.g, pearl.b}) / 255.f;  // item 70: a dark paint under a bright pearl takes the pearl's value
        fromHsvRound(h, s, v, face); fromHsvRound(wrap(h - amount * 27 / 360), s, v, grazing);
    }
    static std::vector<std::array<uint8_t, 3>> rampFrom(const int face[3], float amount) {
        const float f[3] = {float(face[0]), float(face[1]), float(face[2])}; float h, s, v; toHsvF(f, &h, &s, &v); std::vector<std::array<uint8_t, 3>> out;
        for (int i = 0; i < 8; ++i) { const float t = std::pow(i / 7.f, 1.5f); int c[3]; float x = h - t * amount * 27 / 360; fromHsvRound(x - std::floor(x), s, v, c); out.push_back({uint8_t(c[0]), uint8_t(c[1]), uint8_t(c[2])}); }
        return out;
    }
    // item 70, resolve.py ramp(finish, face) / moved(): a measured ramp holds its finish's turn, not its colours: every cell moved from the
    // anchor face to this face in HSV (hue added, saturation and value scaled, capped at 1; a grey anchor moves value only); face == anchor: as stored
    static void moveRamp(std::vector<std::array<uint8_t, 3>>* cells, Hash finish, const int face[3]) {
        const FlipRamp* r = nullptr; for (const auto& x : kFlipRamps) if (x.finish == finish) r = &x;
        if (!r || !r->anchored || (face[0] == r->anchor[0] && face[1] == r->anchor[1] && face[2] == r->anchor[2])) return;
        const float ff[3] = {float(face[0]), float(face[1]), float(face[2])}, fa[3] = {float(r->anchor[0]), float(r->anchor[1]), float(r->anchor[2])};
        float hf, sf, vf, ha, sa, va; toHsvF(ff, &hf, &sf, &vf); toHsvF(fa, &ha, &sa, &va);
        const float dh = sa < .05f ? 0 : hf - ha, ks = sa < .05f ? 1 : sf / sa;
        for (auto& c : *cells) { const float fc[3] = {float(c[0]), float(c[1]), float(c[2])}; float h, s2, v; toHsvF(fc, &h, &s2, &v); int o[3]; const float x = h + dh;
            fromHsvRound(x - std::floor(x), (std::min)(1.f, s2 * ks), (std::min)(1.f, v * vf / (std::max)(va, 1e-3f)), o); c = {uint8_t(o[0]), uint8_t(o[1]), uint8_t(o[2])}; }
    }
    static bool measuredRamp(Hash finish) { for (const auto& r : kFlipRamps) if (r.finish == finish) return true; return false; }
    detail::Rgb groupColour(const Group& G) {  // the group's colour record or swatch (the first two steps of pbr()), none when neither gives one
        detail::Rgb a; if (G.colour) a = palette(G.colour.u32(mAlbedo));
        if (!a && G.swatch) { const auto q = G.swatch.records(mLayers, kLayerColour); if (!q.empty()) a = palette(q[0].u32(mAlbedo)); if (!a) a = palette(G.swatch.u32(mPaletteOf)); }
        return a;
    }
    Pbr pbr(const Group& G, int zone = -1) {
        const Record b = G.base, m = b ? cat.find(b.u32(mMaterial), kPreset) : Record{}; detail::Rgb a;
        if (G.colour) a = palette(G.colour.u32(mAlbedo));
        if (!a && G.swatch) { const auto q = G.swatch.records(mLayers, kLayerColour); if (!q.empty()) a = palette(q[0].u32(mAlbedo)); if (!a) a = palette(G.swatch.u32(mPaletteOf)); }
        if (!a && b) { if (const Hash p = b.u32(mPaletteOf); p && p != kUnsetColour) a = palette(p);  /* resolve.py: ih("reD") is no palette entry */ const auto q = b.records(mLayers, kLayerColour); if (!q.empty()) if (const detail::Rgb c = palette(q[0].u32(mAlbedo))) a = c; }
        if (!a && m) a = palette(m.u32(mPresetAlbedo));
        float metal = 0, rough = .35f; if (m) if (const Record s = cat.find(m.u32(mPresetSurface), kSurface)) { metal = (s.f32(mMetalLo) + s.f32(mMetalHi)) / 2; rough = (s.f32(mRoughLo) + s.f32(mRoughHi)) / 2; }
        CoatV c; bool have = false;
        if (G.finish) have = coat(G.finish.u32(mFinishCoat), &c);
        else if (b && b.u32(mCoatOf) && b.u32(mCoatOf) != kDefault) have = coat(b.u32(mCoatOf), &c);
        else if (m) have = coat(m.u32(mPresetCoat), &c);
        if (!have) c = CoatV{};
        detail::Rgb p; if (G.pearl) p = spec(G.pearl.u32(mSpecular) ? G.pearl.u32(mSpecular) : G.pearl.u32(mSpecularOf));
        if (G.pearl && G.finish)  // the pearl of the group's finish: the entry of 413FDA43 with the finish's FE2CF67C (resolve.py)
            for (const Record& e : G.pearl.records(0x413FDA43, 0xFDA9DCBC)) if (e.u32(0xFE2CF67C) == G.finish.u32(0xFE2CF67C)) if (const detail::Rgb q = spec(e.u32(mSpecular))) p = q;
        if (!p && b) p = spec(b.u32(mSpecularOf));
        if (!a && !b) return unpainted(zone);
        if (!a) a = detail::Rgb{30, 30, 30};
        // as resolve.py's pbr()
        Pbr o; float lin[3] = {detail::toLinear(a.r), detail::toLinear(a.g), detail::toLinear(a.b)}; float r = rough; const bool painted = !b || c.coat > 0;
        if (painted && metal < .5f) {
            r = !b ? c.rough : (std::min)(rough, c.rough);
            if (c.metallic) {
                // the flakes are metal and the pearl shows most: the brighter of paint and pearl, 1.25 x, a .7 metal (resolve.py)
                const detail::Rgb q = p ? p : a; const int u[3] = {(std::max)(a.r, q.r), (std::max)(a.g, q.g), (std::max)(a.b, q.b)};
                if (c.flip > 0) {  // a colour shift (finish 85D188CC > 0): resolve.py's flipface() (item 69)
                    int f[3], g2[3]; flipFace(a, q, c.flip, f, g2);
                    for (int k = 0; k < 3; ++k) { lin[k] = detail::toLinear(f[k]); o.flipRgb[k] = g2[k]; o.face[k] = f[k]; } o.flipAmount = c.flip;
                    o.flipRamp = true; o.flipStrength = (std::min)(1.f, c.flip * kRampPerFlip);
                    o.finish = G.finish ? G.finish.u32(mFinishCoat) : (b && b.u32(mCoatOf) != kDefault ? b.u32(mCoatOf) : 0);  // resolve.py group()['finish']  // the game's shift as the ramp (resolve.py); flipColor stays, for people
                } else if (b) { const int ac[3] = {a.r, a.g, a.b}; for (int k = 0; k < 3; ++k) lin[k] = detail::toLinear((std::min)(255, int(kMetalK * float(ac[k])))); (void)u; }  // METK only with a material preset (rims, trims): a body paint keeps its colour
                metal = kMetal; o.flake = (std::min)(1.f, .15f + c.flake * 5);
            }
            if (c.coatRough > .2f) r = (std::max)(r, c.coatRough); else { o.clearcoat = c.coat; o.clearcoatRoughness = (std::max)(c.coatRough, .03f); }
        }
        if (metal > .5f && (std::max)({a.r, a.g, a.b}) < 60 && !(c.flip > 0)) for (int k = 0; k < 3; ++k) lin[k] = detail::toLinear(k == 0 ? a.r : k == 1 ? a.g : a.b);
        if (painted && c.metallic && !(c.flip > 0) && !b && p && (std::max)({a.r, a.g, a.b}) < 60) {  // item 70: a dark metallic body paint under a coloured pearl (saturation > .5): .5 paint + .5 pearl
            const float pq[3] = {float(p.r), float(p.g), float(p.b)}; float h, s2, v; toHsvF(pq, &h, &s2, &v);
            if (s2 > kPearlSaturation) { const float m3[3] = {.5f * a.r + .5f * p.r, .5f * a.g + .5f * p.g, .5f * a.b + .5f * p.b}; for (int k = 0; k < 3; ++k) lin[k] = detail::toLinearF(m3[k]); }
        }
        if (painted && metal < .5f && !c.metallic && !b) { const int ac[3] = {a.r, a.g, a.b}, pc[3] = {p ? p.r : 0, p ? p.g : 0, p ? p.b : 0}; for (int k = 0; k < 3; ++k) lin[k] = std::pow(ac[k] / 255.f, kPaletteGamma) + kSheen * detail::toLinear(pc[k]); }  // a plain body paint
        o.rgb = detail::Rgb{detail::toSrgb(lin[0]), detail::toSrgb(lin[1]), detail::toSrgb(lin[2])}; o.metallic = metal; o.roughness = (std::max)(r, .05f); return o;
    }
    static Pbr unpainted(int z) {  // my defaults for zones no part paints (paint/materials.json "unpainted")
        auto v = [](uint32_t c, float m, float r) { Pbr p; p.rgb = detail::bytesOf(((c & 255) << 16) | (c & 0xFF00) | (c >> 16 & 255)); p.metallic = m; p.roughness = r; return p; };
        if ((z >= 40 && z <= 57) || (z >= 171 && z <= 207)) return v(0x1D1E22, 0, .6f);
        if ((z >= 13 && z <= 22) || (z >= 25 && z <= 29) || (z >= 144 && z <= 170)) return v(0x3A3B3E, .6f, .45f);
        if (z >= 34 && z <= 37) return v(kRubber, 0, .85f);
        if (z == 33) return v(0x8F9196, 1, .34f);
        if (z == 9 || z == 11 || z == 31) return v(0x77787C, 1, .4f);
        if (z == 6 || z == 8 || (z >= 137 && z <= 139)) return v(0x141415, 0, .6f);
        return v(0x111112, 0, 0.35f);
    }
    const Layout* layoutOf(Hash h) const {
        auto i = std::lower_bound(layouts_.begin(), layouts_.end(), h, [](const Layout& l, Hash k) { return l.hash < k; });
        return i != layouts_.end() && i->hash == h ? &*i : nullptr;
    }
    // paint.py item 41: window stickers. An area is the glass triangles (FA9CC069) whose three corners carry the area's number (byte 0
    // of vertex stream 24, carbuild's Car::areas), per area and part. Its frame: n the corners' smallest axis, away from the car's
    // middle; u the car's rearward direction on the plane (else up x n); v = n x u; the box their min/max. A sticker: width 8EED562C/100
    // of the box's width, height by its own shape; centre the box's middle + (u x width, v x height); turned counter-clockwise from u
    // toward v, its top toward +v. One picture per area over its box (1024 px wide), laid on the area's own triangles, blended.
    template <class Tex> void stickers(const carbuild::Car& car, ncar::Builder* b, std::vector<Look>* looks, Tex&& tex) {
        if (stickerFits.empty() || layouts_.empty() || car.areas.size() != b->vertices.size()) return;
        struct S { const Layout* lay; Record rec; };
        std::vector<S> fits; std::unordered_set<int> want;
        for (const auto& f : stickerFits) {
            const Layout* l = layoutOf(f.layout); const Record r = cat.find(f.sticker, kSticker);
            if (!l || !r || !r.u64(mStickerMask)) continue;
            fits.push_back({l, r}); for (uint32_t k = 0; k < l->areaCount; ++k) if (areaPool[l->areaAt + k]) want.insert(areaPool[l->areaAt + k]);
        }
        if (fits.empty()) return;
        struct Tri { uint32_t part, t; };
        std::map<std::pair<int, Hash>, std::vector<Tri>> found;
        const size_t parts0 = b->parts.size();
        for (size_t pi = 0; pi < parts0; ++pi) {
            const ncar::Part& p = b->parts[pi];
            if (p.material >= car.surfaces.size() || (car.surfaces[p.material].shader != sGlass && (!kPaintStickers || car.surfaces[p.material].shader != sPaint)) || size_t(p.firstIndex) + p.indices > b->indices.size()) continue;  // glass: area in stream 24 byte 0; paint shader: stream 25 byte 3 (carmodel)
            for (uint32_t t = 0; t + 2 < p.indices; t += 3) {
                int a[3]; bool ok = true;
                for (int k = 0; k < 3; ++k) { const uint32_t v = p.firstVertex + b->indices[p.firstIndex + t + k]; if (v >= car.areas.size()) { ok = false; break; } a[k] = car.areas[v]; }
                if (ok && a[0] == a[1] && a[1] == a[2] && want.count(a[0])) found[{a[0], car.surfaces[p.material].part}].push_back({uint32_t(pi), t});
            }
        }
        auto pos = [&](const ncar::Part& p, uint32_t v, double* o) { const ncar::Vertex& q = b->vertices[p.firstVertex + v]; for (int k = 0; k < 3; ++k) o[k] = p.lo[k] + p.size[k] * q.p[k] / 65535.0; };
        const double carMid[3] = {(b->lo[0] + b->hi[0]) / 2.0, (b->lo[1] + b->hi[1]) / 2.0, (b->lo[2] + b->hi[2]) / 2.0};
        double rear[3] = {car.stand.m[0][2], car.stand.m[1][2], car.stand.m[2][2]};  // the car's +z (rearward) as the stand turns it
        { const double l = std::sqrt(rear[0] * rear[0] + rear[1] * rear[1] + rear[2] * rear[2]); for (double& x : rear) x /= l > 0 ? l : 1; }
        auto dot = [](const double* a, const double* c) { return a[0] * c[0] + a[1] * c[1] + a[2] * c[2]; };
        auto cross = [](const double* a, const double* c, double* o) { o[0] = a[1] * c[2] - a[2] * c[1]; o[1] = a[2] * c[0] - a[0] * c[2]; o[2] = a[0] * c[1] - a[1] * c[0]; };
        auto unit = [&](double* a) { const double l = std::sqrt(dot(a, a)); for (int k = 0; k < 3; ++k) a[k] /= l > 0 ? l : 1; };
        auto drawSticker = [&](std::vector<float>& can, int cw, int ch, const S* s, double cx, double cy, double wpx, double hpx) {  // one sticker on a canvas, as PIL's resize, rotate and paste
                texstore::Image m; std::string w; if (!stores.decode(s->rec.u64(mStickerMask), 0, &m, &w) || m.width < 2 || m.height < 2) { notes.push_back("sticker: " + w); return; }
                const detail::Rgb ink[3] = {detail::bytesOf(s->rec.u32(mStickerInk)), detail::bytesOf(s->rec.u32(0x9B5DCD73)), detail::bytesOf(s->rec.u32(0xB5752AE0))};
                const Layout& L = *s->lay;
                const double rad = L.turn * 3.14159265358979 / 180, cs = std::cos(rad), sn = std::sin(rad);
                const double reach = std::sqrt(wpx * wpx + hpx * hpx) / 2 + 2;
                for (int y = (std::max)(0, int(cy - reach)); y < (std::min)(ch, int(cy + reach) + 1); ++y) for (int x = (std::max)(0, int(cx - reach)); x < (std::min)(cw, int(cx + reach) + 1); ++x) {
                    const double dx = x + .5 - cx, dy = y + .5 - cy;  // back through the turn (counter-clockwise as seen): into the sticker's own pixels
                    const double sx = dx * cs - dy * sn + wpx / 2, sy = dx * sn + dy * cs + hpx / 2;
                    if (sx < 0 || sy < 0 || sx >= wpx || sy >= hpx) continue;
                    const double mx = sx / wpx * m.width - .5, my = sy / hpx * m.height - .5;  // bilinear in the mask
                    const int x0 = (std::max)(0, int(std::floor(mx))), y0 = (std::max)(0, int(std::floor(my))), x1 = (std::min)(m.width - 1, x0 + 1), y1 = (std::min)(m.height - 1, y0 + 1);
                    const double fx = (std::min)(1.0, (std::max)(0.0, mx - x0)), fy = (std::min)(1.0, (std::max)(0.0, my - y0));
                    double ch3[3];
                    for (int c = 0; c < 3; ++c) { auto px = [&](int xx, int yy) { return m.rgba[(size_t(yy) * m.width + xx) * 4 + c] / 255.0; }; ch3[c] = (px(x0, y0) * (1 - fx) + px(x1, y0) * fx) * (1 - fy) + (px(x0, y1) * (1 - fx) + px(x1, y1) * fx) * fy; }
                    const double a = (std::max)({ch3[0], ch3[1], ch3[2], 1e-4}), sum = (std::max)(ch3[0] + ch3[1] + ch3[2], 1e-4);
                    const double col[3] = {(ch3[0] * ink[0].r + ch3[1] * ink[1].r + ch3[2] * ink[2].r) / sum, (ch3[0] * ink[0].g + ch3[1] * ink[1].g + ch3[2] * ink[2].g) / sum, (ch3[0] * ink[0].b + ch3[1] * ink[1].b + ch3[2] * ink[2].b) / sum};
                    float* d = &can[(size_t(y) * cw + x) * 4];
                    for (int c = 0; c < 3; ++c) d[c] = float((std::min)(255.0, col[c]) * a + d[c] * (1 - a));
                    d[3] = float(a * 255 * a + d[3] * (1 - a));  // as PIL's paste with the sticker's own alpha as the mask
                }
        };
        for (auto& [key, tris] : found) {
            std::vector<const S*> on; for (const S& s : fits) for (uint32_t k = 0; k < s.lay->areaCount; ++k) if (areaPool[s.lay->areaAt + k] == key.first) { on.push_back(&s); break; }
            if (on.empty()) continue;
            {   // paint.py atlasstickers.py: layouts with 4D763AA5 = 4 (banners across a windscreen or rear window) sit in the glass's sticker
                // atlas (vertex stream 31, carbuild's Car::atlasUvs): centre (.5 - u, .5 - v), size (w / 100, h / 100) in atlas units, small v the top.
                // Only those stickers are drawn on the area then (as paint.py); no atlas on it: the box as below.
                std::vector<const S*> four; for (const S* s : on) if (s->lay->mode == 4) four.push_back(s);
                if (!four.empty() && !car.atlasUvs.empty()) {  // (the stickers added before come after carbuild's vertices: only those have atlas UVs)
                    double a0 = 1e9, a1 = -1e9, c0 = 1e9, c1 = -1e9; bool some = false;
                    auto atl = [&](const Tri& tr, int k, double* au, double* av) { const ncar::Part& p = b->parts[tr.part]; const size_t vg = p.firstVertex + b->indices[p.firstIndex + tr.t + k]; *au = vg < car.atlasUvs.size() ? ncar::unhalf(car.atlasUvs[vg][0]) : 0; *av = vg < car.atlasUvs.size() ? ncar::unhalf(car.atlasUvs[vg][1]) : 0; };
                    for (const Tri& tr : tris) for (int k = 0; k < 3; ++k) { double au, av; atl(tr, k, &au, &av); some |= au != 0 || av != 0; a0 = (std::min)(a0, au); a1 = (std::max)(a1, au); c0 = (std::min)(c0, av); c1 = (std::max)(c1, av); }
                    const double AW = a1 - a0, AH = c1 - c0;
                    if (some && AW >= 1e-3 && AH >= 1e-3) {
                        const int cw = 1024, ch = (std::min)(4096, (std::max)(16, int(cw * AH / AW))); std::vector<float> can(size_t(cw) * ch * 4, 0.f);
                        for (const S* s : four) { const Layout& L = *s->lay; const double cu = .5 - L.u, cv = .5 - L.v, w = L.w / 100.0, h = L.h / 100.0;
                            drawSticker(can, cw, ch, s, (cu - a0) / AW * cw, (cv - c0) / AH * ch, (std::max)(2.0, double(int(w / AW * cw))), (std::max)(2.0, double(int(h / AH * ch)))); }
                        bool any = false; for (size_t k = 3; k < can.size() && !any; k += 4) any = can[k] > .5f;
                        if (!any) continue;  // the banner lies on the window's other area (93 / 94)
                        Picture pic; char nm[48]; snprintf(nm, sizeof nm, "sticker %d %08X atlas", key.first, key.second); pic.what = nm; pic.most = 1024;
                        pic.image.width = cw; pic.image.height = ch; pic.image.rgba.resize(can.size()); for (size_t k = 0; k < can.size(); ++k) pic.image.rgba[k] = uint8_t(std::lround((std::min)(255.f, (std::max)(0.f, can[k]))));
                        pictures.push_back(std::move(pic)); const int pidx = int(pictures.size()) - 1;
                        Look o; o.role = "sticker"; o.from = nm; o.metallic = 0; o.roughness = .35f; o.blend = true; o.baseTexture = pidx;
                        ncar::Material mat = ncar::Builder::material(nm); fill(&mat, o, tex); mat.flags = 1 | 4;
                        if (!keepStickerPixels) { auto& im = pictures[size_t(pidx)].image; im.rgba.clear(); im.rgba.shrink_to_fit(); }
                        const uint32_t mi = uint32_t(b->materials.size()); b->materials.push_back(mat); looks->push_back(o);
                        std::vector<float> P, Nn, UV; std::vector<uint32_t> I;
                        for (const Tri& tr : tris) { const ncar::Part& p = b->parts[tr.part]; for (int k = 0; k < 3; ++k) {
                            const uint32_t vi = b->indices[p.firstIndex + tr.t + k]; double x[3]; pos(p, vi, x); float nn[3]; ncar::unoct(b->vertices[p.firstVertex + vi].n, nn); double au, av; atl(tr, k, &au, &av);
                            for (int c = 0; c < 3; ++c) P.push_back(float(x[c])), Nn.push_back(nn[c]);
                            UV.push_back(float((au - a0) / AW)); UV.push_back(float((av - c0) / AH)); I.push_back(uint32_t(I.size())); } }
                        b->add(P.data(), Nn.data(), UV.data(), I.data(), I.size(), mi);
                        continue;
                    }
                }
            }
            bool paintShader = false; for (const Tri& tr : tris) if (car.surfaces[b->parts[tr.part].material].shader == sPaint) { paintShader = true; break; }
            if (paintShader) {  // paint.py item 60: only the largest connected piece (corners joined by position, 1 mm), and of it the triangles facing within 60 degrees of its mean normal
                std::vector<size_t> par(tris.size()); for (size_t i = 0; i < par.size(); ++i) par[i] = i;
                auto fnd = [&](size_t a) { while (par[a] != a) { par[a] = par[par[a]]; a = par[a]; } return a; };
                std::map<std::array<long long, 3>, size_t> keyAt;
                for (size_t i = 0; i < tris.size(); ++i) { const ncar::Part& p = b->parts[tris[i].part]; for (int k = 0; k < 3; ++k) {
                    double x[3]; pos(p, b->indices[p.firstIndex + tris[i].t + k], x); const std::array<long long, 3> q{std::llround(x[0] * 1000), std::llround(x[1] * 1000), std::llround(x[2] * 1000)};
                    auto f = keyAt.find(q); if (f != keyAt.end()) par[fnd(i)] = fnd(f->second); else keyAt.emplace(q, i);
                } }
                std::map<size_t, size_t> count; size_t big = 0, most = 0; for (size_t i = 0; i < tris.size(); ++i) ++count[fnd(i)];
                for (size_t i = 0; i < tris.size(); ++i) { const size_t r = fnd(i); if (count[r] > most) most = count[r], big = r; }  // the first root met with the most (Counter.most_common)
                std::vector<Tri> keep; std::vector<std::array<double, 3>> nrm;
                for (size_t i = 0; i < tris.size(); ++i) if (fnd(i) == big) {
                    const ncar::Part& p = b->parts[tris[i].part]; double c3[3][3]; for (int k = 0; k < 3; ++k) pos(p, b->indices[p.firstIndex + tris[i].t + k], c3[k]);
                    const double e1[3] = {c3[1][0] - c3[0][0], c3[1][1] - c3[0][1], c3[1][2] - c3[0][2]}, e2[3] = {c3[2][0] - c3[0][0], c3[2][1] - c3[0][1], c3[2][2] - c3[0][2]};
                    std::array<double, 3> nn; cross(e1, e2, nn.data()); unit(nn.data()); keep.push_back(tris[i]); nrm.push_back(nn);
                }
                double mn[3] = {0, 0, 0}; for (const auto& nn : nrm) for (int k = 0; k < 3; ++k) mn[k] += nn[k] / nrm.size(); unit(mn);
                tris.clear(); for (size_t i = 0; i < keep.size(); ++i) if (dot(nrm[i].data(), mn) > .5) tris.push_back(keep[i]);
                if (tris.empty()) continue;
            }
            // the area's corners (each vertex once), their middle and covariance
            std::vector<std::array<double, 3>> pts; std::unordered_set<uint64_t> seen;
            for (const Tri& tr : tris) { const ncar::Part& p = b->parts[tr.part]; for (int k = 0; k < 3; ++k) { const uint32_t v = b->indices[p.firstIndex + tr.t + k]; if (seen.insert(uint64_t(tr.part) << 32 | v).second) { std::array<double, 3> x; pos(p, v, x.data()); pts.push_back(x); } } }
            double cen[3] = {0, 0, 0}; for (const auto& x : pts) for (int k = 0; k < 3; ++k) cen[k] += x[k] / pts.size();
            double C[3][3] = {}; for (const auto& x : pts) for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) C[i][j] += (x[i] - cen[i]) * (x[j] - cen[j]);
            auto power = [&](double* e, const double* away) { e[0] = .577; e[1] = .577; e[2] = .577; for (int it = 0; it < 80; ++it) { double r[3] = {0, 0, 0}; for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r[i] += C[i][j] * e[j]; if (away) { const double d = dot(r, away); for (int i = 0; i < 3; ++i) r[i] -= d * away[i]; } const double l = std::sqrt(dot(r, r)); if (l <= 0) return; for (int i = 0; i < 3; ++i) e[i] = r[i] / l; } };
            double a1[3], a2[3], n[3]; power(a1, nullptr); power(a2, a1); cross(a1, a2, n); unit(n);  // the smallest axis: across the two widest
            const double out[3] = {cen[0] - carMid[0], cen[1] - carMid[1], cen[2] - carMid[2]}; if (dot(n, out) < 0) for (double& x : n) x = -x;
            double u[3]; { const double d = dot(n, rear); for (int k = 0; k < 3; ++k) u[k] = rear[k] - n[k] * d; }
            if (std::sqrt(dot(u, u)) < .2) { const double up[3] = {0, 1, 0}; cross(up, n, u); }
            unit(u); double v[3]; cross(n, u, v); unit(v);
            double u0 = 1e9, u1 = -1e9, v0 = 1e9, v1 = -1e9;
            for (const auto& x : pts) { const double q[3] = {x[0] - cen[0], x[1] - cen[1], x[2] - cen[2]}; const double a = dot(q, u), c = dot(q, v); u0 = (std::min)(u0, a); u1 = (std::max)(u1, a); v0 = (std::min)(v0, c); v1 = (std::max)(v1, c); }
            const double W = u1 - u0, H = v1 - v0; if (W < .05 || H < .02) continue;
            const int cw = W >= H ? 1024 : (std::max)(16, int(1024 * W / H)), ch = W >= H ? (std::max)(16, int(1024 * H / W)) : 1024;  // the long side 1024 (paint.py: always 1024 wide; a tall thin area would take hundreds of MB)
            std::vector<float> can(size_t(cw) * ch * 4, 0.f);
            for (const S* s : on) {
                const Layout& L = *s->lay; double wpx = (std::max)(2.0, double(int(L.w / 100 * cw))), hpx = (std::max)(2.0, double(int(L.w / 100 * cw * L.h / (std::max)(L.w, 1e-3f))));
                { const double sw = L.w / 100 * 1024, sh = sw * L.h / (std::max)(L.w, 1e-3f), k = (std::min)(1.0, 4096 / (std::max)({sw, sh, 1.0})); wpx = (std::max)(2.0, double(int(wpx * k))); hpx = (std::max)(2.0, double(int(hpx * k))); }  // item 75: a sticker at most 4096 px in paint.py's 1024-wide canvas
                const double cx = L.mode == 2 ? L.u * cw : L.u * cw + cw / 2.0, cy = L.mode == 2 ? -L.v * ch : ch / 2.0 - L.v * ch;  // 4D763AA5 2: from the box's top-left corner (the Elegy's ANNIS); else its middle
                drawSticker(can, cw, ch, s, cx, cy, wpx, hpx);
            }
            bool any = false; for (size_t k = 3; k < can.size() && !any; k += 4) any = can[k] > .5f;
            if (!any) continue;
            Picture pic; char nm[48]; snprintf(nm, sizeof nm, "sticker %d %08X", key.first, key.second); pic.what = nm; pic.most = 1024;
            pic.image.width = cw; pic.image.height = ch; pic.image.rgba.resize(can.size()); for (size_t k = 0; k < can.size(); ++k) pic.image.rgba[k] = uint8_t(std::lround((std::min)(255.f, (std::max)(0.f, can[k]))));
            pictures.push_back(std::move(pic)); const int pidx = int(pictures.size()) - 1;
            Look o; o.role = "sticker"; o.from = nm; o.metallic = 0; o.roughness = .35f; o.blend = true; o.baseTexture = pidx;
            ncar::Material mat = ncar::Builder::material(nm); fill(&mat, o, tex); mat.flags = 1 | 4;
            if (!keepStickerPixels) { auto& im = pictures[size_t(pidx)].image; im.rgba.clear(); im.rgba.shrink_to_fit(); }  // in the Builder now: its pixels go (a car can have dozens of areas)
            const uint32_t mi = uint32_t(b->materials.size()); b->materials.push_back(mat); looks->push_back(o);
            // the area's own triangles again, with the box's UVs
            std::vector<float> P, Nn, UV; std::vector<uint32_t> I;
            for (const Tri& tr : tris) {
                const ncar::Part& p = b->parts[tr.part];
                for (int k = 0; k < 3; ++k) {
                    const uint32_t vi = b->indices[p.firstIndex + tr.t + k]; double x[3]; pos(p, vi, x); float nn[3]; ncar::unoct(b->vertices[p.firstVertex + vi].n, nn);
                    const double q[3] = {x[0] - cen[0], x[1] - cen[1], x[2] - cen[2]};
                    for (int c = 0; c < 3; ++c) P.push_back(float(x[c])), Nn.push_back(nn[c]);
                    UV.push_back(float((dot(q, u) - u0) / W)); UV.push_back(float((v1 - dot(q, v)) / H)); I.push_back(uint32_t(I.size()));
                }
            }
            b->add(P.data(), Nn.data(), UV.data(), I.data(), I.size(), mi);
        }
    }
    // paint.py item 29: a gloss black trim stays black metal only as a window surround: 15 % or more of its triangles' centres within
    // 5 cm of window glass and under half within 5 cm of a lamp lens (5 cm cells, the 27 around). Else (a lamp housing, a badge, a
    // grille) plain gloss black: metallic 0, clear coat 1 at roughness .03.
    template <class Tex> void blackTrims(const carbuild::Car& car, ncar::Builder* b, std::vector<Look>* looks, Tex&& tex) {
        if (std::none_of(looks->begin(), looks->end(), [](const Look& o) { return o.blackTrim; })) return;
        auto cell = [](const float* p) { return std::array<int64_t, 3>{int64_t(std::floor(p[0] / .05f)), int64_t(std::floor(p[1] / .05f)), int64_t(std::floor(p[2] / .05f))}; };
        auto key = [](const std::array<int64_t, 3>& c) { return uint64_t(c[0] & 0x1FFFFF) << 42 | uint64_t(c[1] & 0x1FFFFF) << 21 | uint64_t(c[2] & 0x1FFFFF); };
        auto pos = [&](const ncar::Part& p, uint32_t v, float* o) { const ncar::Vertex& q = b->vertices[p.firstVertex + v]; for (int k = 0; k < 3; ++k) o[k] = p.lo[k] + p.size[k] * q.p[k] / 65535.f; };
        std::unordered_set<uint64_t> glass, lamp;
        for (const ncar::Part& p : b->parts) {
            if (p.material >= car.surfaces.size() || size_t(p.firstVertex) + p.vertices > b->vertices.size()) continue;
            const Hash sh = car.surfaces[p.material].shader; if (sh != sGlass && sh != sLamp) continue;
            for (uint32_t v = 0; v < p.vertices; ++v) { float x[3]; pos(p, v, x); (sh == sGlass ? glass : lamp).insert(key(cell(x))); }
        }
        auto closeTo = [&](const std::unordered_set<uint64_t>& s, const float* x) { const auto c = cell(x); for (int a = -1; a <= 1; ++a) for (int d = -1; d <= 1; ++d) for (int e = -1; e <= 1; ++e) if (s.count(key({c[0] + a, c[1] + d, c[2] + e}))) return true; return false; };
        std::vector<size_t> n(looks->size(), 0), g(looks->size(), 0), l(looks->size(), 0);
        for (const ncar::Part& p : b->parts) {
            if (p.material >= looks->size() || !(*looks)[p.material].blackTrim || size_t(p.firstIndex) + p.indices > b->indices.size()) continue;
            for (uint32_t t = 0; t + 2 < p.indices; t += 3) {
                float c[3] = {0, 0, 0}; bool ok = true;
                for (int k = 0; k < 3; ++k) { const uint16_t i = b->indices[p.firstIndex + t + k]; if (i >= p.vertices) { ok = false; break; } float x[3]; pos(p, i, x); for (int m = 0; m < 3; ++m) c[m] += x[m] / 3; }
                if (!ok) continue;
                ++n[p.material]; g[p.material] += !glass.empty() && closeTo(glass, c); l[p.material] += !lamp.empty() && closeTo(lamp, c);
            }
        }
        for (size_t i = 0; i < looks->size(); ++i) {
            Look& o = (*looks)[i]; if (!o.blackTrim || !n[i]) continue;
            const float gs = float(g[i]) / float(n[i]), ls = float(l[i]) / float(n[i]);
            if (gs >= .15f && ls < .5f) continue;
            o.metallic = 0; o.clearcoat = 1; o.clearcoatRoughness = .03f; o.blackTrim = false;
            if (i < b->materials.size()) fill(&b->materials[i], o, tex);
        }
    }
    // The colour of a fitted part's rim light (paint.py: the rim light of that part, else its colour rule): seen in the game, its
    // colour parts' names, else the main paint's hue. None when the part has no light fittings at the calipers.
    detail::Rgb rimLightColour(Hash part) {
        for (const Fitting& f : fittings) {
            if (f.top != part) continue;
            bool caliper = false; for (const char* n : {"caliper_lf", "caliper_rf", "caliper_lr", "caliper_rr"}) caliper |= joaat(n) == f.bone;
            if (!caliper) continue;
            if (const detail::Rgb c = detail::seenColour(f.top)) return c;
            for (const auto& x : seenLights) if (x.first == f.light) return x.second;
            if (const detail::Rgb c = detail::namedColour(f.colourPart)) return c;
            if (const detail::Rgb c = detail::namedColour(f.top)) return c;
            const Group* g = group(gMain); detail::Rgb h = g ? pbrColour(*g) : detail::Rgb{255, 255, 255}; const int m = (std::max)({h.r, h.g, h.b, 1});
            return detail::Rgb{(std::min)(255, h.r * 255 / m), (std::min)(255, h.g * 255 / m), (std::min)(255, h.b * 255 / m)};
        }
        return {};
    }
    // A clear lens as big as the coloured lenses of its lamp zone (same part) together is the outer cover; a smaller one is a lamp
    // of its own. Without the boxes (look() called alone) every clear lens is taken for a cover.
    int colourPicture(uint64_t key) {  // a texture as it is (an LED strip's own picture, for its glow)
        char n[32]; snprintf(n, sizeof n, "colour %016llx", (unsigned long long)key);
        for (size_t i = 0; i < pictures.size(); ++i) if (pictures[i].what == n) return int(i);
        Picture p; p.what = n; std::string w; if (!stores.decode(key, 0, &p.image, &w)) return -1;  // not in the stores: the model's own texture only
        halve(&p.image); pictures.push_back(std::move(p)); return int(pictures.size()) - 1;
    }
    int glowPicture(uint64_t key) {  // a texture's alpha as a grey picture: where a lamp glows (paint.py 'e<key>')
        char n[32]; snprintf(n, sizeof n, "glow %016llx", (unsigned long long)key);
        for (size_t i = 0; i < pictures.size(); ++i) if (pictures[i].what == n) return int(i);
        Picture p; p.what = n; std::string w; if (!stores.decode(key, 0, &p.image, &w)) { notes.push_back("glow: " + w); return -1; }
        for (size_t k = 0; k + 3 < p.image.rgba.size(); k += 4) { const uint8_t a = p.image.rgba[k + 3]; p.image.rgba[k] = p.image.rgba[k + 1] = p.image.rgba[k + 2] = a; p.image.rgba[k + 3] = 255; }
        halve(&p.image); pictures.push_back(std::move(p)); return int(pictures.size()) - 1;
    }
    static detail::Rgb ledColour(const carbuild::Surface& s) {  // a lamp shader's FF11711D colour when it is one (not white, finite numbers)
        const carmodel::Param* f = s.param(0xFF11711D);
        if (!f || f->count < 3 || !std::isfinite(f->v[0]) || !std::isfinite(f->v[1]) || !std::isfinite(f->v[2]) || (std::min)({f->v[0], f->v[1], f->v[2]}) >= .99f) return {};
        auto by = [](float x) { return int(255 * (std::max)(0.f, (std::min)(1.f, x))); };
        return detail::Rgb{by(f->v[0]), by(f->v[1]), by(f->v[2])};
    }
    bool colouredLens(const carbuild::Surface& s) const {  // a lens of the same part and zone with a lamp colour (.t > 0)
        if (!surfaces) return true;
        for (const auto& o : *surfaces) if (o.shader == sLamp && o.part == s.part && o.zone == s.zone && o.tint > 0) return true;
        return false;
    }
    bool cover(const carbuild::Surface& s) const {
        if (current < 0 || !surfaces || size_t(current) >= boxes.size()) return true;
        float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}; bool any = false;
        for (size_t i = 0; i < surfaces->size() && i < boxes.size(); ++i) {
            const carbuild::Surface& o = (*surfaces)[i]; if (o.shader != sLamp || o.part != s.part || o.zone != s.zone || o.tint <= 0) continue;
            for (int k = 0; k < 3; ++k) { lo[k] = (std::min)(lo[k], boxes[i][k]); hi[k] = (std::max)(hi[k], boxes[i][3 + k]); } any = true;
        }
        if (!any) return true;
        auto diag = [](const float* a, const float* b) { float d = 0; for (int k = 0; k < 3; ++k) d += (b[k] - a[k]) * (b[k] - a[k]); return std::sqrt(d); };
        const auto& m = boxes[current]; return diag(m.data(), m.data() + 3) >= .9f * diag(lo, hi);
    }
    detail::Rgb lampColour(const carbuild::Surface& s, int column) {
        if (!lampsRead) { lampsRead = true; uint64_t k = 0xC4A2362855AD5C89ull; std::string w;  // paint.py lampcolour(): always the one 64 x 4 lamps texture (a part's own lamp shader may name another, or none)
            if (!stores.decode(k, 0, &lamps, &w)) { k = 0; for (const auto& t : s.textures) if (t.use == tLampColours) k = t.name; if (k && !stores.decode(k, 0, &lamps, &w)) notes.push_back("lamp colours: " + w); } }
        if (column < 0 || lamps.height < 3 || column >= lamps.width) return {};
        const uint8_t* c = &lamps.rgba[(size_t(2) * lamps.width + column) * 4]; return detail::Rgb{255 - c[0], 255 - c[1], 255 - c[2]};
    }
    int picture(const std::string& what, uint64_t key, bool asNormal) {
        const auto i = picked.find(Hash(key) ^ Hash(key >> 32) ^ (asNormal ? 1u : 0u)); if (i != picked.end() && pictures[i->second].what == what) return i->second;
        Picture p; p.what = what; p.normal = asNormal; std::string w;
        if (!stores.decode(key, 0, &p.image, &w)) { notes.push_back(what + ": " + w); picked[Hash(key) ^ Hash(key >> 32) ^ (asNormal ? 1u : 0u)] = -1; return -1; }
        pictures.push_back(std::move(p)); return picked[Hash(key) ^ Hash(key >> 32) ^ (asNormal ? 1u : 0u)] = int(pictures.size()) - 1;
    }
    std::unordered_map<uint64_t, bool> sheets;
    bool sheet(uint64_t key) {  // paint.py's texinfo() test: min side >= 64 and least alpha < 128
        if (!key) return false; const auto f = sheets.find(key); if (f != sheets.end()) return f->second;
        texstore::Info i; bool yes = false;
        if (stores.info(key, &i) && (std::min)(i.width, i.height) >= 64) { texstore::Image im; std::string w; if (stores.decode(key, 0, &im, &w)) { uint8_t lo = 255; for (size_t k = 3; k < im.rgba.size(); k += 4) lo = (std::min)(lo, im.rgba[k]); yes = lo < 128; } }
        return sheets[key] = yes;
    }
    // item 71, resolve.py tint(): a livery colour entry's tint (DD222AEF -> E50EFCDE record, 8D7D1121 = 0xAABBGGRR); none when black.
    // It wins over the entry's palette colour.
    // item 74, paint.py filler() / isset(): a colour list's filler is the (palette, finish, tint) repeated 8 or more times among its set entries
    // (hellion and buccaneer fill unused slots with 31,31,31 "Default"); such entries count as unset, like 'reD'
    struct Filler { bool any = false; Hash pal = 0, coat = 0, tint = 0; bool is(const Record& e) const { return any && e.u32(0x328F860C) == pal && e.u32(0xA609A79A) == coat && e.u32(0xDD222AEF) == tint; } };
    static Filler fillerOf(const std::vector<Record>& L) {
        std::vector<std::pair<std::array<Hash, 3>, int>> c;
        for (const Record& e : L) { if (e.u32(0x328F860C) == kUnsetColour) continue; const std::array<Hash, 3> k{e.u32(0x328F860C), e.u32(0xA609A79A), e.u32(0xDD222AEF)}; bool f = false; for (auto& x : c) if (x.first == k) { ++x.second; f = true; break; } if (!f) c.push_back({k, 1}); }
        Filler o; int best = 0; for (const auto& x : c) if (x.second > best) best = x.second, o.pal = x.first[0], o.coat = x.first[1], o.tint = x.first[2];
        o.any = best >= 8; return o;
    }
    bool isSet(const Record& e, const Filler& f) { return e && e.u32(mWrapPalette) != kUnsetColour && !f.is(e) && bool(palette(e.u32(mWrapPalette))); }
    detail::Rgb tintOf(const Record& e) const {
        const Hash h = e.u32(0xDD222AEF); if (!h) return {}; const Record o = cat.find(h, 0xE50EFCDE); if (!o) return {};
        const uint32_t t = o.u32(0x8D7D1121); if (!(t & 0xFFFFFF)) return {}; return detail::Rgb{int(t & 255), int(t >> 8 & 255), int(t >> 16 & 255)};
    }
    int sheetPicture(uint64_t key) {  // a sticker sheet's own picture, with its alpha, once a car
        const auto f = sheetPics.find(key); if (f != sheetPics.end()) return f->second;
        texstore::Image im; std::string w; if (!stores.decode(key, 0, &im, &w)) { notes.push_back("sticker sheet: " + w); return sheetPics[key] = -1; }
        Picture p; char n[40]; snprintf(n, sizeof n, "sheet %016llx", (unsigned long long)key); p.what = n; p.image = std::move(im); p.most = 1024;
        pictures.push_back(std::move(p)); return sheetPics[key] = int(pictures.size()) - 1;
    }
    std::unordered_map<uint64_t, int> sheetPics; std::unordered_set<Hash> bodyParts;
    bool small(uint64_t key) const { texstore::Info i; return !key || key == kNoTexture || !stores.info(key, &i) || (std::max)(i.width, i.height) <= 8; }
    // A normal map: the red and green of the game's map, blue made from them.
    int normal(uint64_t key) {
        if (small(key)) return -1; char n[32]; snprintf(n, sizeof n, "normal %016llx", (unsigned long long)key);
        if (const auto f = picked.find(Hash(key) ^ Hash(key >> 32) ^ 1u); f != picked.end()) return f->second;  // made once a car
        const int i = picture(n, key, true); if (i < 0 || pictures[i].what != n) return i;
        auto& im = pictures[i].image; halve(&im);
        for (size_t k = 0; k + 3 < im.rgba.size(); k += 4) { const float x = im.rgba[k] / 127.5f - 1, y = im.rgba[k + 1] / 127.5f - 1, z = std::sqrt((std::max)(0.f, 1 - x * x - y * y)); im.rgba[k + 2] = uint8_t(std::lround((std::min)(255.f, (z + 1) * 127.5f))); im.rgba[k + 3] = 255; }
        pictures[i].what += " made"; return i;
    }
    // Halved down to kMost a side: the Builder keeps 512 at most (ncar::Builder::texture), so more is memory for nothing.
    static constexpr int kMost = 512;
    static constexpr int kWrapMost = 2048;  // a baked livery (pattern over mask or art): within the renderer's 50 MB of textures a car
    static void halve(texstore::Image* im, int most = kMost) {
        speed::halve(im->rgba, im->width, im->height, most);
    }
    // A grille's holes: white, with the packed map's alpha. None when that alpha is solid.
    int holes(uint64_t key) {
        if (small(key)) return -1; char n[32]; snprintf(n, sizeof n, "holes %016llx", (unsigned long long)key);
        texstore::Image im; std::string w; if (!stores.decode(key, 0, &im, &w)) { notes.push_back("holes: " + w); return -1; }
        uint8_t lo = 255; for (size_t k = 3; k < im.rgba.size(); k += 4) lo = (std::min)(lo, im.rgba[k]);
        if (lo > 200) return -1;
        for (size_t k = 0; k + 3 < im.rgba.size(); k += 4) im.rgba[k] = im.rgba[k + 1] = im.rgba[k + 2] = 255;
        Picture p; p.what = n; p.image = std::move(im); pictures.push_back(std::move(p)); return int(pictures.size()) - 1;
    }
    // The wall's colour: rubber, with the sidewall sticker in its own ink (9DBBD803 of the sticker record; its red is the spray
    // mask), as paint.py's lettering(): the wall's UVs (Tyre Lowpro 1, measured) run u 0..1 over a quarter turn and v in three
    // bands, shoulder to bead, from 0, .333 and .667; bands 1 and 3 carry the maker's name, and the sticker's two layouts
    // (2F19C989) go on those. It fills the flat of the wall, v +.08 to +.30 of the band, top towards the tread (midnight-front.jpg).
    int lettering() {
        texstore::Image s; std::string w; if (!stores.decode(letters, 0, &s, &w) || s.width < 2 || s.height < 2) { notes.push_back("lettering: " + w); letters = 0; return -1; }
        int y0 = 0, y1 = s.height - 1;  // the letters' rows, with a little margin
        auto rowMax = [&](int y) { int m = 0; for (int x = 0; x < s.width; ++x) m = (std::max)(m, int(s.rgba[(size_t(y) * s.width + x) * 4])); return m; };
        while (y0 < y1 && rowMax(y0) <= 40) ++y0;
        while (y1 > y0 && rowMax(y1) <= 40) --y1;
        y0 = (std::max)(0, y0 - 6); y1 = (std::min)(s.height - 1, y1 + 6);
        const int W = 512, h = int(.22 * W); Picture p; p.what = "letters"; p.image.width = p.image.height = W; p.image.rgba.assign(size_t(W) * W * 4, 255);
        for (size_t k = 0; k < p.image.rgba.size(); k += 4) { p.image.rgba[k] = uint8_t(kRubber >> 16); p.image.rgba[k + 1] = uint8_t(kRubber >> 8 & 255); p.image.rgba[k + 2] = uint8_t(kRubber & 255); }
        const int inkc[3] = {ink.r, ink.g, ink.b};
        for (float band : {0.f, .667f}) {
            if (band > 0 && layouts.size() == 1) break;
            const int top = int((band + .08f) * W);
            for (int y = 0; y < h && top + y < W; ++y) for (int x = 0; x < W; ++x) {
                const float sx = (x + .5f) * s.width / W - .5f, sy = y0 + (y + .5f) * (y1 - y0 + 1) / h - .5f;
                const int ix = (std::min)((std::max)(int(sx), 0), s.width - 1), iy = (std::min)((std::max)(int(sy), 0), s.height - 1);
                const float k = kLetter * s.rgba[(size_t(iy) * s.width + ix) * 4] / 255.f; uint8_t* o = &p.image.rgba[(size_t(top + y) * W + x) * 4];
                for (int c = 0; c < 3; ++c) o[c] = uint8_t(std::lround(o[c] * (1 - k) + inkc[c] * k));
            }
        }
        pictures.push_back(std::move(p)); return int(pictures.size()) - 1;
    }
    bool wrapped(int z) const {  // the main paint's zones and every zone one of whose components takes the livery (resolve.py takeslivery)
        if (!wrapRecord) return false; const Zone q = zoneOf(z, false); if (q.group && q.group == gMain) return true;
        if (!kLiveryEveryZone || q.group) return q.group && liveryRoutes.count(uint64_t(q.component) << 32 | q.group);  // item 64: a zone with a colour route by that route's own bit (item 44)
        const auto m = maps.find(z); if (m != maps.end()) for (const auto& pc : m->second) if (liveryComponents.count(pc.second)) return true;
        return false;
    }
    // The wrap as one picture over the main colour (paint.py's wrap()): the mask's blue / 16 picks a colour (entries 16 to 31),
    // the art lies over it where it isn't black. -1 when there is none, or it is the main colour alone.
    int wrapPicture() {
        if (wrapIndex != -2) return wrapIndex; wrapIndex = -1; if (!wrapRecord) return -1;
        const Group* g = group(gMain); const detail::Rgb base = g ? pbr(*g).rgb : detail::Rgb{30, 30, 30};  // the paint as drawn (paint.py)
        texstore::Image mask, art, out; std::string w; const uint64_t mk = wrapRecord.u64(mWrapMask), ak = wrapRecord.u64(mWrapArt);
        const bool haveMask = mk && stores.decode(mk, 0, &mask, &w), haveArt = ak && stores.decode(ak, 0, &art, &w);
        const uint64_t pk = wrapRecord.u64(mWrapPattern); texstore::Image pat;
        const bool havePattern = pk && pk != kNoPattern && stores.decode(pk, 0, &pat, &w) && pat.width > 0 && pat.height > 0;
        if (!haveMask && !haveArt && !havePattern) { if (mk || ak || (pk && pk != kNoPattern)) notes.push_back("wrap: " + w); return -1; }
        // paint.py's wrap(): the mask's blue, high nibble, is the layer; entry 16 + k of the colours is layer k's, printed unless its
        // finish is "Default"; with a livery colour part every printed layer takes that colour; the commonest layer is the paint.
        detail::Rgb T[16]; bool on[16] = {}, fl[16] = {}; for (auto& t : T) t = base;
        const auto list = wrapRecord.records(mWrapColours, kWrapColour); bool gradRec = false;
        {   // item 72, paint.py gradrec(): a livery whose second or third list sets an entry to another colour or tint than the first is a
            // gradient and keeps its own colours: the livery colour part does not recolour it
            const std::vector<Record> l2[2] = {wrapRecord.records(0x984CB76A, kWrapColour), wrapRecord.records(0x877C2010, kWrapColour)}; bool grad = false;
            for (const auto& L : l2) { const Filler fl = fillerOf(L);  // item 74: its filler and, with one, its entry 0 (a placeholder) don't count
                for (size_t i = 0; i < L.size() && i < list.size() && !grad; ++i) if (L[i].u32(mWrapPalette) != kUnsetColour && !(i == 0 && fl.any) && !fl.is(L[i]) && (L[i].u32(mWrapPalette) != list[i].u32(mWrapPalette) || L[i].u32(0xDD222AEF) != list[i].u32(0xDD222AEF))) grad = true; }
            if (grad) wrapInk = {}; gradRec = grad;
        }
        const Filler maskFill = fillerOf(list);  // item 74: a mask prints every set entry 16 + k, "Default" or not, but the list's filler
        for (size_t i = 16; i < list.size() && i < 32; ++i) if (isSet(list[i], maskFill)) if (const detail::Rgb c = palette(list[i].u32(mWrapPalette))) { const detail::Rgb tn = tintOf(list[i]); T[i - 16] = wrapInk ? wrapInk : tn ? tn : c; on[i - 16] = true; fl[i - 16] = flipCoat(list[i].u32(mWrapCoat)); }
        std::vector<uint8_t> maskKeep;  // item 76 MWIN: the mask prints its own entry with a real finish (not "Default"): it stays over a pattern's fill
        std::vector<uint8_t> maskShapes;  // item 71 MREG: the mask's shapes (its index not the commonest), where a pattern of the same livery may show
        const bool paintFlips = g && g->finish && flipCoat(g->finish.u32(mFinishCoat));  // the paint under the wrap shifts colour itself
        std::vector<uint8_t> flips;  // a texel's colour shifts (the metal-rough picture's red, for the renderer's flipMask "metalRoughR")
        if (haveMask) {
            size_t count[16] = {}; for (size_t k = 2; k < mask.rgba.size(); k += 4) ++count[mask.rgba[k] >> 4];
            const int bg = int(std::max_element(count, count + 16) - count); T[bg] = base; on[bg] = false;
            out.width = mask.width; out.height = mask.height; out.rgba.resize(mask.rgba.size()); wrapPrinted.assign(mask.rgba.size() / 4, 0); wrapW = mask.width; wrapH = mask.height;
            flips.assign(mask.rgba.size() / 4, 0);
            for (size_t k = 0; k + 3 < mask.rgba.size(); k += 4) { const int i = mask.rgba[k + 2] >> 4; const detail::Rgb& c = T[i]; out.rgba[k] = uint8_t(c.r); out.rgba[k + 1] = uint8_t(c.g); out.rgba[k + 2] = uint8_t(c.b); out.rgba[k + 3] = 255; wrapPrinted[k / 4] = on[i]; flips[k / 4] = on[i] ? 0 : paintFlips; }  // (paint.py marks a printed finish's shift on patterns only)
            maskShapes.resize(mask.rgba.size() / 4); for (size_t k = 0; k < maskShapes.size(); ++k) maskShapes[k] = (mask.rgba[k * 4 + 2] >> 4) != bg;
            { bool nd[16] = {}; for (int i = 0; i < 16; ++i) nd[i] = on[i] && size_t(16 + i) < list.size() && list[16 + i].u32(mWrapCoat) != kDefault;
              maskKeep.resize(maskShapes.size()); for (size_t k = 0; k < maskKeep.size(); ++k) maskKeep[k] = nd[mask.rgba[k * 4 + 2] >> 4]; }
            {   // item 75: a mask print is metal only where its entry's finish is metallic or its colour is near black (max byte < 60: the Elegy's Licorice)
                bool mm[16] = {}; for (int i = 0; i < 16; ++i) if (on[i]) { CoatV cv; const bool metal = size_t(16 + i) < list.size() && coat(list[16 + i].u32(mWrapCoat), &cv) && cv.metallic; mm[i] = metal || (std::max)({T[i].r, T[i].g, T[i].b}) < 60; }
                wrapMetal.resize(mask.rgba.size() / 4); for (size_t k = 0; k < wrapMetal.size(); ++k) wrapMetal[k] = mm[mask.rgba[k * 4 + 2] >> 4] ? 255 : 0;
            }
            // item 72: three colour lists = three stops of a gradient: where an index's entries differ between D6E7BE1F, 984CB76A and 877C2010 its
            // colour runs list 1 -> 2 -> 3 with the mask's green (0, 128, 255); the livery colour part does not recolour it (hermes' flames)
            const std::vector<Record> lists[3] = {list, wrapRecord.records(0x984CB76A, kWrapColour), wrapRecord.records(0x877C2010, kWrapColour)};
            for (int i = 0; i < 16; ++i) {
                if (!on[i] || i == bg || size_t(16 + i) >= list.size()) continue;
                detail::Rgb cs[3]; const detail::Rgb t0 = tintOf(list[16 + i]); const detail::Rgb first = t0 ? t0 : palette(list[16 + i].u32(mWrapPalette));
                for (int q = 0; q < 3; ++q) { cs[q] = first; if (size_t(16 + i) < lists[q].size()) { const Record& e = lists[q][16 + i]; if (e.u32(mWrapPalette) != kUnsetColour && !fillerOf(lists[q]).is(e)) if (const detail::Rgb pc = palette(e.u32(mWrapPalette))) { const detail::Rgb tn = tintOf(e); cs[q] = tn ? tn : pc; } } }
                if (cs[0].r == cs[1].r && cs[0].g == cs[1].g && cs[0].b == cs[1].b && cs[0].r == cs[2].r && cs[0].g == cs[2].g && cs[0].b == cs[2].b) continue;
                { size_t n = 0, off = 0; for (size_t k = 0; k + 3 < mask.rgba.size(); k += 4) if ((mask.rgba[k + 2] >> 4) == i) { ++n; off += std::fabs(mask.rgba[k + 1] / 255.0 - 128 / 255.0) > 8 / 255.0; }
                  if (n && double(off) / n < .2) continue; }  // item 75: green flat at 128 inside the index is the mask's neutral, not a gradient (mambagt's white stripes)
                for (size_t k = 0; k + 3 < mask.rgba.size(); k += 4) if ((mask.rgba[k + 2] >> 4) == i) {
                    const double t = mask.rgba[k + 1] / 255.0, w = (std::min)(1.0, (std::max)(0.0, t * 2)), w2 = (std::min)(1.0, (std::max)(0.0, t * 2 - 1)); const int cc[3][3] = {{cs[0].r, cs[0].g, cs[0].b}, {cs[1].r, cs[1].g, cs[1].b}, {cs[2].r, cs[2].g, cs[2].b}};
                    for (int c = 0; c < 3; ++c) { const double v = t < .5 ? cc[0][c] * (1 - w) + cc[1][c] * w : cc[1][c] * (1 - w2) + cc[2][c] * w2; out.rgba[k + c] = uint8_t((std::min)(255.0, (std::max)(0.0, v + .5))); }
                }
            }
        }
        if (havePattern) {
            // a pattern livery (paint.py: the Raiden's "Livery 24"): the pattern's blue >> 4 is the index, the pattern repeated
            // 8E53DD5E / 1.5 times across the wrap's UVs; colour entries from 16 (a list of 32 or more) or from 0; "Default" not
            // printed; the commonest index is the paint; a livery colour part prints every printed index in its colour. Made at
            // a pattern alone: ONE tile at the pattern's own size, repeated n times by the material's UV transform (sharp, mipmapped);
            // a pattern over a mask or art: baked at kWrapMost a side.
            const float rep0 = wrapRecord.f32(mWrapRepeats); const float n = (std::max)(.5f, (rep0 > 0 ? rep0 : 1.f) / 1.5f);
            const bool under = !out.rgba.empty() && out.width > 0 && out.height > 0, tiled = !under && !haveArt && pat.width == pat.height;  // paint.py: one tile only for a pattern alone (no mask, no art)
            const int W = tiled ? pat.width : kWrapMost, t = tiled ? pat.width : (std::max)(16, int(W / n));
            // item 65: a pattern indexes its list from entry 0 (mask liveries from 16). Item 67: a list whose coloured entries are all
            // "Default" prints them all and has no paint ground; with any other finish its "Default" entries stay paint. Item 68: if the
            // list has a coloured entry past the pattern's highest blue index, the green level (0 / 1 / 2) is added to a non-zero index.
            const size_t from = 0; bool allDefault = true; int topSet = -1, topBlue = 0;
            for (size_t i = 0; i < 16 && i < list.size(); ++i) if (list[i].u32(mWrapPalette) != kUnsetColour) { if (list[i].u32(mWrapCoat) != kDefault) allDefault = false; if (palette(list[i].u32(mWrapPalette))) topSet = int(i); }
            for (size_t k = 2; k < pat.rgba.size(); k += 4) topBlue = (std::max)(topBlue, int(pat.rgba[k] >> 4));
            const bool addGreen = topSet > topBlue, pickByGreen = gradRec && !addGreen && !mk;  // item 76: not when the livery names a mask, even one whose texture is missing (squalo 003)  // item 75: the colour list picked by the green level only for a gradient livery whose green doesn't add to the index
            std::vector<uint8_t> tile(size_t(t) * t), cover(size_t(t) * t), level(size_t(t) * t);  // item 75: the red channel is the pattern's coverage (paint where < 64)
            for (int y = 0; y < t; ++y) for (int x = 0; x < t; ++x) {  // the index first, then nearest (the lines keep their width)
                const int sx = (std::min)(pat.width - 1, int((x + .5f) * pat.width / t)), sy = (std::min)(pat.height - 1, int((y + .5f) * pat.height / t));
                const uint8_t* px = &pat.rgba[(size_t(sy) * pat.width + sx) * 4]; int idx = px[2] >> 4;
                if (addGreen && idx > 0) idx = (std::min)(15, idx + int(std::nearbyint(px[1] / 127.5)));
                tile[size_t(y) * t + x] = uint8_t(idx); cover[size_t(y) * t + x] = px[0] >= 64; level[size_t(y) * t + x] = uint8_t(std::nearbyint(px[1] / 127.5));
            }
            detail::Rgb T2[16]; bool on2[16] = {}, fl2[16] = {}, met2[16] = {}; for (auto& c : T2) c = base;
            for (size_t i = 0; i < 16 && from + i < list.size(); ++i) if ((allDefault || list[from + i].u32(mWrapCoat) != kDefault) && list[from + i].u32(mWrapPalette) != kUnsetColour) if (const detail::Rgb c = palette(list[from + i].u32(mWrapPalette))) { const detail::Rgb tn = tintOf(list[from + i]); T2[i] = wrapInk ? wrapInk : tn ? tn : c; on2[i] = true; fl2[i] = flipCoat(list[from + i].u32(mWrapCoat)); CoatV cv; met2[i] = coat(list[from + i].u32(mWrapCoat), &cv) && cv.metallic; }
            for (size_t i = 0; i < 16 && from + i < list.size(); ++i) if (on2[i] && fl2[i]) { CoatV cv; if (coat(list[from + i].u32(mWrapCoat), &cv)) wrapInkFlip = (std::max)(wrapInkFlip, cv.flip); wrapInkFinish = list[from + i].u32(mWrapCoat); if (!wrapInk) { wrapInkFace[0] = T2[i].r; wrapInkFace[1] = T2[i].g; wrapInkFace[2] = T2[i].b; } }
            size_t count[16] = {}; for (int y = 0; y < W; ++y) for (int x = 0; x < W; ++x) ++count[tile[size_t(y % t) * t + x % t] & 15];
            int bg = allDefault ? -1 : int(std::max_element(count, count + 16) - count); if (bg >= 0 && on2[bg]) bg = -1;  // item 71: the commonest index stays paint only if its own entry is not printed (zombieb's tank)
            if (bg >= 0) { bool anyFlip = false; for (bool f : fl2) anyFlip |= f; T2[bg] = base; if (anyFlip) T2[bg] = detail::Rgb{int(base.r * kPatGround), int(base.g * kPatGround), int(base.b * kPatGround)}; }  // item 55 (fl before the ground's own is cleared, as paint.py)
            if (bg >= 0) { on2[bg] = false; fl2[bg] = false; met2[bg] = false; }
            for (int i = 0; i < 16; ++i) wrapInkMetalFlip |= on2[i] && fl2[i] && met2[i];  // a metallic colour-shift print (paint.py: WRMET & WRFLIPM)
            texstore::Image o2; o2.width = o2.height = W; o2.rgba.assign(size_t(W) * W * 4, 255); std::vector<uint8_t> pr(size_t(W) * W, 0), f2(size_t(W) * W, 0), mt(size_t(W) * W, 255), gr;
            if (tiled) { gr.resize(size_t(W) * W); for (size_t k = 0; k < gr.size(); ++k) gr[k] = pat.rgba[k * 4 + 1]; }  // item 47: the pattern's green, for the renderer to test (alpha of the metal-rough tile)
            if (tiled) wrapRepeat = n;
            detail::Rgb Tl[3][16]; for (int q = 0; q < 3; ++q) for (int i = 0; i < 16; ++i) Tl[q][i] = T2[i];  // item 75: lists 2 and 3 by the green level
            if (pickByGreen) { const std::vector<Record> ls[2] = {wrapRecord.records(0x984CB76A, kWrapColour), wrapRecord.records(0x877C2010, kWrapColour)};
                for (int q = 0; q < 2; ++q) for (int i = 0; i < 16 && size_t(i) < ls[q].size(); ++i) if (on2[i] && ls[q][i].u32(mWrapPalette) != kUnsetColour) if (const detail::Rgb c = palette(ls[q][i].u32(mWrapPalette))) { const detail::Rgb tn = tintOf(ls[q][i]); Tl[q + 1][i] = tn ? tn : c; } }
            bool coverAll = true; for (uint8_t c : cover) coverAll &= c != 0;
            // item 71: a mask with a pattern: the mask's shapes filled solid with the list's first printed colour, the paint outside them (phoenix)
            int fill0 = -1; if (under && !maskShapes.empty() && maskShapes.size() == size_t(out.width) * out.height) for (int i = 0; i < 16 && fill0 < 0; ++i) if (on2[i]) fill0 = i;  // item 76: the first printed entry, index 0 included (item 73 reverted)
            for (int y = 0; y < W; ++y) for (int x = 0; x < W; ++x) {
                const size_t k = size_t(y) * W + x; const int i = tile[size_t(y % t) * t + x % t] & 15; uint8_t* d = &o2.rgba[k * 4];
                if (fill0 >= 0) { const int sx = (std::min)(out.width - 1, x * out.width / W), sy = (std::min)(out.height - 1, y * out.height / W); const size_t q = size_t(sy) * out.width + sx;
                    if (maskShapes[q] && !(q < maskKeep.size() && maskKeep[q])) { const detail::Rgb& c = T2[fill0]; d[0] = uint8_t(c.r); d[1] = uint8_t(c.g); d[2] = uint8_t(c.b); pr[k] = 1; f2[k] = fl2[fill0]; mt[k] = met2[fill0] ? 255 : 0; }
                    else { for (int c = 0; c < 3; ++c) d[c] = out.rgba[q * 4 + c]; pr[k] = q < wrapPrinted.size() ? wrapPrinted[q] : 0; f2[k] = q < flips.size() ? flips[q] : paintFlips; mt[k] = 0; }
                    continue; }
                const size_t ti = size_t(y % t) * t + x % t; const bool cov = coverAll || cover[ti], onp = on2[i] && cov; const int lv = pickByGreen ? (std::min)(2, int(level[ti])) : 0;
                if (onp || !under) { const detail::Rgb& c = cov ? Tl[lv][i] : base; d[0] = uint8_t(c.r); d[1] = uint8_t(c.g); d[2] = uint8_t(c.b); pr[k] = onp; f2[k] = onp ? fl2[i] : paintFlips; mt[k] = met2[i] ? 255 : 0; }  // item 76: WRMET = met[pm] (art over the pattern takes its metal)
                else { const int sx = (std::min)(out.width - 1, x * out.width / W), sy = (std::min)(out.height - 1, y * out.height / W); const size_t q = size_t(sy) * out.width + sx;  // the mask/art wrap under it, nearest
                    for (int c = 0; c < 3; ++c) d[c] = out.rgba[q * 4 + c]; pr[k] = q < wrapPrinted.size() ? wrapPrinted[q] : 0; f2[k] = q < flips.size() ? flips[q] : paintFlips; mt[k] = 0; }
            }
            out = std::move(o2); wrapPrinted = std::move(pr); flips = std::move(f2); wrapMetal = std::move(mt); wrapGreen = std::move(gr); wrapW = wrapH = W;
        }
        // the art over the mask and pattern (paint.py: last, where it isn't black)
        if (haveArt) {
            if (out.rgba.empty()) { out = art; wrapW = art.width; wrapH = art.height; wrapPrinted.assign(art.rgba.size() / 4, 0); flips.assign(art.rgba.size() / 4, 0); for (size_t k = 0; k + 3 < art.rgba.size(); k += 4) { wrapPrinted[k / 4] = (std::max)({art.rgba[k], art.rgba[k + 1], art.rgba[k + 2]}) > 24; flips[k / 4] = !wrapPrinted[k / 4] && paintFlips; } }
            else if (art.width == out.width && art.height == out.height)
                for (size_t k = 0; k + 3 < out.rgba.size(); k += 4) { const float m = (std::max)({art.rgba[k], art.rgba[k + 1], art.rgba[k + 2]}), a = (std::min)(1.f, (std::max)(0.f, (m - 6) / 18)); for (int c = 0; c < 3; ++c) out.rgba[k + c] = uint8_t(out.rgba[k + c] * (1 - a) + art.rgba[k + c] * a); if (a > .5f) { wrapPrinted[k / 4] = 1; if (k / 4 < flips.size()) flips[k / 4] = 0; } }
        }
        wrapFlip = std::move(flips);
        wrapAnyPrinted = -1;  // wrapPrinted is made: asked again
        bool plain = true; for (size_t k = 0; k + 3 < out.rgba.size() && plain; k += 4) plain = out.rgba[k] == base.r && out.rgba[k + 1] == base.g && out.rgba[k + 2] == base.b;
        if (plain) return -1;
        const int most = havePattern ? kWrapMost : kMost;  // a pattern's tile or bake keeps its detail; a mask or art wrap as before
        wrapFull = out; halve(&out, most);  // (the printed and shift masks stay at their own size: the metal-rough picture is halved the same way)
        Picture p; p.what = "wrap"; p.image = std::move(out); p.most = most; pictures.push_back(std::move(p)); return wrapIndex = int(pictures.size()) - 1;
    }
    // The wrap's metal-rough picture (paint.py 'wrapmr'): printed layer G .3 rough, B 1 metal; elsewhere the zone's own numbers;
    // R where the colour shifts (a colour-shift ink such as the Raiden's rings, or the paint itself where it shows), for flipMask.
    // Made once, from the first zone that asks (as paint.py's image cache). -1 when nothing is printed.
    // A zone outside the main paint: the wrap picture with its not-printed texels in the zone's own colour (paint.py "wrap#rrggbb").
    int wrapOwnPicture(const detail::Rgb& own) {
        char key[24]; snprintf(key, sizeof key, "wrap#%02x%02x%02x", own.r, own.g, own.b);
        if (const auto f = wrapPics.find(key); f != wrapPics.end()) return f->second;
        if (wrapFull.rgba.empty() || wrapPrinted.size() * 4 != wrapFull.rgba.size()) return wrapPics[key] = wrapIndex;  // sizes differ: the shared picture (as paint.py)
        Picture p; p.what = key; p.most = kMost;  // 512 a side: a car can have dozens of such zones (each its own picture), within the 50 MB
        speed::shrink(wrapFull.width, wrapFull.height, p.most, p.image.rgba, p.image.width, p.image.height, [&](size_t k, uint8_t* o) { memcpy(o, &wrapFull.rgba[k * 4], 4); if (!wrapPrinted[k]) { o[0] = uint8_t(own.r); o[1] = uint8_t(own.g); o[2] = uint8_t(own.b); } });
        pictures.push_back(std::move(p)); return wrapPics[key] = int(pictures.size()) - 1;
    }
    // per material (paint.py 'wrapmr<own>_<metal>_<rough>_<ramp>'): printed texels G kPrintRough, B metal by their finish, R their
    // shift; elsewhere the zone's own metal and roughness, R 255 when the zone's own paint shifts.
    int wrapMetalRoughPicture(float metal, float rough, bool ownRamp, int own) {
        if (wrapPrinted.empty() || (wrapAnyPrinted < 0 ? (wrapAnyPrinted = std::find(wrapPrinted.begin(), wrapPrinted.end(), 1) != wrapPrinted.end()) : wrapAnyPrinted) == 0) return -1;
        char key[64]; snprintf(key, sizeof key, "wrapmr%d_%.2f_%.2f_%d", own, metal, rough, int(ownRamp));
        if (const auto f = wrapPics.find(key); f != wrapPics.end()) return f->second;
        Picture p; p.what = key; const bool shared = own < 0;
        p.most = shared && wrapIndex >= 0 ? pictures[size_t(wrapIndex)].most : kMost;
        speed::shrink(wrapW, wrapH, p.most, p.image.rgba, p.image.width, p.image.height, [&](size_t k, uint8_t* o) { o[0] = wrapPrinted[k] ? (k < wrapFlip.size() && wrapFlip[k] ? 255 : 0) : (ownRamp ? 255 : 0); o[1] = uint8_t(wrapPrinted[k] ? int(kPrintRough * 255) : int(rough * 255));
            o[2] = uint8_t(wrapPrinted[k] ? (k < wrapMetal.size() ? wrapMetal[k] : 255) : int(metal * 255)); o[3] = k < wrapGreen.size() ? wrapGreen[k] : 255; });  // a pattern's prints: metal only where their finish is (paint.py WRMET)  // ink: metal 1 (paint.py)
        pictures.push_back(std::move(p)); return wrapPics[key] = int(pictures.size()) - 1;
    }
    detail::Rgb pbrColour(const Group& G) {  // the group's colour before the PBR rules (resolve.py group()['colour'])
        const Record b = G.base, m = b ? cat.find(b.u32(mMaterial), kPreset) : Record{}; detail::Rgb a;
        if (G.colour) a = palette(G.colour.u32(mAlbedo));
        if (!a && G.swatch) { const auto q = G.swatch.records(mLayers, kLayerColour); if (!q.empty()) a = palette(q[0].u32(mAlbedo)); if (!a) a = palette(G.swatch.u32(mPaletteOf)); }
        if (!a && b) { if (const Hash p = b.u32(mPaletteOf); p && p != kUnsetColour) a = palette(p);  /* resolve.py: ih("reD") is no palette entry */ }
        if (!a && m) a = palette(m.u32(mPresetAlbedo));
        return a ? a : detail::Rgb{30, 30, 30};
    }
};

// The UVs a wrap takes: vertex stream 30 of each mesh of a model's bytes, in the order carmodel::read gives the meshes (empty
// for a mesh that has none). For carbuild: put these, not stream 28, on a material whose Look has wrapUvs.
inline bool wrapUvs(const std::vector<uint8_t>& bytes, size_t virtualSize, std::vector<std::vector<float>>* out) {
    using namespace carmodel::detail; carmodel::Page r(bytes.data(), bytes.size(), virtualSize); std::vector<size_t> models; out->clear();
    for (size_t o = 0; o + 0x60 < r.virtualSize(); o += 16) {
        const size_t list = r.virtualAt(o + 0x50); if (!list || !modelList(r, list, &models)) continue;
        const size_t group = r.virtualAt(o + 0x10); if (!group && r.u64(o + 0x10)) continue;
        for (size_t m : models) {
            const size_t list2 = r.virtualAt(m + 8), count = r.u16(m + 0x36);
            for (size_t i = 0; i < count; ++i) {
                const size_t g = r.virtualAt(list2 + 8 * i), vb = r.virtualAt(g + 8); const Buffer b{r.physicalAt(vb + 0x18), r.virtualAt(vb + 0x40)};
                std::vector<uint32_t> idx; uint32_t top = 0; if (!r.inside(b.declaration, 0x138) || !triangles(r, g, &idx, &top)) return false;
                if (idx.empty()) continue;
                const size_t n = size_t(top) + 1; const Stream s = b.stream(r, 30); std::vector<float> uv;
                const bool small = s.size == 4 && s.format == 0x26;
                if ((small || (s.size == 8 && s.format == 0x10)) && r.inside(s.at, s.size * n)) { uv.resize(2 * n); for (size_t k = 0; k < 2 * n; ++k) uv[k] = small ? float(int16_t(r.u16(s.at + 2 * k))) / 8192 : r.f32(s.at + 4 * k); }
                out->push_back(std::move(uv));
            }
        }
    }
    return !r.bad;
}
}  // namespace carpaint
