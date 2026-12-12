#pragma once

#include "../core/Types.h"
#include "ShaderCompiler.h"
#include <d3d12.h>
#include <dxgi1_6.h>
#include <ostream>

namespace ww {
class PsoCache {
public:
    explicit PsoCache(std::ostream& log) : log_(log) {}

    void Initialize(ID3D12Device* device, const DXGI_ADAPTER_DESC3& adapter,
                    const std::filesystem::path& directory);
    Microsoft::WRL::ComPtr<ID3D12PipelineState> CreateGraphicsPipelineState(
        std::wstring_view key, const D3D12_GRAPHICS_PIPELINE_STATE_DESC& desc);
    Microsoft::WRL::ComPtr<ID3D12PipelineState> CreateComputePipelineState(
        std::wstring_view key, const D3D12_COMPUTE_PIPELINE_STATE_DESC& desc);
    void Flush();
    render_cache::Stats TakeStats() noexcept;

private:
    template<class Desc, class Load, class Create>
    Microsoft::WRL::ComPtr<ID3D12PipelineState> CreatePipeline(
        std::wstring_view key, const Desc& desc, std::uint64_t hash, Load load, Create create);

    std::ostream& log_;
    std::filesystem::path path_;
    Microsoft::WRL::ComPtr<ID3D12Device> device_;
    // The library borrows the input bytes until it is released.
    std::vector<std::byte> libraryData_;
    std::vector<std::uint64_t> storedKeys_;
    Microsoft::WRL::ComPtr<ID3D12PipelineLibrary> library_;
    render_cache::Stats stats_;
    bool dirty_ = false;
};
}
