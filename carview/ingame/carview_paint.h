// carview_paint.h: the car's paint and its own lights, between carbuild and the renderer. Our own code (nocat.menu).
// One small piece so the paint can be swapped: built with -DCARVIEW_WITH_PAINT it is render\paint\cpp's carpaint.h (the
// game's own paint records and texture stores); without it the car keeps carbuild's plain materials, and the renderer
// takes whatever materials file lies beside the car's file (<file>.ncar.json, MATERIALS.md rules). The lights
// (underglow, rim and tyre lights) are made either way. Worker thread only.
#pragma once
#include <cstdint>
#include <string>

namespace ncar { struct Builder; }
namespace carbuild { struct Car; class Source; }

namespace carview {
namespace paint {
uint32_t version();  // part of every car file's key: a new paint makes the files again
bool painted();      // built with the paint port
// Colours B's materials from the game's files (with the paint port) and gives the renderer what an .ncar has no room for
// in SIDECAR, a materials file: "looks" (one rule a material, by number: clearcoat, flake, glass, ...) and "lights".
// False with WHY: the paint failed; B is as it was built and SIDECAR still has the lights.
bool apply(carbuild::Source& game, const std::wstring& gameFolder, const std::string& line, const carbuild::Car& car, ncar::Builder& b, std::string* sidecar, std::string* why);
void close();  // the texture stores are let go (after the builds, like carbuild's archives)
void setDataFolder(const std::wstring& folder);  // where sticker_layouts.bin is (carview::Setup::dataFolder); before the first apply()
}  // namespace paint
}  // namespace carview
