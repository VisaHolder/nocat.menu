// The saucer of "Fly a UFO", our own: no model, but a shape worked out for every pixel (HLSL, Shader Model 5). Part of ported_flight.cpp.
// The brightness grid (light_cs, average_cs) and the way back from the depth to metres are from gta6trainer's snow (MIT, licenses/ported/flight.txt);
// the ship itself is ours. Metres in the ship's own axes: x right, y ahead, z up.
namespace saucer_shader {
constexpr char kSource[] = R"hlsl(
cbuffer Saucer : register(b0) {
    float3 cam;      float time;
    float3 right;    float tan_x;
    float3 up;       float tan_y;
    float3 forward;  float near_plane;
    float2 size;     float fade;       float day;         // day: 0 night, 1 day
    float3 ship;     float lamps;                          // where it is; how bright its lamps are, 0 to 1.5
    float3 ax;       float step_at;                        // its axes in the world; which lamps are out now
    float3 ay;       float wild;                           // wild: the lamps flash at random
    float3 az;       float glow;                           // glow: the dome and the rim lights
    float3 colour;   float beam;
    float3 sun;      float floor_z;                        // where the light comes from; the ground below, for the shadow
    float smooth_lum; float3 unused;
};
Texture2D<float> t_depth : register(t3);     // reversed: 0 is the sky
Texture2D<float4> t_scene : register(t4);    // lit colour
StructuredBuffer<float4> t_light : register(t5);
RWStructuredBuffer<float4> u_light : register(u0);
static const uint GX = 32, GY = 18, CELLS = 576;

float4 fullscreen_vs(uint id : SV_VertexID) : SV_Position {
    return float4(id == 2 ? 3.0 : -1.0, id == 1 ? 3.0 : -1.0, 0.0, 1.0);
}

// A 32 x 18 grid of the picture's brightness, eased over time, and from it: 0 the average, 577 the sky, 578 the ground.
float3 squash(float3 c) { return c / (1.0 + dot(c, 0.3333)); }
float3 unsquash(float3 c) { return c / max(1.0 - dot(c, 0.3333), 0.02); }
[numthreads(8, 6, 1)]
void light_cs(uint3 id : SV_DispatchThreadID) {
    float3 sum = 0;
    float sky = 0;
    [loop] for (uint k = 0; k < 8; ++k) {
        float2 j = frac(float2(k * 0.618034 + 0.21, k * 0.381966 + 0.13));
        int3 at = int3((id.xy + j) / float2(GX, GY) * size, 0);
        sum += squash(clamp(t_scene.Load(at).rgb, 0, 1000));
        sky += t_depth.Load(at) <= 0 ? 0.125 : 0;
    }
    float3 c = unsquash(sum / 8.0);
    uint slot = 1 + id.y * GX + id.x;
    float4 old = u_light[slot];
    u_light[slot] = float4(old.w > 0 && smooth_lum < 0.99 ? lerp(old.rgb, c, smooth_lum) : c, 1.0 + sky);
}
[numthreads(1, 1, 1)]
void average_cs() {
    float3 all = 0;
    float4 sky = 0, land = 0;
    [loop] for (uint k = 0; k < CELLS; k += 3) {
        float4 c = u_light[1 + k];
        float3 s = squash(c.rgb);
        all += s;
        if (c.w > 1.9) sky += float4(s, 1); else if (c.w < 1.1) land += float4(s, 1);
    }
    float3 mean = unsquash(all / 192.0);
    u_light[0] = float4(mean, 1);
    // What isn't in the picture right now stays as it was last seen.
    float4 old = u_light[577];
    if (smooth_lum > 0.99) old = 0;  // after a pause what it knew may be of another time of day
    float4 now = sky.w > 4 ? float4(unsquash(sky.rgb / sky.w), 1) : float4(mean * 1.6, 0);
    u_light[577] = old.w <= 0 ? now : now.w > 0 ? float4(lerp(old.rgb, now.rgb, 0.05), 1) : old;
    old = smooth_lum > 0.99 ? 0 : u_light[578];
    now = land.w > 4 ? float4(unsquash(land.rgb / land.w), 1) : float4(mean * 0.7, 0);
    u_light[578] = old.w <= 0 ? now : now.w > 0 ? float4(lerp(old.rgb, now.rgb, 0.05), 1) : old;
}
float3 light_at(float2 uv) {
    float2 g = clamp(uv * float2(GX, GY) - 0.5, 0, float2(GX - 1.001, GY - 1.001));
    uint2 i = (uint2)g;
    float2 f = g - i;
    return lerp(lerp(t_light[1 + i.y * GX + i.x].rgb, t_light[2 + i.y * GX + i.x].rgb, f.x),
        lerp(t_light[1 + (i.y + 1) * GX + i.x].rgb, t_light[2 + (i.y + 1) * GX + i.x].rgb, f.x), f.y);
}
float luma(float3 c) { return dot(c, float3(0.3, 0.6, 0.1)); }
// The sky and the ground as last seen, but never far from how bright the picture is now: the sky may be out of it for long.
float3 within(float3 c, float low, float high) { float l = max(luma(c), 1e-6), m = max(luma(t_light[0].rgb), 1e-6); return c * clamp(l, m * low, m * high) / l; }
float3 sky_now() { return within(t_light[577].rgb, 0.5, lerp(1.6, 4.0, day)); }
float3 land_now() { return within(t_light[578].rgb, 0.25, 1.5); }

// ---- the shape: turned on a lathe, so all of it is a drawing in (distance from the middle, height) ----
static const float R = 10.6;
float smin(float a, float b, float k) { float h = saturate(0.5 + 0.5 * (b - a) / k); return lerp(b, a, h) - k * h * (1.0 - h); }
float lens(float2 p, float reach, float high) {  // half of a lens: a flat dish REACH wide and HIGH in the middle
    float r = (reach * reach + high * high) / (2.0 * high);
    return length(float2(p.x, p.y + r - high)) - r;
}
float box2(float2 p, float2 c, float2 h, float round) { float2 d = abs(p - c) - h + round; return length(max(d, 0)) + min(max(d.x, d.y), 0) - round; }
float hull(float2 p) {
    float top = max(lens(p, R, 1.75), -p.y - 0.02);
    float low = max(lens(float2(p.x, -p.y), R, 1.55), p.y - 0.02);
    float d = min(top, low);
    if (d > 1.0) return d - 0.5;  // far from all of the below, which stands out less than that
    d = smin(d, box2(p, float2(0, 1.55), float2(3.5, 0.34), 0.25), 0.35);         // the collar the dome sits in
    d = max(d, -box2(p, float2(R - 0.05, 0.0), float2(0.75, 0.13), 0.05));       // the groove round the rim, for its lamps
    d = min(d, box2(p, float2(R - 0.75, 0.0), float2(0.22, 0.2), 0.02));
    d = max(d, -box2(p, float2(6.35, -1.2), float2(0.5, 0.42), 0.08));           // a ring cut into the belly
    d = smin(d, box2(p, float2(0, -1.62), float2(2.6, 0.32), 0.18), 0.22);         // the drum in the middle of it
    d = max(d, -box2(p, float2(0, -2.1), float2(1.75, 0.32), 0.05));             // and the hole the beam comes from
    return d;
}
float dome(float2 p) { float2 q = float2(p.x, (p.y - 1.72) * 1.45); return max(length(q) - 2.75, -p.y + 1.6) * 0.72; }
float shape(float3 p) { float2 q = float2(length(p.xy), p.z); return min(hull(q), dome(q)); }
float3 normal_at(float3 p, float e) {
    float r = max(length(p.xy), 1e-4);
    float2 q = float2(r, p.z);
    bool glass = dome(q) < hull(q);
    float2 g = glass ? float2(dome(q + float2(e, 0)) - dome(q - float2(e, 0)), dome(q + float2(0, e)) - dome(q - float2(0, e)))
                     : float2(hull(q + float2(e, 0)) - hull(q - float2(e, 0)), hull(q + float2(0, e)) - hull(q - float2(0, e)));
    g /= max(length(g), 1e-6);
    return normalize(float3(p.xy / r * g.x, g.y));
}
float hash(float n) { return frac(sin(n * 12.9898) * 43758.5453); }
// A line of half width W at distance D, as a pixel PIX wide sees it: thin ones pale, none flicker.
float stroke(float d, float w, float pix) { float wide = max(w, pix); return saturate((wide - abs(d)) / max(pix, 1e-4) + 0.5) * w / wide; }
// How far P is from the nearest of N spokes, in metres at that place.
float spokes(float angle, float n, float r) { float s = angle * n / 6.2831853; return (frac(s) - 0.5 - 0.0) * 6.2831853 / n * r; }

// What a mirror looking along D (world) sees: the sky, a bright horizon, the ground; the picture itself where it shows that way.
float3 mirror(float3 d, float rough) {
    float3 sky = sky_now(), land = land_now();
    float3 high = sky * float3(0.33, 0.37, 0.44), edge = sky * 1.45;
    float t = smoothstep(-0.10 - rough * 0.5, 0.06 + rough * 0.5, d.z);
    float3 c = lerp(land * lerp(0.75, 0.40, saturate(-d.z)), lerp(edge, high, smoothstep(0.0, 0.85, d.z)), t);
    float z = dot(d, forward);
    if (z > 0.15) {
        float2 at = float2(dot(d, right) / (z * tan_x), dot(d, up) / (z * tan_y));
        float inside = saturate((1.0 - max(abs(at.x), abs(at.y))) * 3.0) * 0.55;
        c = lerp(c, light_at(at * float2(0.5, -0.5) + 0.5), inside);
    }
    return c;
}
// Lamps: how lit number I of N is.
float lamp_on(float i, float n) {
    if (wild > 0.5) return hash(i * 3.17 + floor(time * 14.0) * 7.7) > 0.45 ? 1.0 : 0.06;
    float chase = frac((i - step_at) / 4.0);  // a gap that runs round the rim
    return chase < 0.2 ? 0.18 : 1.0;
}

struct Seen { float3 c; float a; float hull; };  // hull: how much of it is the ship, not its shadow
// The beam: light in the air below the mouth, straight down. NEAREST: where the ship or the world ends the ray.
float3 beam_light(float3 ray, float nearest) {
    float strong = max(beam, (1.0 - day) * 0.22 * min(lamps, 1.0));
    if (strong <= 0.001) return 0;
    float3 foot = ship - az * 1.7, rel = cam - foot;
    const float WIDE = 7.5, LONG = 90.0;
    float a = dot(ray.xy, ray.xy), b = dot(rel.xy, ray.xy), c = dot(rel.xy, rel.xy) - WIDE * WIDE;
    float h = b * b - a * c;
    if (h <= 0 || a < 1e-7) return 0;
    h = sqrt(h);
    float t0 = max((-b - h) / a, 0.0), t1 = min((-b + h) / a, nearest);
    float z = abs(ray.z) < 1e-4 ? 1e-4 : ray.z;
    float za = -rel.z / z, zb = (-LONG - rel.z) / z;
    t0 = max(t0, min(za, zb)); t1 = min(t1, max(za, zb));
    if (t1 <= t0) return 0;
    float sum = 0, each = (t1 - t0) / 14.0;
    [loop] for (uint k = 0; k < 14; ++k) {
        float3 p = rel + ray * (t0 + (k + 0.5) * each);
        float down = -p.z, wide = 1.5 + down * 0.055;
        float in_it = saturate(1.0 - length(p.xy) / wide);
        in_it = smoothstep(0.0, 0.45, in_it) * (0.55 + 0.45 * in_it);
        sum += in_it * (1.0 - down / LONG) * (0.82 + 0.18 * sin(down * 1.6 + time * 7.0)) * 1.5 / wide;
    }
    float mean = max(luma(t_light[0].rgb), 1e-6);
    return lerp(colour, 1.0, 0.25) * mean * lerp(11.0, 0.55, day) * sum * each * strong;
}
Seen look(float2 uv, float2 pixel) {
    Seen o;
    o.c = 0; o.a = 0; o.hull = 0;
    float2 at = uv * float2(2, -2) + float2(-1, 1);
    float3 ray = forward + right * at.x * tan_x + up * at.y * tan_y;
    float per = length(ray);
    ray /= per;
    float2 texels;
    t_depth.GetDimensions(texels.x, texels.y);
    float d = t_depth.Load(int3(min(uv * texels, texels - 1), 0));
    float behind = d > 0 ? near_plane / d * per : 1e6;      // along the ray
    float pix = 2.0 * tan_y / size.y;                          // a pixel's width, a metre away

    // The shadow on the ground: below it, a little to the side the light doesn't come from, soft.
    if (d > 0) {
        float3 world = cam + ray * behind;
        float drop = ship.z - world.z;
        if (drop > 1.5 && drop < 80.0) {
            float2 off = world.xy - ship.xy + sun.xy / max(sun.z, 0.35) * drop;
            float soft = 1.0 + drop * 0.10;
            float s = smoothstep(R + soft, R - soft, length(off)) * lerp(0.0, 0.62, day) * saturate(1.6 - drop / 60.0) * smoothstep(1.5, 3.0, drop);
            o.a = s * fade;
        }
        // Where the beam meets the ground.
        float spot = drop > 2.0 && drop < 90.0 ? smoothstep(1.7 + drop * 0.055, 0.6 + drop * 0.03, length(world.xy - ship.xy)) : 0.0;
        o.c = lerp(colour, 1.0, 0.25) * max(luma(t_light[0].rgb), 1e-6) * lerp(9.0, 1.3, day) * spot * max(beam, (1.0 - day) * 0.22 * min(lamps, 1.0)) * fade;
    }

    float3 rel = cam - ship;
    float3 from = float3(dot(rel, ax), dot(rel, ay), dot(rel, az)), way = float3(dot(ray, ax), dot(ray, ay), dot(ray, az));
    // The ball round it, first.
    float b = dot(from, way), c = dot(from, from) - 11.4 * 11.4, h = b * b - c;
    if (h <= 0) return o;
    float t = max(-b - sqrt(h), 0.05), end = -b + sqrt(h);
    if (end <= t || t > behind) return o;
    // Between the top of the dome and the foot of the drum.
    float flat_way = abs(way.z) < 1e-4 ? 1e-4 : way.z;
    float za = (3.75 - from.z) / flat_way, zb = (-2.05 - from.z) / flat_way;
    t = max(t, min(za, zb)); end = min(end, max(za, zb));
    if (end <= t || t > behind) return o;
    // The nearest miss counts as part of a pixel, for a clean edge.
    float cover = 0, best = 1e9, best_t = t;
    bool hit = false;
    [loop] for (uint k = 0; k < 110 && t < end; ++k) {
        float s = shape(from + way * t);
        float w = pix * t;
        if (s < w * 0.25) { hit = true; best_t = t; break; }
        if (s / w < best) { best = s / w; best_t = t; }
        t += max(s * 0.93, w * 0.25);
    }
    cover = hit ? 1.0 : saturate(1.1 - best);
    if (cover <= 0.003) return o;
    t = best_t;
    cover *= saturate((behind - t) * 3.0 + 0.5) * fade;
    if (cover <= 0.003) return o;

    float3 p = from + way * t;
    float2 q = float2(length(p.xy), p.z);
    float w = pix * t, angle = atan2(p.y, p.x) + 3.14159265;
    bool glass = dome(q) < hull(q);
    float3 n = normal_at(p, max(0.012, w * 0.7));
    if (dot(n, way) > 0) n = normalize(n - way * dot(n, way) * 1.02);
    float r = q.x;
    float mean = max(luma(t_light[0].rgb), 1e-6);
    float shine = mean * lerp(430.0, 15.0, day);                // what a lamp is worth in this light
    float3 lit = 0, own = 0;

    // ---- plates and seams ----
    float seam = 0, plate = 0.5, rough = 0.16;
    float turn = p.z > 0 ? 0.0 : 0.13;
    if (!glass) {
        float ring1 = p.z > 0 ? 5.3 : 4.3, ring2 = 8.1;
        seam = max(stroke(r - ring1, 0.022, w), stroke(r - ring2, 0.022, w));
        float n_spokes = r < ring1 ? 8.0 : r < ring2 ? 16.0 : 32.0;
        if (r > 2.7 && r < 9.8) seam = max(seam, stroke(spokes(angle + turn, n_spokes, r), 0.018, w));
        float id = floor((angle + turn) * n_spokes / 6.2831853 + 0.0) + n_spokes * 3.0;
        plate = hash(id + (p.z > 0 ? 0.0 : 91.0));
        // Hatches and dark vents on every other plate of the middle ring.
        float mid = spokes(angle + turn + 3.14159265 / n_spokes, n_spokes, r);
        if (r > ring1 && r < ring2 && fmod(id, 2.0) < 1.0) {
            float2 v = abs(float2(mid, r - 6.7)) - float2(0.55, 0.42);
            if (p.z > 0) {
                float edge = max(v.x, v.y);
                seam = max(seam, stroke(edge, 0.02, w));
                if (edge < 0) seam = max(seam, 0.75 * saturate(1.0 - w * 12.0) * smoothstep(0.2, 0.35, abs(frac(r * 7.0) - 0.5)));
            }
        }
        rough = lerp(0.10, 0.24, plate);
        // Turned metal: fine circles that bend the light, gone where they'd flicker.
        float fine = saturate(1.0 - w * 30.0);
        n = normalize(n + float3(p.xy / max(r, 0.01), 0) * sin(r * 62.0) * 0.012 * fine);
        // Every plate lies a little differently, so each mirrors another piece of the sky.
        n = normalize(n + float3(-sin(angle), cos(angle), 0) * (plate - 0.5) * 0.09 + float3(p.xy / max(r, 0.01), 0) * (hash(id * 1.7) - 0.5) * 0.10);
    }
    float3 nw = ax * n.x + ay * n.y + az * n.z;
    float3 bounce = reflect(ray, nw);
    float facing = saturate(-dot(ray, nw)), fresnel = pow(1.0 - facing, 5.0);
    // The hull hides the sky from its own grooves and belly.
    float open = saturate(shape(p + n * 0.35) / 0.35) * 0.55 + 0.45 * saturate(shape(p + n * 1.2) / 1.2);
    open = lerp(0.25, 1.0, open);

    float3 sun_c = sky_now() * 1.6 + mean * 0.8;
    float lights = saturate(dot(nw, sun)), away = saturate(dot(bounce, sun));
    float3 round_light = lerp(land_now() * 0.75, sky_now() * 0.95, nw.z * 0.5 + 0.5);
    if (glass) {
        // Dark glass with something glowing inside, and three ribs.
        float rib = stroke(spokes(angle, 6.0, r), 0.055, w) * smoothstep(0.25, 0.7, r);
        float3 inside = colour * shine * glow * lerp(0.035, 0.05, day) * (0.35 + pow(facing, 3.0) * smoothstep(3.6, 1.6, p.z)) * (0.9 + 0.1 * sin(time * 2.1));
        lit = mirror(bounce, 0.02) * (0.16 + 0.84 * fresnel) + sun_c * pow(away, 900.0) * 14.0 * day;
        own = inside * (1.0 - rib);
        lit = lerp(lit, round_light * float3(0.20, 0.21, 0.23), rib);
    } else {
        // Brushed steel, a touch of violet in it.
        float3 metal = lerp(float3(0.52, 0.53, 0.58), float3(0.70, 0.71, 0.75), plate);
        if (r > 8.1 && r < 9.9) metal *= float3(0.42, 0.40, 0.48);       // a darker band at the edge
        if (p.z < 0 && r < 3.2) metal *= 0.62;
        float3 f = lerp(metal, 1.0, fresnel * 0.8);
        float3 seen = mirror(bounce, rough);
        seen = lerp(seen, luma(seen) * float3(1.0, 1.0, 1.03), 0.72);           // steel, whatever colour the sky has
        lit = seen * f * 0.95 + round_light * metal * 0.10;
        lit += sun_c * metal * day * (lights * 0.16 + (pow(away, 10.0) * 0.35 + pow(away, 60.0) * 0.8 + pow(away, 400.0) * 3.0));
        lit += metal * mean * (1.0 - day) * (saturate(dot(nw, sun)) * 1.6 + pow(away, 30.0) * 3.0);   // a little moon
        lit *= open * (1.0 - 0.72 * seam);

        // ---- the lamps ----
        // Round the rim, in the groove.
        if (r > R - 1.0 && abs(p.z) < 0.24) {
            float i = floor(angle * 48.0 / 6.2831853);
            float side = abs(spokes(angle, 48.0, r));
            float on = lamp_on(i, 48.0) * lamps * max(glow, 0.25);
            float bulb = saturate((0.40 - side) / max(w, 0.06) + 0.5) * smoothstep(0.13, 0.06, abs(p.z));
            own += colour * shine * on * (bulb * 1.1 + 0.05);
            lit *= 0.22;
        }
        // The ring in the belly, one piece of light.
        if (p.z < 0 && abs(r - 6.35) < 0.52) {
            float i = floor(angle * 24.0 / 6.2831853);
            float gap = smoothstep(0.05, 0.14, abs(abs(spokes(angle, 24.0, r)) - 0.83));
            float floor_ = smoothstep(-0.93, -0.80, p.z);
            own += colour * shine * lamps * lamp_on(i, 24.0) * (0.75 * gap * floor_ + 0.10);
        }
        // Eight round lamps on the belly, eight small ones on top.
        float around = spokes(angle, 8.0, r);
        float big = length(float2(around, r - (p.z < 0 ? 8.75 : 9.15))), size8 = p.z < 0 ? 0.42 : 0.17;
        float i8 = floor(angle * 8.0 / 6.2831853);
        float bulb8 = saturate((size8 - big) / max(w, 0.03) + 0.5), collar = stroke(big - size8 - 0.07, 0.05, w);
        lit *= 1.0 - 0.6 * max(collar, bulb8);
        own += colour * shine * bulb8 * lamps * lamp_on(i8 * 2.0, 8.0) * (p.z < 0 ? 0.95 : 0.6);
        // The mouth of the beam.
        if (p.z < 0 && r < 1.76) {
            float mouth = smoothstep(1.76, 1.45, r);
            float rings = 0.75 + 0.25 * sin(r * 14.0 - time * 5.0);
            own += lerp(colour, 1.0, 0.4) * shine * mouth * rings * (0.55 * lamps + beam * 1.6);
        }
        // What the lamps throw on the metal beside them.
        if (p.z < 0) own += colour * metal * mean * lerp(9.0, 0.25, day) * lamps * (exp(-abs(r - 6.35) * 1.6) + exp(-abs(r - 1.7) * 1.8) * (0.6 + 2.0 * beam));
        own += colour * metal * mean * lerp(6.0, 0.12, day) * lamps * glow * exp(-abs(r - R) * 2.2);
        if (p.z > 0) own += colour * metal * mean * lerp(5.0, 0.10, day) * glow * exp(-max(r - 2.8, 0.0) * 1.6);
    }
    float3 all = min(lit + own, 60000.0);  // the format ends there
    o.c = all * cover + o.c * (1.0 - cover);
    o.hull = cover;
    o.a = 1.0 - (1.0 - o.a) * (1.0 - cover);
    return o;
}
// Colour times cover, and cover: drawn over the picture as it is.
float4 saucer_ps(float4 pos : SV_Position) : SV_Target {
    float2 at = pos.xy / size * float2(2, -2) + float2(-1, 1), texels;
    float3 ray = forward + right * at.x * tan_x + up * at.y * tan_y;
    float per = length(ray);
    t_depth.GetDimensions(texels.x, texels.y);
    float d = t_depth.Load(int3(min(pos.xy / size * texels, texels - 1), 0));
    Seen s = look(pos.xy / size, pos.xy);
    // The beam hangs below the ship: from above the hull is before it, from below it is before the hull.
    float3 air = beam_light(ray / per, d > 0 ? near_plane / d * per : 1e6) * fade;
    if (dot(cam - ship, az) > -1.7) air *= 1.0 - s.hull;
    s.c += air;
    if (s.a <= 0.003 && luma(s.c) <= 0) discard;
    return float4(s.c, s.a);
}
)hlsl";
}  // namespace saucer_shader
