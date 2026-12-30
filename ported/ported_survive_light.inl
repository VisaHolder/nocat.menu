// Zombie City Survival: where the city's own lamps burn. Included by ported_survive.cpp. Read once behind the loading screen, never changed: the shops and
// the place you begin at go where it's light. The way to a lamp's record is Dark City's (ported_darkcity.cpp); every place in the game's code is checked
// byte by byte first, and without them everything still works, only not by the light.
struct Glow { float x, y, z, weight; };
std::vector<Glow> g_glow;
uint64_t codeAt(uint32_t at, std::initializer_list<int> bytes, int table) {  // at: where; -1 any; table: where in them a distance to a table stands
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    if (!base || getGameVersion() != 1794606036u) return 0;
    NC_TRY {
        const uint8_t* b = reinterpret_cast<const uint8_t*>(base + at);
        int n = 0;
        for (const int want : bytes) { if (want >= 0 && b[n] != want) return 0; ++n; }
        if (!table) return 1;
        int32_t away = 0;
        std::memcpy(&away, b + table, 4);
        return base + at + table + 4 + int64_t(away);
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 0;
}
struct Pool { uint64_t storage; uint32_t stride, capacity, used, reserved; uint64_t pages, freeHead, slots; uint32_t mask, pad; };
template <class T> T readAt(const uint8_t* p) { T v; std::memcpy(&v, p, sizeof v); return v; }
#include "ported_darkcity_names.inl"
bool streetLamp(const uint8_t* e) {
    static const std::vector<uint64_t> keys = [] {
        std::vector<uint64_t> k;
        for (const char* p = kLampNames; *p;) { const size_t n = std::strcspn(p, " "); k.push_back(util::modelKey(std::string(p, n))); p += n + (p[n] == ' '); }
        std::sort(k.begin(), k.end());
        return k;
    }();
    const uint64_t model = readAt<uint64_t>(e + 0x20);
    return model >= 0x10000 && std::binary_search(keys.begin(), keys.end(), readAt<uint64_t>(reinterpret_cast<const uint8_t*>(model) + 0x60));
}
void readLamps() {  // worker fiber, no wait
    g_glow.clear();
    static const uint64_t pools = codeAt(0x7C0ED6, {0x4C, 0x8D, 0x05, -1, -1, -1, -1, 0xC4, 0xE2, 0x68, 0xF7, 0xD1, 0x49, 0x8B, 0x14, 0xD0, 0x48, 0x85, 0xD2, 0x74, 0xE2, 0x4C, 0x8B, 0x42, 0x28, 0x44, 0x8B, 0x52, 0x30}, 3);
    static const uint64_t parts = codeAt(0x509F485, {0x48, 0x8D, 0x15, -1, -1, -1, -1, 0xC4, 0xE2, 0x78, 0xF7, 0xC1, 0x4C, 0x69, 0xC0, 0x38, 0x02, 0x00, 0x00, 0x41, 0x8B, 0x44, 0x10, 0x14, 0x85, 0xC0, 0x74, 0x41, 0x4C, 0x01, 0xC2, 0x44, 0x0F, 0xB6, 0x42, 0x5F, 0x41, 0x81, 0xF8, 0xFF, 0x00, 0x00, 0x00, 0x74, 0x30, 0x81, 0xE1, 0xFF, 0xFF, 0x01, 0x00, 0x4C, 0x8B, 0x4A, 0x20}, 3);
    static const bool same_ = codeAt(0x7C1512, {0x8B, 0x48, 0x14, 0x48, 0x8B, 0x50, 0x18}, 0) && codeAt(0x4E9DBA0, {0xF6, 0x40, 0x27, 0x10, 0x75, 0x06, 0x44, 0x39, 0x40, 0x14, 0x74, 0x0C, 0x48, 0x83, 0xC0, 0x28}, 0);
    if (!pools || !parts || !same_) return util::log("survive: the city's lamps can't be read: the shops go by the streets alone");
    const zplace::Bounds in_ = zplace::bounds();
    int street = 0, dark = 0;
    NC_TRY {
        for (int k = 0; k < 32; ++k) {
            const Pool* p = reinterpret_cast<Pool* const*>(pools)[k];
            const uint8_t* part = reinterpret_cast<const uint8_t*>(parts) + size_t(k) * 0x238;
            const uint32_t wide = readAt<uint32_t>(part + 0x14), slot = part[0x5F];
            if (!p || !wide || wide > 256 || slot == 0xFF || slot >= wide) continue;
            const uint64_t map = readAt<uint64_t>(part + 0x20), made = readAt<uint64_t>(part + 0x30);
            if (map < 0x10000 || made < 0x10000 || p->storage < 0x10000 || p->slots < 0x10000 || p->stride < 0x100 || p->stride > 0x4000 || !p->mask || p->capacity > 0x20000) continue;
            const uint8_t* bin = reinterpret_cast<const uint8_t*>(made) + size_t(slot) * 16;
            const uint64_t first = readAt<uint64_t>(bin), size = readAt<uint64_t>(bin + 8);
            if (first < 0x10000 || size < 0x20 || size > 0x1000) continue;
            const uint32_t* slots = reinterpret_cast<const uint32_t*>(p->slots);
            const uint16_t* which = reinterpret_cast<const uint16_t*>(map);
            for (uint32_t i = 0; i < p->capacity; ++i) {
                if ((slots[i] & p->mask) != p->mask) continue;
                const uint16_t w = which[size_t(i) * wide + slot];
                if (w == 0xFFFF) continue;
                const uint8_t *e = reinterpret_cast<const uint8_t*>(p->storage + uint64_t(i) * p->stride), *mine = reinterpret_cast<const uint8_t*>(first + uint64_t(w) * size);
                const uint32_t many = readAt<uint32_t>(mine + 0x14);
                const uint64_t records = readAt<uint64_t>(mine + 0x18);
                if (!many || many > 64 || records < 0x10000) continue;
                const float x = readAt<float>(e + 0x70) + 32.f * readAt<int16_t>(e + 0x7C), y = readAt<float>(e + 0x74) + 32.f * readAt<int16_t>(e + 0x7E), z = readAt<float>(e + 0x78);
                if (!(x > in_.x0 && x < in_.x1 && y > in_.y0 && y < in_.y1 && z > in_.street - 3.f && z < in_.street + 12.f)) continue;
                int lit = 0;
                for (uint32_t n = 0; n < many; ++n) { const uint8_t s = reinterpret_cast<const uint8_t*>(records)[n * 0x28 + 0x27]; lit += (s & 1) && !(s & 0x14); }
                if (!lit) { ++dark; continue; }
                const bool lamp = streetLamp(e);
                street += lamp;
                if (g_glow.size() < 3000) g_glow.push_back({x, y, z, lamp ? 1.f : 0.35f});
            }
        }
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { util::log("survive: the city's lamps could not be read"); g_glow.clear(); }
    util::log("survive: %zu lights burn in the city, %d of them street lamps; %d are out", g_glow.size(), street, dark);
}
float lightAt(const Vector3& p) {  // about 1 right under a street lamp
    float n = 0;
    for (const Glow& g : g_glow) if (const float d2 = (g.x - p.x) * (g.x - p.x) + (g.y - p.y) * (g.y - p.y); d2 < 1600.f) n += g.weight / (1.f + d2 / 64.f);
    return n;
}
