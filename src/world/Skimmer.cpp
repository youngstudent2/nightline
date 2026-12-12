#include "Skimmer.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace ww {
namespace {
using V = XMFLOAT3;
using Index = std::uint32_t;

V operator+(V a, V b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }
V operator-(V a, V b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
V operator*(V a, float t) { return {a.x*t, a.y*t, a.z*t}; }
V mix(V a, V b, float t) { return a + (b-a)*t; }
V cross(V a, V b) { return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x}; }
float length(V a) { return std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z); }
V normalize(V a) { return a*(1.f/std::max(length(a),1.e-11f)); }

struct Finish {
    V tint;
    float rough, metal, glow = 0, id = 70;
};
constexpr Finish pearl{{.90f,.88f,.83f},.215f,.32f};
constexpr Finish red{{.88f,.034f,.009f},.255f,.26f};
constexpr Finish oxide{{.31f,.012f,.006f},.28f,.46f};
constexpr Finish satin{{.43f,.51f,.58f},.29f,.57f};
constexpr Finish enamel{{.30f,.38f,.44f},.25f,.52f};
constexpr Finish titanium{{.21f,.25f,.32f},.28f,.86f};
constexpr Finish steel{{.41f,.48f,.56f},.18f,.86f};
constexpr Finish carbon{{.028f,.037f,.058f},.36f,.46f};
constexpr Finish black{{.006f,.009f,.016f},.57f,.30f};
constexpr Finish brass{{.88f,.37f,.072f},.23f,.74f};
constexpr Finish glass{{.016f,.046f,.095f},.075f,.56f,0,71};
constexpr Finish cold{{.018f,.62f,1},.22f,.2f,4.8f,72};
constexpr Finish hot{{.45f,.96f,1},.22f,.2f,6.5f,72};
constexpr Finish stop{{1,.014f,.009f},.22f,.2f,5.8f,72};
constexpr Finish amber{{1,.24f,.012f},.22f,.2f,3.6f,72};


float signedPow(float v, float k) { return std::copysign(std::pow(std::abs(v),k),v); }

// The same longitudinal stations define both the monocoque and every painted
// strip, gasket, cooling slit and marking that conforms to its surface.
struct Station {
    float z, x, y, w, h;
};
struct Loft {
    float shape;
    std::vector<Station> stations;

    V at(float z, float degrees, float lift = 0) const {
        const auto& s = stations;
        size_t j = 1;
        while (j+1 < s.size() && z > s[j].z) ++j;
        const auto& a = s[j-1];
        const auto& b = s[j];
        const float t = (z-a.z)/(b.z-a.z);
        const float angle = degrees*XM_PI/180.f;
        // Monotone cubic loft through the hull stations. The bounded
        // derivatives also keep paint, canopies and the seals concentric.
        auto profile=[&](float Station::*field) {
            const float dz=b.z-a.z;
            const float run=(b.*field-a.*field)/dz;
            auto tangent=[&](float adjacent) {
                return adjacent*run>0.f ? 2*adjacent*run/(adjacent+run) : 0.f;
            };
            float da=j==1?run:tangent((a.*field-s[j-2].*field)/(a.z-s[j-2].z));
            float db=j+1==s.size()?run:tangent((s[j+1].*field-b.*field)/(s[j+1].z-b.z));
            return std::lerp(a.*field,b.*field,t*t*(3-2*t))+
                   t*(t-1)*dz*((t-1)*da+t*db);
        };
        const float rx=profile(&Station::w)+lift, ry=profile(&Station::h)+lift;
        return {profile(&Station::x)+rx*signedPow(std::cos(angle),shape),
                profile(&Station::y)+ry*signedPow(std::sin(angle),shape),z};
    }
};

struct Builder {
    WorldMesh mesh;

    Index vertex(V p, V n, Finish m, XMFLOAT2 uv = {}) {
        mesh.vertices.push_back({p,n,uv,{m.tint.x,m.tint.y,m.tint.z,1},
                                {m.rough,m.metal,m.glow,m.id}});
        return static_cast<Index>(mesh.vertices.size()-1);
    }
    void face(Index i, Index j, Index k) {
        mesh.indices.insert(mesh.indices.end(), {i,j,k});
    }
    void quad(V a, V b, V c, V d, Finish m) {
        const V n = normalize(cross(c-a,d-b));
        const auto i = vertex(a,n,m,{0,0});
        vertex(b,n,m,{1,0}); vertex(c,n,m,{1,1}); vertex(d,n,m,{0,1});
        face(i,i+1,i+2);
        face(i,i+2,i+3);
    }
    template<typename Fn>
    void mirror(Fn fn) {
        const auto v0 = mesh.vertices.size(), i0 = mesh.indices.size();
        fn();
        const auto v1 = mesh.vertices.size(), i1 = mesh.indices.size();
        for (auto i = v0; i < v1; ++i) {
            auto v = mesh.vertices[i];
            v.position.x *= -1;
            v.normal.x *= -1;
            mesh.vertices.push_back(v);
        }
        const auto off = static_cast<Index>(v1-v0);
        for (auto i = i0; i < i1; i += 3) {
            face(mesh.indices[i]+off, mesh.indices[i+2]+off, mesh.indices[i+1]+off);
        }
    }

    // A cropped strip can sweep sideways as it follows the profile. Subdivide
    // along the actual loft stations so even hairline graphics stay flush.
    void paint(const Loft& l, Finish m, float z0, float z1, float a0, float a1,
               float lift, float sweep = 0, unsigned cuts = 0) {
        if (!cuts) cuts = std::max(2u,static_cast<unsigned>(std::ceil((a1-a0)/1.875f)));
        const unsigned n = cuts+1;
        auto row = [&](float z, bool join) {
            const float v = (z-z0)/(z1-z0);
            for (unsigned i = 0; i <= cuts; ++i) {
                const float u = float(i)/cuts;
                const float a = std::lerp(a0,a1,u)+v*sweep;
                const V du = l.at(z,a+.1f,lift)-l.at(z,a-.1f,lift);
                const V dv = l.at(z+.002f,a,lift)-l.at(z-.002f,a,lift);
                auto k = vertex(l.at(z,a,lift),normalize(cross(du,dv)),m,{u,v});
                if (join && i) {
                    face(k-n-1,k-n,k);
                    face(k-n-1,k,k-1);
                }
            }
        };
        row(z0,false);
        float last=z0;
        auto section=[&](float end) {
            const int steps=std::max(1,int(std::ceil((end-last)/.168f)));
            for(int j=1;j<=steps;++j) row(std::lerp(last,end,float(j)/steps),true);
            last=end;
        };
        for(const auto& s:l.stations) if(s.z>z0+.0001f && s.z<z1-.0001f) section(s.z);
        section(z1);
    }
    void shell(const Loft& l, Finish m) {
        paint(l,m,l.stations.front().z,l.stations.back().z,0,360,0);
    }
    void cap(const Loft& l, bool front, Finish m) {
        const auto& s = front ? l.stations.back() : l.stations.front();
        const V n{0,0,front ? 1.f : -1.f};
        const auto k = vertex({s.x,s.y,s.z},n,m);
        for (int i=0;i<=192;++i) {
            const auto ix = vertex(l.at(s.z,float(i)*1.875f),n,m);
            if (i) front ? face(k,ix-1,ix) : face(k,ix,ix-1);
        }
    }


    // Swept cross sections of removable hardware. Changes in lift form
    // bevels, with a separate specular normal across each sharp fold.
    struct Edge { float z, lo, hi, height; };
    void bridge(const Loft& l, Edge a, Edge b, Finish m, unsigned cuts) {
        for (unsigned i=0; i<=cuts; ++i) {
            const float t=float(i)/cuts;
            const float u=std::lerp(a.lo,a.hi,t), v=std::lerp(b.lo,b.hi,t);
            const V p=l.at(a.z,u,a.height), q=l.at(b.z,v,b.height);
            const auto normal = [&](Edge e, float theta) {
                const V du=l.at(e.z,theta+.1f,e.height)-l.at(e.z,theta-.1f,e.height);
                return normalize(cross(du,q-p));
            };
            const auto k=vertex(p,normal(a,u),m,{t,0});
            vertex(q,normal(b,v),m,{t,1});
            if(i) {
                face(k-2,k,k+1);
                face(k-2,k+1,k-1);
            }
        }
    }
    void louver(const Loft& l, float z, float a0, float a1,
                float root, float crest, Finish trim, unsigned cuts) {
        // Black underside, rolled lip and a blade pitched into the duct.
        const Edge base{z,a0,a1,root}, lip{z,a0,a1,crest-.017f};
        const Edge roll{z+.022f,a0,a1,crest}, nose{z+.108f,a0,a1,root};
        bridge(l,base,lip,carbon,cuts);
        bridge(l,lip,roll,trim,cuts);
        bridge(l,roll,nose,titanium,cuts);
        auto at=[&](Edge e,float a){return l.at(e.z,a,e.height);};
        quad(at(base,a0),at(lip,a0),at(roll,a0),at(nose,a0),carbon);
        quad(at(base,a1),at(nose,a1),at(roll,a1),at(lip,a1),carbon);
    }
    void hatch(const Loft& l,float z0,float z1,float a0,float a1,Finish finish) {
        // Black gasket and a clipped-corner pressed lid. Split at the
        // underlying shell stations to follow its taper all the way along.
        const unsigned cuts=std::max(4u,unsigned(std::ceil((a1-a0)/1.85f)));
        paint(l,black,z0,z1,a0,a1,.023f);
        Edge prev{z0+.014f,a0+4,a1-4,.012f};
        const auto row=[&](Edge next,Finish m) {
            bridge(l,prev,next,m,cuts);
            const auto flank=[&](float a,float b,float bevel) {
                const V p=l.at(prev.z,a+bevel,.007f), q=l.at(prev.z,a,prev.height);
                const V r=l.at(next.z,b,next.height), s=l.at(next.z,b+bevel,.007f);
                if(bevel<0) quad(p,q,r,s,titanium);
                else quad(s,r,q,p,titanium);
            };
            flank(prev.lo,next.lo,-1);
            flank(prev.hi,next.hi,1);
            prev=next;
        };
        const auto flat=[&](float z){row({z,a0+2,a1-2,.048f},finish);};
        row({z0+.048f,a0+4,a1-4,.048f},steel);
        flat(z0+.092f);
        for(const auto& s:l.stations)
            if(s.z>z0+.093f && s.z<z1-.093f) flat(s.z);
        flat(z1-.092f);
        row({z1-.048f,a0+4,a1-4,.048f},finish);
        row({z1-.014f,a0+4,a1-4,.012f},titanium);
    }
    void lock(const Loft& l,float z,float angle,float lift,float radius,Finish head) {
        // Flush quarter-turn cam. Mount its collar in the tangent plane.
        const V p=l.at(z,angle,lift);
        const V x=normalize(l.at(z,angle+.2f,lift)-l.at(z,angle-.2f,lift));
        const V n=normalize(cross(x,l.at(z+.002f,angle,lift)-l.at(z-.002f,angle,lift)));
        const V y=cross(n,x);
        const V c=p+n*.011f;
        const auto hub=vertex(c,n,head);
        for(int i=0;i<=8;++i) {
            const float a=i*XM_PIDIV4;
            const V d=(x*std::cos(a)+y*std::sin(a))*radius;
            auto k=vertex(p+d-n*.008f,normalize(d+n*radius),black);
            vertex(c+d*.72f,normalize(d+n*radius),black);
            vertex(c+d*.72f,n,head);
            if(i) {
                face(k-3,k,k+1);
                face(k-3,k+1,k-2);
                face(hub,k-1,k+2);
            }
        }
        const V slot=c+n*.002f, u=x*(.48f*radius), v=y*(.145f*radius);
        quad(slot-u-v,slot+u-v,slot+u+v,slot-u+v,black);
    }

    // Straight run of machined trim with a flattened octagonal cross section.
    void bar(V p, V q, float r, Finish m, float depthRatio = 1.f, V up = {0,1,0}) {
        const V axis = normalize(q-p);
        if (length(cross(up,axis)) < .01f) up = {0,0,1};
        const V side = normalize(cross(up,axis))*r;
        const V lift = cross(axis,side)*depthRatio;
        auto offset = [&](int i) {
            const float a = (i+.5f)*XM_PIDIV4;
            return side*std::cos(a)+lift*std::sin(a);
        };
        const auto rear = vertex(p,axis*-1,m);
        const auto nose = vertex(q,axis,m);
        for (int i=0;i<8;++i) {
            const auto a=offset(i), b=offset(i+1);
            quad(p+a,p+b,q+b,q+a,m);
            auto j=vertex(p+b,axis*-1,m);
            vertex(p+a,axis*-1,m);
            vertex(q+a,axis,m);
            vertex(q+b,axis,m);
            face(rear,j,j+1);
            face(nose,j+2,j+3);
        }
    }
    void hull();
    void powerUnit(const Loft& pod);
    void raceNumbers(Loft pod);
    void aero();
    void rear();
};

// Central tub, wraparound solar glass, dorsal intake and front running lights.
void Builder::hull() {
    const Loft spine{.58f,{
        {-2.91f,0,-.085f,.695f,.324f}, {-2.80f,0,-.08f,.815f,.395f},
        {-2.53f,0,-.06f,.958f,.45f}, {-2.06f,0,-.05f,1.095f,.50f},
        {-1.37f,0,-.055f,1.23f,.535f}, {-.43f,0,-.085f,1.32f,.535f},
        {.45f,0,-.105f,1.38f,.514f}, {1.1f,0,-.133f,1.285f,.495f},
        {1.81f,0,-.157f,1.14f,.44f}, {2.36f,0,-.181f,.96f,.365f},
        {2.98f,0,-.21f,.704f,.268f}, {3.44f,0,-.232f,.49f,.18f},
        {3.61f,0,-.25f,.364f,.11f}, {3.67f,0,-.25f,.313f,.064f}}};
    shell(spine,carbon);
    cap(spine,false,black);
    cap(spine,true,red);
    paint(spine,pearl,-2.76f,3.61f,9,171,.008f);
    paint(spine,red,-2.77f,3.63f,77,103,.017f);
    paint(spine,oxide,-2.84f,3.47f,250,290,.007f);
    paint(spine,titanium,-2.81f,3.51f,195,345,.004f);
    paint(spine,carbon,3.478f,3.673f,175,365,.014f);
    paint(spine,black,3.542f,3.664f,3,177,.011f);
    paint(spine,black,2.89f,2.922f,10,170,.025f);

    const Loft dome{.82f,{
        {-1.93f,0,.34f,.24f,.112f}, {-1.655f,0,.357f,.433f,.255f},
        {-1.28f,0,.372f,.575f,.41f}, {-.76f,0,.37f,.694f,.575f},
        {-.33f,0,.355f,.752f,.651f}, {.08f,0,.341f,.776f,.68f},
        {.35f,0,.315f,.775f,.67f}, {.69f,0,.27f,.753f,.635f},
        {1.12f,0,.232f,.68f,.542f}, {1.56f,0,.19f,.562f,.405f},
        {1.98f,0,.126f,.412f,.261f}, {2.41f,0,.052f,.219f,.136f},
        {2.56f,0,.042f,.125f,.047f}}};
    paint(dome,glass,-1.93f,2.56f,-14,194,0);
    paint(dome,carbon,-1.93f,-1.12f,-10,190,.012f);
    paint(dome,pearl,-1.93f,-1.205f,6,174,.023f);
    paint(dome,brass,-1.177f,-1.153f,4,176,.02f);
    paint(dome,carbon,-.663f,-.608f,0,180,.018f);
    paint(dome,titanium,-.66f,-.648f,0,180,.026f);
    paint(dome,carbon,2.26f,2.56f,-8,188,.018f);

    mirror([&] {
        paint(spine,red,-2.52f,1.16f,-8,7,.009f);
        paint(spine,black,-2.54f,2.94f,-32,-12,.01f);
        paint(spine,brass,-2.27f,2.34f,-33,-30,.017f);
        paint(spine,red,1.2f,3.45f,7,14,.017f);
        paint(spine,black,1.86f,3.39f,17,35,.021f,9);
        paint(spine,hot,2.02f,3.24f,23,27,.032f,8);
        paint(spine,cold,2.54f,3.34f,30,32,.035f,4);
        paint(spine,amber,2.15f,2.34f,16,20,.035f);
        paint(spine,carbon,-2.5f,3.5f,73,74.5f,.023f);
        paint(spine,black,-2.5f,-1.84f,48,70,.024f,-10);
        paint(spine,enamel,-2.538f,-1.872f,56,64,.033f,-10);
        paint(spine,black,-2.357f,2.45f,-57,-36,.017f);
        paint(spine,brass,-2.313f,2.25f,-57,-55,.022f);
        paint(spine,black,-1.674f,2.317f,-86,-63,.013f);
        paint(spine,red,-1.512f,2.257f,-77,-73,.023f);
        paint(spine,cold,-1.236f,.148f,-82,-80,.023f);
        for(int i=0;i<6;++i) {
            const float z=.385f+.179f*i;
            paint(spine,titanium,z,z+.069f,-84,-66,.036f,4);
        }
        // Split nose brake and the narrow vertical daytime running light.
        bar({.143f,-.316f,3.654f},{.68f,-.396f,3.111f},.049f,carbon);
        bar({.323f,-.351f,3.533f},{.84f,-.431f,2.982f},.031f,red);
        bar({.793f,-.295f,3.19f},{.736f,-.175f,3.19f},.028f,hot);
        bar({.043f,-.25f,3.682f},{.279f,-.245f,3.686f},.015f,amber);
        bar({.934f,.362f,1.19f},{1.201f,.315f,1.041f},.046f,titanium);
        bar({1.194f,.313f,1.041f},{1.372f,.31f,1.f},.082f,carbon,.64f);
        bar({1.211f,.31f,.971f},{1.389f,.305f,.935f},.015f,amber);
        paint(dome,carbon,-1.72f,2.415f,-8,17,.018f);
        paint(dome,titanium,-1.68f,2.40f,17,21,.022f);
        paint(dome,pearl,-1.3f,2.23f,-6,9,.036f);
        paint(dome,brass,-1.31f,2.28f,10,12,.044f);
        paint(dome,cold,-.44f,.55f,13,14.7f,.045f);
        paint(dome,carbon,-.619f,1.92f,66,68,.008f,-14);
        // Canopy latch cassettes flank the central heat exchanger.
        hatch(spine,-1.724f,-.749f,52,68,enamel);
        lock(spine,-1.566f,60,.048f,.039f,brass);
        lock(spine,-.885f,60,.048f,.039f,steel);
        paint(spine,black,-1.452f,-1.003f,57,63,.055f);
        paint(spine,red,-1.405f,-1.175f,58,62,.061f);
        paint(dome,black,-.80f,-.464f,13,24,.034f);
        paint(dome,titanium,-.751f,-.514f,15,22,.052f);
        lock(dome,-.632f,18,.052f,.035f,brass);
        for(int i=0;i<5;++i) {
            const float z = 1.65f+.098f*i;
            paint(spine,black,z,z+.06f,43,57,.021f);
            paint(spine,titanium,z,z+.012f,44,56,.028f);
        }
    });

    // Rear-facing heat exchanger on a raised, finned cowl.
    const Loft scoop{.54f,{
        {-2.755f,0,.245f,.36f,.111f},{-2.42f,0,.337f,.437f,.139f},
        {-1.9f,0,.427f,.481f,.186f},{-1.52f,0,.501f,.475f,.211f},
        {-1.19f,0,.601f,.39f,.233f},{-.895f,0,.728f,.245f,.174f},
        {-.73f,0,.81f,.144f,.101f}}};
    shell(scoop,carbon);
    cap(scoop,false,black);
    paint(scoop,red,-2.703f,-1.12f,33,147,.012f);
    paint(scoop,black,-2.60f,-1.34f,49,131,.02f);
    for (int i=0;i<7;++i) {
        const float z=-2.52f+.163f*i;
        louver(scoop,z,49,131,.014f,.098f,i==0 ? brass : steel,36);
    }
    mirror([&] {
        paint(scoop,pearl,-2.61f,-1.04f,4,29,.019f);
        paint(scoop,brass,-2.62f,-1.06f,29,33,.023f);
    });
}

Loft nacelle() {
    constexpr float x = 1.52f;
    return {.78f,{
        {-2.92f,x,0,.53f,.515f}, {-2.786f,x,.009f,.586f,.563f},
        {-2.509f,1.53f,.016f,.641f,.6f},{-2.17f,1.53f,.007f,.676f,.64f},
        {-1.55f,1.534f,.002f,.702f,.654f},{-.94f,1.523f,-.01f,.705f,.63f},
        {-.269f,1.479f,-.032f,.678f,.591f},{.293f,1.416f,-.056f,.615f,.555f},
        {.81f,1.38f,-.082f,.528f,.481f},{1.27f,1.335f,-.111f,.451f,.413f},
        {1.83f,1.242f,-.146f,.367f,.33f},{2.36f,1.093f,-.177f,.291f,.262f},
        {2.78f,.929f,-.209f,.225f,.192f}, {3.11f,.785f,-.232f,.122f,.132f},
        {3.19f,.742f,-.242f,.069f,.081f}}};
}

// Coaxial compressor and petalled vectoring nozzle, starboard unit.
// The port unit is built by Builder::mirror, including its winding order.
void Builder::powerUnit(const Loft& pod) {
    constexpr float x = 1.52f;
    shell(pod,carbon);
    cap(pod,true,black);
    paint(pod,titanium,-2.84f,1.18f,193,314,.008f);
    paint(pod,black,-2.69f,2.68f,-43,9,.008f);
    paint(pod,brass,-2.70f,.57f,-42,-38,.016f);
    paint(pod,red,-2.76f,1.25f,-33,-21,.02f);
    paint(pod,pearl,-2.648f,1.66f,8,162,.013f);
    paint(pod,pearl,1.691f,3.108f,5,171,.012f);
    paint(pod,red,-2.656f,3.108f,40,66,.024f);
    paint(pod,red,-2.603f,1.29f,69,72,.022f);
    paint(pod,carbon,-2.673f,2.15f,35,37,.024f);
    paint(pod,oxide,-2.674f,1.29f,112,118,.022f);
    paint(pod,carbon,-2.686f,2.76f,121,136,.03f);
    paint(pod,brass,-2.19f,1.65f,129,132,.038f);
    paint(pod,carbon,-2.63f,-2.578f,4,166,.025f);
    paint(pod,brass,-2.57f,-2.54f,11,158,.035f);
    paint(pod,carbon,-1.415f,-1.381f,5,164,.03f);
    paint(pod,carbon,.61f,.663f,5,164,.03f);
    paint(pod,titanium,-2.765f,-2.673f,0,360,.018f);
    paint(pod,red,-2.84f,-2.782f,21,159,.018f);
    paint(pod,black,-1.218f,.361f,76,109,.026f);
    for (int i=0;i<10;++i) {
        const float z=-1.167f+.147f*i;
        louver(pod,z,77,108,.019f,.087f,i==0 ? brass : steel,19);
    }

    // Outboard service hatch under the red stripe, with a slotted
    // breather, two captive cams and a separate coolant filler aft.
    hatch(pod,-1.295f,.506f,13,33,satin);
    lock(pod,-1.171f,23,.048f,.042f,brass);
    lock(pod,.371f,23,.048f,.042f,steel);
    for (int i=0;i<4;++i) {
        const float z=-.998f+.146f*i;
        paint(pod,black,z,z+.084f,17,27,.055f,2);
        paint(pod,steel,z,z+.022f,17,27,.066f,2);
    }
    paint(pod,oxide,-.229f,.222f,20,26,.056f);
    paint(pod,brass,-.194f,-.122f,20,26,.063f);
    lock(pod,-1.912f,23,.013f,.084f,titanium);
    hatch(pod,.745f,1.567f,77,108,satin);
    lock(pod,.877f,92,.048f,.041f,steel);
    lock(pod,1.427f,92,.048f,.038f,steel);
    paint(pod,carbon,1.039f,1.252f,81,104,.056f);
    paint(pod,brass,1.069f,1.117f,84,101,.064f);

    for(int i=0;i<3;++i) {
        const float z=-2.4f+.119f*i;
        paint(pod,pearl,z,z+.061f,45,60,.037f,3);
    }
    paint(pod,black,1.21f,3.128f,-5,31,.024f);
    paint(pod,cold,1.48f,3.107f,11,16,.035f);
    paint(pod,hot,2.35f,3.1f,19,25,.035f);
    paint(pod,amber,.421f,.6f,-10,3,.019f);
    paint(pod,stop,-2.784f,-1.115f,-9,-4,.027f);
    for(int i=0;i<7;++i) {
        const float z=-.85f+.157f*i;
        paint(pod,titanium,z,z+.047f,-29,4,.035f,4);
    }

    auto point = [&](float angle,float radius,float z) -> V {
        return {x+radius*std::cos(angle),radius*std::sin(angle),z};
    };
    // Sweep a radial profile. Angles increase counterclockwise looking aft.
    auto band = [&](float r0,float z0,float r1,float z1,Finish m,
                    float from = 0, float to = XM_2PI, int segs = 192) {
        const float norm = std::hypot(z1-z0,r1-r0);
        for (int i=0;i<=segs;++i) {
            const float u=float(i)/segs;
            const float a=std::lerp(from,to,u);
            V n={std::cos(a)*(z1-z0)/norm,std::sin(a)*(z1-z0)/norm,(r0-r1)/norm};
            auto j=vertex(point(a,r0,z0),n,m,{u,0});
            vertex(point(a,r1,z1),n,m,{u,1});
            if(i){
                face(j-2,j,j+1);
                face(j-2,j+1,j-1);
            }
        }
    };
    band(.14f,-3.03f,.325f,-3.03f,hot);
    band(.325f,-3.03f,.349f,-3.249f,titanium);
    band(.349f,-3.249f,.37f,-3.264f,steel);
    band(.37f,-3.264f,.404f,-3.26f,cold);
    band(.404f,-3.26f,.423f,-3.236f,brass);
    band(.423f,-3.236f,.496f,-3.182f,black);
    band(.496f,-3.182f,.537f,-2.853f,carbon);
    band(.542f,-2.958f,.545f,-2.87f,steel);
    band(.542f,-3.025f,.548f,-2.978f,cold);
    band(.537f,-3.063f,.548f,-3.025f,brass);
    for (int i=0;i<20;++i) {
        const float a=XM_2PI*i/20;
        const float b=a+.261f;
        band(.421f,-3.268f,.511f,-3.212f,titanium,a,b,3);
        band(.511f,-3.212f,.554f,-3.062f,i%5==2 ? brass : steel,a,b,3);
        band(.511f,-3.216f,.557f,-3.091f,carbon,a+.037f,b-.037f,3);
        band(.451f,-3.252f,.49f,-3.231f,i%5==2 ? amber : cold,a+.043f,b-.043f,3);
        band(.364f,-3.276f,.41f,-3.265f,black,a-.023f,a+.018f,1);
        quad(point(a,.1f,-3.108f),point(a-.17f,.32f,-3.149f),
             point(a+.031f,.319f,-3.14f),point(a+.129f,.1f,-3.1f),cold);
    }
    band(.115f,-3.224f,.168f,-3.122f,brass);
    band(.168f,-3.122f,.194f,-3.04f,carbon);
    band(.001f,-3.26f,.115f,-3.224f,hot);
    // An articulated outer nozzle collar. Each overlapping petal has
    // a warm inner seam, an anodised heel and a pair of hinge links.
    for(int j=0;j<20;j++) {
        const float a=XM_2PI*j/20, b=a+.261f, mid=.5f*(a+b);
        band(.503f,-3.224f,.524f,-3.216f,brass,a,b,9);
        band(.524f,-3.216f,.566f,-3.113f,steel,a,b,9);
        band(.566f,-3.113f,.566f,-3.073f,titanium,a,b,9);
        band(.526f,-3.211f,.559f,-3.138f,carbon,a+.034f,b-.034f,7);
        band(.535f,-3.195f,.557f,-3.148f,j%5==2?amber:satin,mid-.044f,mid+.044f,4);
        for(float sign:{-1.f,1.f}) {
            float hinge=mid+sign*.079f;
            bar(point(hinge,.558f,-3.154f),point(hinge,.58f,-3.056f),.0083f,brass);
            bar(point(hinge,.58f,-3.056f),point(hinge,.565f,-2.926f),.0121f,titanium);
        }
    }
    // Cooling vanes are rolled in radius and swept back into the throat.
    for(int j=0;j<34;j++) {
        float a=XM_2PI*j/34;
        auto blade=[&](float f,float side) {
            return point(a+.245f*f+side*(.153f-.057f*f),.204f+.131f*f,
                         -3.151f-.071f*f+.028f*side-.022f*std::sin(f*XM_PI));
        };
        for(int k=0;k<6;k++) {
            float u=k/6.f, v=(k+1)/6.f;
            quad(blade(u,0),blade(v,0),blade(v,.22f),blade(u,.22f),brass);
            quad(blade(u,.22f),blade(v,.22f),blade(v,1),blade(u,1),j%2?steel:carbon);
        }
    }
    for(int j=0;j<2;++j) {
        float angle=j?132.41f:37.81f;
        for(int k=0;k<13;++k) {
            const float z=-2.48f+.317f*k;
            lock(pod,z,angle,.029f,.019f,k%3?steel:brass);
        }
    }
    // The two exhaust volumes are integrated in TurbineMist.hlsli.
}

// Each "07" is stencilled independently to stay legible on the mirrored skin.
void Builder::raceNumbers(Loft pod) {
    for (int side=0;side<2;++side) {
        if(side) for(auto& s : pod.stations) s.x *= -1;
        const auto mark = [&](float u, float v, float w, float h, float skew=0.f) {
            const float start = -2.37f+.765f*v;
            paint(pod,carbon,start,start+.765f*h,107.f-31*(u+w+.125f*v),
                  107.f-31*(u+.125f*v),.041f,-3.875f*h-skew);
        };
        mark(0,0,.112f,1); mark(.323f,0,.112f,1);
        mark(.112f,0,.211f,.16f); mark(.112f,.84f,.211f,.16f);
        mark(.518f,.84f,.432f,.16f);
        mark(.55f,0,.114f,.84f,8.82f);
    }
}

// Swept split wing and raked, canted stabilizer. Span stations are shared by
// the airfoil skin, its edge lighting and the inset competition markings.
void Builder::aero() {
    auto wing = [&](V base, V tip, float chord, float endChord, float thick,
                    float endThick, bool rudder) {
        const V span=tip-base;
        const V up=normalize(cross({0,0,1},span));
        constexpr float chordSteps[] = {0,.044f,.23f,.64f,.926f,1};
        constexpr float cambers[] = {.28f,.5f,.84f,1,.543f,.23f};
        auto at = [&](float t,int j,float side,float lift=0.f) {
            const float height=std::lerp(thick,endThick,t)*cambers[j]+lift;
            return mix(base,tip,t)+V{0,0,chordSteps[j]*std::lerp(chord,endChord,t)}
                   +up*(side*height);
        };
        auto slice = [&](float a,float b,Finish m,float lift=0.f) {
            for (int j=0;j<5;++j) {
                quad(at(a,j,1,lift),at(a,j+1,1,lift),
                     at(b,j+1,1,lift),at(b,j,1,lift),m);
                quad(at(a,j,-1,lift),at(b,j,-1,lift),
                     at(b,j+1,-1,lift),at(a,j+1,-1,lift),m);
            }
        };
        slice(0,.23f,carbon);
        slice(.23f,.30f,brass);
        slice(.30f,.63f,rudder?pearl:red);
        slice(.63f,.66f,carbon);
        slice(.66f,.765f,rudder?red:pearl);
        slice(.765f,.794f,carbon);
        slice(.794f,.958f,rudder?red:pearl);
        slice(.958f,1,carbon);
        for (int j=0;j<5;++j)
            quad(at(1,j,-1),at(1,j+1,-1),at(1,j+1,1),at(1,j,1),
                 j==2 ? (rudder?stop:cold) : carbon);
        quad(at(0,5,-1),at(1,5,-1),at(1,5,1),at(0,5,1),steel);
        quad(at(0,0,-1),at(0,0,1),at(1,0,1),at(1,0,-1),black);
        bar(at(.17f,0,0),at(.96f,0,0),rudder ? .018f : .022f,stop);
        bar(at(.31f,5,0),at(.928f,5,0),.014f,brass);
        if (chord>1.5f) {
            // Double-skin flap hinges and paired intake slots.
            for(float side : {-1.f,1.f}) {
                const auto inlay = [&](float a,float b,int j0,int j1,Finish finish) {
                    for (int j=j0;j<j1;++j) {
                        auto p=at(a,j,side,.005f), q=at(b,j,side,.005f);
                        auto r=at(a,j+1,side,.005f), s=at(b,j+1,side,.005f);
                        if(side>0) quad(p,r,s,q,finish);
                        else quad(p,q,s,r,finish);
                    }
                };
                inlay(.316f,.953f,0,1,carbon);
                inlay(.335f,.957f,4,5,titanium);
                inlay(.493f,.516f,1,4,carbon);
                inlay(.542f,.568f,1,4,rudder ? red : pearl);
                inlay(.821f,.863f,2,3,rudder ? pearl : red);
                inlay(.893f,.916f,2,3,rudder ? pearl : red);
            }
            bar(at(.37f,2,1),at(.926f,2,1),.013f,titanium);
            bar(at(.351f,4,1),at(.956f,4,1),.009f,black);
        }
    };
    wing({1.52f,-.035f,-1.93f},{2.891f,.092f,-2.63f},3.65f,.767f,.159f,.055f,false);
    wing({1.77f,.219f,-1.938f},{2.58f,1.193f,-3.011f},1.962f,.475f,.106f,.041f,true);
    wing({1.591f,-.192f,-2.15f},{2.342f,-.692f,-2.75f},1.448f,.409f,.101f,.036f,false);
    wing({1.11f,-.197f,1.192f},{1.873f,-.116f,.453f},1.132f,.254f,.068f,.027f,false);

    // Struts, yaw lamps, outboard landing skids.
    const V hinge{2.148f,.20f,-1.933f}, shoe{2.504f,.131f,-2.166f};
    bar(hinge,shoe,.039f,steel);
    bar(hinge,mix(hinge,shoe,.53f),.078f,carbon);
    bar(mix(hinge,shoe,.45f),mix(hinge,shoe,.56f),.080f,brass);
    bar(mix(hinge,shoe,.81f),shoe,.062f,titanium);
    bar(shoe+V{0,-.046f,-.045f},shoe+V{0,.031f,.075f},.055f,carbon);
    bar({2.035f,.288f,-1.15f},{2.389f,.101f,-1.086f},.043f,brass);
    bar({2.513f,1.121f,-2.875f},{2.582f,1.196f,-2.964f},.035f,stop);
    bar({2.855f,.092f,-2.435f},{2.895f,.09f,-2.62f},.03f,cold);
    bar({1.45f,-.597f,-1.938f},{1.398f,-.528f,.664f},.089f,black);
    bar({1.452f,-.658f,-1.798f},{1.394f,-.568f,.559f},.043f,brass);
}
void Builder::rear() {
    // Set back between the vectoring throats is a slatted rear diffuser.
    // Slim tail lights fold around the sides of the chassis.
    mirror([&] {
        bar({.035f,.048f,-2.952f},{.751f,.209f,-2.948f},.112f,carbon);
        bar({.032f,.048f,-3.038f},{.761f,.21f,-3.026f},.042f,stop);
        bar({.165f,.009f,-3.03f},{.748f,.139f,-3.02f},.015f,stop);
        bar({.763f,.211f,-3.025f},{1.221f,.421f,-2.821f},.045f,stop);
        bar({.077f,.169f,-2.964f},{.731f,.322f,-2.958f},.048f,pearl);
        bar({.73f,.322f,-2.958f},{1.226f,.487f,-2.76f},.052f,pearl);
        bar({.071f,.207f,-2.971f},{.71f,.345f,-2.966f},.016f,brass);
        bar({.731f,.326f,-2.922f},{.443f,.399f,-2.352f},.059f,titanium);
        bar({.686f,.317f,-2.913f},{.409f,.401f,-2.334f},.034f,black);
        bar({.581f,.292f,-2.915f},{.315f,.392f,-2.361f},.028f,black);
        bar({.718f,-.341f,-2.982f},{1.196f,-.424f,-2.903f},.089f,carbon);
        bar({.702f,-.339f,-3.051f},{1.132f,-.406f,-2.983f},.022f,amber);
        for (int i=0;i<3;++i) {
            const float y=-.142f-i*.068f;
            bar({.017f,y,-2.945f},{.687f,y+.095f,-2.943f},.023f,titanium);
        }
        for (int i=0;i<4;++i) {
            const float x=.14f+.167f*i;
            bar({x,-.458f,-3.044f},{x*1.23f,-.552f,-2.347f},.022f,carbon,6);
            bar({x,-.461f,-3.068f},{x*1.23f,-.564f,-2.346f},.012f,brass,4);
        }
        // Competition crest, inlaid in the center of the V.
        bar({0,.182f,-3.073f},{.144f,.208f,-3.076f},.016f,brass);
        bar({.144f,.208f,-3.076f},{0,.098f,-3.073f},.017f,brass);
    });
    bar({-.322f,-.299f,-2.961f},{.322f,-.299f,-2.961f},.018f,cold);
}
} // namespace

WorldMesh BuildSkimmer() {
    Builder b;
    b.mesh.vertices.reserve(194000);
    b.mesh.indices.reserve(560000);
    b.hull();
    const auto pod = nacelle();
    b.mirror([&] {
        b.powerUnit(pod);
        b.aero();
    });
    b.raceNumbers(pod);
    b.rear();
    return std::move(b.mesh);
}
} // namespace ww
