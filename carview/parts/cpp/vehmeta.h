// vehmeta.h: the game's vehicle metadata (vehicleinfo.zmt, common_vehicle.zmt, lights_and_vehicleinfo.zmt) read from
// its bytes, and which parts of a car put which models where. C++17, no library, no Windows.
// The file layout follows vicerpf 0.9.6 docs/FORMAT.md and src/vehicle.rs (MIT, LICENSE-vicerpf.txt); the rules for
// bones, hidden pieces and tags were found in the data (render/parts).
//
// Interface (kept stable; the paint port uses it):
//   Pso p; p.parse(bytes, &why)             a decoded .zmt (rpf9::Archive::read of the entry); false + why when it isn't one
//   p.find(nameHash, kind=0) -> Record      a record by the joaat in its member `name` (the first of that name and kind)
//   p.all(kind) -> vector<Record>           every record of a structure, in file order
//   Record r: r.kind, r.name(), r.u32(m), r.u64(m), r.f32(m), r.flag(m), r.get<T>(m, offset), r.hashes(m) (an array of
//             names), r.records(m, kindOfItems) (an array of structures), r.inner(m, kind) (a structure inside).
//             Every read is bounds-checked: a member the record lacks, or bytes out of the file, read as 0 / empty.
//   Catalog c{own, common, others}          looks in the car's file, then the shared one, then every car's (may be null)
//   c.find(), c.features(part), c.partsOf(recipe), resolve(c, parts) -> vector<Fitted>
//   joaat("name"), kinds k... (structures) and members m... (below).
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace vehmeta {
using Hash = uint32_t;

// The game's 32-bit name hash (Jenkins one-at-a-time, lower case). joaatWith gives the hash of a longer name from a
// shorter one's without knowing the name (every step of the last mixing can be undone).
constexpr Hash joaatOpen(const char* s, Hash h = 0) {
    for (; *s; ++s) { h += uint8_t(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s); h += h << 10; h ^= h >> 6; }
    return h;
}
constexpr Hash joaatClose(Hash h) { h += h << 3; h ^= h >> 11; return h + (h << 15); }
constexpr Hash joaat(const char* s) { return joaatClose(joaatOpen(s)); }
// The hash of <name><tail>, from the hash of <name>: every step of the last mixing can be undone.
constexpr Hash joaatWith(Hash name, const char* tail) {
    Hash h = name * 0x3FFF8001u;       // undoes h += h << 15
    h ^= h >> 11 ^ h >> 22;            // undoes h ^= h >> 11
    h *= 0x38E38E39u;                  // undoes h += h << 3
    return joaatClose(joaatOpen(tail, h));
}
static_assert(joaatWith(joaat("sultan"), "_hi") == joaat("sultan_hi"), "joaatWith");

// Kinds of record, by the low 32 bits of the structure's name.
enum : Hash {
    kPart = 0x0CAEF606, kElement = 0x77F2B89E, kSet = 0xF5E9D7DF, kSwap = 0x6191DDC2, kCase = 0xDEADE5A9, kTag = 0xB21FA2E2,
    kAttach = 0xCFFA35BD, kSpot = 0x73F23C6B, kSize = 0x9A172293, kInfo = 0xE59AA857, kRecipe = 0x51019114,
    kRimSet = 0xE627DBCC, kTyreSet = 0x6662B100, kDiscSet = 0xD234F049, kCaliperSet = 0x837524BB,
    kLights = 0xDA592D57, kLightGroup = 0x865400AA, kFitting = 0xBA860A07, kHide = 0x165ED3CD
};
// Members, by the joaat of their name.
enum : Hash {
    mName = 0xE6E17F14, mSlot = 0x37A6F9EF, mElements = 0x7E5D1612, mFeatures = 0x61E1E572,
    mBone = 0x079BABA7, mHides = 0x2B490AB7, mModel = 0x8605BF0E,
    mSetItems = 0xBF340AAB,
    mSwapBase = 0x89F7B2C6, mSwapCases = 0x99773916, mCaseTag = 0x3FFE5FBC, mCaseTag2 = 0x295C3278, mCaseElement = 0x58994E97,
    mTag = 0xC3AFD061, mPriority = 0x1470EDC0,
    mSpot = 0xA8F2CFB7, mSpotBone = 0xCA4BA271, mSpotTurn = 0xAEC34EAC, mTurned = 0x54603423, mFlags = 0x67D26872,
    mRecipeCar = 0xFB1F80FF, mRecipeParts = 0xE89B8540, mInfoModel = 0xEC41BD9C,
    mLightGroups = 0xDD466DFE, mFittings = 0x804FDCA7, mArchetype = 0xEA42CB63, mLight = 0x066532DD
};

class Pso;
// One record of a file. Reading a member it doesn't have gives 0 or nothing.
struct Record {
    const Pso* file = nullptr; Hash kind = 0; size_t at = 0;
    explicit operator bool() const { return file != nullptr; }
    uint32_t u32(Hash member) const { return get<uint32_t>(member); }
    uint64_t u64(Hash member) const { return get<uint64_t>(member); }
    float f32(Hash member) const { return get<float>(member); }
    bool flag(Hash member) const { return get<uint8_t>(member) != 0; }
    Hash name() const { return u32(mName); }
    std::vector<Hash> hashes(Hash member) const;                       // an array of names
    std::vector<Record> records(Hash member, Hash kindOfItems) const;  // an array of structures
    Record inner(Hash member, Hash kindOfIt) const;                    // a structure inside this one
    template <class T> T get(Hash member, size_t offset = 0) const;
};

// A PSO resource: structures that describe their own members, and regions that hold records of one structure each.
class Pso {
public:
    bool parse(std::vector<uint8_t> bytes, std::string* why) {
        d = std::move(bytes); kinds.clear(); regions.clear(); named.clear();
        auto fail = [&](const char* w) { *why = w; return false; };
        if (d.size() < 0x50 || memcmp(&d[0x10], "0DRP", 4)) return fail("vehicle metadata of a form that isn't known");
        size_t schemas = 0, table = 0; const size_t kindCount = num<uint16_t>(0x48), regionCount = num<uint16_t>(0x4C);
        if (!pointer(0x28, &schemas) || !pointer(0x38, &table) || !inside(schemas, 32 * kindCount) || !inside(table, 16 * regionCount)) return fail("vehicle metadata cut short");
        for (size_t i = 0; i < kindCount; ++i) {
            const size_t s = schemas + 32 * i, n = num<uint16_t>(s + 30); size_t m = 0; Kind k; k.size = num<uint32_t>(s + 24);
            if (n && (!pointer(s + 16, &m) || !inside(m, 16 * n))) return fail("vehicle metadata: a structure cut short");
            for (size_t j = 0; j < n; ++j) if (const uint32_t at = num<uint32_t>(m + 16 * j + 4); at < k.size) k.members.push_back({num<uint32_t>(m + 16 * j), at});
            kinds[num<uint32_t>(s)] = std::move(k);
        }
        for (size_t i = 0; i < regionCount; ++i) {
            Region r{num<uint32_t>(table + 16 * i), 0, num<uint32_t>(table + 16 * i + 4)};
            if (r.size && (!pointer(table + 16 * i + 8, &r.at) || !inside(r.at, r.size))) return fail("vehicle metadata: a region cut short");
            regions.push_back(r);
        }
        for (const Region& r : regions) {
            const auto k = kinds.find(r.kind); if (k == kinds.end() || !k->second.size) continue;
            const size_t name = k->second.offset(mName); if (name == kNone || name + 4 > k->second.size) continue;
            for (size_t at = r.at; at + k->second.size <= r.at + r.size; at += k->second.size) named.push_back({num<uint32_t>(at + name), r.kind, uint32_t(at)});
        }
        std::stable_sort(named.begin(), named.end(), [](const Named& a, const Named& b) { return a.name != b.name ? a.name < b.name : a.kind < b.kind; });
        return true;
    }
    // The record of that name, the first when there are several. `kind` 0: of any structure.
    Record find(Hash name, Hash kind = 0) const {
        const auto i = std::lower_bound(named.begin(), named.end(), std::make_pair(name, kind), [](const Named& a, const std::pair<Hash, Hash>& b) { return a.name != b.first ? a.name < b.first : a.kind < b.second; });
        return i != named.end() && i->name == name && (!kind || i->kind == kind) ? Record{this, i->kind, i->at} : Record{};
    }
    std::vector<Record> all(Hash kind) const {
        std::vector<Record> out; const auto k = kinds.find(kind); if (k == kinds.end() || !k->second.size) return out;
        for (const Region& r : regions) if (r.kind == kind) for (size_t at = r.at; at + k->second.size <= r.at + r.size; at += k->second.size) out.push_back({this, kind, at});
        return out;
    }
    bool empty() const { return d.empty(); }

private:
    friend struct Record;
    static constexpr size_t kNone = ~size_t(0);
    struct Kind {
        size_t size = 0; std::vector<std::pair<Hash, uint32_t>> members;
        size_t offset(Hash m) const { for (const auto& q : members) if (q.first == m) return q.second; return kNone; }
    };
    struct Region { Hash kind; size_t at, size; };
    struct Named { Hash name, kind; uint32_t at; };
    std::vector<uint8_t> d; std::unordered_map<Hash, Kind> kinds; std::vector<Region> regions; std::vector<Named> named;

    bool inside(size_t at, size_t n) const { return at <= d.size() && n <= d.size() - at; }
    template <class T> T num(size_t at) const { T v{}; if (inside(at, sizeof v)) memcpy(&v, &d[at], sizeof v); return v; }
    bool pointer(size_t at, size_t* out) const { const uint64_t p = num<uint64_t>(at) - 0x50000000ull; *out = size_t(p); return p < d.size(); }
    // Where a member lies, when all `n` bytes from `offset` in it are inside its record.
    size_t member(const Record& r, Hash m, size_t n) const {
        const auto k = kinds.find(r.kind); const size_t o = k == kinds.end() ? kNone : k->second.offset(m);
        return o == kNone || o + n > k->second.size ? kNone : r.at + o;
    }
    // An array member: a count, and a reference (the region's number from 1 in the low 20 bits, the place in it from bit 20).
    bool array(const Record& r, Hash m, size_t itemSize, size_t* at, size_t* count) const {
        const size_t o = member(r, m, 16); if (o == kNone) return false;
        const uint32_t n = num<uint32_t>(o); const uint64_t ref = num<uint64_t>(o + 8); const size_t which = size_t(ref & 0xFFFFF), in = size_t(ref >> 20);
        if (!n || n > 1u << 16 || !which || which > regions.size()) return false;
        const Region& g = regions[which - 1]; if (in > g.size || n * itemSize > g.size - in) return false;
        *at = g.at + in; *count = n; return true;
    }
};

template <class T> T Record::get(Hash m, size_t offset) const {
    if (!file) return T{};
    const size_t o = file->member(*this, m, offset + sizeof(T)); return o == Pso::kNone ? T{} : file->num<T>(o + offset);
}
inline std::vector<Hash> Record::hashes(Hash m) const {
    std::vector<Hash> out; size_t at = 0, n = 0;
    if (file && file->array(*this, m, 4, &at, &n)) for (size_t i = 0; i < n; ++i) out.push_back(file->num<uint32_t>(at + 4 * i));
    return out;
}
inline std::vector<Record> Record::records(Hash m, Hash k) const {
    std::vector<Record> out; if (!file) return out;
    const auto s = file->kinds.find(k); size_t at = 0, n = 0;
    if (s != file->kinds.end() && s->second.size && file->array(*this, m, s->second.size, &at, &n)) for (size_t i = 0; i < n; ++i) out.push_back({file, k, at + s->second.size * i});
    return out;
}
inline Record Record::inner(Hash m, Hash k) const {
    if (!file) return {};
    const auto s = file->kinds.find(k); const size_t o = s == file->kinds.end() ? Pso::kNone : file->member(*this, m, s->second.size);
    return o == Pso::kNone ? Record{} : Record{file, k, o};
}

// What the files say together: the car's own file first, then the one all cars share, then (when it is loaded) the one
// that holds every car's parts, which only a part taken from another car needs.
struct Catalog {
    const Pso* own = nullptr; const Pso* common = nullptr; const Pso* others = nullptr;
    Record find(Hash name, Hash kind = 0) const {
        for (const Pso* p : {own, common, others}) if (p) if (const Record r = p->find(name, kind)) return r;
        return {};
    }
    // The features of a part, with the sets among them opened, each once, in order.
    std::vector<Record> features(const Record& part) const { std::vector<Record> out; std::unordered_set<Hash> seen; open(part.hashes(mFeatures), 0, &seen, &out); return out; }
    // The parts of a factory recipe, with its sets opened.
    std::vector<Hash> partsOf(const Record& recipe) const { std::vector<Hash> out; std::unordered_set<Hash> seen; openParts(recipe.hashes(mRecipeParts), 0, &seen, &out); return out; }
private:
    void open(const std::vector<Hash>& names, int depth, std::unordered_set<Hash>* seen, std::vector<Record>* out) const {
        for (Hash h : names) if (seen->insert(h).second) if (const Record r = find(h)) { if (r.kind != kSet) out->push_back(r); else if (depth < 8) open(r.hashes(mSetItems), depth + 1, seen, out); }
    }
    void openParts(const std::vector<Hash>& names, int depth, std::unordered_set<Hash>* seen, std::vector<Hash>* out) const {
        for (Hash h : names) if (seen->insert(h).second) { if (find(h, kPart)) out->push_back(h); else if (const Record r = find(h, kSet); r && depth < 8) openParts(r.hashes(mSetItems), depth + 1, seen, out); }
    }
};

struct Element { uint64_t model = 0; Hash bone = 0; std::vector<Hash> hides; };                                  // a model, the bone it bolts to (0: none), the bones it takes the place of
struct Attach { Hash bone = 0; float axis[3] = {0, 0, 1}, angle = 0; bool left = false, turned = false; };         // a wheel's model at one of its bones, in the game's axes
struct Fitted { Hash part = 0, slot = 0; std::vector<Element> elements; std::vector<Attach> attach; std::vector<Record> features; std::vector<Hash> hides; };  // hides: the part's own (feature 165ED3CD), body bones taken away with no model

// The parts as they show on the car: which of their models are on (a part can hold several and pick by the tags the other
// parts give), and where each goes. A name without a record is left out.
inline std::vector<Fitted> resolve(const Catalog& c, const std::vector<Hash>& parts) {
    std::vector<Fitted> out; std::vector<Record> records; std::unordered_set<Hash> tags;
    for (Hash h : parts) if (const Record r = c.find(h, kPart)) {
        Fitted f; f.part = h; f.slot = r.u32(mSlot); f.features = c.features(r);
        for (const Record& q : f.features) if (q.kind == kTag) tags.insert(q.u32(mTag));
        out.push_back(std::move(f)); records.push_back(r);
    }
    for (size_t i = 0; i < out.size(); ++i) {
        Fitted& f = out[i]; std::unordered_set<Hash> optional, keep; std::unordered_map<Hash, Hash> swap; std::vector<Hash> names;
        for (const Record& q : f.features) {
            if (q.kind == kSwap) {
                int best = -1; Hash pick = 0; const Hash base = q.u32(mSwapBase);
                for (const Record& k : q.records(mSwapCases, kCase)) {  // the case that asks for the most tags wins, a later one over an earlier
                    const Hash e = k.u32(mCaseElement), a = k.u32(mCaseTag), b = k.u32(mCaseTag2); if (e) optional.insert(e);
                    if ((!a || tags.count(a)) && (!b || tags.count(b))) if (const int asked = (a != 0) + (b != 0); asked >= best) { best = asked; pick = e; }
                }
                if (best >= 0) { if (base) swap[base] = pick; else if (pick) names.push_back(pick); }
                else if (base) keep.insert(base);  // no case fits: the base stays (Medium Lightbar 0F25024D: its base is its first case too)
            } else if (q.kind == kHide) {
                for (Hash h : q.hashes(mHides)) f.hides.push_back(h);
            } else if (q.kind == kAttach) {
                const Record s = q.inner(mSpot, kSpot); Attach a; a.bone = s.u32(mSpotBone);
                for (int k = 0; k < 3; ++k) a.axis[k] = s.get<float>(mSpotTurn, 4 * k);
                a.angle = s.get<float>(mSpotTurn, 12); a.left = q.get<uint8_t>(mFlags) & 1; a.turned = q.flag(mTurned);
                if (a.bone) f.attach.push_back(a);
            }
        }
        for (Hash e : keep) optional.erase(e);
        std::vector<Hash> on; for (Hash e : records[i].hashes(mElements)) if (!optional.count(e)) on.push_back(swap.count(e) ? swap[e] : e);
        on.insert(on.end(), names.begin(), names.end());
        std::unordered_set<Hash> seen;
        for (Hash e : on) if (e && seen.insert(e).second) if (const Record q = c.find(e, kElement)) f.elements.push_back({q.u64(mModel), q.u32(mBone), q.hashes(mHides)});
    }
    return out;
}
}  // namespace vehmeta
