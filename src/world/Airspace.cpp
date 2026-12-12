#include "Airspace.h"
#include <algorithm>
#include "../gameplay/NeonFlight.h"

namespace ww {
namespace {
void Quad(WorldMesh& mesh, XMVECTOR a, XMVECTOR b, XMVECTOR c, XMVECTOR d, XMFLOAT4 color, XMFLOAT4 mat, XMFLOAT2 uv) {
    XMFLOAT3 normal;
    XMStoreFloat3(&normal,XMVector3Normalize(XMVector3Cross(b-a,c-a)));
    const auto base = static_cast<uint32_t>(mesh.vertices.size());
    for(auto p:{a,b,c,d}) {
        XMFLOAT3 pos;
        XMStoreFloat3(&pos,p);
        mesh.vertices.push_back({pos,normal,uv,color,mat});
    }
    for(auto index:{0,1,2,0,2,3}) mesh.indices.push_back(base+index);
}
}

// A continuous inner light and segmented metal pylons, all in the same plane
// used for swept gate crossings. Only the three visible rings are instanced.
WorldMesh BuildGate() {
    WorldMesh m;
    const auto origin=XMVectorZero();
    const auto side=XMVectorSet(1,0,0,0);
    const auto up=XMVectorSet(0,1,0,0);
    const auto dir=XMVectorSet(0,0,1,0);
    constexpr int count=480;
    constexpr float inner=NeonFlight::GateRadius;
    for(int k=0;k<count;++k) {
        auto radial=[&](float t){ float a=t*XM_2PI/count; return side*std::cos(a)+up*std::sin(a); };
        const auto ring=[&](float from,float to,float z,float depth,float emissive) {
            auto s=radial(float(k)), e=radial(float(k+1));
            auto point=[&](XMVECTOR r,float l,float h){return origin+r*l+dir*h;};
            XMFLOAT4 mat={0.24f,0.65f,emissive,80};
            XMFLOAT2 uv={0,float(k)/count};
            XMFLOAT4 color={0.025f,0.052f,0.08f,1};
            Quad(m,point(s,from,z),point(s,to,z),point(e,to,z),point(e,from,z),color,mat,uv);
            if(depth>0) {
                for(float radius:{from,to})
                    Quad(m,point(s,radius,z),point(s,radius,z+depth),point(e,radius,z+depth),point(e,radius,z),color,mat,uv);
                Quad(m,point(s,from,z+depth),point(s,to,z+depth),point(e,to,z+depth),point(e,from,z+depth),color,mat,uv);
            }
        };
        ring(inner,inner+.82f,-.36f,.72f,1);
        if(k%60<54) {
            ring(inner+.82f,inner+1.48f,-.22f,.44f,0);
            ring(inner+1.13f,inner+1.28f,-.25f,0,0.5f);
        }
        if((k+12)%120<24) {
            ring(inner+1.05f,inner+2.24f,-.57f,1.14f,0);
            ring(inner+1.6f,inner+2.f,-.60f,0,1.3f);
        }
        if((k%15)<3) ring(inner+2.50f,inner+2.70f,0,0,.72f);
        // Rear service raceway, insulated joints and calibration marks
        // are readable from either side when circling a gate.
        if(k%60<54) {
            ring(inner+.92f,inner+1.05f,.26f,.119f,.23f);
            ring(inner+1.32f,inner+1.41f,-.271f,.043f,0);
            if(k%6<2) ring(inner+.93f,inner+1.12f,-.259f,0,.41f);
        }
    }
    // Direction vanes along the incoming leg. The vertex shader uses the
    // same gate instance to position them on a rounded approach curve.
    for (int j=0;j<11;++j) {
        const XMFLOAT2 uv{(j+.85f)/12.f,0};
        constexpr XMFLOAT4 tint{1,.565f,.09f,1}, mat{.24f,0,1,83};
        for (float mirror:{-1.f,1.f}) {
            auto a=up*.37f+dir*1.55f;
            auto b=side*(mirror*1.83f);
            auto step=-up*.29f-dir*.98f;
            Quad(m,a,b,b+step,a+step,tint,mat,uv);
        }
    }
    return m;
}

// The UV payload is a departure slot and a bidirectional line number. Every
// vehicle along every line shares the same two-sided traffic draw. There are
// no per-frame geometry uploads.
#include "EveningWalk.inl"
#include "SkyFerries.inl"
#include "FloatParade.inl"

WorldMesh BuildTraffic() {
    WorldMesh m;
    m.vertices.reserve(6350000);
    m.indices.reserve(12000000);
    constexpr XMFLOAT4 paint[] = {
        {.55f,.69f,.82f,1}, {.70f,.064f,.032f,1}, {.059f,.14f,.28f,1}, {.41f,.22f,.66f,1},
        {.95f,.48f,.025f,1}, {.084f,.57f,.53f,1}, {.13f,.17f,.22f,1}, {.74f,.72f,.58f,1},
        {.025f,.32f,.65f,1}, {.55f,.018f,.11f,1}, {.21f,.22f,.32f,1}, {.83f,.86f,.85f,1}};
    constexpr XMFLOAT4 fleet[] = {
        {.085f,.46f,.50f,1}, {.71f,.20f,.056f,1}, {.27f,.13f,.53f,1},
        {.026f,.19f,.47f,1}, {.69f,.037f,.14f,1}, {.64f,.47f,.22f,1}};
    constexpr XMFLOAT4 lamp{.52f,.91f,1,1}, red{1,.013f,.004f,1}, amber{1,.44f,.052f,1},
        dark{.012f,.021f,.039f,1}, window{.017f,.11f,.20f,1}, lit{.84f,.53f,.195f,1};

    // Route indices 0..91 run to the synchronized street signal plan. The
    // remainder are river bridges, elevated expressways and aerial shuttles.
    constexpr int departures[] = {
        5, 15, 6, 17, 19, 50,       // 92..97  elevated roads
        36, 29, 32, 11, 12, 18, 14, // 98..104  flight courses
        22, 23, 24, 21, 24, 22, 24, 23, 21, 23, 24, 20, // 105..116  N/S
        24, 27, 26, 28, 25, 23, 30, 30, 27, 26, // 117..126 E/W and coast
        24, 18, 20, 17, 19, 21, 18, 20, // 127 three-car trains, 128..134 air cabs
        7, 8, 7, 7, 9, // 135..139 canal transfers at different levels
        10,10, 21,19,18, 12,11,13,10,11,10 // 140..150 northern night market
    };
    for(int line=0; line<92+int(std::size(departures)); ++line) {
        // West overpass occupies this road at grade. Put its cars on
        // the overpass itself (line 97).
        if(line==10) continue;
        const int row=(line-30)/2-15;
        const bool east=((line-30)&1)!=0;
        const int count=line>=92?departures[line-92]:line<30?30:
            (row==4 || row==5)?(east?11:15):16;
        // All streets now use every dispatch slot, including the waterfront.
        const bool surface=line<92 || line==140 || line==141;
        const bool aerial=line>=98 && !surface;
        const bool train=line==127;
        const bool express=(line>=92 && line<=104) || train;
        // On market and express approaches, green-light traffic arrives
        // in pairs. The second driver's slot has a .25 offset.
        const bool paired=surface;
        const int group=paired?2:1;
        for(int way=0;way<2;++way) for(int car=0;car<count*group;++car) {
            const int lane=2*line+way;
            const int i=car/group;
            const int follow=car%group;
            uint32_t seed=uint32_t(lane+29)*0x85ebca6bu ^ uint32_t(i+103+follow*137)*0x9e3779b9u;
            seed^=seed>>16; seed*=0x7feb352du; seed^=seed>>15;
            // The shader compresses pairs a little on entering a junction.
            // Bridge and sky traffic depart in uneven platoons.
            float u=surface?float(i)+.25f*follow:
                (float(i)+.18f+.63f*float(seed&255)/255.f)/float(count);
            const int coach=i%3;
            if(train) u=(float(i/3)+(way?.076f:.607f))/8.f-float(coach)*12.10f/2980.f;
            const XMFLOAT2 uv{u,float(lane)};
            const bool shuttle=train || (!follow && (seed%17==0 || (express && seed%9==2)));
            const bool freight=!shuttle && (seed%13==3);
            const bool cab=!shuttle && !freight && seed%5==1;
            const bool hatch=!aerial && !shuttle && !freight && seed%4==0;
            const bool fastback=!aerial && !shuttle && !freight && seed%4==1;
            const float half=shuttle?5.72f:freight?3.27f:aerial?2.79f:hatch?2.11f:fastback?2.53f:2.35f;
            const float w=shuttle?1.24f:freight?1.12f:aerial?1.15f:fastback?1.02f:.97f;
            const float roof=shuttle?2.55f:freight?1.94f:aerial?1.11f:hatch?1.04f:fastback?.76f:.92f;
            const unsigned colour=(seed>>8)%std::size(paint);
            const auto coat=train?paint[way?5:11]:shuttle?fleet[colour%std::size(fleet)]:cab?amber:paint[colour];
            // Non-emitting panels carry the model and paint variant in the
            // emissive slot. Keep the lane and travel slot intact for motion.
            const unsigned body=shuttle?4u:freight?5u:cab?3u:aerial?6u:hatch?1u:fastback?2u:0u;
            const float style=float(body+8u*colour)/128.f;
            const auto trim=shuttle && line%2==0?amber:lamp;
            auto v=[](float x,float y,float z){return XMVectorSet(x,y,z,0);};
            // The instance UV encodes the movement track. Keep independent
            // panel coordinates in the unused metallic and alpha channels.
            enum Panel { Trim, Tail, Grille, Doors, Hood, Glass, SideGlass, Coach, Hauler,
                         Wheel, Roof, Headlight, TailLight, Tread, LiftFloor, CoachFloor,
                         Destination, Bumper, Vent, Flank, CabSign };
            auto q=[&](XMVECTOR a,XMVECTOR b,XMVECTOR c,XMVECTOR d,XMFLOAT4 tint,float emit=0.f,
                       Panel panel=Trim,bool flip=false) {
                const size_t start=m.vertices.size();
                const float signal=panel==Trim || panel==Headlight || panel==TailLight ? emit : style;
                Quad(m,a,b,c,d,tint,{.23f+.01f*float(panel),.53f,signal,81},uv);
                if(panel==Trim) return;
                for(size_t k=0;k<4;k++) {
                    auto& out=m.vertices[start+k];
                    out.extra.y=((k>=2)!=flip)?1.f:0.f;
                    out.color.w=k==1 || k==2?1.f:0.f;
                }
            };
            // Shoulder and windscreen rake distinguish a hatch, a long
            // fastback, a sedan, the high-sided hauler and the city bus.
            auto shell=[&](float y0,float y1,float w0,float w1,float a,float b,float c,float d,
                           XMFLOAT4 wall,bool glass) {
                auto l0=v(-w0,y0,a),r0=v(w0,y0,a),l1=v(-w0,y0,b),r1=v(w0,y0,b);
                auto l2=v(-w1,y1,c),r2=v(w1,y1,c),l3=v(-w1,y1,d),r3=v(w1,y1,d);
                const Panel side=glass?(shuttle?Coach:freight?Hauler:SideGlass):Doors;
                q(l0,l2,r2,r0,wall,0,glass?(freight?Hauler:Glass):Tail);
                q(r1,r3,l3,l1,glass?window:wall,0,glass?(shuttle?Destination:Glass):Grille);
                q(r0,r2,r3,r1,wall,0,side);
                q(l1,l3,l2,l0,wall,0,side,true);
                q(l2,l3,r3,r2,coat,0,glass?Roof:Hood);
                if(!glass && aerial) q(l0,r0,r1,l1,dark,0,shuttle?CoachFloor:LiftFloor);
            };
            const float belt=shuttle?.65f:freight?.44f:fastback?.155f:.24f;
            shell(-.48f,belt,w*.89f,w,-half+.21f,half-.23f,-half,half,coat,false);
            const float rear=shuttle||freight||hatch?-half+.14f:-half*(fastback?.92f:.79f);
            const float nose=shuttle||freight?half-.10f:half*(hatch?.76f:.68f);
            shell(belt,roof,.96f*w,(shuttle||freight?.91f:.76f)*w,rear,nose,
                  rear+(shuttle||freight?.10f:hatch?.18f:fastback?1.13f:.58f),
                  nose-(shuttle?.14f:freight?.34f:.78f),shuttle?lit:freight?coat:window,true);
            if(cab) {
                // Two glass faces and an enamel cap replace the flat taxi fin.
                for(float s:{-1.f,1.f}) {
                    q(v(-.38f*s,roof,-.39f+s*.17f),v(-.34f*s,roof+.21f,-.39f+s*.089f),
                      v(.34f*s,roof+.21f,-.39f+s*.089f),v(.38f*s,roof,-.39f+s*.17f),amber,0,CabSign);
                }
                q(v(-.34f,roof+.21f,-.479f),v(.34f,roof+.21f,-.479f),
                  v(.34f,roof+.21f,-.301f),v(-.34f,roof+.21f,-.301f),amber,.87f);
            }
            if(shuttle) {
                // Raised ventilation unit with inset grilles, visible during
                // a low pass over a bus or the articulated airport train.
                constexpr float r=.72f;
                const float y=roof+.159f;
                q(v(-r,y,-2.38f),v(-r,y,1.18f),v(r,y,1.18f),v(r,y,-2.38f),coat,0,Vent);
                for(float s:{-1.f,1.f}) {
                    q(v(s*.81f,roof,-2.6f),v(s*r,y,-2.38f),v(s*r,y,1.18f),v(s*.81f,roof,1.4f),dark);
                    q(v(-.81f,roof,-.6f+s*2),v(-r,y,-.6f+s*1.78f),
                      v(r,y,-.6f+s*1.78f),v(.81f,roof,-.6f+s*2),dark);
                }
            }
            for(float s:{-1.f,1.f}) {
                const float a=s*w*.44f, b=s*w*.94f;
                // Wrap lights over the shoulder so opposing directions
                // remain legible from above as well as beside the car.
                if(!train || coach==0)
                    q(v(a,belt-.127f,half-.015f),v(a,belt+.039f,half+.012f),
                      v(b,belt+.039f,half+.012f),v(b,belt-.127f,half-.015f),lamp,7.4f,Headlight);
                if(!train || coach==2)
                    q(v(a,belt-.151f,-half+.016f),v(a,belt+.033f,-half-.014f),
                      v(b,belt+.033f,-half-.014f),v(b,belt-.151f,-half+.016f),red,9.8f,TailLight);
                const float side=s*(w+.025f);
                // Channel along the rain gutter, tapered mirror and inset
                // handle. Set the pillars on the actual sides of the cabin.
                const float highW=(shuttle||freight?.91f:.76f)*w;
                const float topBack=rear+(shuttle||freight?.10f:hatch?.18f:fastback?1.13f:.58f);
                const float topFront=nose-(shuttle?.14f:freight?.34f:.78f);
                const float gutter=s*highW;
                const float lower=.964f*s*w;
                const float upper=s*(highW+.014f);
                auto pillar=[&](float bottomZ,float topZ,float span) {
                    q(v(lower,belt,bottomZ-span),v(upper,roof,topZ-span),
                      v(upper,roof,topZ+span),v(lower,belt,bottomZ+span),dark);
                };
                pillar(rear,topBack,.049f);
                pillar(nose,topFront,.048f);
                const int panes=shuttle?8:freight?4:2;
                for(int pane=1;pane<panes;pane++) {
                    float proportion=float(pane)/panes;
                    pillar(std::lerp(rear,nose,proportion),std::lerp(topBack,topFront,proportion),.041f);
                }
                q(v(upper,roof,topBack),v(gutter*.885f,roof+.054f,topBack+.14f),
                  v(gutter*.885f,roof+.054f,topFront-.14f),v(upper,roof,topFront),coat);
                for(float handle:{.21f,.62f}) {
                    float z=std::lerp(rear,nose,handle);
                    q(v(s*w,belt-.131f,z),v(side,belt-.085f,z),v(side,belt-.085f,z+.21f),
                      v(s*w,belt-.131f,z+.21f),trim,.23f);
                }
                // Chamfered lower seam and the reflector at each bumper.
                float back=-half+.012f;
                q(v(s*w*.91f,-.43f,back+.19f),v(s*w*.991f,belt-.024f,back),
                  v(s*w*.991f,belt-.024f,back+.25f),v(s*w*.91f,-.43f,back+.41f),dark);
                q(v(s*w*.988f,belt-.074f,back+.02f),v(s*w*1.001f,belt-.015f,back+.02f),
                  v(s*w*1.001f,belt-.015f,back+.48f),v(s*w*.988f,belt-.074f,back+.41f),red,3.39f);
                if(aerial) {
                    // Ventilated vector pods. Radial exhaust cells have a
                    // recessed gold lip around individual ceramic shields.
                    const float cx=s*w*.743f;
                    auto radial=[&](int j,float r,float z) {
                        float a=XM_2PI*(j%12)/12;
                        return v(cx+r*std::cos(a),-.206f+r*std::sin(a),z-half);
                    };
                    for(int j=0;j<12;j++) {
                        auto band=[&](float r,float z,float r1,float z1,XMFLOAT4 mat,float intensity=0) {
                            q(radial(j,r,z),radial(j+1,r,z),radial(j+1,r1,z1),radial(j,r1,z1),mat,intensity);
                        };
                        band(.188f,.205f,.196f,-.128f,dark);
                        band(.196f,-.128f,.137f,-.188f,j%3==2?amber:coat,.38f);
                        band(.137f,-.188f,.116f,-.073f,trim,2.71f);
                        band(.116f,-.073f,.021f,-.086f,window,1.47f);
                    }
                    for(int j=0;j<5;j++) {
                        float z=-half*.74f+j*.244f;
                        q(v(side*.98f,-.129f,z),v(side*1.15f,-.235f,z-.13f),
                          v(side*1.15f,-.193f,z-.096f),v(side*.98f,-.085f,z+.03f),coat);
                    }
                    // Outboard lift housings and narrow twin-ion wakes.
                    const float x=side*1.18f;
                    q(v(side,-.4f,-half*.95f),v(x,-.4f,-half*.95f),
                      v(x,.13f,half*.56f),v(side,.13f,half*.67f),dark);
                    q(v(x,-.4f,-half*.95f),v(x,-.2f,-half*.95f),
                      v(x,.19f,half*.50f),v(x,.13f,half*.56f),trim,3.1f);
                    if(!train || coach==2) {
                        q(v(side*.79f,-.16f,-half),v(x,-.16f,-half),
                          v(x*.85f,-.24f,-half-2.48f),v(x*.81f,-.24f,-half-2.48f),trim,2.8f);
                    } else {
                        // Bellows joining the three cars of a commuter set.
                        q(v(s,-.36f,-half+.35f),v(s,2.32f,-half+.35f),
                          v(s,2.32f,-half-1.1f),v(s,-.36f,-half-1.1f),dark);
                        if(s>0) q(v(-1,2.32f,-half+.35f),v(1,2.32f,-half+.35f),
                                  v(1,2.32f,-half-1.1f),v(-1,2.32f,-half-1.1f),dark);
                    }
                } else {
                    // A low valance under each bumper and a shadowed rocker
                    // panel frame the rubber. Their lower edge is above the
                    // zebras and below the painted bodywork.
                    q(v(-w*.84f,-.569f,s*(half-.151f)),v(-w*.89f,-.469f,s*(half-.188f)),
                      v(w*.89f,-.469f,s*(half-.188f)),v(w*.84f,-.569f,s*(half-.151f)),coat,0,Bumper);
                    q(v(s*w*.851f,-.571f,-half+.38f),v(s*w*.901f,-.464f,-half+.33f),
                      v(s*w*.901f,-.464f,half-.33f),v(s*w*.851f,-.571f,half-.38f),coat,0,Flank);
                    {
                        const float z=nose-(shuttle?.24f:.297f);
                        const float y=belt+(shuttle?.92f:.17f);
                        const float in=s*.887f*w, out=s*(w+.211f);
                        q(v(in,y-.071f,z),v(in,y+.079f,z),v(out,y+.047f,z+.105f),v(out,y-.046f,z+.105f),dark);
                        q(v(in,y+.079f,z),v(in,y+.071f,z+.177f),v(out,y+.041f,z+.196f),v(out,y+.047f,z+.105f),coat);
                    }
                    // The exposed tyre curves under the rocker panel.
                    const float rw=shuttle?.50f:freight?.44f:.38f;
                    // Road crowns are at y=4.53/4.55 and bridge decks at
                    // base+1.46. Seat the tread just inside each surface.
                    const float bottom=line<30?-.708f:line<92?-.688f:-.698f;
                    const float centerY=bottom+rw;
                    const float inner=side-s*.24f;
                    for(float z:{-half+(shuttle?1.56f:.81f),half-(shuttle?1.47f:.92f)}) {
                        // Three concentric twelve-sided contours give each
                        // tyre a shoulder, separate alloy rim and deep hub.
                        constexpr unsigned spokes=12;
                        const auto first=static_cast<uint32_t>(m.vertices.size());
                        for(int band=0;band<4;++band) {
                            const float rr=rw*(band<2?1.f:band==2?.722f:.256f);
                            for(unsigned j=0;j<spokes;++j) {
                                float angle=XM_2PI*j/spokes;
                                float dy=-std::cos(angle),dz=std::sin(angle);
                                float x=band==0?inner:band==1?side:side+s*(band==2?.024f:.012f);
                                XMFLOAT4 tire=band==2?XMFLOAT4{.27f,.30f,.38f,1}:dark;
                                tire.w=dy;
                                XMFLOAT3 normal=band==0 ? XMFLOAT3{0,dy,dz}:XMFLOAT3{s,0,0};
                                m.vertices.push_back({{x,centerY+dy*rr,z+dz*rr},normal,uv,tire,
                                   {.23f+.01f*float(band==0?Tread:Wheel),dz*(rr/rw),0,81}});
                            }
                        }
                        for(unsigned k=0;k<spokes;++k) {
                            const auto next=(k+1)%spokes;
                            for(int band=0;band<3;band++) {
                                const auto idx=first+band*spokes+k,j=first+band*spokes+next;
                                // Inner sidewall is enclosed by the body.
                                if(band==0 && k>=3 && k<9) continue;
                                m.indices.insert(m.indices.end(),{idx,j,j+spokes,idx,j+spokes,idx+spokes});
                            }
                            const auto hub=first+3*spokes;
                            if(k>0 && next!=0)
                                m.indices.insert(m.indices.end(),{hub,hub+k,hub+next});
                        }
                    }
                }
                if(shuttle) {
                    const float x=s*w*.969f;
                    q(v(x,roof-.16f,rear),v(x,roof-.16f,nose),v(x,roof-.04f,nose),
                      v(x,roof-.04f,rear),trim,2.15f);
                }
                if(shuttle || express) {
                    // Individual ventilator fins above each end window.
                    // Profiled solar shields sit just above the roofline.
                    for(int j=0;j<9;++j) {
                        float z=std::lerp(topBack,topFront,(j+.5f)/9);
                        q(v(gutter*.82f,roof+.078f,z-.031f),v(gutter,roof+.035f,z-.044f),
                          v(gutter,roof+.056f,z+.053f),v(gutter*.82f,roof+.12f,z+.042f),dark);
                        q(v(gutter*.82f,roof+.12f,z+.042f),v(gutter,roof+.056f,z+.053f),
                          v(gutter,roof+.032f,z+.078f),v(gutter*.82f,roof+.075f,z+.06f),coat);
                    }
                }
                if(express) {
                    // Side strip and contrasting roof.
                    const float x=s*w*1.007f;
                    q(v(x,belt-.15f,-half+.46f),v(x,belt-.15f,half-.46f),
                      v(x,belt-.055f,half-.5f),v(x,belt-.055f,-half+.5f),trim,1.35f);
                    q(v(s*w*.38f,roof+.014f,rear+.86f),v(s*w*.57f,roof+.014f,rear+.86f),
                      v(s*w*.57f,roof+.014f,nose-.97f),v(s*w*.38f,roof+.014f,nose-.97f),dark);
                }
            }
        }
    }
    AppendEveningWalk(m);
    AppendSkyFerries(m);
    AppendFloatParade(m);
    return m;
}
} // namespace ww
