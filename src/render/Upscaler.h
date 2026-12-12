#pragma once
#include "../core/Types.h"
#include "RenderSlots.h"
#include <d3d12.h>

namespace ww {
// Inputs are shader-readable, top-left active subrect, reverse Z. Motion is previous UV minus
// current UV without jitter. FrameConstants carries render, allocation and display extents,
// both jitter samples in render pixels, unjittered camera transforms and history validity.
struct UpscaleFrame {
    ID3D12GraphicsCommandList* commands;
    const FrameConstants& constants;
    UINT frameIndex, frameNumber;
    ID3D12Resource *color, *depth, *velocity, *reactive;
    ID3D12Resource* displayOutput; // Dedicated RGBA16F UAV available to SDK backends.
    ID3D12Resource* currentHistory;
    RenderSlot previousSrv, currentSrv, currentUav;
    ID3D12DescriptorHeap* sceneHeap;
    ID3D12DescriptorHeap* samplerHeap;
    ID3D12RootSignature* computeRoot;
    D3D12_GPU_VIRTUAL_ADDRESS frameCB;
    void SetOutputWritable(bool writable) const {
        D3D12_RESOURCE_BARRIER barrier{};
        const auto read = D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE;
        const auto write = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
        barrier.Transition = {displayOutput, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                              writable ? read : write, writable ? write : read};
        commands->ResourceBarrier(1, &barrier);
    }
    void RestoreComputeBindings() const {
        ID3D12DescriptorHeap* heaps[]{sceneHeap, samplerHeap};
        commands->SetDescriptorHeaps(2, heaps);
        commands->SetComputeRootSignature(computeRoot);
        commands->SetComputeRootConstantBufferView(0, frameCB);
        commands->SetComputeRootDescriptorTable(3, samplerHeap->GetGPUDescriptorHandleForHeapStart());
    }
};

class Upscaler {
public:
    virtual ~Upscaler() = default;
    // Scene heap, compute root and FrameCB are bound. Return a display-size, shader-readable
    // HDR output in both heaps. All input resources must be returned to their entry states.
    // SDKs return SRV_SceneColor on a recoverable provider failure after restoring state.
    virtual RenderSlot Record(const UpscaleFrame& frame) = 0;
};
}
