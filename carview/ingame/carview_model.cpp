// carview_model.cpp: the renderer's loadCarModel, taught to read our .ncar files too. Our own code.
// The renderer's car_model.cpp is compiled here unchanged, its loadCarModel renamed, so its materials-file rules (apply,
// matches) work on a .ncar's materials as on a .glb's. A path that ends in .ncar is read here; anything else goes to it.
// Needs -I to render\renderer\src (car_model.cpp, car_model.h) and render\loading (ncar.h).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define loadCarModel loadCarModelGlb
#include "car_model.cpp"
#undef loadCarModel
#include "ncar.h"
namespace {
// The metal-rough picture's own UV transform, for a renderer that has one (CarMaterial::uvTransformMR); nothing for one that doesn't.
template <class M> auto setMetalRoughUv(M& m, size_t k, float v, int) -> decltype(m.uvTransformMR[0] = v, void()) { m.uvTransformMR[k] = v; }
template <class M> void setMetalRoughUv(M&, size_t, float, long) {}
template <class M> auto setNormalUv(M& m, size_t k, float v, int) -> decltype(m.uvTransformN[0] = v, void()) { m.uvTransformN[k] = v; }
template <class M> void setNormalUv(M&, size_t, float, long) {}
}  // namespace

namespace {
// carview_paint's metal-rough and glow pictures: true loads them (the wrap's ring mask, print finish and lamp glow, as turntable.exe and
// paint.py's .glb have them); false leaves them out as an earlier build did (no map: the factors alone). One switch until the
// measurement against the game's photos decides.
constexpr bool kPaintMaps = true;
std::wstring widen(const std::string& s) {  // UTF-8
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), &w[0], n);
    return w;
}
bool endsWith(const std::string& s, const char* tail) { const size_t n = strlen(tail); return s.size() >= n && _stricmp(s.c_str() + s.size() - n, tail) == 0; }

bool readSettings(const std::string& path, Json* out) {  // a materials file; a missing one is an empty one
    std::ifstream f(path, std::ios::binary); if (!f) return false;
    std::stringstream ss; ss << f.rdbuf(); const std::string s = ss.str();
    JsonReader reader{s}; *out = reader.value();
    return reader.ok && out->kind == Json::Object;
}
// MATERIALSPATH (the menu's rules for every car), then a <name>.materials.json beside the file (the paint pipeline's,
// by hand), then the car's own <file>.json (carview_paint: "looks" one a material by number, and "lights")
bool loadNcar(const std::string& path, const std::string& materialsPath, CarModel& out, std::string& error) {
    out = CarModel();
    std::vector<Json> all(3);
    if (!materialsPath.empty() && !readSettings(materialsPath, &all[0])) { error = "materials file can't be read: " + materialsPath; return false; }
    readSettings(path.substr(0, path.size() - 5) + ".materials.json", &all[1]);
    readSettings(path + ".json", &all[2]);
    auto find = [&](const char* k) { const Json* r = nullptr; for (const Json& j : all) if (const Json* q = j.find(k)) r = q; return r; };
    ncar::Model m;
    if (!ncar::load(widen(path), 0, &m)) { error = "not a car file: " + path; return false; }
    const ncar::Head& h = m.head;

    // materials: the file's own values, then the rules over them
    for (uint32_t i = 0; i < h.materials; ++i) {
        const ncar::Material& q = m.materials[i];
        CarMaterial c; c.name.assign(q.name, strnlen(q.name, sizeof q.name));
        std::copy(q.color, q.color + 4, c.base); std::copy(q.glow, q.glow + 3, c.emissive);
        c.metallic = q.metal; c.roughness = q.rough;
        c.baseMap = q.colorTex; c.normalMap = q.normalTex;
        if (q.flags & 1) c.blend = true;
        if (q.flags & 2) c.alphaCut = 0.5f;
        out.materials.push_back(c);
    }
    // A .ncar's names have no "<part>/" in front (paint's .glb names do): such a rule also counts for the bare name,
    // the first one only, until paint's C++ port colours the file itself.
    for (const Json& settings : all) if (const Json* rules = settings.find("materials")) {
        std::vector<bool> bare(out.materials.size(), false);
        for (const auto& rule : rules->object) for (size_t i = 0; i < out.materials.size(); ++i) {
            CarMaterial& c = out.materials[i];
            const size_t slash = rule.first.rfind('/');
            if (matches(rule.first, c.name)) apply(rule.second, c);
            else if (slash != std::string::npos && c.name.find('/') == std::string::npos && !bare[i] && matches(rule.first.substr(slash + 1), c.name)) apply(rule.second, c), bare[i] = true;
        }
    }

    // one look a material, by its number: what paint found that an .ncar has no room for
    if (const Json* looks = all[2].find("looks")) for (size_t i = 0; i < looks->list.size() && i < out.materials.size(); ++i) {
        if (looks->list[i].kind == Json::Object) apply(looks->list[i], out.materials[i]);
        if (looks->list[i].kind == Json::Object)  // the wrap's own metal-rough picture (carview_paint), when it has one
            if (const Json* t = looks->list[i].find("metalRoughTexture")) {
                CarMaterial& c = out.materials[i];
                c.metalRoughMap = int(t->number);
                if (const Json* f = looks->list[i].find("metalRoughFactors")) if (f->list.size() == 2) { c.metallic = float(f->list[0].number); c.roughness = float(f->list[1].number); }
            }
        if (looks->list[i].kind == Json::Object)  // where a lamp glows (carview_paint: a texture of the file, by number)
            if (const Json* t = looks->list[i].find("emissiveTexture")) out.materials[i].emissiveMap = int(t->number);
        if (looks->list[i].kind == Json::Object) {  // which pictures read the second UV set (1 base, 2 normal, 4 metal-rough, 8 emissive: the wrap's), and the wrap pictures' own repeat
            if (const Json* t = looks->list[i].find("uvSets")) out.materials[i].uvSets = int(t->number);
            if (const Json* t = looks->list[i].find("baseUvTransform")) for (size_t k = 0; k < 4 && k < t->list.size(); ++k) out.materials[i].uvTransform[k] = float(t->list[k].number);
            if (const Json* t = looks->list[i].find("metalRoughUvTransform")) for (size_t k = 0; k < 4 && k < t->list.size(); ++k) setMetalRoughUv(out.materials[i], k, float(t->list[k].number), 0);
        }
        if (looks->list[i].kind == Json::Object)  // scale x, y and offset x, y of every map's UVs (a pattern livery's tile, repeated; the sampler wraps)
            if (const Json* t = looks->list[i].find("uvTransform")) for (size_t k = 0; k < 4 && k < t->list.size(); ++k) { out.materials[i].uvTransform[k] = float(t->list[k].number); setMetalRoughUv(out.materials[i], k, float(t->list[k].number), 0); setNormalUv(out.materials[i], k, float(t->list[k].number), 0); }  // all three pictures alike (MATERIALS.md)
    }

    // the triangles, one list a material, as the .glb loader makes them
    const Json* floor = find("floor");
    const std::string floorName = floor && floor->kind == Json::Text ? floor->text : std::string("Tyre*");
    float lowest = 1e9f;
    std::vector<std::vector<uint32_t>> byMaterial(out.materials.size());
    out.vertices.reserve(h.vertices);
    for (uint32_t i = 0; i < h.parts; ++i) {
        const ncar::Part& p = m.parts[i];
        if (out.materials[p.material].hide) continue;
        const uint32_t first = uint32_t(out.vertices.size());
        const bool onFloor = matches(floorName, out.materials[p.material].name);
        for (uint32_t v = 0; v < p.vertices; ++v) {
            CarVertex c = {}; float uv[2];
            ncar::unpack(p, m.vertices[p.firstVertex + v], c.pos, c.nrm, uv);
            c.uv[0] = uv[0]; c.uv[1] = uv[1];
            const uint16_t* u1 = m.uv1 ? m.uv1 + 2 * size_t(p.firstVertex + v) : nullptr;  // the second set (the wrap's UVs); none: the first again
            c.uv[2] = u1 ? ncar::unhalf(u1[0]) : uv[0]; c.uv[3] = u1 ? ncar::unhalf(u1[1]) : uv[1];
            if (onFloor) lowest = std::min(lowest, c.pos[1]);
            out.vertices.push_back(c);
        }
        auto& list = byMaterial[p.material];
        for (uint32_t k = 0; k < p.indices; ++k) list.push_back(first + m.indices[p.firstIndex + k]);
    }
    for (size_t i = 0; i < byMaterial.size(); ++i) if (!byMaterial[i].empty()) {
        out.parts.push_back({int(i), uint32_t(out.indices.size()), uint32_t(byMaterial[i].size())});
        out.indices.insert(out.indices.end(), byMaterial[i].begin(), byMaterial[i].end());
    }
    if (out.indices.empty()) { error = "no triangles in " + path; return false; }

    // textures: the largest size as RGBA (the renderer makes its own smaller ones); only those a drawn material uses
    out.images.resize(h.textures);
    std::vector<bool> used(h.textures, false);
    for (const CarPart& p : out.parts) { const CarMaterial& c = out.materials[size_t(p.material)]; for (int t : {c.baseMap, c.normalMap, kPaintMaps ? c.metalRoughMap : -1, kPaintMaps ? c.emissiveMap : -1}) if (t >= 0 && t < int(h.textures)) used[size_t(t)] = true; }  // the metal-rough and glow pictures too (carview_paint's: the ring mask and print finish live there), behind kPaintMaps
    for (uint32_t i = 0; i < h.textures; ++i) if (used[i]) {
        CarImage& img = out.images[i];
        img.width = int(m.textures[i].w); img.height = int(m.textures[i].h); img.format = int(m.textures[i].format); img.mips = int(m.textures[i].mips); img.blocks.assign(m.pixels + m.textures[i].offset, m.pixels + m.textures[i].offset + m.textures[i].size);  // as the file has it (BC1/BC3, every size: the renderer uploads them as they are)
        shrink(img);
    }

    // the floor at y = 0, the middle at x = z = 0
    std::fill(out.lo, out.lo + 3, 1e9f); std::fill(out.hi, out.hi + 3, -1e9f);
    for (uint32_t i : out.indices) for (int k = 0; k < 3; ++k) out.lo[k] = std::min(out.lo[k], out.vertices[i].pos[k]), out.hi[k] = std::max(out.hi[k], out.vertices[i].pos[k]);
    float move[3] = {-0.5f * (out.lo[0] + out.hi[0]), -out.lo[1], -0.5f * (out.lo[2] + out.hi[2])};
    if (floor && floor->kind == Json::Number) move[1] = -float(floor->number);
    else if (lowest < 1e9f) move[1] = -lowest;
    if (const Json* p = find("heading")) out.heading = float(p->number);
    for (const Json& settings : all) if (const Json* list = settings.find("lights")) for (const Json& j : list->list) {  // as the .glb loader reads them
        CarLightSource l; float strength = 1, angle = 0, white[3] = {1, 1, 1};
        auto three = [&](const char* k, float* v) { if (const Json* q = j.find(k)) for (size_t i = 0; i < 3 && i < q->list.size(); ++i) v[i] = float(q->list[i].number); };
        three("position", l.pos); three("direction", l.dir); normalise(l.dir);
        std::copy(white, white + 3, l.colour);
        if (const Json* q = j.find("colour") ? j.find("colour") : j.find("color")) readColour(*q, l.colour, 3);
        if (const Json* q = j.find("intensity")) strength = float(q->number);
        if (const Json* q = j.find("radius")) l.radius = std::max(0.05f, float(q->number));
        if (const Json* q = j.find("angle")) angle = float(q->number);
        if (angle > 0) l.cone = std::cos(angle * 3.14159265f / 180);
        for (float& c : l.colour) c *= strength;
        if (const Json* q = j.find("kind")) l.kind = q->text == "bar" ? 1 : q->text == "underglow" ? 2 : q->text == "rim" ? 3 : 0;  // as the .glb loader (car_model.cpp)
        if (l.kind == 2) {  // a tube along the side it is on: most of the car's length, or of its width at the front and back
            const float hx = 0.5f * (out.hi[0] - out.lo[0]), hz = 0.5f * (out.hi[2] - out.lo[2]), cx = 0.5f * (out.hi[0] + out.lo[0]), cz = 0.5f * (out.hi[2] + out.lo[2]);
            if (std::fabs(l.pos[0] - cx) / std::max(hx, 0.1f) > std::fabs(l.pos[2] - cz) / std::max(hz, 0.1f)) l.axis[2] = 0.6f * hz; else l.axis[0] = 0.6f * hx;
        }
        for (int k = 0; k < 3; ++k) l.pos[k] += move[k];
        out.lights.push_back(l);
    }
    while (out.lights.size() > size_t(kMaxCarLights)) {  // too many: the two nearest of one kind and about one colour become one (as car_model.cpp)
        size_t a = 0, b = 1; float best = 1e30f;
        for (size_t i = 0; i < out.lights.size(); ++i) for (size_t k = i + 1; k < out.lights.size(); ++k) {
            const CarLightSource &p = out.lights[i], &q = out.lights[k]; float d = 0, c = 0;
            for (int n = 0; n < 3; ++n) d += (p.pos[n] - q.pos[n]) * (p.pos[n] - q.pos[n]), c += std::fabs(p.colour[n] - q.colour[n]) / std::max(1e-3f, p.colour[n] + q.colour[n]);
            d += (p.kind != q.kind) * 100.f + c * 4;
            if (d < best) best = d, a = i, b = k;
        }
        CarLightSource& p = out.lights[a]; const CarLightSource& q = out.lights[b];
        for (int n = 0; n < 3; ++n) p.pos[n] = 0.5f * (p.pos[n] + q.pos[n]), p.colour[n] = std::max(p.colour[n], q.colour[n]), p.axis[n] = std::max(p.axis[n], q.axis[n]);
        p.radius = std::max(p.radius, q.radius);
        out.lights.erase(out.lights.begin() + long(b));
    }
    std::copy(move, move + 3, out.move);
    for (CarVertex& v : out.vertices) for (int k = 0; k < 3; ++k) v.pos[k] += move[k];
    for (int k = 0; k < 3; ++k) out.lo[k] += move[k], out.hi[k] += move[k];
    return true;
}
}  // namespace

bool loadCarModel(const std::string& path, const std::string& materialsPath, CarModel& out, std::string& error) {
    try {
        return endsWith(path, ".ncar") ? loadNcar(path, materialsPath, out, error) : loadCarModelGlb(path, materialsPath, out, error);
    } catch (const std::exception& e) {  // out of memory, mostly
        error = std::string("the car can't be read: ") + e.what();
        out = CarModel();
        return false;
    }
}
