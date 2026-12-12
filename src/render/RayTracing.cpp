#include "RayTracing.h"
#include <algorithm>
#include <cstring>
#include <span>

namespace ww {
using Microsoft::WRL::ComPtr;
namespace {
static_assert(sizeof(XMFLOAT3) == 12);

constexpr auto AsState = D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;
constexpr auto AllShaderRead = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE |
                               D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
constexpr auto FastTrace = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
constexpr auto AllowUpdate = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_ALLOW_UPDATE;
constexpr auto PerformUpdate = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PERFORM_UPDATE;
constexpr D3D12_RANGE NoRead{0, 0};

struct RtPrimitive {
    XMFLOAT3 normal;        float roughness;
    XMFLOAT3 albedo;        float metallic;
    XMFLOAT3 emissiveColor; float materialTag;
};
static_assert(sizeof(RtPrimitive) == 48);

struct RtPrimitiveUv {
    XMFLOAT2 uv0, uv1, uv2;
};
static_assert(sizeof(RtPrimitiveUv) == 24);

constexpr UINT64 Align256(UINT64 bytes) noexcept {
    return (bytes + 255ull) & ~255ull;
}

D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS BottomLevel(
        const D3D12_RAYTRACING_GEOMETRY_DESC& geometry,
        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAGS flags, UINT count = 1) {
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS inputs{};
    inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
    inputs.Flags = flags;
    inputs.NumDescs = count;
    inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
    inputs.pGeometryDescs = &geometry;
    return inputs;
}

D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO Prebuild(ID3D12Device5* device,
        const D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS& inputs) {
    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO info{};
    device->GetRaytracingAccelerationStructurePrebuildInfo(&inputs, &info);
    if (!info.ResultDataMaxSizeInBytes) {
        throw std::runtime_error("DXR returned an empty acceleration structure allocation");
    }
    return info;
}

void OrderAsBuild(ID3D12GraphicsCommandList4* commands, ID3D12Resource* resource) {
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    barrier.UAV.pResource = resource;
    commands->ResourceBarrier(1, &barrier);
}

void Build(ID3D12GraphicsCommandList4* commands, ID3D12Resource* output, ID3D12Resource* scratch,
           const D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS& inputs,
           ID3D12Resource* updateSource = nullptr) {
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build{};
    build.Inputs = inputs;
    if (updateSource) {
        build.Inputs.Flags |= PerformUpdate;
        build.SourceAccelerationStructureData = updateSource->GetGPUVirtualAddress();
    }
    build.DestAccelerationStructureData = output->GetGPUVirtualAddress();
    build.ScratchAccelerationStructureData = scratch->GetGPUVirtualAddress();
    commands->BuildRaytracingAccelerationStructure(&build, 0, nullptr);
    OrderAsBuild(commands, output);
    OrderAsBuild(commands, scratch);
}

void WriteIdentityTransform(D3D12_RAYTRACING_INSTANCE_DESC& instance) {
    for (UINT row = 0; row < 3; ++row) {
        for (UINT col = 0; col < 4; ++col) instance.Transform[row][col] = (row == col) ? 1.0f : 0.0f;
    }
}

template<class T>
void CreateStructuredSrv(const DxContext& context, ID3D12Resource* buffer, RenderSlot slot, UINT count) {
    D3D12_SHADER_RESOURCE_VIEW_DESC view{};
    view.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
    view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    view.Buffer.NumElements = count;
    view.Buffer.StructureByteStride = sizeof(T);
    context.Device()->CreateShaderResourceView(buffer, &view, context.CpuSlot(slot));
}

template<class T>
ComPtr<ID3D12Resource> UploadSrv(const DxContext& context, std::span<const T> data, RenderSlot slot) {
    auto buffer = context.UploadToDefaultBuffer(std::as_bytes(data), AllShaderRead);
    CreateStructuredSrv<T>(context, buffer.Get(), slot, static_cast<UINT>(data.size()));
    return buffer;
}
} // namespace

RayTracing::~RayTracing() {
    if (instanceDescs_) instanceDescs_->Unmap(0, &NoRead);
}

void RayTracing::Initialize(const DxContext& context, const CityWorld& city, const WorldMesh& ship, std::ostream& log) {
    auto* device = context.RaytracingDevice();
    if (!device) return;

    const auto& meshes = city.Meshes();
    const UINT meshCount = static_cast<UINT>(meshes.size()) + 1u;
    if (meshCount > MaxTlasInstances) {
        throw std::runtime_error("CityWorld mesh count exceeds MaxTlasInstances");
    }

    UINT64 scratchBytes = 0;
    const auto allocate = [&](const auto& inputs) {
        const auto info = Prebuild(device, inputs);
        scratchBytes = std::max({scratchBytes, info.ScratchDataSizeInBytes, info.UpdateScratchDataSizeInBytes});
        return context.CreateDefaultBuffer(info.ResultDataMaxSizeInBytes, AsState,
                                           D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    };

    blasCity_.resize(meshCount);
    cityVertexBuffers_.resize(meshCount);
    cityIndexBuffers_.resize(meshCount);
    std::vector<D3D12_RAYTRACING_GEOMETRY_DESC> geometries(meshCount);
    std::vector<UINT> offsets(meshCount + 1u, 0u);
    std::vector<RtPrimitive> primitives;
    std::vector<RtPrimitiveUv> primitiveUvs;
    std::vector<RtInstanceMeta> cpuMeta;
    cpuMeta.reserve(meshCount + 1u);
    cpuInstanceDescs_.clear();
    cpuInstanceDescs_.reserve(meshCount + 1u);

    size_t triCapacity=ship.indices.size()/3;
    for(const auto& batch:meshes) triCapacity+=batch.mesh.indices.size()/3;
    primitives.reserve(triCapacity);
    primitiveUvs.reserve(triCapacity);
    std::vector<XMFLOAT3> positions;
    UINT totalCityTris = 0;
    for (UINT i = 0; i < meshCount; ++i) {
        const auto& mesh = i == meshes.size() ? ship : meshes[i].mesh;
        // BLAS input needs positions only. Material information lives in
        // the primitive table and does not require another raster mesh.
        positions.clear();
        positions.reserve(mesh.vertices.size());
        for(const auto& v:mesh.vertices) positions.push_back(v.position);
        cityVertexBuffers_[i] = context.UploadToDefaultBuffer(
            std::as_bytes(std::span(positions)), D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        cityIndexBuffers_[i] = context.UploadToDefaultBuffer(
            std::as_bytes(std::span(mesh.indices)), D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);

        auto& geom = geometries[i];
        geom.Type = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
        geom.Flags = D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
        geom.Triangles.IndexFormat = DXGI_FORMAT_R32_UINT;
        geom.Triangles.VertexFormat = DXGI_FORMAT_R32G32B32_FLOAT;
        geom.Triangles.IndexCount = static_cast<UINT>(mesh.indices.size());
        geom.Triangles.VertexCount = static_cast<UINT>(mesh.vertices.size());
        geom.Triangles.IndexBuffer = cityIndexBuffers_[i]->GetGPUVirtualAddress();
        geom.Triangles.VertexBuffer = {cityVertexBuffers_[i]->GetGPUVirtualAddress(), sizeof(XMFLOAT3)};
        blasCity_[i] = allocate(BottomLevel(geom, FastTrace));

        offsets[i] = static_cast<UINT>(primitives.size());
        for (size_t k = 0; k + 2u < mesh.indices.size(); k += 3u) {
            const auto& a = mesh.vertices[mesh.indices[k]];
            const auto& b = mesh.vertices[mesh.indices[k + 1u]];
            const auto& c = mesh.vertices[mesh.indices[k + 2u]];
            RtPrimitive prim{};
            XMStoreFloat3(&prim.normal, XMVector3Normalize(
                XMLoadFloat3(&a.normal) + XMLoadFloat3(&b.normal) + XMLoadFloat3(&c.normal)));
            prim.albedo = {
                (a.color.x + b.color.x + c.color.x) / 3.0f,
                (a.color.y + b.color.y + c.color.y) / 3.0f,
                (a.color.z + b.color.z + c.color.z) / 3.0f
            };
            prim.roughness = a.extra.x;
            prim.metallic = a.extra.y;
            prim.materialTag = a.extra.w;
            const int tag = static_cast<int>(std::lround(a.extra.w));
            if (tag == 6 || tag == 72 || tag == 73) {
                const float str = std::clamp(a.extra.z * 0.85f, 0.35f, 4.8f);
                prim.emissiveColor = {prim.albedo.x * str, prim.albedo.y * str, prim.albedo.z * str};
            } else if (tag == 7 || tag == 8 || tag == 28) {
                const float str = std::clamp(a.extra.z * 0.85f, 1.4f, 4.2f);
                prim.emissiveColor = {prim.albedo.x * str, prim.albedo.y * str, prim.albedo.z * str};
            } else if (tag == 9) {
                prim.emissiveColor = {prim.albedo.x * 1.15f, prim.albedo.y * 1.15f, prim.albedo.z * 1.15f};
            } else if (tag >= 10 && tag <= 12) {
                prim.emissiveColor = {prim.albedo.x * 2.2f, prim.albedo.y * 2.2f, prim.albedo.z * 2.2f};
            } else if (tag == 3) {
                // Stylized window reflection/DDGI interior hint
                prim.emissiveColor = {0.08f, 0.14f, 0.22f};
            }
            primitives.push_back(prim);
            primitiveUvs.push_back({a.uv, b.uv, c.uv});
            ++totalCityTris;
        }

        D3D12_RAYTRACING_INSTANCE_DESC desc{};
        WriteIdentityTransform(desc);
        desc.InstanceID = i;
        desc.InstanceMask = MaskProps;
        desc.AccelerationStructure = blasCity_[i]->GetGPUVirtualAddress();
        cpuInstanceDescs_.push_back(desc);
        cpuMeta.push_back({{1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, static_cast<float>(i), 0.0f}});
    }
    offsets[meshCount] = static_cast<UINT>(primitives.size());
    if (primitives.empty()) {
        primitives.push_back({});
        primitiveUvs.push_back({});
    }

    instanceDescFrameBytes_ = Align256(UINT64{MaxTlasInstances} * sizeof(D3D12_RAYTRACING_INSTANCE_DESC));
    instanceDescs_ = context.CreateUploadBuffer(instanceDescFrameBytes_ * context.FrameCount());
    instanceDescs_->SetName(L"DXR TLAS instance descriptors");
    void* mappedDescs = nullptr;
    CheckHr(instanceDescs_->Map(0, &NoRead, &mappedDescs), "Map TLAS instance descriptors");
    mappedInstanceDescs_ = static_cast<std::byte*>(mappedDescs);
    for (UINT f = 0; f < context.FrameCount(); ++f) {
        std::memcpy(mappedInstanceDescs_ + f * instanceDescFrameBytes_,
                    cpuInstanceDescs_.data(),
                    cpuInstanceDescs_.size() * sizeof(D3D12_RAYTRACING_INSTANCE_DESC));
    }

    instanceMeta_ = UploadSrv(context, std::span<const RtInstanceMeta>(cpuMeta), SRV_InstanceMeta);
    primitives_ = UploadSrv(context, std::span<const RtPrimitive>(primitives), SRV_RtPrimitive);
    primitiveOffsets_ = UploadSrv(context, std::span<const UINT>(offsets), SRV_RtPrimitiveOffsets);
    primitiveUvs_ = UploadSrv(context, std::span<const RtPrimitiveUv>(primitiveUvs), SRV_RtPrimitiveUv);

    topLevel_.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
    topLevel_.Flags = FastTrace | AllowUpdate;
    topLevel_.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
    topLevel_.NumDescs = static_cast<UINT>(cpuInstanceDescs_.size());
    topLevel_.InstanceDescs = instanceDescs_->GetGPUVirtualAddress();
    tlas_ = allocate(topLevel_);
    tlas_->SetName(L"DXR City TLAS");
    scratch_ = context.CreateDefaultBuffer(scratchBytes, D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                           D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    scratch_->SetName(L"DXR scratch");

    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList4> commands;
    CheckHr(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator)),
            "Create static DXR allocator");
    CheckHr(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr,
                                      IID_PPV_ARGS(&commands)), "Create static DXR list");
    for (UINT i = 0; i < meshCount; ++i) {
        Build(commands.Get(), blasCity_[i].Get(), scratch_.Get(), BottomLevel(geometries[i], FastTrace));
    }
    context.SubmitImmediate(commands.Get());
    // SubmitImmediate has waited on the build fence. Only TLAS transforms
    // change as the racer moves, so release all transient BLAS inputs.
    cityVertexBuffers_.clear();
    cityIndexBuffers_.clear();
    const auto topInfo=Prebuild(device,topLevel_);
    const auto topBytes=std::max(topInfo.ScratchDataSizeInBytes,topInfo.UpdateScratchDataSizeInBytes);
    if(topBytes<scratchBytes) {
        scratch_=context.CreateDefaultBuffer(topBytes,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                            D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
        scratch_->SetName(L"DXR instance scratch");
    }

    D3D12_SHADER_RESOURCE_VIEW_DESC view{};
    view.ViewDimension = D3D12_SRV_DIMENSION_RAYTRACING_ACCELERATION_STRUCTURE;
    view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    view.RaytracingAccelerationStructure.Location = tlas_->GetGPUVirtualAddress();
    device->CreateShaderResourceView(nullptr, &view, context.CpuSlot(SRV_TLAS));
    tlasNeedsFullBuild_ = true;

    log << "DXR city + racer, " << meshCount << " BLAS / " << totalCityTris << " triangles\n";
}

// The rigid racer shares the city's primitive material table. Only its TLAS
// transform changes each tick, so reflections need no per-frame skinning/refit.
void RayTracing::Record(ID3D12GraphicsCommandList4* commands, UINT frameIndex, const FrameConstants& frame) {
    if (!tlas_) return;
    auto& transform = cpuInstanceDescs_.back().Transform;
    const auto r=frame.witchHeadRight, u=frame.witchHeadUp, f=frame.witchHeadForward;
    const auto p=frame.witchPos;
    const float pose[3][4]={{r.x,u.x,f.x,p.x},{r.y,u.y,f.y,p.y},{r.z,u.z,f.z,p.z}};
    std::memcpy(transform, pose, sizeof(pose));
    const UINT64 descOffset = UINT64{frameIndex} * instanceDescFrameBytes_;
    std::memcpy(mappedInstanceDescs_ + descOffset, cpuInstanceDescs_.data(),
                cpuInstanceDescs_.size() * sizeof(D3D12_RAYTRACING_INSTANCE_DESC));
    topLevel_.InstanceDescs = instanceDescs_->GetGPUVirtualAddress() + descOffset;
    OrderAsBuild(commands, tlas_.Get());
    const bool doFullBuild = tlasNeedsFullBuild_ || framesSinceFullTlasBuild_ >= 120u;
    Build(commands, tlas_.Get(), scratch_.Get(), topLevel_, doFullBuild ? nullptr : tlas_.Get());
    if (doFullBuild) {
        tlasNeedsFullBuild_ = false;
        framesSinceFullTlasBuild_ = 0u;
    } else {
        ++framesSinceFullTlasBuild_;
    }
}
} // namespace ww
