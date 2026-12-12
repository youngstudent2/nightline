#pragma once
#include "DxContext.h"

namespace ww {
template<class T>
void StructuredSrv(const DxContext& context, ID3D12Resource* buffer, RenderSlot slot, UINT count,
                   UINT64 first = 0) {
    D3D12_SHADER_RESOURCE_VIEW_DESC view{};
    view.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
    view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    view.Buffer.FirstElement = first;
    view.Buffer.NumElements = count;
    view.Buffer.StructureByteStride = sizeof(T);
    context.Device()->CreateShaderResourceView(buffer, &view, context.CpuSlot(slot));
}

template<class T>
Microsoft::WRL::ComPtr<ID3D12Resource> StructuredStorage(const DxContext& context, UINT count, RenderSlot srv,
                                         RenderSlot uav, const wchar_t* name,
                                         D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE) {
    auto buffer = context.CreateDefaultBuffer(UINT64{count} * sizeof(T), state,
                                              D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    buffer->SetName(name);
    StructuredSrv<T>(context, buffer.Get(), srv, count);
    D3D12_UNORDERED_ACCESS_VIEW_DESC view{};
    view.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
    view.Buffer.NumElements = count;
    view.Buffer.StructureByteStride = sizeof(T);
    context.Device()->CreateUnorderedAccessView(buffer.Get(), nullptr, &view, context.CpuSlot(uav));
    return buffer;
}
}
