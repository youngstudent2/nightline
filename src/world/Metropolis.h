#pragma once

#include "CityWorld.h"
#include "CitySpans.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>

// Procedural city kit. All measurements in metres, Y up. Each block is baked
// into one static GPU mesh and carries a separate, coarse set of solid volumes.
namespace ww::skyline {
using V = XMFLOAT3;
using UV = XMFLOAT2;
inline V operator+(V a, V b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline V operator-(V a, V b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline V operator*(V a, float t) {
    return {a.x * t, a.y * t, a.z * t};
}
inline V cross(V a, V b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float norm(V v) {
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}
inline V unit(V v) {
    return v * (1.0f / norm(v));
}
constexpr V X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
constexpr V cyan{.022f, .67f, 1}, pink{1, .018f, .23f}, coral{1, .065f, .025f}, ice{.46f, .89f, 1},
    gold{1, .39f, .055f}, lilac{.42f, .075f, 1}, mint{.024f, 1, .61f};
constexpr V signs[] = {cyan, pink,  gold, cyan, coral, lilac, cyan,  pink,
                       gold, lilac, mint, pink, gold,  cyan,  coral, lilac};
constexpr V accents[] = {cyan, cyan, ice, coral, pink, lilac, gold, cyan, ice, pink, mint, lilac};

struct Material {
    V color;
    float rough, metal, output, tag;
};

constexpr Material alloy{{.106f, .132f, .20f}, .27f, .84f, 0, 1};
constexpr Material carbon{{.030f, .038f, .085f}, .32f, .82f, 0, 1};
constexpr Material pearl{{.35f, .39f, .44f}, .18f, .82f, 0, 1};
constexpr Material bronze{{.37f, .145f, .060f}, .27f, .88f, 0, 1};
constexpr Material deck{{.093f, .115f, .17f}, .40f, .14f, 0, 0};
constexpr Material road{{.042f, .06f, .081f}, .22f, .05f, 0, 2};
constexpr Material glass[] = {{{.038f, .127f, .22f}, .07f, .10f, 0, 3}, {{.026f, .068f, .14f}, .09f, .11f, 0, 3},
                              {{.14f, .092f, .115f}, .06f, .11f, 0, 3}, {{.11f, .047f, .19f}, .08f, .13f, 0, 3},
                              {{.06f, .17f, .19f}, .06f, .10f, 0, 3},   {{.17f, .106f, .099f}, .08f, .12f, 0, 3}};
inline Material neon(V tint, float output = 2.5f) {
    return {tint, .19f, .06f, output, 6};
}

class Builder {
    std::vector<CityMeshEntry>& batches;
    std::vector<WorldCollider>& solids;
    std::vector<SceneLight>& lights;
    std::vector<KitchenSteam>* kitchens;
    WorldMesh* mesh = nullptr;
    std::uint32_t seed = 0x8342bd11;

    // Stable xorshift; each tower restarts with a key derived from its lot.
    std::uint32_t hash() {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return seed;
    }
    float randf(float a, float b) { return a + (b - a) * float(hash() & 65535u) / 65535.0f; }
    int pick(int count) { return static_cast<int>(hash() % static_cast<std::uint32_t>(count)); }

    void batch(std::string name) { mesh = &batches.emplace_back(CityMeshEntry{std::move(name), {}, true}).mesh; }
    void vertex(V p, V n, UV uv, Material m) {
        mesh->vertices.push_back(
            {p, n, uv, {m.color.x, m.color.y, m.color.z, 1}, {m.rough, m.metal, m.output, m.tag}});
    }
    // Clockwise in LH view, top-left first. Texture units in metres except for lightboxes.
    void face(V a, V b, V c, V d, Material m, int picture = -1) {
        const auto first = static_cast<std::uint32_t>(mesh->vertices.size());
        const V n = unit(cross(b - a, d - a));
        float u = 0, v = 0, s = norm(b - a), t = norm(d - a);
        if (picture >= 16) {
            // A second atlas holds local, street-scale shopfronts and show bills.
            const int cell=(picture-16)%64;
            u = .125f * float(cell % 8) + .002f;
            v = .125f * float(cell / 8) + .002f;
            s = u + .121f;
            t = v + .121f;
            m.tag = 28;
        } else if (picture >= 0) {
            u = .25f * float(picture % 4) + .001f;
            v = .25f * float(picture / 4) + .001f;
            s = u + .248f;
            t = v + .248f;
        }
        vertex(a, n, {u, v}, m);
        vertex(b, n, {s, v}, m);
        vertex(c, n, {s, t}, m);
        vertex(d, n, {u, t}, m);
        mesh->indices.insert(mesh->indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
    }
    void plate(V p, V u, V v, Material m, int pic = -1) {
        face(p - u + v, p + u + v, p + u - v, p - u - v, m, pic);
    }
    void block(V p, V x, V y, V z, Material m) {
        plate(p - z, x, y, m);
        plate(p + z, x * (-1), y, m);
        plate(p - x, z * (-1), y, m);
        plate(p + x, z, y, m);
        plate(p + y, x, z, m);
        plate(p - y, x, z * (-1), m);
    }
    void box(V p, V h, Material m) { block(p, X * h.x, Y * h.y, Z * h.z, m); }
    void beam(V a, V b, float w, float d, Material m) {
        const V dir = unit(b - a);
        const V side = unit(cross(std::abs(dir.y) < .99f ? Y : Z, dir));
        block((a + b) * .5f, side * w, cross(dir, side) * d, (b - a) * .5f, m);
    }
    void solid(V p, V half, float yaw = 0) {
        solids.push_back({ColliderKind::Box, p, half, {0, std::sin(.5f * yaw), 0, std::cos(.5f * yaw)}, 0, 2});
    }
    void light(V p, V color, float radius, float power, V axis = {}, float size = 1, float kind = 0) {
        lights.push_back({p, radius, color, power, axis, size, {.93f, .027f, p.x * .131f + p.z * .051f, kind}});
    }

    // Eight-sided plinth with a variable chamfer, or a round/elliptical tower.
    // Skip bottom cap when the base is embedded in another solid.
    void tier(V foot, float rx, float rz, float height, float cut, Material m, float taper = 1, int sides = 8,
              bool bottom = false) {
        std::array<V, 48> low{}, high{};
        const auto t = 1 - cut;
        const UV contour[] = {{-t, -1}, {t, -1}, {1, -t}, {1, t}, {t, 1}, {-t, 1}, {-1, t}, {-1, -t}};
        for (int i = 0; i < sides; ++i) {
            const float a = XM_2PI * float(i) / float(sides);
            const UV dir = sides == 8 ? contour[i] : UV{std::cos(a), std::sin(a)};
            const V offset = {dir.x * rx, 0, dir.y * rz};
            low[i] = foot + offset;
            high[i] = foot + Y * height + offset * taper;
        }
        for (int i = 0; i < sides; ++i) {
            int j = (i + 1) % sides;
            face(high[i], high[j], low[j], low[i], m);
        }
        auto cap = [&](const auto& ring, V n, bool flip) {
            const auto start = static_cast<std::uint32_t>(mesh->vertices.size());
            for (int i = 0; i < sides; ++i) {
                const V p = ring[flip ? sides - 1 - i : i];
                // Emissive trim wraps the sides. Its upper and lower plates
                // are opaque metal, so rooftops never turn into luminous slabs.
                vertex(p, n, {p.x - foot.x, p.z - foot.z}, m.tag == 6 ? carbon : m);
            }
            for (unsigned i = 2; i < static_cast<unsigned>(sides); ++i)
                mesh->indices.insert(mesh->indices.end(), {start, start + i - 1, start + i});
        };
        cap(high, Y, true);
        if (bottom)
            cap(low, Y * (-1), false);
    }

    // Screen right is U, facing normal is N. The chassis and two narrow side
    // rails protrude from the facade with the emissive surface recessed inside.
    void sign(V p, float w, float h, float yaw, int id, bool collide = true) {
        const V u{std::cos(yaw), 0, -std::sin(yaw)};
        const V n = cross(Y, u);
        const V sx = u * (.5f * w), sy = Y * (.5f * h);
        block(p - n * .62f, sx + u * .86f, sy + Y * .86f, n * (-.6f), carbon);
        for (float edge : {-1.f, 1.f}) {
            block(p + (sx + u * .46f) * edge, u * .23f, sy + Y * .55f, n * (-.32f), alloy);
            plate(p + (sx + u * .46f) * edge + n * .34f, u * .095f, sy * .95f, neon(signs[id%16], 1.8f));
        }
        plate(p, sx, sy, {signs[id%16], .22f, .08f, 1.9f, 7}, id);
        light(p + n * 1.2f, signs[id%16], std::max(w, h) * .74f + 18, 145, n, std::min(w, h) * .53f, 2);
        if (collide)
            solid(p - n * .62f, {.5f * w + .86f, .5f * h + .86f, .8f}, yaw);
    }

    // Observation rings, highway turnouts and circular maintenance pads.
    void ring(V p, float radius, float thickness, float height, Material m, int segments, float slope = 0,
              bool collide = false) {
        const auto edge = [=](int i, float r) {
            const float a = XM_2PI * float(i) / float(segments);
            return p + V{std::cos(a), slope * std::cos(a), std::sin(a)} * r;
        };
        const V up = Y * height;
        for (int i = 0; i < segments; ++i) {
            const V a = edge(i, radius), b = edge(i + 1, radius);
            const V c = edge(i, radius - thickness), d = edge(i + 1, radius - thickness);
            face(a + up, b + up, b, a, m);
            face(d + up, c + up, c, d, m);
            face(c + up, d + up, b + up, a + up, m);
            face(a, b, d, c, m);
            if (collide) {
                const V mid = (a + b + c + d) * .25f + up * .5f;
                solid(mid, {norm(b - a) * .51f, height * .5f + std::abs(a.y - b.y) * .5f, thickness * .5f},
                      std::atan2(a.z - b.z, b.x - a.x));
            }
        }
    }

    void mast(V base, float height, V beacon, bool collide = false) {
        const V top = base + Y * height;
        const float w = std::max(.37f, height * .022f);
        box((base + top) * .5f, {w, height * .5f, w}, alloy);
        if (collide)
            solid((base + top) * .5f, {w, height * .5f, w});
        for (float f : {.2f, .58f, .84f})
            box(base + Y * (f * height), {w * 1.5f, .27f, w * 1.5f}, neon(beacon));
        box(top, {w * 1.08f, .75f, w * 1.08f}, neon(coral, 4.4f));
    }

    // Selected skyline lots are readable from kilometers away. Portal cranes
    // identify the work docks. Finials mark the financial and telecom plazas.
    void crane(V roofPoint, float side) {
        const V p = roofPoint;
        const V jib = p + Y * 42;
        const V tip = jib + X * (side * 51);
        const V tail = jib - X * (side * 17);
        solid(p + Y * 22, {1.8f, 22, 1.8f});
        solid((tip + tail) * .5f, {34, 2, 2});
        for (float s : {-1.f, 1.f}) {
            const V d = Z * (s * 1.3f);
            beam(p + d, jib + d, .40f, .40f, bronze);
            beam(tail + d, tip + d, .46f, .46f, pearl);
            beam(tail + d + Y * 2.6f, tip + d + Y * 2.6f, .29f, .29f, neon(gold, 1.6f));
            for (int k = 0; k < 10; ++k) {
                const V u = Z * (k % 2 ? 1.3f : -1.3f);
                beam(p + Y * (4.2f * float(k)) + u + X * s, p + Y * (4.2f * float(k + 1)) - u + X * s, .21f, .21f,
                     alloy);
            }
            for (int k = 0; k < 14; ++k) {
                const V u = X * (side * (68.f / 14));
                beam(tail + d + u * float(k) + Y * (k % 2 ? 2.6f : 0),
                     tail + d + u * float(k + 1) + Y * (k % 2 ? 0 : 2.6f), .25f, .25f, bronze);
            }
        }
        const V lift = jib + X * (side * 37);
        beam(lift, lift - Y * 21, .12f, .12f, pearl);
        box(lift - Y * 21, {.95f, .87f, .95f}, neon(gold, 1.3f));
        box(tail + X * (side * 4), {4, 3.8f, 2.2f}, carbon);
        box(tip, {.72f, .72f, .72f}, neon(coral, 4));
        box(jib + V{side * 3, 3, 0}, {2.2f, 1.79f, 2.2f}, glass[2]);
        mast(jib, 15, ice, true);
        beam(jib + Y * 15, tail, .19f, .19f, pearl);
        beam(jib + Y * 15, lift, .19f, .19f, pearl);
    }

    void finial(V p, float w, float d, V tint, int kind) {
        const float r = std::min(w, d);
        const float h = kind == 0 ? 52.f : kind == 1 ? 36.f : 76.f;
        if (kind == 1) {
            // Communications exchanges with a flared platform and a nested
            // observation drum, recognizable at a distance even without neon.
            tier(p, r * .68f, r * .68f, h, .23f, alloy, .69f, 12);
            tier(p + Y * (h - 19), r * .82f, r * .82f, 5, .23f, glass[2], 1.28f, 16, true);
            tier(p + Y * (h - 14), r * 1.06f, r * 1.06f, 1, .23f, neon(tint), 1, 16);
            tier(p + Y * (h - 13), r * 1.08f, r * 1.08f, 4, .23f, pearl, .64f, 16);
            mast(p + Y * h, 47, ice, true);
            solid(p + Y * (h * .5f), {r * .64f, h * .5f, r * .64f});
            solid(p + Y * (h - 14), {r * .94f, 5, r * .94f});
            return;
        }
        if (kind == 0) {
            // Offset stepped crowns for the older industrial exchanges.
            const V step = p + V{w * .18f, .61f * h, d * .1f};
            tier(p, w * .79f, d * .68f, .61f * h, .18f, glass[2]);
            tier(step, w * .51f, d * .46f, .37f * h, .23f, glass[0]);
            solid(p + Y * (.305f * h), {.77f * w, .305f * h, .65f * d});
            solid(step + Y * (.185f * h), {.5f * w, .185f * h, .45f * d});
            tier(p + Y * (.61f * h - 2), .80f * w, .69f * d, 1.4f, .18f, neon(tint));
            tier(step + Y * (.37f * h - 2), .53f * w, .48f * d, 1.55f, .23f, neon(ice));
            mast(step + Y * (.37f * h), 22, coral);
            return;
        }
        tier(p, w * .72f, d * .72f, h, .24f, glass[3], .41f);
        solid(p + Y * (.29f * h), {.63f * w, .29f * h, .63f * d});
        solid(p + Y * (.79f * h), {.39f * w, .21f * h, .39f * d});
        for (float s : {-1.f, 1.f}) {
            const V foot = p + X * (w * s * .80f);
            const V top = p + X * (w * s * .27f) + Y * (h + 12 * s + 17);
            beam(foot, top, 1.87f, 2.55f, pearl);
            beam(foot - Z * 2.58f, top - Z * 2.58f, .58f, .66f, neon(tint, 2.66f));
            box(top, {.84f, 1, .84f}, neon(coral, 4));
        }
        for (int k = 0; k < 3; ++k) {
            const float f = .15f + .32f * float(k), ramp = .74f - .412f * f;
            tier(p + Y * (f * h), w * ramp, d * ramp, 1.58f, .24f, neon(tint, 1.86f));
        }
        mast(p + Y * h, 44, tint, true);
    }

    // Greenhouse beds and hydroponic lighting on the low sky gardens.
    void terrace(V p, float w, float d) {
        tier(p, w * .87f, d * .87f, 1.25f, .20f, carbon);
        tier(p + Y * 1.28f, w * .87f, d * .87f, .38f, .20f, neon(mint, 1.78f));
        for (float s : {-1.f, 1.f}) {
            const V bed = p + X * (s * .47f * w);
            const float half = d * .48f;
            box(bed + Y * 2, {.26f * w, .82f, half}, alloy);
            box(bed + Y * 2.84f, {.24f * w, .16f, half - .6f}, carbon);
            for (float edge : {-1.f, 1.f})
                box(bed + V{edge * .235f * w, 3.03f, 0}, {.16f, .14f, half - .66f}, neon(mint, 1.22f));
            for (int i = 0; i < 3; ++i) {
                const V stem = bed + Z * (float(i - 1) * half * .72f) + Y * 2.9f;
                const float h = randf(3.9f, 7.8f);
                const float spread = 1.47f + h * .12f;
                const Material foliage{{.036f, .20f + .014f * h, .17f}, .71f, 0, 0, 0};
                box(stem + Y * h * .5f, {.35f, h * .5f, .35f}, bronze);
                tier(stem + Y * (h * .42f), spread, spread, h * .55f, .35f, foliage, 1.45f, 8, true);
                tier(stem + Y * (h * .97f), spread * 1.45f, spread * 1.45f, h * .55f, .35f, foliage, .26f);
                const V fork = stem + V{s * (i == 1 ? -2.58f : 2.58f), h * .53f, std::sin(h) * 1.54f};
                beam(stem + Y * (h * .24f), fork, .22f, .22f, bronze);
                tier(fork, 1.45f, 1.52f, 1.47f, .46f, foliage, 1.32f, 8, true);
                tier(fork + Y * 1.47f, 1.92f, 2.f, 1.65f, .46f, foliage, .31f);
            }
            solid(bed + Y * 5.1f, {w * .25f, 5.f, half});
            light(bed + Y * 3, mint, 26, 47, Z * half, .72f, 3);
        }
    }

    void rooftopEdge(V p, float w, float d, V color, Material trim, bool round) {
        // Avoid solid "caps" from above. A central mechanical well nestles
        // inside the parapet; the outer race-facing edge carries marker lights.
        const float x = w * .57f, z = d * (round ? .74f : .91f);
        for (float s : {-1.f, 1.f}) {
            box(p + V{0, .72f, s * z}, {x, .64f, .65f}, trim);
            box(p + V{0, 1.38f, s * z}, {.72f * x, .091f, .18f}, neon(color, 1.72f));
            for (float t : {-1.f, 1.f}) {
                const V lamp = p + V{s * x, .6f, t * z};
                box(lamp, {.8f, 1, .8f}, alloy);
                box(lamp + Y * 1.32f, {.54f, .51f, .54f}, neon(coral, 3.4f));
            }
            if (!round)
                box(p + V{s * w * .84f, .55f, 0}, {.56f, .45f, .60f * d}, trim);
        }
        light(p + Y * 1.94f + Z * z, color, 24, 25, X * x, .32f, 3);
    }

    // Flush markings use a single skin. Under a rain film the reflected
    // sky between the painted treads should still come from the metal deck.
    void track(V hub, float r, float width, int steps, Material paint, float fill = 1) {
        for (int i = 0; i < steps; ++i) {
            const float a = float(i) * XM_2PI / float(steps);
            const float b = (float(i) + fill) * XM_2PI / float(steps);
            const V u{std::cos(a), 0, std::sin(a)}, v{std::cos(b), 0, std::sin(b)};
            face(hub + u * (r - width), hub + v * (r - width), hub + v * r, hub + u * r, paint);
        }
    }

    void intake(V hub, float r, V tint) {
        // Eight swept vanes over a recessed dark screen. The dimmer gaps
        // between vanes stay legible when the projected diameter is small.
        tier(hub, r, r, .23f, .20f, carbon, 1, 12);
        const V center = hub + Y * .28f;
        track(center, r, .082f * r, 16, neon(tint, 1.64f));
        for (int i = 0; i < 8; ++i) {
            const float a = XM_PI * .25f * float(i);
            const V u{std::cos(a), 0, std::sin(a)}, v{-u.z, 0, u.x};
            face(center + u * (.12f * r), center + v * (.13f * r) + u * (.12f * r),
                 center + u * (.72f * r) + v * (.46f * r), center + u * (.86f * r) + v * (.12f * r), pearl);
        }
        tier(center, r * .18f, r * .18f, .23f, .51f, alloy, .72f);
    }

    void landingPad(V p, float r) {
        tier(p, r, r, 1.1f, .2f, alloy, 1, 32);
        const V top = p + Y * 1.16f;
        track(top, r * .90f, .46f, 40, neon(gold));
        track(top, r * .98f, .51f, 28, neon(ice, 1.67f), .54f);
        // Four inset corner lights and a pair of lead-in bars.
        for (float k : {-1.f, 1.f}) {
            for (float t : {-1.f, 1.f})
                box(top + V{k * r * .72f, .26f, t * r * .72f}, {.48f, .36f, .48f}, neon(mint, 2.72f));
            for (float offset : {.75f, .64f})
                plate(top + Z * (k * r * offset), X * (.18f * r), Z * .29f, neon(gold, 1.9f));
            plate(top + X * (k * 3), X * .72f, Z * 5, neon(ice));
        }
        plate(top, X * 2.28f, Z * .65f, neon(ice));
        light(top + Y * 2.7f, gold, r * 1.25f, 23, Z * (r * .7f), .67f, 3);
    }

#include "CanalFoundry.inl"
    // High-volume seawater condensers identify the lower industrial roofs.
    // A single bounding box encloses the throat, deck and fan mechanism.
    void condenser(V p, float r, float height) {
        const V throat = p + Y * (height * .62f);
        const V lip = p + Y * height;
        tier(p, r, r, height * .62f, .2f, alloy, .62f, 12);
        tier(throat, r * .62f, r * .62f, height * .38f, .2f, bronze, 1.33f, 12);
        tier(throat - Y * .37f, r * .66f, r * .66f, .78f, .2f, neon(gold, 1.5f), 1, 12);
        intake(lip, r * .83f, gold);
        condenserFittings(p,r,height);
        solid(p + Y * (.5f * height), {r * .87f, .5f * height, r * .87f});
        for (float s : {-1.f, 1.f}) {
            const V base = p + X * (s * r);
            beam(base, throat + X * (s * r * .62f), .52f, .43f, pearl);
            box(base + Y * 1.5f, {1.53f, 1.5f, r * .74f}, alloy);
        }
    }

    // Off-axis receive dishes. The lip, feed and pedestal share an inclined
    // basis so the parabolic profile remains visible from below the skyline.
    void receiver(V p, float r, float side) {
        const V axis{.48f * side, .8f, .36f};
        const V tangent = unit(cross(Y, axis)), across = cross(tangent, axis);
        const V focus = p + axis * (.70f * r);
        for (int i = 0; i < 16; ++i) {
            const auto spoke = [&](int j) {
                const float a = float(j) * XM_PI / 8;
                return (tangent * std::cos(a) + across * std::sin(a)) * r;
            };
            const V u = spoke(i), v = spoke(i + 1);
            const V a = p + u * .15f, b = p + v * .15f;
            const V c = p + v + axis * (.23f * r), d = p + u + axis * (.23f * r);
            const V innerU = p + u * .56f + axis * (.07f * r);
            const V innerV = p + v * .56f + axis * (.07f * r);
            face(a, b, innerV, innerU, i % 2 ? pearl : alloy);
            face(innerU, innerV, c, d, i % 2 ? pearl : alloy);
            face(innerU, innerV, b, a, carbon);
            face(d, c, innerV, innerU, carbon);
            face(d, c, c - axis * .5f, d - axis * .5f, neon(ice, 1.76f));
            if (i % 4 == 0)
                beam(d, focus, .21f, .23f, pearl);
        }
        box(focus, {.69f, .68f, .69f}, neon(coral, 2));
        solid(p + axis * (.21f * r), {.94f * r, .58f * r, .95f * r});
    }

    // Illuminated clerestories with two stepped skylights. From the canal the
    // raised mullions read as a continuous facade with an asymmetric crown.
    void atrium(V p, float w, float d, float height, V tint, bool round) {
        tier(p, w, d, height, .22f, glass[round ? 4 : 2], .9f, round ? 12 : 8);
        tier(p + Y * (height - 1), w * .94f, d * .94f, 1.08f, .22f, neon(tint, 1.72f), 1, round ? 12 : 8);
        solid(p + Y * (.5f * height), {w * .94f, .5f * height, d * .94f});
        for (float s : {-1.f, 1.f}) {
            const V a = p + V{.31f * w * s, height + .12f, 0};
            const V ridge = a + Z * (d * .56f) + Y * 1.33f, toe = a - Z * (d * .56f);
            const V half = X * (.26f * w);
            face(ridge - half, ridge + half, toe + half, toe - half, glass[0]);
            face(ridge + half, ridge - half, ridge - half - Y * 1.33f, ridge + half - Y * 1.33f, alloy);
            for (int j = -1; j <= 1; ++j) {
                const V frame = half * float(j);
                beam(toe + frame, ridge + frame, .27f, .22f, pearl);
            }
            box(ridge, {.27f * w, .22f, .25f}, neon(ice, 1.33f));
        }
    }

    // The tallest west-bank offices catch rain on two inclined glass wings.
    // Each flows towards a common cistern in the central service spine.
    void collector(V p, float w, float d, float h, V tint) {
        tier(p, .24f * w, .69f * d, h, .22f, alloy);
        solid(p + Y * (.5f * h), {.24f * w, h * .5f, .69f * d});
        for (float s : {-1.f, 1.f}) {
            const V root = p + V{s * .17f * w, h, 0};
            const V tip = p + V{s * .80f * w, h * (2.06f - s * .48f), 0};
            const V across = Z * (d * .54f);
            const V normal = unit(cross(across, tip - root)) * s;
            block((root + tip) * .5f, (tip - root) * .5f, normal * .58f, across * s, glass[4]);
            beam(tip + across, tip - across, .65f, 1.02f, alloy);
            beam(tip + across + Y, tip - across + Y, .38f, .46f, neon(ice, 1.87f));
            for (int i = -4; i <= 4; ++i) {
                const V offset = across * (.25f * float(i)) + normal * .6f;
                beam(root + offset, tip + offset, .28f, .29f, pearl);
                if (i % 4 == 0) {
                    const V rafter = tip + offset;
                    beam(root + offset + Y * .3f, rafter + Y * .3f, .22f, .21f, neon(tint, 1.64f));
                    beam(rafter, p + V{s * w * .47f, 0, offset.z}, .46f, .55f, bronze);
                    solid(rafter - Y * (h * .27f), {.07f * w, .28f * h, .57f});
                }
            }
            for (float k : {.25f, .75f}) {
                const V q = root + (tip - root) * k;
                solid(q, {.18f * w, .28f * (tip.y - root.y) + .8f, .54f * d});
            }
        }
        light(p + Y * (h + 2), tint, 33, 86, Z * (.54f * d), 1.3f, 3);
    }

    void districtRoof(V p, float w, float d, float extra, V color, bool harbor, bool inland, int style) {
        const float r = std::min(w, d);
        const bool round = style == 2;
        const V tint = harbor ? gold : inland ? ice : color;
        for (float s : {-1.f, 1.f}) {
            const float edge = s * d * (round ? .72f : .83f);
            box(p + V{0, .48f, edge}, {w * .51f, .48f, .56f}, carbon);
            plate(p + V{0, 1.03f, edge}, X * (w * .40f), Z * .25f, neon(tint, 1.66f));
            box(p + V{s * w * .51f, 1.25f, edge}, {.53f, .63f, .53f}, neon(coral, 2.82f));
        }

        if (harbor) {
            condenser(p, r * .54f, extra + 4);
        } else if (inland && (style == 0 || style == 3)) {
            const float height = extra + 2;
            tier(p, w * .39f, d * .41f, height, .30f, alloy, .60f);
            solid(p + Y * (.5f * height), {w * .34f, .5f * height, d * .36f});
            receiver(p + Y * height, r * .54f, p.x < 0 ? 1.f : -1.f);
        } else if (extra > 0) {
            atrium(p, w * .59f, d * .53f, extra, tint, round);
        } else if (style == 1 || style == 3) {
            // Split heat-exchanger banks with a narrow, lit central catwalk.
            for (float s : {-1.f, 1.f}) {
                const V q = p + X * (s * w * .35f);
                const V half{w * .23f, 2.1f, d * .52f};
                box(q + Y * half.y, half, alloy);
                solid(q + Y * half.y, half);
                for (int i = -3; i <= 3; ++i)
                    plate(q + V{0, 4.27f, d * .136f * float(i)}, X * (w * .21f), Z * (d * .043f), carbon);
                box(q + V{-s * w * .23f, 4.35f, 0}, {.20f, .17f, d * .46f}, neon(tint, 1.43f));
            }
        } else {
            const float radius = r * .36f;
            tier(p, r * .66f, r * .66f, 3.85f, .4f, carbon, .86f, 12);
            solid(p + Y * 1.93f, {.53f * r, 1.93f, .53f * r});
            intake(p + Y * 3.86f, radius, color);
            track(p + Y * 3.92f, r * .49f, .68f, 14, neon(gold, 1.5f), .6f);
        }
    }

    void quayGallery(V p, float side, float span, V tint) {
        // Walkable eaves inside the podium's existing awning line. Narrow
        // mullions and handrails put a human scale on the lower canal walls.
        const V out = X * side;
        const float length = span * .76f;
        box(p + out * .84f, {1.13f, .34f, length}, alloy);
        box(p + V{0, 4.62f, 0} + out * .78f, {.98f, .35f, length}, carbon);
        box(p + out * 1.82f + Y * 4.56f, {.11f, .18f, length}, neon(tint, 1.55f));
        for (float y : {1.05f, 1.66f})
            box(p + out * 1.88f + Y * y, {.08f, .085f, length}, pearl);
        for (int i = -6; i <= 6; ++i) {
            const V station = p + Z * (length * float(i) / 6);
            box(station + out * .41f + Y * 2.28f, {.21f, 2.37f, .18f}, pearl);
            box(station + out * 1.85f + Y, {.11f, .74f, .085f}, alloy);
            if (i % 2 == 0) {
                beam(station - Y * 2, station + out * 1.86f, .21f, .25f, bronze);
                box(station + out * 1.97f, {.19f, .17f, .56f}, neon(ice, 2.32f));
            }
        }
    }

    void roof(V p, float w, float d, V color, int type) {
        // Rooftop mechanical penthouses, condenser fans, antennae and helipads.
        if (type == 0) {
            landingPad(p, .82f * std::min(w, d));
        } else {
            box(p + V{0, 3.5f, -.19f * d}, {w * .48f, 3.5f, d * .34f}, carbon);
            solid(p + V{0, 3.5f, -.19f * d}, {w * .48f, 3.5f, d * .34f});
            for (int i = 0; i < 6; ++i)
                box(p + V{float(i * 2) - 5, 7, -.19f * d}, {.57f, .32f, d * .3f}, pearl);
            for (float k : {-1.f, 1.f}) {
                const V hvac = p + V{k * .31f * w, 0, .35f * d};
                tier(hvac, 4, 4, 3, .2f, alloy, 1, 12);
                intake(hvac + Y * 3, 3.78f, color);
                const V conduit = hvac + X * (k * 4.37f);
                box(conduit + Y * 1.34f - Z * (d * .16f), {.41f, .44f, d * .21f}, bronze);
                box(conduit + Y * 1.74f, {.44f, .12f, .74f}, neon(gold, 1.87f));
            }
            mast(p + V{w * .32f, 7, -d * .22f}, randf(13, 37), color, true);
            if (type > 2)
                mast(p + V{0, 7, -d * .22f}, randf(8, 18), ice);
        }
    }

    // Narrow utility spine and the exposed fire-stair channels on long faces.
    void serviceStack(V base, float h, float depth, V right, V n, V color, int count) {
        const V half = Y * (.5f * h);
        const V p = base + half + n * depth;
        block(p, right * 3.6f, half, n * (-1.65f), carbon);
        block(p + n * 1.7f, right * .32f, half, n * (-.23f), neon(color, 1.8f));
        for (int i = 0; i < count; ++i) {
            const float level = (float(i) + .5f) / float(count);
            block(p + Y * ((level - .5f) * h) + n * 1.7f, right * 3.9f, Y * .44f, n * (-.64f), alloy);
        }
    }

    // The outer wards have little signage. Shallow service roofs, drain
    // channels and lit vents make their lengths readable from an aircraft.
    // The plant room occupies the same box as the old maintenance enclosure.
    void serviceRoof(V p, float w, float d, float h, int style, V tint, Material metal) {
        const V lamps = style == 1 ? gold : style == 3 ? ice : tint;
        const float span = w * .45f, depth = d * .42f;
        if (h > 0) {
            box(p + Y * (h * .5f), {span, h * .5f, depth}, metal);
            solid(p + Y * (h * .5f), {span, h * .5f, depth});
            for (float s : {-1.f, 1.f}) {
                const V edge = p + Z * (s * (depth + .11f));
                plate(edge + Y * (h * .67f), X * (-s * span * .92f), Y * .62f, neon(lamps, 1.21f));
            }
            // Silhouetted sawtooth ridge, with skylights facing the water.
            const V head = p + Y * (h + .075f);
            for (int j = -2; j <= 2; ++j) {
                const V q = head + X * (span * .36f * float(j));
                const V a = X * (span * .166f), ridge = Y * .82f, b = Z * (depth * .84f);
                face(q - a + b, q + a + b + ridge, q + a - b + ridge, q - a - b, j == 1 ? pearl : carbon);
                plate(q + a + ridge * .50f, Z * (.82f * depth), Y * .41f, j == 1 ? neon(ice, 1.4f) : alloy);
            }
        } else {
            const V hub = p + Y * .085f;
            const float r = .53f * std::min(w, d);
            if (style == 2 || style == 1) {
                // Low-profile radial exhaust grating.
                plate(hub, X * r, Z * r, carbon);
                track(hub + Y * .06f, r * .89f, 1.05f, 12, neon(lamps, 1.42f), .75f);
                for (int j = -2; j <= 2; ++j)
                    plate(hub + V{0, .12f, j * .22f * r}, X * (.54f * r), Z * .50f, pearl);
            } else {
                for (float s : {-1.f, 1.f}) {
                    const V plenum = hub + X * (s * .56f * r);
                    plate(plenum, X * (r * .41f), Z * (r * .99f), carbon);
                    for (int j = -3; j <= 3; ++j)
                        plate(plenum + V{0, .08f, j * .25f * r}, X * (r * .40f), Z * .5f, j == 1 ? neon(mint, 1.04f) : alloy);
                }
            }
        }
        for (float s : {-1.f, 1.f}) {
            // Broken walk lights trace a safe path around each service unit.
            const V r = p + V{.59f * s * w, .12f, 0};
            plate(r, X * .94f, Z * (.55f * d), carbon);
            plate(r + V{0, .07f, s * .14f * d}, X * .27f, Z * (.36f * d), neon(lamps, 1.4f));
            box(r + Z * (s * .57f * d) + Y * .46f, {.52f, .58f, .52f}, neon(coral, 2.1f));
        }
    }

    // At the shore, alternate the structure visible through the glazing.
    // Cladding is less than a metre deep and stays within the collision skin.
    void outerWall(V base, float w, float d, float h, int style, V tint, Material metal) {
        if (h < 65)
            return;
        const float level = h * randf(.41f, .74f);
        if (style == 2) {
            const V foot = base + Y * level;
            tier(foot, w + .64f, d + .64f, 4.22f, 0, metal, 1, 12, true);
            tier(foot + Y * .7f, w + .85f, d + .85f, .68f, 0, neon(tint, 1.5f), 1, 12);
            return;
        }
        const bool shoreX = std::abs(base.x) > std::abs(base.z);
        const float side = (shoreX ? base.x : base.z) < 0 ? -1.f : 1.f;
        const V n = (shoreX ? X : Z) * side;
        const V u = cross(n, Y);
        const float width = shoreX ? d : w;
        const float radius = shoreX ? w : d;
        const float cap = width * (style == 0 ? .73f : .81f);
        const V district = base - n * (radius + .19f);
        const V water = base + n * (radius + .19f);
        const V lightColor = style == 3 ? gold : tint;
        const Material line = neon(lightColor, 1.64f);

        // The outside face has solid louvers below the transfer floor.
        const V shoulder = water + Y * level;
        plate(shoulder, u * cap, Y * 3.66f, metal);
        plate(shoulder + n * .08f + Y * 2.72f, u * (.9f * cap), Y * .32f, line);
        for (int i = -2; i <= 2; ++i)
            plate(shoulder + n * .12f + Y * (.83f * i), u * (.93f * cap), Y * .21f, carbon);

        if (style == 0) {
            // Diagonal wind braces on the exposed face.
            for (int i = 0; i < 3; ++i) {
                V at = water + Y * ((i + .5f) * (.31f * h) + .024f * h) + n * .30f;
                const V diagonal = Y * (.155f * h) + u * ((i == 1 ? -1.f : 1.f) * (cap - 1));
                plate(at, u * 1.10f, diagonal, pearl);
                plate(at + n * .08f, u * .39f, diagonal, line);
            }
            for (float s : {-1.f, 1.f}) {
                const V blade = district + u * (s * .77f * cap) + Y * (.5f * h);
                plate(blade, u * -2.12f, Y * (.484f * h), metal);
                plate(blade - n * .12f, u * -.42f, Y * (.39f * h), line);
            }
        } else if (style == 1) {
            // Recessed service bays with staggered passenger lift lights.
            for (int i = -1; i <= 1; ++i) {
                const V lift = district + u * (float(i) * cap * .35f);
                plate(lift + Y * (.5f * h), u * -2.43f, Y * (.49f * h), carbon);
                plate(lift + Y * (.51f * h) - n * .11f, u * -1.70f,
                      Y * ((.36f + .08f * i) * h), alloy);
                plate(lift + Y * ((.51f + .08f * i) * h) - n * .19f, u * -.53f, Y * (.27f * h), line);
            }
        } else {
            // Metal aprons cover the shoulders of the broad industrial halls.
            for (int i = 0; i < 3; ++i) {
                const V band = district + Y * ((.28f + .32f * i) * h);
                plate(band, u * -cap, Y * 2.2f, carbon);
                plate(band - n * .15f, u * (-.93f * cap), Y * .58f, i == 2 ? line : bronze);
            }
            const V spine = district + u * (-.6f * cap) + Y * (.5f * h);
            block(spine, u * 3.72f, Y * (.48f * h), n * -.52f, metal);
            plate(spine - n * .63f, u * -.86f, Y * (.34f * h), neon(ice, 1.33f));
        }
    }

    // Four massing families: stepped setbacks, ribbed corporate shafts,
    // rounded towers with projecting galleries, and split industrial blocks.
    void addSteam(V p,V outward,int tenant,int design) {
        const V u=cross(outward,Y);
        const V primary=design%3==1?pink:design%3==2?lilac:coral;
        const V tint=primary*.77f+shopHue(tenant)*.23f;
        if(kitchens) kitchens->push_back({p,outward,tint,design*.713f});
        // Bent neon tubes sit below a projecting awning, with two fixtures
        // grazing the cooking vapour from opposite sides of the counter.
        for(float s:{-1.f,1.f}) {
            const V a=p+Y*1.174f+outward*1.01f+u*(2.38f*s);
            box(a,{.157f,.113f,.157f},carbon);
            box(a+outward*.14f-Y*.048f,{.096f,.074f,.096f},neon(s>0?cyan:tint,4.08f));
            const V b=a-Y*1.32f;
            beam(a-outward*.04f,b-outward*.04f,.066f,.056f,bronze);
            beam(a+outward*.025f,b+outward*.025f,.036f,.033f,neon(tint,2.95f));
            const V top=a+Y*.664f-outward*.195f;
            beam(top,top-u*(2.37f*s),.055f,.047f,neon(s<0?tint:cyan,3.1f));
            beam(top,a+Y*.16f,.057f,.045f,alloy);
        }
    }
#include "MarketStreet.inl"
#include "AvenueFace.inl"
#include "FacadeRelief.inl"
#include "CrownGallery.inl"

    void tower(int column, int row, float x, float z, bool nearRace) {
        const auto facadeBegin=mesh->vertices.size();
        seed = std::uint32_t(2015 + column) * 73856093u ^ std::uint32_t(row + 927) * 19349663u;
        hash();
        const float side = x < 0 ? -1.f : 1.f;
        const bool canal = std::abs(column) == 1 && z < 215 && z > -690;
        const bool core = nearRace || canal;
        const bool rim = std::max(std::abs(x), std::abs(z)) > 1050;
        int style = pick(core ? 5 : 4);
        const V tint = accents[pick(int(std::size(accents)))];
        const Material glazing = glass[pick(int(std::size(glass)))];
        const Material metal = pick(4) == 0 ? bronze : alloy;
        const float lotW = randf(30, 37), lotD = randf(31, 40);
        float h = randf(67, 218);
        if (pick(6) == 0)
            h *= 1.42f;
        if (rim)
            h *= .82f;
        // Stagger high-rise clusters instead of a homogeneous roofline.
        // The low docklands in the southwest contrast with the north skyline.
        const bool harbor = x < -445 && z < 0;
        const bool inland = z > 440 || x > 835;
        const bool exchange = (inland || x < -668) && (column * 13 + row * 7) % 9 == 0;
        const bool construction = harbor && (column + 5 * row) % 13 == 0;
        if (harbor)
            h *= .72f;
        if (inland)
            h *= 1.10f;
        if (exchange)
            h = randf(213, 314);
        if (x > 840 && std::abs(z) < 435)
            h *= 1.09f;
        // Leave sky visible behind the upper west hairpin. The former
        // antenna aligned with the gate even when the flight path was clear.
        if(column==-8 && row==2) h=134.f;
        if (canal) {
            // Hand-composed silhouette in the main approach. The shorter pair
            // leave a wedge of sky either side of the beacon, even at speed.
            const float heights[2][9] = {{149, 122, 157, 212, 142, 189, 105, 238, 136},
                                         {115, 160, 193, 203, 214, 122, 235, 174, 173}};
            h = heights[x > 0 ? 1 : 0][row + 7];
            style = (row + 7 + (x > 0 ? 3 : 0)) % 5;
        }
        const V p{x, 4.5f, z};
        const float pod = core ? randf(15, 28) : 12;
        const float w = lotW * randf(.74f, .94f), d = lotD * randf(.76f, .96f);
        const int sides = style == 2 ? (core ? 24 : 12) : 8;
        const float cut = style == 0 ? .23f : style == 3 ? .10f : .16f;
        // Base and street-level podium are merged into the outer skyline
        // proxies. Closer lots retain separate, physically solid overhangs.
        if (core) {
            tier(p, lotW, lotD, pod, .145f, pick(2) ? carbon : deck);
            tier(p + Y * (pod - 5), lotW + .27f, lotD + .27f, 3.7f, .145f, glass[0], 1, 8, true);
            tier(p + Y * (pod - .94f), lotW + .48f, lotD + .48f, .61f, .145f, neon(tint, 1.8f));
            solid(p + Y * (pod * .5f), {lotW, pod * .5f, lotD});
            if (canal)
                quayGallery(p + Y * (pod - 6.65f) + X * (-side * lotW), -side, lotD, tint);
        }
        const float podium = core ? pod : 0;
        const auto structuralSeed=seed;
        marketLot(column,row,p,core?lotW:w,core?lotD:d,podium,canal,core,tint,style==2 && !core);
        avenueFace(column,row,p+Y*podium,w,d,h-podium,style,canal,core,tint);
        seed=structuralSeed;
        const V base = p + Y * podium;
        const float span = h - podium;
        const float body = (style == 0 || style == 3) && !rim ? span * .70f : span;

        tier(base, w, d, body, cut, glazing, 1, sides);
        // Strictly inside the glazed shaft, including its chamfered
        // corners and the 12-sided version of the elliptical footprint.
        const V inset=V{w,0,d}*(sides==8?.855f:.666f);
        batches.back().occluders.push_back({base-inset+Y*.15f,base+inset+Y*(body-.15f)});
        const V shaft = base + Y * (body * .5f);
        if (style == 2) {
            // Three overlapping bands track an elliptical wall. A single
            // inscribed box would allow the craft to penetrate broadside.
            solid(shaft, {w * .75f, body * .5f, d * .75f});
            solid(shaft, {w * .99f, body * .5f, d * .36f});
            solid(shaft, {w * .36f, body * .5f, d * .99f});
        } else {
            solid(shaft, {w * .99f, body * .5f, d * .99f});
        }

        float tx = w, tz = d;
        if (body < span) {
            tx = w * (style == 0 ? .74f : .81f);
            tz = d * (style == 0 ? .77f : .91f);
            const float crown = span - body;
            tier(base + Y * body, tx, tz, crown, .20f, glazing);
            solid(base + Y * (body + crown * .5f), {tx, crown * .5f, tz});
            tier(base + Y * (body - .86f), w + .12f, d + .12f, .61f, cut, neon(tint, 1.65f));
        }
        const V top = p + Y * h;
        tier(top - Y * 1.6f, tx + .53f, tz + .53f, 2.f, cut, metal, 1, sides, true);
        tier(top - Y * 2.24f, tx + .21f, tz + .21f, .72f, cut, neon(tint, 2.85f), 1, sides);
        if (!core) {
            if (exchange || construction) {
                const V high = top + Y * .40f;
                rooftopEdge(high, tx, tz, tint, metal, style == 2);
                if (construction)
                    crane(high, side);
                else
                    finial(high, tx, tz, tint, pick(3));
            } else if (!rim && pick(4) == 0) {
                const V high = top + Y * .4f;
                rooftopEdge(high, tx, tz, tint, metal, style == 2);
                roof(high, tx, tz, tint, pick(4));
            } else {
                const float extra = pick(3) != 0 ? randf(4, 17) : 0;
                const V high = top + Y * .4f;
                if (rim) {
                    serviceRoof(high, tx, tz, extra, style, tint, metal);
                    if (extra > 0 && pick(3) == 0)
                        mast(high + Y * extra, randf(9, 38), tint, true);
                } else if (!inland && h > 242 && extra > 0) {
                    collector(high, tx, tz, extra, tint);
                } else if ((column == -3 && row == -5) || (style == 0 && (column + 3 * row) % 9 == 0)) {
                    terrace(high, tx, tz);
                } else {
                    const bool dock = harbor && style != 0;
                    const bool uplink = inland && !dock && (row + column * 3) % 2 == 0;
                    districtRoof(high, tx, tz, extra, tint, dock, uplink, style);
                    if (!dock && !(uplink && (style == 0 || style == 3)) && extra > 0 && pick(3) == 0)
                        mast(high + Y * extra, randf(9, 38), tint, true);
                    if (std::abs(x) < 620 && std::abs(z) < 710)
                        light(high + V{0, 3.51f, -.68f * tz}, dock ? gold : tint, 24, 33, X * (tx * .45f), .55f, 3);
                }
            }
            if (!rim && body > 64) {
                // Give exposed stories a mechanical transfer level. The
                // canopy throws a deep shadow and a strip of reflected light.
                const float level = body * (.36f + .11f * float(style));
                const V sill = base + Y * level;
                tier(sill, w + .86f, d + .86f, 3.1f, cut, carbon, 1, sides, true);
                tier(sill + Y * 2.56f, w + 1.05f, d + 1.05f, .42f, cut, neon(tint, 1.26f), 1, sides);
                if (style == 1 || style == 3) {
                    for (float s : {-1.f, 1.f}) {
                        const V support = sill + V{s * (w + .23f), 0, .46f * d};
                        box(support + Y * 1.42f, {.95f, 6.43f, 1.22f}, metal);
                        box(support + V{s, .5f, 0}, {.23f, 4.65f, .32f}, neon(ice, 1.42f));
                    }
                }
            }
            if (rim) {
                outerWall(base, w, d, body, style, tint, metal);
            } else if (style != 2) {
                const float stripe = .54f * w;
                for (float s : {-1.f, 1.f})
                    plate(base + V{stripe, body * .5f, s * (d + .14f)}, X * (-s * .59f), Y * (body * .43f),
                          neon(tint, 1.65f));
            }
            crownGallery(top,tx,tz,span,sides,column,row,tint);
            facadeRelief(column,row,base,w,d,body,style,core,canal,tint,sides,cut,facadeBegin);
            return;
        }
        rooftopEdge(top + Y * .40f, tx, tz, tint, metal, style == 2);
        const int feature = pick(12);
        if ((column == -2 && row == -3) || (column == 4 && row == 1) || (column == 7 && row == -6))
            crane(top + Y * .41f, side);
        else if ((column == -1 && row == 1) || (column == 2 && row == -5) || (column == 7 && row == -2))
            finial(top + Y * .41f, tx, tz, tint, 1);
        else if (feature == 1 || (feature == 2 && !canal))
            terrace(top + Y * .41f, tx, tz);
        else if (feature == 3 && !canal)
            finial(top + Y * .41f, tx, tz, tint, pick(3));
        else
            roof(top + Y * .41f, tx, tz, tint, pick(5));

        if (style == 2) {
            // wraparound, flared balconies
            for (float y = 12; y < body - 6; y += 19) {
                tier(base + Y * y, w + 1.6f, d + 1.6f, 1.48f, cut, metal, .972f, sides, true);
                tier(base + Y * (y + .25f), w + 1.8f, d + 1.8f, .4f, cut, neon(tint, 1.56f), 1, sides);
            }
        } else if (style == 1 || style == 4) {
            for (float s : {-1.f, 1.f}) {
                for (int j = -2; j <= 2; ++j) {
                    const float fx = float(j) * .375f;
                    const V pier = base + V{fx * w, body * .5f, s * d};
                    box(pier, {1.18f, body * .5f, 1.44f}, metal);
                    if (std::abs(j) == 2 || (style == 4 && j == 0))
                        box(pier + Z * (s * 1.51f), {.37f, body * .46f, .23f}, neon(tint, 2.08f));
                }
                serviceStack(base + Z * (d * .58f), body, w, Z * (-s), X * s, tint, 9);
                serviceStack(base - Z * (d * .58f), body, w, Z * (-s), X * s, tint, 9);
            }
            if (style == 4) {
                for (int j = 1; j < 4; ++j) {
                    const float y = body * (float(j) * .25f);
                    tier(base + Y * y, w + 1.8f, d + 1.8f, 3.2f, cut, carbon, 1, sides, true);
                    tier(base + Y * (y + 2.2f), w + 1.92f, d + 1.92f, .47f, cut, neon(ice, 1.33f));
                }
            }
        } else {
            // End frames and double-height belt trusses.
            for (float s : {-1.f, 1.f}) {
                for (float u : {-1.f, 1.f}) {
                    const V pier = base + V{u * w * .75f, body * .5f, s * d};
                    box(pier, {2.25f, body * .5f, 1.18f}, metal);
                    box(pier + Z * (s * 1.27f), {.48f, body * .47f, .20f}, neon(tint));
                }
                if (style == 3) {
                    const int bays = std::max(2, int(body / 32));
                    for (int j = 0; j < bays; ++j) {
                        const float bottom = body * float(j) / float(bays), rise = body / float(bays);
                        const float x0 = w * .73f * (j % 2 ? -1.f : 1.f);
                        const V start = base + V{x0, bottom, s * (d + 1.25f)};
                        const V end = start + V{-x0 * 2, rise, 0};
                        beam(start, end, .87f, .96f, metal);
                        beam(start + Z * s, end + Z * s, .14f, .18f, neon(tint, 1.48f));
                    }
                }
            }
            for (float y = 11; y < body - 7; y += 22)
                tier(base + Y * y, w + .8f, d + .8f, 1.59f, cut, metal, 1, sides, true);
        }

        // Advertising belongs to the architecture, with actual brackets, side
        // rails, and matching rect lights. IDs 0..5 tall, 6..10 wide, 11..15 square.
        constexpr auto cycle = [](int index, int count) { return (index % count + count) % count; };
        if (canal || pick(2) == 0) {
            const float signSide = nearRace && x > 230 && x < 540 ? -1.f : side;
            // A staggered tenancy plan keeps neighboring pylons distinct,
            // including the two fronts of the east turn visible side by side.
            constexpr int phase[] = {4, 0, 0, 3, 5, 1, 4, 0, 2, 5};
            const int id = cycle(row + 1 + phase[cycle(column + 2, 10)], 6);
            const float spanLimit = canal ? 81.f : 54.f + 2.f * float(pick(6));
            const float sh = std::min(body * .84f, spanLimit);
            const float sw = std::min(sh * .282f, 20.0f);
            const float angle = signSide * (canal ? .67f : 1.12f);
            const V a = base + V{-signSide * (w - 2.f), body * .53f, -d + 2};
            const V b = base + V{-signSide * (w + 2.8f), body * .53f, -d - 2.8f};
            for (float k : {-.34f, .34f}) {
                const V off = Y * (sh * k);
                const V root = a + off + V{signSide * 6, 0, 6};
                beam(root, b + off, .68f, .64f, alloy);
                beam(root - Y * 5.5f, b + off, .36f, .44f, bronze);
            }
            // The last two canal blocks have compact transit marquees,
            // opening the view to the harbor landmark from the starting line.
            if (canal && ((row == 0 && side > 0) || (row == 1 && side < 0))) {
                const V u{std::cos(angle), 0, -std::sin(angle)}, n = cross(Y, u);
                for (float k : {-1.f, 1.f}) {
                    const V guide = b + u * (k * sw * .38f);
                    block(guide - n * 1.75f, u * 1.3f, Y * (.44f * sh), n * (-.72f), alloy);
                    block(guide - n * .98f, u * .49f, Y * (.43f * sh), n * (-.16f), neon(tint, 1.84f));
                }
                sign(b, sw, sw, angle, side > 0 ? 12 : 13, false);
                solid(b - n, {.5f * sw + .86f, .44f * sh, 1.15f}, angle);
            } else {
                const int tenant=cycle(5*column+3*row,16);
                if ((canal && ((column==-1 && row==-3) || (column==1 && row==-2))) ||
                    (!canal && tenant%3==1)) {
                    const float w2=std::min(sw*1.28f,sh*.48f);
                    sign(b+Y*(.11f*sh),w2,w2*1.32f,angle,64+tenant);
                    const V u{std::cos(angle),0,-std::sin(angle)};
                    plate(b-Y*(.235f*sh),u*(w2*.49f),Y*(w2*.126f),neon(ice,1.54f),16+tenant);
                } else sign(b, sw, sh, angle, id);
            }
        }
        if (canal || pick(3) == 0) {
            const int id = 11 + cycle(2 * (row + column) + (column > 0 ? 3 : 1), 5);
            const float size = std::min((1.04f + .04f * float(pick(5))) * d, body * .47f);
            const int portrait=64+cycle(column*5+row*3,16);
            const bool exhibition=canal?(row+column)%3!=1:(id%2==1);
            sign(base + V{-side * (w + 2.6f), body * .61f, 0}, size, size*(exhibition?1.23f:1.f),
                 side * XM_PIDIV2, exhibition?portrait:id);
        }
        if (canal || pick(3) == 0) {
            const int id = 6 + cycle(row + 2 * column + 2, 5);
            const float width = lotW * (1.22f + .04f * float(pick(5)));
            const float board=std::min(14.f,pod-9.f);
            sign(p + V{0, 8.5f+board*.5f, -lotD - 1.8f}, width, board, 0, id);
        }
        light(p + V{-side * (lotW + 2), pod + 1.2f, 0}, tint, 35, 57, {0, 0, .63f * d}, .72f, 3);
        if (canal)
            light(base + V{-(w + 3) * side, body * .23f, 0}, tint, 65, 119, {0, body * .22f, 0}, .7f, 3);
        crownGallery(top,tx,tz,span,sides,column,row,tint);
        facadeRelief(column,row,base,w,d,body,style,core,canal,tint,sides,cut,facadeBegin);
    }

    // The port authority owns both fins. A pair of cast bronze vanes and
    // polished light guides replace the storefront advertising on the tower.
    void meridianMark(V p, float side) {
        solid(p + Z * .62f, {11.36f, 41.86f, .8f});
        box(p + Z * .62f, {11.36f, 41.86f, .60f}, carbon);
        for (float s : {-1.f, 1.f}) {
            box(p + X * (s * 10.8f), {.61f, 41.54f, .52f}, bronze);
            box(p + V{s * 9.2f, 0, -.25f}, {.31f, 40, .29f}, neon(ice, 1.78f));
        }
        const V hub = p - Z * .42f;
        for (int i = 0; i < 3; ++i) {
            const V a = hub + V{side * 7.8f, 18.f + float(i) * 7.4f, 0};
            const V b = a + V{-side * 15.6f, -6.5f, 0};
            beam(a, b, .48f, 2.f, bronze);
            beam(a - Z * .52f, b - Z * .52f, .19f, 1.23f, neon(i == 2 ? ice : gold, 2.56f));
        }
        for (int i = -2; i <= 2; ++i) {
            const float h = 21.f - 3.74f * std::abs(float(i));
            const V q = hub + V{float(i) * 3.1f, 7.f - h, 0};
            box(q, {.97f, h, .51f}, alloy);
            box(q - Z * .55f, {.53f, h, .21f}, neon(i == 0 ? ice : cyan, 1.94f));
        }
        light(p - Z * 2.5f, cyan, 76, 132, Z * -1, 10.5f, 2);
    }

    void beacon() {
        batch("Lighthouse / meridian");
        const V center{0, 4.5f, 440};
        const V right{1, 0, 0};
        // A split, tapered pair of fins frame the central cylindrical core.
        tier(center, 85, 85, 29, .28f, alloy);
        solid(center + Y * 14.5f, {80, 14.5f, 80});
        for (float y : {9.f, 12.f, 23.f})
            tier(center + Y * y, 85.5f, 85.5f, 1.2f, .28f, neon(gold));
        const V c = center + Y * 29;
        tier(c, 33, 33, 314, .1f, glass[4], .64f, 36);
        solid(c + Y * 157, {26, 157, 26});
        for (int i = 0; i < 18; ++i) {
            float y = 12.f + 16.f * float(i), r = 34 - .038f * y;
            tier(c + Y * y, r + 2, r + 2, 3, .1f, alloy, .98f, 36, true);
            tier(c + Y * (y - .56f), r + 1, r + 1, .84f, .1f, neon(ice), 1, 36);
        }
        for (float side : {-1.f, 1.f}) {
            const V p = c + right * (42 * side);
            tier(p, 24, 48, 217, .30f, glass[1], .73f);
            tier(p + Y * 217, 17.5f, 35, 75, .30f, alloy, .54f);
            solid(p + Y * 102, {20, 103, 41});
            solid(p + Y * 249, {16, 43, 30});
            for (float s : {-1.f, 1.f}) {
                const V blade = p + V{s * 11, 0, -47.7f};
                const V shoulder = p + V{s * 8, 217, -34.7f};
                const V tip = p + V{s * 3, 292, -18.9f};
                beam(blade, shoulder, 1.76f, 1.85f, pearl);
                beam(shoulder, tip, 1.76f, 1.85f, pearl);
                beam(blade - Z * 2, shoulder - Z * 2, .67f, .59f, neon(cyan, 3.1f));
                beam(shoulder - Z * 2, tip - Z * 2, .67f, .59f, neon(ice, 3.4f));
            }
            meridianMark(p + V{0, 97, -49}, side);
            light(p + V{0, 54, -54}, cyan, 98, 296, {0, 49, 0}, 1, 3);
            mast(p + Y * 292, 26, ice, true);
        }
        // The illuminated toroids are hollow, with an orbital maintenance
        // gallery around the crown and beveled radial steel supports.
        const V crown = c + Y * 294;
        tier(crown, 23, 23, 34, .1f, glass[2], .72f, 32);
        solid(crown + Y * 17, {21, 17, 21});
        tier(crown + Y * 33, 18, 18, 31, .1f, pearl, .26f, 24);
        solid(crown + Y * 48, {10, 16, 10});
        mast(crown + Y * 64, 39, ice, true);
        for (int k = 0; k < 3; ++k) {
            const float r = 85.f - 13.f * float(k), slope = -.22f;
            V o = crown + Y * (18.f - 11.f * float(k));
            ring(o, r, 5, 3, alloy, 48, slope, true);
            ring(o + Y * .34f, r + .17f, .33f, 1.54f, neon(k == 1 ? cyan : gold, 3.25f), 48, slope);
            for (int j = 0; j < 8; ++j) {
                const float a = XM_2PI * float(j) / 8.f;
                const V dir{std::cos(a), slope * std::cos(a), std::sin(a)};
                beam(o + dir * 16, o + dir * (r - 1), .94f, .94f, pearl);
                box(o + dir * r + Y * 3, {1.3f, 1.8f, 1.3f}, neon(ice));
            }
        }
        light(crown + V{0, 4, -45}, gold, 102, 331, {0, 0, -1}, 30, 2);
        ring(c + Y * 160, 72, 7, 11, alloy, 40, 0, true);
        ring(c + Y * 160, 72.4f, .7f, 1.2f, neon(cyan), 40);
        ring(c + Y * 163, 72.3f, .68f, 6.8f, glass[0], 40);
        ring(c + Y * 171, 72.4f, .7f, 1.2f, neon(ice), 40);
        meridianGallery(c);
    }

    // The two tram lines run north/south. Keep the chamfered shoes, cable
    // channels and enamel route badges inside the original pier footprint.
    void tramPier(V foot, float h, float halfWidth, V color) {
        const V base = foot - Y * h;
        const float width = halfWidth * .38f, neck = h * .51f;
        tier(base, width, 2, 1.23f, .23f, deck, .91f);
        tier(base + Y * 1.23f, width, 2, .27f, .21f, bronze);
        tier(base + Y * 1.50f, width - .19f, 1.78f, neck - 1.50f, .23f, alloy);
        tier(base + Y * neck, width, 2, .48f, .23f, pearl);
        tier(base + Y * (neck + .48f), .90f, 1.45f, h - neck - 1.90f, .27f, carbon);
        for (float s : {-1.f, 1.f}) {
            const V end = foot + X * (s * halfWidth * .89f) - Y * 1.75f;
            const V root = base + Y * (neck + .24f) + X * (s * .51f);
            box(end - X * (s * .34f), {.93f, .33f, 1.52f}, carbon);
            for (float side : {-1.f, 1.f}) {
                const V rib = Z * (side * 1.04f);
                beam(root + rib, end + rib, .22f, .64f, alloy);
                beam(root + rib * 1.22f, end + rib * 1.22f, .052f, .16f, bronze);
            }
            // A diamond within a diamond, repeated on the street and river
            // faces. Tint the light itself so the trim stays clean at night.
            const V badge = base + Y * 3.84f + X * (s * (width - .11f));
            const V u = Z * s, out = X * s;
            box(badge, {.084f, 2.32f, .68f}, carbon);
            plate(badge + out * .091f, (u + Y) * .31f, (Y - u) * .31f, neon(color * .56f, 1.26f));
            plate(badge + out * .10f, (u + Y) * .22f, (Y - u) * .22f, carbon);
            plate(badge + out * .11f, (u + Y) * .12f, (Y - u) * .12f, bronze);
            for (float edge : {-1.f, 1.f}) {
                box(badge + Z * (edge * 1.12f), {.09f, 2.33f, .083f}, pearl);
                plate(badge + out * .097f + Y * (edge * 1.47f), u * .05f, Y * .65f,
                      neon(color * .38f, 1.26f));
            }
            const V louver = base + Y * 3.87f + Z * (s * 1.85f);
            box(louver, {.69f, 1.61f, .085f}, carbon);
            for (int j = -2; j <= 2; ++j)
                box(louver + Z * (s * .09f) + Y * (.47f * j), {.62f, .074f, .052f},
                    j == 2 ? bronze : alloy);
        }
    }

#include "SkywayDetail.inl"
    // Elevated expressway and enclosed rail bridges. Positions describe the
    // center of the deck. Segment endpoints share y but may turn in XZ.
    void skyway(size_t idx,V color, bool quay = false) {
        const auto& span=CitySpans[idx];
        viaduct(span.a,span.b,span.halfWidth,color,span.rail,quay);
    }

    void viaduct(V a, V b, float halfWidth, V color, bool rail, bool quay) {
        const V span = b - a, axis = unit(span), normal = cross(Y, axis);
        const V p = (a + b) * .5f;
        const float length = norm(span);
        const float yaw = std::atan2(axis.x, axis.z);
        block(p, normal * halfWidth, Y * 1.42f, span * .5f, alloy);
        solid(p + Y * (rail ? 3.5f : .58f), {halfWidth, rail ? 5.f : 2.f, length * .5f}, yaw);
        if (rail) {
            block(p + Y * 5, normal * (halfWidth - .8f), Y * 3.35f, span * .5f, glass[0]);
            block(p + Y * 8.4f, normal * halfWidth, Y * .46f, span * .5f, alloy);
        } else {
            plate(p + Y * 1.46f, normal * (halfWidth - .18f), span * .5f, road);
            const int marks = int(length / 10);
            for (int j = 0; j < marks; ++j) {
                const V mark = a + span * ((float(j) + .5f) / float(marks)) + Y * 1.52f;
                plate(mark, normal * .15f, axis * 2.2f, neon(ice, 1.17f));
            }
        }
        for (float s : {-1.f, 1.f}) {
            const V edge = p + normal * (s * halfWidth);
            block(edge + Y * 1.72f, normal * .48f, Y * .67f, span * .5f, carbon);
            if (quay) {
                // Inset luminous faces. No white luminous underside facing the water.
                plate(edge + normal * (s * .49f) + Y * 2.12f, span * (s * .5f), Y * .093f,
                      neon(color * .69f, 1.32f));
                block(edge - Y * .74f, normal * .47f, Y * .33f, span * .5f, carbon);
                block(edge + Y * .81f, normal * .27f, Y * .105f, span * .5f, pearl);
            } else {
                block(edge + Y * 2.37f, normal * .53f, Y * .19f, span * .5f, neon(color, 2));
                block(edge - Y * .81f, normal * .56f, Y * .34f, span * .5f, neon(ice, 1.45f));
            }
            // Two service conduits, rail reflectors and cantilevered street lights.
            block(edge - Y * 1.48f + normal * (s * .26f), normal * .22f, Y * .23f, span * .5f, bronze);
            block(edge - Y * 1.48f - normal * (s * .47f), normal * .28f, Y * .27f, span * .5f, pearl);
            if (!rail) {
                plate(edge + Y * 1.54f - normal * (s * 1.04f), normal * .135f, span * .5f, neon(ice, 1.24f));
            }
            const int n = std::max(1, int(length / 11));
            for (int j = 0; j < n; ++j) {
                const V pier = edge + span * ((float(j) + .5f) / float(n) - .5f);
                if (rail) {
                    beam(pier - axis * 5 + Y * 2.4f, pier + axis * 5 + Y * 8, .43f, .42f, pearl);
                    if (quay) {
                        const V lip = pier + normal * (s * .49f) - Y * .74f;
                        const V wash = color * .76f + ice * .24f;
                        plate(lip, axis * (s * (j % 3 ? 4.54f : 2.62f)), Y * .095f,
                              neon(wash * (j % 3 ? .49f : .76f), 1.31f));
                        block(pier - axis * 5, normal * .50f, Y * 1.31f, axis * .14f, alloy);
                        // A transverse clamp spans both conduits. Its downlights
                        // fall between the columns, tucked into the service tray.
                        if (s > 0) {
                            const V rib = pier - axis * 5 - normal * halfWidth - Y * 1.55f;
                            block(rib, normal * (halfWidth + .51f), Y * .24f, axis * .27f, alloy);
                            plate(rib - Y * .25f, normal * 1.67f, axis * -.139f,
                                  neon((j % 3 ? ice : gold) * .58f, 1.26f));
                        }
                    }
                } else {
                    block(pier + Y * 3.37f, normal * .23f, Y * 1.01f, axis * .28f, pearl);
                    block(pier + Y * 4.4f, normal * .67f, Y * .28f, axis * .35f, neon(s > 0 ? gold : coral));
                    if (j % 4 == 0 && std::abs(pier.x) > 36 && p.y < 39) {
                        const V elbow = pier + Y * 7.9f;
                        const V head = elbow - normal * (s * 2.3f) + Y * 1.4f;
                        beam(pier + Y * 4.6f, elbow, .18f, .20f, alloy);
                        beam(elbow, head, .19f, .21f, alloy);
                        block(head, normal * 1.25f, Y * .24f, axis * .43f, neon(ice, 2.4f));
                        light(head - Y * .5f, ice, 14, 22);
                    }
                }
            }
            light(edge + normal * (s * 1.3f), color, 31, quay ? 38.f : 56.f, span * .45f, .56f, 3);
        }
        skywayBays(a,b,halfWidth,color,rail,quay);
        const int supports = int(length / 65);
        if (supports > 0 && p.y < 48) {
            for (int i = 0; i < supports; ++i) {
                const V foot = a + span * ((float(i) + .5f) / float(supports));
                if (std::abs(foot.x) < 39)
                    continue;
                const float h = foot.y - 4.5f;
                solid(foot - Y * (h * .5f), {halfWidth * .38f, h * .5f, 2}, yaw);
                if (quay) {
                    tramPier(foot, h, halfWidth, color);
                    continue;
                }
                skywayPier(foot,axis,normal,h,halfWidth,color);
                block(foot - Y * (h * .5f), normal * (halfWidth * .38f), Y * (h * .5f), axis * 2, carbon);
                for (float s : {-1.f, 1.f}) {
                    const V out = normal * (s * halfWidth);
                    beam(foot - Y * h * .49f, foot + out * .89f - Y * 1.2f, .97f, 1.02f, alloy);
                }
            }
        }
    }

    // The canal bridges need a legible underside for pilots skimming the
    // water. Two outward ribs support each span; the center remains open.
    void canalArch(float z, float y, float grade, float w, V color) {
        const V span = X + Z * grade;
        const V outward = unit(X * grade - Z);
        const V deckCenter{0, y, z};
        for (float side : {-1.f, 1.f}) {
            const V c = deckCenter + outward * (side * (w + .58f));
            const auto spring = [&](float t) { return c + span * (42.f * t) - Y * (2.45f + 7.9f * t * t); };
            for (int i = 0; i < 16; ++i) {
                const float t = float(i) * .125f - 1;
                const V a = spring(t), b = spring(t + .125f);
                beam(a, b, .81f, .82f, alloy);
                archJoint(a,b,outward,side,i,color);
                solid((a + b) * .5f, {2.71f, .81f + .5f * std::abs(a.y - b.y), .82f}, -std::atan(grade));
                const V edge = outward * (side * .91f);
                beam(a + edge, b + edge, .26f, .23f, neon(color, 2.07f));
                if (std::abs(t) > .24f)
                    beam(a, c + span * (42 * t + std::copysign(4.5f, t)) - Y * 1.2f, .34f, .43f, pearl);
                if (i % 2 == 0)
                    box(a + edge + Y * .53f, {.31f, .31f, .31f}, neon(ice, 3));
            }
            for (float s : {-1.f, 1.f}) {
                const V pier = c + span * (41.f * s);
                const V anchor = pier + Y * 21;
                archPierCladding(pier,color);
                box(pier + Y * 3.9f, {1.76f, 17.4f, 1.84f}, alloy);
                solid(pier + Y * 3.9f, {1.76f, 17.4f, 1.84f});
                box(anchor, {2.22f, 1.3f, 2.32f}, pearl);
                box(anchor + Y * 1.32f, {2.33f, .29f, 2.41f}, neon(color));
                box(pier + Y * 10 + outward * (side * 1.99f), {.51f, 8.67f, .45f}, neon(color, 2.1f));
                for (float f : {.45f, .7f, 1.f}) {
                    const V end = pier - span * (8.31f * s * f) + Y * 1.9f;
                    beam(anchor - Y * 2, end, .19f, .19f, pearl);
                }
                light(pier + outward * (side * 3) + Y * 8, color, 33, 62, Y * 10, .95f, 3);
            }
        }
    }

#include "LandmarkDetail.inl"

    // Distinct silhouettes on the northern skyline. The tall split hotel
    // above the East Gate has an enclosed double-deck express crossing.
    void gateHotel(V p) {
        for (float s : {-1.f, 1.f}) {
            const V towerBase = p + X * (45.5f * s);
            const float h = s > 0 ? 379.f : 330.f;
            hotelLobby(towerBase,h,s);
            tier(towerBase, 35, 39, 65, .24f, alloy);
            solid(towerBase + Y * 32.5f, {34, 32.5f, 38});
            const V top = towerBase + Y * h;
            tier(towerBase + Y * 65, 26, 27, h - 65, .20f, glass[s > 0 ? 2 : 4]);
            solid(towerBase + Y * (.5f * (h + 65)), {26, .5f * (h - 65), 27});
            for (float t : {-1.f, 1.f}) {
                const V sail = towerBase + V{s * 24, 0, t * 15};
                box(sail + Y * ((h + 28) * .5f), {3, (h + 28) * .5f, 4.5f}, pearl);
                solid(sail + Y * ((h + 28) * .5f), {3, (h + 28) * .5f, 4.5f});
                box(sail + V{s * 3.1f, .5f * h + 45, 0}, {.29f, .5f * h - 23, 1.76f}, neon(gold, 3.4f));
                box(sail + V{0, h + 27, 0}, {3.15f, .82f, 4.69f}, neon(coral, 3.7f));
                const V leg = towerBase + V{s * 14, 65, t * 27.22f};
                beam(leg, leg + Y * (h - 65), .71f, 1.5f, neon(ice, 2.65f));
            }
            for (float level : {69.f, 112.f, 198.f, 284.f, h - 3}) {
                tier(towerBase + Y * level, 26.85f, 28, 2.4f, .20f, bronze, 1, 8, true);
                tier(towerBase + Y * (level + .71f), 27.12f, 28.18f, 1, .20f, neon(gold, 2));
            }
            tier(top, 15, 24, 15, .32f, carbon, .89f);
            solid(top + Y * 7.5f, {15, 7.5f, 24});
            mast(top + Y * 15, s > 0 ? 42.f : 24.f, ice, true);
        }
        for (float y : {206.f, 299.f}) {
            const V hall = p + Y * y;
            box(hall, {21, 8.5f, 13}, glass[5]);
            solid(hall, {21, 9, 13.6f});
            for (float s : {-1.f, 1.f}) {
                box(hall + Y * (s * 8.5f), {22, .52f, 13.76f}, bronze);
                box(hall + V{0, -7.2f, s * 13.25f}, {21, .76f, .3f}, neon(gold, 2.5f));
                for (int i = -2; i < 2; ++i) {
                    const V foot = hall + V{float(i * 10), -8, 13.2f * s};
                    beam(foot, foot + V{5, 16, 0}, .52f, .52f, pearl);
                    beam(foot + V{10, 0, 0}, foot + V{5, 16, 0}, .52f, .52f, pearl);
                }
            }
            light(hall - Y * 11, gold, 66, 153, X * 18, 2, 3);
        }
    }

    // A narrow vertical core carries two flared observation decks. The
    // smaller ledges mark the elevator stops along the exposed trunk.
    void observatory(V p) {
        observatoryPlaza(p);
        tier(p, 34, 34, 118, .32f, glass[3], .74f, 16);
        solid(p + Y * 35, {29, 35, 29});
        solid(p + Y * 93, {25, 25, 25});
        tier(p + Y * 118, 14, 14, 243, 0, alloy, .72f, 16);
        solid(p + Y * 239.5f, {12, 121.5f, 12});
        for (int i = 0; i < 6; ++i) {
            const float a = float(i) * XM_PI / 3;
            const V side = {std::sin(a), 0, std::cos(a)};
            beam(p + Y * 118 + side * 14.1f, p + Y * 361 + side * 10.2f, .85f, 1.01f, neon(ice, 1.85f));
        }
        for (float y : {122.f, 170.f, 218.f, 266.f, 315.f}) {
            tier(p + Y * y, 16, 16, 5.4f, 0, carbon, 1, 16, true);
            tier(p + Y * (y + 3.7f), 16.2f, 16.2f, 1.42f, 0, neon(cyan), 1, 16);
        }
        for (int i = 0; i < 2; ++i) {
            const V base = p + Y * (i ? 341.f : 277.f);
            const float r = i ? 27.f : 39.f;
            orbitalGallery(base,r,i);
            tier(base, 13.5f, 13.5f, 13, 0, bronze, r / 13.5f, 24, true);
            tier(base + Y * 13, r, r, 11, 0, glass[4], .88f, 24);
            tier(base + Y * 11.21f, r, r, 1.85f, 0, neon(cyan, 2.1f), 1, 24, true);
            tier(base + Y * 24, r * .88f, r * .88f, 4, 0, alloy, .77f, 24);
            tier(base + Y * 21, r + 2, r + 2, 1.81f, 0, alloy, 1, 24, true);
            ring(base + Y * 22, r + 2.15f, 2.5f, 1.23f, neon(ice, 2.13f), 28);
            solid(base + Y * 16, {r * .73f, 12, r * .73f});
            solid(base + Y * 18, {r, 10, r * .38f});
            solid(base + Y * 18, {r * .38f, 10, r});
        }
        mast(p + Y * 369, 64, cyan, true);
        light(p + Y * 325, ice, 59, 148);
    }

    // The former pumping station at the west seawall. Its steel cooling
    // stacks and braced service catwalks identify the bend from either end.
    void waterWorks(V p) {
        waterFrontage(p);
        tier(p, 37, 40, 108, .13f, glass[4]);
        solid(p + Y * 54, {37, 54, 40});
        for (float y : {34.f, 80.f, 105.f}) {
            tier(p + Y * y, 37.6f, 40.9f, 2.2f, .13f, bronze, 1, 8, true);
            tier(p + Y * (y + .6f), 38, 41.2f, .88f, .13f, neon(gold, 1.85f));
        }
        for (float s : {-1.f, 1.f}) {
            const V base = p + V{18 * s, 108, -5};
            const float length = s < 0 ? 149.f : 178.f;
            stackGallery(base,length);
            tier(base, 15, 15, length, 0, alloy, .70f, 16);
            solid(base + Y * (length * .5f), {13, length * .5f, 13});
            for (int i = 0; i < 8; ++i) {
                const float a = .25f * float(i) * XM_PI;
                const V side = {std::sin(a), 0, std::cos(a)};
                beam(base + side * 14.88f, base + side * 10.68f + Y * length, .73f, .87f, bronze);
            }
            for (float f : {.16f, .52f, .72f, .95f, .99f}) {
                const V at = base + Y * (length * f);
                const float r = 16.2f - f * 4.5f;
                tier(at, r, r, 2.1f, 0, f > .9f ? neon(coral, 3.12f) : pearl, 1, 16, true);
            }
            ring(base + Y * length, 11.7f, 2.55f, .96f, neon(gold, 1.77f), 16);
        }
        for (float y : {145.f, 195.f, 231.f}) {
            const V bridge = p + V{0, y, 11};
            box(bridge, {24, 1, 4.1f}, alloy);
            solid(bridge, {24, 1.3f, 4.3f});
            for (float s : {-1.f, 1.f})
                box(bridge + V{0, 1.38f, s * 3.9f}, {24, .35f, .34f}, neon(ice, 1.55f));
        }
        for (float s : {-1.f, 1.f})
            condenser(p + V{17 * s, 108, 26}, 10.5f, 19);
    }

#include "TerminalDetail.inl"

    // Districts across the strait. Each sits on a separate quay whose
    // inward face is at least 2550 m from the origin. The entire assembly
    // lies beyond the 2400 m flight radius, including the sea-facing lights.
    // Varying the setbacks and peak heights leaves open shipping channels.
    void outerDistrict(float bearing, float shore, float ridge, V livery, int landmark) {
        const float a = XMConvertToRadians(bearing);
        const V along{std::cos(a), 0, -std::sin(a)}, out{std::sin(a), 0, std::cos(a)};
        const float width = std::min(766.f, shore * .248f);
        const V pier = out * shore;
        block(pier + out * 319, along * width, Y * 9, out * 319, deck);
        for (int j = -4; j <= 4; ++j) {
            const V quay = pier + along * (float(j) * width * .212f);
            plate(quay - out * .28f + Y * 5.8f, along * (width * .082f), Y * .96f, neon(livery, 1.63f));
        }
        // The front elevation is low along the working waterfront. Upper
        // stories cluster in two offset groups on the raised back streets.
        const float spacing = width * .20f;
        for (int r = 0; r < 4; ++r) {
            const float floor = 9 + 9 * float(r);
            if (r > 0)
                block(pier + out * (160.f * r + 79.f) + Y * (floor - 16.f),
                      along * width, Y * 16.f, out * 79.f, carbon);
            for (int i = 0; i < 10; ++i) {
                if (r == 2 && i == 3 && landmark)
                    continue;
                const float shift = (i - 4.5f) * spacing;
                const V base = pier + out * (r * 160.f + randf(64, 96)) +
                               along * (shift + randf(-.086f, .086f) * spacing) + Y * floor;
                const float strength = .70f + .30f * std::cos((i - 3.f) * 1.47f + .51f * r);
                const float h = randf(61, 126) + strength * randf(.53f, 1.02f) * ridge * (.10f + .28f * r);
                const float w = randf(.24f, .37f) * spacing, d = randf(33, 56);
                const int shape = pick(6);
                const auto pane = glass[pick(6)];
                const auto edge = pick(4) == 0 ? ice : livery;
                const auto m = shape == 1 ? bronze : alloy;
                const V c = base + Y * (.5f * h), top = base + Y * h;
                block(c, along * w, Y * (.5f * h), out * d, pane);
                const V faceCenter = c - out * (d + .55f);
                if (shape == 0 || shape == 3) {
                    // Vertical maintenance spine and two elevator banks.
                    block(faceCenter, along * (.18f * w), Y * (.5f * h), out * 2, m);
                    for (float s : {-1.f, 1.f})
                        plate(faceCenter + along * (s * .19f * w) - out * 2.12f,
                              along * .87f, Y * (.42f * h), neon(edge, 1.93f));
                } else {
                    for (float s : {-1.f, 1.f}) {
                        const V corner = faceCenter + along * (s * (w - 1.42f));
                        plate(corner, along * 1.44f, Y * (.49f * h), m);
                    }
                }
                const float extra = randf(.09f, .31f) * h;
                straitCrown(base,along,out,w,d,h,extra,shape,10*r+i,livery);
                if (shape < 3) {
                    const V cap = top + along * (w * .13f);
                    block(cap + Y * (extra * .5f), along * (w * .66f), Y * (.5f * extra), out * (.72f * d), pane);
                    block(cap + Y * (extra - .3f), along * (w * .68f), Y * 1.13f,
                          out * (.73f * d), neon(edge, 1.73f));
                } else if (shape == 3) {
                    const V cap = top + Y * extra;
                    for (float s : {-1.f, 1.f})
                        beam(top + along * (w * .67f * s), cap + along * (w * .12f * s), 2.8f, d * .34f, alloy);
                    block(cap, along * (w * .16f), Y * 1.5f, out * (d * .36f), bronze);
                    mast(cap, 34, edge);
                } else {
                    const V lintel = top - Y * 2 + along * (.16f * w);
                    plate(lintel - out * (d + 1), along * (.84f * w), Y * .88f, neon(edge, 1.95f));
                }
                if (r > 0 && shape != 1) {
                    const V transfer = c + Y * (h * .17f);
                    block(transfer, along * (w + 1.2f), Y * 4, out * (d + .7f), carbon);
                    plate(transfer - out * (d + 1.17f), along * (w * .95f), Y * 1.1f, neon(edge, 1.15f));
                }
            }
        }
        if (!landmark) return;

        // High antenna islands punctuate the skyline at long intervals.
        const V start = pier + out * 399 - along * (spacing * 1.5f) + Y * 27;
        const float h = ridge + 133;
        if (landmark == 1) {
            const V crown = start + Y * h;
            tier(start, 49, 49, h, 0, glass[2], .52f, 14);
            for (float level : {.48f, .74f, .96f}) {
                const V at = start + Y * (h * level);
                const float radius = 54 - 21 * level;
                tier(at, radius, radius, 8, 0, alloy, 1, 16, true);
                tier(at + Y * 6, radius + .4f, radius + .4f, 2.25f, 0, neon(livery, 3.23f), 1, 16);
            }
            tier(crown, 19, 19, 62, .19f, bronze, .23f);
            mast(crown + Y * 62, 68, gold);
        } else {
            for (float s : {-1.f, 1.f}) {
                const float span = h + s * 32;
                const V root = start + along * (s * 31);
                block(root + Y * (span * .5f), along * 19, Y * (span * .5f), out * 37, glass[1]);
                plate(root - out * 37.4f + along * (s * 16) + Y * (span * .50f), along * 1.67f,
                      Y * (span * .49f), neon(livery, 3.25f));
                block(root + Y * span, along * 20, Y * 1.26f, out * 39, neon(ice, 2.91f));
                mast(root + Y * (span + 1), 46, livery);
            }
            for (float f : {.45f, .83f}) {
                block(start + Y * (f * h), along * 48, Y * 9, out * 38, bronze);
                plate(start + Y * (f * h - 7) - out * 39, along * 48, Y * 1.67f, neon(livery, 2.7f));
            }
        }
    }

    void farShore() {
        // Split the geometry into western and eastern banks to keep each
        // draw small enough for 16 bit indices and local ray-tracing bounds.
        seed = 0x17b943c1u;
        batch("Strait / western islands");
        outerDistrict(-158, 2820, 232, coral, 0);
        outerDistrict(-126, 2560, 317, ice, 2);
        outerDistrict(-95, 2670, 241, cyan, 1);
        outerDistrict(-62, 3170, 312, gold, 0);
        outerDistrict(-30, 2700, 210, lilac, 1);
        batch("Strait / eastern islands");
        outerDistrict(1, 2610, 262, coral, 0);
        outerDistrict(32, 2970, 188, ice, 0);
        outerDistrict(62, 2680, 346, cyan, 2);
        outerDistrict(95, 2570, 235, gold, 1);
        outerDistrict(127, 2910, 301, pink, 0);
        outerDistrict(161, 2620, 193, mint, 0);
    }

    // A barrel vault encloses each of the two shuttle sheds south of the
    // expressway. Narrow, raised steel ribs divide the glass into six bays.
    void shuttleShed(V base, V trim) {
        platformArcade(base,trim);
        constexpr float half = 32.f;
        box(base + Y * 9, {half, 9, 10}, deck);
        box(base + Y * 12, {half + .3f, 5, 10.3f}, glass[4]);
        box(base + Y * 18, {half + .6f, 1, 10.8f}, alloy);
        solid(base + Y * 9.5f, {half + .5f, 9.5f, 10.6f});
        const V eave = base + Y * 19;
        const auto arc = [=](int i) {
            const float t = float(i) * .2f - 1;
            return eave + V{0, 9 * (1 - t * t), 10.5f * t};
        };
        for (int i = 0; i < 10; ++i) {
            const V a = arc(i), b = arc(i + 1);
            const V u = X * half;
            face(b - u, b + u, a + u, a - u, i == 4 || i == 5 ? pearl : glass[0]);
            for (float s : {-1.f, 1.f}) {
                const V c = a + u * s, d = b + u * s;
                const V ca{c.x, eave.y - .1f, c.z}, da{d.x, eave.y - .1f, d.z};
                if (s > 0)
                    face(c, d, da, ca, glass[2]);
                else
                    face(d, c, ca, da, glass[2]);
            }
            for (int k = -3; k <= 3; ++k) {
                const V at = X * (float(k) * (half / 3.f));
                beam(a + at, b + at, .40f, .37f, std::abs(k) == 3 ? neon(trim, 2.35f) : alloy);
            }
        }
        // Narrow the collision envelope in steps toward the crown, so a
        // pilot grazing the low eaves can still clear the curved roof.
        solid(eave + Y * 2.5f, {half + .35f, 2.5f, 9.8f});
        solid(eave + Y * 6.7f, {half + .35f, 1.7f, 6.2f});
        solid(eave + Y * 8.7f, {half + .35f, .6f, 3.3f});
        for (float s : {-1.f, 1.f}) {
            box(eave + V{0, 9, s * 2.12f}, {half, .33f, .46f}, neon(ice, 2.12f));
            box(eave + V{0, -.85f, s * 10.92f}, {half, .53f, .25f}, neon(trim));
            for (int i = -2; i <= 2; ++i) {
                const V bay = base + V{float(i) * 12.4f, 3.32f, s * 10.16f};
                box(bay, {4.86f, 3.28f, .31f}, carbon);
                box(bay + Y * 3.32f, {4.91f, .23f, .44f}, neon(i == 1 ? mint : gold, 1.87f));
            }
        }
    }

    void transferHall(float x, bool west) {
        const V color = west ? gold : mint;
        const V p{x, 4.5f, -451};
        // The street platforms are taller on the east end. The walkways
        // stay above the street lamps and below the two 57 m taxi lanes.
        const float h = west ? 33.f : 42.f;
        const int sides = west ? 24 : 8;
        tier(p, 33, 36, 11, .23f, alloy, 1, sides);
        tier(p + Y * 11, 27, 30, h - 13, .23f, glass[west ? 5 : 4], 1, sides);
        tier(p + Y * (h - 2), 31, 34, 2, .23f, carbon, 1, sides, true);
        for (float level : {10.f, h - 1.4f})
            tier(p + Y * level, level < 11 ? 33.4f : 31.4f, level < 11 ? 36.4f : 34.4f,
                 .87f, .23f, neon(color, 2.45f), 1, sides);
        auto volume = [&](float bottom, float height, float rx, float rz) {
            const V mid = p + Y * (bottom + .5f * height);
            if (west) {
                solid(mid, {rx * .73f, .5f * height, rz * .73f});
                solid(mid, {rx, .5f * height, rz * .38f});
                solid(mid, {rx * .38f, .5f * height, rz});
            } else
                solid(mid, {rx, .5f * height, rz});
        };
        volume(0, 11, 33, 36);
        volume(11, h - 13, 27, 30);
        volume(h - 2, 2, 31, 34);
        if (west) {
            landingPad(p + Y * h, 23);
            solid(p + Y * (h + .56f), {21, .56f, 21});
        } else {
            for (float s : {-1.f, 1.f}) {
                const V bank = p + V{s * 14, h, 0};
                box(bank + Y * 1.45f, {10, 1.45f, 23}, alloy);
                for (float j : {-1.f, 1.f})
                    intake(bank + V{0, 2.92f, j * 11}, 8.2f, j < 0 ? ice : color);
                solid(bank + Y * 1.7f, {10, 1.7f, 23});
            }
        }
        const V stop{x, 4.5f, -578};
        tier(stop, 28, 11, 10, .23f, deck);
        tier(stop + Y * 10, 25, 10, h - 12, .15f, glass[1]);
        tier(stop + Y * (h - 2), 27, 11, 2, .18f, pearl, 1, 8, true);
        tier(stop + Y * (h - 2.1f), 27.25f, 11.22f, .77f, .18f, neon(color));
        solid(stop + Y * 5, {28, 5, 11});
        solid(stop + Y * ((h + 8) * .5f), {25, (h - 12) * .5f, 10});
        solid(stop + Y * (h - 1), {27, 1, 11});
        const V hall{x, h + .25f, -524};
        box(hall, {6, 3.16f, 44.5f}, glass[0]);
        solid(hall, {6.44f, 3.92f, 44.5f});
        for (float s : {-1.f, 1.f}) {
            box(hall + Y * (s * 3.5f), {6.5f, .46f, 44.5f}, alloy);
            box(hall + V{s * 5.97f, 3.96f, 0}, {.55f, .32f, 44.5f}, neon(color, 2.65f));
            box(stop + V{s * 16, h + .18f, 0}, {7, .18f, 6.5f}, carbon);
            box(stop + V{s * 16, h + .4f, 0}, {6.2f, .19f, .62f}, neon(ice, 2.25f));
            for (int j = 0; j < 10; ++j) {
                const V start = hall + V{s * 6.11f, 0, -44.5f + 8.9f * j};
                const V dy = Y * (j % 2 ? -3.2f : 3.2f);
                beam(start - dy, start + dy + Z * 8.9f, .34f, .37f, pearl);
            }
        }
        light(hall - Y * 4.7f, color, 31, 75, Z * 41, .55f, 3);
    }

    void southTerminal() {
        // Infill the empty interchange lots without using the tower RNG.
        batch("South terminal / shuttle concourse");
        skyway(0, gold);
        transferHall(91, true);
        transferHall(364, false);
        concourseGallery(91,33,gold,true);
        concourseGallery(364,42,mint,false);
        shuttleShed({182, 4.5f, -577}, cyan);
        shuttleShed({273, 4.5f, -577}, gold);
        // Seawater cooling plant flanking the east approach.
        southCoolingPlant();
    }

    void waterfront() {
        batch("Seawall / west and east decks");
        for (float side : {-1.f, 1.f}) {
            V mid{side * 789.5f, -1, 0}, ext{746.5f, 5.5f, 1536};
            box(mid, ext, deck);
            solid(mid, ext);
            // Multilayer quay with lower piped service level and lamp islands.
            box({side * 43, 1, -663}, {.52f, 3.42f, 873}, alloy);
            const V col = side < 0 ? pink : cyan;
            // The high-water line is continuous. Dark breaks between the
            // lower markers keep a rhythm in the reflection at skimming height.
            box({side * 42.41f, 1.75f, -663}, {.16f, .21f, 873}, carbon);
            box({side * 42.42f, 3.8f, -663}, {.16f, .116f, 873}, neon(col * .72f, 1.43f));
            for (int j = 0; j < 82; ++j) {
                const float z = -1414.f + float(j) * 20;
                const V c{side * 44.7f, 4.5f, z};
                seawallBay(c,side,col,j);
                box(c + Y * 3.15f, {.24f, 3.15f, .24f}, pearl);
                beam(c + Y * 5, c + V{side * 1.6f, 6.5f, 0}, .23f, .27f, alloy);
                box(c + V{side * 2, 6.5f, 0}, {1, .18f, .49f}, neon(ice));
                box(c + V{-side * 2.22f, -2.7f, 0}, {.73f, 2.58f, 1.8f}, carbon);
                box(c + V{-side * 3, -.42f, 0}, {.18f, .19f, 1.35f}, neon(gold * .81f, 1.7f));
                if (j > 0)
                    plate({side * 42.23f, 1.75f, z - 10}, Z * (-side * (j % 2 ? 6.8f : 4.3f)),
                          Y * .103f, neon((col * .39f + ice * .19f), 1.46f));
                if (j % 2 == 0)
                    light(c + V{-side * 3.5f, -.45f, 0}, col, 28, 45, {0, 0, 17}, .48f, 3);
            }
        }
        box({0, -1, 873}, {43, 5.5f, 663}, deck);
        solid({0, -1, 873}, {43, 5.5f, 663});
        // Dedicated flyway underpasses flank the central waterway.
        batch("Quay tram / bridgeworks");
        skyway(1, pink, true);
        skyway(2, cyan, true);
        skyway(3, cyan);
        skyway(4, lilac);
        constexpr float redDeck = 19.f; // Clear the canopy silhouette in the low canal approach.
        skyway(5, coral);
        canalArch(-221 + 183.f * 32 / 371, redDeck, 32.f / 371, 7, coral);
        skyway(6, cyan);
        canalArch(48 - 169.f * 37 / 375, 19, -37.f / 375, 5, cyan);
        skyway(7, cyan);
        skyway(8, ice);
        // The causeway continues into the eastern basin, below checkpoint level.
        batch("East interchange / maglev");
        skyway(9, gold);
        skyway(10, gold);
        skyway(11, gold);
        skyway(12, cyan);
        skyway(13, pink);
        skyway(14, lilac);
        // Approach pylons on both sides of the thermal trench.
        for (float s : {-1.f, 1.f}) {
            for (int i = 1; i < 8; ++i) {
                const V p{540.f + 42.f * s - (i == 1 && s < 0 ? 12.f : 0.f), 4.5f, -338.f + float(i) * 63};
                const float h = 96 + 19 * std::cos(float(i) * .71f);
                eastApproachPylon(p,h,s,i);
            }
        }
    }

#include "Crossings.inl"
#include "Pavement.inl"
#include "NorthPromenade.inl"

    void streets() {
        batch("Surface arteries");
        // Flush road skins stay above the analytic deck. The center lines are
        // separate low-cost quads, so the wet asphalt remains continuous.
        auto avenue = [&](V a, V b, float width) {
            const V span = b - a, axis = unit(span), right = cross(Y, axis);
            const V p = (a + b) * .5f;
            plate(p, right * width, span * .5f, road);
            const int n = int(norm(span) / 14);
            for (int i = 0; i < n; ++i) {
                const V q = a + span * ((float(i) + .5f) / float(n));
                const bool across=std::abs(axis.x)>.5f;
                const float offset=across?std::abs(q.x-91.f*(std::floor(q.x/91.f)+.5f)):std::abs(q.z-100.f*std::round(q.z*.01f));
                if(offset<12.4f) continue;
                plate(q + Y * .04f, right * .109f, axis * 2.78f, neon(gold, .84f));
                for (float s : {-1.f, 1.f})
                    plate(q + Y * .03f + right * (s * (width - .6f)), right * .091f, axis * 6.6f, Material{{.51f,.61f,.77f},.35f,.1f,.17f,30});
            }
        };
        for (int i = -16; i <= 16; ++i) {
            const float x = 91.f * (float(i) + .5f);
            if (std::abs(x) > 60 && std::abs(x)<1450)
                avenue({x, 4.53f, -1536}, {x, 4.53f, 1536}, 6.3f);
            const float z = 100.f * float(i);
            if(std::abs(z)>1510) continue;
            for (float s : {-1.f, 1.f})
                avenue({s * 43.f, 4.55f, z}, {s * 1536, 4.55f, z}, 8.2f);
        }
        avenue({540, 4.53f, -600}, {540, 4.53f, 300}, 14.5f);
        avenue({70, 4.55f, -511}, {469, 4.55f, -511}, 9);
    }

public:
    Builder(std::vector<CityMeshEntry>& geometry, std::vector<WorldCollider>& obstacles,
            std::vector<SceneLight>& lighting, std::vector<KitchenSteam>* burners=nullptr)
        : batches(geometry), solids(obstacles), lights(lighting), kitchens(burners) {}

    void build() {
        waterfront();
        streets();
        crosswalks();
        beacon();
        // The clear lots trace the two bends of the eastern flying circuit.
        // The ±91 m columns directly face the canal. Unoccupied lots matter:
        // the course must remain navigable both under and over each span.
        for (int col = -16; col <= 16; ++col) {
            if (col == 0)
                continue;
            batch("Avenue " + std::to_string(col));
            for (int row = -15; row < 15; ++row) {
                if (col == 6 && row >= -6 && row <= 2)
                    continue;
                if (col >= 1 && col <= 5 && (row == -6 || row == 2))
                    continue;
                if (std::abs(col) == 1 && (row == 3 || row == 4))
                    continue;
                if (col == 5 && (row == 1 || row == -4 || row == -5))
                    continue;
                if ((col == 1 || col == 4) && row == -5)
                    continue;
                const float x = 91.f * float(col);
                const float rebate = col >= 2 && col <= 5 ? (row == 3 ? 16.f : row == 4 ? 8.f : 0.f) : 0.f;
                const float z = 50.f + 100.f * float(row) + rebate;
                const bool onRace = (col >= -2 && col <= 7 && row >= -7 && row <= 3);
                if (row == 7 && (col == 11 || col == 12)) {
                    if (col == 11)
                        gateHotel({x + 45.5f, 4.5f, z});
                } else if (col == -5 && row == 11) {
                    observatory({x, 4.5f, z});
                } else if (col == -14 && row == -5) {
                    waterWorks({x, 4.5f, z});
                } else {
                    tower(col, row, x, z, onRace);
                }
            }
        }
        farShore();
        southTerminal();
        lampRows();
        sidewalks();
        northBoulevard();
        if (solids.size() >= 4096)
            throw std::runtime_error("City collider budget exceeded");
    }
};
} // namespace ww::skyline
