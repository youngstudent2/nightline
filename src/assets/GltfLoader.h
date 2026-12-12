#pragma once
#include "../core/Types.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>

namespace ww {

struct GltfTexture {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> rgba8; // sRGB RGBA8, row-major top-to-bottom (glTF UV (0,0) = top-left).
    bool valid = false;

    [[nodiscard]] XMFLOAT4 SampleRaw(XMFLOAT2 uv) const;
    [[nodiscard]] XMFLOAT4 SampleLinear(XMFLOAT2 uv) const;
};

struct GltfVertex {
    XMFLOAT3 position{};
    XMFLOAT3 normal{0.0f, 1.0f, 0.0f};
    XMFLOAT2 uv{};
    XMFLOAT4 color{1.0f, 1.0f, 1.0f, 1.0f}; // Linear sRGB vertex color / material albedo.
    std::array<uint16_t, 4> joints{0, 0, 0, 0};
    XMFLOAT4 weights{0.0f, 0.0f, 0.0f, 0.0f};
    float roughness = 0.72f;
    float metallic = 0.0f;
    XMFLOAT3 emissive{0.0f, 0.0f, 0.0f};
    float emissiveStrength = 1.0f;
    bool hasBaseColorTex = false;
    bool hasVertexColor = false;
    uint8_t celKind = 0; // 0=default, 1=cloth, 2=skin, 3=face, 4=hair, 5=eye, 6=gold, 7=hat
    uint8_t cyberMat = 0; // 0=concrete, 1=metal, 2=asphalt, 3=glass, 4=wafuu_wood, 5=vermilion, 6=neon, 7=billboard, 8=hologram, 9=sakura, 10..12=led_video_0..2
};

struct GltfNode {
    std::string name;
    int parent = -1;
    std::vector<int> children;
    bool hasMatrix = false;
    XMFLOAT4X4 matrix{}; // Stored in DirectXMath row-vector layout (memory-identical to glTF col-major).
    XMFLOAT3 translation{0.0f, 0.0f, 0.0f};
    XMFLOAT4 rotation{0.0f, 0.0f, 0.0f, 1.0f}; // glTF quaternion (x, y, z, w).
    XMFLOAT3 scale{1.0f, 1.0f, 1.0f};
    int mesh = -1;
    int skin = -1;
};

struct GltfSkin {
    std::string name;
    std::vector<int> joints;
    std::vector<XMFLOAT4X4> inverseBind; // DirectXMath row-vector layout.
    int skeletonRoot = -1;
};

struct GltfBounds {
    XMFLOAT3 min{0.0f, 0.0f, 0.0f};
    XMFLOAT3 max{0.0f, 0.0f, 0.0f};

    [[nodiscard]] XMFLOAT3 Size() const {
        return {max.x - min.x, max.y - min.y, max.z - min.z};
    }
    [[nodiscard]] XMFLOAT3 Center() const {
        return {(min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f, (min.z + max.z) * 0.5f};
    }
};

struct GltfSubmesh {
    uint32_t indexOffset{}, indexCount{};
    int materialIndex = -1;
    float roughnessFactor = 1, metallicFactor = 1;
    XMFLOAT3 emissiveFactor{};
    // glTF texture indices in normal, metallic-roughness, occlusion, emissive order.
    std::array<int,4> textureIndices{-1,-1,-1,-1};
    bool hasNormalTex{}, hasMetallicRoughnessTex{}, hasOcclusionTex{}, hasEmissiveTex{};
};

struct GltfModel {
    std::vector<GltfSubmesh> submeshes;
    GltfTexture normalTexture, metallicRoughnessTexture, occlusionTexture, emissiveTexture;
    std::array<int,4> primaryPbrIndices{-1,-1,-1,-1};
    std::unordered_map<int,GltfTexture> additionalPbrTextures;
    [[nodiscard]] const GltfTexture* PbrTexture(int textureIndex) const;
    std::vector<GltfVertex> vertices; // Indexed unique vertices in glTF right-handed scene space.
    std::vector<uint32_t> indices;    // Triangle-list indices (count is a multiple of 3).
    std::vector<GltfNode> nodes;      // Scene node hierarchy (for skinning & sockets).
    std::vector<GltfSkin> skins;
    int activeSkin = -1;
    GltfTexture baseColorTexture;     // Primary decoded sRGB RGBA8 baseColorTexture (1x1 white if untextured).
    bool hasBaseColorTexture = false;
    GltfBounds bounds;                // Exact AABB in glTF space (rest-skinned if skinned).
    std::string sourcePath;

    [[nodiscard]] size_t TriangleCount() const { return indices.size() / 3; }
    [[nodiscard]] bool HasSkin() const {
        return activeSkin >= 0 && activeSkin < static_cast<int>(skins.size()) &&
               !skins[activeSkin].joints.empty();
    }
    [[nodiscard]] int FindNode(std::string_view name) const;
};

struct GltfLoadOptions {
    bool decodeBaseColorTexture = true;
    bool bakeMetallicRoughnessToVertices = true;
    bool decodePbrTextures = true;
};

// Loads a binary glTF 2.0 (.glb) or JSON glTF 2.0 (.gltf) model using pure C++20 + Windows WIC.
[[nodiscard]] GltfModel LoadGltfModel(const std::filesystem::path& path, const GltfLoadOptions& options = {});

// Builds a DirectXMath row-vector rotation matrix matching right-handed glTF quaternion (x, y, z, w).
[[nodiscard]] XMMATRIX GltfQuatToRowMatrix(XMFLOAT4 q);

// Evaluates local transform matrix for a glTF node (row-vector convention: S * R * T).
[[nodiscard]] XMMATRIX GltfNodeLocalMatrix(const GltfNode& node);

// Computes global scene-space transforms for all nodes in the model.
void ComputeGltfRestWorldMatrices(const GltfModel& model, std::vector<XMFLOAT4X4>& outWorld);

// Computes exact AABB over a set of vertices.
[[nodiscard]] GltfBounds ComputeGltfBounds(std::span<const GltfVertex> vertices);

// Aligns an arbitrary broomstick model via PCA so the thin handle points along +Z, thick bristles
// trail along -Z, total length matches targetLength, cross-section is scaled by radialScale,
// shaft centers near y=0, and front tip is at handleTipZ.
// Operates in glTF right-handed coordinates (+Y up, +Z forward).
void NormalizeBroomGltf(GltfModel& broom, float targetLength = 2.40f, float handleTipZ = 1.02f,
                        float radialScale = 0.68f);

// Normalizes a static (unskinned) character model so feet sit at y=0, centered in X/Z, height = targetHeight.
void NormalizeStaticCharacterGltf(GltfModel& model, float targetHeight = 1.68f);

// Decodes a PNG/JPEG/BMP/etc. image file into RGBA8 using Windows WIC.
[[nodiscard]] GltfTexture DecodeImageFileWic(const std::filesystem::path& path);

} // namespace ww
