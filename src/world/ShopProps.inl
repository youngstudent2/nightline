    // Low-poly cross sections for knees, cuffs, pots and serving bowls.
    // The open ends let two profiles meet without internal coplanar caps.
    void stallBand(V from,V to,V across,float rx,float rz,float tx,float tz,
                   Material shade,int count=6,bool cap=false) {
        const V axis=unit(to-from);
        const V front=unit(cross(axis,across));
        across=cross(front,axis);
        const float bias=XM_PI/float(count);
        auto rim=[&](int k) {
            float a=XM_2PI*float(k)/count+bias;
            return V{std::cos(a),0,std::sin(a)};
        };
        auto pt=[&](V t,float a,float b) { return across*(a*t.x)+front*(b*t.z); };
        V previous=rim(0);
        for(int k=1;k<=count;k++) {
            const V next=rim(k%count);
            auto mat=shade;
            if(shade.tag==6) {
                const V direction=across*((previous.x+next.x)*.5f)+front*((previous.z+next.z)*.5f);
                // Occlusion at the back of a garment, broad key from the
                // side. Keep the silhouette legible against an emissive sign.
                mat.color=mat.color*(.755f+.22f*direction.x+.11f*direction.y-.173f*direction.z);
            }
            face(to+pt(next,tx,tz),to+pt(previous,tx,tz),from+pt(previous,rx,rz),
                 from+pt(next,rx,rz),mat);
            previous=next;
        }
        if(!cap) return;
        const auto start=static_cast<std::uint32_t>(mesh->vertices.size());
        for(int i=0;i<count;++i) {
            V edge=pt(rim(i),tx,tz);
            vertex(to+edge,axis,{edge.x,edge.z},shade);
        }
        for(unsigned i=2;i<unsigned(count);++i)
            mesh->indices.insert(mesh->indices.end(),{start,start+i-1,start+i});
    }

    // Hand-painted silhouettes in the display windows. Keep the contours
    // stepped and the labels recessed from the exterior mullions.
    void shopDisplay(const ShopFront& f,float half,int tenant,int variation,V lit) {
        const float mid=half*.118f, span=half*.30f;
        const bool vinyl=tenant==11, service=tenant==10 || tenant==9;
        const bool fruit=tenant==15 || tenant==12;
        auto panel=[&](float x,float y,float z,float w,float h,Material m) {
            plate(f.at(mid+x,y,z),f.u*w,Y*h,m);
        };
        auto coin=[&](float x,float y,float z,float radius,Material m,int count) {
            // The display faces the pavement. A fan is cheaper than a solid disk.
            auto start=static_cast<std::uint32_t>(mesh->vertices.size());
            for(int i=0;i<count;++i) {
                float a=float(i)*XM_2PI/count;
                float u=radius*std::cos(a),v=radius*std::sin(a);
                vertex(f.at(x+u+mid,y+v,z),f.n,{u,v},m);
            }
            for(unsigned i=2;i<unsigned(count);++i)
                mesh->indices.insert(mesh->indices.end(),{start,start+i,start+i-1});
        };
        const V colour=shopHue(tenant);
        panel(0,1.62f,.078f,span,1.19f,neon((lit+colour)*.035f,1.27f));
        const auto enamel=neon(lit*.56f,1.27f);
        if(service) {
            // Washer portholes with polished lips or tyres with cut spokes.
            for(int i=0;i<2;++i) for(int j=0;j<2;++j) {
                float x=(i-.5f)*span, y=1.01f+j*1.10f;
                const float r=std::min(.379f,span*.39f);
                panel(x,y+.096f,.121f,span*.462f,.512f,tenant==9?bronze:enamel);
                coin(x,y,.139f,r,carbon,10);
                coin(x,y,.142f,r*.69f,neon(ice*.26f,1.2f),8);
                coin(x,y,.148f,r*.52f,tenant==9?pearl:glass[3],7);
                if(tenant==9)
                    for(int k=0;k<3;++k) {
                        const float angle=float(k)*XM_PI/3;
                        const V d=f.u*std::cos(angle)+Y*std::sin(angle);
                        plate(f.at(mid+x,y,.153f+k*.001f),d*(r*.62f),cross(d,f.n)*.019f,carbon);
                    }
                panel(x+.18f,y+.484f,.146f,.101f,.034f,neon(mint,1.49f));
            }
        } else {
            const auto sheet=neon(V{1,.89f,.54f},1.28f);
            for(int i=0;i<3;++i) {
                const float y=.593f+i*.722f;
                panel(0,y,.164f,span,.039f,enamel);
                panel(0,y+.027f,.17f,span,.012f,neon(lit,1.73f));
                const int bays=vinyl?3:fruit?6:5;
                for(int j=0;j<bays;++j) {
                    int sku=variation+i*11+j*5;
                    float x=span*((2*j+1.f)/bays-1);
                    const float h=.35f+.062f*(sku%4);
                    const auto dye=neon(shopHue(sku%16)*.60f,1.25f);
                    if(vinyl) {
                        panel(x,y+.343f,.115f,.291f,.287f,dye);
                        coin(x+.03f,y+.347f,.138f,.239f,carbon,10);
                        coin(x+.03f,y+.347f,.145f,.083f,enamel,6);
                        panel(x-.188f,y+.094f,.149f,.068f,.027f,sheet);
                    } else if(fruit) {
                        panel(x,y+.20f,.121f,span*.144f,.154f,bronze);
                        coin(x,y+.387f,.125f,.162f,neon((j+i)%2?gold:coral,1.37f),7);
                        panel(x+.05f,y+.546f,.128f,.054f,.033f,neon(mint*.56f,1.26f));
                        panel(x,y+.19f,.139f,.093f,.044f,enamel);
                    } else {
                        // Mixed jars, cartons and bottles. Neck, cap and
                        // sleeve stay readable at oblique view angles.
                        bool jar=(sku%4==0 || tenant==8);
                        float w=span*(jar?.093f:.122f);
                        panel(x,y+.054f+h*.5f,.128f,w,h*.5f,dye);
                        panel(x,y+.084f+h,.139f,jar?w*.69f:w*.43f,.054f,jar?sheet:bronze);
                        panel(x,y+.06f+h*.62f,.141f,w*.94f,h*.175f,enamel);
                        if(i==1) panel(x,y-.052f,.172f,.072f,.035f,sheet);
                    }
                }
            }
        }
        // Thin glints on the outer pane rather than a second layer of wall.
        const auto edge=neon(ice*.31f,1.37f);
        for(float shift:{-.21f,-.113f,.64f}) {
            const V slant=Y*.36f+f.u*.143f;
            plate(f.at(mid+span*shift,2.37f,.188f),f.u*.011f,slant,edge);
        }
    }

    // Worktops share a footprint with a common prep area, pan and menu.
    // Each vendor has their own ready-to-serve dishes on the left.
    void stallDishes(const ShopFront& f,int tenant) {
        const auto rice=neon({.98f,.75f,.48f},1.26f);
        const auto roe=neon({1,.168f,.035f},1.44f);
        const auto sauce=neon({.36f,.086f,.021f},1.27f);
        const auto greens=neon({.076f,.42f,.083f},1.32f);
        const auto cane=neon({.50f,.206f,.054f},1.29f);
        const auto brine=neon({.05f,.301f,.376f},1.24f);
        auto pan=[&](float x,float y,float z,float rx,float rz,float h,Material m,float flare=1.f) {
            const V start=f.at(x,y,z);
            stallBand(start,start+Y*h,f.u,rx,rz,rx*flare,rz*flare,m,7,true);
        };
        auto strip=[&](float x,float y,float z,float w,float h,Material mat) {
            plate(f.at(x,y,z),f.u*w,Y*h,mat);
        };
        auto top=[&](float x,float y,float z,float w,float d,Material m) {
            plate(f.at(x,y,z),f.u*w,f.n*(-d),m);
        };
        // Round-bottom wok and a visible bank of heat below the bowl.
        const V fire=f.at(-1.498f,1.154f,2.28f);
        stallBand(fire,fire+Y*.071f,f.u,.156f,.156f,.212f,.212f,neon(gold,2.04f));
        stallBand(fire+Y*.071f,fire+Y*.219f,f.u,.146f,.146f,.297f,.297f,alloy,9,true);
        beam(fire-f.u*.26f+Y*.194f,fire-f.u*.50f+Y*.274f,.031f,.024f,bronze);
        pan(-1.498f,1.375f,2.28f,.238f,.238f,.009f,sauce);
        for(int i=0;i<4;i++) {
            float x=-1.623f+.082f*i;
            top(x,1.39f,2.30f+.06f*(i%2),.043f,.057f,i%2?greens:rice);
        }
        // Pepper sauce and an enamel cylinder of chopsticks.
        pan(-.689f,1.143f,2.47f,.074f,.074f,.237f,roe,.75f);
        pan(-.689f,1.381f,2.47f,.046f,.046f,.054f,rice);
        pan(-.432f,1.143f,2.42f,.097f,.097f,.203f,brine,1.16f);
        for(int i=-2;i<=2;i++)
            plate(f.at(-.432f+i*.031f,1.427f,2.42f),f.u*.009f,
                  Y*(.10f+.017f*(i%2))+f.u*(.014f*i),rice);

        const auto tray=[&](float x,float w,Material food) {
            block(f.at(x,1.204f,2.394f),f.u*w,Y*.058f,f.n*-.323f,carbon);
            top(x,1.267f,2.394f,w-.031f,.298f,food);
            strip(x,1.207f,2.725f,w*.857f,.011f,cane);
        };
        if(tenant==0) {
            // Ice bed with silver fish, forked tails, red crabs and claws.
            tray(-3.66f,.51f,neon(ice*.42f,1.27f));
            tray(-2.646f,.45f,greens);
            for(int i=0;i<3;++i) {
                const V p=f.at(-3.633f,1.335f,2.208f+.19f*i);
                auto silver=neon(i==1?ice*.55f:V{.55f,.65f,.71f},1.24f);
                stallBand(p-f.u*.272f,p+f.u*.189f,Y,.052f,.05f,.121f,.086f,silver,5);
                stallBand(p+f.u*.189f,p+f.u*.344f,Y,.121f,.086f,.046f,.046f,brine,5,true);
                for(float s:{-1.f,1.f})
                    plate(p-f.u*.328f+Y*(s*.04f),f.u*.063f-Y*(.042f*s),Y*.037f,brine);
                plate(p+f.u*.219f+Y*.066f+f.n*.067f,f.u*.019f,Y*.018f,carbon);
            }
            for(int j=0;j<2;j++) {
                float x=-2.84f+.389f*j;
                float z=2.42f-j*.151f;
                pan(x,1.272f,z,.16f,.129f,.098f,roe,.722f);
                for(float s:{-1.f,1.f}) {
                    for(int k=-1;k<=1;++k)
                        plate(f.at(x+s*.143f,1.313f,z+.064f*k),f.u*(s*.074f)-Y*.031f,
                              f.n*-.021f,roe);
                    pan(x+s*.112f,1.271f,z+.128f,.058f,.059f,.112f,roe,.651f);
                }
            }
        } else if(tenant==1) {
            tray(-3.18f,.963f,neon(coral*.47f,1.58f));
            for(int j=0;j<9;++j) {
                const float x=-3.964f+.201f*j;
                plate(f.at(x,1.317f,2.44f),f.u*.012f,f.n*-.387f,rice);
                for(int k=0;k<3;++k) {
                    const auto food=(j+k)%5==1?greens:((j+k)%2?roe:cane);
                    const V c=f.at(x,1.316f,2.195f+.163f*k);
                    stallBand(c-f.n*.071f,c+f.n*.071f,f.u,.083f,.079f,.076f,.071f,food,4,true);
                }
            }
        } else if(tenant==13) {
            tray(-3.18f,.963f,cane);
            for(int i=0;i<5;++i) for(int j=0;j<2;++j) {
                float x=-3.886f+i*.344f;
                float z=2.254f+j*.264f;
                if(i<2) {
                    pan(x,1.27f,z,.101f,.099f,.161f,carbon);
                    top(x,1.436f,z,.067f,.065f,rice);
                    top(x,1.439f,z,.041f,.038f,roe);
                } else {
                    pan(x,1.27f,z,.133f,.077f,.093f,rice,.911f);
                    top(x,1.368f,z,.149f,.081f,j?roe:neon(gold*.73f,1.45f));
                    strip(x,1.352f,z+.084f,.149f,.019f,j?roe:cane);
                    top(x,1.377f,z,.031f,.085f,carbon);
                }
            }
        } else if(tenant==7) {
            for(int j=0;j<3;j++) {
                const float x=-3.813f+j*.642f;
                float y=1.146f;
                for(int i=0;i<(j==1?3:2);++i) {
                    pan(x,y,2.353f,.284f,.284f,.127f,cane);
                    strip(x,y+.05f,2.634f,.134f,.016f,rice);
                    y+=.134f;
                }
                for(float s:{-1.f,1.f}) {
                    pan(x+s*.108f,y,2.379f,.103f,.097f,.116f,rice,.572f);
                    strip(x+s*.108f,y+.057f,2.463f,.017f,.046f,cane);
                }
            }
        } else {
            // Fish balls, beef noodles and the divided red hot pot each
            // have their own bowl sizes, garnishes and cooking implements.
            const int n=tenant==6?2:3;
            for(int i=0;i<n;i++) {
                const float x=-3.171f+(i-.5f*(n-1))*(n==2?.959f:.672f);
                const float r=n==2?.381f:.285f;
                const V p=f.at(x,1.145f,2.346f);
                pan(x,1.145f,2.346f,r*.65f,r*.65f,.232f,tenant==3?rice:bronze,1.48f);
                pan(x,1.378f,2.346f,r*.89f,r*.89f,.012f,tenant==6?roe:sauce);
                if(tenant==6) {
                    plate(p+Y*.252f,f.u*.023f,f.n*(-r*.89f),pearl);
                    for(float s:{-1.f,1.f}) strip(x+s*r,1.298f,2.35f,.081f,.038f,cane);
                }
                for(int k=0;k<4;k++) {
                    const V c=p+f.u*((k%2-.5f)*r*.83f)+f.n*((k/2-.5f)*r*.86f)+Y*.251f;
                    if(tenant==2)
                        stallBand(c,c+Y*.084f,f.u,.075f,.075f,.044f,.044f,rice,5,true);
                    else
                        plate(c+Y*.024f,f.u*.063f,f.n*-.06f+Y*.012f,k%2?greens:rice);
                }
                beam(p+Y*.25f+f.u*.153f,p+Y*.543f+f.u*.297f,.013f,.011f,cane);
            }
        }
    }
