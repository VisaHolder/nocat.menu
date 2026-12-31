// The skybase: the barber's and tattooist's corner as pieces of the room. Included by ported_skybase_room.inl before model() and plan(): it only needs Model.
#include "ported_skybase_looks_data.inl"
constexpr int kLooksFrom = 960;
static_assert(kLooksFrom + kLooksParts <= 1000);
const Model& looksModel(int part) {
    static const std::vector<Model> all = [] { std::vector<Model> v; for (const LooksThing& t : kLooksThings) v.push_back({t.model, game::vec(t.lo[0], t.lo[1], t.lo[2]), game::vec(t.hi[0], t.hi[1], t.hi[2])}); return v; }();
    return all[size_t(part - kLooksFrom)];
}
void looksPlan();
