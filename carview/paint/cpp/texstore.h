// texstore.h: pictures from the player's own GTA VI texture stores (data\ttdb\vehicles\*.ttpf), for car paint. C++17, Windows.
// One thread. Every read is checked; a texture that can't be read gives false and one reason. Nothing is kept but the
// stores' indexes (under 1 MB for the three vehicle stores). Code notices: texstore.cpp.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace texstore {
struct Image { int width = 0, height = 0; std::vector<uint8_t> rgba; };  // R, G, B, A bytes, row-major, straight alpha
struct Info { int width = 0, height = 0, slices = 0, dxgi = 0; };

class Stores {
public:
    Stores(); ~Stores();
    Stores(const Stores&) = delete; Stores& operator=(const Stores&) = delete;
    Stores(Stores&&) noexcept; Stores& operator=(Stores&&) noexcept;
    // Opens the stores of `folder` (the game's data\ttdb\vehicles) of those names; false when none opens.
    bool open(const std::wstring& folder, const std::vector<std::wstring>& names, std::string* why);
    bool info(uint64_t key, Info* out) const;
    // Level 0 of `slice` of the texture, decoded. Formats: BC1, BC3, BC4, BC5, BC7, RGBA8, BGRA8, R8, A8.
    bool decode(uint64_t key, int slice, Image* out, std::string* why) const;
private:
    struct Store; std::vector<std::unique_ptr<Store>> stores;
};
}  // namespace texstore
