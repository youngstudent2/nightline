    // Cast-aluminium, timber and opal glass fittings. A continuous bent
    // sheet shares the long seams between its top, nose and lower return.
    void foldedTrim(const ShopFront& f,float half,float height,float out,Material finish) {
        const auto base=std::uint32_t(mesh->vertices.size());
        const V profile[] = {f.at(0,height),f.at(0,height,out),f.at(0,-height,out),f.at(0,-height)};
        const V ns[] = {Y,unit(Y+f.n),unit(f.n-Y),Y*-1.f};
        for(int k=0;k<4;++k) {
            const float y=k<2?out*k:out*(k-1)+2*height;
            vertex(profile[k]-f.u*half,ns[k],{0,y},finish);
            vertex(profile[k]+f.u*half,ns[k],{2*half,y},finish);
            if(!k)continue;
            const auto i=base+(k-1)*2;
            mesh->indices.insert(mesh->indices.end(),{i,i+1,i+2,i+1,i+3,i+2});
        }
    }

    // A pleated paper shade with a silk band and darker end rings. The
    // five horizontal rings share normals around the circumference.
    void silkShade(V where,float radius,V shade) {
        constexpr float widths[]={.48f,.91f,1.f,.91f,.48f};
        constexpr float heights[]={-1.29f,-.88f,0,.88f,1.29f};
        constexpr float glow[]={.13f,.85f,1.57f,.98f,.11f};
        constexpr unsigned sides=6;
        const auto first=std::uint32_t(mesh->vertices.size());
        for(unsigned j=0;j<sides;++j) {
            const float angle=XM_2PI*j/sides;
            const V dir=X*std::cos(angle)+Z*std::sin(angle);
            for(unsigned k=0;k<5;++k) {
                const auto dye=neon((shade+V{.16f,.079f,.025f})*glow[k]*(j%2?1.f:.82f),1.41f);
                vertex(where+(dir*widths[k]+Y*heights[k])*radius,unit(dir+Y*(heights[k]*.52f)),
                       {float(j),float(k)},dye);
                if(k==0)continue;
                auto a=first+5*j+k,b=first+5*((j+1)%sides)+k;
                mesh->indices.insert(mesh->indices.end(),{a-1,a,b,a-1,b,b-1});
            }
        }
    }

    // A projecting menu is legible along a street, including a fast pass
    // parallel to the shop windows. Keep the entire blade inside the canopy.
    void bladeMenu(const ShopFront& f,float out,int tenant,int design) {
        const float reach=out-.17f, half=.5f*reach;
        const bool stacked=design%3==1;
        const float height=half*(stacked?2.48f:1.44f);
        const V ink=shopHue(tenant);
        const auto glow=neon(ink*.83f,1.84f);
        const auto screen=neon(ice,1.77f);
        for(float s:{-1.f,1.f}) {
            const V u=f.n*(-s*half);
            const V p=f.at(.082f*s,0,.17f+half);
            if(stacked) {
                plate(p-Y*half, u, Y*(height-half), screen, 32+tenant);
                plate(p+Y*(height-half), u, Y*half, screen, 48+tenant);
            } else {
                plate(p,u,Y*height,screen,(design%2?64:32)+tenant);
            }
            plate(f.at(0,s*(height+.059f),out*.5f),f.u*.104f,f.n*(-s*.5f*out),bronze);
        }
        plate(f.at(0,0,out+.03f),f.u*.074f,Y*(height+.057f),glow);
    }

    void neighbourhoodStore(const ShopFront& f,float half,int tenant,int design,V light,float out,
                            V roof,V slope,float base,float name) {
        const V colour=shopHue(tenant);
        const Material frame=design%3==0?bronze:alloy;
        const Material rim=neon(light*.65f,1.45f);
        const float door=-half*.48f, counter=half*.12f, width=half*.282f;
        auto panel=[&](float x,float y,float z,float r,float h,Material m,int id=-1) {
            plate(f.at(x,y,z),f.u*r,Y*h,m,id);
        };
        // A deep cornice and a true shadow under the sign, rather than a
        // floating print. Alternate blinds, textile awnings and metal ribs.
        foldedTrim({f.at(0,base+name*.25f),f.u,f.n},name+.092f,name*.25f+.084f,.335f,frame);
        plate(roof-Y*.038f,f.u*(half-.05f),slope*-1.f,neon(light*.25f,1.27f));
        if(design%3==2) {
            for(int i=-2;i<=2;++i)
                plate(roof+f.u*(.39f*half*i)+Y*.021f,f.u*(.073f*half),slope,rim);
        } else {
            plate(roof-slope*.73f+Y*.021f,f.u*(half-.051f),slope*.071f,rim);
            const float seal=norm(slope)*.67f;
            plate(roof+Y*.026f,f.u*seal,unit(slope)*seal,neon(ice,1.46f),48+tenant);
        }
        for(float s:{-1.f,1.f}) {
            panel(door+s*half*.19f,1.55f,.164f,.069f,1.428f,frame);
            panel(door+s*.142f,1.31f,.186f,.026f,.31f,rim);
        }
        panel(door,3.017f,.176f,.19f*half,.066f,neon(colour,1.72f));
        if(design%4==0) {
            // Three indigo or vermilion noren panels with a central crest.
            for(int i=-1;i<=1;++i) {
                const V drape=Y*.50f-f.n*(.061f+.033f*i);
                plate(f.at(door+i*half*.126f,2.472f,.29f),f.u*(.059f*half),drape,
                      neon(colour*(i?.27f:.49f),1.22f));
            }
            panel(door,2.43f,.369f,.24f,.24f,neon(ice,1.45f),48+tenant);
        }
        foldedTrim({f.at(counter,.65f,.073f),f.u,f.n},width,.44f,.244f,frame);
        panel(counter,1.074f,.332f,width,.035f,rim);
        // The interior shader supplies a back bar and seating. At the open
        // counter itself use product silhouettes, a small menu or a pair of
        // pendant shades, all forward of the glazing.
        if(design%6==2 && out>1.f) {
            for(float s:{-1.f,1.f}) {
                const V q=f.at(counter+s*width*.54f,2.84f,out-.31f);
                silkShade(q,.238f,s<0?colour:light);
                plate(q+Y*.406f,f.u*.021f,Y*.136f,bronze);
            }
        } else if(design%3==0) {
            panel(counter+.32f*width,1.797f,.23f,.431f,.65f,neon(ice,1.65f),32+tenant);
            panel(counter-.49f*width,1.94f,.158f,.406f,.406f,neon(ice,1.41f),48+tenant);
        } else {
            for(int k=-2;k<=2;++k) {
                const float h=.288f+(k+design+2)%4*.062f;
                const V q=f.at(counter+k*width*.36f,1.09f+h,.205f);
                const auto stock=neon(shopHue((tenant+5*k+16)%16)*.42f,1.31f);
                plate(q,f.u*(width*.13f),Y*h,stock);
                plate(q+f.n*.016f,f.u*(width*.127f),Y*(h*.19f),rim);
            }
        }
        if(design%3!=0 && out>.87f)
            bladeMenu({f.at(-half+.41f,5.82f+(design%5)*.44f),f.u,f.n},out,tenant,design);
    }

    // Main street vending bays sit beyond the windows but short of the
    // walking line. A recessed payment slot and an angled retrieval tray
    // distinguish the drink machines from the rotating capsule displays.
    void marketShowcase(const ShopFront& f,float half,int tenant,int design,float walk) {
        if(walk<1.36f || half<3.5f)return;
        const auto enamel=neon(shopHue(tenant)*.32f,1.28f);
        const auto light=neon(V{1,.79f,.46f},1.46f);
        const float x=half*.38f;
        const ShopFront bay{f.at(x,.125f,.24f),f.u,f.n};
        auto front=[&](float u,float y,float z,float w,float h,Material m,int id=-1) {
            plate(bay.at(u,y,z),bay.u*w,Y*h,m,id);
        };
        if(design%3==0) {
            const float out=std::min(walk-.59f,1.41f);
            for(int k=-1;k<=1;++k) {
                const V q=bay.at(.675f*k,2.41f,out);
                silkShade(q,.258f,k?coral:gold);
                plate(q+Y*.549f,f.u*.023f,Y*.237f,bronze);
            }
            return;
        }
        block(bay.at(0,1.06f,.235f),bay.u*.692f,Y*1.06f,bay.n*-.235f,enamel);
        front(0,1.94f,.489f,.553f,.133f,light,16+tenant);
        front(0,1.225f,.492f,.624f,.496f,carbon);
        front(.414f,.589f,.492f,.136f,.065f,neon(mint,1.55f));
        front(0,.317f,.483f,.481f,.15f,carbon);
        plate(bay.at(0,.194f,.546f),bay.u*.48f,Y*.052f-bay.n*.084f,pearl);
        for(int j=0;j<2;++j) {
            float y=.78f+j*.46f;
            foldedTrim({bay.at(0,y,.49f),bay.u,bay.n},.602f,.03f,.06f,light);
            for(int i=-2;i<=2;++i) {
                const auto dye=neon(shopHue((design+i+2+j*5)%16)*.75f,1.56f);
                const V lo=bay.at(i*.229f,y+.031f,.529f);
                if(design%3==1) {
                    stallBand(lo,lo+Y*.29f,bay.u,.076f,.076f,.062f,.062f,dye,6,true);
                    front(i*.229f,y+.204f,.616f,.063f,.051f,light);
                } else {
                    stallBand(lo,lo+Y*.094f,bay.u,.022f,.022f,.095f,.095f,dye,6);
                    stallBand(lo+Y*.094f,lo+Y*.193f,bay.u,.095f,.095f,.018f,.018f,light,6,true);
                }
                front(i*.229f,y+.363f,.525f,.071f,.021f,pearl);
            }
        }
    }
