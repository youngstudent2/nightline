#include "GltfLoader.h"
#include "../core/Json.h"
#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <variant>

namespace ww {
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

namespace {

// JsonValue / JsonParser live in src/core/Json.h.

// ---------------------------------------------------------------------------
// File, Base64, Color & Windows WIC helpers
// ---------------------------------------------------------------------------
fs::path Utf8ToPath(std::string_view utf8) {
    if (utf8.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (size <= 0) return fs::path(utf8.begin(), utf8.end());
    std::wstring wide(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), size);
    return fs::path(std::move(wide));
}

std::vector<uint8_t> ReadBinaryFile(const fs::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("Cannot open file: " + Utf8(path.native()));
    const auto end = file.tellg();
    if (end < 0) throw std::runtime_error("Cannot determine file size: " + Utf8(path.native()));
    std::vector<uint8_t> bytes(static_cast<size_t>(end));
    file.seekg(0, std::ios::beg);
    if (!bytes.empty() && !file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
        throw std::runtime_error("Failed reading file: " + Utf8(path.native()));
    }
    return bytes;
}

std::vector<uint8_t> DecodeBase64(std::string_view input) {
    static constexpr std::array<int8_t, 128> table = [] {
        std::array<int8_t, 128> t{};
        t.fill(-1);
        for (int i = 0; i < 26; ++i) t['A' + i] = static_cast<int8_t>(i);
        for (int i = 0; i < 26; ++i) t['a' + i] = static_cast<int8_t>(26 + i);
        for (int i = 0; i < 10; ++i) t['0' + i] = static_cast<int8_t>(52 + i);
        t['+'] = 62;
        t['/'] = 63;
        return t;
    }();
    std::vector<uint8_t> out;
    out.reserve((input.size() * 3) / 4);
    uint32_t acc = 0;
    int bits = -8;
    for (unsigned char ch : input) {
        if (ch == '=') break;
        if (ch >= 128) continue;
        const int8_t val = table[ch];
        if (val < 0) continue;
        acc = (acc << 6) | static_cast<uint32_t>(val);
        bits += 6;
        if (bits >= 0) {
            out.push_back(static_cast<uint8_t>((acc >> bits) & 0xFFu));
            bits -= 8;
        }
    }
    return out;
}

bool DecodeDataUri(std::string_view uri, std::vector<uint8_t>& outBytes) {
    if (!uri.starts_with("data:")) return false;
    const size_t comma = uri.find(',');
    if (comma == std::string_view::npos) return false;
    const std::string_view header = uri.substr(0, comma);
    const std::string_view payload = uri.substr(comma + 1);
    if (header.find(";base64") != std::string_view::npos) {
        outBytes = DecodeBase64(payload);
        return true;
    }
    outBytes.assign(payload.begin(), payload.end());
    return true;
}

float SrgbToLinear(float c) {
    c = std::clamp(c, 0.0f, 1.0f);
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

uint8_t LinearToSrgbByte(float c) {
    c = std::clamp(c, 0.0f, 1.0f);
    const float s = c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
    return static_cast<uint8_t>(std::clamp(std::lround(s * 255.0f), 0l, 255l));
}

class ScopedComInit {
public:
    ScopedComInit() {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        shouldUninit_ = (hr == S_OK || hr == S_FALSE);
        if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
            CheckHr(hr, "Initialize COM for WIC glTF texture decoding");
        }
    }
    ~ScopedComInit() {
        if (shouldUninit_) CoUninitialize();
    }
    ScopedComInit(const ScopedComInit&) = delete;
    ScopedComInit& operator=(const ScopedComInit&) = delete;

private:
    bool shouldUninit_ = false;
};

GltfTexture DecodeImageWithWicFromMemory(std::span<const uint8_t> encodedBytes) {
    GltfTexture tex;
    if (encodedBytes.empty()) return tex;
    ScopedComInit com;
    ComPtr<IWICImagingFactory> factory;
    CheckHr(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                             IID_PPV_ARGS(&factory)), "Create WIC imaging factory");
    ComPtr<IWICStream> stream;
    CheckHr(factory->CreateStream(&stream), "Create WIC memory stream");
    CheckHr(stream->InitializeFromMemory(const_cast<BYTE*>(encodedBytes.data()),
                                         static_cast<DWORD>(encodedBytes.size())),
            "Initialize WIC stream from embedded glTF image");
    ComPtr<IWICBitmapDecoder> decoder;
    CheckHr(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder),
            "Create WIC decoder for embedded glTF image");
    ComPtr<IWICBitmapFrameDecode> frame;
    CheckHr(decoder->GetFrame(0, &frame), "Get WIC image frame 0");
    ComPtr<IWICFormatConverter> converter;
    CheckHr(factory->CreateFormatConverter(&converter), "Create WIC format converter");
    CheckHr(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
                                  WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom),
            "Convert glTF image to RGBA8");
    UINT w = 0, h = 0;
    CheckHr(converter->GetSize(&w, &h), "Read decoded WIC image size");
    if (w == 0 || h == 0) return tex;
    tex.width = w;
    tex.height = h;
    tex.rgba8.resize(size_t{w} * size_t{h} * 4u);
    CheckHr(converter->CopyPixels(nullptr, w * 4u, static_cast<UINT>(tex.rgba8.size()), tex.rgba8.data()),
            "Copy decoded RGBA8 glTF texture pixels");
    tex.valid = true;
    return tex;
}

GltfTexture MakeWhiteFallbackTexture() {
    GltfTexture tex;
    tex.width = 1;
    tex.height = 1;
    tex.rgba8 = {255u, 255u, 255u, 255u};
    tex.valid = true;
    return tex;
}

// ---------------------------------------------------------------------------
// glTF Accessor & Math helpers
// ---------------------------------------------------------------------------
size_t ComponentByteSize(int componentType) {
    switch (componentType) {
        case 5120: // BYTE
        case 5121: // UNSIGNED_BYTE
            return 1;
        case 5122: // SHORT
        case 5123: // UNSIGNED_SHORT
            return 2;
        case 5125: // UNSIGNED_INT
        case 5126: // FLOAT
            return 4;
        default:
            throw std::runtime_error("Unsupported glTF accessor componentType");
    }
}

size_t TypeComponentCount(std::string_view type) {
    if (type == "SCALAR") return 1;
    if (type == "VEC2") return 2;
    if (type == "VEC3") return 3;
    if (type == "VEC4") return 4;
    if (type == "MAT4") return 16;
    throw std::runtime_error("Unsupported glTF accessor type: " + std::string(type));
}

struct AccessorView {
    const uint8_t* base = nullptr;
    size_t count = 0;
    size_t stride = 0;
    size_t components = 0;
    int componentType = 5126;
    bool normalized = false;

    [[nodiscard]] float ReadFloat(size_t elem, size_t comp) const {
        const uint8_t* ptr = base + elem * stride + comp * ComponentByteSize(componentType);
        switch (componentType) {
            case 5126: {
                float v = 0.0f;
                std::memcpy(&v, ptr, sizeof(float));
                return v;
            }
            case 5121: {
                const uint8_t v = *ptr;
                return normalized ? static_cast<float>(v) / 255.0f : static_cast<float>(v);
            }
            case 5120: {
                const int8_t v = static_cast<int8_t>(*ptr);
                return normalized ? std::max(static_cast<float>(v) / 127.0f, -1.0f) : static_cast<float>(v);
            }
            case 5123: {
                uint16_t v = 0;
                std::memcpy(&v, ptr, sizeof(uint16_t));
                return normalized ? static_cast<float>(v) / 65535.0f : static_cast<float>(v);
            }
            case 5122: {
                int16_t v = 0;
                std::memcpy(&v, ptr, sizeof(int16_t));
                return normalized ? std::max(static_cast<float>(v) / 32767.0f, -1.0f) : static_cast<float>(v);
            }
            case 5125: {
                uint32_t v = 0;
                std::memcpy(&v, ptr, sizeof(uint32_t));
                return static_cast<float>(v);
            }
            default:
                return 0.0f;
        }
    }

    [[nodiscard]] uint32_t ReadUInt(size_t elem, size_t comp = 0) const {
        const uint8_t* ptr = base + elem * stride + comp * ComponentByteSize(componentType);
        switch (componentType) {
            case 5121: return *ptr;
            case 5123: {
                uint16_t v = 0;
                std::memcpy(&v, ptr, sizeof(uint16_t));
                return v;
            }
            case 5125: {
                uint32_t v = 0;
                std::memcpy(&v, ptr, sizeof(uint32_t));
                return v;
            }
            case 5126: {
                float v = 0.0f;
                std::memcpy(&v, ptr, sizeof(float));
                return static_cast<uint32_t>(std::max(0.0f, v));
            }
            default:
                return 0u;
        }
    }
};

AccessorView ResolveAccessor(const JsonValue& root, const std::vector<std::vector<uint8_t>>& buffers, int accessorIdx) {
    const auto* accessors = root.Find("accessors");
    const auto* bufferViews = root.Find("bufferViews");
    if (!accessors || !bufferViews || accessorIdx < 0 ||
        static_cast<size_t>(accessorIdx) >= accessors->AsArray().size()) {
        throw std::runtime_error("glTF accessor index out of range");
    }
    const JsonValue& acc = accessors->AsArray()[static_cast<size_t>(accessorIdx)];
    const int bvIdx = acc.Find("bufferView") ? acc.Find("bufferView")->AsInt(-1) : -1;
    if (bvIdx < 0 || static_cast<size_t>(bvIdx) >= bufferViews->AsArray().size()) {
        throw std::runtime_error("glTF accessor missing bufferView");
    }
    const JsonValue& bv = bufferViews->AsArray()[static_cast<size_t>(bvIdx)];
    const int bufIdx = bv.Find("buffer") ? bv.Find("buffer")->AsInt(0) : 0;
    if (bufIdx < 0 || static_cast<size_t>(bufIdx) >= buffers.size()) {
        throw std::runtime_error("glTF bufferView buffer index out of range");
    }
    const auto& buf = buffers[static_cast<size_t>(bufIdx)];
    const size_t bvOffset = bv.Find("byteOffset") ? static_cast<size_t>(bv.Find("byteOffset")->AsDouble(0.0)) : 0u;
    const size_t accOffset = acc.Find("byteOffset") ? static_cast<size_t>(acc.Find("byteOffset")->AsDouble(0.0)) : 0u;
    const size_t count = acc.Find("count") ? static_cast<size_t>(acc.Find("count")->AsDouble(0.0)) : 0u;
    const int ctype = acc.Find("componentType") ? acc.Find("componentType")->AsInt(5126) : 5126;
    const size_t comps = TypeComponentCount(acc.Find("type") ? acc.Find("type")->AsString() : "SCALAR");
    const size_t elemBytes = ComponentByteSize(ctype) * comps;
    const size_t stride = (bv.Find("byteStride") && bv.Find("byteStride")->AsUInt(0) > 0)
        ? static_cast<size_t>(bv.Find("byteStride")->AsUInt(0))
        : elemBytes;
    const size_t start = bvOffset + accOffset;
    if (count > 0) {
        const size_t lastByte = start + (count - 1u) * stride + elemBytes;
        if (lastByte > buf.size()) {
            throw std::runtime_error("glTF accessor exceeds buffer byte length");
        }
    }
    return AccessorView{
        buf.data() + start,
        count,
        stride,
        comps,
        ctype,
        acc.Find("normalized") ? acc.Find("normalized")->AsBool(false) : false
    };
}

// Symmetric 3x3 Jacobi eigensolver returning eigenvalues + eigenvectors (columns of V)
void EigenSymmetric3x3(const double A_in[3][3], double evals[3], double V[3][3]) {
    double A[3][3];
    std::memcpy(A, A_in, sizeof(A));
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) V[i][j] = (i == j) ? 1.0 : 0.0;
    }
    for (int iter = 0; iter < 32; ++iter) {
        int p = 0, q = 1;
        double maxOff = std::abs(A[0][1]);
        if (std::abs(A[0][2]) > maxOff) { maxOff = std::abs(A[0][2]); p = 0; q = 2; }
        if (std::abs(A[1][2]) > maxOff) { maxOff = std::abs(A[1][2]); p = 1; q = 2; }
        if (maxOff < 1e-12) break;
        const double app = A[p][p], aqq = A[q][q], apq = A[p][q];
        const double tau = (aqq - app) / (2.0 * apq);
        const double t = (tau >= 0.0 ? 1.0 : -1.0) / (std::abs(tau) + std::sqrt(1.0 + tau * tau));
        const double c = 1.0 / std::sqrt(1.0 + t * t);
        const double s = t * c;
        A[p][p] = app - t * apq;
        A[q][q] = aqq + t * apq;
        A[p][q] = A[q][p] = 0.0;
        for (int r = 0; r < 3; ++r) {
            if (r == p || r == q) continue;
            const double arp = A[r][p], arq = A[r][q];
            A[r][p] = A[p][r] = c * arp - s * arq;
            A[r][q] = A[q][r] = s * arp + c * arq;
        }
        for (int r = 0; r < 3; ++r) {
            const double vrp = V[r][p], vrq = V[r][q];
            V[r][p] = c * vrp - s * vrq;
            V[r][q] = s * vrp + c * vrq;
        }
    }
    evals[0] = A[0][0];
    evals[1] = A[1][1];
    evals[2] = A[2][2];
}

XMFLOAT3 SafeNormalize(XMFLOAT3 v, XMFLOAT3 fallback = {0.0f, 1.0f, 0.0f}) {
    const float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return len > 1e-6f ? XMFLOAT3{v.x / len, v.y / len, v.z / len} : fallback;
}

} // namespace

// ---------------------------------------------------------------------------
// Public API implementations
// ---------------------------------------------------------------------------
XMFLOAT4 GltfTexture::SampleRaw(XMFLOAT2 uv) const {
    if (!valid || width == 0 || height == 0 || rgba8.size() < size_t{width} * size_t{height} * 4u) {
        return {1.0f, 1.0f, 1.0f, 1.0f};
    }
    float u = uv.x;
    float v = uv.y;
    if (u < -0.01f || u > 1.01f) u = u - std::floor(u);
    if (v < -0.01f || v > 1.01f) v = v - std::floor(v);
    u = std::clamp(u, 0.0f, 1.0f);
    v = std::clamp(v, 0.0f, 1.0f);
    const uint32_t x = std::min(width - 1u, static_cast<uint32_t>(u * static_cast<float>(width - 1u) + 0.5f));
    const uint32_t y = std::min(height - 1u, static_cast<uint32_t>(v * static_cast<float>(height - 1u) + 0.5f));
    const size_t off = (size_t{y} * size_t{width} + size_t{x}) * 4u;
    return {
        static_cast<float>(rgba8[off + 0]) / 255.0f,
        static_cast<float>(rgba8[off + 1]) / 255.0f,
        static_cast<float>(rgba8[off + 2]) / 255.0f,
        static_cast<float>(rgba8[off + 3]) / 255.0f
    };
}

XMFLOAT4 GltfTexture::SampleLinear(XMFLOAT2 uv) const {
    const XMFLOAT4 s = SampleRaw(uv);
    return {SrgbToLinear(s.x), SrgbToLinear(s.y), SrgbToLinear(s.z), s.w};
}

int GltfModel::FindNode(std::string_view name) const {
    for (size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].name == name) return static_cast<int>(i);
    }
    return -1;
}

XMMATRIX GltfQuatToRowMatrix(XMFLOAT4 q) {
    float x = q.x, y = q.y, z = q.z, w = q.w;
    const float n = std::sqrt(x * x + y * y + z * z + w * w);
    if (n > 1e-7f) {
        x /= n; y /= n; z /= n; w /= n;
    } else {
        x = y = z = 0.0f; w = 1.0f;
    }
    // Transpose of column-vector right-handed quaternion rotation matrix so row-vector v * M == R_gltf * v.
    return XMMATRIX(
        1.0f - 2.0f * (y * y + z * z), 2.0f * (x * y + z * w),        2.0f * (x * z - y * w),        0.0f,
        2.0f * (x * y - z * w),        1.0f - 2.0f * (x * x + z * z), 2.0f * (y * z + x * w),        0.0f,
        2.0f * (x * z + y * w),        2.0f * (y * z - x * w),        1.0f - 2.0f * (x * x + y * y), 0.0f,
        0.0f,                          0.0f,                          0.0f,                          1.0f
    );
}

XMMATRIX GltfNodeLocalMatrix(const GltfNode& node) {
    if (node.hasMatrix) return XMLoadFloat4x4(&node.matrix);
    return XMMatrixScaling(node.scale.x, node.scale.y, node.scale.z) *
           GltfQuatToRowMatrix(node.rotation) *
           XMMatrixTranslation(node.translation.x, node.translation.y, node.translation.z);
}

void ComputeGltfRestWorldMatrices(const GltfModel& model, std::vector<XMFLOAT4X4>& outWorld) {
    const size_t n = model.nodes.size();
    outWorld.resize(n);
    std::vector<uint8_t> computed(n, 0);
    const auto eval = [&](auto&& self, size_t idx) -> XMMATRIX {
        if (computed[idx]) return XMLoadFloat4x4(&outWorld[idx]);
        const XMMATRIX local = GltfNodeLocalMatrix(model.nodes[idx]);
        const int parent = model.nodes[idx].parent;
        const XMMATRIX world = (parent >= 0 && static_cast<size_t>(parent) < n)
            ? local * self(self, static_cast<size_t>(parent))
            : local;
        XMStoreFloat4x4(&outWorld[idx], world);
        computed[idx] = 1;
        return world;
    };
    for (size_t i = 0; i < n; ++i) eval(eval, i);
}

GltfBounds ComputeGltfBounds(std::span<const GltfVertex> vertices) {
    GltfBounds b{};
    if (vertices.empty()) return b;
    b.min = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    b.max = {std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()};
    for (const auto& v : vertices) {
        b.min.x = std::min(b.min.x, v.position.x);
        b.min.y = std::min(b.min.y, v.position.y);
        b.min.z = std::min(b.min.z, v.position.z);
        b.max.x = std::max(b.max.x, v.position.x);
        b.max.y = std::max(b.max.y, v.position.y);
        b.max.z = std::max(b.max.z, v.position.z);
    }
    return b;
}

const GltfTexture* GltfModel::PbrTexture(int index) const {
    if (index < 0) return nullptr;
    const GltfTexture* primary[]{&normalTexture,&metallicRoughnessTexture,&occlusionTexture,&emissiveTexture};
    for (size_t role=0; role<primaryPbrIndices.size(); ++role)
        if (primaryPbrIndices[role]==index && primary[role]->valid) return primary[role];
    const auto it=additionalPbrTextures.find(index);
    return it==additionalPbrTextures.end() ? nullptr : &it->second;
}

GltfModel LoadGltfModel(const fs::path& path, const GltfLoadOptions& options) {
    const std::vector<uint8_t> fileBytes = ReadBinaryFile(path);
    const fs::path baseDir = path.parent_path();

    std::string jsonText;
    std::vector<uint8_t> glbBinChunk;
    bool isGlb = false;
    if (fileBytes.size() >= 12u) {
        uint32_t magic = 0, version = 0, totalLen = 0;
        std::memcpy(&magic, fileBytes.data() + 0, 4);
        std::memcpy(&version, fileBytes.data() + 4, 4);
        std::memcpy(&totalLen, fileBytes.data() + 8, 4);
        if (magic == 0x46546C67u) { // "glTF"
            if (version != 2u) {
                throw std::runtime_error("Unsupported GLB version (expected glTF 2.0): " + Utf8(path.native()));
            }
            if (totalLen > fileBytes.size()) {
                throw std::runtime_error("Truncated GLB file: " + Utf8(path.native()));
            }
            isGlb = true;
            size_t offset = 12u;
            while (offset + 8u <= totalLen) {
                uint32_t chunkLen = 0, chunkType = 0;
                std::memcpy(&chunkLen, fileBytes.data() + offset, 4);
                std::memcpy(&chunkType, fileBytes.data() + offset + 4, 4);
                offset += 8u;
                if (offset + chunkLen > totalLen) {
                    throw std::runtime_error("Corrupt GLB chunk length: " + Utf8(path.native()));
                }
                if (chunkType == 0x4E4F534Au) { // JSON
                    jsonText.assign(reinterpret_cast<const char*>(fileBytes.data() + offset), chunkLen);
                } else if (chunkType == 0x004E4942u) { // BIN\0
                    glbBinChunk.assign(fileBytes.begin() + static_cast<std::ptrdiff_t>(offset),
                                       fileBytes.begin() + static_cast<std::ptrdiff_t>(offset + chunkLen));
                }
                offset += chunkLen;
            }
            if (jsonText.empty()) {
                throw std::runtime_error("GLB file missing JSON chunk: " + Utf8(path.native()));
            }
        }
    }
    if (!isGlb) {
        jsonText.assign(reinterpret_cast<const char*>(fileBytes.data()), fileBytes.size());
    }

    const JsonValue root = JsonParser(jsonText).Parse();

    if (const auto* reqExt = root.Find("extensionsRequired"); reqExt && reqExt->IsArray()) {
        for (const auto& ext : reqExt->AsArray()) {
            const std::string& name = ext.AsString();
            if (!name.empty() && name != "KHR_materials_unlit") {
                throw std::runtime_error("Unsupported required glTF extension '" + name + "' in " + Utf8(path.native()));
            }
        }
    }

    // Load buffers
    std::vector<std::vector<uint8_t>> buffers;
    if (const auto* jBuffers = root.Find("buffers"); jBuffers && jBuffers->IsArray()) {
        buffers.reserve(jBuffers->AsArray().size());
        for (size_t i = 0; i < jBuffers->AsArray().size(); ++i) {
            const JsonValue& jb = jBuffers->AsArray()[i];
            if (const auto* uriVal = jb.Find("uri"); uriVal && uriVal->IsString() && !uriVal->AsString().empty()) {
                std::vector<uint8_t> data;
                if (!DecodeDataUri(uriVal->AsString(), data)) {
                    data = ReadBinaryFile(baseDir / Utf8ToPath(uriVal->AsString()));
                }
                buffers.push_back(std::move(data));
            } else if (isGlb && i == 0u) {
                buffers.push_back(glbBinChunk);
            } else {
                buffers.emplace_back();
            }
        }
    }

    // On-demand image decoder (cached by image index)
    std::unordered_map<int, GltfTexture> decodedImages;
    const auto decodeImageByTexIndex = [&](int textureIdx) -> const GltfTexture* {
        if (textureIdx < 0) return nullptr;
        const auto* textures = root.Find("textures");
        const auto* images = root.Find("images");
        if (!textures || !images || static_cast<size_t>(textureIdx) >= textures->AsArray().size()) return nullptr;
        const JsonValue& jt = textures->AsArray()[static_cast<size_t>(textureIdx)];
        const int imgIdx = jt.Find("source") ? jt.Find("source")->AsInt(-1) : -1;
        if (imgIdx < 0 || static_cast<size_t>(imgIdx) >= images->AsArray().size()) return nullptr;
        if (const auto it = decodedImages.find(imgIdx); it != decodedImages.end()) {
            return it->second.valid ? &it->second : nullptr;
        }
        const JsonValue& ji = images->AsArray()[static_cast<size_t>(imgIdx)];
        std::vector<uint8_t> encoded;
        if (const auto* bvVal = ji.Find("bufferView"); bvVal && bvVal->IsNumber()) {
            const auto* bvs = root.Find("bufferViews");
            const int bvIdx = bvVal->AsInt(-1);
            if (bvs && bvIdx >= 0 && static_cast<size_t>(bvIdx) < bvs->AsArray().size()) {
                const JsonValue& bv = bvs->AsArray()[static_cast<size_t>(bvIdx)];
                const int bufIdx = bv.Find("buffer") ? bv.Find("buffer")->AsInt(0) : 0;
                const size_t off = bv.Find("byteOffset") ? static_cast<size_t>(bv.Find("byteOffset")->AsDouble(0.0)) : 0u;
                const size_t len = bv.Find("byteLength") ? static_cast<size_t>(bv.Find("byteLength")->AsDouble(0.0)) : 0u;
                if (bufIdx >= 0 && static_cast<size_t>(bufIdx) < buffers.size() &&
                    off <= buffers[bufIdx].size() && len <= buffers[bufIdx].size()-off) {
                    const auto& buf = buffers[static_cast<size_t>(bufIdx)];
                    encoded.assign(buf.begin() + static_cast<std::ptrdiff_t>(off),
                                   buf.begin() + static_cast<std::ptrdiff_t>(off + len));
                }
            }
        } else if (const auto* uriVal = ji.Find("uri"); uriVal && uriVal->IsString() && !uriVal->AsString().empty()) {
            if (!DecodeDataUri(uriVal->AsString(), encoded)) {
                encoded = ReadBinaryFile(baseDir / Utf8ToPath(uriVal->AsString()));
            }
        }
        GltfTexture tex = encoded.empty() ? GltfTexture{} : DecodeImageWithWicFromMemory(encoded);
        auto [inserted, _] = decodedImages.emplace(imgIdx, std::move(tex));
        return inserted->second.valid ? &inserted->second : nullptr;
    };

    GltfModel model;
    model.sourcePath = Utf8(path.native());

    // Parse nodes
    if (const auto* jNodes = root.Find("nodes"); jNodes && jNodes->IsArray()) {
        const auto& arr = jNodes->AsArray();
        model.nodes.resize(arr.size());
        for (size_t i = 0; i < arr.size(); ++i) {
            const JsonValue& jn = arr[i];
            GltfNode& node = model.nodes[i];
            if (const auto* nm = jn.Find("name")) node.name = nm->AsString();
            if (const auto* m = jn.Find("mesh")) node.mesh = m->AsInt(-1);
            if (const auto* s = jn.Find("skin")) node.skin = s->AsInt(-1);
            if (const auto* ch = jn.Find("children"); ch && ch->IsArray()) {
                for (const auto& c : ch->AsArray()) {
                    const int ci = c.AsInt(-1);
                    if (ci >= 0 && static_cast<size_t>(ci) < arr.size()) {
                        node.children.push_back(ci);
                    }
                }
            }
            if (const auto* mat = jn.Find("matrix"); mat && mat->IsArray() && mat->AsArray().size() == 16u) {
                node.hasMatrix = true;
                float f[16]{};
                for (size_t k = 0; k < 16u; ++k) f[k] = mat->AsArray()[k].AsFloat(0.0f);
                // glTF col-major memory layout is identical to DirectXMath row-major row-vector matrix!
                std::memcpy(&node.matrix, f, sizeof(f));
            } else {
                if (const auto* t = jn.Find("translation"); t && t->IsArray() && t->AsArray().size() == 3u) {
                    node.translation = {t->AsArray()[0].AsFloat(), t->AsArray()[1].AsFloat(), t->AsArray()[2].AsFloat()};
                }
                if (const auto* r = jn.Find("rotation"); r && r->IsArray() && r->AsArray().size() == 4u) {
                    node.rotation = {r->AsArray()[0].AsFloat(), r->AsArray()[1].AsFloat(),
                                     r->AsArray()[2].AsFloat(), r->AsArray()[3].AsFloat(1.0f)};
                }
                if (const auto* s = jn.Find("scale"); s && s->IsArray() && s->AsArray().size() == 3u) {
                    node.scale = {s->AsArray()[0].AsFloat(1.0f), s->AsArray()[1].AsFloat(1.0f), s->AsArray()[2].AsFloat(1.0f)};
                }
            }
        }
        for (size_t i = 0; i < model.nodes.size(); ++i) {
            for (int c : model.nodes[i].children) {
                if (c >= 0 && static_cast<size_t>(c) < model.nodes.size()) {
                    model.nodes[static_cast<size_t>(c)].parent = static_cast<int>(i);
                }
            }
        }
    }

    // Parse skins
    if (const auto* jSkins = root.Find("skins"); jSkins && jSkins->IsArray()) {
        for (const auto& js : jSkins->AsArray()) {
            GltfSkin skin;
            if (const auto* nm = js.Find("name")) skin.name = nm->AsString();
            if (const auto* sk = js.Find("skeleton")) skin.skeletonRoot = sk->AsInt(-1);
            if (const auto* jj = js.Find("joints"); jj && jj->IsArray()) {
                for (const auto& j : jj->AsArray()) skin.joints.push_back(j.AsInt(-1));
            }
            skin.inverseBind.resize(skin.joints.size());
            if (const auto* ibmVal = js.Find("inverseBindMatrices"); ibmVal && ibmVal->IsNumber()) {
                const AccessorView view = ResolveAccessor(root, buffers, ibmVal->AsInt(-1));
                for (size_t k = 0; k < skin.joints.size() && k < view.count; ++k) {
                    float f[16]{};
                    for (size_t e = 0; e < 16u; ++e) f[e] = view.ReadFloat(k, e);
                    std::memcpy(&skin.inverseBind[k], f, sizeof(f));
                }
            } else {
                for (auto& m : skin.inverseBind) XMStoreFloat4x4(&m, XMMatrixIdentity());
            }
            model.skins.push_back(std::move(skin));
        }
    }

    std::vector<XMFLOAT4X4> restWorld;
    ComputeGltfRestWorldMatrices(model, restWorld);

    // Determine scene root nodes
    std::vector<int> rootNodes;
    if (const auto* scenes = root.Find("scenes"); scenes && scenes->IsArray() && !scenes->AsArray().empty()) {
        const int defaultScene = root.Find("scene") ? root.Find("scene")->AsInt(0) : 0;
        const size_t si = (defaultScene >= 0 && static_cast<size_t>(defaultScene) < scenes->AsArray().size())
            ? static_cast<size_t>(defaultScene) : 0u;
        if (const auto* sn = scenes->AsArray()[si].Find("nodes"); sn && sn->IsArray()) {
            for (const auto& n : sn->AsArray()) rootNodes.push_back(n.AsInt(-1));
        }
    } else {
        for (size_t i = 0; i < model.nodes.size(); ++i) {
            if (model.nodes[i].parent < 0) rootNodes.push_back(static_cast<int>(i));
        }
    }

    const auto* meshes = root.Find("meshes");
    const auto* materials = root.Find("materials");
    int primaryBaseColorTexIndex = -1;
    XMFLOAT4 primaryBaseColorFactor{1.0f, 1.0f, 1.0f, 1.0f};

    const auto appendMesh = [&](int nodeIdx, int meshIdx, int skinIdx) {
        if (!meshes || meshIdx < 0 || static_cast<size_t>(meshIdx) >= meshes->AsArray().size()) return;
        const JsonValue& jm = meshes->AsArray()[static_cast<size_t>(meshIdx)];
        const auto* prims = jm.Find("primitives");
        if (!prims || !prims->IsArray()) return;

        const bool skinned = (skinIdx >= 0 && static_cast<size_t>(skinIdx) < model.skins.size());
        if (skinned && model.activeSkin < 0) model.activeSkin = skinIdx;

        // Per glTF 2.0 spec 3.7.3.2: skinned mesh vertices ignore the mesh node's transform.
        const XMMATRIX nodeWorld = (!skinned && nodeIdx >= 0 && static_cast<size_t>(nodeIdx) < restWorld.size())
            ? XMLoadFloat4x4(&restWorld[static_cast<size_t>(nodeIdx)])
            : XMMatrixIdentity();
        const float det = XMVectorGetX(XMMatrixDeterminant(nodeWorld));
        const bool flipWinding = (!skinned && det < 0.0f);
        const XMMATRIX normalMat = !skinned
            ? XMMatrixTranspose(XMMatrixInverse(nullptr, nodeWorld))
            : XMMatrixIdentity();

        for (const auto& prim : prims->AsArray()) {
            const int mode = prim.Find("mode") ? prim.Find("mode")->AsInt(4) : 4;
            if (mode != 4 && mode != 5 && mode != 6) continue; // Only triangle topologies
            const auto* attrs = prim.Find("attributes");
            if (!attrs) continue;
            const auto* posAccVal = attrs->Find("POSITION");
            if (!posAccVal) continue;

            const AccessorView posView = ResolveAccessor(root, buffers, posAccVal->AsInt(-1));
            if (posView.count == 0) continue;

            const bool hasNormal = attrs->Find("NORMAL") != nullptr;
            const AccessorView nrmView = hasNormal ? ResolveAccessor(root, buffers, attrs->Find("NORMAL")->AsInt(-1)) : AccessorView{};
            const bool hasUv = attrs->Find("TEXCOORD_0") != nullptr;
            const AccessorView uvView = hasUv ? ResolveAccessor(root, buffers, attrs->Find("TEXCOORD_0")->AsInt(-1)) : AccessorView{};
            const bool hasCol = attrs->Find("COLOR_0") != nullptr;
            const AccessorView colView = hasCol ? ResolveAccessor(root, buffers, attrs->Find("COLOR_0")->AsInt(-1)) : AccessorView{};
            const bool hasJoints = skinned && attrs->Find("JOINTS_0") != nullptr && attrs->Find("WEIGHTS_0") != nullptr;
            const AccessorView jntView = hasJoints ? ResolveAccessor(root, buffers, attrs->Find("JOINTS_0")->AsInt(-1)) : AccessorView{};
            const AccessorView wgtView = hasJoints ? ResolveAccessor(root, buffers, attrs->Find("WEIGHTS_0")->AsInt(-1)) : AccessorView{};

            // Material properties
            XMFLOAT4 baseColorFactor{1.0f, 1.0f, 1.0f, 1.0f};
            float metallicFactor = 0.0f;
            float roughnessFactor = 0.72f;
            XMFLOAT3 emissiveFactor{0.0f, 0.0f, 0.0f};
            int baseColorTexIdx = -1;
            int mrTexIdx = -1, normalIdx = -1, occlusionIdx = -1, emissiveIdx = -1;
            GltfSubmesh submesh;
            const auto textureIndex = [](const JsonValue& mat, const char* key) {
                const auto* info = mat.Find(key);
                return info && info->Find("index") ? info->Find("index")->AsInt(-1) : -1;
            };
            uint8_t matCelKind = 0;
            uint8_t matCyberTag = 0;
            float emissiveStrength = 1.0f;

            if (materials && prim.Find("material")) {
                const int mi = prim.Find("material")->AsInt(-1);
                if (mi >= 0 && static_cast<size_t>(mi) < materials->AsArray().size()) {
                    const JsonValue& jmat = materials->AsArray()[static_cast<size_t>(mi)];
                    submesh.materialIndex = mi;
                    normalIdx = textureIndex(jmat, "normalTexture");
                    occlusionIdx = textureIndex(jmat, "occlusionTexture");
                    emissiveIdx = textureIndex(jmat, "emissiveTexture");
                    if (const auto* mn = jmat.Find("name"); mn && mn->IsString()) {
                        const std::string& matName = mn->AsString();
                        if (matName == "cel_cloth") matCelKind = 1;
                        else if (matName == "cel_skin") matCelKind = 2;
                        else if (matName == "cel_face") matCelKind = 3;
                        else if (matName == "cel_hair") matCelKind = 4;
                        else if (matName == "cel_eye") matCelKind = 5;
                        else if (matName == "cel_gold") matCelKind = 6;
                        else if (matName == "cel_hat") matCelKind = 7;
                        else if (matName.starts_with("cyber_concrete")) matCyberTag = 0;
                        else if (matName.starts_with("cyber_metal")) matCyberTag = 1;
                        else if (matName.starts_with("cyber_asphalt")) matCyberTag = 2;
                        else if (matName.starts_with("cyber_glass")) matCyberTag = 3;
                        else if (matName.starts_with("wafuu_wood")) matCyberTag = 4;
                        else if (matName.starts_with("wafuu_vermilion")) matCyberTag = 5;
                        else if (matName.starts_with("neon_emissive")) matCyberTag = 6;
                        else if (matName.starts_with("billboard_emissive")) matCyberTag = 7;
                        else if (matName.starts_with("hologram_emissive")) matCyberTag = 8;
                        else if (matName.starts_with("sakura_blossom")) matCyberTag = 9;
                        else if (matName.starts_with("led_video_0")) matCyberTag = 10;
                        else if (matName.starts_with("led_video_1")) matCyberTag = 11;
                        else if (matName.starts_with("led_video_2")) matCyberTag = 12;
                    }
                    if (const auto* pbr = jmat.Find("pbrMetallicRoughness")) {
                        if (const auto* f = pbr->Find("roughnessFactor")) submesh.roughnessFactor = f->AsFloat(1);
                        if (const auto* f = pbr->Find("metallicFactor")) submesh.metallicFactor = f->AsFloat(1);
                        if (const auto* bcf = pbr->Find("baseColorFactor"); bcf && bcf->IsArray() && bcf->AsArray().size() >= 3u) {
                            baseColorFactor = {
                                bcf->AsArray()[0].AsFloat(1.0f),
                                bcf->AsArray()[1].AsFloat(1.0f),
                                bcf->AsArray()[2].AsFloat(1.0f),
                                bcf->AsArray().size() >= 4u ? bcf->AsArray()[3].AsFloat(1.0f) : 1.0f
                            };
                        }
                        if (const auto* mf = pbr->Find("metallicFactor")) metallicFactor = std::clamp(mf->AsFloat(1.0f), 0.0f, 1.0f);
                        if (const auto* rf = pbr->Find("roughnessFactor")) roughnessFactor = std::clamp(rf->AsFloat(1.0f), 0.06f, 0.98f);
                        if (const auto* bct = pbr->Find("baseColorTexture"); bct && bct->Find("index")) {
                            baseColorTexIdx = bct->Find("index")->AsInt(-1);
                        }
                        if (const auto* mrt = pbr->Find("metallicRoughnessTexture"); mrt && mrt->Find("index")) {
                            mrTexIdx = mrt->Find("index")->AsInt(-1);
                            // glTF spec: defaults when metallicRoughnessTexture is present without factors are 1.0
                            if (!pbr->Find("metallicFactor")) metallicFactor = 1.0f;
                            if (!pbr->Find("roughnessFactor")) roughnessFactor = 1.0f;
                        }
                    }
                    if (const auto* ef = jmat.Find("emissiveFactor"); ef && ef->IsArray() && ef->AsArray().size() == 3u) {
                        emissiveFactor = {ef->AsArray()[0].AsFloat(), ef->AsArray()[1].AsFloat(), ef->AsArray()[2].AsFloat()};
                    }
                    if (const auto* ext = jmat.Find("extensions")) {
                        if (const auto* es = ext->Find("KHR_materials_emissive_strength")) {
                            if (const auto* sv = es->Find("emissiveStrength")) {
                                emissiveStrength = std::max(0.0f, sv->AsFloat(1.0f));
                            }
                        }
                    }
                }
            }

            const GltfTexture* baseTex = (options.decodeBaseColorTexture && baseColorTexIdx >= 0)
                ? decodeImageByTexIndex(baseColorTexIdx) : nullptr;
            const GltfTexture* mrTex = (options.bakeMetallicRoughnessToVertices && mrTexIdx >= 0)
                ? decodeImageByTexIndex(mrTexIdx) : nullptr;
            if (baseTex && primaryBaseColorTexIndex < 0) {
                primaryBaseColorTexIndex = baseColorTexIdx;
                primaryBaseColorFactor = baseColorFactor;
            }
            const bool usesPrimaryTex = (baseTex != nullptr && baseColorTexIdx == primaryBaseColorTexIndex);

            const uint32_t baseVertex = static_cast<uint32_t>(model.vertices.size());
            model.vertices.resize(baseVertex + posView.count);

            for (size_t v = 0; v < posView.count; ++v) {
                GltfVertex out{};
                const XMVECTOR p = XMVectorSet(posView.ReadFloat(v, 0), posView.ReadFloat(v, 1), posView.ReadFloat(v, 2), 1.0f);
                XMStoreFloat3(&out.position, skinned ? p : XMVector3TransformCoord(p, nodeWorld));

                if (hasNormal && v < nrmView.count) {
                    const XMVECTOR n = XMVectorSet(nrmView.ReadFloat(v, 0), nrmView.ReadFloat(v, 1), nrmView.ReadFloat(v, 2), 0.0f);
                    XMFLOAT3 nf{};
                    XMStoreFloat3(&nf, skinned ? n : XMVector3TransformNormal(n, normalMat));
                    out.normal = SafeNormalize(nf);
                } else {
                    out.normal = {0.0f, 0.0f, 0.0f};
                }

                if (hasUv && v < uvView.count) {
                    out.uv = {uvView.ReadFloat(v, 0), uvView.ReadFloat(v, 1)};
                }

                XMFLOAT4 vcol{1.0f, 1.0f, 1.0f, 1.0f};
                if (hasCol && v < colView.count) {
                    vcol.x = colView.ReadFloat(v, 0);
                    vcol.y = colView.ReadFloat(v, 1);
                    vcol.z = colView.ReadFloat(v, 2);
                    vcol.w = colView.components >= 4u ? colView.ReadFloat(v, 3) : 1.0f;
                    out.hasVertexColor = true;
                }

                out.hasBaseColorTex = usesPrimaryTex;
                if (usesPrimaryTex && !out.hasVertexColor) {
                    // Store CPU-sampled linear baseColor in vertex color so DXR Ocean reflections
                    // (which read WitchVertex.color directly) reflect rich textured model colors!
                    const XMFLOAT4 sampled = baseTex->SampleLinear(out.uv);
                    out.color = {
                        sampled.x * baseColorFactor.x,
                        sampled.y * baseColorFactor.y,
                        sampled.z * baseColorFactor.z,
                        sampled.w * baseColorFactor.w
                    };
                } else if (baseTex && !usesPrimaryTex) {
                    // Secondary texture on a multi-texture model: bake sampled linear color into vertex color.
                    const XMFLOAT4 sampled = baseTex->SampleLinear(out.uv);
                    out.color = {
                        sampled.x * baseColorFactor.x * vcol.x,
                        sampled.y * baseColorFactor.y * vcol.y,
                        sampled.z * baseColorFactor.z * vcol.z,
                        sampled.w * baseColorFactor.w * vcol.w
                    };
                } else {
                    out.color = {
                        baseColorFactor.x * vcol.x,
                        baseColorFactor.y * vcol.y,
                        baseColorFactor.z * vcol.z,
                        baseColorFactor.w * vcol.w
                    };
                }

                out.roughness = roughnessFactor;
                out.metallic = metallicFactor;
                if (mrTex && hasUv) {
                    const XMFLOAT4 mr = mrTex->SampleRaw(out.uv);
                    // glTF metallicRoughnessTexture: G = roughness, B = metallic
                    out.roughness = std::clamp(roughnessFactor * mr.y, 0.06f, 0.98f);
                    out.metallic = std::clamp(metallicFactor * mr.z, 0.0f, 1.0f);
                }
                out.emissive = emissiveFactor;
                out.emissiveStrength = emissiveStrength;
                out.celKind = matCelKind;
                out.cyberMat = matCyberTag;

                if (hasJoints && v < jntView.count && v < wgtView.count) {
                    const uint32_t maxJoint = static_cast<uint32_t>(std::max<size_t>(1, model.skins[static_cast<size_t>(skinIdx)].joints.size()) - 1u);
                    for (size_t k = 0; k < 4u; ++k) {
                        out.joints[k] = static_cast<uint16_t>(std::min(jntView.ReadUInt(v, k), maxJoint));
                    }
                    float w0 = std::max(0.0f, wgtView.ReadFloat(v, 0));
                    float w1 = std::max(0.0f, wgtView.ReadFloat(v, 1));
                    float w2 = std::max(0.0f, wgtView.ReadFloat(v, 2));
                    float w3 = std::max(0.0f, wgtView.ReadFloat(v, 3));
                    const float sum = w0 + w1 + w2 + w3;
                    if (sum > 1e-6f) {
                        w0 /= sum; w1 /= sum; w2 /= sum; w3 /= sum;
                    } else {
                        w0 = 1.0f; w1 = w2 = w3 = 0.0f;
                    }
                    out.weights = {w0, w1, w2, w3};
                }
                model.vertices[baseVertex + v] = out;
            }

            // Build triangle-list indices
            std::vector<uint32_t> rawIdx;
            if (const auto* idxAcc = prim.Find("indices")) {
                const AccessorView idxView = ResolveAccessor(root, buffers, idxAcc->AsInt(-1));
                rawIdx.resize(idxView.count);
                for (size_t k = 0; k < idxView.count; ++k) rawIdx[k] = idxView.ReadUInt(k);
            } else {
                rawIdx.resize(posView.count);
                for (size_t k = 0; k < posView.count; ++k) rawIdx[k] = static_cast<uint32_t>(k);
            }

            const size_t firstIndex = model.indices.size();
            const auto pushTri = [&](uint32_t a, uint32_t b, uint32_t c) {
                if (a >= posView.count || b >= posView.count || c >= posView.count) return;
                if (flipWinding) std::swap(b, c);
                model.indices.push_back(baseVertex + a);
                model.indices.push_back(baseVertex + b);
                model.indices.push_back(baseVertex + c);
            };
            if (mode == 4) {
                for (size_t k = 0; k + 2u < rawIdx.size(); k += 3u) pushTri(rawIdx[k], rawIdx[k + 1u], rawIdx[k + 2u]);
            } else if (mode == 5) {
                for (size_t k = 0; k + 2u < rawIdx.size(); ++k) {
                    if (k & 1u) pushTri(rawIdx[k + 1u], rawIdx[k], rawIdx[k + 2u]);
                    else pushTri(rawIdx[k], rawIdx[k + 1u], rawIdx[k + 2u]);
                }
            } else if (mode == 6) {
                for (size_t k = 1u; k + 1u < rawIdx.size(); ++k) pushTri(rawIdx[0], rawIdx[k], rawIdx[k + 1u]);
            }

            submesh.textureIndices = {normalIdx,mrTexIdx,occlusionIdx,emissiveIdx};
            GltfTexture* primary[]{&model.normalTexture,&model.metallicRoughnessTexture,
                                   &model.occlusionTexture,&model.emissiveTexture};
            for (size_t role=0; options.decodePbrTextures && role<submesh.textureIndices.size(); ++role) {
                const int index=submesh.textureIndices[role];
                if (index<0) continue;
                if (!primary[role]->valid) {
                    if (const auto* tex=decodeImageByTexIndex(index)) {
                        *primary[role]=*tex;
                        model.primaryPbrIndices[role]=index;
                    }
                } else if (!model.PbrTexture(index)) {
                    if (const auto* tex=decodeImageByTexIndex(index)) model.additionalPbrTextures.emplace(index,*tex);
                }
            }
            submesh.indexOffset = static_cast<uint32_t>(firstIndex);
            submesh.indexCount = static_cast<uint32_t>(model.indices.size() - firstIndex);
            submesh.emissiveFactor = emissiveFactor;
            submesh.hasNormalTex = normalIdx >= 0;
            submesh.hasMetallicRoughnessTex = mrTexIdx >= 0;
            submesh.hasOcclusionTex = occlusionIdx >= 0;
            submesh.hasEmissiveTex = emissiveIdx >= 0;
            model.submeshes.push_back(submesh);

            // Compute smooth area-weighted normals if the primitive lacked NORMAL
            if (!hasNormal) {
                for (size_t k = firstIndex; k + 2u < model.indices.size(); k += 3u) {
                    auto& va = model.vertices[model.indices[k]];
                    auto& vb = model.vertices[model.indices[k + 1u]];
                    auto& vc = model.vertices[model.indices[k + 2u]];
                    const XMVECTOR pa = XMLoadFloat3(&va.position);
                    const XMVECTOR pb = XMLoadFloat3(&vb.position);
                    const XMVECTOR pc = XMLoadFloat3(&vc.position);
                    XMFLOAT3 fn{};
                    XMStoreFloat3(&fn, XMVector3Cross(pb - pa, pc - pa));
                    va.normal.x += fn.x; va.normal.y += fn.y; va.normal.z += fn.z;
                    vb.normal.x += fn.x; vb.normal.y += fn.y; vb.normal.z += fn.z;
                    vc.normal.x += fn.x; vc.normal.y += fn.y; vc.normal.z += fn.z;
                }
                for (size_t v = 0; v < posView.count; ++v) {
                    model.vertices[baseVertex + v].normal = SafeNormalize(model.vertices[baseVertex + v].normal);
                }
            }
        }
    };

    const auto visitNode = [&](auto&& self, int nodeIdx) -> void {
        if (nodeIdx < 0 || static_cast<size_t>(nodeIdx) >= model.nodes.size()) return;
        const auto& node = model.nodes[static_cast<size_t>(nodeIdx)];
        if (node.mesh >= 0) appendMesh(nodeIdx, node.mesh, node.skin);
        for (int child : node.children) self(self, child);
    };
    if (!rootNodes.empty()) {
        for (int r : rootNodes) visitNode(visitNode, r);
    } else if (meshes && meshes->IsArray()) {
        for (size_t mi = 0; mi < meshes->AsArray().size(); ++mi) {
            appendMesh(-1, static_cast<int>(mi), -1);
        }
    }

    if (model.vertices.empty() || model.indices.size() < 3u) {
        throw std::runtime_error("glTF model contained no triangle geometry: " + Utf8(path.native()));
    }

    // Store primary baseColorTexture (baking non-white baseColorFactor if needed)
    if (primaryBaseColorTexIndex >= 0) {
        if (const GltfTexture* t = decodeImageByTexIndex(primaryBaseColorTexIndex)) {
            model.baseColorTexture = *t;
            model.hasBaseColorTexture = true;
            const bool tinted = std::abs(primaryBaseColorFactor.x - 1.0f) > 1e-3f ||
                                std::abs(primaryBaseColorFactor.y - 1.0f) > 1e-3f ||
                                std::abs(primaryBaseColorFactor.z - 1.0f) > 1e-3f;
            if (tinted) {
                auto& px = model.baseColorTexture.rgba8;
                for (size_t i = 0; i + 3u < px.size(); i += 4u) {
                    px[i + 0] = LinearToSrgbByte(SrgbToLinear(px[i + 0] / 255.0f) * primaryBaseColorFactor.x);
                    px[i + 1] = LinearToSrgbByte(SrgbToLinear(px[i + 1] / 255.0f) * primaryBaseColorFactor.y);
                    px[i + 2] = LinearToSrgbByte(SrgbToLinear(px[i + 2] / 255.0f) * primaryBaseColorFactor.z);
                }
            }
        }
    }
    if (!model.baseColorTexture.valid) {
        model.baseColorTexture = MakeWhiteFallbackTexture();
        model.hasBaseColorTexture = false;
    }

    // Compute exact AABB (rest-skinned if model has a skeleton)
    if (model.HasSkin()) {
        const auto& skin = model.skins[static_cast<size_t>(model.activeSkin)];
        std::vector<XMFLOAT4X4> skinMats(skin.joints.size());
        for (size_t j = 0; j < skin.joints.size(); ++j) {
            const int ni = skin.joints[j];
            const XMMATRIX worldM = (ni >= 0 && static_cast<size_t>(ni) < restWorld.size())
                ? XMLoadFloat4x4(&restWorld[static_cast<size_t>(ni)]) : XMMatrixIdentity();
            const XMMATRIX ibm = XMLoadFloat4x4(&skin.inverseBind[j]);
            XMStoreFloat4x4(&skinMats[j], ibm * worldM);
        }
        GltfBounds b{};
        b.min = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
        b.max = {std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()};
        for (const auto& v : model.vertices) {
            const XMVECTOR p = XMLoadFloat3(&v.position);
            XMVECTOR sp = XMVectorZero();
            const float w[4] = {v.weights.x, v.weights.y, v.weights.z, v.weights.w};
            for (int k = 0; k < 4; ++k) {
                if (w[k] > 0.0f) {
                    sp = XMVectorAdd(sp, XMVectorScale(XMVector3TransformCoord(p, XMLoadFloat4x4(&skinMats[v.joints[k]])), w[k]));
                }
            }
            XMFLOAT3 pos{};
            XMStoreFloat3(&pos, sp);
            b.min.x = std::min(b.min.x, pos.x);
            b.min.y = std::min(b.min.y, pos.y);
            b.min.z = std::min(b.min.z, pos.z);
            b.max.x = std::max(b.max.x, pos.x);
            b.max.y = std::max(b.max.y, pos.y);
            b.max.z = std::max(b.max.z, pos.z);
        }
        model.bounds = b;
    } else {
        model.bounds = ComputeGltfBounds(model.vertices);
    }

    return model;
}

void NormalizeBroomGltf(GltfModel& broom, float targetLength, float handleTipZ, float radialScale) {
    if (broom.vertices.empty()) return;
    double mx = 0.0, my = 0.0, mz = 0.0;
    const double invN = 1.0 / static_cast<double>(broom.vertices.size());
    for (const auto& v : broom.vertices) {
        mx += v.position.x; my += v.position.y; mz += v.position.z;
    }
    mx *= invN; my *= invN; mz *= invN;

    double cov[3][3]{};
    for (const auto& v : broom.vertices) {
        const double d[3] = {v.position.x - mx, v.position.y - my, v.position.z - mz};
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) cov[r][c] += d[r] * d[c];
        }
    }
    double evals[3]{}, evecs[3][3]{};
    EigenSymmetric3x3(cov, evals, evecs);
    int best = 0;
    if (evals[1] > evals[best]) best = 1;
    if (evals[2] > evals[best]) best = 2;

    XMVECTOR axis = XMVector3Normalize(XMVectorSet(
        static_cast<float>(evecs[0][best]),
        static_cast<float>(evecs[1][best]),
        static_cast<float>(evecs[2][best]), 0.0f));
    const XMVECTOR mean = XMVectorSet(static_cast<float>(mx), static_cast<float>(my), static_cast<float>(mz), 0.0f);

    // Project all vertices onto principal axis to distinguish thin handle end (+Z) from thick bristles (-Z)
    std::vector<float> proj(broom.vertices.size());
    float pMin = std::numeric_limits<float>::max();
    float pMax = std::numeric_limits<float>::lowest();
    for (size_t i = 0; i < broom.vertices.size(); ++i) {
        const float t = XMVectorGetX(XMVector3Dot(XMLoadFloat3(&broom.vertices[i].position) - mean, axis));
        proj[i] = t;
        pMin = std::min(pMin, t);
        pMax = std::max(pMax, t);
    }
    const float span = std::max(pMax - pMin, 1e-4f);
    const float lowCut = pMin + span * 0.22f;
    const float highCut = pMax - span * 0.22f;
    double lowRadSum = 0.0, highRadSum = 0.0;
    size_t lowCount = 0, highCount = 0;
    for (size_t i = 0; i < broom.vertices.size(); ++i) {
        const XMVECTOR rel = XMLoadFloat3(&broom.vertices[i].position) - mean;
        const XMVECTOR perp = rel - axis * proj[i];
        const float r = XMVectorGetX(XMVector3Length(perp));
        if (proj[i] <= lowCut) { lowRadSum += r; ++lowCount; }
        if (proj[i] >= highCut) { highRadSum += r; ++highCount; }
    }
    const double lowAvg = lowCount ? lowRadSum / static_cast<double>(lowCount) : 0.0;
    const double highAvg = highCount ? highRadSum / static_cast<double>(highCount) : 0.0;
    // Point axis toward the THINNER handle end (+Z forward)
    if (highAvg > lowAvg) axis = -axis;

    // Build orthonormal right-handed basis mapping (xAx -> +X, yAx -> +Y, axis -> +Z)
    const XMVECTOR worldUp = std::abs(XMVectorGetY(axis)) < 0.92f
        ? XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f)
        : XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
    const XMVECTOR xAx = XMVector3Normalize(XMVector3Cross(worldUp, axis));
    const XMVECTOR yAx = XMVector3Cross(axis, xAx);

    float zMin = std::numeric_limits<float>::max();
    float zMax = std::numeric_limits<float>::lowest();
    for (auto& v : broom.vertices) {
        const XMVECTOR p = XMLoadFloat3(&v.position) - mean;
        const XMVECTOR n = XMLoadFloat3(&v.normal);
        v.position = {
            XMVectorGetX(XMVector3Dot(p, xAx)),
            XMVectorGetX(XMVector3Dot(p, yAx)),
            XMVectorGetX(XMVector3Dot(p, axis))
        };
        v.normal = SafeNormalize({
            XMVectorGetX(XMVector3Dot(n, xAx)),
            XMVectorGetX(XMVector3Dot(n, yAx)),
            XMVectorGetX(XMVector3Dot(n, axis))
        });
        zMin = std::min(zMin, v.position.z);
        zMax = std::max(zMax, v.position.z);
    }

    const float scaleZ = targetLength / std::max(zMax - zMin, 1e-4f);
    const float scaleXY = scaleZ * std::clamp(radialScale, 0.25f, 2.0f);
    const float invRadial = 1.0f / std::max(radialScale, 0.25f);
    const float zShift = handleTipZ - zMax * scaleZ;
    std::vector<float> shaftYs;
    shaftYs.reserve(broom.vertices.size() / 3u);
    for (auto& v : broom.vertices) {
        v.position.x *= scaleXY;
        v.position.y *= scaleXY;
        v.position.z = v.position.z * scaleZ + zShift;
        // Inverse-transpose normal correction for non-uniform radial slenderizing
        v.normal = SafeNormalize({v.normal.x * invRadial, v.normal.y * invRadial, v.normal.z});
        if (v.position.z > -0.10f && v.position.z < 0.78f) {
            shaftYs.push_back(v.position.y);
        }
    }
    float yShift = 0.0f;
    if (!shaftYs.empty()) {
        std::nth_element(shaftYs.begin(), shaftYs.begin() + shaftYs.size() / 2u, shaftYs.end());
        yShift = shaftYs[shaftYs.size() / 2u];
    }
    for (auto& v : broom.vertices) v.position.y -= yShift;
    broom.bounds = ComputeGltfBounds(broom.vertices);
}

void NormalizeStaticCharacterGltf(GltfModel& model, float targetHeight) {
    if (model.vertices.empty()) return;
    const GltfBounds b = ComputeGltfBounds(model.vertices);
    const XMFLOAT3 size = b.Size();
    const XMFLOAT3 center = b.Center();
    const float scale = targetHeight / std::max(size.y, 1e-4f);
    for (auto& v : model.vertices) {
        v.position.x = (v.position.x - center.x) * scale;
        v.position.y = (v.position.y - b.min.y) * scale;
        v.position.z = (v.position.z - center.z) * scale;
    }
    model.bounds = ComputeGltfBounds(model.vertices);
}

GltfTexture DecodeImageFileWic(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return {};
    const std::streamsize size = file.tellg();
    if (size <= 0) return {};
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    file.seekg(0, std::ios::beg);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), size)) return {};
    return DecodeImageWithWicFromMemory(bytes);
}

} // namespace ww
