// Run from a VS x64 tools prompt inside tests, or compile from the root with:
// cl /nologo /O2 /EHsc /W4 /std:c++20 /fp:precise tests/DepthTilesTests.cpp && DepthTilesTests.exe
#include <DirectXMath.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

namespace ww {
using namespace DirectX;
struct FrameConstants { XMFLOAT4X4 viewProj; XMFLOAT3 cameraPos; };
struct CityOccluder { XMFLOAT3 low,high; };
#include "../src/render/DepthTiles.inl"

void Check(bool pass,const char* label) {
    if(!pass) { std::fprintf(stderr,"FAIL %s\n",label); std::exit(1); }
}
FrameConstants Camera(XMFLOAT3 eye,XMFLOAT3 dir,float roll=0,float aspect=16.f/9,float jitter=0) {
    FrameConstants f{};
    const auto axis=XMVector3Normalize(XMLoadFloat3(&dir));
    auto up=std::abs(dir.y)>.98f?XMVectorSet(0,0,1,0):XMVectorSet(0,1,0,0);
    up=XMVector3Rotate(up,XMQuaternionRotationNormal(axis,roll));
    f.cameraPos=eye;
    const auto view=XMMatrixLookToLH(XMLoadFloat3(&eye),axis,up);
    const auto projection=XMMatrixPerspectiveFovLH(XM_PIDIV2,aspect,32000.f,.35f);
    XMStoreFloat4x4(&f.viewProj,view*projection*XMMatrixTranslation(jitter,-jitter*.7f,0));
    return f;
}
bool Hidden(const DepthTiles& d,XMFLOAT3 lo,XMFLOAT3 hi) {
    return d.Hidden(XMLoadFloat3(&lo),XMLoadFloat3(&hi));
}
void Controls() {
    DepthTiles d;
    const auto f=Camera({0,0,0},{0,0,1});
    const CityOccluder wall{{-5,-4,10},{5,4,14}};
    auto middle=[&] {return Hidden(d,{-1,-1,30},{1,1,32});};
    Check(!middle(),"no build");
    d.Build(f,{wall});
    Check(middle(),"fully behind front");
    Check(!Hidden(d,wall.low,wall.high),"self");
    Check(!Hidden(d,{-1,-1,6},{1,1,7}),"in front");
    Check(!Hidden(d,{-1,-1,10.34f},{1,1,14}),"depth margin");
    Check(Hidden(d,{-1,-1,10.36f},{1,1,14}),"just beyond margin");
    Check(!Hidden(d,{-1,-1,-4},{1,1,12}),"crosses eye");
    Check(!Hidden(d,{-1,-1,-4},{1,1,-1}),"behind viewer");
    Check(!Hidden(d,{100,1,30},{101,2,31}),"offscreen");
    Check(!Hidden(d,{14.8f,-1,30},{14.9f,1,31}),"partially covered tile");
    Check(!Hidden(d,{13,-1,30},{17,1,31}),"protrudes");
    Check(!Hidden(d,{-1,-1,.25f},{1,1,31}),"clip w");
    d.Build(f,{});
    Check(!middle(),"empty rebuild");
    d.Build(f,{{{-5,-4,.3f},{5,4,1}}});
    Check(!middle(),"reverse-Z near clipping");
    d.Build(f,{{{-5,-4,-2},{5,4,2}}});
    Check(!middle(),"eye inside");
    d.Build(f,{{{-5,-4,10},{-.02f,4,15}},{{.02f,-4,10},{5,4,15}}});
    Check(!middle(),"subpixel crack");
    d.Build(f,{{{-50,-50,10},{50,50,12}}});
    Check(Hidden(d,{45,-1,30},{60,1,31}),"viewport clipping");
    for(auto v:std::array<XMFLOAT3,6>{{{1,0,0},{0,1,0},{0,0,1},{-1,0,0},{0,-1,0},{0,0,-1}}}) {
        const XMFLOAT3 eye{-20*v.x,-20*v.y,-20*v.z};
        const auto g=Camera(eye,v,.37f);
        d.Build(g,{{{-4,-4,-4},{4,4,4}}});
        Check(Hidden(d,{20*v.x-1,20*v.y-1,20*v.z-1},{20*v.x+1,20*v.y+1,20*v.z+1}),"six axes");
    }
    std::puts("Targeted controls passed.");
}

// Independent oracle: a ray through every covered tile corner must hit a
// solid by the reported depth. Directions are scaled to one unit of clip w.
bool Hit(const XMFLOAT3& eye,const XMFLOAT3& dir,float farW,const std::vector<CityOccluder>& scene) {
    for(const auto& s:scene) {
        double start=.35, end=farW;
        auto axis=[&](double e,double d,double a,double b) {
            if(d==0) return e>=a && e<=b;
            const double x=(a-e)/d,y=(b-e)/d;
            start=std::max(start,std::min(x,y));
            end=std::min(end,std::max(x,y));
            return start<=end;
        };
        if(axis(eye.x,dir.x,s.low.x,s.high.x) && axis(eye.y,dir.y,s.low.y,s.high.y) &&
           axis(eye.z,dir.z,s.low.z,s.high.z)) return true;
    }
    return false;
}
void Sweep() {
    constexpr int W=192,H=108;
    std::mt19937 rng(8732);
    auto randf=[&](float lo,float hi) { return std::uniform_real_distribution<float>(lo,hi)(rng); };
    int tiles=0, boxes=0;
    DepthTiles d;
    std::vector<float> threshold(W*H);
    for(int view=0;view<32;view++) {
        const XMFLOAT3 eye{randf(-1500,1500),randf(10,260),randf(-1500,1500)};
        const auto f=Camera(eye,{randf(-1,1),randf(-.7f,.7f),randf(-1,1)},randf(-2,2),
                            randf(.63f,2.45f),randf(-.002f,.002f));
        const auto vp=XMLoadFloat4x4(&f.viewProj);
        const auto inv=XMMatrixInverse(nullptr,vp);
        const auto origin=XMLoadFloat3(&eye);
        auto ray=[&](float x,float y) {
            auto world=XMVector3TransformCoord(XMVectorSet(x*(2.f/W)-1,1-y*(2.f/H),.001f,1),inv);
            auto dir=XMVectorSetW(world-origin,0);
            return dir/XMVectorGetW(XMVector4Transform(dir,vp));
        };
        std::vector<CityOccluder> scene;
        for(int i=0;i<100;++i) {
            const float x=eye.x+randf(-460,460),z=eye.z+randf(-460,460);
            scene.push_back({{x,3,z},{x+randf(5,64),randf(90,315),z+randf(5,64)}});
        }
        d.Build(f,scene);
        for(int y=0;y<H;++y) for(int x=0;x<W;++x) {
            const auto dir=ray(x+.5f,y+.5f);
            auto hidden=[&](float w) {
                const auto point=origin+dir*w;
                return d.Hidden(point,point);
            };
            auto& limit=threshold[y*W+x];
            limit=4096;
            if(!hidden(limit)) continue;
            ++tiles;
            float lo=0;
            for(int k=0;k<22;k++) {
                const float mid=(lo+limit)*.5f;
                if(hidden(mid)) limit=mid; else lo=mid;
            }
            for(int j=0;j<2;j++) for(int i=0;i<2;i++) {
                XMFLOAT3 direction;
                XMStoreFloat3(&direction,ray(float(x+i),float(y+j)));
                Check(Hit(eye,direction,limit-.35f+.005f,scene),"tile corner ray");
            }
        }
        // Independently project random query boxes in double precision.
        const auto& m=f.viewProj;
        for(int i=0;i<2400;i++) {
            const auto point=origin+ray(randf(-20,W+20),randf(-20,H+20))*randf(.25f,1800);
            const auto ext=XMVectorSet(randf(.01f,36),randf(.01f,30),randf(.01f,36),0);
            if(!d.Hidden(point-ext,point+ext)) continue;
            boxes++;
            XMFLOAT3 a,b;
            XMStoreFloat3(&a,point-ext); XMStoreFloat3(&b,point+ext);
            double left=W,right=0,top=H,bottom=0,nearW=4096;
            for(int j=0;j<8;j++) {
                const double x=j&1?b.x:a.x, y=j&2?b.y:a.y, z=j&4?b.z:a.z;
                const double w=x*m._14+y*m._24+z*m._34+m._44;
                Check(w>.249,"query near clip");
                const double u=(1+(x*m._11+y*m._21+z*m._31+m._41)/w)*(.5*W);
                const double v=(1-(x*m._12+y*m._22+z*m._32+m._42)/w)*(.5*H);
                left=std::min(left,u); right=std::max(right,u);
                top=std::min(top,v); bottom=std::max(bottom,v);
                nearW=std::min(nearW,w);
            }
            for(int y=int(std::max(0.,top));y<=int(bottom) && y<H;y++)
                for(int x=int(std::max(0.,left));x<=int(right) && x<W;x++)
                    Check(nearW+.005>=threshold[y*W+x],"query rectangle includes visible tile");
        }
    }
    Check(tiles>10000 && boxes>1000,"sweep coverage");
    std::printf("Sweep passed: %d hidden tiles, %d ray checks, %d hidden boxes.\n",tiles,tiles*4,boxes);
}

void Bench() {
    DepthTiles d;
    std::vector<CityOccluder> scene,queries;
    std::mt19937 rng(213);
    auto randf=[&](float lo,float hi) { return std::uniform_real_distribution<float>(lo,hi)(rng); };
    for(int x=-24;x<=24;x++) for(int z=-22;z<=22;z++) {
        const float px=65.f*x,pz=70.f*z;
        scene.push_back({{px+11,5,pz+14},{px+56,randf(50,240),pz+54}});
    }
    const auto f=Camera({0,55,0},{.12f,-.03f,1},.02f);
    for(int i=0;i<6000;i++) {
        const float z=randf(3,1550),x=randf(-z,z),y=randf(5,230);
        queries.push_back({{x,y,z},{x+9,y+6,z+18}});
    }
    using Clock=std::chrono::steady_clock;
    double build=0,query=0;
    int count=0;
    constexpr int runs=160;
    for(int test=0;test<runs;++test) {
        const auto t0=Clock::now();
        d.Build(f,scene);
        const auto t1=Clock::now();
        for(const auto& b:queries) count+=Hidden(d,b.low,b.high);
        const auto t2=Clock::now();
        build+=std::chrono::duration<double,std::micro>(t1-t0).count();
        query+=std::chrono::duration<double,std::micro>(t2-t1).count();
    }
    std::printf("Synthetic: %zu solids %.1f us, %zu queries %.1f us, %d hidden per pass.\n",
                scene.size(),build/runs,queries.size(),query/runs,count/runs);
}

} // namespace ww
int main() {
    ww::Controls();
    ww::Sweep();
    ww::Bench();
}
