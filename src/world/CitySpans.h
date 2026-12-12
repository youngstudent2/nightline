#pragma once
#include "CityWorld.h"
#include <algorithm>
#include <cmath>

namespace ww {
struct CitySpan {
    XMFLOAT3 a,b;
    float halfWidth;
    bool rail;
};

// The road builder, engine reflections and the rain mask share one layout.
inline constexpr CitySpan CitySpans[]={
    {{406, 18, -554}, {451, 18, -533}, 8.5f, false},
    {{-48, 17, -936}, {-48, 17, 179}, 3.8f, true},
    {{48, 17, -936}, {48, 17, 179}, 3.8f, true},
    {{-234, 19, -784}, {224, 19, -784}, 8, false},
    {{-239, 18, -512}, {406, 18, -554}, 10, false},
    {{-183, 19, -221}, {188, 19, -189}, 7, false},
    {{-169, 19, 48}, {206, 19, 11}, 5, true},
    {{-233, 29, 271}, {460, 29, 271}, 9, false},
    {{-92, 170, -331}, {91, 170, -373}, 5.7f, true},
    {{451, 18, -533}, {544, 18, -430}, 7, false},
    {{544, 18, -430}, {544, 18, 187}, 7, false},
    {{544, 18, 187}, {455, 18, 270}, 7, false},
    {{417, 158, -250}, {672, 158, -288}, 5.2f, true},
    {{-504, 36, -930}, {-504, 36, 943}, 9.6f, false},
    {{-930, 38, 800}, {913, 38, 800}, 7.5f, true},
};

inline float UnderBridge(XMFLOAT3 p) noexcept {
    float cover=0;
    for(const auto& span:CitySpans) {
        const auto& a=span.a;
        const float gap=a.y-p.y;
        if(gap<=1 || gap>34) continue;
        const float dx=span.b.x-a.x, dz=span.b.z-a.z;
        const float px=p.x-a.x, pz=p.z-a.z;
        const float t=std::clamp((px*dx+pz*dz)/(dx*dx+dz*dz),0.f,1.f);
        const float x=px-dx*t,z=pz-dz*t;
        const float edge=span.halfWidth-std::sqrt(x*x+z*z);
        const float f=std::clamp(.5f+edge/(6.f+.27f*gap),0.f,1.f);
        cover=std::max(cover, f*f*(3-2*f)*std::clamp((34.f-gap)/18,0.f,1.f));
    }
    return cover;
}
}
