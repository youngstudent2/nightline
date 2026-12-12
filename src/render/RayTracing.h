#pragma once
#include "DxContext.h"
#include "../world/CityWorld.h"
#include <cstdint>
#include <vector>

namespace ww {
class RayTracing {
public:
    static constexpr UINT MaxTlasInstances = 1024u;
    static constexpr UINT MaskProps = 0x01u;

    ~RayTracing();
    void Initialize(const DxContext& context, const CityWorld& city, const WorldMesh& ship, std::ostream& log);
    [[nodiscard]] bool IsInitialized() const noexcept { return tlas_ != nullptr; }

    void Record(ID3D12GraphicsCommandList4* commands, UINT frameIndex, const FrameConstants& frame);

private:
    struct RtInstanceMeta {
        XMFLOAT4 baseColor, params;
    };
    static_assert(sizeof(RtInstanceMeta) == 32);

    template<class T>
    using Ptr = Microsoft::WRL::ComPtr<T>;

    Ptr<ID3D12Resource> tlas_, scratch_;
    std::vector<Ptr<ID3D12Resource>> blasCity_;
    std::vector<Ptr<ID3D12Resource>> cityVertexBuffers_, cityIndexBuffers_;
    Ptr<ID3D12Resource> instanceDescs_, instanceMeta_, primitives_, primitiveOffsets_, primitiveUvs_;
    std::vector<D3D12_RAYTRACING_INSTANCE_DESC> cpuInstanceDescs_;
    std::byte* mappedInstanceDescs_ = nullptr;
    UINT64 instanceDescFrameBytes_ = 0;
    UINT framesSinceFullTlasBuild_ = 0;
    bool tlasNeedsFullBuild_ = true;
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS topLevel_{};
};
} // namespace ww
