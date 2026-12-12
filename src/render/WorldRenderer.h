#pragma once
#include "DxContext.h"

#include "RayTracing.h"

#include "../world/CityWorld.h"
#include "../world/SceneLight.h"
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace ww {
struct DepthTiles;
class WorldRenderer final : public DxContext::ScenePass {
public:
    WorldRenderer();
    ~WorldRenderer() override;
    void ReloadShaders(const DxContext& context, std::ostream& log) override;
    void RecordCompute(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT frameIndex,
                       const FrameConstants& frame) override;
    void TransferComputeTextures(BarrierBatcher&, D3D12_RESOURCE_STATES, D3D12_RESOURCE_STATES) override;
    void RecordAsyncCompute(const DxContext&, ID3D12GraphicsCommandList*, UINT, const FrameConstants&) override;
    void RecordZPrepass(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT frameIndex) override;
    void Record(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT frameIndex) override;
    void RecordBirds(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT frameIndex) override;
    void RecordWater(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT frameIndex) override;
    void RecordWaterPrepass(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT frameIndex) override;
    void RecordAfterSky(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT frameIndex) override;

    void UpdateLightFocus(XMFLOAT3 focus);
    [[nodiscard]] UINT ActiveSceneLightCount() const noexcept { return static_cast<UINT>(sceneLights_.size()); }
    [[nodiscard]] const CityWorld& World() const { return city_; }

private:
    struct MeshBuffers {
        Microsoft::WRL::ComPtr<ID3D12Resource> vertices, indices;
        D3D12_VERTEX_BUFFER_VIEW vertexView{};
        D3D12_INDEX_BUFFER_VIEW indexView{};
        UINT indexCount = 0;
        bool backCull = true;
        struct Parcel {
            XMFLOAT3 low, high;
            UINT first, count;
            // Negative for fixed scenery. For paired cars one envelope
            // covers both cars throughout one block of the green wave.
            int lane=-1;
            float slot=0;
            float range=0;
        };
        std::vector<Parcel> parcels;
        std::vector<std::pair<UINT,UINT>> visible;
        void Select(const FrameConstants& frame,const DepthTiles& tiles);
        void Draw(ID3D12GraphicsCommandList* commands, UINT instanceCount = 1) const;
    };

    void UploadWorld(const DxContext& context, std::ostream& log);
    void CreateWindResources(const DxContext& context);
    void DrawCity(ID3D12GraphicsCommandList* commands, bool prepass) const;
    void DrawWater(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT frameIndex, bool prepass) const;
    void RecordWind(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT frameIndex,
                    const FrameConstants& frame);

    static constexpr UINT WakeResolution = 512;
    static constexpr UINT WeatherParticleCount = 16384;
    static constexpr UINT ParticleCount = 4096;
    CityWorld city_;
    std::vector<CityOccluder> solid_;
    std::unique_ptr<DepthTiles> tiles_;
    RayTracing rayTracing_;

    MeshBuffers ocean_;
    std::vector<MeshBuffers> cityMeshes_;
    size_t skimmerIndex_ = 0;
    bool showPace_ = false;
    UINT liveGateCount_ = 0;

    Microsoft::WRL::ComPtr<ID3D12PipelineState> cityPsoBack_, cityPsoBoth_, cityDepthBack_, cityDepthBoth_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> oceanPso_, oceanDepthPso_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> wakePso_, particleSimPso_, particlesPso_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> oceanInit_, oceanHorizontal_, oceanVertical_, weatherSim_, weatherDraw_;

    Microsoft::WRL::ComPtr<ID3D12Resource> cityAlbedoArray_, cityNormalArray_, cityRmahArray_, cityBillboardAtlas_, cityInteriorArray_, marketAtlas_;
    Microsoft::WRL::ComPtr<ID3D12Resource> hudAtlas_;

    Microsoft::WRL::ComPtr<ID3D12Resource> oceanH0_, oceanFftPing_, oceanDispArray_, oceanSlopeArray_, weatherParticles_;

    float bakedWindSpeed_ = -100.f;
    bool drawWeather_ = false;
    std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, 2> grassWake_, oceanWake_;
    Microsoft::WRL::ComPtr<ID3D12Resource> particles_;
    XMFLOAT2 previousWakeCenter_{};
    float wakeRemainder_ = 0.0f;
    unsigned readWake_ = 0;
    bool resetWake_ = true;


    XMFLOAT3 lightFocus_{};
    std::vector<SceneLight> sceneLights_;
    Microsoft::WRL::ComPtr<ID3D12Resource> lightBuffer_, lightUpload_;
    std::byte* lightMapping_ = nullptr;
    bool lightUploadPending_ = false;
};
} // namespace ww
