#pragma once
#include "../core/Types.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace ww {
struct HiZProjection {
    XMFLOAT2 lo, hi;
    float nearestDepth;
    unsigned mip;
};

// CPU reference for the shader. Bound numerator and positive denominator separately
// so the rectangle also encloses off-axis silhouettes under perspective.
inline std::optional<HiZProjection> ProjectHiZSphere(const XMFLOAT4X4& vp, XMFLOAT3 center, float radius,
    unsigned width, unsigned height, unsigned mips, XMFLOAT2 pixelSize, XMFLOAT2 jitter = {}) {
    if (!width || !height || !mips || radius < 0) return {};
    const auto matrix = XMLoadFloat4x4(&vp);
    const auto columns = XMMatrixTranspose(matrix);
    const auto length = [](FXMVECTOR v) { return XMVectorGetX(XMVector3Length(v)); };
    const auto p = XMVectorSetW(XMLoadFloat3(&center),1);
    XMFLOAT4 clip;
    XMStoreFloat4(&clip,XMVector4Transform(p,matrix));
    const float dw=radius*length(columns.r[3]);
    if (clip.w <= dw || clip.w-clip.z <= radius*length(columns.r[3]-columns.r[2])) return {};
    const auto interval = [&](float numerator, unsigned axis) {
        const float extent=radius*length(columns.r[axis]);
        const float a=numerator-extent, b=numerator+extent;
        return XMFLOAT2{std::min(a/(clip.w-dw),a/(clip.w+dw)),std::max(b/(clip.w-dw),b/(clip.w+dw))};
    };
    const auto x=interval(clip.x,0), y=interval(clip.y,1);
    HiZProjection out{{.5f+.5f*x.x+(jitter.x-1)*pixelSize.x,.5f-.5f*y.y+(jitter.y-1)*pixelSize.y},
                      {.5f+.5f*x.y+(jitter.x+1)*pixelSize.x,.5f-.5f*y.x+(jitter.y+1)*pixelSize.y},0,0};
    if (out.hi.x<0 || out.hi.y<0 || out.lo.x>1 || out.lo.y>1) return {};
    out.lo.x=std::max(0.f,out.lo.x); out.lo.y=std::max(0.f,out.lo.y);
    out.hi.x=std::min(1.f,out.hi.x); out.hi.y=std::min(1.f,out.hi.y);
    const float extent=std::max({1.f,(out.hi.x-out.lo.x)*width,(out.hi.y-out.lo.y)*height});
    out.mip=std::min(mips-1,static_cast<unsigned>(std::ceil(std::log2(extent))));
    const auto covered = [&](float lo,float hi,unsigned dim) {
        dim=std::max(1u,dim>>out.mip);
        return std::min(unsigned(hi*dim),dim-1)-std::min(unsigned(lo*dim),dim-1)<=1;
    };
    if (!covered(out.lo.x,out.hi.x,width) || !covered(out.lo.y,out.hi.y,height)) return {};
    const auto nearest=XMVectorSetW(p-XMVector3Normalize(columns.r[3])*radius,1);
    const auto q=XMVector4Transform(nearest,matrix);
    out.nearestDepth=XMVectorGetZ(q)/XMVectorGetW(q);
    return out;
}
inline bool HiZOccluded(const std::optional<HiZProjection>& p, const std::array<float,4>& corners) {
    return p && p->nearestDepth < *std::min_element(corners.begin(),corners.end())-1e-5f;
}
}
