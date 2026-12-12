    // Physical sidewalks follow the traffic grid. Height is shared with
    // EveningWalk.hlsli and sits 8 mm below the existing dining terraces.
    static constexpr float pavementY=4.616f;

    // These are interpolated in linear colour space. A dark attachment and
    // a lit edge preserve the silhouette at walking height without making
    // every leaf bright enough to turn into a flat neon sign in the rain.
    struct ParkRandom {
        unsigned value;
        float operator()() {
            value=value*1664525u+1013904223u;
            return float(value>>16)*(.000015259f);
        }
    };
    void lamina(V root,V left,V tip,V right,V base,V shade,V lit,float part=1) {
        const auto i=std::uint32_t(mesh->vertices.size());
        const V n=unit(cross(left-root,tip-root)),m=unit(cross(tip-root,right-root));
        const V mid=norm(n+m)>.01f?unit(n+m):n;
        vertex(root,mid,{0,0},{base,.55f,0,part,32});
        vertex(left,n,{0,1},{shade,.48f,0,part,32});
        vertex(tip,mid,{1,1},{lit,.38f,0,part,32});
        vertex(right,m,{1,0},{shade*.75f+lit*.25f,.46f,0,part,32});
        mesh->indices.insert(mesh->indices.end(),{i,i+1,i+2,i,i+2,i+3});
    }
    void floret(V bud,V across,V along,float radius,V tint,ParkRandom& pattern) {
        const auto first=std::uint32_t(mesh->vertices.size());
        vertex(bud+Y*(.31f*radius),Y,{.5f,.5f},{{1,.67f,.20f},.5f,0,2,32});
        for(int j=0;j<5;++j) {
            const float a=XM_2PI*j/5.f;
            const V d=across*std::cos(a)+along*std::sin(a);
            const V p=bud+(d+Y*(.23f+.69f*pattern()))*radius;
            vertex(p,unit(Y-d*.58f),{.5f+.5f*std::cos(a),.5f+.5f*std::sin(a)},
                   {tint*(.79f+.65f*pattern()),.42f,0,2,32});
            mesh->indices.insert(mesh->indices.end(),{first,first+1+(j+1)%5,first+1+j});
        }
    }

    // A spreading evergreen growing from a recessed warm uplight. Thin
    // brown twigs branch off the crooked leader. Each has its own crown.
    void gardenTree(V root,V axis,float width,unsigned key) {
        const V side=cross(Y,axis);
        ParkRandom rng{key^0x8a245cc1u};
        const V uplight{.88f,.37f,.085f};
        const float size=.77f+.20f*rng();
        const auto lit=neon({1,.683f,.314f},2.72f);
        for(float q:{-1.f,1.f}) {
            const V lamp=root+axis*(q*.334f)+Y*.11f;
            plate(lamp,side*.199f,axis*.088f,bronze);
            plate(lamp+Y*.014f,side*.169f,axis*.063f,lit);
        }
        auto limb=[&](V a,V b,float ra,float rb,int count) {
            const V dir=unit(b-a), lateral=unit(cross(dir,axis)), up=cross(dir,lateral);
            const V bark{.142f,.067f,.038f};
            const auto start=std::uint32_t(mesh->vertices.size());
            for(int k=0;k<count;++k) {
                const float theta=XM_2PI*k/float(count);
                const V n=lateral*std::cos(theta)+up*std::sin(theta);
                const float heat=.16f+.69f*std::abs(std::sin(theta));
                const auto color=[&](V p){return bark+uplight*(heat*std::exp(-1.15f*(p.y-root.y)));};
                vertex(a+n*ra,n,{0,0},{color(a),.69f,0,0,32});
                vertex(b+n*rb,n,{1,0},{color(b),.64f,0,0,32});
                const auto i=start+2*k,j=start+2*((k+1)%count);
                mesh->indices.insert(mesh->indices.end(),{i,j,j+1,i,j+1,i+1});
            }
        };
        const V elbow=root+Y*(1.09f*size)+axis*(.32f*rng()-.16f);
        const V fork=elbow+Y*(.69f*size)+side*(.21f*rng()-.105f);
        const V top=fork+Y*(.973f*size)+axis*(.35f*rng()-.175f);
        limb(root,elbow,.154f,.112f,12);
        limb(elbow-Y*.059f,fork,.113f,.073f,9);
        limb(fork-Y*.042f,top,.074f,.029f,8);

        auto crown=[&](V center,float radius,V tint) {
            const V high=center+Y*(radius*(.53f+.27f*rng()));
            const V low=center-Y*(.47f*radius);
            const auto first=std::uint32_t(mesh->vertices.size());
            vertex(high,Y,{0,1},{tint*1.41f,.51f,0,1,32});
            vertex(low,Y*(-1),{1,0},{tint*.24f+uplight*.126f,.49f,0,1,32});
            for(int k=0;k<13;++k) {
                const float a=XM_2PI*k/13;
                const V outward=side*std::cos(a)+axis*std::sin(a);
                const V branch=center+(outward*(.65f+.31f*rng())+Y*(rng()-.5f)*.44f)*radius;
                vertex(branch,outward,{.5f,.5f},{tint*(.56f+.41f*rng())+uplight*.042f,.58f,0,1,32});
                const auto i=first+2+k,j=first+2+(k+1)%13;
                mesh->indices.insert(mesh->indices.end(),{first,j,i,first+1,i,j});
            }
            // Leaf sprays fringe the edges of each separate crown. Bias the
            // top layers towards lime and the undersides towards the lamp.
            for(int k=0;k<34;++k) {
                const float theta=k*2.399963f;
                const V d=side*std::cos(theta)+axis*std::sin(theta);
                const V b=cross(Y,d);
                const float lightness=rng();
                const V p=center+(d*(.63f+.20f*rng())+Y*(lightness-.29f)*.8f)*radius;
                const V end=p+d*(.29f*radius)+Y*((rng()-.49f)*.59f*radius);
                const V leaf=tint*(.55f+lightness)+uplight*((1-lightness)*.104f);
                lamina(p-d*(.29f*radius),p+b*(radius*.30f)+Y*.065f,end,
                       p-b*(radius*.17f)-Y*.041f,leaf*.35f,leaf*.92f,leaf*1.37f);
                // A fork of smaller leaves sits on either side of the stem.
                // Backlighting brings out the lemon-coloured new growth.
                for (float sign:{-1.f,1.f}) {
                    const V stem=p-d*(.052f*radius);
                    const V mid=p+(b*(sign*.168f)+d*.084f)*radius;
                    const V bud=mid+(b*(sign*.138f)+Y*(.17f+.09f*rng())+d*.14f)*radius;
                    const V green=leaf*.82f+V{.091f,.113f,.014f}*lightness;
                    lamina(stem,mid-d*(.073f*radius),bud,mid+d*(.073f*radius)+Y*.045f,
                           leaf*.45f,green,green*1.21f);
                }
                if(k%6==0) limb(center-Y*(radius*.33f),p,.021f,.009f,5);
            }
        };
        const V tones[]={{.045f,.243f,.086f},{.063f,.31f,.16f},{.136f,.286f,.045f}};
        const V foliage=tones[key%3];
        for(int i=0;i<4;++i) {
            const float q=i%2?1.f:-1.f;
            const V base=i<2?elbow:fork;
            const V d=(i<2?axis:side)*q;
            const V knuckle=base+d*((.37f+.12f*rng())*size)+Y*(.27f*size);
            const V end=knuckle+d*(.21f*size)+Y*((.31f+.27f*rng())*size)
                         +cross(Y,d)*(.44f*rng()-.22f);
            limb(base,knuckle,.057f,.038f,7);
            limb(knuckle-Y*.024f,end,.04f,.018f,6);
            crown(end,(.49f+.132f*rng())*size,foliage*(.8f+.4f*rng()));
        }
        crown(top,(.58f+.066f*width)*size,foliage*1.12f);
    }

    void pocketGarden(V p,V axis,float half,float width,unsigned key,int detail,bool tree) {
        const V side=cross(Y,axis);
        const bool compact=width<.5f;
        auto dye=[](V tint,float part) { return Material{tint,.59f,.02f,part,32}; };
        auto leaves=[&](V tint) { return dye(tint,1); };
        const Material soil=dye({.055f,.024f,.014f},0);
        const V foliage[]={{.054f,.35f,.102f},{.137f,.45f,.058f},{.017f,.31f,.201f},
                            {.086f,.46f,.176f},{.026f,.24f,.077f}};
        const V flowers[]={{.96f,.043f,.204f},{1,.465f,.025f},{.82f,.145f,.76f},
                           {.91f,.82f,.57f},{1,.09f,.046f}};
        const float h=compact?.387f:.454f;
        const auto frame=key%3==0?bronze:(key%3==1?pearl:alloy);
        const auto light=neon(key%4?V{1,.59f,.21f}:V{.21f,.88f,.83f},1.72f);
        const V bed=p+Y*h;
        // Open underneath, as the stone base is flush with the footway.
        plate(bed,side*width,axis*half,frame);
        for(float s:{-1.f,1.f}) {
            plate(p+Y*(h*.5f)+side*(s*width),axis*(s*half),Y*(h*.5f),frame);
            plate(p+Y*(h*.5f)+axis*(s*half),side*(-s*width),Y*(h*.5f),frame);
        }
        plate(bed+Y*.012f,side*(width-.062f),axis*(half-.071f),soil);
        if(detail) {
            for(float s:{-1.f,1.f}) {
                plate(p+Y*.144f+side*(s*(width+.009f)),axis*(s*(half-.05f)),Y*.038f,light);
                plate(bed-Y*.059f+side*(s*(width+.008f)),axis*(s*half),Y*.022f,carbon);
                plate(p+Y*.144f+axis*(s*(half+.008f)),side*(-s*(width-.05f)),Y*.038f,light);
            }
        }
        ParkRandom random{key};
        // One intertwined hedge per bed, shaped by irregular cross sections.
        // The dark underside merges into the soil and the lit tips break the
        // skyline. There is no regular cone below each individual flower.
        const int cuts=detail>=2?(compact?10:8):detail==1?4:2;
        std::uint32_t previousRing=0;
        const int cultivar=key%5;
        const V flower=flowers[(key/11)%5];
        const V shrub=foliage[cultivar];
        const float scale=(compact?.41f:.54f)*(.91f+.20f*random());
        float lastTop=0;
        for(int i=0;i<=cuts;++i) {
            const float along=(2.f*i/cuts-1)*half;
            const float shape=(i==0||i==cuts)?.22f:.62f+.40f*random();
            const float dip=tree && std::abs(along)<.59f?.35f:1.f;
            const float height=scale*shape*dip;
            const V c=bed+axis*(along*.96f)+Y*.016f;
            // Top ridge is not centred. Side lobes give the evergreen
            // volume, and open up enough space for the flowering stems.
            const auto ring=static_cast<std::uint32_t>(mesh->vertices.size());
            for(int k=0;k<5;++k) {
                const float s=(k-2)*.5f;
                const float x=(k==0||k==4?.84f*s:s*1.58f+.29f*(random()-.5f));
                const float cap=k==2?1.f:(k==1||k==3?.42f+.37f*random():0.f);
                const V p0=c+side*(width*x)+Y*(height*cap)+axis*((random()-.5f)*.135f*cap);
                const V col=shrub*(.145f+cap*(.39f+.26f*random()));
                vertex(p0,unit(side*s+Y*(.12f+cap)),{s,float(i)},leaves(col));
            }
            // Store the actual section offsets. Leaves and flowers are
            // inserted between sections and have their own index ranges.
            if(i) for(unsigned k=0;k<4;++k) {
                const auto a=previousRing+k,b=ring+k;
                mesh->indices.insert(mesh->indices.end(),{a,b,a+1,a+1,b,b+1});
            }
            previousRing=ring;
            if(!i) { lastTop=height;continue; }
            if(detail==0) {lastTop=height;continue;}
            const float mound=.5f*(height+lastTop);
            lastTop=height;
            const V center=bed+axis*((along-half/cuts)*.96f)+Y*.016f;
            const int count=detail>=2?7:2;
            const float phase=random()*XM_2PI;
            const float reach=std::min(width,1.46f*half/cuts);
            for(int j=0;j<count;++j) {
                const float a=phase+float(j)*2.39996f;
                const V radial=side*std::cos(a)+axis*std::sin(a);
                const V tangent=cross(Y,radial);
                const float vertical=.63f+.62f*random();
                const V arc=side*(.78f*width*std::cos(a))+axis*(reach*.86f*std::sin(a));
                const V root=center+arc*.24f+Y*(mound*.48f);
                const V mid=center+arc*.66f+Y*(mound*vertical);
                const V end=center+arc*(.86f+.36f*random())+Y*(mound*(vertical-.33f+.65f*random()));
                const float blade=(compact?.073f:.093f)*(.62f+.76f*random());
                const V tip=foliage[(j+i+2)%5]*(1.01f+.56f*random());
                lamina(root,mid+tangent*blade,end,mid-tangent*(.77f*blade)-Y*.039f,
                       shrub*.36f,tip*.65f,tip);
            }
            // Mass together three to five florets in one spray, alternating
            // with a quieter tuft. Tiny yellow centres catch the shop spill.
            if((i%2==0 && detail>=2) || (i%3==0 && detail==1)) {
                const V stemAxis=axis*std::cos(phase)+side*std::sin(phase);
                const V crossAxis=cross(Y,stemAxis);
                const V shoot=center+Y*(mound*1.13f+.097f);
                const V tie=center+Y*(mound*.64f);
                lamina(tie,tie+axis*.022f,shoot+axis*.011f,shoot-axis*.012f,
                       shrub*.42f,shrub,shrub*1.13f);
                const int cluster=detail==1?2:3+int(random()*2.99f);
                for(int j=0;j<cluster;++j) {
                    const float a=phase+j*2.39996f;
                    const float r=j==0?0.f:.099f+.047f*random();
                    const V head=shoot+(axis*std::cos(a)+side*std::sin(a))*r-
                                 Y*(j==0?0.f:.035f+.050f*random());
                    const float radius=(compact?.083f:.094f)*(.71f+.39f*random());
                    floret(head,stemAxis,crossAxis+Y*(random()-.5f),radius,
                           flower*(j%2?1.f:.74f)+V{.15f,.05f,.035f},random);
                }
            }
        }
        if(tree)gardenTree(bed,axis,width,key);
    }

#include "StationCourt.inl"

    // Raised cast buttons mark a change of direction on the tactile strip.
    // The peaked centre catches rain light at a different angle to the rim.
    void tactileButtons(V p,V along,V inward) {
        constexpr Material rim{{.55f,.261f,.034f},.34f,.19f,.16f,30};
        constexpr Material brass{{1,.68f,.11f},.23f,.19f,.34f,30};
        constexpr UV points[]={{-1,-1},{1,-1},{0,0},{-1,1},{1,1}};
        for(auto point:points) {
            const V c=p+along*(.176f*point.x)+inward*(.176f*point.y);
            const auto top=std::uint32_t(mesh->vertices.size());
            vertex(c+Y*.026f,Y,{.5f,.5f},brass);
            for(unsigned k=0;k<6;++k) {
                const float a=XM_2PI*k/6;
                const V d=along*std::cos(a)+inward*std::sin(a);
                vertex(c+d*.062f,unit(Y+d*.57f),{d.x,d.z},rim);
                mesh->indices.insert(mesh->indices.end(),{top,top+1+k,top+1+((k+1)%6)});
            }
        }
    }

    void sidewalks() {
        // Existing real geometry is the source of occupancy. Check only
        // ground-level triangles in a candidate's own block. This keeps
        // beds clear of stalls, street lamps, signals and bridge supports.
        struct Bounds {float left,right,back,front;};
        std::array<std::vector<Bounds>,33*30> occupied;
        auto bucket=[](int c,int r){return size_t(c+16+33*(r+15));};
        for(const auto& entry:batches) {
            const auto& g=entry.mesh;
            for(size_t i=0;i<g.indices.size();i+=3) {
                const V a=g.vertices[g.indices[i]].position;
                const V b=g.vertices[g.indices[i+1]].position;
                const V c=g.vertices[g.indices[i+2]].position;
                if(std::min({a.y,b.y,c.y})>8.41f || std::max({a.y,b.y,c.y})<4.654f)continue;
                Bounds q{std::min({a.x,b.x,c.x}),std::max({a.x,b.x,c.x}),
                         std::min({a.z,b.z,c.z}),std::max({a.z,b.z,c.z})};
                if(q.right-q.left>110 || q.front-q.back>110)continue;
                for(int row=std::max(-15,int(std::floor(q.back*.01f)));row<=14 && 100*row<=q.front;++row)
                    for(int col=std::max(-16,int(std::floor(q.left/91+.5f)));col<=16 && 91*col-45.5f<=q.right;++col)
                        occupied[bucket(col,row)].push_back(q);
            }
        }
        batch("Boulevard / pedestrian decks and flower beds");
        batches.back().backCull=false; // double-sided flower petals
        constexpr Material stripe{{.69f,.75f,.72f},.43f,.03f,.29f,30};
        constexpr Material ochre{{.95f,.49f,.046f},.46f,.02f,.24f,30};
        constexpr Material umber{{.42f,.196f,.028f},.47f,.04f,.21f,30};
        constexpr Material edge{{.26f,.38f,.51f},.39f,.21f,.18f,30};
        for(int col=-16;col<=16;++col) for(int row=-15;row<15;++row) {
            if(!col) continue;
            if(col==6 && row>=-6 && row<3)continue;
            const float x=91.f*col,z=100.f*row+50.f;
            const bool core=std::abs(col)<=10 && row>=-6 && row<=2;
            const bool market=row>=-5 && row<=0 &&
                (std::abs(col)<=2 || col==-8 || col==-9 || col==5 || col==7 ||
                ((row==-3 || row==-4) && std::abs(col)<=4));
            const unsigned address=unsigned(col+19)*5237u+unsigned(row+18)*349u;
            float w=39.2f,d=41.8f;
            V p{x,pavementY,z};
            // Fill the quay up to the railing, leaving the water open.
            if(std::abs(col)==1) {w+=4.1f;p.x-=4.1f*(col<0?-1.f:1.f);}
            if(col>=1 && col<=5 && row==-6) {d-=5.98f;p.z-=5.98f;}
            const int arcs=3;
            const int steps=4*(arcs+1);
            const float radius=core?3.48f:2.91f;
            std::array<V,16> border{},inner{};
            const float lip=core?.315f:.238f;
            const auto start=std::uint32_t(mesh->vertices.size());
            // Clockwise in XZ for a +Y top. Share the corner normals with
            // the sloped kerbstones, including each curved section.
            for(int i=0;i<steps;++i) {
                const int corner=i/(arcs+1);
                float theta=-XM_PIDIV2*(float(corner)+float(i%(arcs+1))/arcs);
                const V normal{std::cos(theta),0,std::sin(theta)};
                const V center=p+X*((corner==0 || corner==3?1.f:-1.f)*(w-radius))
                                  +Z*((corner<=1?-1.f:1.f)*(d-radius));
                border[i]=center+normal*radius;
                inner[i]=center+normal*(radius-lip);
                vertex(inner[i],Y,{inner[i].x,inner[i].z},deck);
            }
            for(unsigned i=2;i<unsigned(steps);++i)
                mesh->indices.insert(mesh->indices.end(),{start,start+i-1,start+i});
            const float rise=.064f;
            for(int i=0;i<steps;++i) {
                const int j=(i+1)%steps;
                const V a=border[i],b=border[j];
                const V topA=a+Y*rise,topB=b+Y*rise;
                const bool straight=i%(arcs+1)==arcs;
                face(a-Y*.118f,b-Y*.118f,topB,topA,pearl);
                face(topA,topB,inner[j],inner[i],straight?edge:((i&1)?stripe:ochre));
                if(!straight)continue;
                const V mid=(a+b)*.5f;
                const V t=unit(b-a), into=cross(Y,t);
                const float half=norm(b-a)*.5f;
                // Amber inlays and a double rib on the directional tiles.
                const V guide=mid+into*1.19f+Y*.018f;
                auto strip=[&](V pt,float l,float r,Material m) {plate(pt,t*l,into*(-r),m);};
                strip(guide,half-.83f,.184f,umber);
                if(core || address%3==0) {
                    for(float sign:{-1.f,1.f})
                        strip(guide+into*(sign*.081f)+Y*.008f,half-.93f,.032f,ochre);
                    strip(mid+into*.559f+Y*.012f,half-.71f,.067f,alloy);
                }
                for(float sign:{-1.f,1.f}) {
                    const V end=mid+t*(sign*(half-1.13f));
                    strip(end+into*1.19f+Y*.028f,.309f,.31f,ochre);
                    tactileButtons(end+into*1.19f+Y*.029f,t,into);
                    const V stud=end+into*.105f+Y*.053f;
                    strip(stud,.715f,.046f,neon(sign<0?gold:ice,1.71f));
                    if(!market)continue;
                    for(int k=0;k<4;++k)
                        strip(stud-t*(sign*(2.1f+k*1.54f)),.74f,.061f,k%2?stripe:ochre);
                }
            }
            auto& blocked=occupied[bucket(col,row)];
            auto freeSpace=[&](Bounds area) {
                for(const auto& other:blocked)
                    if(area.left<other.right && area.right>other.left &&
                       area.back<other.front && area.front>other.back)return false;
                return true;
            };
            auto plant=[&](V point,V axis,float length,float width,unsigned id,int detail,
                           bool orchard=false) {
                const float dx=(axis.x?length:width)+.032f,dz=(axis.z?length:width)+.032f;
                Bounds area{point.x-dx,point.x+dx,point.z-dz,point.z+dz};
                if(!freeSpace(area))return false;
                // Corner trees are the exception. Most are in the wider
                // mid-block patios, away from the shops and signal heads.
                const bool forecourt=market && width>.74f && std::remainder(point.z,100.f)>0;
                const bool candidate=orchard || (forecourt && ((id*2654435761u)>>28)<5);
                bool tree=false;
                if(candidate) {
                    constexpr float crown=1.65f;
                    const Bounds clearing{point.x-crown,point.x+crown,point.z-crown,point.z+crown};
                    if(freeSpace(clearing)) {
                        blocked.push_back(clearing);
                        tree=true;
                    }
                }
                if(orchard && !tree)return false;
                blocked.push_back(area);
                pocketGarden(point,axis,length,width,id,detail,tree);
                return true;
            };
            // A pair of corner plantings outside the ends of the pedestrian
            // paths. Their narrower side skirts the crossing signal.
            const int corners=market?4:2;
            for(int k=0;k<corners;++k) {
                const unsigned key=address+unsigned(k)*347u;
                const float a=(key&1)?1.f:-1.f,b=(key&2)?1.f:-1.f;
                const V corner=p+X*((w-2.8f)*a)+Z*((d-3.14f)*b);
                plant(corner,(key%3==0?X:Z),1.73f,.77f,key,market?2:1);
            }
            // The back edge of wide sidewalks doubles as a tree court.
            // Leave the outer pedestrian loop and cross-street walkways
            // uninterrupted, including the approaches to the canal bridge.
            const unsigned gardenId=(address*2654435761u)^(address>>7);
            auto walkingRoute=[&](int crossRow) {
                return std::abs(col)<=4 && (crossRow==-4 || crossRow==-3 ||
                                            crossRow==-1 || crossRow==1);
            };
            if(market || gardenId%6!=0) {
                const int sideIndex=(gardenId>>6)%4;
                for(int k=0;k<4;++k) {
                    const int site=(sideIndex+k)%4;
                    const float sign=site&1?1.f:-1.f;
                    const int crossRow=sign<0 ? row:row+1;
                    if(walkingRoute(crossRow)) continue;
                    const float offset=site<2?-1.f:1.f;
                    const V pad=p+X*(offset*(w-10.6f))+Z*(sign*(d-3.04f));
                    if(plant(pad,X,2.67f,.81f,gardenId+k,1,true))break;
                }
            }
            // Keep the north/south walking loops, traffic, stop bars and
            // radial trees clear. Try another side when a restaurant has
            // spread onto the terrace or a bridge already spans the block.
            for(int k=0;k<8;++k) {
                const int site=(int((gardenId>>17)%8)+k)%8;
                const float sign=site%2?1.f:-1.f;
                if(walkingRoute(sign<0?row:row+1))continue;
                const V pad=p+X*((float(site/2)-1.5f)*12.7f)+Z*(sign*(d-3.48f));
                const Bounds footprint{pad.x-3.61f,pad.x+3.61f,pad.z-1.34f,pad.z+1.34f};
                if(!freeSpace(footprint))continue;
                blocked.push_back(footprint);
                stationCourt({pad,X*(-sign),Z*sign},gardenId);
                // A slim herb bed beside the shelter, with a break between
                // the last seat and the planting for the step-free entrance.
                const float side=(gardenId&1u)?1.f:-1.f;
                if(!plant(pad+X*(side*6.07f),X,1.79f,.693f,gardenId+19,1))
                    plant(pad-X*(side*6.07f),X,1.79f,.693f,gardenId+29,1);
                break;
            }
            if(!market)continue;
            // Street-facing trams and the canal waterline leave a generous
            // planted band at the back of the quay lamps.
            if(std::abs(col)==1) {
                for(int k=-1;k<=1;++k) {
                    const V quay{col*46.17f,pavementY,z+float(k)*22.f};
                    plant(quay,Z,3.37f,.655f,address+unsigned(201+k*77),2);
                }
            }
            // The night bazaar bends east at -300. Its walkers stay 9.8 m
            // from the centre except for the old south arcade at x=273.
            // Place planters on the building side of the path, or in the
            // wider furniture strip there. Other candidates may be rejected
            // where kitchen seating and awnings occupy the same space.
            if((row==-4 || row==-3) && std::abs(col)<=4) {
                const float setback=(row==-4 && col==3)?9.24f:11.82f;
                for(int i=-1;i<=1;++i) {
                    const V crossing{x+float(i)*24.2f,pavementY,-300.f+(row==-4?-setback:setback)};
                    plant(crossing,X,2.9f,.50f,address*97+unsigned(i+5),2);
                }
            }
            // Narrow troughs sit in the furniture strip, away from walking
            // paths and between the lamp posts. Keep the tram quay clear.
            for(int dir:{-1,1}) {
                const float ax=x+45.5f*dir;
                if(std::abs(ax)<80)continue;
                const V origin{ax-6.736f*dir,pavementY,z};
                int count=0;
                for(int k=0;k<5 && count<2;++k) {
                    const float shift=float((int(address%5)+3*k)%5-2)*15.f;
                    if(plant(origin+Z*shift,Z,2.78f,.31f,address+unsigned(3+k*241),2))++count;
                }
            }
        }
    }
