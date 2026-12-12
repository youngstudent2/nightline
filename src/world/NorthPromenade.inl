    // The canal is capped north of the lighthouse. It used to have the
    // surface of a dock all the way to the sea, with no streets of its own.
    // This boulevard occupies the existing 86-metre cap. Four traffic lanes
    // flank a planted median, with two rows of covered markets beyond them.
    void meridianLights(V foot,int key,float side,float height,V tint) {
        V u=Z*(-side),front=X*(-side);
        const V cap=foot+Y*height;
        tier(foot,.32f,.32f,.62f,.18f,pearl);
        tier(foot+Y*.61f,.142f,.142f,height-.6f,.2f,alloy,.74f);
        for(float s:{-1.f,1.f}) {
            V end=cap+u*s*1.26f+front*.55f;
            beam(cap-Y*1.1f,end,.08f,.095f,bronze);
            beam(cap,end,.065f,.052f,alloy);
            V top=end-Y*.61f;
            beam(end,top,.033f,.033f,carbon);
            tier(top-Y*.37f,.42f,.42f,.72f,.12f,neon(s<0?tint:V{1,.46f,.15f},2.2f),1,12);
            for(int k:{-1,1}) {
                tier(top+Y*(k*.36f-.12f),.29f,.29f,.22f,.2f,carbon,1,12);
                tier(top+Y*(k*.36f-.032f),.44f,.44f,.049f,.1f,bronze,1,12);
            }
            for(int k=-1;k<=1;++k)
                tier(top+Y*(k*.18f),.43f,.43f,.031f,.18f,bronze,1,12);
        }
        beam(cap,cap+front*4.22f+Y*.58f,.082f,.15f,alloy);
        beam(cap+front*2.06f+Y*.19f,cap+front*4.2f+Y*.49f,.088f,.12f,neon(key%2?ice:gold,2.88f));
        plate(cap+front*.182f-Y*2.4f,u*.105f,Y*1.34f,neon(tint,2.5f));
    }

    // Enamel roofs on the high street. Each tile course follows a shallow
    // catenary with lifted corners. The turned ends are modelled all the way
    // around, so the roof reads correctly both at street level and in flight.
    void nightMarketRoof(V base,float half,int key,V edge) {
        const auto warm=neon({1.f,.273f,.048f},2.76f);
        const auto ivory=neon({1.f,.742f,.385f},2.44f);
        const auto line=neon(edge,2.29f);
        const Material russet{{.268f,.044f,.024f},.25f,.48f,0,0};
        const Material slate{{.039f,.083f,.127f},.21f,.62f,0,0};
        const bool deep=key%3==1;
        const int bays=half>10?20:12;
        const float rise=deep?3.07f:2.33f;
        for(float side:{-1.f,1.f}) {
            auto eave=[&](float u,float t) {
                float v=std::max(0.f,std::abs(u)*3.6f-2.6f);
                const float y=.24f+rise*(1-t)*(1-t)+.23f*t+.78f*t*t*v*v;
                return base+V{side*5.69f*t,y,(half*(.84f+.16f*t))*u};
            };
            for(int k=0;k<bays;++k) {
                const float l=-1+2.f*k/bays, r=-1+2.f*(k+1)/bays;
                for (int b=0;b<5;++b) {
                    const float a=.2f*b,t=.2f*(b+1);
                    const V p=eave(l,a),q=eave(r,a),i=eave(l,t),j=eave(r,t);
                    const Material skin=deep?slate:russet;
                    if(side>0) face(p,q,j,i,skin);
                    else face(q,p,i,j,skin);
                    beam(p+Y*.036f,i+Y*.036f,.065f,.063f,k%3?alloy:bronze);
                    if(k==bays-1) beam(q,j,.114f,.084f,bronze);
                    if(k==0 || k==bays-1) {
                        const V out=(k==0?p:q),tip=(k==0?i:j);
                        beam(out+Y*.113f,tip+Y*.113f,.082f,.062f,ivory);
                    }
                }
                const V a=eave(l,1),b=eave(r,1);
                beam(a,b,.152f,.125f,bronze);
                beam(a+X*(side*.16f),b+X*(side*.16f),.055f,.049f,line);
                const V splice=(a+b)*.5f;
                beam(splice,splice-X*(side*1.49f)-Y*1.23f,.095f,.105f,russet);
                if(k%2==0) {
                    const V c=splice-X*(side*.24f)-Y*(1.09f+.14f*(k%3));
                    beam(c+Y*.61f,splice,.038f,.041f,carbon);
                    const auto shade=(k+key)%3?warm:ivory;
                    tier(c-Y*.51f,.32f,.32f,.24f,.18f,shade,1.45f,10,true);
                    tier(c-Y*.27f,.464f,.464f,.55f,.18f,shade,1,10);
                    tier(c+Y*.28f,.464f,.464f,.23f,.18f,shade,.68f,10);
                    for(float sign:{-1.f,1.f}) {
                        tier(c+Y*(sign*.53f-.066f),.32f,.32f,.133f,.19f,carbon,1,10);
                        tier(c+Y*(sign*.242f-.023f),.48f,.48f,.046f,.16f,bronze,1,10);
                    }
                    beam(c-Y*.62f,c-Y*.97f,.052f,.052f,russet);
                }
            }
            // Gable end posts, a gold ridge finial and an inset light slot.
            const V top=base+Y*(rise+.305f)+Z*(side*half*.84f);
            beam(top,top+Z*side*.92f+Y*.306f,.113f,.141f,bronze);
            beam(top-Y*.1f,top-Y*rise,.093f,.097f,russet);
            for(int i=1;i<=4;++i) {
                float f=.164f*i;
                for(float s:{1.f,-1.f}) {
                    V beamTop=base+V{s*f*5.69f,.24f+rise*(1-f)*(1-f)+.23f*f+.78f*f*f,
                                    side*half*(.84f+.16f*f)};
                    beam(beamTop,beamTop-Y*(beamTop.y-base.y-.01f),.079f,.088f,i==1?warm:russet);
                }
            }
        }
        const V ridge=base+Y*(rise+.26f);
        box(ridge,{.204f,.173f,half*.84f},bronze);
        box(ridge+Y*.176f,{.085f,.053f,half*.84f},ivory);
        solid(base+Y*(rise*.46f),{3.12f,rise*.51f,half*.86f});
    }

    void northPavilion(int row,float side,float z,float len,int id) {
        const V p{side*32.15f,4.5f,z}, n=X*(-side), u=cross(n,Y);
        const V accent=signs[id%16], trim=accents[(id/2)%12];
        const float width=5.91f, h=9.48f+(id%3)*3.19f;
        const auto lit=neon(accent,2.19f);
        tier(p,width,len,h,.091f,carbon);
        solid(p+Y*(h*.5f),{width,h*.5f,len});
        tier(p+Y*5.29f,width+.13f,len+.12f,h-5.31f,.083f,glass[id%6]);
        tier(p+Y*5.18f,width+.18f,len+.16f,.186f,.083f,neon(trim,1.87f));
        // A double line of shops. Small alleys at the rear open on to the
        // service entrances of the existing towers, across the promenade.
        for(float f:{1.f,-1.f}) {
            ShopFront front{p+n*(f*width),u*f,n*f};
            int count=len>23?5:3;
            float step=(len-.62f)*2/count;
            for(int k=0;k<count;++k) {
                float x=(k-.5f*(count-1))*step;
                const bool eat=f>0 && (k==id%count || (count==5 && (id+2)%5==k));
                ShopFront shop{front.at(x,0),front.u,front.n};
                int tenant=eat ? (k+id)%4 : districtTenant(id+11*k+(f<0?51:0));
                if(!eat && f>0 && (tenant<4 || k%2)) tenant=4+((id+k*7)%12);
                shopBay(shop,step*.5f,tenant,(id+k*11)%67,f>0?4.1f:2.73f,true,eat);
                if(!eat && (k+id)%2==0) marketGuest(shop.at(0,.112f,2.29f),shop.u,trim,false);
                if(k%2==0 || h>12) {
                    const float y=h-1.83f;
                    plate(shop.at(0,y,.204f),shop.u*(step*.421f),Y*.912f,
                        neon({1,1,1},1.44f),16+(tenant+3)%16);
                    for(int a:{-1,1}) {
                        beam(shop.at(a*step*.43f,5.51f,.196f),shop.at(a*step*.43f,h,.196f),.082f,.087f,bronze);
                    }
                }
                // Sunshades run in short banks, staggered over the rail.
                if(h>14.f) for(int j=0;j<4;j++) {
                    auto a=shop.at(0,8.65f+j*.246f,.307f);
                    plate(a,shop.u*(step*.466f),shop.n*.196f-Y*.081f,j==2?lit:pearl);
                }
            }
            for(float y:{5.86f,h-3.66f,h-.3f}) {
                const V high=front.at(0,y,.24f);
                beam(high-front.u*(len-.9f),high+front.u*(len-.9f),.13f,.106f,y<h-1?alloy:lit);
            }
        }
        for(float s:{1.f,-1.f}) {
            const V wall=p+Z*(len*s);
            const V axis=X*(-s);
            V signCenter=wall+Y*5.28f+Z*(s*.123f);
            plate(signCenter,axis*4.8f,Y*4.66f,neon({1,1,1},1.83f),48+(id+(s<0?5:0))%16);
            for(int k:{-1,1}) {
                beam(signCenter+axis*(k*4.99f)-Y*4.92f,signCenter+axis*(k*4.99f)+Y*4.75f,.104f,.13f,lit);
            }
        }
        const V top=p+Y*h;
        tier(top,width+.68f,len+.4f,.44f,.087f,alloy);
        tier(top+Y*.46f,width+.22f,len+.1f,.18f,.1f,lit);
        // Rooftop restaurants with a lightning fin, stepped sun deck, and
        // lit horizontal louvres. No mass crosses the centre flyway.
        const int kind=id%4;
        const float wall=kind==0?8.66f:kind==2?3.55f:5.34f;
        V roofBay=top+Y*.63f+Z*(side*len*.28f);
        tier(roofBay,4.72f,len*.52f,wall,.181f,glass[(id+2)%6],.92f);
        solid(roofBay+Y*(wall*.5f),{4.56f,wall*.5f,len*.5f});
        for(int j=0;j<4;j++) {
            float y=wall-j*.42f;
            tier(roofBay+Y*y,5.06f-j*.1f,len*.55f,.123f,.16f,j==1?neon(trim,2.9f):bronze);
        }
        for(int j=0;j<6;++j) {
            V a=roofBay+Z*((j-2.5f)*len*.16f)+n*4.46f;
            beam(a,a+n*.70f+Y*(wall+.34f),.11f,.108f,pearl);
        }
        if(kind!=3) nightMarketRoof(roofBay+Y*(wall+.12f),len*.566f,id,trim);
        const V gazebo=top+Y*.63f-Z*(side*len*.55f);
        float r=3.1f;
        if(kind==1 || kind==2) {
            for(int j=0;j<8;j++) {
                float a=XM_PIDIV4*j;
                V edge=gazebo+V{std::cos(a)*r,0,std::sin(a)*r};
                beam(edge,edge+Y*4.05f,.096f,.096f,bronze);
                beam(edge+Y*4.05f,gazebo+Y*5.54f,.082f,.09f,neon(accent,1.66f));
            }
            tier(gazebo+Y*3.83f,3.76f,3.76f,.28f,.3f,neon(trim,1.8f),1,16);
            tier(gazebo+Y*4.11f,3.72f,3.72f,1.37f,.3f,bronze,.135f,16,true);
            for(int k=0;k<4;k++) {
                V seat=gazebo+V{std::sin(k*XM_PIDIV2)*1.71f,0,std::cos(k*XM_PIDIV2)*1.71f};
                marketGuest(seat,n,shopHue((k+id)%16),false);
            }
        } else {
            V c=gazebo+Y*5.58f;
            box(c,{.47f,5.58f,1.26f},alloy);
            box(c+n*.47f,{.13f,5.54f,.34f},lit);
            for(float k:{-1.f,1.f}) {
                auto a=c+Z*(k*1.39f);
                plate(a,X*(-k*3.2f),Y*5.62f,neon({1,1,1},2.14f),48+(id+row)%16);
                beam(a+n*3.28f-Y*5.58f,a+n*3.28f+Y*5.71f,.12f,.11f,neon(trim));
            }
            solid(c,{3.24f,5.66f,1.39f});
        }
        // Slender uprights, seasonal planters and a clear strip for walkers.
        for(int j=-1;j<=1;j++) {
            float t=j*len*.74f;
            auto base=V{side*17.37f,pavementY,z+t};
            pocketGarden(base,Z,3.45f,1.05f,id*2713+12+j,2,true);
            meridianLights(base+Z*4.25f,id+j,side,7.25f,accent);
        }
    }

    void lanternAlley() {
        // Map the existing built frontage along the back of the food halls.
        // Fit the little garden pockets only where there is a clear strip.
        std::array<std::array<bool,1000>,2> busy{};
        for(const auto& b:batches) {
            const auto& g=b.mesh;
            for(size_t i=0;i<g.indices.size();i+=3) {
                const V a=g.vertices[g.indices[i]].position;
                if(a.z<490 || std::abs(a.x)>100) continue;
                V h=g.vertices[g.indices[i+1]].position,j=g.vertices[g.indices[i+2]].position;
                if(std::min({a.y,h.y,j.y})>13.f || std::max({a.y,h.y,j.y})<4.69f) continue;
                float left=std::min({std::abs(a.x),std::abs(h.x),std::abs(j.x)});
                float right=std::max({std::abs(a.x),std::abs(h.x),std::abs(j.x)});
                if(left>50.8f || right<45.16f) continue;
                auto& side=busy[a.x>0];
                int lo=std::max(0,int(std::min({a.z,h.z,j.z}))-550);
                int hi=std::min(999,int(std::max({a.z,h.z,j.z}))-550);
                for(int k=lo;k<=hi;k++) side[k]=true;
            }
        }
        for(float s:{-1.f,1.f}) for(int row=6;row<=14;++row) {
            const float z=row*100.f+50;
            const int k=row*13+(s>0?3:5);
            const V tint=signs[k%16];
            auto& side=busy[s>0];
            for(int bay=-3;bay<=3;++bay) {
                const auto center=z+bay*10.31f;
                const int slot=int(center)-550;
                if(std::any_of(side.begin()+slot-5,side.begin()+slot+6,[](bool used){return used;})) continue;
                V bed{s*47.8f,pavementY,center};
                if((k+bay)%4!=0) {
                    pocketGarden(bed,Z,3.59f,1.29f,k*23+bay,2,true);
                    for(float sign:{-1.f,1.f}){
                        V seat=bed+X*(1.68f*sign);
                        box(seat+Y*.204f,{.27f,.204f,2.18f},alloy);
                        for(int j=-2;j<=2;++j)
                            box(seat+Y*.437f+X*(.115f*j),{.051f,.028f,2.22f},bronze);
                        if((k+bay)%3==0) marketGuest(seat+Y*.041f+X*(sign*.35f),X*sign,tint,false,true);
                    }
                } else {
                    // Rain canopy with two illuminated timetable boards.
                    V cap=bed+Y*3.24f;
                    for(int j:{-1,1}) {
                        V post=bed+Z*(j*3.23f);
                        box(post+Y*1.62f,{.096f,1.62f,.098f},bronze);
                        beam(post+Y*2.42f,cap+X*(j*1.44f)+Z*(j*3.23f),.091f,.069f,alloy);
                        plate(post+Z*(j*.105f)+Y*1.56f,X*(-j*.772f),Y*1.27f,neon(ice,1.78f),48+(k+row+j)%16);
                    }
                    box(cap,{1.53f,.131f,4.16f},carbon);
                    for(int j:{-1,1})
                        box(cap+X*(j*1.529f),{.05f,.047f,4.13f},neon(tint,2.65f));
                    for(int j=-1;j<=1;j++) marketGuest(bed+Z*(1.73f*j),X*s,shopHue((k+2*j)%16),false);
                }
            }
            // Projecting noren signs above the lane do not reach the towers.
            for(int j:{-1,1}) {
                V cap=V{s*38.09f,11.74f,z+j*21.5f};
                V end=cap+X*(s*3.45f);
                beam(cap-X*(s*.67f),end,.077f,.076f,bronze);
                for(float q:{-1.f,1.f}) {
                    V badge=end-X*(s*1.01f)-Y*1.35f;
                    plate(badge+Z*(q*.091f),X*(-q*.89f),Y*1.24f,neon({1,1,1},1.6f),48+(k+11*j)%16);
                    beam(badge+X*(q*.93f)-Y*1.25f,badge+X*(q*.93f)+Y*1.31f,.083f,.108f,neon(tint,1.77f));
                }
            }
        }
    }

    void northBoulevard() {
        batch("North star / lantern promenade");
        constexpr Material white{{.75f,.84f,.95f},.26f,.17f,.264f,30};
        constexpr Material amber{{.96f,.49f,.046f},.33f,.13f,.32f,30};
        for(int row=5;row<=14;++row) {
            const float z=100.f*row+50;
            const float d=row==5?31.9f:50.f;
            const float center=row==5?568.1f:z;
            plate({0,4.539f,center},X*16,Z*d,road);
            const V mid={0,4.57f,z};
            if(row>=6) {
                // Tie directly into the original cross streets on both banks.
                plate({0,4.551f,z-50},X*43.01f,Z*8.2f,road);
                for(float side:{-1.f,1.f}) {
                    for(int i=-8;i<=8;++i)
                        plate(mid+Z*(-50+side*10.4f)+X*(1.74f*i),X*.506f,Z*1.56f,white);
                    plate(mid+Z*(side*13.47f-50)+X*(8*side),X*7.8f,Z*.227f,white);
                    for(int j=-4;j<=4;++j)
                        plate(mid+X*(side*19.44f)+Z*(-50+1.74f*j),X*1.61f,Z*.49f,white);
                }
            }
            if(row==5) {
                for(float s:{-1.f,1.f}) {
                    plate({s*29,4.567f,561},X*13,Z*29,deck);
                    pocketGarden({s*7,4.55f,542},X,5.62f,1.35f,234+int(s),2,true);
                    northPavilion(row,s,560,16,27+int(s));
                }
                continue;
            }
            for(float s:{-1.f,1.f}) {
                V q=mid+X*(29.5f*s)+Y*(pavementY-mid.y);
                box(q-Y*.08f,{13.5f,.08f,41.8f},deck);
                for(float k:{-1.f,1.f}) {
                    box(q+Z*(k*41.65f),{13.48f,.05f,.15f},pearl);
                    plate(mid+X*(s*14.83f+k*.176f),X*.069f,Z*35.4f,amber);
                    plate(mid+X*(s*2.37f+k*.12f),X*.062f,Z*35.4f,amber);
                }
                box(q-X*(s*13.4f),{.114f,.059f,41.77f},pearl);
                plate(q-X*(s*10.35f)+Y*.031f,X*.221f,Z*41.5f,amber);
                for(int k=-4;k<=4;k++) {
                    const auto a=mid+Z*(k*8.54f);
                    plate(a+X*(s*8.44f),X*.103f,Z*2.54f,white);
                    plate(a+X*(s*15.78f),X*.078f,Z*3.92f,neon(k%2?ice:gold,1.51f));
                    if(k%3==0) {
                        for(float x:{5.53f,11.52f}) {
                            V h=a+X*(x*s);
                            for(float f:{-1.f,1.f}) {
                                V tip=h+Z*s;
                                plate(tip+X*(.422f*f)-Z*(.58f*s),X*.16f,Z*.581f+X*(-.422f*f),white);
                            }
                            plate(h-Z*(1.22f*s)+Y*.016f,X*.157f,Z*.91f,white);
                        }
                    }
                }
                int key=(row+7)*73+(s>0?51:22);
                if((row+int(s))%3==0 || (row==12 && s>0)) {
                    northPavilion(row,s,z+(s>0?-4:5),30.36f,key);
                } else for(float half:{-1.f,1.f})
                    northPavilion(row,s,z+half*19.56f,15.22f,key+(half<0?31:0));
                light(q+Y*6.88f-X*(s*10.5f),signs[key%16],26,69,Z*28,.84f,3);
            }
            for(int j=-2;j<3;j++) {
                V base=V{0,4.55f,z+14.49f*j};
                pocketGarden(base,Z,6.5f,1.7f,351+17*row+j,2,j%2==0);
                if(j%2!=0) meridianLights(base+Z*6.96f,17+row,j>0?1.f:-1.f,6.84f,gold);
            }
            if(row==7 || row==10 || row==13) {
                // Thin trussed gateways over the carriageways. There is a
                // completely open flight corridor above the upper light rail.
                V a={0,4.51f,z+32.35f};
                const V accent=row==13?pink:row==10?cyan:gold;
                for(float s:{-1.f,1.f}) {
                    V edge=a+X*(s*21.22f);
                    tier(edge,.82f,.82f,14.09f,.15f,alloy);
                    solid(edge+Y*7.04f,{.79f,7.04f,.8f});
                    for(float k:{-1.f,1.f}) {
                        beam(edge+Z*(k*.86f),edge+Z*(k*.86f)+Y*14.4f,.079f,.102f,neon(accent));
                        beam(edge+Y*8+Z*(k*.35f),edge-X*(s*6.33f)+Y*12.8f+Z*(k*.35f),.32f,.27f,bronze);
                        for(int j=0;j<7;++j) {
                            V left=a+X*(s*3*j)+Z*(k*.49f);
                            beam(left+Y*12.74f,left+Y*14.34f+X*(s*3),.085f,.084f,pearl);
                        }
                    }
                }
                solid(a+Y*13.56f,{22,.97f,.67f});
                for(float y:{12.63f,14.43f}) {
                    box(a+Y*y,{22.51f,.17f,.6f},alloy);
                    for(float k:{-1.f,1.f})
                        box(a+Y*y+Z*(k*.625f),{22.37f,.063f,.048f},neon(accent,2.5f));
                }
                for(float f:{-1.f,1.f}) {
                    auto o=a+Y*13.57f+Z*(.71f*f);
                    for(int j:{-1,0,1})
                        plate(o+X*(11.92f*j),X*(-f*4.46f),Y*1.56f,neon({1,1,1},1.64f),16+(j+row)%16);
                }
            }
        }
        lanternAlley();
    }
