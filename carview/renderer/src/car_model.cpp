#include "car_model.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <tuple>
#define CGLTF_IMPLEMENTATION
#include "../third_party/cgltf.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "../third_party/stb_image.h"

namespace {
// ---- just enough JSON for the materials file --------------------------------------------------------------------------------
struct Json {
    enum Kind { Null, Bool, Number, Text, List, Object } kind = Null;
    double number = 0;
    std::string text;
    std::vector<Json> list;
    std::vector<std::pair<std::string, Json>> object;  // in the file's order
    const Json* find(const char* key) const { for (const auto& p : object) if (p.first == key) return &p.second; return nullptr; }
};
struct JsonReader {
    const std::string& s; size_t at = 0; int depth = 0; bool ok = true;
    void space() { while (at < s.size() && isspace(static_cast<unsigned char>(s[at]))) ++at; }
    bool take(char c) { space(); if (at < s.size() && s[at] == c) { ++at; return true; } return false; }
    std::string text() {
        std::string r;
        if (!take('"')) { ok = false; return r; }
        while (at < s.size() && s[at] != '"') { if (s[at] == '\\' && at + 1 < s.size()) ++at; r += s[at++]; }
        if (at >= s.size()) ok = false; else ++at;
        return r;
    }
    Json value() {
        Json j; space();
        if (at >= s.size() || ++depth > 32) { ok = false; return j; }
        if (take('{')) {
            j.kind = Json::Object;
            if (!take('}')) { do { std::string k = text(); if (!take(':')) ok = false; if (!ok) return j; j.object.emplace_back(k, value()); } while (ok && take(',')); if (!take('}')) ok = false; }
        } else if (take('[')) {
            j.kind = Json::List;
            if (!take(']')) { do j.list.push_back(value()); while (ok && take(',')); if (!take(']')) ok = false; }
        } else if (s[at] == '"') { j.kind = Json::Text; j.text = text(); }
        else if (!s.compare(at, 4, "true")) { j.kind = Json::Bool; j.number = 1; at += 4; }
        else if (!s.compare(at, 5, "false")) { j.kind = Json::Bool; at += 5; }
        else if (!s.compare(at, 4, "null")) at += 4;
        else { char* end; j.kind = Json::Number; j.number = strtod(s.c_str() + at, &end); if (end == s.c_str() + at) ok = false; at = size_t(end - s.c_str()); }
        --depth;
        return j;
    }
};
float linear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
void readColour(const Json& j, float* out, int most) {  // "#rrggbb" is sRGB as a colour picker shows it, [r, g, b] is linear
    if (j.kind == Json::Text && j.text.size() >= 7) {
        const unsigned long v = strtoul(j.text.c_str() + 1, nullptr, 16);
        for (int i = 0; i < 3; ++i) out[i] = linear(float((v >> (16 - 8 * i)) & 255) / 255.f);
    } else for (int i = 0; i < most && i < int(j.list.size()); ++i) out[i] = float(j.list[size_t(i)].number);
}
bool matches(const std::string& pattern, const std::string& name) {  // * stands for anything, at the start and the end
    const size_t n = pattern.size();
    if (pattern == "*") return true;
    const bool head = n && pattern[0] == '*', tail = n && pattern[n - 1] == '*';
    const std::string core = pattern.substr(head, n - head - tail);
    if (head && tail) return name.find(core) != std::string::npos;
    if (tail) return !name.compare(0, core.size(), core);
    if (head) return name.size() >= core.size() && !name.compare(name.size() - core.size(), core.size(), core);
    return name == pattern;
}
void apply(const Json& j, CarMaterial& m) {
    auto number = [&](const char* k, float& v) { if (const Json* p = j.find(k)) v = float(p->number); };
    auto flag = [&](const char* k, bool& v) { if (const Json* p = j.find(k)) v = p->number != 0; };
    if (const Json* p = j.find("baseColor")) readColour(*p, m.base, 4);
    if (const Json* p = j.find("emissive")) readColour(*p, m.emissive, 3);
    if (const Json* p = j.find("emissiveStrength")) for (float& e : m.emissive) e *= float(p->number);
    number("opacity", m.base[3]); number("metallic", m.metallic); number("roughness", m.roughness);
    number("clearcoat", m.clearcoat); number("clearcoatRoughness", m.clearcoatRoughness); number("flake", m.flake);
    number("normalScale", m.normalScale); number("alphaCut", m.alphaCut); number("occlusion", m.occlusion);
    flag("glass", m.glass); flag("blend", m.blend); flag("hide", m.hide);
    if (const Json* p = j.find("flipTint")) for (size_t i = 0; i < 3 && i < p->list.size(); ++i) m.flipTint[i] = float(p->list[i].number);
    number("flipPower", m.flipPower);
    if (const Json* p = j.find("uvTransform")) if (p->list.size() == 4) for (int k = 0; k < 4; ++k)  // the materials file's: for every picture of it
        m.uvTransform[k] = m.uvTransformMR[k] = m.uvTransformN[k] = float(p->list[size_t(k)].number);
    if (const Json* p = j.find("flipRamp")) {  // one row of colours, or rows (one for each flipRampPhase)
        const bool rows = !p->list.empty() && p->list[0].kind == Json::List && !p->list[0].list.empty() && p->list[0].list[0].kind != Json::Number;
        m.flipRampRows = 0; m.flipRampCount = 0;
        for (size_t r = 0; r < (rows ? p->list.size() : 1) && r < 4; ++r) {
            const std::vector<Json>& row = rows ? p->list[r].list : p->list; int n = 0;
            for (const Json& c : row) if (n < 8) { float v[4] = {0, 0, 0, 1}; readColour(c, v, 3); std::copy(v, v + 3, m.flipRamp[r][n++]); }
            m.flipRampCount = n; ++m.flipRampRows;
        }
    }
    if (const Json* p = j.find("flipRampPhase")) for (size_t r = 0; r < 4 && r < p->list.size(); ++r) m.flipRampPhase[r] = float(p->list[r].number);
    number("flipStrength", m.flipStrength);
    if (const Json* p = j.find("flipMask")) m.flipMaskFromMetalRough = p->text == "metalRoughR";
    if (const Json* p = j.find("printColor")) { m.print = true; float v[4] = {1, 1, 1, 1}; readColour(*p, v, 3); std::copy(v, v + 3, m.printColour); }
    number("printMetallic", m.printMetallic); number("printRoughness", m.printRoughness); number("printClearcoat", m.printCoat);
    bool plain = false; flag("ignoreBaseTexture", plain); if (plain) m.baseMap = -1;
    if (m.glass || m.base[3] < 1) m.blend = true;
}
CarMaterial fromGltf(const cgltf_material& g, const cgltf_data* d) {
    CarMaterial m; m.name = g.name ? g.name : "";
    auto map = [&](const cgltf_texture_view& v, int bit) {
        if (!v.texture || !v.texture->image) return -1;
        if (v.texcoord == 1) m.uvSets |= bit;
        return int(v.texture->image - d->images);
    };
    if (g.has_pbr_metallic_roughness) {
        const auto& p = g.pbr_metallic_roughness;
        std::copy(p.base_color_factor, p.base_color_factor + 4, m.base);
        m.metallic = p.metallic_factor; m.roughness = p.roughness_factor;
        m.baseMap = map(p.base_color_texture, 1); m.metalRoughMap = map(p.metallic_roughness_texture, 4);
        if (p.base_color_texture.has_transform) { const auto& t = p.base_color_texture.transform; m.uvTransform[0] = t.scale[0]; m.uvTransform[1] = t.scale[1]; m.uvTransform[2] = t.offset[0]; m.uvTransform[3] = t.offset[1]; }
        if (p.metallic_roughness_texture.has_transform) { const auto& t = p.metallic_roughness_texture.transform; m.uvTransformMR[0] = t.scale[0]; m.uvTransformMR[1] = t.scale[1]; m.uvTransformMR[2] = t.offset[0]; m.uvTransformMR[3] = t.offset[1]; }
    }
    m.normalMap = map(g.normal_texture, 2); if (m.normalMap >= 0) m.normalScale = g.normal_texture.scale;
    if (g.normal_texture.has_transform) { const auto& t = g.normal_texture.transform; m.uvTransformN[0] = t.scale[0]; m.uvTransformN[1] = t.scale[1]; m.uvTransformN[2] = t.offset[0]; m.uvTransformN[3] = t.offset[1]; }
    m.emissiveMap = map(g.emissive_texture, 8);
    for (int i = 0; i < 3; ++i) m.emissive[i] = g.emissive_factor[i] * (g.has_emissive_strength ? g.emissive_strength.emissive_strength : 1.f);
    if (g.has_clearcoat) m.clearcoat = g.clearcoat.clearcoat_factor, m.clearcoatRoughness = g.clearcoat.clearcoat_roughness_factor;
    m.blend = g.alpha_mode == cgltf_alpha_mode_blend;
    if (g.alpha_mode == cgltf_alpha_mode_mask) m.alphaCut = g.alpha_cutoff;
    if (g.has_transmission && g.transmission.transmission_factor > 0) m.glass = m.blend = true, m.base[3] = std::min(m.base[3], 1 - g.transmission.transmission_factor);
    return m;
}

bool sameLook(const CarMaterial& a, const CarMaterial& b) {  // all but the name
    auto all = [](const CarMaterial& m) { return std::tie(m.base[0], m.base[1], m.base[2], m.base[3], m.emissive[0], m.emissive[1], m.emissive[2], m.metallic, m.roughness, m.clearcoat, m.clearcoatRoughness, m.flake, m.normalScale, m.alphaCut, m.occlusion,
                                                          m.uvTransform[0], m.uvTransform[1], m.uvTransform[2], m.uvTransform[3], m.uvTransformMR[0], m.uvTransformMR[1], m.uvTransformMR[2], m.uvTransformMR[3], m.uvTransformN[0], m.uvTransformN[1], m.uvTransformN[2], m.uvTransformN[3], m.baseMap, m.normalMap, m.metalRoughMap, m.emissiveMap, m.uvSets, m.blend, m.glass, m.hide, m.flipTint[0], m.flipTint[1], m.flipTint[2], m.flipPower, m.flipRampCount, m.flipStrength, m.flipMaskFromMetalRough, m.print, m.printColour[0], m.printColour[1], m.printColour[2], m.printMetallic, m.printRoughness, m.printCoat); };
    return all(a) == all(b) && !memcmp(a.flipRamp, b.flipRamp, sizeof a.flipRamp) && a.flipRampRows == b.flipRampRows && !memcmp(a.flipRampPhase, b.flipRampPhase, sizeof a.flipRampPhase);
}
void shrink(CarImage& i, int most = 1024) {  // the car is about 1000 pixels long in the window: more than this can't be seen
    if (i.format) {  // block compressed: its largest size goes, the next one is there
        while ((i.width > most || i.height > most) && i.mips > 1) {
            i.blocks.erase(i.blocks.begin(), i.blocks.begin() + std::ptrdiff_t(std::min(i.blocks.size(), blockBytes(i.format, i.width, i.height))));
            i.width = std::max(1, i.width / 2); i.height = std::max(1, i.height / 2); --i.mips;
        }
        return;
    }
    while (i.width > most || i.height > most) {
        const int w = std::max(1, i.width / 2), h = std::max(1, i.height / 2);
        std::vector<uint8_t> half(size_t(w) * size_t(h) * 4);
        auto at = [&](int x, int y, int c) { return int(i.rgba[(size_t(std::min(y, i.height - 1)) * size_t(i.width) + size_t(std::min(x, i.width - 1))) * 4 + size_t(c)]); };
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) for (int c = 0; c < 4; ++c)
            half[(size_t(y) * size_t(w) + size_t(x)) * 4 + size_t(c)] = uint8_t((at(2 * x, 2 * y, c) + at(2 * x + 1, 2 * y, c) + at(2 * x, 2 * y + 1, c) + at(2 * x + 1, 2 * y + 1, c) + 2) / 4);
        i.width = w; i.height = h; i.rgba.swap(half);
    }
}

// ---- geometry -------------------------------------------------------------------------------------------------------------------
using Mat = float[16];  // column by column, as glTF has them
void multiply(const float* a, const float* b, float* out) { for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) { float s = 0; for (int k = 0; k < 4; ++k) s += a[k * 4 + r] * b[c * 4 + k]; out[c * 4 + r] = s; } }
void point(const float* m, const float* p, float* o) { for (int r = 0; r < 3; ++r) o[r] = m[r] * p[0] + m[4 + r] * p[1] + m[8 + r] * p[2] + m[12 + r]; }
float determinant(const float* m) { return m[0] * (m[5] * m[10] - m[9] * m[6]) - m[4] * (m[1] * m[10] - m[9] * m[2]) + m[8] * (m[1] * m[6] - m[5] * m[2]); }
void normalise(float* v) { const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 1e-12f) for (int i = 0; i < 3; ++i) v[i] /= l; }
void direction(const float* m, const float* n, float* o) {  // with the cofactors, so a stretched part keeps right normals
    const float c[9] = {m[5] * m[10] - m[6] * m[9], m[6] * m[8] - m[4] * m[10], m[4] * m[9] - m[5] * m[8], m[2] * m[9] - m[1] * m[10], m[0] * m[10] - m[2] * m[8], m[1] * m[8] - m[0] * m[9], m[1] * m[6] - m[2] * m[5], m[2] * m[4] - m[0] * m[6], m[0] * m[5] - m[1] * m[4]};
    const float s = determinant(m) < 0 ? -1.f : 1.f;
    for (int r = 0; r < 3; ++r) o[r] = s * (c[r] * n[0] + c[3 + r] * n[1] + c[6 + r] * n[2]);
    normalise(o);
}
void addPrimitive(const cgltf_node& node, const cgltf_primitive& p, std::vector<CarVertex>& vertices, std::vector<uint32_t>& indices) {
    const cgltf_accessor *pos = nullptr, *nrm = nullptr, *uv0 = nullptr, *uv1 = nullptr, *joints = nullptr, *weights = nullptr;
    for (size_t i = 0; i < p.attributes_count; ++i) {
        const auto& a = p.attributes[i];
        if (a.type == cgltf_attribute_type_position) pos = a.data;
        else if (a.type == cgltf_attribute_type_normal) nrm = a.data;
        else if (a.type == cgltf_attribute_type_texcoord && a.index == 0) uv0 = a.data;
        else if (a.type == cgltf_attribute_type_texcoord && a.index == 1) uv1 = a.data;
        else if (a.type == cgltf_attribute_type_joints && a.index == 0) joints = a.data;
        else if (a.type == cgltf_attribute_type_weights && a.index == 0) weights = a.data;
    }
    if (!pos || p.type != cgltf_primitive_type_triangles) return;
    Mat world; cgltf_node_transform_world(&node, world);
    std::vector<std::array<float, 16>> bones;
    if (node.skin && joints && weights) {
        bones.resize(node.skin->joints_count);
        for (size_t b = 0; b < bones.size(); ++b) {
            Mat w, inverse = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
            cgltf_node_transform_world(node.skin->joints[b], w);
            if (node.skin->inverse_bind_matrices) cgltf_accessor_read_float(node.skin->inverse_bind_matrices, b, inverse, 16);
            multiply(w, inverse, bones[b].data());
        }
    }
    const uint32_t first = uint32_t(vertices.size());
    for (size_t i = 0; i < pos->count; ++i) {
        CarVertex v = {}; float q[3] = {}, n[3] = {}; Mat mixed;
        cgltf_accessor_read_float(pos, i, q, 3);
        if (nrm) cgltf_accessor_read_float(nrm, i, n, 3);
        if (uv0) cgltf_accessor_read_float(uv0, i, v.uv, 2);
        if (uv1) cgltf_accessor_read_float(uv1, i, v.uv + 2, 2);
        const float* m = world;
        if (!bones.empty()) {
            cgltf_uint j[4] = {}; float w[4] = {}, sum = 0;
            cgltf_accessor_read_uint(joints, i, j, 4); cgltf_accessor_read_float(weights, i, w, 4);
            std::fill(mixed, mixed + 16, 0.f);
            for (int k = 0; k < 4; ++k) if (w[k] > 0 && j[k] < bones.size()) { sum += w[k]; for (int e = 0; e < 16; ++e) mixed[e] += w[k] * bones[j[k]][size_t(e)]; }
            if (sum > 0) { for (float& e : mixed) e /= sum; m = mixed; }
        }
        point(m, q, v.pos); direction(m, n, v.nrm);
        vertices.push_back(v);
    }
    const size_t count = p.indices ? p.indices->count : pos->count, firstIndex = indices.size();
    const bool flipped = bones.empty() && determinant(world) < 0;
    for (size_t t = 0; t + 2 < count; t += 3) {
        uint32_t k[3];
        for (size_t c = 0; c < 3; ++c) k[c] = first + uint32_t(p.indices ? cgltf_accessor_read_index(p.indices, t + c) : t + c);
        if (std::max({k[0], k[1], k[2]}) >= vertices.size()) continue;
        if (flipped) std::swap(k[1], k[2]);
        indices.insert(indices.end(), k, k + 3);
    }
    if (nrm) return;
    std::map<std::array<float, 3>, std::array<float, 3>> sums;  // no normals in the file: smooth ones, shared by vertices in one place
    auto key = [&](uint32_t i) { const float* q = vertices[i].pos; return std::array<float, 3>{q[0], q[1], q[2]}; };
    for (size_t t = firstIndex; t < indices.size(); t += 3) {
        const float *a = vertices[indices[t]].pos, *b = vertices[indices[t + 1]].pos, *c = vertices[indices[t + 2]].pos;
        const float e[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, f[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        const float n[3] = {e[1] * f[2] - e[2] * f[1], e[2] * f[0] - e[0] * f[2], e[0] * f[1] - e[1] * f[0]};
        for (size_t c2 = 0; c2 < 3; ++c2) { auto& s = sums[key(indices[t + c2])]; for (size_t k = 0; k < 3; ++k) s[k] += n[k]; }
    }
    for (uint32_t i = first; i < vertices.size(); ++i) { const auto& s = sums[key(i)]; std::copy(s.begin(), s.end(), vertices[i].nrm); normalise(vertices[i].nrm); }
}
}  // namespace

// At most kTextureMb of pictures on the card (with their mips): past that, normal and metal-rough maps go to 512 first, the
// biggest first, then any picture. Their detail is the least seen at the window's size. For every loader (CarRender::load).
void capTextures(CarModel& out) {
    constexpr double kTextureMb = 50;
    std::vector<int> role(out.images.size(), 0);  // 1 normal or metal-rough
    for (const CarMaterial& m : out.materials) for (int i : {m.normalMap, m.metalRoughMap}) if (i >= 0) role[size_t(i)] = 1;
    auto mb = [&] { double t = 0; for (const CarImage& i : out.images) t += double(i.width) * i.height * (i.format == 71 ? 0.5 : i.format ? 1 : 4) * 4 / 3; return t / 1048576; };
    for (int pass = 0; pass < 4 && mb() > kTextureMb; ++pass)  // to 512 a side (normal and metal-rough first), then to 256
        while (mb() > kTextureMb) {
            const int floor = pass < 2 ? 512 * 512 : 256 * 256;
            int best = -1; for (size_t i = 0; i < out.images.size(); ++i) if ((pass % 2 || role[i]) && out.images[i].width * out.images[i].height > floor && (best < 0 || out.images[i].width * out.images[i].height > out.images[size_t(best)].width * out.images[size_t(best)].height)) best = int(i);
            if (best < 0) break;
            CarImage& im = out.images[size_t(best)]; shrink(im, std::max(im.width, im.height) / 2);
        }
}
bool loadCarModel(const std::string& glbPath, const std::string& materialsPath, CarModel& out, std::string& error) {
    out = CarModel();
    Json settings;
    if (!materialsPath.empty()) {
        std::ifstream f(materialsPath, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); const std::string s = ss.str();
        JsonReader reader{s}; settings = reader.value();
        if (!f || !reader.ok || settings.kind != Json::Object) { error = "materials file can't be read: " + materialsPath; return false; }
    }
    cgltf_options options = {}; cgltf_data* d = nullptr;
    if (cgltf_parse_file(&options, glbPath.c_str(), &d) != cgltf_result_success) { error = "not a glTF file: " + glbPath; return false; }
    std::unique_ptr<cgltf_data, void (*)(cgltf_data*)> keep(d, cgltf_free);
    if (cgltf_load_buffers(&options, d, glbPath.c_str()) != cgltf_result_success || cgltf_validate(d) != cgltf_result_success) { error = "damaged glTF file: " + glbPath; return false; }

    for (size_t i = 0; i < d->materials_count; ++i) out.materials.push_back(fromGltf(d->materials[i], d));
    out.materials.emplace_back();  // for primitives without one
    if (const Json* rules = settings.find("materials"))
        for (const auto& rule : rules->object) for (CarMaterial& m : out.materials) if (matches(rule.first, m.name)) apply(rule.second, m);

    std::vector<size_t> look(out.materials.size());  // materials that look the same are drawn together
    for (size_t i = 0; i < look.size(); ++i) for (look[i] = 0; !sameLook(out.materials[look[i]], out.materials[i]); ++look[i]) {}
    const Json* floor = settings.find("floor");
    float lowest = 1e9f;  // of what `floor` names: the tyres of a car that hangs lower than they do
    std::vector<std::vector<uint32_t>> byMaterial(out.materials.size());
    for (size_t i = 0; i < d->nodes_count; ++i) {
        const cgltf_node& node = d->nodes[i];
        if (node.mesh) for (size_t k = 0; k < node.mesh->primitives_count; ++k) {
            const cgltf_primitive& p = node.mesh->primitives[k];
            const size_t material = p.material ? size_t(p.material - d->materials) : out.materials.size() - 1;
            if (out.materials[material].hide) continue;
            const size_t first = out.vertices.size();
            addPrimitive(node, p, out.vertices, byMaterial[look[material]]);
            if (floor && floor->kind == Json::Text && matches(floor->text, out.materials[material].name)) for (size_t v = first; v < out.vertices.size(); ++v) lowest = std::min(lowest, out.vertices[v].pos[1]);
        }
    }
    for (size_t i = 0; i < byMaterial.size(); ++i) if (!byMaterial[i].empty()) {
        out.parts.push_back({int(i), uint32_t(out.indices.size()), uint32_t(byMaterial[i].size())});
        out.indices.insert(out.indices.end(), byMaterial[i].begin(), byMaterial[i].end());
    }
    if (out.indices.empty()) { error = "no triangles in " + glbPath; return false; }

    out.images.resize(d->images_count);
    std::vector<bool> used(d->images_count, false);
    for (const CarPart& p : out.parts) { const CarMaterial& m = out.materials[size_t(p.material)]; for (int i : {m.baseMap, m.normalMap, m.metalRoughMap, m.emissiveMap}) if (i >= 0) used[size_t(i)] = true; }
    for (size_t i = 0; i < d->images_count; ++i) {
        const cgltf_buffer_view* v = d->images[i].buffer_view;
        if (!used[i] || !v) continue;
        int w, h, n; stbi_uc* px = stbi_load_from_memory(static_cast<const stbi_uc*>(v->buffer->data) + v->offset, int(v->size), &w, &h, &n, 4);
        if (px) { out.images[i].width = w; out.images[i].height = h; out.images[i].rgba.assign(px, px + size_t(w) * size_t(h) * 4); stbi_image_free(px); shrink(out.images[i]); }
    }
    capTextures(out);

    std::fill(out.lo, out.lo + 3, 1e9f); std::fill(out.hi, out.hi + 3, -1e9f);
    for (uint32_t i : out.indices) for (int k = 0; k < 3; ++k) out.lo[k] = std::min(out.lo[k], out.vertices[i].pos[k]), out.hi[k] = std::max(out.hi[k], out.vertices[i].pos[k]);
    float move[3] = {-0.5f * (out.lo[0] + out.hi[0]), -out.lo[1], -0.5f * (out.lo[2] + out.hi[2])};
    if (floor && floor->kind == Json::Number) move[1] = -float(floor->number);
    else if (lowest < 1e9f) move[1] = -lowest;
    if (const Json* p = settings.find("heading")) out.heading = float(p->number);
    if (const Json* list = settings.find("lights")) for (const Json& j : list->list) {
        CarLightSource l; float strength = 1, angle = 0, white[3] = {1, 1, 1};
        auto three = [&](const char* k, float* v) { if (const Json* q = j.find(k)) for (size_t i = 0; i < 3 && i < q->list.size(); ++i) v[i] = float(q->list[i].number); };
        three("position", l.pos); three("direction", l.dir); normalise(l.dir);
        std::copy(white, white + 3, l.colour);
        if (const Json* q = j.find("colour") ? j.find("colour") : j.find("color")) readColour(*q, l.colour, 3);
        if (const Json* q = j.find("intensity")) strength = float(q->number);
        if (const Json* q = j.find("radius")) l.radius = std::max(0.05f, float(q->number));
        if (const Json* q = j.find("angle")) angle = float(q->number);  // degrees, the cone's half angle; left out: all round
        if (angle > 0) l.cone = std::cos(angle * 3.14159265f / 180);
        for (float& c : l.colour) c *= strength;
        if (const Json* q = j.find("kind")) l.kind = q->text == "bar" ? 1 : q->text == "underglow" ? 2 : q->text == "rim" ? 3 : 0;
        if (l.kind == 2) {  // a tube along the side it is on: most of the car's length, or of its width at the front and back
            const float hx = 0.5f * (out.hi[0] - out.lo[0]), hz = 0.5f * (out.hi[2] - out.lo[2]), cx = 0.5f * (out.hi[0] + out.lo[0]), cz = 0.5f * (out.hi[2] + out.lo[2]);
            if (std::fabs(l.pos[0] - cx) / std::max(hx, 0.1f) > std::fabs(l.pos[2] - cz) / std::max(hz, 0.1f)) l.axis[2] = 0.6f * hz; else l.axis[0] = 0.6f * hx;
        }
        for (int k = 0; k < 3; ++k) l.pos[k] += move[k];
        out.lights.push_back(l);
    }
    while (out.lights.size() > size_t(kMaxCarLights)) {  // too many: the two nearest of one kind and about one colour become one
        size_t a = 0, b = 1; float best = 1e30f;
        for (size_t i = 0; i < out.lights.size(); ++i) for (size_t k = i + 1; k < out.lights.size(); ++k) {
            const CarLightSource &p = out.lights[i], &q = out.lights[k];
            float d = 0, c = 0;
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
