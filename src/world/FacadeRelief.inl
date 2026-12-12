// Built last on each lot. Use local addressing for the architectural kit so
// an extra balcony never changes a roof, tenant, collision shape or street.
    void facadeRelief(int column, int row, V base, float w, float d, float body,
                      int style, bool core, bool canal, V tint, int sides, float cut,
                      std::size_t facadeBegin) {
        const float bottom=core?4.6f:16.6f;
        const float ceiling=body-3.1f;
        if(ceiling-bottom<7.2f) return;
        const bool round=sides!=8;
        const bool trunk=std::abs(column)<=2 || core;
        const auto dot=[](V a,V b) {return a.x*b.x+a.y*b.y+a.z*b.z;};
        auto address=std::uint32_t(column+27)*0x938d71bu ^ std::uint32_t(row+51)*0x9e3779b9u;
        auto choose=[&](int count) {
            address=address*1664525u+1013904223u;
            return int((address>>8)%std::uint32_t(count));
        };
        const int house=(choose(9)+style)%6;
        constexpr V warm{1,.553f,.236f}, straw{1,.788f,.524f};
        constexpr Material porcelain{{.51f,.446f,.421f},.27f,.51f,0,1};
        constexpr Material cedar{{.275f,.095f,.044f},.34f,.24f,0,5};
        const Material fascia=house==0?cedar:house==4?bronze:house==3?carbon:alloy;
        const Material cap=house==2?bronze:house==5?porcelain:pearl;

        // Only inspect the source lot once. Mask the actual framed faces,
        // including angled signs, before placing a balcony or an elevator.
        struct Billboard { V centre, halfAxis; float height; };
        std::array<Billboard,32> boards{};
        int boardCount=0;
        for(auto k=facadeBegin;k+3<mesh->vertices.size() && boardCount<32;++k) {
            const auto& corner=mesh->vertices[k];
            if(corner.extra.w!=28 && corner.extra.w!=7) continue;
            const V a=corner.position,b=mesh->vertices[k+1].position,c=mesh->vertices[k+2].position;
            k+=3;
            if(std::max(a.y,c.y)<base.y+bottom-2) continue;
            boards[boardCount++]={(a+c)*.5f-base,(b-a)*.5f,std::abs(a.y-c.y)*.5f};
        }

        for(int faceIndex=0;faceIndex<4;++faceIndex) {
            const V u=faceIndex==0?X:faceIndex==1?Z:faceIndex==2?X*(-1):Z*(-1);
            const V n=cross(Y,u);
            const float radius=faceIndex%2?w:d;
            const float across=faceIndex%2?d:w;
            // Round towers have three overlapping collision bands. Keep the
            // balcony on the central band and embed the backs in the curve.
            const float half=across*(round?.316f:1-cut)-.52f;
            const float back=round?-3.86f:-.13f;
            const V origin=base+n*radius;
            const int theme=(faceIndex%2 || choose(4)==0)?choose(6):house;
            const V accent=theme==0?warm:theme==1?tint:theme==2?mint:
                           theme==3?ice:theme==4?gold:tint*.72f+straw*.28f;
            const V marker=choose(3)?accent:tint;
            const auto at=[&](float x,float y,float z) {return origin+u*x+Y*y+n*z;};
            const auto panel=[&](float x,float y,float z,float a,float b,Material m,int pic=-1) {
                plate(at(x,y,z),u*a,Y*b,m,pic);
            };
            // Five visible sides, no coplanar back face against the glass.
            const auto ledge=[&](float x,float y,float a,float b,float depth,Material skin,Material edging) {
                const float h=(depth-back)*.5f;
                const V mid=at(x,y,depth-h);
                panel(x,y,depth,a,b,skin);
                plate(mid+u*a,n*(-h),Y*b,edging);
                plate(mid-u*a,n*h,Y*b,edging);
                plate(mid+Y*b,u*a,n*(-h),edging);
                plate(mid-Y*b,u*a,n*h,carbon);
            };
            struct Mask { float left,right,low,high; };
            std::array<Mask,32> masks{};
            int count=0;
            for(int i=0;i<boardCount;++i) {
                const auto& board=boards[i];
                if(dot(n,board.centre)+std::abs(dot(n,board.halfAxis))<radius-2) continue;
                const float c=dot(u,board.centre), a=std::abs(dot(u,board.halfAxis))+1.29f;
                const float h=board.height+1.17f;
                masks[count++]={c-a,c+a,board.centre.y-h,board.centre.y+h};
            }
            // Find the widest free run at this height. A wide print can
            // cross several floors and a corner sign can overlap two walls.
            const auto run=[&](float low,float high) {
                float l=-half,r=-half;
                for(int i=-1;i<count;++i) {
                    const float x=i<0?-half:masks[i].right;
                    if(x < -half || x>=half) continue;
                    float end=half;
                    for(int j=0;j<count;++j) {
                        const auto& q=masks[j];
                        if(q.low<high && q.high>low && q.right>x)
                            end=std::min(end,q.left);
                    }
                    if(end-x>r-l) {l=x;r=end;}
                }
                return UV{l,r};
            };
            const bool avenue=trunk && n.x*base.x<0;
            const float spacing=avenue?13.6f:trunk?17.5f:round?24.f:23.f;
            const int floors=std::clamp(int((ceiling-bottom+8.f)/spacing),1,avenue?13:trunk?9:6);
            const float pitch=(ceiling-bottom)/floors;
            const float handed=choose(2)?1.f:-1.f;
            const float rail=round?.43f:.96f;
            const bool canalFront=canal && avenue;
            // Segmented lift lights and expansion joints beside the decks.
            for(float s:{-1.f,1.f}) {
                const float x=s*(half-rail*.59f);
                const float lo=bottom+pitch*(choose(4)*.14f);
                const float hi=ceiling-pitch*(choose(4)*.1f);
                bool available=true;
                for(int j=0;j<count;++j)
                    if(masks[j].left<x+rail && masks[j].right>x-rail &&
                       masks[j].high>lo && masks[j].low<hi) available=false;
                if(!available || hi-lo<4) continue;
                const float lift=(s==handed)?1.48f:.89f;
                ledge(x,(lo+hi)*.5f,rail*.52f,(hi-lo)*.5f,lift,fascia,alloy);
                if(s==handed || theme==3) {
                    const float h=(hi-lo)/floors;
                    for(int j=0;j<floors;++j) {
                        const float mid=lo+(j+.5f)*h;
                        panel(x,mid,lift+.024f,rail*.148f,h*(theme==3?.47f:.345f),
                              neon(j%4==0?straw:marker,j%3==0?1.69f:.74f));
                        if(j%2==1)
                            ledge(x,mid-.47f*h,rail*.66f,.144f,lift+.116f,cap,fascia);
                    }
                }
            }
            const int offer=choose(floors+(house==4?3:1));
            for(int j=0;j<floors;++j) {
                const float low=bottom+j*pitch, high=low+pitch;
                const UV gap=run(low,high);
                const float space=(gap.y-gap.x)*.5f-rail*1.32f;
                if(space<3.42f) continue;
                const int kind=j==offer && !canalFront?1:choose(5)<3?theme:choose(6);
                const float s=(j&1)?-handed:handed;
                const float width=space*(kind==3?.97f:.64f+.056f*choose(7));
                const float x=(gap.x+gap.y)*.5f+(space-width)*s;
                const float y=low+std::min(2.1f,pitch*.19f);
                const float depth=1.97f+.054f*choose(5);
                const V glow=j%3==1?warm:marker;
                const float power=avenue?2.16f:j%3==0?1.68f:1.13f;
                const int tenant=choose(16);
                const int bays=std::clamp(int(width*.42f),3,8);
                const float step=width*2/bays;
                const auto sill=[&](float floor,float reach,float thick) {
                    ledge(x,floor,width,thick,reach,fascia,cap);
                    panel(x,floor,reach+.038f,width*.962f,thick*(avenue?.65f:.42f),neon(glow,power));
                };
                const auto railing=[&](float floor,float reach) {
                    const float z=reach-.102f;
                    block(at(x,floor+1.17f,z),u*width,Y*.079f,n*(-.065f),cap);
                    panel(x,floor+.61f,z-.063f,width,.052f,fascia);
                    for(int k=0;k<=bays;++k)
                        panel(x-width+k*step,floor+.59f,z+.022f,.069f,.59f,cap);
                };
                if(kind==0 || kind==2) {
                    // Duplex apartments and hanging gardens. Leave an open
                    // sliver behind the handrail instead of glazing the deck.
                    const int tiers=kind==0 && pitch>11.3f?2:1;
                    for(int t=0;t<tiers;++t) {
                        const float floor=y+t*std::min(6.18f,pitch*.47f);
                        const float z=depth-.29f*t;
                        sill(floor,z,.29f);
                        railing(floor+.29f,z);
                        if(!t && kind==0) {
                            // Partially closed shutters and lit kitchen bays.
                            for(int k=0;k<bays;++k) {
                                const float centre=x-width+step*(k+.5f);
                                if((k+tenant)%3==1) continue;
                                const V dye=(k+tenant)%4?warm:ice;
                                ledge(centre,floor+1.74f,step*.465f,1.36f,.62f,
                                      {dye,.17f,.11f,1.4f,29},carbon);
                                panel(centre,floor+1.78f,.648f,.068f,1.35f,fascia);
                                const float b=(k+tenant)%2?.37f:.75f;
                                panel(centre,floor+3.08f-b,.669f,step*.461f,b,cap);
                            }
                        }
                        if(kind==2) {
                            constexpr Material leaf{{.087f,.476f,.208f},.57f,0,1.09f,32};
                            constexpr Material blossom{{.91f,.27f,.45f},.43f,0,1.82f,32};
                            const bool flowers=choose(3)==0;
                            const int pots=std::min(4,bays);
                            const float dx=width*2/pots;
                            for(int k=0;k<pots;++k) {
                                const float bx=x-width+dx*(k+.5f);
                                const float h=1.34f+.26f*choose(6);
                                const float span=dx*.417f;
                                ledge(bx,floor+.70f,span,.43f,z-.42f,cedar,porcelain);
                                panel(bx,floor+.99f,z-.377f,span*.92f,.054f,neon(warm,.93f));
                                // An overlapping crown, upright fern fans
                                // and a trailing spray outside the railing.
                                for(int b=-1;b<=1;++b) {
                                    const float bend=b*span*.65f;
                                    const V root=at(bx+bend*.48f,floor+1.08f,z-.73f);
                                    const V tip=at(bx+bend,floor+1.13f+h*(b?.73f:1.08f),z-.96f);
                                    const V mid=(root+tip)*.5f+n*.48f;
                                    const V edge=u*(span*.53f);
                                    face(tip,mid+edge,root,mid-edge,(flowers && !b)?blossom:leaf);
                                }
                                const V vine=at(bx+span*.24f,floor+1.68f,z+.09f);
                                face(vine-u*.34f,vine+u*.37f,vine-Y*1.86f+u*.30f,vine-Y*2.34f,leaf);
                            }
                        }
                    }
                } else if(kind==1) {
                    // Late-night shops open on the maintenance gallery.
                    // Each bay contains lit panes, mullions, a sign box,
                    // a pitched awning and a line of ceiling downlights.
                    const float height=std::min(5.16f,.59f*pitch);
                    const V livery=shopHue(tenant);
                    const float stripe=std::min(height*.29f,width*.23f);
                    const V interior=choose(3)?warm:ice;
                    sill(y,depth,.34f);
                    const float shop=height-stripe;
                    ledge(x,y+.31f+shop*.5f,width*.97f,shop*.5f,.98f,
                          {interior,.14f,.13f,2.31f,29},bronze);
                    for(int k=0;k<=bays;++k) {
                        const float bx=x+.96f*(k*step-width);
                        panel(bx,y+.31f+shop*.5f,1.02f,.103f,shop*.5f,fascia);
                        if(k<bays && k%2==0) {
                            const float c=bx+.47f*step;
                            panel(c,y+shop-.18f,1.086f,step*.28f,.079f,neon(straw,2.36f));
                            panel(c,y+1.35f,1.094f,.46f,.72f,neon(straw,1.05f),32+(k+tenant)%16);
                        }
                    }
                    const float awning=y+shop+.24f;
                    const V root=at(x,awning,1.02f), edge=at(x,awning-.31f,depth);
                    const V a=u*width;
                    face(root-a,root+a,edge+a,edge-a,{livery*.69f,.36f,.17f,.14f,5});
                    face(edge-a,edge+a,edge+a-Y*.197f,edge-a-Y*.197f,neon(livery,1.37f));
                    const float centre=awning+stripe*.64f;
                    ledge(x,centre,width*.99f,stripe*.58f,1.19f,carbon,fascia);
                    const float logo=std::min(width*.83f,stripe*2.43f);
                    panel(x,centre,1.232f,logo,stripe*.51f,neon(straw,1.32f),tenant+16);
                    for(float edgeSide:{-1.f,1.f}) {
                        const float size=(width*.972f-logo)*.5f;
                        panel(x+(logo+size)*edgeSide,centre,1.24f,size*.85f,.087f,neon(livery,1.87f));
                        beam(at(x+edgeSide*width*.91f,y-.23f,depth-.34f),
                             at(x+edgeSide*width*.91f,y-1.25f,.02f),.126f,.142f,cap);
                    }
                    if(j==offer && !canalFront && pitch>13.81f && width>5.f) {
                        const float h=std::min(7.14f,(high-centre-stripe-1.1f)*.48f);
                        const float rw=std::min(width*.75f,h*.807f);
                        const float mid=centre+stripe+h;
                        const float bx=x+s*(width*.81f-rw);
                        ledge(bx,mid,rw+.32f,h+.33f,1.57f,carbon,alloy);
                        panel(bx,mid,1.613f,rw,h,neon(ice,1.32f),64+(tenant+5)%16);
                        for(float k:{-1.f,1.f})
                            panel(bx+k*(rw+.17f),mid,1.624f,.069f,h,neon(livery,2.1f));
                    }
                } else if(kind==3) {
                    // Switchback fire stairs. Folded treads are modelled in
                    // section, with a solid underside and twin sloping rails.
                    const int flights=pitch>10?2:1;
                    const float rise=std::min(4.18f,(pitch-3.68f)/flights);
                    const float runLength=std::min(width-1.16f,rise*.87f);
                    const int steps=std::clamp(int(rise*3.25f),7,14);
                    const float centre=x+(width-runLength-1.1f)*s;
                    const float h=rise/steps;
                    sill(y,depth,.218f);
                    for(int f=0;f<flights;++f) {
                        const float dir=f?-s:s;
                        const float bx=centre-runLength*dir;
                        const float floor=y+rise*f+.195f;
                        const float dx=2*runLength*dir/steps;
                        const V out=at(bx,floor,depth);
                        const V delta=u*(runLength*2*dir)+Y*rise;
                        const V returnDepth=n*(-1.24f);
                        for(int k=0;k<steps;++k) {
                            const V a=out+u*(k*dx)+Y*(k*h);
                            const V b=a+Y*h,c=b+u*dx;
                            if(dir>0) {
                                face(a+returnDepth,b+returnDepth,b,a,fascia);
                                face(b+returnDepth,c+returnDepth,c,b,cap);
                            } else {
                                face(a,b,b+returnDepth,a+returnDepth,fascia);
                                face(b,c,c+returnDepth,b+returnDepth,cap);
                            }
                        }
                        if(dir>0) face(out,out+delta,out+delta+returnDepth,out+returnDepth,carbon);
                        else face(out+returnDepth,out+delta+returnDepth,out+delta,out,carbon);
                        const V edge=out+Y*1.15f;
                        beam(edge,edge+delta,.069f,.069f,neon(marker,1.68f));
                        beam(out,out+delta,.102f,.103f,bronze);
                        for(int k=0;k<=4;++k)
                            plate(out+delta*(k*.25f)+Y*.57f,u*.058f,Y*.577f,cap);
                        const float landing=centre+(runLength+.522f)*dir;
                        ledge(landing,floor+rise-.117f,.53f,.123f,depth,cap,alloy);
                        panel(landing,floor+rise+1.15f,depth,.527f,.068f,neon(marker,1.68f));
                        panel(landing+dir*.495f,floor+rise+.544f,depth,.058f,.614f,cap);
                    }
                    ledge(centre,y+rise*flights+.11f,runLength,.113f,depth-1.28f,cap,alloy);
                } else if(kind==4) {
                    // Plant room. Recessed cooling rotor, intake vanes,
                    // segmented exhaust ducts and the service catwalk.
                    const float r=std::min(2.83f,std::min(width*.46f,pitch*.257f));
                    const float hub=x-s*(width*.89f-r);
                    const float cy=y+r+.83f;
                    const float faceZ=depth-.39f;
                    sill(y,depth,.284f);
                    ledge(x,cy,width*.97f,r+.39f,faceZ-.31f,carbon,cap);
                    const V axle=at(hub,cy,faceZ);
                    const auto blade=[&](float angle,float l) {
                        return (u*std::cos(angle)+Y*std::sin(angle))*(l*r);
                    };
                    for(int k=0;k<10;++k) {
                        const float a=k*XM_2PI/10,b=(k+1)*XM_2PI/10;
                        const V va=blade(a,1),vb=blade(b,1);
                        face(axle+va,axle+vb,axle+vb-n*.36f,axle+va-n*.36f,cap);
                        face(axle+va*.88f,axle+vb*.88f,axle+vb,axle+va,
                             k%3==1?neon(marker,1.62f):bronze);
                        if(k%2==0) {
                            const V p=axle-n*.132f;
                            face(p+vb*.27f,p+vb*.85f,p+va*.78f,p+va*.14f,alloy);
                        }
                    }
                    panel(hub,cy,faceZ-.066f,r*.14f,r*.14f,neon(warm,.73f));
                    const float size=width*.78f-r;
                    const float bx=x+s*(width*.86f-size);
                    for(int k=-3;k<=3;++k) {
                        const V a=at(bx,cy+k*r*.229f,faceZ+.11f);
                        const V b=a-n*.46f+Y*(r*.11f);
                        face(b-u*size,b+u*size,a+u*size,a-u*size,k==3?bronze:alloy);
                        plate(a,u*size,Y*.039f,k==0?neon(marker,1.13f):cap);
                    }
                    for(float edge:{-1.f,1.f}) {
                        const float pipe=x+width*.942f*edge;
                        ledge(pipe,cy,.14f,r+.51f,depth-.11f,bronze,cap);
                        panel(pipe,cy,depth-.076f,.052f,r*.85f,neon(warm,.84f));
                    }
                } else {
                    // Faceted observation rooms. Narrow illuminated seams
                    // follow the angled cheeks, not a flat decal silhouette.
                    const float h=std::min(pitch*.61f,8.91f);
                    const float taper=width*(.68f+.052f*choose(4));
                    const V a=at(x-width,y,back), b=at(x-taper,y,depth);
                    const V c=at(x+taper,y,depth), e=at(x+width,y,back);
                    const V up=Y*h;
                    face(a,b,c,e,carbon);
                    face(e+up,c+up,b+up,a+up,cap);
                    for(const auto& path:std::array<std::array<V,2>,3>{{{a,b},{b,c},{c,e}}}) {
                        const V p=path[0],q=path[1];
                        face(p+up,q+up,q,p,glass[(tenant+1)%6]);
                        const V normOut=unit(cross(Y,q-p));
                        for(float y0:{.061f,.93f}) {
                            const V edge=up*y0+normOut*.062f;
                            face(p+edge+Y*.24f,q+edge+Y*.24f,q+edge-Y*.24f,p+edge-Y*.24f,fascia);
                            const V lip=edge+normOut*.037f;
                            face(p+lip+Y*.078f,q+lip+Y*.078f,q+lip-Y*.078f,p+lip-Y*.078f,neon(glow,power));
                        }
                    }
                    const int fins=std::min(bays,6);
                    for(int k=0;k<=fins;++k) {
                        const float fx=x+taper*(2.f*k/fins-1);
                        block(at(fx,y+h*.5f,depth+.047f),u*.111f,Y*(h*.509f),n*(-.116f),cap);
                        if(k==0 || k==fins)
                            panel(fx,y+h*.5f,depth+.182f,.056f,h*.438f,neon(marker,1.51f));
                    }
                }
            }
        }
        // Projecting corner towers are read first on an approach along the
        // avenue. Give each chamfer a separate profile, leaving room behind
        // for the air intake, sloping vanes and a recessed luminous grille.
        for(float sx:{-1.f,1.f}) for(float sz:{-1.f,1.f}) {
            if(!trunk && choose(5)>=3) continue;
            const bool street=trunk && sx*base.x<0;
            const float k=round?(sides==12?.683013f:.707107f):1-cut*.5f;
            const V pivot={sx*w*k,0,sz*d*k};
            const V n=unit({sx*d,0,sz*w});
            const V u=cross(n,Y);
            // On curved towers fit the whole corner into the central
            // collider plus at most 1.73 m on each of its two axes.
            const float span=round?std::min(
                ((.75f-k)*w+1.73f-1.93f*std::abs(n.x))/std::abs(u.x),
                ((.75f-k)*d+1.73f-1.93f*std::abs(n.z))/std::abs(u.z)):
                cut*std::sqrt(w*w+d*d)*.464f;
            if(span<1.47f) continue;
            const float width=std::min(5.2f,span);
            const int bands=trunk?std::clamp(int((ceiling-bottom)/26.f),1,6):1+choose(2);
            const float height=(ceiling-bottom)/bands;
            const int mark=choose(bands);
            const int version=choose(4);
            const V hue=version==0?ice:version==1?tint:version==2?gold:pink*.6f+lilac*.4f;
            const bool signFace=street || (!core && choose(5)==1);
            for(int band=0;band<bands;++band) {
                const bool poster=signFace && mark==band && height>14;
                const float rise=poster?std::min(height*.452f,width*3.61f):
                    std::min(height*.437f,street?10.f:6.86f+.82f*choose(7));
                const float y=bottom+height*(band+.5f)+
                    (height*.5f-rise)*(.17f*choose(9)-.68f);
                const V centre=pivot+Y*y;
                bool clear=true;
                for(int b=0;b<boardCount;++b) {
                    const auto& board=boards[b];
                    const V delta=board.centre-centre;
                    if(std::abs(delta.y)>rise+board.height+1.32f) continue;
                    if(dot(n,delta)+std::abs(dot(n,board.halfAxis))< -1.2f) continue;
                    if(std::abs(dot(u,delta))<width+1.45f+std::abs(dot(u,board.halfAxis))) clear=false;
                }
                if(!clear) continue;
                const V p=base+centre;
                const float reach=poster?1.19f:1.01f;
                const float inset=round?.87f:.17f;
                const V facePoint=p+n*reach;
                block(p+n*((reach-inset)*.5f),u*(width*.923f),Y*rise,
                      n*(-.5f*(reach+inset)),fascia);
                for(float e:{-1.f,1.f}) {
                    const V edge=facePoint+Y*(e*(rise-.31f));
                    block(edge-n*.23f,u*width,Y*.284f,n*(-.53f),cap);
                    plate(edge+n*.33f,u*(width*.96f),Y*.093f,neon(hue,1.93f));
                }
                if(poster) {
                    const int id=choose(6);
                    const float w0=std::min(width*.772f,(rise-.62f)*.301f);
                    const float h0=std::min(rise-.63f,w0*3.83f);
                    plate(facePoint+n*.057f,u*w0,Y*h0,{signs[id],.22f,.07f,1.56f,7},id);
                    for(float e:{-1.f,1.f}) {
                        const V edge=facePoint+u*(e*(w0+.167f));
                        block(edge,u*.113f,Y*(rise-.57f),n*(-.37f),bronze);
                        plate(edge+n*.39f,u*.064f,Y*(rise*.84f),neon(signs[id],1.96f));
                    }
                } else if((band+version)%3==1) {
                    const float extent=rise-.67f;
                    plate(facePoint+n*.032f,u*(width*.84f),Y*extent,neon(hue*.216f,.76f));
                    for(int i=-2;i<=2;++i) {
                        const V blade=facePoint+u*(width*.356f*i);
                        const V up=Y*extent;
                        const V front=blade+n*.74f+u*.167f;
                        face(blade+up,front+up,front-up,blade-up,alloy);
                        plate(front,u*.074f,Y*(extent*.98f),neon(i%2?straw:hue,i%2?.52f:1.37f));
                    }
                } else {
                    const int vents=street?10:6;
                    const float dy=(rise-.61f)*2/vents;
                    const V rim=u*(width*.882f);
                    plate(facePoint+n*.047f,rim,Y*(rise-.61f),neon(hue*.136f,.62f));
                    for(int i=0;i<vents;++i) {
                        const V a=facePoint+Y*((i+.5f-vents*.5f)*dy);
                        const V b=a+n*.703f-Y*(dy*.285f);
                        face(a-rim,a+rim,b+rim,b-rim,i%3?alloy:cap);
                        plate(b,rim,Y*.078f,i%3?cap:neon(hue,1.69f));
                    }
                }
            }
        }
    }
