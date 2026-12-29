// carbuild.h: a saved car (a line of vehicles_saved.ini) from the player's own game files into an ncar::Builder: the body,
// the parts on it, the wheels as they stand. C++17, Windows, one thread, no exceptions out, no state kept outside Source.
//
//   carbuild::Source game;  std::string why;
//   if (game.open(L"C:/Games/Grand Theft Auto VI/game", nullptr, &why)) {
//       ncar::Builder b; carbuild::Car car;
//       if (carbuild::build(game, line, &b, &car, &why)) {
//           // paint b.materials by car.surfaces, then
//           b.save(path, ncar::keyOf(line, game.size(), game.stamp()));
//       }
//   }
//
// Rules and layouts: vehmeta.h (parts), carmodel.h (models), carwheels.h (wheels). Code from vicerpf is MIT (LICENSE-vicerpf.txt).
#pragma once
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <new>
#include "carmodel.h"
#include "carwheels.h"
#include "ncar.h"
#include "rpf9.h"
#include "vehmeta.h"

namespace carbuild {
using carmodel::Placement;
using vehmeta::Hash;
using vehmeta::joaat;
using Slots = std::vector<std::pair<Hash, Hash>>;  // a slot and the part in it, 0 for none
// Which part of a slot shows when the saved line lists several. GetIt: as the menu's Get It builds the car (the slot
// table, then every listed part it lacks; the last one listed of a slot wins). Garage: the slot table's alone, as a car
// the game stored in a garage comes back.
enum class Order { GetIt, Garage };

enum class Kind { Body, Part, Rim, Tyre, Disc, Caliper, RimLight };  // RimLight: a lit ring round the brake (rim lights, tyre lights)
struct Placed {  // one model on the car; an ncar::Part's tag is its number in Car::placed
    Kind kind = Kind::Part;
    Hash part = 0, slot = 0;
    uint64_t model = 0, archive = 0;  // the entry that was drawn, and the archive under levels.rpf that holds it
    std::string bone;                 // what it hangs on
    Placement place;                  // in the body's space
    uint32_t triangles = 0;
    bool full = true;                 // the most detailed model was found
};
struct Surface {  // what paint needs of one of the Builder's materials (the same number in both lists)
    Hash part = 0, shader = 0;
    int shaderNumber = -1;
    int zone = -1;  // the paint zone (the records 6225734F list them), -1 when the model gives none
    int tint = -1;  // a lamp's colour; on a tyre (99AD6FC9) 1 the tread, 0 the walls (stream 26 byte 1 is 128 on the tread)
    std::vector<carmodel::Texture> textures;
    std::vector<carmodel::Param> params;  // the shader's float parameters (FF11711D: a lamp's glow colour ...); find one with param()
    const carmodel::Param* param(uint32_t name) const { for (const auto& p : params) if (p.name == name) return &p; return nullptr; }
};
struct Car {
    std::string name, vehicle;
    std::vector<Hash> parts;  // what is fitted, one part a slot
    std::vector<Placed> placed;
    std::vector<Surface> surfaces;
    std::vector<carwheels::Wheel> wheels;
    Placement stand;                  // the body over the ground; already in the Builder's vertices
    std::vector<std::string> hidden;  // the body's bones that aren't drawn, because a part takes their place
    uint32_t hiddenTriangles = 0, triangles = 0;
    // Where light can come from, for the paint and the renderer: every lit model at a wheel (the rim lights, drawn as a
    // model too), and the body's underglow bones (neon_f, neon_b, neon_l, neon_r), whether an underglow part is on or not.
    struct Light { Kind kind; Hash part; std::string bone; Placement place; };
    std::vector<Light> lights;
    // The light sources a fitted part puts on the car with no model of its own (LED and halogen bulbs, slot DBA01671; also
    // underglow kits, bed and bar lamps): the part's DA592D57 feature names light groups (865400AA) of fittings, each a bone,
    // a light archetype (a small drawable, veh_proxy_headlight for bulbs) and the light in it (066532DD). The light's colour
    // is not in the vehicle metadata nor in the archetype; `name` is the light's name when it is known (its joaat is the
    // id: "led_cool_white_low", "halogen_warm_high" ...), else null, and the paint goes by the part's name. `placed`: the
    // bone was found (on the body or on a part's model), and `place` is where it is in the Builder's space.
    struct Lamp { Hash part = 0, group = 0, bone = 0, light = 0; uint64_t archetype = 0; const char* name = nullptr; std::string boneName; Placement place; bool placed = false; };
    std::vector<Lamp> lamps;
    std::vector<std::string> notes;   // what couldn't be drawn; the car is good without it
    // A wrap's UVs (the model's vertex stream 30), one pair for each of the Builder's vertices, as ncar::Vertex::uv holds them
    // (half floats); a vertex whose mesh has no stream 30 gets its own UVs. For a material whose paint is a wrap, put
    // these in place of the vertices' uv (paint.py does: TEXCOORD_0 from stream 30 on the wrapped zones).
    std::vector<std::array<uint16_t, 2>> wrapUvs;
    // The sticker area of each of the Builder's vertices: byte 0 of the model's vertex stream 24 (window and body stickers
    // are placed by it), 0 where the mesh has no such stream. rawmap.py stream_bytes(g, prim, 24, 0) is the same for paint.py.
    std::vector<uint8_t> areas;
    // The glass's sticker atlas (the model's vertex stream 31), one pair of half floats for each of the Builder's vertices as
    // wrapUvs (0 where a mesh has none): windscreen u 0-0.5 / v 0-0.25, rear window u 0.5-1 / v 0-0.25, small v the top; a
    // layout with 4D763AA5 = 4 is centred at (0.5 - u, 0.5 - v) of it, (w / 100) x (h / 100) big (paint/atlasstickers.py).
    std::vector<std::array<uint16_t, 2>> atlasUvs;
    // The paint shader's second UV set (the model's vertex stream 29: one unwrap of the whole body, u -1..1, v 0..1), one pair
    // of half floats for each of the Builder's vertices as wrapUvs (0 where a mesh has none). paint/wear.py lays its rust on it.
    std::vector<std::array<uint16_t, 2>> grimeUvs;
};

// ---- The game's files ----
class Source {
public:
    // `kept`: the rpf9::Where of a run before, to find the keys faster; may be null.
    bool open(const std::wstring& gameFolder, const rpf9::Where* kept, std::string* why) noexcept try {
        const std::wstring g = gameFolder + L"/";
        if (!exe.load(g + L"game_scarlett_master.exe", kept)) { *why = exe.why; return false; }
        const auto file = std::make_shared<rpf9::File>(g + L"levels.rpf");
        fileSize = file->size; fileStamp = file->stamp;
        if (!levels.open(exe, file)) { *why = "levels.rpf: " + levels.why; return false; }
        rpf9::Archive packs;
        if (!packs.open(exe, std::make_shared<rpf9::File>(g + L"packs.rpf"))) { *why = "packs.rpf: " + packs.why; return false; }
        if (!packs.nested(exe, rpf9::name64("packs/base/data/vehicles/vehicle_metadata"), &metadata)) { *why = "vehicle_metadata.rpf: " + metadata.why; return false; }
        return readMeta("common_vehicle", &common, why);
    } catch (const std::exception&) { return false; }

    const rpf9::Where& where() const { return exe.w; }  // to keep for the next run
    uint64_t size() const { return fileSize; }          // for ncar::keyOf: a game update makes new files
    uint64_t stamp() const { return fileStamp; }

    // The metadata every car shares.
    const vehmeta::Pso* shared() const { return &common; }
    // Every car's own parts, 26 MB: read once, when a car wears a part of another one. Null when it doesn't read.
    const vehmeta::Pso* everyCar() {
        if (!othersTried) { othersTried = true; std::string why; if (!readMeta("lights_and_vehicleinfo", &others, &why)) others = {}; }
        return others.empty() ? nullptr : &others;
    }
    bool readMeta(const std::string& entry, vehmeta::Pso* out, std::string* why) {
        const rpf9::Entry* e = metadata.find(rpf9::name64(entry));
        rpf9::Bytes b;
        if (!e || !metadata.read(exe, *e, &b)) { *why = "no " + entry + ".zmt in the game's vehicle metadata"; return false; }
        return out->parse(std::move(b), why);
    }

    struct Found { std::shared_ptr<carmodel::Model> model; uint64_t name = 0, archive = 0; bool full = false; };
    // The model of that name in its most detailed form. Parts name the plain one; its detailed twin is <name>_hi. The
    // plain one holds its own name ("rim_race_003.#dr", "sultan.#ft"), taken when its hash is the entry's, so no list of
    // names is needed. Without it, the plain one is drawn.
    Found model(uint64_t name) {
        const rpf9::Archive* a = nullptr; uint64_t archive = 0;
        const rpf9::Entry* plain = locate(name, &a, &archive);
        rpf9::Bytes b;
        if (!plain || !a->read(exe, *plain, &b)) return {};
        auto m = std::make_shared<carmodel::Model>();
        const bool read = carmodel::read(b, plain->virt, plain->type == kFragment, m.get());
        std::string own = ownName(b, plain->name);
        if (own.empty() && read)  // else its root bone, which is called as the model (as assemble.py's modelname)
            for (const carmodel::Bone& bone : m->bones) if (rpf9::name64(bone.name) == plain->name) { own = bone.name; break; }
        if (!own.empty())
            if (const rpf9::Entry* full = a->find(rpf9::name64(own + "_hi")); full && full->type == plain->type) {
                rpf9::Bytes h; auto hm = std::make_shared<carmodel::Model>();
                if (a->read(exe, *full, &h) && carmodel::read(h, full->virt, full->type == kFragment, hm.get())) return {std::move(hm), full->name, archive, true};
            }
        if (read) return {std::move(m), plain->name, archive, false};
        return {};
    }

private:
    static constexpr uint8_t kFragment = 3;  // a .zft: a model with physics
    struct Opened { uint64_t name; std::unique_ptr<rpf9::Archive> archive; };  // null: it couldn't be opened
    rpf9::Exe exe;
    rpf9::Archive levels, metadata;
    vehmeta::Pso common, others;
    bool othersTried = false;
    uint64_t fileSize = 0, fileStamp = 0;
    std::vector<Opened> opened;

    // The name a model's bytes give themselves: a string "<name>.#<two letters>" whose hash is the entry's.
    static std::string ownName(const rpf9::Bytes& b, uint64_t hash) {
        auto namely = [](uint8_t c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '+'; };
        for (size_t i = 1; i + 1 < b.size(); ++i) {
            if (b[i] != '.' || b[i + 1] != '#') continue;
            size_t from = i; while (from > 0 && i - from < 96 && namely(b[from - 1])) --from;
            if (from < i) { std::string s(b.begin() + from, b.begin() + i); if (rpf9::name64(s) == hash) return s; }
        }
        return {};
    }
    // Looks in the archives that are open already, then opens the vehicles' others one by one.
    const rpf9::Entry* locate(uint64_t name, const rpf9::Archive** archive, uint64_t* archiveName) {
        static const char* const kinds[] = {
            "wheels", "mods_common", "no_category", "cars_sport", "cars_sedan", "cars_muscle", "cars_coupe", "cars_super", "cars_suv", "cars_pickup", "cars_classic", "cars_compact",
            "cars_convertible", "cars_custom", "cars_electric", "cars_hyper", "cars_luxury", "cars_off-road", "cars_sport-classic", "motorbikes", "vans", "trucks", "bus", "police",
            "ambulance", "fire", "coastguard", "security", "military", "quads", "utility", "industrial", "construction", "farm", "trailers", "trains", "flyers",
            "bicycles-scooters-mobility", "boats_fishing", "boats_misc", "boats_sail", "boats_small", "boats_speed", "boats_sports", "boats_swamp", "boats_tour", "boats_util-transport", "boats_yachts"};
        for (size_t i = 0;; ++i) {
            if (i == opened.size()) {
                if (i == sizeof kinds / sizeof *kinds) return nullptr;
                Opened o{rpf9::name64(std::string("levels/americas/vehicles/vehicles_") + kinds[i]), std::make_unique<rpf9::Archive>()};
                if (!levels.nested(exe, o.name, o.archive.get())) o.archive.reset();
                opened.push_back(std::move(o));
            }
            const Opened& o = opened[i];
            if (!o.archive) continue;
            if (const rpf9::Entry* e = o.archive->find(name)) { *archive = o.archive.get(); *archiveName = o.name; return e; }
        }
    }
};

// ---- A saved line ----
struct Saved { std::string name, vehicle; Slots slots; std::vector<Hash> parts; };
// "[slot.N=]name|model|key|kit|preset|dirt|slot:part,...|part,..."
inline bool parse(const std::string& line, Saved* out, std::string* why) {
    size_t from = 0;
    if (!line.compare(0, 5, "slot.")) if (const size_t e = line.find('='); e != std::string::npos) from = e + 1;
    std::vector<std::string> f(1);
    for (size_t i = from; i < line.size(); ++i) if (line[i] == '|') f.emplace_back(); else if (line[i] != '\r' && line[i] != '\n') f.back() += line[i];
    if (f.size() < 8 || f[1].empty()) { *why = "not a saved vehicle"; return false; }
    *out = {}; out->name = f[0]; out->vehicle = f[1];
    auto number = [](const char** p, Hash* v) { char* e = nullptr; *v = Hash(strtoul(*p, &e, 16)); const bool ok = e != *p; *p = e; return ok; };
    Hash slot = 0, part = 0;
    for (const char* p = f[6].c_str(); number(&p, &slot) && *p == ':' && number(&++p, &part); p += *p == ',') out->slots.push_back({slot, part});
    for (const char* p = f[7].c_str(); number(&p, &part); p += *p == ',') if (part) out->parts.push_back(part);
    return true;
}

namespace detail {
inline std::string hex(uint64_t v) { char s[20]; snprintf(s, sizeof s, v >> 32 ? "%016llX" : "%08llX", (unsigned long long)v); return s; }

// A shader the game never draws: plain boxes and planes with no textures or values, filling a truck bed to its rim (the
// "tonneau" we drew on the Bobcat 500, Picador, Caracara) and a boat's hull (the Squalo's black bottom). 27 of the 134
// cars of nocat's rare shots have it; none of the game's pictures shows it.
constexpr uint32_t kNeverDrawn = 0xFC34F08B;
// Puts models into the Builder, cut by paint zone.
class Writer {
public:
    // How a model goes in: `drop` marks bones whose triangles are left out, `move` has a move for each bone, and `shape`
    // changes a point (of a mesh, its number) before it is placed. All may be null.
    struct How { const std::vector<char>* drop = nullptr; const std::vector<Placement>* move = nullptr; std::function<void(const carmodel::Mesh&, size_t, double*)> shape; };

    Writer(ncar::Builder* to, Car* c) : b(to), car(c) {}
    uint32_t add(const carmodel::Model& m, Placed placed, const How& how) {  // the number of triangles left out
        const Placement at = car->stand * placed.place;
        const uint32_t tag = uint32_t(car->placed.size()); uint32_t dropped = 0;
        const bool mirrored = at.determinant() < 0;
        for (const carmodel::Mesh& q : m.meshes) {
            if (q.shader >= 0 && m.shaders[q.shader].name == kNeverDrawn) continue;
            std::vector<float> points, normals; place(q, at, how, &points, &normals);
            const bool tyre = q.shader >= 0 && m.shaders[q.shader].name == carmodel::kTyreShader;
            std::map<int, std::vector<uint32_t>> cut;  // the triangles of each zone and lamp colour
            for (size_t t = 0; t + 3 <= q.indices.size(); t += 3) {
                const uint32_t x = q.indices[t], y = q.indices[t + 1], z = q.indices[t + 2];
                if (how.drop && gone(q, x, *how.drop) + gone(q, y, *how.drop) + gone(q, z, *how.drop) >= 2) { ++dropped; continue; }
                const int zone = q.zones.empty() ? -1 : middle(q.zones[x], q.zones[y], q.zones[z]), tv = q.tints.empty() ? -1 : middle(q.tints[x], q.tints[y], q.tints[z]);
                const int tint = tyre ? int(tv == 128) : tv < 0 ? -1 : tv / 4;  // a lamp's colour; a tyre's 1 on the tread, 0 on the walls
                auto& to = cut[(zone + 1) << 8 | (tint + 1)];
                to.push_back(x); to.push_back(mirrored ? z : y); to.push_back(mirrored ? y : z);  // a mirror turns the faces inside out; this turns them back
                ++placed.triangles;
            }
            for (const auto& c : cut) {
                const uint32_t mat = material(placed, m, q.shader, (c.first >> 8) - 1, (c.first & 255) - 1);
                const size_t first = b->vertices.size();
                b->add(points.data(), normals.empty() ? nullptr : normals.data(), q.uvs.empty() ? nullptr : q.uvs.data(), c.second.data(), c.second.size(), mat, tag);
                car->wrapUvs.resize(first); car->areas.resize(first); car->atlasUvs.resize(first); car->grimeUvs.resize(first);  // one of each a vertex of the Builder's, always
                const bool wrap = q.wrapUvs.size() == 2 * q.vertices(), area = q.areas.size() == q.vertices(), atlas = q.atlasUvs.size() == 2 * q.vertices(), grime = q.grimeUvs.size() == 2 * q.vertices();
                if (wrap || area || atlas || grime) {  // the order ncar::Builder::add lays the vertices out in: first use, degenerate triangles skipped, 65,534 a part
                    std::vector<uint32_t> order; const std::vector<uint32_t>& idx = c.second;
                    for (size_t at = 0; at + 3 <= idx.size();) {
                        std::unordered_map<uint32_t, uint16_t> seen; size_t used = 0;
                        for (; at + 3 <= idx.size() && used <= 65533; at += 3) {
                            const uint32_t a = idx[at], e = idx[at + 1], f = idx[at + 2]; if (a == e || e == f || a == f) continue;
                            for (uint32_t v : {a, e, f}) if (seen.try_emplace(v, uint16_t(used)).second) { order.push_back(v); ++used; }
                        }
                        if (!used) break;
                    }
                    if (order.size() == b->vertices.size() - first) {
                        if (wrap) for (uint32_t v : order) car->wrapUvs.push_back({ncar::half(q.wrapUvs[2 * v]), ncar::half(q.wrapUvs[2 * v + 1])});
                        if (area) for (uint32_t v : order) car->areas.push_back(q.areas[v]);
                        if (atlas) for (uint32_t v : order) car->atlasUvs.push_back({ncar::half(q.atlasUvs[2 * v]), ncar::half(q.atlasUvs[2 * v + 1])});
                        if (grime) for (uint32_t v : order) car->grimeUvs.push_back({ncar::half(q.grimeUvs[2 * v]), ncar::half(q.grimeUvs[2 * v + 1])});
                    }
                }
                for (size_t v = car->wrapUvs.size(); v < b->vertices.size(); ++v) car->wrapUvs.push_back({b->vertices[v].uv[0], b->vertices[v].uv[1]});
                car->areas.resize(b->vertices.size(), 0); car->atlasUvs.resize(b->vertices.size(), {0, 0}); car->grimeUvs.resize(b->vertices.size(), {0, 0});
            }
        }
        car->triangles += placed.triangles; car->placed.push_back(std::move(placed));
        return dropped;
    }

private:
    ncar::Builder* b; Car* car; std::unordered_map<std::string, uint32_t> known;

    static int middle(int a, int b, int c) { return (std::max)((std::min)(a, b), (std::min)((std::max)(a, b), c)); }  // what two corners of a triangle share
    static int gone(const carmodel::Mesh& q, size_t v, const std::vector<char>& drop) { const int bone = q.mainBone(v); return bone >= 0 && drop[bone]; }
    static void place(const carmodel::Mesh& q, const Placement& at, const How& how, std::vector<float>* points, std::vector<float>* normals) {
        const size_t n = q.vertices(); points->resize(3 * n); normals->resize(q.normals.size());
        double turn[3][3]; at.inverse3(turn, true);
        for (size_t v = 0; v < n; ++v) {
            double p[3], nn[3] = {0, 1, 0}, o[3];
            for (int k = 0; k < 3; ++k) { p[k] = q.positions[3 * v + k]; if (!q.normals.empty()) nn[k] = q.normals[3 * v + k]; }
            if (how.shape) how.shape(q, v, p);
            if (how.move && q.influences) blend(q, v, *how.move, p, nn);
            at.apply(p, o); for (int k = 0; k < 3; ++k) (*points)[3 * v + k] = float(o[k]);
            if (q.normals.empty()) continue;
            double r[3], l = 0; for (int k = 0; k < 3; ++k) { r[k] = turn[k][0] * nn[0] + turn[k][1] * nn[1] + turn[k][2] * nn[2]; l += r[k] * r[k]; }
            l = l > 0 ? 1 / std::sqrt(l) : 0; for (int k = 0; k < 3; ++k) (*normals)[3 * v + k] = float(r[k] * l);
        }
    }
    static void blend(const carmodel::Mesh& q, size_t v, const std::vector<Placement>& move, double p[3], double normal[3]) {
        double sum = 0, moved[3] = {}, turned[3] = {}, o[3];
        for (int k = 0; k < q.influences; ++k) {
            const double w = q.weights[v * q.influences + k]; if (w <= 0) continue;
            const Placement& t = move[q.joints[v * q.influences + k]]; t.apply(p, o); sum += w;
            for (int i = 0; i < 3; ++i) { moved[i] += w * o[i]; turned[i] += w * (t.m[i][0] * normal[0] + t.m[i][1] * normal[1] + t.m[i][2] * normal[2]); }
        }
        if (sum > 0) for (int i = 0; i < 3; ++i) { p[i] = moved[i] / sum; normal[i] = turned[i] / sum; }
    }
    // One material for each part's model, shader, zone and lamp colour: "<shader>.s<number>.z<zone>[.t<colour>]".
    uint32_t material(const Placed& placed, const carmodel::Model& m, int shader, int zone, int tint) {
        const Hash hash = shader >= 0 ? m.shaders[shader].name : 0;
        char name[64]; snprintf(name, sizeof name, tint < 0 ? "%08X.s%d.z%d" : "%08X.s%d.z%d.t%d", hash, shader, zone, tint);
        const auto [i, fresh] = known.try_emplace(hex(placed.model) + '/' + hex(placed.part) + '/' + name, uint32_t(b->materials.size()));
        if (fresh) {
            ncar::Material q = ncar::Builder::material(name); q.flags = 4;
            Surface s; s.part = placed.part; s.shader = hash; s.shaderNumber = shader; s.zone = zone; s.tint = tint;
            if (shader >= 0) { q.colorHash = m.shaders[shader].diffuse; s.textures = m.shaders[shader].textures; s.params = m.shaders[shader].params; }
            b->materials.push_back(q); car->surfaces.push_back(std::move(s));
        }
        return i->second;
    }
};

// A part that goes on wheels, and which of a wheel's models it is, told by a record of its own kind. Rim lights hang on
// the caliper's bone and carry the caliper's record, so those two are told apart by their slot; a drum brake in the
// disc's slot has no record of its own. Rear-only parts (rear rims CD3C05E8, rear tyres CDAD26D9, rear discs EE557CC2,
// rear calipers C98DBEA6) carry Priority 1 and so win over the all-round part at the rear (see `better`).
struct WheelPart { const vehmeta::Fitted* part; Kind kind; uint32_t priority; };
inline bool wheelPart(const vehmeta::Fitted& f, WheelPart* out) {
    if (f.attach.empty() || f.elements.empty()) return false;
    const bool caliperSlot = f.slot == 0xE2F7859B || f.slot == 0xC98DBEA6 || f.slot == 0x98B9B49A, lightSlot = f.slot == 0x439FDDAC || f.slot == 0x2BA6699F;
    for (const vehmeta::Record& q : f.features) {
        Kind k;
        if (q.kind == vehmeta::kRimSet) k = Kind::Rim; else if (q.kind == vehmeta::kTyreSet) k = Kind::Tyre; else if (q.kind == vehmeta::kDiscSet) k = Kind::Disc;
        else if (q.kind == vehmeta::kCaliperSet && caliperSlot) k = Kind::Caliper; else if (q.kind == vehmeta::kCaliperSet && lightSlot) k = Kind::RimLight; else continue;
        *out = {&f, k, q.u32(vehmeta::mPriority)}; return true;
    }
    if (f.slot == 0x814A6407 || f.slot == 0xEE557CC2) { *out = {&f, Kind::Disc, 0}; return true; }
    return false;
}

class Assembler {
public:
    Hash recipeName = 0;  // buildRecipe: the recipe of that name (of the car's file, else of the every-car file)
    Assembler(Source& g, ncar::Builder* b, Car* c, std::string* w) : game(g), car(c), why(w), writer(b, c) {}
    // `recipe` -1: the parts given, with the slots they are in; else the car's factory version of that number.
    bool run(const std::vector<Hash>& listed, const Slots& slots, int recipe, Order order) {
        if (!game.readMeta(car->vehicle + "/vehicleinfo", &own, why)) return false;
        catalog = {&own, game.shared(), nullptr};
        const std::vector<Hash> parts = recipe >= 0 ? factory(recipe) : onePerSlot(listed, slots, order);
        if (parts.empty()) { *why = recipe >= 0 ? "no factory build of " + car->vehicle : "no parts in the saved line"; return false; }
        fitted = vehmeta::resolve(catalog, parts);
        for (const auto& f : fitted) car->parts.push_back(f.part);
        if (!placeBody()) return false;
        placeBolted(); placeWheels(); findLamps();
        return true;
    }

private:
    Source& game; Car* car; std::string* why; Writer writer;
    vehmeta::Pso own; vehmeta::Catalog catalog; std::vector<vehmeta::Fitted> fitted;
    const vehmeta::Fitted* chassis = nullptr; const vehmeta::Element* bodyElement = nullptr; Source::Found body; carwheels::Stance stance;

    void note(const vehmeta::Fitted& f, const std::string& what) { car->notes.push_back("part " + hex(f.part) + ": " + what); }

    // A recipe names the car it is for by the car's own name, or by the model name its info record gives (EC41BD9C:
    // blazer4's recipes say 01AE51FC). Without one of those: the recipes that name no car, else all of the car's file.
    std::vector<Hash> factory(int recipe) {
        if (recipeName) {
            vehmeta::Record r = own.find(recipeName, vehmeta::kRecipe);
            if (!r) if (const vehmeta::Pso* e = game.everyCar()) { catalog.others = e; r = e->find(recipeName, vehmeta::kRecipe); }
            if (!r) return {};
            for (Hash h : r.hashes(vehmeta::mRecipeParts)) if (!catalog.find(h)) { catalog.others = game.everyCar(); break; }
            return catalog.partsOf(r);
        }
        const Hash name = joaat(car->vehicle.c_str()); Hash model = 0;
        for (const vehmeta::Record& q : own.all(vehmeta::kInfo)) { model = q.u32(vehmeta::mInfoModel); break; }
        const std::vector<vehmeta::Record> all = own.all(vehmeta::kRecipe); std::vector<vehmeta::Record> mine, none;
        for (const vehmeta::Record& r : all) { const Hash c = r.u32(vehmeta::mRecipeCar); if (c && (c == name || c == model)) mine.push_back(r); else if (!c) none.push_back(r); }
        const std::vector<vehmeta::Record>& from = !mine.empty() ? mine : !none.empty() ? none : all;
        if (recipe < 0 || size_t(recipe) >= from.size()) return {};
        const vehmeta::Record& r = from[size_t(recipe)];  // a part only the every-car file holds (ambulance2 5006D97D): load it
        for (Hash h : r.hashes(vehmeta::mRecipeParts)) if (!catalog.find(h)) { catalog.others = game.everyCar(); break; }
        return catalog.partsOf(r);
    }
    // One part a slot, in the slot table's order, then the listed parts of slots the table doesn't fill (a police light
    // bar). With GetIt, a listed part takes its slot's place in the table, the last one listed of a slot winning.
    std::vector<Hash> onePerSlot(const std::vector<Hash>& listed, const Slots& slots, Order order) {
        for (Hash h : listed) if (!catalog.find(h, vehmeta::kPart)) { catalog.others = game.everyCar(); break; }
        auto slotOf = [&](Hash h) { const vehmeta::Record r = catalog.find(h, vehmeta::kPart); return r ? r.u32(vehmeta::mSlot) : 0; };
        Slots table = slots; std::unordered_map<Hash, Hash> last;
        // a shop item that is a bundle (tyres, seats, tints, bodywork: part records among its features) puts each of those parts
        // in its own slot, in its place (4 deep); the item itself fills none ("Atomic Sport Tires" 080A35DE: Tyre Track 2, Tyre
        // Preset 32 ..., as the game's log lists them). assemble.py does the same.
        std::vector<Hash> open; std::function<void(Hash, int)> put = [&](Hash h, int depth) {
            std::vector<Hash> sub; if (const vehmeta::Record r = catalog.find(h, vehmeta::kPart)) for (const auto& q : catalog.features(r)) if (q.kind == vehmeta::kPart) sub.push_back(q.name());
            if (sub.empty() || depth >= 4) { open.push_back(h); return; }
            for (Hash x : sub) put(x, depth + 1);
        };
        if (order == Order::GetIt) for (Hash h : listed) put(h, 0);
        const std::vector<Hash>& listedOpen = order == Order::GetIt ? open : listed;
        if (order == Order::GetIt) { for (Hash h : listedOpen) last[slotOf(h)] = h; for (auto& s : table) if (last.count(s.first)) s.second = last[s.first]; }
        std::unordered_map<Hash, Hash> filled; for (const auto& s : table) filled[s.first] = s.second;
        std::vector<Hash> out; std::unordered_set<Hash> have;
        for (const auto& s : table) if (s.second && have.insert(s.second).second) out.push_back(s.second);
        for (Hash h : listedOpen) if (!have.count(h) && !filled[slotOf(h)] && catalog.find(h, vehmeta::kPart)) { have.insert(h); out.push_back(h); }
        return out;
    }

    // What the parts say about sizes and height. The height parts carry no number: it is their place among their slot's.
    void readStance() {
        for (const vehmeta::Record& q : own.all(vehmeta::kInfo)) {
            stance.rimFront = q.f32(0x933301BE); stance.rimRear = q.f32(0x76706238); stance.rimMiddle = q.f32(0x3D6B297A);
            if (const double d = q.f32(0x0BA84E74); d > 0) stance.discPart = d;
            break;
        }
        auto place = [&](const vehmeta::Fitted& f) {
            int n = 0;
            for (const vehmeta::Record& q : game.shared()->all(vehmeta::kPart)) if (q.u32(vehmeta::mSlot) == f.slot) { if (q.name() == f.part) return n; ++n; }
            return -1;
        };
        for (const vehmeta::Fitted& f : fitted) {
            for (const vehmeta::Record& q : f.features) if (q.kind == vehmeta::kSize) stance.sizes.push_back(q);
            if (f.slot == 0x5DABD1FE) stance.lowerFront = carwheels::heightSteps(place(f));
            else if (f.slot == 0xD2BA6A19) stance.lowerRear = carwheels::heightSteps(place(f));
            else if (f.slot == 0xE6DE018F) stance.tuneLower = carwheels::tuneMetres(place(f));
        }
    }

    // The body is the model that hangs on no bone and is called as the car, else the chassis' own.
    bool placeBody() {
        const uint64_t name = rpf9::name64(car->vehicle);
        for (const bool byName : {true, false}) for (const auto& f : fitted) for (const auto& e : f.elements)
            if (!bodyElement && !e.bone && (byName ? e.model == name : f.slot == joaat("chassis"))) { chassis = &f; bodyElement = &e; }
        if (!bodyElement) { *why = "no body among the parts of " + car->vehicle; return false; }
        body = game.model(bodyElement->model);
        if (!body.model) { *why = "the body's model didn't read: " + hex(bodyElement->model); return false; }
        const carmodel::Model& m = *body.model;

        std::vector<char> hidden(m.bones.size());
        for (const auto& f : fitted) {
            for (const auto& e : f.elements) for (Hash h : e.hides) if (const int i = m.bone(h); i >= 0) hidden[i] = 1;
            for (Hash h : f.hides) if (const int i = m.bone(h); i >= 0) hidden[i] = 1;  // the part's own hides ("No Windshield")
        }
        for (size_t i = 0; i < hidden.size(); ++i) {  // a bone's children go with it
            if (const int p = m.bones[i].parent; p >= 0 && hidden[p]) hidden[i] = 1;
            if (hidden[i]) car->hidden.push_back(m.bones[i].name);
        }
        readStance();
        car->wheels = carwheels::place(m, stance); car->stand = carwheels::stand(car->wheels);
        const std::vector<Placement> follow = carwheels::follow(m, car->wheels);
        Placed p; p.kind = Kind::Body; p.part = chassis->part; p.slot = chassis->slot; p.model = body.name; p.archive = body.archive; p.full = body.full;
        car->hiddenTriangles = writer.add(m, p, {&hidden, &follow, nullptr});
        for (const char* glow : {"neon_f", "neon_b", "neon_l", "neon_r"}) if (const int i = m.bone(joaat(glow)); i >= 0) car->lights.push_back({Kind::Body, chassis->part, glow, car->stand * m.bones[i].place});
        return true;
    }

    // Each at a bone of the body, or of a part that is on already.
    struct Hanger { std::shared_ptr<carmodel::Model> model; Placement place; Hash part; };
    std::vector<Hanger> hangers;  // the body, then each bolted model, where it is in the body's space
    void placeBolted() {
        struct Waiting { const vehmeta::Fitted* part; const vehmeta::Element* element; };
        hangers = {{body.model, {}, chassis->part}}; std::vector<Waiting> waiting;
        for (const auto& f : fitted) for (const auto& e : f.elements) if (&e != bodyElement && e.bone) waiting.push_back({&f, &e});
        for (bool more = true; more;) {
            more = false; std::vector<Waiting> rest;
            for (const Waiting& q : waiting) {
                size_t on = 0; int bone = -1;
                for (; on < hangers.size(); ++on) if ((bone = hangers[on].model->bone(q.element->bone)) >= 0) break;
                if (bone < 0) { rest.push_back(q); continue; }
                const Source::Found m = game.model(q.element->model);
                if (!m.model) { note(*q.part, "no model " + hex(q.element->model)); continue; }
                const carmodel::Bone& at = hangers[on].model->bones[bone];
                Placed p; p.part = q.part->part; p.slot = q.part->slot; p.model = m.name; p.archive = m.archive; p.full = m.full; p.bone = at.name; p.place = hangers[on].place * at.place;
                // a part's hides (165ED3CD, and its models' own) take bones of the bolted models too, not only the body's: the
                // Thrax's "No Rear Bumper" (08A7A089, 8D48FD33, E95F8B96) names bones of its rear bumper model (pics-update R-1)
                std::vector<char> drop(m.model->bones.size()); bool any = false;
                for (const auto& g : fitted) {
                    for (Hash h : g.hides) if (const int i = m.model->bone(h); i >= 0) drop[i] = any = 1;
                    for (const auto& e : g.elements) if (&e != q.element) for (Hash h : e.hides) if (const int i = m.model->bone(h); i >= 0) drop[i] = any = 1;
                }
                for (size_t i = 0; i < drop.size(); ++i) if (const int pa = m.model->bones[i].parent; pa >= 0 && drop[pa]) drop[i] = 1;
                hangers.push_back({m.model, p.place, q.part->part}); writer.add(*m.model, std::move(p), {any ? &drop : nullptr}); more = true;
            }
            waiting.swap(rest);
        }
        for (const Waiting& q : waiting) note(*q.part, "its bone " + hex(q.element->bone) + " is on no model");
    }

    // Of the parts of a kind that go on a wheel: the one with the highest priority (a rear one over one for all four),
    // then the one for the fewest wheels, then the later one.
    static bool better(const WheelPart& a, const WheelPart& b) { return a.priority != b.priority ? a.priority > b.priority : a.part->attach.size() <= b.part->attach.size(); }

    void placeWheels() {
        std::vector<WheelPart> onWheels; std::unordered_map<uint64_t, Source::Found> models;
        for (const auto& f : fitted) {
            WheelPart q;
            if (wheelPart(f, &q)) onWheels.push_back(q);
            else if (&f != chassis && !f.attach.empty() && !f.elements.empty() && !f.elements[0].bone) note(f, "not drawn, it goes on the wheels in a way that isn't known");
        }
        for (const carwheels::Wheel& wheel : car->wheels) {
            double rimScale = 0;  // the rim's, for its tyre
            for (const Kind kind : {Kind::Rim, Kind::Tyre, Kind::Disc, Kind::Caliper, Kind::RimLight}) {
                const bool brake = kind == Kind::Disc || kind == Kind::Caliper || kind == Kind::RimLight;  // a rim light is modelled like a caliper, round the disc
                const std::string boneName = (kind == Kind::Disc ? "brakedisc_" : kind == Kind::Caliper || kind == Kind::RimLight ? "caliper_" : "wheel_") + wheel.corner;
                const Hash bone = joaat(boneName.c_str());
                const WheelPart* best = nullptr; const vehmeta::Attach* at = nullptr;
                for (const WheelPart& q : onWheels) if (q.kind == kind) for (const vehmeta::Attach& a : q.part->attach) if (a.bone == bone && (!best || better(q, *best))) { best = &q; at = &a; }
                if (!best) continue;
                const auto [found, fresh] = models.try_emplace(best->part->elements[0].model);
                if (fresh) { found->second = game.model(found->first); if (!found->second.model) note(*best->part, "no model " + hex(found->first)); }
                const Source::Found& m = found->second; const double half = m.model ? m.model->halfHeight() : 0;
                if (half <= 0) continue;

                double across = (kind == Kind::Tyre ? wheel.tyreRadius : wheel.rimRadius) / half, along = 2 * (kind == Kind::Tyre ? wheel.width : wheel.rimWidth), bead = 1;
                if (kind == Kind::Rim) rimScale = across;
                if (kind == Kind::Tyre && rimScale > 0) bead = rimScale / across;   // the tyre's inner edge sits on the rim
                if (brake) across = along = 2 * stance.discPart * wheel.rimRadius;  // the caliper is modelled round the disc
                // A right wheel's model faces out by being mirrored, unless its record turns it there. A tyre never is mirrored.
                const bool mirror = kind != Kind::Tyre && !at->left && !(at->turned && at->angle != 0);
                Placed p; p.kind = kind; p.part = best->part->part; p.slot = best->part->slot; p.model = m.name; p.archive = m.archive; p.full = m.full; p.bone = boneName;
                p.place = wheel.hub * (brake ? wheel.brakes : Placement{}) * turnOf(*at) * carmodel::scaled(mirror ? -along : along, across, across);
                Writer::How how; const double slide = kind == Kind::Rim && along > 0 ? -wheel.rimOffset / along : 0;
                if (bead != 1 || slide != 0) how.shape = wheelShape(*m.model, bead, slide);
                if (kind == Kind::RimLight) car->lights.push_back({kind, p.part, p.bone, car->stand * p.place});
                writer.add(*m.model, std::move(p), how);
            }
        }
    }
    // Light names whose joaat is a light id (found by hashing names; the files hold only the ids).
    static const char* lightName(Hash id) {
        static const char* const known[] = {"halogen_low", "halogen_high", "halogen_warm_low", "halogen_warm_high", "halogen_warm_white_low", "halogen_warm_white_high",
                                            "led_white_low", "led_white_high", "led_cool_white_low", "led_cool_white_high"};
        for (const char* n : known) if (joaat(n) == id) return n;
        return nullptr;
    }
    // Every fitted part's light fittings but the body's own (its lamps are its lamp materials). A bone is looked for on the
    // part's own models first, then on the body, then on any model on the car.
    void findLamps() {
        for (const auto& f : fitted) {
            if (&f == chassis) continue;
            for (const vehmeta::Record& q : f.features) {
                if (q.kind != vehmeta::kLights) continue;
                for (Hash g : q.hashes(vehmeta::mLightGroups)) {
                    vehmeta::Record r = catalog.find(g, vehmeta::kLightGroup);
                    if (!r && !catalog.others) if ((catalog.others = game.everyCar())) r = catalog.find(g, vehmeta::kLightGroup);
                    for (const vehmeta::Record& x : r.records(vehmeta::mFittings, vehmeta::kFitting)) {
                        Car::Lamp l; l.part = f.part; l.group = g; l.bone = x.u32(vehmeta::mBone); l.light = x.u32(vehmeta::mLight); l.archetype = x.u64(vehmeta::mArchetype); l.name = lightName(l.light);
                        for (int pass = 0; pass < 3 && !l.placed; ++pass)
                            for (const Hanger& h : hangers) {
                                if ((pass == 0 && h.part != f.part) || (pass == 1 && &h != &hangers[0])) continue;
                                if (const int i = h.model->bone(l.bone); i >= 0) { l.boneName = h.model->bones[i].name; l.place = car->stand * h.place * h.model->bones[i].place; l.placed = true; break; }
                            }
                        car->lamps.push_back(std::move(l));
                    }
                }
            }
        }
    }
    static Placement turnOf(const vehmeta::Attach& a) {  // the game's axis to glTF's
        const double l = std::sqrt(double(a.axis[0]) * a.axis[0] + double(a.axis[1]) * a.axis[1] + double(a.axis[2]) * a.axis[2]);
        return a.angle != 0 && l > 0 ? carmodel::turnedAbout(a.axis[0] / l, a.axis[2] / l, -a.axis[1] / l, a.angle) : Placement{};
    }
    // The tyre's two sidewall bones follow the rim's size and not the tyre's; the rim's face slides along the axle.
    static std::function<void(const carmodel::Mesh&, size_t, double*)> wheelShape(const carmodel::Model& m, double bead, double slide) {
        const int in = m.bone(joaat("tyre_profile_inside_lf")), out = m.bone(joaat("tyre_profile_outside_lf")), face = m.bone(joaat("rim_offset_mover_lf"));
        return [=](const carmodel::Mesh& mesh, size_t v, double* p) {
            double sum = 0, wall = 0, slides = 0;
            for (int k = 0; k < mesh.influences; ++k) {
                const double w = mesh.weights[v * mesh.influences + k]; const int j = mesh.joints[v * mesh.influences + k];
                sum += w; if (j == in || j == out) wall += w; if (j == face) slides += w;
            }
            if (sum <= 0) return;
            const double f = 1 + wall / sum * (bead - 1); p[0] += slides / sum * slide; p[1] *= f; p[2] *= f;
        };
    }
};

inline bool guarded(Source& game, const std::vector<Hash>& parts, const Slots& slots, int recipe, Order order, ncar::Builder* b, Car* car, std::string* why, Hash recipeName = 0) noexcept try {
    Assembler a(game, b, car, why); a.recipeName = recipeName;
    if (!a.run(parts, slots, recipe, order)) return false;
    if (b->parts.empty()) { *why = "nothing to draw"; return false; }
    return true;
} catch (const std::exception&) { return false; }
}  // namespace detail

// Builds a saved car. False, with one reason, when it can't be; what only one part lacks is in car->notes.
inline bool build(Source& game, const std::string& line, ncar::Builder* b, Car* car, std::string* why, Order order = Order::GetIt) noexcept try {
    *why = "out of memory";
    Saved s; if (!parse(line, &s, why)) return false;
    car->name = s.name; car->vehicle = s.vehicle;
    return detail::guarded(game, s.parts, s.slots, -1, order, b, car, why);
} catch (const std::exception&) { return false; }
// Builds a car as the factory does, its `recipe`-th version (the first is 0).
// Builds a car from its factory recipe of that name (a preset's hash, as the game's vehicle presets name them).
inline bool buildRecipe(Source& game, const std::string& vehicle, Hash recipe, ncar::Builder* b, Car* car, std::string* why) noexcept try {
    *why = "out of memory"; car->name = car->vehicle = vehicle;
    return detail::guarded(game, {}, {}, 0, Order::GetIt, b, car, why, recipe);
} catch (const std::exception&) { return false; }
inline bool buildStock(Source& game, const std::string& vehicle, int recipe, ncar::Builder* b, Car* car, std::string* why) noexcept try {
    *why = "out of memory"; car->name = car->vehicle = vehicle;
    return detail::guarded(game, {}, {}, recipe, Order::GetIt, b, car, why);
} catch (const std::exception&) { return false; }
}  // namespace carbuild
