// The lantern procession is built in local metres, +Z leading. The canal
// path is resolved per vertex on the GPU, including the previous pose.
namespace {
struct Matsuri {
    using V=XMVECTOR;
    using C=XMFLOAT3;
    WorldMesh& m;
    float offset;
    int colorway;
    static V v(float x,float y,float z) {return XMVectorSet(x,y,z,0);}
    static V X(float r=1){return v(r,0,0);}
    static V Y(float r=1){return v(0,r,0);}
    static V Z(float r=1){return v(0,0,r);}
    static constexpr C ink{.021f,.014f,.054f}, gold{1,.449f,.073f}, pearl{1,.817f,.51f},
        silk{1,.849f,.682f}, red{1,.028f,.009f}, rose{1,.009f,.193f}, cyan{.013f,.798f,1},
        jade{.006f,.91f,.58f}, wine{.36f,.011f,.052f}, violet{.43f,.034f,1},
        navy{.013f,.065f,.22f}, sakura{1,.175f,.48f};
    enum Style {Metal, Neon, Paper, Brocade, Scale, Eye, Membrane, Petal, Crest, Brush=20};
    enum Motion {Fixed, Fish, Streamer, Fringe, Sparks, Fan, Flap};
    void face(V a,V b,V c,V d,C rgb,float glow=0,Style surface=Metal,Motion motion=Fixed) const {
        Quad(m,a,b,c,d,{rgb.x,rgb.y,rgb.z,float(surface)},{float(motion),offset,glow,86},{0,0});
        auto i=m.vertices.size()-4;
        m.vertices[i+1].uv={1,0};m.vertices[i+2].uv={1,1};m.vertices[i+3].uv={0,1};
    }
    void tile(V p,V right,V up,C rgb,float glow=0,Style surface=Metal,Motion motion=Fixed) const {
        face(p-right+up,p+right+up,p+right-up,p-right-up,rgb,glow,surface,motion);
    }
    void block(V p,float x,float y,float z,C dye,float glow=0,Style kind=Metal) const {
        for(float s:{-1.f,1.f}){
            tile(p+Z(z*s),X(-x*s),Y(y),dye,glow,kind);
            tile(p+X(x*s),Z(z*s),Y(y),dye,glow,kind);
            tile(p+Y(y*s),X(x),Z(z*s),dye,glow,kind);
        }
    }
    // Share the seam vertices of turned parts. A continuous ring of normals
    // matters on polished lacquer, particularly in a close chase camera.
    uint32_t vertex(V p,V normal,C dye,float glow,Style surface,Motion move) const {
        XMFLOAT3 pos,n;
        XMStoreFloat3(&pos,p); XMStoreFloat3(&n,XMVector3Normalize(normal));
        const auto index=static_cast<uint32_t>(m.vertices.size());
        m.vertices.push_back({pos,n,{.5f,.5f},{dye.x,dye.y,dye.z,float(surface)},
                              {float(move),offset,glow,86}});
        return index;
    }
    void stitch(uint32_t first,uint32_t next,int count) const {
        for(int j=0;j<count;j++) {
            uint32_t a=first+j,b=first+(j+1)%count,c=next+(j+1)%count,d=next+j;
            for(auto i:{a,b,c,a,c,d})m.indices.push_back(i);
        }
    }
    void cap(V centre,V normal,uint32_t ring,int count,C dye,float glow,Style surface,Motion move) const {
        auto p=vertex(centre,normal,dye,glow,surface,move);
        for(int i=0;i<count;i++) {
            m.indices.push_back(p);
            m.indices.push_back(ring+i);
            m.indices.push_back(ring+(i+1)%count);
        }
    }
    void rod(V a,V b,float r,C dye,float glow=0,int steps=6,Motion move=Fixed) const {
        V d=XMVector3Normalize(b-a);
        V right=XMVector3Normalize(XMVector3Cross(d,std::abs(XMVectorGetY(d))>.93f?Z():Y()));
        V up=XMVector3Cross(d,right);
        Style style=glow>0?Neon:Metal;
        steps=std::max(steps,r>.67f?28:r>.254f?16:r>.122f?10:6);
        const auto first=static_cast<uint32_t>(m.vertices.size());
        for(auto centre:{a,b}) for(int i=0;i<steps;++i) {
            float t=XM_2PI*i/steps;
            V n=right*std::cos(t)+up*std::sin(t);
            vertex(centre+n*r,n,dye,glow,style,move);
        }
        stitch(first,first+steps,steps);
        if(r>.121f) {
            cap(a,-d,first,steps,dye,glow,style,move);
            cap(b,d,first+steps,steps,dye,glow,style,move);
        }
    }
    void hoop(V p,V right,V up,float tube,C dye,float glow=0,int steps=24,Motion move=Fixed) const {
        V n=XMVector3Normalize(XMVector3Cross(right,up));
        int count=tube>.14f?9:6;
        steps*=2;
        auto first=static_cast<uint32_t>(m.vertices.size());
        for(int i=0;i<steps;i++) {
            float t=XM_2PI*i/steps;
            V radial=right*std::cos(t)+up*std::sin(t);
            V out=XMVector3Normalize(XMVector3Cross(-right*std::sin(t)+up*std::cos(t),n));
            for(int j=0;j<count;j++) {
                float a=XM_2PI*j/count;
                V normal=out*std::cos(a)+n*std::sin(a);
                vertex(p+radial+normal*tube,normal,dye,glow,glow>0?Neon:Metal,move);
            }
            stitch(first+i*count,first+((i+1)%steps)*count,count);
        }
    }
    void orb(V p,float x,float y,float z,C dye,float glow=0,Style style=Paper,Motion move=Fixed,int n=10,int rows=6) const {
        auto first=static_cast<uint32_t>(m.vertices.size());
        if(std::max({x,y,z})>.49f) {n*=2;rows*=2;}
        for(int j=1;j<rows;++j) {
            float b=XM_PI*(j/float(rows)-.5f);
            for(int i=0;i<n;++i) {
                float a=XM_2PI*i/n;
                V normal=v(std::cos(a)*std::cos(b),std::sin(b),std::sin(a)*std::cos(b));
                vertex(p+normal*v(x,y,z),normal*XMVectorSet(1/x,1/y,1/z,0),dye,glow,style,move);
            }
            if(j>1)stitch(first+(j-2)*n,first+(j-1)*n,n);
        }
        cap(p-Y(y),Y(-1),first,n,dye,glow,style,move);
        cap(p+Y(y),Y(),first+(rows-2)*n,n,dye,glow,style,move);
    }
    void lantern(V p,float r,C dye) const {
        // Pleated washi over a bamboo cage. The folded paper stops inside
        // the dark end caps, each with a brass ferrule and a recessed lid.
        constexpr int count=14, rows=18;
        auto ring=[&](float radius,float height,float slope,C col,float shine,Style kind) {
            auto base=static_cast<uint32_t>(m.vertices.size());
            for(int i=0;i<count;i++) {
                float t=XM_2PI*i/count;
                V radial=X(std::cos(t))+Z(std::sin(t));
                vertex(p+(radial*radius+Y(height))*r,radial+Y(slope),col,shine,kind,Fixed);
            }
            return base;
        };
        auto shape=[](int i){
            float h=(i/(rows*.5f)-1);
            return std::sqrt(1-.794f*h*h)+((i&1)?.028f:-.013f);
        };
        uint32_t last=0;
        for(int i=0;i<=rows;i++) {
            float t=(i/(rows*.5f)-1);
            auto row=ring(shape(i),1.21f*t,.71f*t/shape(i),dye,1.32f,Paper);
            if(i)stitch(last,row,count);
            last=row;
        }
        for(float s:{-1.f,1.f}){
            auto low=ring(.56f,1.096f*s,-.34f*s,ink,0,Metal);
            auto high=ring(.535f,1.325f*s,.19f*s,ink,0,Metal);
            stitch(low,high,count);
            cap(p+Y(1.325f*s*r),Y(s),high,count,ink,0,Metal,Fixed);
            low=ring(.571f,1.154f*s,0,gold,1.17f,Metal);
            high=ring(.558f,1.225f*s,0,gold,1.17f,Metal);
            stitch(low,high,count);
            low=ring(.336f,1.318f*s,0,gold,.78f,Metal);
            high=ring(.252f,1.417f*s,1.07f*s,gold,.78f,Metal);
            stitch(low,high,count);
            cap(p+Y(1.417f*r*s),Y(s),high,count,gold,.78f,Metal,Fixed);
        }
    }
    void deck() const;
    void koi() const;
    void festival() const;
    void moon() const;
};
// AppendFloatParade is shared by unit tests and the renderer.
#include "FestivalDeck.inl"
#include "BrocadeKoi.inl"
#include "DrumFloat.inl"
#include "MoonFloat.inl"
#include "FestivalQuay.inl"

void AppendFloatParade(WorldMesh& mesh) {
    for(int procession=0;procession<3;procession++) {
        float start=procession*534.454f;
        Matsuri fish{mesh,start+152,procession};
        Matsuri drum{mesh,start+96,procession};
        Matsuri mask{mesh,start+40,procession};
        fish.deck();fish.koi();
        drum.deck();drum.festival();
        mask.deck();mask.moon();
    }
    AppendFestivalQuay(mesh);
}
}
