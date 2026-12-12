#pragma once
#include "../core/Types.h"
#include <array>
#include <d3d12.h>
#include <wrl/client.h>

namespace ww {
class BarrierBatcher {
public:
    explicit BarrierBatcher(ID3D12GraphicsCommandList* list) : list_(list) {}
    void Transition(ID3D12Resource*, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after);
    void Uav(ID3D12Resource*);
    void Flush();
private:
    ID3D12GraphicsCommandList* list_;
    std::array<D3D12_RESOURCE_BARRIER, 24> barriers_{};
    UINT count_{};
};

class AsyncQueue {
public:
    static constexpr UINT Frames = 3;
    void Create(ID3D12Device*, D3D12_COMMAND_LIST_TYPE, const wchar_t* name);
    ID3D12GraphicsCommandList* Begin(UINT frame);
    UINT64 Submit();
    void Wait(ID3D12Fence*, UINT64 value) const;
    void Drain() const;
    ID3D12Fence* Fence() const { return fence_.Get(); }
    void CreateTiming(ID3D12Device*, UINT queries);
    ID3D12QueryHeap* Queries() const { return queries_.Get(); }
    ID3D12Resource* Ticks() const { return ticks_.Get(); }
    void Calibrate(UINT64& gpu,UINT64& cpu) const { CheckHr(queue_->GetClockCalibration(&gpu,&cpu),"Calibrate compute clock"); }
    UINT64 Frequency() const { return frequency_; }
private:
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D12CommandQueue> queue_;
    Ptr<ID3D12Fence> fence_;
    std::array<Ptr<ID3D12CommandAllocator>, Frames> allocators_;
    Ptr<ID3D12GraphicsCommandList4> list_;
    Ptr<ID3D12QueryHeap> queries_;
    Ptr<ID3D12Resource> ticks_;
    UINT64 submitted_{}, frequency_{};
};
}
