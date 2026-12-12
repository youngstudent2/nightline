#include "Common/SharedCB.hlsli"
cbuffer Cull : register(b1) { uint totalProps; uint passTwo; }
struct Prop { row_major float4x4 transform; float4 tint; float3 scale; uint arch; };
struct Meta { float3 center; float radius; uint arch, base, capacity, flags; };

// Logical bucket headers {base, total visible, first pass count, reserved} precede
// dispatch args, the 64-bit recovery predicate, and two PSO-sorted streams.
static const uint buckets=58, streamOffset=1024, stride=64;
static const uint dispatchOffset=buckets*16, predicateOffset=dispatchOffset+16;

bool Outside(float4 plane, Meta b) {
    return dot(plane,float4(b.center,1)) < -b.radius*length(plane.xyz);
}
bool InFrustum(Meta b) {
    float4x4 cols=transpose(viewProjNoJitter);
    return !(Outside(cols[3]+cols[0],b) || Outside(cols[3]-cols[0],b) ||
             Outside(cols[3]+cols[1],b) || Outside(cols[3]-cols[1],b) ||
             Outside(cols[2],b) || Outside(cols[3]-cols[2],b));
}
bool Occluded(Meta b, float4x4 vp, float2 jitter) {
    float4x4 cols=transpose(vp);
    float4 clip=mul(float4(b.center,1),vp);
    float3 forward=cols[3].xyz;
    float dw=b.radius*length(forward);
    if (clip.w<=dw || clip.w-clip.z <= b.radius*length(cols[3].xyz-cols[2].xyz)) return false;
    float2 extent=b.radius*float2(length(cols[0].xyz),length(cols[1].xyz));
    float2 a=clip.xy-extent, c=clip.xy+extent;
    float2 lo=min(a/(clip.w-dw),a/(clip.w+dw));
    float2 hi=max(c/(clip.w-dw),c/(clip.w+dw));
    float2 uvMin=float2(lo.x,-hi.y)*.5+.5+(jitter-1)*invScreenSize;
    float2 uvMax=float2(hi.x,-lo.y)*.5+.5+(jitter+1)*invScreenSize;
    if (any(uvMax<0) || any(uvMin>1)) return false;
    uvMin=saturate(uvMin); uvMax=saturate(uvMax);
    float2 size=(uvMax-uvMin)*hizParams.xy;
    uint m=min(uint(ceil(log2(max(1,max(size.x,size.y))))),uint(hizParams.z)-1);
    uint2 dim=max(1u,uint2(hizParams.xy)>>m);
    uint2 first=min(uint2(uvMin*dim),dim-1), last=min(uint2(uvMax*dim),dim-1);
    if (any(last-first>1)) return false; // capped chain: four corners cannot cover the interior
    Texture2D<float> hiz=ResourceDescriptorHeap[250];
    float wall=min(min(hiz.Load(int3(first,m)),hiz.Load(int3(last,m))),
                   min(hiz.Load(int3(first.x,last.y,m)),hiz.Load(int3(last.x,first.y,m))));
    float4 nearest=mul(float4(b.center-normalize(forward)*b.radius,1),vp);
    return nearest.z/nearest.w < wall-1e-5;
}
uint Lod(Meta b, float d2) {
    if (b.arch>=3) return 0;
    if (b.arch==1) return d2<85*85 ? 0 : (d2<260*260 ? 1 : 2);
    float ratio=b.radius/max(1,sqrt(d2));
    return ratio>.045 ? 0 : (ratio>.011 ? 1 : 2);
}
void Emit(uint id, Meta b, uint lod) {
    uint bucket=b.arch<3 ? b.arch*3+lod : b.arch+12;
    RWByteAddressBuffer args=ResourceDescriptorHeap[264];
    uint index;
    args.InterlockedAdd(bucket*16+4,1,index);
    StructuredBuffer<Prop> props=ResourceDescriptorHeap[261];
    RWStructuredBuffer<Prop> visible=ResourceDescriptorHeap[263];
    visible[b.base+lod*b.capacity+index]=props[id];
}
[numthreads(64,1,1)]
void ResetIndirectCS(uint i : SV_GroupIndex) {
    RWByteAddressBuffer args=ResourceDescriptorHeap[264];
    if (i<buckets) args.Store2(i*16+4,0);
    if (i==0) {
        RWStructuredBuffer<uint> candidates=ResourceDescriptorHeap[265];
        candidates[0]=0;
        args.Store2(predicateOffset,0);
    }
}
[numthreads(64,1,1)]
void CullPass1CS(uint id : SV_DispatchThreadID) {
    if (id>=totalProps) return;
    StructuredBuffer<Meta> bounds=ResourceDescriptorHeap[262];
    Meta b=bounds[id];
    float3 d=b.center-cameraPos;
    float d2=dot(d,d), reach=asfloat(b.flags)+b.radius;
    if (d2>reach*reach || !InFrustum(b)) return;
    if (hizParams.w>.5 && Occluded(b,prevViewProjNoJitter,jitterParams.zw)) {
        RWStructuredBuffer<uint> candidates=ResourceDescriptorHeap[265];
        uint index;
        InterlockedAdd(candidates[0],1,index);
        candidates[index+1]=id;
    } else Emit(id,b,Lod(b,d2));
}
[numthreads(64,1,1)]
void CullPass2CS(uint i : SV_DispatchThreadID) {
    StructuredBuffer<uint> candidates=ResourceDescriptorHeap[266];
    if (i>=candidates[0]) return;
    uint id=candidates[i+1];
    StructuredBuffer<Meta> bounds=ResourceDescriptorHeap[262];
    Meta b=bounds[id];
    if (!Occluded(b,viewProjNoJitter,jitterParams.xy)) {
        float3 d=b.center-cameraPos;
        Emit(id,b,Lod(b,dot(d,d)));
    }
}
[numthreads(64,1,1)]
void PrepareDrawsCS(uint i : SV_GroupIndex) {
    RWByteAddressBuffer args=ResourceDescriptorHeap[264];
    if (i>=buckets) return;
    uint z=streamOffset+i*stride, shade=z+buckets*stride;
    // Map the six leaf commands to their matching solid slice.
    uint bucket=args.Load(z+56);
    if (bucket>=9 && bucket<15) bucket=(bucket-9)/2*3+(bucket-9)%2;
    uint2 header=args.Load2(bucket*16);
    uint first=passTwo ? args.Load(bucket*16+8) : 0;
    args.Store(z+32,header.x+first);
    args.Store(z+40,header.y-first);
    args.Store(shade+32,header.x);
    args.Store(shade+40,header.y);
    if (!passTwo) {
        // One writer per logical bucket, even when solid and leaf share a slice.
        args.Store(i*16+8,args.Load(i*16+4));
        if (i==0) {
            StructuredBuffer<uint> candidates=ResourceDescriptorHeap[266];
            args.Store3(dispatchOffset,uint3((candidates[0]+63)/64,1,1));
        }
    } else if (header.y>first) {
        uint unused;
        args.InterlockedOr(predicateOffset,1,unused);
    }
}
