#include "AsyncQueue.h"
#include "../core/Types.h"

namespace ww {
void BarrierBatcher::Transition(ID3D12Resource* resource,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after) {
    if (count_==barriers_.size()) Flush();
    auto& b=barriers_[count_++];
    b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition={resource,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,before,after};
}
void BarrierBatcher::Uav(ID3D12Resource* resource) {
    if (count_==barriers_.size()) Flush();
    auto& b=barriers_[count_++];
    b.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;
    b.UAV.pResource=resource;
}
void BarrierBatcher::Flush() {
    if (count_) list_->ResourceBarrier(count_,barriers_.data());
    count_=0;
}

void AsyncQueue::Create(ID3D12Device* device,D3D12_COMMAND_LIST_TYPE type,const wchar_t* name) {
    D3D12_COMMAND_QUEUE_DESC desc{};
    desc.Type=type;
    CheckHr(device->CreateCommandQueue(&desc,IID_PPV_ARGS(&queue_)),"Create async queue");
    queue_->SetName(name);
    CheckHr(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence_)),"Create async fence");
    for (auto& allocator : allocators_)
        CheckHr(device->CreateCommandAllocator(type,IID_PPV_ARGS(&allocator)),"Create async allocator");
    CheckHr(device->CreateCommandList(0,type,allocators_[0].Get(),nullptr,IID_PPV_ARGS(&list_)),"Create async list");
    CheckHr(list_->Close(),"Close initial async list");
}
ID3D12GraphicsCommandList* AsyncQueue::Begin(UINT frame) {
    // Graphics joins each submission before signaling the fence protecting this allocator ring.
    CheckHr(allocators_[frame]->Reset(),"Reset async allocator");
    CheckHr(list_->Reset(allocators_[frame].Get(),nullptr),"Reset async list");
    return list_.Get();
}
UINT64 AsyncQueue::Submit() {
    CheckHr(list_->Close(),"Close async list");
    ID3D12CommandList* lists[]{list_.Get()};
    queue_->ExecuteCommandLists(1,lists);
    CheckHr(queue_->Signal(fence_.Get(),submitted_+1),"Signal async fence");
    return ++submitted_;
}
void AsyncQueue::Wait(ID3D12Fence* fence,UINT64 value) const {
    CheckHr(queue_->Wait(fence,value),"Async queue GPU wait");
}
void AsyncQueue::Drain() const {
    if (fence_ && fence_->GetCompletedValue()<submitted_)
        CheckHr(fence_->SetEventOnCompletion(submitted_,nullptr),"Drain async queue");
}
void AsyncQueue::CreateTiming(ID3D12Device* device,UINT count) {
    const D3D12_QUERY_HEAP_DESC queries{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,count,0};
    CheckHr(queue_->GetTimestampFrequency(&frequency_),"Compute timestamp frequency");
    CheckHr(device->CreateQueryHeap(&queries,IID_PPV_ARGS(&queries_)),"Compute timestamps");
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type=D3D12_HEAP_TYPE_READBACK;
    heap.CreationNodeMask=heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width=count*sizeof(UINT64);
    desc.Height=desc.SampleDesc.Count=1;
    desc.DepthOrArraySize=desc.MipLevels=1;
    desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    CheckHr(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_COPY_DEST,
                                            nullptr,IID_PPV_ARGS(&ticks_)),"Compute timestamp readback");
}
}
