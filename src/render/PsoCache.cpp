#include "PsoCache.h"
#include <algorithm>
#include <cstring>
#include <utility>

namespace ww {
using Microsoft::WRL::ComPtr;
using render_cache::Fnv1a;
namespace fs = std::filesystem;
namespace {
std::uint64_t GraphicsHash(const D3D12_GRAPHICS_PIPELINE_STATE_DESC& desc) {
    Fnv1a hash;
    hash.AddString("WindwardWitch graphics PSO v1");
    for (const auto& shader : {desc.VS, desc.PS, desc.DS, desc.HS, desc.GS}) {
        hash.AddBytes(shader.pShaderBytecode, shader.BytecodeLength);
    }
    // Hash fields, semantic names and array contents so addresses and struct padding
    // cannot affect cache keys between processes.
    const auto& layout = desc.InputLayout;
    hash.AddValues(layout.NumElements);
    for (UINT i = 0; i < layout.NumElements; ++i) {
        const auto& e = layout.pInputElementDescs[i];
        hash.AddString(e.SemanticName);
        hash.AddValues(e.SemanticIndex, e.Format, e.InputSlot, e.AlignedByteOffset, e.InputSlotClass,
                       e.InstanceDataStepRate);
    }
    const auto& stream = desc.StreamOutput;
    hash.AddValues(stream.NumEntries, stream.NumStrides, stream.RasterizedStream);
    for (UINT i = 0; i < stream.NumEntries; ++i) {
        const auto& e = stream.pSODeclaration[i];
        hash.AddString(e.SemanticName ? e.SemanticName : "");
        hash.AddValues(e.Stream, e.SemanticIndex, e.StartComponent, e.ComponentCount, e.OutputSlot);
    }
    hash.AddBytes(stream.pBufferStrides, sizeof(UINT) * stream.NumStrides);
    const auto& blend = desc.BlendState;
    hash.AddValues(blend.AlphaToCoverageEnable, blend.IndependentBlendEnable);
    for (const auto& rt : blend.RenderTarget) {
        hash.AddValues(rt.BlendEnable, rt.LogicOpEnable, rt.SrcBlend, rt.DestBlend, rt.BlendOp,
                       rt.SrcBlendAlpha, rt.DestBlendAlpha, rt.BlendOpAlpha, rt.LogicOp, rt.RenderTargetWriteMask);
    }
    const auto& r = desc.RasterizerState;
    hash.AddValues(r.FillMode, r.CullMode, r.FrontCounterClockwise, r.DepthBias, r.DepthBiasClamp,
                   r.SlopeScaledDepthBias, r.DepthClipEnable, r.MultisampleEnable, r.AntialiasedLineEnable,
                   r.ForcedSampleCount, r.ConservativeRaster);
    const auto& depth = desc.DepthStencilState;
    hash.AddValues(depth.DepthEnable, depth.DepthWriteMask, depth.DepthFunc, depth.StencilEnable,
                   depth.StencilReadMask, depth.StencilWriteMask);
    for (const auto& face : {depth.FrontFace, depth.BackFace}) {
        hash.AddValues(face.StencilFailOp, face.StencilDepthFailOp, face.StencilPassOp, face.StencilFunc);
    }
    hash.AddValues(desc.SampleMask, desc.IBStripCutValue, desc.PrimitiveTopologyType, desc.NumRenderTargets,
                   desc.DSVFormat, desc.SampleDesc.Count, desc.SampleDesc.Quality, desc.NodeMask, desc.Flags);
    for (const auto format : desc.RTVFormats) hash.AddValues(format);
    hash.AddBytes(desc.CachedPSO.pCachedBlob, desc.CachedPSO.CachedBlobSizeInBytes);
    return hash.Value();
}

std::uint64_t ComputeHash(const D3D12_COMPUTE_PIPELINE_STATE_DESC& desc) {
    Fnv1a hash;
    hash.AddString("WindwardWitch compute PSO v1");
    hash.AddBytes(desc.CS.pShaderBytecode, desc.CS.BytecodeLength);
    hash.AddValues(desc.NodeMask, desc.Flags);
    hash.AddBytes(desc.CachedPSO.pCachedBlob, desc.CachedPSO.CachedBlobSizeInBytes);
    return hash.Value();
}
}

void PsoCache::Initialize(ID3D12Device* device, const DXGI_ADAPTER_DESC3& adapter, const fs::path& directory) {
    device_ = device;
    path_ = directory / std::format(L"pso_indexed_v1_sdk{}_{:04x}_{:04x}_{:02x}.bin",
                                    D3D12_SDK_VERSION, adapter.VendorId, adapter.DeviceId, adapter.Revision);
    ComPtr<ID3D12Device1> device1;
    HRESULT status = device_.As(&device1);
    if (SUCCEEDED(status)) {
        try {
            if (auto bytes = render_cache::ReadFile(path_); bytes && !bytes->empty()) {
                libraryData_ = std::move(*bytes);
                // One atomic file contains the native library followed by its key index and count.
                // D3D12 reports a debug warning when LoadPipeline probes an absent key.
                uint64_t count = 0;
                if (libraryData_.size() < sizeof(count)) throw std::runtime_error("Missing PSO index");
                std::memcpy(&count, libraryData_.data() + libraryData_.size() - sizeof(count), sizeof(count));
                if (count > (libraryData_.size() - sizeof(count)) / sizeof(uint64_t))
                    throw std::runtime_error("Invalid PSO index length");
                const auto indexBytes = static_cast<size_t>(count) * sizeof(uint64_t);
                const size_t blobBytes = libraryData_.size() - sizeof(count) - indexBytes;
                storedKeys_.resize(static_cast<size_t>(count));
                if (indexBytes) std::memcpy(storedKeys_.data(), libraryData_.data() + blobBytes, indexBytes);
                status = device1->CreatePipelineLibrary(libraryData_.data(), blobBytes, IID_PPV_ARGS(&library_));
                if (SUCCEEDED(status)) return;
                log_ << std::format("PSO cache library rejected (0x{:08x}); starting empty\n", static_cast<UINT>(status));
                libraryData_.clear();
            } else if (fs::exists(path_)) {
                log_ << "PSO cache library unreadable or empty; starting empty\n";
            }
        } catch (const std::exception& error) {
            log_ << "PSO cache read failed: " << error.what() << '\n';
        }
        storedKeys_.clear();
        status = device1->CreatePipelineLibrary(nullptr, 0, IID_PPV_ARGS(&library_));
    }
    if (FAILED(status)) {
        log_ << std::format("PSO pipeline library unavailable (0x{:08x}); using device creation\n", static_cast<UINT>(status));
    }
}

template<class Desc, class Load, class Create>
ComPtr<ID3D12PipelineState> PsoCache::CreatePipeline(std::wstring_view key, const Desc& desc,
                                                    std::uint64_t hash, Load load, Create create) {
    const auto name = std::format(L"{}_{:016x}", key, hash);
    Fnv1a indexKey;
    indexKey.AddBytes(name.data(), name.size() * sizeof(wchar_t));
    ComPtr<ID3D12PipelineState> pso;
    if (library_ && std::ranges::find(storedKeys_, indexKey.Value()) != storedKeys_.end()) {
        const HRESULT status = (library_.Get()->*load)(name.c_str(), &desc, IID_PPV_ARGS(&pso));
        if (SUCCEEDED(status)) {
            ++stats_.hits;
            return pso;
        }
        if (status != E_INVALIDARG) {
            log_ << std::format("PSO cache load failed for {} (0x{:08x})\n", Utf8(key), static_cast<UINT>(status));
        }
    }
    ++stats_.misses;
    CheckHr((device_.Get()->*create)(&desc, IID_PPV_ARGS(pso.ReleaseAndGetAddressOf())), "Create PSO for " + Utf8(key));
    if (library_) {
        const HRESULT status = library_->StorePipeline(name.c_str(), pso.Get());
        if (SUCCEEDED(status)) {
            storedKeys_.push_back(indexKey.Value());
            dirty_ = true;
        } else log_ << std::format("Warning: PSO cache store failed for {} (0x{:08x})\n", Utf8(key), static_cast<UINT>(status));
    }
    return pso;
}

ComPtr<ID3D12PipelineState> PsoCache::CreateGraphicsPipelineState(
    std::wstring_view key, const D3D12_GRAPHICS_PIPELINE_STATE_DESC& desc) {
    return CreatePipeline(key, desc, GraphicsHash(desc), &ID3D12PipelineLibrary::LoadGraphicsPipeline,
                          &ID3D12Device::CreateGraphicsPipelineState);
}

ComPtr<ID3D12PipelineState> PsoCache::CreateComputePipelineState(
    std::wstring_view key, const D3D12_COMPUTE_PIPELINE_STATE_DESC& desc) {
    return CreatePipeline(key, desc, ComputeHash(desc), &ID3D12PipelineLibrary::LoadComputePipeline,
                          &ID3D12Device::CreateComputePipelineState);
}

void PsoCache::Flush() {
    if (!dirty_) return;
    try {
        std::vector<std::byte> data(library_->GetSerializedSize());
        CheckHr(library_->Serialize(data.data(), data.size()), "Serialize PSO library");
        const uint64_t count = storedKeys_.size();
        const auto keys = std::as_bytes(std::span(storedKeys_));
        data.insert(data.end(), keys.begin(), keys.end());
        const auto trailer = std::as_bytes(std::span(&count, 1));
        data.insert(data.end(), trailer.begin(), trailer.end());
        render_cache::WriteFileAtomically(path_, data);
        dirty_ = false;
    } catch (const std::exception& error) {
        log_ << "Warning: PSO cache write failed: " << error.what() << '\n';
    }
}

render_cache::Stats PsoCache::TakeStats() noexcept {
    return std::exchange(stats_, {});
}
}
