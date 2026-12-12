// Along the larger boulevards each block has its own public frontage. Build
// within the profile of its cornice so the route and window bays stay usable.
    void avenueFace(int column, int row, V base, float w, float d, float span,
                    int shape, bool canal, bool core, V tint) {
        const unsigned address=std::uint32_t(column+31)*389u+std::uint32_t(row+41)*827u;
        const int district=int((address/17+address*address/73)%7);
        const bool round=shape==2;
        const bool north=(address%3==2);
        const float districtRange=std::max(std::abs(base.x),std::abs(base.z));
        const bool busy=core || (districtRange<1240 && (column%4!=0 || row%3==0));
        const float height=(shape==0 || shape==3) && districtRange<=1050 ? span*.67f : span*.96f;
        if(height<27) return;
        // Large format prints live on a recessed subframe and face one
        // street only. No upper-floor plate is shared by adjoining lots.
        const V u=north?X*(-1):X;
        const V n=cross(Y,u);
        const float faceWidth=w*(round?.39f:.72f);
        const V front=base+n*(d+.36f);
        const V back=base-n*(d+.36f);
        const V amber{1,.53f,.16f};
        const V rose{1,.063f,.144f};
        const V color=address%3==0 ? amber : (address%3==1 ? tint : ice);
        const auto screen=[&](V center,V axis,float width,float h,int index) {
            const V normal=cross(Y,axis);
            plate(center,axis*(width+.42f),Y*(h+.52f),carbon);
            plate(center+normal*.115f,axis*width,Y*h,neon(ice,1.53f),index);
            plate(center+normal*.135f+Y*(h+.25f),axis*width,Y*.11f,neon(color,2.34f));
            plate(center+normal*.135f-Y*(h+.25f),axis*width,Y*.11f,neon(color,1.58f));
        };
        const int campaign=64+int((address*2654435761u>>22)&15u);
        if (height>42 && (address%5!=0 || busy)) {
            const float r=std::min(faceWidth*(round?.87f:.68f),height*.19f);
            const float y=std::min(height-r*1.36f,std::max(17.f+r,height*(.36f+.11f*float(address%4))));
            if(!round && district==2) {
                // Hotel and theatre marquees with twin portrait light boxes.
                for (float s:{-1.f,1.f}) {
                    screen(front+Y*y+u*(s*r*.60f),u,.54f*r,.81f*r,32+(int(address)+(s>0?7:0))%16);
                }
            } else if(district!=5 || round) {
                screen(front+Y*y,u,r,r*1.25f,campaign);
            }
        }
        if(!busy) return;
        if (district==0 || district==4) {
            // Open apartment galleries, bronze rails and corner-lit balconies.
            const float side=column<0 ? 1.f:-1.f;
            const V normal=X*side, right=Z*side;
            const V outer=base+normal*(w+.36f);
            const int levels=std::min(9,int((height-12)/9));
            for(int j=0;j<levels;++j) {
                const float width=d*(round?.37f:.71f);
                V sill=outer+Y*(10+8.4f*j);
                plate(sill,right*width,Y*.62f,j%3==0?bronze:alloy);
                plate(sill+Y*.64f+normal*.13f,right*width,Y*.095f,neon(j%3?amber:tint,1.37f));
                if(core || (j%3==1 && districtRange<750)) {
                    block(sill+normal*.46f,right*width,Y*.16f,normal*(-.52f),pearl);
                    plate(sill+normal*1.07f+Y*.92f,right*width,Y*.11f,bronze);
                    for(int k=-2;k<=2;++k)
                        plate(sill+normal*1.08f+right*(k*width*.46f)+Y*.54f,right*.072f,Y*.50f,carbon);
                }
            }
        } else if (district==1 || district==6) {
            // Rail terminals and data exchanges have structural diagonal ribs.
            const V a=back+Y*10.f;
            const int spans=std::clamp(int(height/43),1,5);
            const float pitch=(height-15)/spans;
            for(int j=0;j<spans;++j) {
                const float sign=j%2==0?-1.f:1.f;
                const V p0=a+u*(sign*faceWidth*.88f)+Y*(j*pitch);
                const V p1=a-u*(sign*faceWidth*.88f)+Y*((j+1)*pitch);
                const V across=unit(cross(n,p1-p0));
                const V mid=(p0+p1)*.5f;
                plate(mid,across*.95f,(p1-p0)*.50f,alloy);
                plate(mid-n*.04f,across*.16f,(p1-p0)*.49f,neon(color,1.67f));
            }
            for(float s:{-1.f,1.f})
                plate(back+u*(s*faceWidth*.92f)+Y*(height*.5f),u*(-.72f),Y*(height*.45f),pearl);
        } else if(district==5) {
            // Narrow lift banks with animated occupancy windows.
            for(int j=-1;j<=1;++j) {
                const V p=front+u*(faceWidth*.42f*j)+Y*(height*.53f);
                plate(p,u*(faceWidth*.146f),Y*(height*.439f),bronze);
                plate(p+n*.12f,u*.61f,Y*(height*.43f),neon(j==0?rose:tint,1.81f));
            }
        } else if (height>58) {
            const float width=faceWidth*(round?.93f:.77f);
            screen(back+Y*(height*.69f),u*(-1),width,width*.26f,16+(address%16));
            for (int j:{-1,1})
                plate(back+Y*(height*.46f)+u*(j*faceWidth*.90f),u*(-.37f),Y*(height*.35f),neon(color));
        }
        // Ad kiosks stacked along the most visible cross-street approaches.
        if(!round && (core || (column<0 && column>=-10 && row%2==0))) {
            const V normal=X*(column<0?1.f:-1.f);
            const V right=Z*(column<0?1.f:-1.f);
            const V side=base+normal*(w+.58f);
            const int count=std::clamp(int((height-14)/21),0,3);
            for(int j=0;j<count;++j) {
                const V p=side+right*(d*.63f)+Y*(17.f+21.f*j);
                screen(p,right,3.6f,5.4f,32+int((address+3*j)%16));
            }
            if(canal && height>46)
                screen(side+Y*9, right,d*.51f,d*.127f,16+int(address%16));
        }
    }

    void lampRows() {
        // Along the pedestrian edge, islands of warmer sodium light alternate
        // with cooler station lighting. Leave the crossings and lane centres open.
        batch("Lamp gantries / retail arcades");
        for(int i=-16;i<16;++i) {
            if(i==0 || i==-1) continue;
            const float x=91.f*(i+.5f);
            for(int j=-15;j<15;++j) {
                float z=100.f*j+50.f;
                const bool promenade=std::abs(i)<=2 || i==-9 || i==5;
                const int density=promenade?4:2;
                for(int k=0;k<density;++k) {
                    const float s=((j+3*k+i)&1)?1.f:-1.f;
                    // Keep exposed signal heads out of the west approach.
                    const float spacing=i==-9 && j==-5 ? 47.f:72.f;
                    const V p{x+6.8f*s,4.64f,z+spacing*((k+.5f)/density-.5f)};
                    const V shade=(i+j+k)%3?V{1,.61f,.23f}:V{.3f,.83f,1};
                    const V arm=X*(-2.4f*s);
                    const V cap=p+Y*6.26f+arm;
                    // Cast footing, ceramic insulator, split-truss support
                    // and three recessed LED cells instead of a floating quad.
                    tier(p-Y*.055f,.237f,.237f,.322f,.25f,alloy,.85f);
                    tier(p+Y*.261f,.195f,.195f,.089f,.25f,neon(shade,1.62f));
                    box(p+Y*2.99f,{.097f,3.08f,.097f},alloy);
                    beam(p+Y*5.5f,cap,.119f,.099f,alloy);
                    beam(p+Y*6.04f,cap+Y*.15f,.064f,.066f,bronze);
                    box(cap,{.78f,.124f,.30f},alloy);
                    for(int cell=-1;cell<=1;cell++)
                        box(cap-Y*.142f+X*(.48f*cell),{.218f,.046f,.254f},neon(shade,3.28f));
                    for(float q:{-1.f,1.f}) {
                        plate(cap+Z*(q*.314f),X*.701f,Y*.032f,neon(shade,1.83f));
                        plate(p+Y*1.14f+Z*(q*.102f),X*.052f,Y*.68f,neon(shade,1.21f));
                    }
                    if(promenade) {
                        const V facing=Z*(s>0?-1.f:1.f);
                        box(p+Y*3.48f+X*(s*.65f),{.605f,.911f,.072f},bronze);
                        for(float f:{1.f,-1.f})
                            plate(p+Y*3.48f+X*(s*.65f)+facing*(f*.08f),X*(s*f*.59f),Y*.88f,
                                  neon(ice,1.3f),32+((j+15+4*k+2*i+36)%16));
                    }
                }
            }
        }
    }
