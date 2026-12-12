#pragma once
#include "../core/Types.h"
#include "SceneLight.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <ostream>
#include <span>
#include <string>
#include <vector>

namespace ww {
struct WorldVertex {
    XMFLOAT3 position, normal;
    XMFLOAT2 uv;
    XMFLOAT4 color, extra; // extra = {roughness, metallic, emissiveStrength, cyberMatTag}
};
static_assert(sizeof(WorldVertex) == 64);

struct WorldMesh {
    std::vector<WorldVertex> vertices;
    std::vector<std::uint32_t> indices;
};

struct CityOccluder { XMFLOAT3 low, high; };

struct CityMeshEntry {
    std::string id;
    WorldMesh mesh;
    bool backCull = true;
    std::vector<CityOccluder> occluders{};
};

struct BirdState {
    XMFLOAT3 pos; std::uint32_t flockId;
    XMFLOAT3 vel; float wingPhase;
    float scale; std::uint32_t colorType;
    float bank, padding;
};
static_assert(sizeof(BirdState) == 48);

enum class ColliderKind : std::uint32_t { Capsule, Box };

struct WorldCollider {
    ColliderKind kind = ColliderKind::Box;
    XMFLOAT3 a{};                  // Capsule start or Box center
    XMFLOAT3 b{};                  // Capsule end or Box half-extents
    XMFLOAT4 rotation{0, 0, 0, 1}; // Quaternion for Box orientation
    float radius = 1.0f;
    std::uint32_t materialTag = 2; // 0=wood, 1=stone/concrete, 2=building/metal
};

struct WindTunnel {
    XMFLOAT3 center{};
    XMFLOAT3 axis{};
    float radius = 18.0f;
    float length = 44.0f;
    float boostStrength = 16.0f;
};

struct SearchlightAnchor {
    XMFLOAT3 position{};
    XMFLOAT3 color{0.16f, 0.92f, 1.0f};
    float intensity = 40.0f;
};

struct KitchenSteam {
    XMFLOAT3 origin, outward, tint;
    float seed;
};

struct CityVista {
    std::string name;
    float hour = 22.5f;
    XMFLOAT3 pos{};
    XMFLOAT3 target{};
    XMFLOAT3 witchPos{};
    float witchYaw = 0.0f;
};

class CityWorld {
public:
    static constexpr unsigned BirdCount = 384;

    CityWorld();
    explicit CityWorld(const std::filesystem::path& manifestPath);

    [[nodiscard]] const std::vector<CityMeshEntry>& Meshes() const { return meshes_; }
    [[nodiscard]] const WorldMesh& OceanMesh() const { return ocean_; }
    [[nodiscard]] const WorldMesh& BirdMesh() const { return bird_; }
    [[nodiscard]] std::span<const BirdState> InitialBirds() const { return birds_; }
    [[nodiscard]] std::span<const WorldCollider> Colliders() const { return colliders_; }
    [[nodiscard]] std::span<const WindTunnel> WindTunnels() const { return windTunnels_; }
    [[nodiscard]] std::span<const KitchenSteam> Kitchens() const { return kitchens_; }
    [[nodiscard]] std::span<const SceneLight> Lights() const { return lights_; }
    [[nodiscard]] std::span<const SearchlightAnchor> Searchlights() const { return searchlights_; }
    [[nodiscard]] std::span<const CityVista> Vistas() const { return vistas_; }

private:
    void BuildOceanMesh();
    void BuildBirdMeshAndSeeds();
    void LoadManifest(const std::filesystem::path& manifestPath);

    std::vector<CityMeshEntry> meshes_;
    WorldMesh ocean_, bird_;
    std::vector<BirdState> birds_;
    std::vector<WorldCollider> colliders_;
    std::vector<WindTunnel> windTunnels_;
    std::vector<SceneLight> lights_;
    std::vector<KitchenSteam> kitchens_;
    std::vector<SearchlightAnchor> searchlights_;
    std::vector<CityVista> vistas_;
};
} // namespace ww
