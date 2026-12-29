// The .glb and its materials file, read into plain arrays. No graphics here.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct CarVertex { float pos[3], nrm[3], uv[4]; };
struct CarImage {
    int width = 0, height = 0; std::vector<uint8_t> rgba;  // RGBA, the largest size (the renderer makes the smaller ones)
    // or block compressed with all its sizes, largest first (nocat's .ncar keeps them so): format 71 BC1, 77 BC3; then rgba is empty.
    // A quarter or an eighth of the memory of RGBA on the card, and nothing to decode or make.
    int format = 0, mips = 0; std::vector<uint8_t> blocks;
};
struct CarMaterial {
    std::string name;
    float base[4] = {1, 1, 1, 1}, emissive[3] = {0, 0, 0};  // linear
    float metallic = 0, roughness = 0.6f, clearcoat = 0, clearcoatRoughness = 0.05f, flake = 0, normalScale = 1, alphaCut = 0, occlusion = 1;
    float uvTransform[4] = {1, 1, 0, 0};             // of the base and emissive pictures: scale, offset
    float uvTransformMR[4] = {1, 1, 0, 0}, uvTransformN[4] = {1, 1, 0, 0};  // of the metal-rough and the normal picture (each its own)
    float flipTint[3] = {1, 1, 1}, flipPower = 2;  // colour-shift paint: the albedo times lerp(1, flipTint, (1 - N.V)^flipPower)
    float flipRamp[4][8][3] = {};                   // colour-shift paint as the game's: rows of colours (linear) at N.V 1 .. 0, evenly spaced
    int flipRampCount = 0;                          // colours in a row; 0: none
    int flipRampRows = 1;                           // rows, one for each V.H in flipRampPhase (the angle between view and half vector)
    float flipRampPhase[4] = {1, 1, 1, 1};          // V.H of each row, from the highest down
    float flipStrength = 1;                         // how far the albedo goes to the ramp's colour (at the base's luminance)
    bool flipMaskFromMetalRough = false;
    bool print = false; float printColour[3] = {1, 1, 1}, printMetallic = 1, printRoughness = 0.2f, printCoat = 1;  // a print's own finish (printColor, printMetallic, printRoughness, printClearcoat): where the metal-rough picture's red channel is            // the shift only where the metal-rough picture's red channel is (a wrap's pattern)
    int baseMap = -1, normalMap = -1, metalRoughMap = -1, emissiveMap = -1;  // in CarModel::images
    int uvSets = 0;                                                          // 1 base, 2 normal, 4 metal-rough, 8 emissive use the second UV set
    bool blend = false, glass = false, hide = false;
};
struct CarLightSource {  // underglow, tyre lights, a light bar: a point light, or a spot with a direction
    float pos[3], dir[3] = {0, -1, 0}, radius = 2, colour[3], cone = -2;  // colour: linear, times its intensity; cone: cos of the half angle, -2 all round
    float axis[3] = {0, 0, 0};  // an underglow tube: half its length, along the car's side; 0: a point
    int kind = 0;               // 0 a lamp, 1 a light bar (lights the car near it, not the floor), 2 an underglow tube, 3 a rim light
};
constexpr int kMaxCarLights = 16;
struct CarPart { int material; uint32_t firstIndex, indexCount; };
struct CarModel {
    std::vector<CarVertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<CarPart> parts;  // one for each material in use
    std::vector<CarMaterial> materials;
    std::vector<CarImage> images;
    std::vector<CarLightSource> lights;  // at most kMaxCarLights: more are merged
    float lo[3], hi[3];          // bounds, after the floor was put at y = 0 and the middle at x = z = 0
    float move[3] = {0, 0, 0};  // added to the file's positions: the floor at y = 0, the middle at x = z = 0
    float heading = 135;         // degrees: how the car stands at the loop's start (front to the left, for a car that faces -z)
};
bool loadCarModel(const std::string& glbPath, const std::string& materialsPath, CarModel& out, std::string& error);
void capTextures(CarModel& car);
inline size_t blockBytes(int format, int w, int h) { return size_t(((w > 1 ? w : 1) + 3) / 4) * size_t(((h > 1 ? h : 1) + 3) / 4) * (format == 77 ? 16 : 8); }  // one size of a BC1 (71) or BC3 (77) picture  // its pictures to at most 50 MB on the card (loadCarModel does it; other loaders: CarRender::load does)
