    // Sky hotel. The lower arcade occupies the straight runs between the
    // chamfered corners. A gallery of booths runs above the porte-cochere.
    void hotelLobby(V p,float h,float side) {
        const V warm{1,.57f,.205f};
        for(int wall=0;wall<4;++wall) {
            const V n=(wall<2?Z:X)*(wall%2?-1.f:1.f);
            const V u=cross(n,Y);
            const float width=wall<2?26.38f:29.37f;
            const float bay=width/5;
            const V edge=p+n*(wall<2?39.04f:35.04f);
            const int key=wall*11+(side>0?37:8);
            for(int j=-2;j<=2;++j) {
                const V foot=edge+u*(2*j*bay);
                const ShopFront f{foot,u,n};
                ticketOffice(f,bay-.08f,key+j*3,warm);
                const auto light=(j+wall)%2?warm:ice;
                for(int k=0;k<3;++k) {
                    const V c=f.at(0,10.57f+k*6.66f,.109f);
                    plate(c,u*(bay-.17f),Y*2.68f,Material{light,.18f,.21f,1.21f,29});
                    foldedTrim({c-Y*2.73f,u,n},bay-.071f,.161f,.93f,bronze);
                    for(int post=-1;post<=1;++post)
                        plate(c+u*(post*bay*.57f)+n*.072f,u*.071f,Y*2.69f,alloy);
                    plate(c-Y*1.63f+n*.916f,u*(bay-.091f),Y*.065f,neon(warm,1.48f));
                }
                if(j%2==0) {
                    const V screen=f.at(0,44.81f,.237f);
                    block(screen,u*(bay-.048f),Y*8.29f,n*-.23f,carbon);
                    plate(screen+n*.26f,u*(bay-.39f),Y*((bay-.39f)*1.5f),neon(ice,1.74f),64+(key+j)%16);
                }
                if(j==0 && wall<2) {
                    marketGuest(f.at(2.15f,.118f,1.08f),u,warm,false);
                    marketGuest(f.at(-2.11f,.118f,1.03f),n,lilac,false);
                }
                for(float s:{-1.f,1.f}) {
                    const V lamp=f.at(s*(bay-1.f),6.02f,.928f);
                    silkShade(lamp,.365f,j?warm:coral);
                    beam(lamp+Y*.46f,lamp+Y*.91f,.035f,.035f,bronze);
                }
            }
            foldedTrim({edge+Y*7,u,n},width,.186f,1.63f,bronze);
            plate(edge+Y*7+n*1.653f,u*width,Y*.067f,neon(gold,1.89f));
            // Staggered suite balconies, leaving the crossing bridges free.
            if(wall>=2)continue;
            for(int k=0;k<9;++k) {
                const float y=82.f+k*(h-111.f)/8;
                const V sill=p+Y*y+n*27.06f+u*((k%2?1.f:-1.f)*5.87f);
                foldedTrim({sill,u,n},7.32f,.29f,1.14f,alloy);
                plate(sill+n*1.151f,u*7.28f,Y*.14f,neon(warm,1.59f));
                for(int t=-2;t<=2;++t) {
                    plate(sill+u*(t*2.88f)+Y*1.21f+n*1.09f,u*.071f,Y*.93f,bronze);
                    plate(sill+u*(t*2.88f)+Y*2.87f,u*1.37f,Y*2.51f,
                          Material{t==0?ice:warm,.14f,.18f,.93f,29});
                }
                plate(sill+n*1.12f+Y*2.11f,u*7.22f,Y*.083f,pearl);
            }
        }
    }

    // Structural ribs under each observation deck, a wraparound gallery
    // behind the windows and a graduated instrument dial along the rim.
    void orbitalGallery(V base,float r,int level) {
        constexpr int count=24;
        const auto direction=[](int i) {
            const float angle=XM_2PI*i/count;
            return X*std::cos(angle)+Z*std::sin(angle);
        };
        for(int i=0;i<count;++i) {
            const V a=direction(i),b=direction(i+1);
            const V u=unit(b-a),n=cross(Y,u);
            const V low=base+a*13.64f, high=base+Y*12.82f+a*r;
            beam(low,high,.31f,.41f,pearl);
            if(i%3==level)
                beam(low+a*.428f,high+a*.428f,.13f,.13f,neon(cyan,2.14f));
            const V rail=base+Y*13.22f+(a+b)*(.5f*r);
            const float half=norm(b-a)*r*.5f;
            const V slope=Y-n*(r*.12f/11);
            plate(rail+slope*3.85f+n*.166f,u*(half*.902f),slope*3.81f,
                  Material{i%4?V{1,.579f,.206f}:ice,.15f,.21f,1.22f,29});
            beam(rail-u*half,rail-u*(half*.91f)+slope*7.72f,.157f,.229f,bronze);
            for(int j=-1;j<=1;++j)
                plate(rail+u*(half*.48f*j)+slope*3.91f+n*.257f,u*.072f,slope*3.86f,carbon);
            const V dial=base+Y*21.68f+n*(r+2.38f);
            block(dial,u*(half*.941f),Y*1.17f,n*-.23f,alloy);
            for(int j=-2;j<=2;++j) {
                const bool major=!j && i%3==0;
                const float h=major?.93f:!j?.61f:.35f;
                plate(dial+n*.242f+u*(j*.368f*half)+Y*(.986f-h),
                      u*(major?.132f:.064f),Y*h,neon(major?gold:ice,1.87f));
            }
            const V top=base+Y*24.16f+a*(.884f*r);
            beam(top,base+Y*28.18f+a*(.682f*r),.161f,.227f,pearl);
            if(i%3==1) {
                const V lamp=base+Y*23.37f+n*(r+.42f);
                block(lamp,u*.692f,Y*.223f,n*-.527f,bronze);
                block(lamp+Y*.27f,u*.471f,Y*.16f,n*-.343f,neon(level?gold:coral,2.32f));
            }
        }
    }

    void observatoryPlaza(V p) {
        for(int k=0;k<16;++k) {
            const float t=k*XM_PI/8.f,q=t+XM_PI/8.f;
            const V a=X*std::cos(t)+Z*std::sin(t),b=X*std::cos(q)+Z*std::sin(q);
            const V u=unit(b-a),n=cross(Y,u);
            const V foot=p+(a+b)*17.f+n*.054f;
            ticketOffice({foot,u,n},6.38f,31+k*3,cyan);
            foldedTrim({foot+Y*6.65f,u,n},6.47f,.229f,1.148f,bronze);
            if(k%4==2)marketGuest(foot+Y*.121f+n*1.09f,u,ice,false);
            const V rib=p+a*34.21f;
            beam(rib+Y*6.75f-a*.51f,p+Y*118+a*25.28f,.231f,.383f,pearl);
            if(k%2==0) {
                const V slope=Y-n*.0735f;
                const V canvas=foot+slope*30;
                plate(canvas,u*5.47f,slope*8.21f,neon(ice,1.64f),64+(k+5)%16);
                for(float s:{-1.f,1.f})
                    plate(canvas+u*(s*5.61f),u*.072f,slope*8.26f,neon(lilac,2.29f));
            }
        }
        for(float y:{16.f,56.f,97.f,114.f}) {
            const float radius=34-8.84f*y/118;
            ring(p+Y*y,radius+.784f,1.31f,.871f,alloy,16);
            ring(p+Y*(y+.581f),radius+.856f,.24f,.269f,neon(cyan,1.81f),16);
        }
    }

    // Twin seawater stacks. Each service ring carries a maintenance rail
    // and a radial truss tied into the tapered pipe jacket.
    void stackGallery(V base,float h) {
        for(float t:{.16f,.52f,.72f}) {
            const V center=base+Y*(h*t+2.11f);
            const float r=16.2f-t*4.5f;
            ring(center,r+.53f,1.58f,.292f,carbon,16);
            for(int j=0;j<16;++j) {
                const float a=j*XM_PI/8,b=a+XM_PI/8;
                const V n=X*std::cos(a)+Z*std::sin(a),next=X*std::cos(b)+Z*std::sin(b);
                const V edge=center+n*(r+.33f);
                beam(edge,edge+Y*1.41f,.092f,.087f,bronze);
                for(float y:{.69f,1.38f})
                    beam(edge+Y*y,center+next*(r+.33f)+Y*y,.071f,.083f,
                         y>1 && j%4==0?neon(gold,1.89f):pearl);
                beam(edge-Y*2.19f,edge-n*1.29f-Y*5.37f,.173f,.193f,alloy);
            }
        }
        // Staggered blades within the lip of the condenser.
        const V mouth=base+Y*(h+.144f);
        tier(mouth,9.13f,9.13f,.23f,0,carbon,1,24);
        tier(mouth+Y*.22f,2.19f,2.19f,.57f,0,bronze,.71f,12);
        for(int j=0;j<16;++j) {
            const float t=j*XM_PI/8;
            const V n=X*std::cos(t)+Z*std::sin(t),u=cross(n,Y);
            const V a=mouth+n*2.04f+Y*.449f,b=mouth+n*8.91f+Y*.486f;
            face(a-u*.269f,a+u*.394f+Y*.211f,b+u*1.927f+Y*.297f,b-u*.31f,pearl);
            beam(b-u*.32f,b+u*1.928f+Y*.306f,.09f,.083f,neon(cyan,1.65f));
        }
    }

    // Louvered ventilation fans in the intermediate plant room. The rim
    // sits proud of the pitched blades and the protective cross-bars.
    void pumpIntake(V p,V u,V n) {
        const auto radial=[&](int i) {
            const float angle=XM_2PI*i/16;
            return u*std::cos(angle)+Y*std::sin(angle);
        };
        plate(p,u*5.15f,Y*5.15f,carbon);
        for(int i=0;i<16;++i) {
            const V a=radial(i),b=radial(i+1);
            const V front=p+n*.596f;
            face(front+a*5.07f,front+a*4.67f,front+b*4.67f,front+b*5.07f,
                 i%4?bronze:neon(gold,1.89f));
            face(p+a*5.07f,front+a*5.07f,front+b*5.07f,p+b*5.07f,alloy);
            const V tip=p+b*4.54f;
            face(p+a*.77f+n*.184f,p+b*.88f+n*.376f,tip+n*.421f,
                 p+(a*3.33f+b*1.21f)+n*.136f,i%2?pearl:alloy);
        }
        for(auto axis:{u,Y})beam(p-axis*4.73f+n*.49f,p+axis*4.73f+n*.49f,.089f,.096f,bronze);
        block(p+n*.273f,u*.781f,Y*.781f,n*-.347f,carbon);
        plate(p+n*.64f,(u+Y)*.356f,(Y-u)*.356f,neon(mint,1.47f));
    }

    void waterFrontage(V p) {
        for(int wall=0;wall<4;++wall) {
            const V n=(wall<2?X:Z)*(wall%2?-1.f:1.f),u=cross(n,Y);
            const V edge=p+n*(wall<2?37.035f:40.035f);
            for(int j=-2;j<=2;++j) {
                const V center=edge+u*(12.54f*j);
                if(j%2==0) {
                    ticketOffice({center,u,n},6.04f,41+wall*9+j,mint);
                } else {
                    // A recessed loading shutter between the public entrances.
                    plate(center+Y*3.89f,u*5.45f,Y*3.78f,carbon);
                    for(int slat=0;slat<11;++slat)
                        foldedTrim({center+Y*(.52f+slat*.622f),u,n},4.86f,.245f,.136f,alloy);
                    foldedTrim({center+Y*7.53f,u,n},5.02f,.163f,.701f,bronze);
                    plate(center+Y*7.511f+n*.722f,u*4.97f,Y*.083f,neon(gold,1.91f));
                    pumpIntake(center+Y*54.2f+n*.029f,u,n);
                    if(wall==0 && j==1) {
                        const V attendant=center+Y*.118f+n*.843f+u*2.18f;
                        marketGuest(attendant,u,gold,false);
                        tier(attendant+Y*1.683f,.139f,.138f,.106f,0,neon(gold*.67f,1.25f),.72f,10);
                    }
                }
                const V plateCenter=center+Y*19.92f;
                plate(plateCenter,u*5.678f,Y*9.37f,carbon);
                for(int k=-5;k<=5;++k)
                    foldedTrim({plateCenter+Y*(k*1.58f),u,n},5.35f,.123f,.416f,k%2?pearl:alloy);
                for(float s:{-1.f,1.f}) {
                    const V pipe=center+u*(s*5.79f)+n*.313f;
                    beam(pipe+Y*9,pipe+Y*98,.28f,.289f,bronze);
                    for(float y:{12.f,29.f,41.f,67.f,91.f})
                        block(pipe+Y*y,u*.392f,Y*.24f,n*-.393f,pearl);
                }
                if(j%2==0) {
                    plate(center+Y*54.2f,u*5.19f,Y*7.79f,neon(ice,1.61f),64+(j+wall*5+16)%16);
                    plate(center+Y*45.97f,u*5.26f,Y*.175f,neon(mint,1.92f));
                }
            }
        }
    }
