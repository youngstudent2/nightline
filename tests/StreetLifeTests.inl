#pragma once
#include <set>
#include <array>
#include <iostream>

inline void TestStreetLife(const ww::CityWorld& world) {
    using namespace ww;
    const auto expect=[](bool ok,const char* msg) {
        if(!ok) throw std::runtime_error(std::string("Street: ")+msg);
    };
    std::array<size_t,64> prints{};
    size_t signs=0, kitchens=0, windows=0;
    // A richly furnished downtown must not hide a blank canal cap.
    // Check both sides of each block independently, including the last one.
    std::array<std::array<unsigned,10>,2> northAds{};
    unsigned cores=0;
    for(const auto& entry:world.Meshes()) {
        for(const auto& b:entry.occluders) {
            expect(b.low.x < b.high.x && b.low.y < b.high.y && b.low.z < b.high.z,"invalid occlusion core");
            ++cores;
        }
        const auto& mesh=entry.mesh;
        for(auto i:mesh.indices) expect(i<mesh.vertices.size(),"lot index outside mesh");
        for(size_t i=0;i<mesh.vertices.size();++i) {
            auto& tl=mesh.vertices[i];
            if(tl.extra.w==29) ++windows;
            if(tl.extra.w!=28) continue;
            expect(i+3<mesh.vertices.size(),"partial lightbox");
            const int ix=int(tl.uv.x*8),iy=int(tl.uv.y*8);
            expect(ix>=0 && ix<8 && iy>=0 && iy<8,"atlas cell beyond 8 by 8");
            for(size_t j=1;j<4;++j) {
                const auto& v=mesh.vertices[i+j];
                expect(v.extra.w==28 && int(v.uv.x*8)==ix && int(v.uv.y*8)==iy,"atlas bleed");
            }
            ++prints[iy*8+ix];
            ++signs;
            const auto br=mesh.vertices[i+2].position;
            const auto a=tl.position;
            if(entry.id=="North star / lantern promenade" && a.z>=500 && a.z<1500 && std::abs(a.x)>20)
                ++northAds[a.x>0][unsigned(a.z/100)-5];
            if(iy<2 && std::abs((a.y+br.y)*.5f-5.093f)<.005f) {
                ++kitchens;
                if(std::abs(.5f*(a.x+br.x)+136.5f)<25 && a.z>-398 && a.z<-300)
                    std::cout<<"Fish market kitchen "<<(a.x+br.x)*.5f<<", "<<(a.z+br.z)*.5f<<"\n";
            }
            i+=3;
        }
    }
    for(const auto& side:northAds)
        for(auto count:side) expect(count>=6,"unoccupied north market block");
    expect(cores>=928,"missing city occlusion volumes");
    expect(std::all_of(prints.begin(),prints.end(),[](auto n){return n>0;}),"unused ad in market atlas");
    expect(signs>=100000 && windows>200000 && kitchens>=245,"missing upper windows, ads or stalls");
    expect(world.Kitchens().size()==kitchens,"missing volumetric steam emitters");
    expect(world.Lights().size()<=1024 && world.Colliders().size()<4096,"budget exceeded");
    std::set<std::string> views;
    for(const auto& v:world.Vistas()) views.insert(v.name);
    for(auto id:{"market","lantern","broadway","weststreet","racer","aerial"})
        expect(views.contains(id),"street view missing");
    const auto moving=BuildTraffic();
    std::set<std::pair<int,float>> units;
    std::set<std::array<float,3>> crowds;
    std::array<unsigned,302> lanes{};
    std::set<float> floats;
    size_t ports=0, ground=0, bridge=0, flying=0, tram=0;
    for(auto i:moving.indices) expect(i<moving.vertices.size(),"traffic index outside mesh");
    for(const auto& v:moving.vertices) {
        expect(std::isfinite(v.normal.x+v.normal.y+v.normal.z),"invalid normal");
        if(v.extra.w==87) {
            expect(std::isfinite(v.position.x+v.position.y+v.position.z+v.extra.z) && std::abs(v.position.x)>43,"invalid quay");
            continue;
        }
        if(v.extra.w==86) {
            expect(std::isfinite(v.position.x+v.position.y+v.position.z+v.extra.y),"invalid parade transform");
            floats.insert(v.extra.y);
            continue;
        }
        if(v.extra.w==85) {
            expect(std::abs(v.extra.x)>=120 && std::abs(v.extra.y)>0,"unsupported ferry corridor");
            ++ports;
            continue;
        }
        if(v.extra.w==84) {
            crowds.emplace(std::array{v.uv.x,v.uv.y,v.color.w});
            continue;
        }
        expect(v.extra.w==81,"unknown traffic shader");
        const int lane=int(v.uv.y);
        expect(lane>=0 && lane<int(lanes.size()),"unknown traffic route");
        if(!units.emplace(lane,v.uv.x).second) continue;
        ++lanes[lane];
        if(lane/2<92 || lane/2==140 || lane/2==141) ++ground;
        else if(lane/2<98) ++bridge;
        else if(lane/2==127) ++tram;
        else ++flying;
    }
    for(size_t lane=0;lane<lanes.size();++lane)
        if(lane/2!=10) expect(lanes[lane]>0,"a traffic lane has no vehicles");
    expect(floats.size()>=9,"missing lantern parade");
    expect(ports>12000,"missing high ferries");
    expect(ground>=7400 && bridge>=210 && flying>=1900 && tram>=48 && crowds.size()>=880,"traffic density");
    std::cout<<"Street scene: "<<signs<<" signs, "<<kitchens<<" kitchens, "<<windows/4
             <<" shop windows. Ground / bridge / air / tram cars / walks "
             <<ground<<" / "<<bridge<<" / "<<flying<<" / "<<tram<<" / "<<crowds.size()
             <<", moving triangles "<<moving.indices.size()/3<<"\n";
}
