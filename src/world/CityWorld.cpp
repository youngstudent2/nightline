#include "CityWorld.h"
#include "Metropolis.h"
#include "IslandField.h"
#include "../assets/GltfLoader.h"
#include "../core/Json.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace ww {
namespace fs = std::filesystem;

namespace {
fs::path ResolveAssetPath(const fs::path& relPath) {
    std::error_code ec;
    if (relPath.is_absolute() && fs::exists(relPath, ec)) return relPath;
    wchar_t exeBuf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
    fs::path probe = fs::path(exeBuf).parent_path();
    for (int depth = 0; depth < 6 && !probe.empty(); ++depth) {
        fs::path candidate = probe / relPath;
        if (fs::exists(candidate, ec)) return candidate;
        probe = probe.parent_path();
    }
    if (fs::exists(relPath, ec)) return relPath;
    throw std::runtime_error("Cannot locate asset file: " + Utf8(relPath.native()));
}

std::string ReadTextFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) throw std::runtime_error("Cannot open text file: " + Utf8(p.native()));
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

XMFLOAT3 ReadVec3(const JsonValue* val, XMFLOAT3 fallback = {}) {
    if (!val || !val->IsArray() || val->AsArray().size() < 3) return fallback;
    const auto& a = val->AsArray();
    return {a[0].AsFloat(fallback.x), a[1].AsFloat(fallback.y), a[2].AsFloat(fallback.z)};
}

XMFLOAT4 QuatFromYaw(float yaw) {
    XMFLOAT4 q{};
    XMStoreFloat4(&q, XMQuaternionRotationAxis(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), yaw));
    return q;
}
} // namespace

CityWorld::CityWorld() {
    skyline::Builder(meshes_,colliders_,lights_,&kitchens_).build();
    searchlights_.push_back({{0,430,440},{.48f,.83f,1},76});
    windTunnels_ = {
        {{0,71,-208},{0,0,1},21,83,15},
        {{540,55,-41},{0,0,-1},18,93,16}
    };
    // Canonical CLI perspectives for repeatable GPU profiling.
    vistas_ = {
        {"aerial",22.5f,{-433,404,-729},{64,101,126},{-424,392,-702},.55f},
        {"canal",22.5f,{0,79,-405},{0,78,120},{0,75,-390},0},
        {"east",21.0f,{540,61,85},{540,50,-190},{540,56,67},XM_PI},
        {"canyon",23.0f,{310,115,285},{85,99,285},{294,111,285},-XM_PIDIV2},
        {"spire",22.4f,{-9,129,65},{0,227,440},{-9,130,85},0},
        {"dusk",17.9f,{396,278,-517},{-60,135,310},{384,268,-498},-.48f},
        {"ocean",22.2f,{-389,86,-1720},{0,101,-1220},{-376,83,-1702},.66f},
        {"market",22.5f,{-135,12,-427},{-139,10,-329},{-135,9,-412},0},
        {"lantern",22.5f,{31,11,-386},{62,9,-349},{40,8,-376},.69f},
        {"weststreet",22.5f,{-773,12,-428},{-772,11,-322},{-773,9,-412},0},
        {"broadway",22.5f,{354,14,-299},{176,11,-301},{338,11,-299},-XM_PIDIV2},
        {"kitchen",22.5f,{-136.7f,7.32f,-360.2f},{-127.5f,6.9f,-354.1f},{-136.5f,9.7f,-377},0},
        {"racer",22.5f,{8,78,-374},{0,75,-390},{0,75,-390},0}
    };
    BuildOceanMesh();
    BuildBirdMeshAndSeeds();
}

CityWorld::CityWorld(const fs::path& manifestPath) {
    LoadManifest(ResolveAssetPath(manifestPath));
    BuildOceanMesh();
    BuildBirdMeshAndSeeds();
}

void CityWorld::LoadManifest(const fs::path& manifestPath) {
    const JsonValue root = ParseJson(ReadTextFile(manifestPath));
    if (!root.IsObject()) throw std::runtime_error("Invalid city_manifest.json root object");

    if (const auto* meshArr = root.Find("meshes"); meshArr && meshArr->IsArray()) {
        for (const auto& item : meshArr->AsArray()) {
            const auto* idVal = item.Find("id");
            const auto* pathVal = item.Find("path");
            if (!idVal || !pathVal) continue;

            const fs::path glbPath = ResolveAssetPath(fs::path(pathVal->AsString()));
            GltfLoadOptions opts{};
            opts.decodeBaseColorTexture = false;
            opts.bakeMetallicRoughnessToVertices = false;
            opts.decodePbrTextures = false;
            const GltfModel model = LoadGltfModel(glbPath, opts);

            CityMeshEntry entry{};
            entry.id = idVal->AsString();
            entry.backCull = item.Find("backCull") ? item.Find("backCull")->AsBool(true) : true;
            entry.mesh.vertices.reserve(model.vertices.size());
            for (const auto& gv : model.vertices) {
                const bool emissiveMat = gv.cyberMat >= 6 && gv.cyberMat <= 12;
                const XMFLOAT4 col = emissiveMat
                    ? XMFLOAT4{gv.emissive.x, gv.emissive.y, gv.emissive.z, gv.color.w}
                    : gv.color;
                entry.mesh.vertices.push_back({
                    gv.position,
                    gv.normal,
                    gv.uv,
                    col,
                    {gv.roughness, gv.metallic, gv.emissiveStrength, static_cast<float>(gv.cyberMat)}
                });
            }
            entry.mesh.indices = model.indices;
            meshes_.push_back(std::move(entry));
        }
    }

    if (const auto* colArr = root.Find("colliders"); colArr && colArr->IsArray()) {
        for (const auto& item : colArr->AsArray()) {
            WorldCollider c{};
            c.kind = ColliderKind::Box;
            c.a = ReadVec3(item.Find("center"));
            c.b = ReadVec3(item.Find("halfExtents"), {1.0f, 1.0f, 1.0f});
            const float yaw = item.Find("yaw") ? item.Find("yaw")->AsFloat(0.0f) : 0.0f;
            c.rotation = QuatFromYaw(yaw);
            c.materialTag = item.Find("materialTag") ? item.Find("materialTag")->AsUInt(2u) : 2u;
            colliders_.push_back(c);
        }
    }

    if (const auto* tunArr = root.Find("windTunnels"); tunArr && tunArr->IsArray()) {
        for (const auto& item : tunArr->AsArray()) {
            WindTunnel wt{};
            wt.center = ReadVec3(item.Find("center"));
            wt.axis = ReadVec3(item.Find("axis"), {0.0f, 0.0f, 1.0f});
            wt.radius = item.Find("radius") ? item.Find("radius")->AsFloat(20.0f) : 20.0f;
            wt.length = item.Find("length") ? item.Find("length")->AsFloat(44.0f) : 44.0f;
            wt.boostStrength = item.Find("boostStrength") ? item.Find("boostStrength")->AsFloat(16.0f) : 16.0f;
            windTunnels_.push_back(wt);
        }
    }

    if (const auto* lightArr = root.Find("lights"); lightArr && lightArr->IsArray()) {
        for (size_t i = 0; i < lightArr->AsArray().size(); ++i) {
            const auto& item = lightArr->AsArray()[i];
            SceneLight l{};
            l.position = ReadVec3(item.Find("position"));
            l.radius = item.Find("radius") ? item.Find("radius")->AsFloat(35.0f) : 35.0f;
            l.color = ReadVec3(item.Find("color"), {0.1f, 0.9f, 1.0f});
            l.intensity = item.Find("intensity") ? item.Find("intensity")->AsFloat(8.0f) : 8.0f;
            l.direction = ReadVec3(item.Find("direction"), {0.0f, -1.0f, 0.0f});
            l.sizeParam = item.Find("sizeParam") ? item.Find("sizeParam")->AsFloat(0.0f) : 0.0f;
            float kindVal = 0.0f;
            if (const auto* kv = item.Find("kind")) {
                if (kv->IsNumber()) {
                    kindVal = kv->AsFloat(0.0f);
                } else {
                    const std::string& ks = kv->AsString();
                    if (ks == "spot") kindVal = 1.0f;
                    else if (ks == "rect") kindVal = 2.0f;
                    else if (ks == "tube") kindVal = 3.0f;
                }
            }
            const float nw = item.Find("nightWeight") ? item.Find("nightWeight")->AsFloat(0.95f) : 0.95f;
            const float flk = item.Find("flicker") ? item.Find("flicker")->AsFloat(0.02f) : 0.02f;
            const float phase = std::fmod(l.position.x * 0.71f + l.position.y * 0.31f + l.position.z * 1.13f, XM_2PI);
            l.params = {nw, flk, phase, kindVal};
            lights_.push_back(l);
        }
    }

    if (const auto* slArr = root.Find("searchlights"); slArr && slArr->IsArray()) {
        for (const auto& item : slArr->AsArray()) {
            SearchlightAnchor sl{};
            sl.position = ReadVec3(item.Find("position"));
            sl.color = ReadVec3(item.Find("color"), {0.16f, 0.92f, 1.0f});
            sl.intensity = item.Find("intensity") ? item.Find("intensity")->AsFloat(40.0f) : 40.0f;
            searchlights_.push_back(sl);
        }
    }

    if (const auto* vistaArr = root.Find("vistas"); vistaArr && vistaArr->IsArray()) {
        for (const auto& item : vistaArr->AsArray()) {
            CityVista v{};
            v.name = item.Find("name") ? item.Find("name")->AsString() : "vista";
            v.hour = item.Find("hour") ? item.Find("hour")->AsFloat(22.5f) : 22.5f;
            v.pos = ReadVec3(item.Find("pos"));
            v.target = ReadVec3(item.Find("target"));
            v.witchPos = ReadVec3(item.Find("witchPos"));
            v.witchYaw = item.Find("witchYaw") ? item.Find("witchYaw")->AsFloat(0.0f) : 0.0f;
            vistas_.push_back(v);
        }
    }
}

void CityWorld::BuildOceanMesh() {
    // 14 km camera-following polar radial ocean grid (high vertex density near island & canal!).
    constexpr unsigned rings = 360;
    constexpr unsigned sectors = 328;
    ocean_.vertices.reserve((rings + 1u) * (sectors + 1u));
    for (unsigned r = 0; r <= rings; ++r) {
        const float t = static_cast<float>(r) / static_cast<float>(rings);
        const float radius = .0025f*t + .9975f*std::pow(t, 3.05f); // Normalized [0..1], scaled by 14,000 m in Ocean.hlsl
        for (unsigned s = 0; s <= sectors; ++s) {
            const float a = (XM_2PI * static_cast<float>(s%sectors)) / static_cast<float>(sectors);
            ocean_.vertices.push_back({
                {radius * std::cos(a), 0.0f, radius * std::sin(a)},
                {0.0f, 1.0f, 0.0f},
                {t, static_cast<float>(s) / static_cast<float>(sectors)},
                {1.0f, 1.0f, 1.0f, 1.0f},
                {0.08f, 0.0f, 0.0f, 0.0f}
            });
        }
    }
    ocean_.indices.reserve(rings * sectors * 6u);
    for (unsigned r = 0; r < rings; ++r) {
        for (unsigned s = 0; s < sectors; ++s) {
            const uint32_t a = r * (sectors + 1u) + s;
            const uint32_t b = a + sectors + 1u;
            // DirectX LH clockwise winding for +Y upward normal
            // At the pole only the outer edge spans a triangle.
            if (r != 0) {
                ocean_.indices.push_back(a);
                ocean_.indices.push_back(a + 1u);
                ocean_.indices.push_back(b);
            }
            ocean_.indices.push_back(a + 1u);
            ocean_.indices.push_back(b + 1u);
            ocean_.indices.push_back(b);
        }
    }
}

void CityWorld::BuildBirdMeshAndSeeds() {
    // Sleek faceted cyberpunk aero-spinner + glowing twin aft light-trail ribbons (extra.x = 0 hull, 1 headlight, 2 trail)
    const auto pushTri = [&](XMFLOAT3 a, XMFLOAT3 b, XMFLOAT3 c, XMFLOAT4 col, float partTag, float ua = 0.0f, float ub = 0.0f, float uc = 0.0f) {
        XMFLOAT3 n{};
        XMStoreFloat3(&n, XMVector3Normalize(XMVector3Cross(
            XMLoadFloat3(&b) - XMLoadFloat3(&a), XMLoadFloat3(&c) - XMLoadFloat3(&a))));
        const uint32_t base = static_cast<uint32_t>(bird_.vertices.size());
        bird_.vertices.push_back({a, n, {ua, 0.0f}, col, {partTag, 0.0f, 0.0f, 0.0f}});
        bird_.vertices.push_back({b, n, {ub, 0.5f}, col, {partTag, 0.0f, 0.0f, 0.0f}});
        bird_.vertices.push_back({c, n, {uc, 1.0f}, col, {partTag, 0.0f, 0.0f, 0.0f}});
        bird_.indices.push_back(base);
        bird_.indices.push_back(base + 1u);
        bird_.indices.push_back(base + 2u);
    };
    const auto pushQuad = [&](XMFLOAT3 a, XMFLOAT3 b, XMFLOAT3 c, XMFLOAT3 d, XMFLOAT4 col, float partTag,
                              float u0 = 1.0f, float u1 = 0.0f) {
        pushTri(a, b, c, col, partTag, u0, u0, u1);
        pushTri(a, c, d, col, partTag, u0, u1, u1);
    };

    const XMFLOAT4 hull{0.05f, 0.06f, 0.09f, 1.0f};
    const XMFLOAT4 canopy{0.10f, 0.24f, 0.38f, 1.0f};
    const XMFLOAT4 headCol{0.68f, 0.96f, 1.00f, 1.0f};
    const XMFLOAT4 trailCol{1.00f, 1.00f, 1.00f, 1.0f};

    // Faceted stealth spinner wedge fuselage (nose +2.2m, aft -1.8m)
    const XMFLOAT3 nose{0.0f, 0.02f, 2.25f};
    const XMFLOAT3 fl{-0.82f, -0.10f, 0.95f}, fr{0.82f, -0.10f, 0.95f};
    const XMFLOAT3 al{-0.96f, -0.12f, -1.75f}, ar{0.96f, -0.12f, -1.75f};
    const XMFLOAT3 topF{0.0f, 0.42f, 0.35f}, topA{0.0f, 0.36f, -1.55f};
    const XMFLOAT3 botC{0.0f, -0.32f, -0.25f};

    pushTri(nose, fr, topF, canopy, 0.0f);
    pushTri(nose, topF, fl, canopy, 0.0f);
    pushQuad(fl, topF, topA, al, hull, 0.0f);
    pushQuad(topF, fr, ar, topA, hull, 0.0f);
    pushTri(al, topA, ar, hull, 0.0f);
    pushTri(nose, botC, fr, hull, 0.0f);
    pushTri(nose, fl, botC, hull, 0.0f);
    pushTri(fl, al, botC, hull, 0.0f);
    pushTri(fr, botC, ar, hull, 0.0f);

    // Twin forward headlight strips
    for (float sx : {-0.55f, 0.55f}) {
        pushQuad({sx - 0.16f, -0.02f, 2.15f}, {sx + 0.16f, -0.02f, 2.15f},
                 {sx + 0.18f,  0.08f, 1.90f}, {sx - 0.18f,  0.08f, 1.90f}, headCol, 1.0f);
    }
    // Twin rear thruster HDR light-streak ribbons tapering from z=-1.75 (uv.x=1) to z=-11.5 (uv.x=0)
    for (float sx : {-0.58f, 0.58f}) {
        pushQuad({sx - 0.12f, 0.04f, -1.75f}, {sx + 0.12f, 0.04f, -1.75f},
                 {sx + 0.03f, 0.02f, -11.5f}, {sx - 0.03f, 0.02f, -11.5f}, trailCol, 2.0f, 1.0f, 0.0f);
        pushQuad({sx, -0.08f, -1.75f}, {sx, 0.16f, -1.75f},
                 {sx,  0.05f, -11.5f}, {sx, -0.01f, -11.5f}, trailCol, 2.0f, 1.0f, 0.0f);
    }

    birds_.resize(BirdCount);
    for (unsigned i = 0; i < BirdCount; ++i) {
        const unsigned lane = i % 4u;
        const unsigned slotInLane = i / 4u;
        const float phase = std::fmod(
            (static_cast<float>(slotInLane) + 0.35f * static_cast<float>((i * 7u) % 3u) / 3.0f) / 32.0f, 1.0f);
        const float angle = XM_2PI * phase;
        birds_[i] = {
            {260.0f * std::cos(angle), 120.0f + float(lane) * 35.0f, 260.0f * std::sin(angle)},
            lane,
            {-std::sin(angle) * 48.0f, 0.0f, std::cos(angle) * 48.0f},
            phase,
            0.90f + 0.32f * static_cast<float>(i % 4u) / 3.0f,
            i % 3u,
            0.0f, 0.0f
        };
    }
}
} // namespace ww
