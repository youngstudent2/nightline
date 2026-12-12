// Included inside namespace ww. Mirrors TransitAxis, DeckPath and Taxi in
// Common/Traffic.hlsli. Only the non-street runs of BuildTraffic (tag 81).
using DirectX::XMFLOAT3;
inline bool TransitBox(int lane,float slot,float time,XMFLOAT3& lo,XMFLOAT3& hi) {
    if(lane<184 || lane>301 || (lane>=280 && lane<=283)) return false;
    struct Path {
        float x,z,fx,fz,len,speed,yMin,yMax,halfX,halfZ;
    };
    static const auto paths=[] {
        std::array<Path,118> result{};
        auto add=[&](int r,float x,float z,float len,float width,float y,float fx,float fz) {
            // Full size also encloses every stage of the terminal fade.
            // Mirrors/side pods reach 1.493 m, rear ion wakes 5.72 + 2.48 m.
            const float half=r<98?5.8f:8.25f;
            const float bob=r>=98 && r!=127?.37f:0.f;
            const float hx=std::abs(fx)*half+std::abs(fz)*1.55f;
            const float hz=std::abs(fz)*half+std::abs(fx)*1.55f;
            for(int way=0;way<2;++way) {
                const int n=r*2+way;
                const float s=way?-1.f:1.f;
                const float speed=r<98?17.f+1.52f*(n%5):
                    r==127?26.5f:r>127?23.f+1.38f*(n%6):31.f+3.16f*(n%8);
                result[n-184]={x+s*fz*width,z-s*fx*width,s*fx,s*fz,len,speed,
                               y-.75f-bob,y+2.77f+bob,hx,hz};
            }
        };
        auto deck=[&](int r,float ax,float az,float bx,float bz,float w,float level,float dx,float dz) {
            const float len=std::sqrt((bx-ax)*(bx-ax)+(bz-az)*(bz-az));
            const float scale=1.f/std::sqrt(dx*dx+dz*dz);
            add(r,(ax+bx)*.5f,(az+bz)*.5f,len,w,level+2.155f,dx*scale,dz*scale);
        };
        // Bridge headings use the shader's survey axes, not the rounded endpoints.
        deck(92,-61,-784,61,-784,3,19,1,0);
        deck(93,-60,-523.656f,406,-554,4,18,645,-42);
        deck(94,-64,-210.736f,64,-199.695f,3,19,371,32);
        deck(95,-59,271,459,271,3.8f,29,1,0);
        deck(96,544,-430,544,187,3,18,0,1);
        deck(97,-504,-930,-504,943,3.45f,36,0,1);
        auto air=[&](int r,float x,float z,float len,float w,float y) {
            const bool north=r<=100 || (r>=103 && r<=116) || r==123 || r==124 ||
                             (r>=128 && r<=131) || (r>=142 && r<=144);
            add(r,x,z,len,w,y,north?0.f:1.f,north?1.f:0.f);
        };
        air(98,0,-629,1622,19.5f,39);
        air(99,0,-629,1622,28,154);
        air(100,0,-629,1622,22.5f,84);
        air(101,271,284,380,14,56);
        air(102,271,-540,380,15,59);
        air(103,540,-89,610,15,101);
        air(104,540,-89,610,21,33);
        for(int j=0;j<12;++j)
            air(105+j,(j<8?-1.5f-2*j:8.5f+2*(j-8))*91,0,2990,2.3f,88.f+53*(j%3));
        for(int j=0;j<6;++j)
            air(117+j,0,j<3?-1100.f+400*j:300.f+400*(j-3),3010,3.3f,214.f+21*(j%3));
        air(123,-1575,0,2970,16,73);
        air(124,1575,0,2970,16,146);
        air(125,0,-1596,3050,17,127);
        air(126,0,1596,3050,17,176);
        air(127,0,-300,2980,1.72f,28.45f);
        air(128,-773.5f,-180,1700,2.14f,41);
        air(129,-136.5f,-180,1700,2.14f,54);
        air(130,136.5f,-180,1700,2.14f,42);
        air(131,591.5f,-180,1700,2.14f,56);
        air(132,0,-400,2210,1.91f,27);
        air(133,0,-200,2210,1.91f,47);
        air(134,0,-100,2210,1.91f,26);
        constexpr float levels[]{62,98,94,46,115};
        for(int j=0;j<5;++j) air(135+j,0,-300.f+100*j,598,2.15f,levels[j]);
        air(142,0,1030,974,13,31);
        air(143,0,1030,974,24,56);
        air(144,0,1030,974,7,98);
        for(int r=145;r<=150;++r) air(r,0,900.f+100*(r-145),980,2.47f,66.f+6*(r%5));
        return result;
    }();

    const Path& p=paths[lane-184];
    const float travel=time*p.speed;
    const float cycle=slot+travel/p.len;
    if(!std::isfinite(cycle)) return false;
    const float along=(cycle-std::floor(cycle)-.5f)*p.len;
    // Allow for different floating-point contraction/division on the GPU.
    // Near a wrap, either terminal is possible, so bound the entire lane.
    const float pad=.02f+1.5e-6f*(std::abs(travel)+std::abs(slot)*p.len);
    const bool wrap=std::abs(along)+pad>=.5f*p.len;
    float x=p.x+p.fx*along, z=p.z+p.fz*along;
    float hx=p.halfX+pad, hz=p.halfZ+pad;
    if(wrap) {
        x=p.x; z=p.z;
        hx=p.halfX+.5f*p.len*std::abs(p.fx);
        hz=p.halfZ+.5f*p.len*std::abs(p.fz);
        if(lane/2==127) { z-=2.9f; hz+=2.9f; }
    } else if(lane/2==127) {
        // All three coaches steer by the middle car. CommuterZ's slope
        // never exceeds 0.19, so the same position tolerance covers z.
        const float phase=slot*8.f;
        const float coach=std::nearbyint(((p.fx>0?.607f:.076f)-(phase-std::floor(phase)))*(372.5f/12.1f));
        const float d=std::abs(x+p.fx*(coach-1.f)*12.1f+504.f);
        const float u=std::clamp((d-69.f)/47.f,0.f,1.f);
        z-=5.8f*(1.f-u*u*(3.f-2.f*u));
    }
    lo={x-hx,p.yMin,z-hz};
    hi={x+hx,p.yMax,z+hz};
    return true;
}
