// Included in namespace ww. Positive clip w is linear eye depth for the
// game's perspective projection, independent of the reversed depth buffer.
struct DepthTiles {
    void Build(const FrameConstants& frame,const std::vector<CityOccluder>& solid) {
        ready=false;
        if(solid.empty()) return;
        const auto viewProj=XMLoadFloat4x4(&frame.viewProj);
        if(XMMatrixIsNaN(viewProj) || XMMatrixIsInfinite(viewProj)) return;
        columns=XMMatrixTranspose(viewProj);
        const auto nearLimit=XMVectorReplicate(.25f);
        depth.fill(1.e30f);
        const auto& eye=frame.cameraPos;
        for(const auto& box:solid) {
            const auto& a=box.low;
            const auto& b=box.high;
            const auto lo=XMLoadFloat3(&a),hi=XMLoadFloat3(&b);
            if(!XMVector3Less(lo,hi)) continue;
            const Corners p(lo,hi);
            const auto aw=XMVector4Transform(columns.r[3],p.low);
            const auto bw=XMVector4Transform(columns.r[3],p.high);
            if(XMVector4LessOrEqual(aw,nearLimit) && XMVector4LessOrEqual(bw,nearLimit)) continue;
            const auto ax=XMVector4Transform(columns.r[0],p.low);
            const auto bx=XMVector4Transform(columns.r[0],p.high);
            if((XMVector4Greater(ax,aw) && XMVector4Greater(bx,bw)) ||
               (XMVector4Less(ax,-aw) && XMVector4Less(bx,-bw))) continue;
            const auto ay=XMVector4Transform(columns.r[1],p.low);
            const auto by=XMVector4Transform(columns.r[1],p.high);
            if((XMVector4Greater(ay,aw) && XMVector4Greater(by,bw)) ||
               (XMVector4Less(ay,-aw) && XMVector4Less(by,-bw))) continue;
            // Corner bits 0, 1 and 2 select high x, y and z respectively.
            XMFLOAT4 v[8];
            Project(v,ax,ay,XMVector4Transform(columns.r[2],p.low),aw);
            Project(v+4,bx,by,XMVector4Transform(columns.r[2],p.high),bw);
            if(eye.x<a.x) Face(v[0],v[2],v[6],v[4]);
            else if(eye.x>b.x) Face(v[1],v[3],v[7],v[5]);
            if(eye.y<a.y) Face(v[0],v[1],v[5],v[4]);
            else if(eye.y>b.y) Face(v[2],v[3],v[7],v[6]);
            if(eye.z<a.z) Face(v[0],v[1],v[3],v[2]);
            else if(eye.z>b.z) Face(v[4],v[5],v[7],v[6]);
        }
        ready=true;
    }

    bool Hidden(FXMVECTOR lo,FXMVECTOR hi) const {
        if(!ready || !XMVector3LessOrEqual(lo,hi)) return false;
        const Corners p(lo,hi);
        const auto& a=p.low;
        const auto& b=p.high;
        const auto aw=XMVector4Transform(columns.r[3],a), bw=XMVector4Transform(columns.r[3],b);
        const auto nearLimit=XMVectorReplicate(.25f);
        if(!XMVector4Greater(aw,nearLimit) || !XMVector4Greater(bw,nearLimit)) return false;
        const auto invA=XMVectorDivide(XMVectorSplatOne(),aw);
        const auto invB=XMVectorDivide(XMVectorSplatOne(),bw);
        const auto ax=XMVector4Transform(columns.r[0],a)*invA;
        const auto ay=XMVector4Transform(columns.r[1],a)*invA;
        const auto bx=XMVector4Transform(columns.r[0],b)*invB;
        const auto by=XMVector4Transform(columns.r[1],b)*invB;
        const float left=(1.f+Min4(XMVectorMin(ax,bx)))*(Width*.5f)-.02f;
        const float right=(1.f+Max4(XMVectorMax(ax,bx)))*(Width*.5f)+.02f;
        const float top=(1.f-Max4(XMVectorMax(ay,by)))*(Height*.5f)-.02f;
        const float bottom=(1.f-Min4(XMVectorMin(ay,by)))*(Height*.5f)+.02f;
        if(!(left<Width && right>=0 && top<Height && bottom>=0)) return false;
        const int x0=int(std::max(0.f,left)), x1=int(std::min(Width-1.f,right));
        const int y0=int(std::max(0.f,top)), y1=int(std::min(Height-1.f,bottom));
        const float limit=Min4(XMVectorMin(aw,bw))-.35f;
        for(int y=y0;y<=y1;++y) {
            const float* row=depth.data()+y*Width;
            for(int x=x0;x<=x1;++x)
                if(!(row[x]<limit)) return false;
        }
        return true;
    }

private:
    static constexpr int Width=192, Height=108;
    std::array<float,Width*Height> depth;
    XMMATRIX columns;
    bool ready=false;

    static float Min4(FXMVECTOR v) {
        const auto t=XMVectorMin(v,XMVectorSwizzle<2,3,0,1>(v));
        return XMVectorGetX(XMVectorMin(t,XMVectorSplatY(t)));
    }
    static float Max4(FXMVECTOR v) { return -Min4(-v); }

    // Each column is a homogeneous corner. Transforming a column of the
    // view-projection matrix by this map yields one component for four points.
    struct Corners {
        XMMATRIX low,high;
        Corners(FXMVECTOR lo,FXMVECTOR hi)
            : low(XMVectorPermute<0,4,0,4>(lo,hi),XMVectorPermute<1,1,5,5>(lo,hi),
                  XMVectorSplatZ(lo),XMVectorSplatOne()),
              high(low.r[0],low.r[1],XMVectorSplatZ(hi),low.r[3]) {}
    };
    static void Project(XMFLOAT4* out,FXMVECTOR x,FXMVECTOR y,FXMVECTOR z,GXMVECTOR w) {
        // Drop partially clipped faces, including reverse-Z near clipping.
        const auto nearLimit=XMVectorReplicate(.25f);
        const auto valid=XMVectorAndInt(XMVectorGreater(w,nearLimit),
            XMVectorAndInt(XMVectorGreaterOrEqual(z,XMVectorZero()),XMVectorLessOrEqual(z,w)));
        const auto inv=XMVectorDivide(XMVectorSplatOne(),XMVectorMax(nearLimit,w));
        const auto points=XMMatrixTranspose(XMMATRIX(
            (XMVectorSplatOne()+x*inv)*(Width*.5f),
            (XMVectorSplatOne()-y*inv)*(Height*.5f),z,XMVectorAndInt(valid,w)));
        for(int i=0;i<4;++i) XMStoreFloat4(&out[i],points.r[i]);
    }

    void Face(const XMFLOAT4& a,const XMFLOAT4& b,const XMFLOAT4& c,const XMFLOAT4& d) {
        if(!a.w || !b.w || !c.w || !d.w) return;
        const float minX=std::max(0.f,std::min(std::min(a.x,b.x),std::min(c.x,d.x)));
        const float maxX=std::min(float(Width),std::max(std::max(a.x,b.x),std::max(c.x,d.x)));
        const float minY=std::max(0.f,std::min(std::min(a.y,b.y),std::min(c.y,d.y)));
        const float maxY=std::min(float(Height),std::max(std::max(a.y,b.y),std::max(c.y,d.y)));
        if(maxX-minX<1.f || maxY-minY<1.f) return;
        const float farW=std::max(std::max(a.w,b.w),std::max(c.w,d.w));

        // Intersect four inset edge half-planes with each row. For integer
        // indices (x,y), A*x+B*y+C tests (x+.5,y+.5) with the support of
        // a complete pixel plus .02 pixel of slack removed from each edge.
        struct Edge { double slope,offset,inv; };
        Edge edges[4];
        const XMFLOAT4* q[]{&a,&b,&c,&d};
        const double turn=(double(b.x)-a.x)*(double(d.y)-a.y)-(double(b.y)-a.y)*(double(d.x)-a.x);
        const double sign=turn>0?1.:-1.;
        for(int i=0;i<4;++i) {
            const auto& u=*q[i];
            const auto& v=*q[(i+1)&3];
            const auto& w=*q[(i+2)&3];
            const double A=sign*(double(u.y)-v.y);
            const double B=sign*(double(v.x)-u.x);
            if(!(A*(double(w.x)-u.x)+B*(double(w.y)-u.y)>0)) return;
            const double C=A*(.5-u.x)+B*(.5-u.y)-.52*(std::abs(A)+std::abs(B));
            edges[i]={B,C,A!=0?1./A:0.};
        }
        for(int y=int(minY);y<int(maxY);++y) {
            double first=0, last=Width-1;
            for(const auto& edge:edges) {
                const double rhs=-(edge.slope*y+edge.offset);
                if(edge.inv>0) first=std::max(first,rhs*edge.inv);
                else if(edge.inv<0) last=std::min(last,rhs*edge.inv);
                else if(rhs>0) { last=-1; break; }
            }
            if(first>last) continue;
            float* row=depth.data()+y*Width;
            const int end=int(last);
            for(int x=int(std::ceil(first));x<=end;++x) row[x]=std::min(row[x],farW);
        }
    }
};
