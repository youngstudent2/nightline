    // The masonry and the doors on either side of a junction share an
    // address. Coprime offsets break up the old columns of identical ads.
    static int districtTenant(int address) {
        constexpr int order[]={7,13,5,2,14,1,4,8,12,11,6,3,15,10,9,0};
        return order[address%16];
    }

    // A side street has several establishments under a shared steel canopy.
    // Each upstairs dining room is recessed behind an illuminated sill.
    void sideArcade(const ShopFront& f,float half,int count,int address,float walk,bool west) {
        const float bay=half/count;
        const float lip=std::min(.63f+.123f*(address%5),walk*.71f);
        const float width=half-.056f;
        const V lamp{1,.59f,.246f};
        const V dye=shopHue(districtTenant(address));
        const auto frame=address%2 ? bronze:alloy;
        auto front=[&](float x,float y,float z,float w,float h,Material m,int id=-1) {
            plate(f.at(x,y,z),f.u*w,Y*h,m,id);
        };
        foldedTrim({f.at(0,6.546f),f.u,f.n},width,.127f,lip,frame);
        front(0,6.555f,lip+.013f,width,.061f,neon(dye*.82f,1.7f));
        for(int j=0;j<count;++j) {
            const float x=(2*j+1-count)*bay;
            const int id=districtTenant(address+7*j);
            const int style=(address+j*17+address/29)%7;
            const float y=8.035f+.113f*float((j+address)%4);
            const V light=(address+j)%3==0?ice:lamp;
            front(x,y,.22f,bay-.12f,1.38f,Material{light,.17f,.13f,1.26f,29});
            front(x,y+1.43f,.29f,bay-.067f,.109f,frame);
            front(x-bay+.116f,4.73f,.412f,.103f,4.61f,frame);
            front(x-bay+.116f,4.69f,.423f,.038f,4.17f,neon(shopHue(id),1.43f));
            // The second floor alternates between dining galleries, cinemas
            // and enclosed clubs. Set back the big prints from the rail.
            const auto panel=neon(ice,1.54f);
            // Interleave the two tenancy lists. A second-floor lease cannot
            // repeat either adjacent ground-floor shop on the same frontage.
            const int next=districtTenant(address+7*j+3);
            if(style<=1) {
                const float halfSign=std::min(4.76f,bay*.74f);
                front(x,y,.332f,halfSign,halfSign*.25f,panel,16+next);
                for(float s:{-1.f,1.f})
                    front(x+s*bay*.852f,y,.325f,.061f,1.37f,bronze);
            } else if(style==2) {
                for(int k=-1;k<=1;++k) {
                    front(x+float(k)*2.07f,y,.362f,.844f,1.266f,panel,64+((next+7*k+16)%16));
                    front(x+float(k)*2.07f,y+1.315f,.384f,.839f,.036f,neon(ice*.79f,1.48f));
                }
            } else {
                for(int k=-1;k<=1;++k)
                    front(x+float(k)*bay*.5f,y,.317f,.055f,1.38f,frame);
                front(x,y-.818f,lip,bay-.18f,.069f,frame);
                if(style==4 || west)
                    front(x+bay*.53f,y+.127f,.357f,.694f,.694f,panel,48+next);
                for(float s:{-1.f,1.f})
                    front(x+s*bay*.947f,y-1.109f,lip,.059f,.339f,frame);
            }
            if(!west)continue;
            // A shallow fold in the cloth and a luminous underside.
            const float out=std::min(walk*.92f,(id==9 || id==10)?1.27f:1.77f);
            const int key=(address+j*59)%67;
            const float base=3.258f+.162f*(key%3);
            front(x,base-.154f,out+.009f,bay-.046f,.062f,neon(shopHue(id),1.98f));
            front(x,3.036f,.259f,bay-.147f,.044f,neon(lamp,1.48f));
        }
    }

    // Short returns join the diagonal storefront to both perpendicular walls.
    // The return starts past the last shop bay, clear of its swinging door.
    void arcadeReturn(V edge,V tip,V facing,float top,V light,bool detail) {
        V dir=unit(tip-edge);
        if(cross(Y,dir).x*facing.x+cross(Y,dir).z*facing.z<0) dir=dir*-1.f;
        const ShopFront f{(edge+tip)*.5f,dir,cross(Y,dir)};
        const float r=norm(tip-edge)*.5f;
        auto panel=[&](float x,float y,float z,float w,float h,Material m) {
            plate(f.at(x,y,z),dir*w,Y*h,m);
        };
        panel(0,top*.5f,0,r,top*.5f,carbon);
        panel(0,1.83f,.031f,r-.116f,1.58f,Material{light,.18f,.20f,1.33f,29});
        panel(0,3.56f,.128f,r,.087f,neon(light,1.46f));
        panel(0,5.05f,.032f,r-.083f,1.275f,Material{light,.18f,.20f,.93f,29});
        if(detail) {
            panel(0,(top+6.46f)*.5f,.03f,r-.124f,(top-6.46f)*.5f,Material{ice,.23f,.21f,.61f,29});
            for(int k=-1;k<=1;k++) panel(.52f*k*r,top*.5f,.092f,.054f,top*.5f,bronze);
        }
        panel(0,top-.14f,.083f,r,.066f,neon(light,1.41f));
        plate(f.at(0,top,-.57f),dir*r,f.n*(-.71f),alloy);
    }

    // Every corner shop has its own lintel, recessed entrance, upper
    // dining level and rain hood. Elliptical towers have a full vacant
    // 30-degree chord between the two existing street fronts.
    void dockCorners(int column,int row,V p,float w,float d,bool round,bool west) {
        constexpr float sin60=.866025404f;
        const float a=round?.5f:.883f, b=round?sin60:1.032f;
        const V warm{1,.57f,.241f}, cream{1,.812f,.441f};
        for(float sx:{-1.f,1.f}) for(float sz:{-1.f,1.f}) {
            const bool lane=west && ((column==-9 && sx>0) || (column==-8 && sx<0));
            const int address=(column+17)*37+(row+16)*23+(sx>0?3:0)+(sz>0?8:0);
            const int id=districtTenant(address);
            const V n=unit({sx*d,0,sz*w}),u=cross(n,Y);
            const V e=p+V{sx*a*w,0,sz*b*d},g=p+V{sx*b*w,0,sz*a*d};
            const ShopFront f{(e+g)*.5f,u,n};
            const float r=norm(g-e)*.5f;
            const V dye=shopHue(id);
            const V source=address%3==2?warm:address%3==0?ice:cream;
            const Material room{source,.15f,.18f,1.35f,29};
            const Material trim=neon(dye,1.87f);
            const Material casing=address%2?bronze:alloy;
            const float fascia=std::min(r-.18f,4.86f);
            const float upper=4.47f+.50f*fascia;
            const float poster=std::min(2.82f,r-.44f);
            const float height=upper+3.f*poster+.69f;
            const bool drawing=(lane && (round || address%3==1)) || address%13==3;
            auto front=[&](float x,float y,float z,float width,float h,Material m,int pic=-1) {
                plate(f.at(x,y,z),u*width,Y*h,m,pic);
            };
            if(!round) {
                // x/w + z/d = 1.915, just outside even a 10% corner cut.
                // The two returns close the shell on wider bevels.
                arcadeReturn(p+V{sx*.747f*w,0,sz*(d+.035f)},e,Z*sz,height,source,west);
                arcadeReturn(p+V{sx*(w+.035f),0,sz*.747f*d},g,X*sx,height,source,west);
            }
            front(0,height*.5f,.034f,r,height*.5f,carbon);
            plate(f.at(0,height,-1.13f),u*r,n*(-1.48f),casing);
            front(0,1.87f,.092f,r-.091f,1.72f,room);
            front(0,.251f,.152f,r-.09f,.123f,casing);
            front(0,1.598f,.124f,.884f,1.453f,glass[address%6]);
            front(0,1.595f,.233f,.042f,1.451f,casing);
            front(0,3.105f,.237f,1.013f,.105f,neon(cream,1.67f));
            for(float side:{-1.f,1.f}) {
                front(side*.968f,1.61f,.183f,.076f,1.497f,casing);
                front(side*(r-.105f),height*.5f,.195f,.109f,height*.5f,casing);
                front(side*(r-.109f),height*.5f,.222f,.062f,height*.5f-.228f,trim);
                front(side*.174f,1.27f,.25f,.033f,.319f,neon(cream,1.2f));
                if(r>3.91f && (west || address%3)) {
                    for(int t=1;t<=3;++t)
                        front(side*(1+.23f*t*(r-1)),1.85f,.178f,.074f,1.726f,casing);
                    const float h=side<0?.82f:1.23f;
                    front(side*(r-1.33f),1.827f,.204f,.82f,h,neon(ice,1.48f),(side<0?48:32)+id);
                }
            }
            // The canopy projects over the threshold. The double strip is
            // visible from the cockpit as well as underneath the awning.
            const float awning=lane?1.39f:west?1.06f:.791f+.141f*(address%4);
            const V slope=Y*.161f-n*(awning*.5f);
            const V roof=f.at(0,3.92f,.5f*awning);
            plate(roof,u*r,slope,neon(dye*.291f,1.23f));
            plate(roof-Y*.048f,u*r,slope*-1.f,neon(source*.24f,1.28f));
            front(0,3.676f,awning,r,.133f,casing);
            front(0,3.694f,awning+.023f,r,.052f,trim);
            front(0,4.217f+fascia*.25f,.297f,fascia,.25f*fascia,neon(ice,1.73f),16+id);
            front(0,upper-.074f,.332f,r,.102f,casing);
            front(0,height-.112f,.314f,r,.094f,trim);

            const float mid=upper+poster*1.5f+.2f;
            if(r>4.06f) {
                for(float side:{-1.f,1.f}) {
                    const float wing=(r-poster)*.5f;
                    for(int t=-1;t<=1;t++) {
                        const float y=mid+float(t)*poster;
                        front(side*(r-wing),y,.128f,wing-.16f,.469f*poster,room);
                        front(side*(r-wing),y-.494f*poster,.22f,wing-.1f,.041f,casing);
                    }
                }
            }
            // A hand-bent emblem fills selected corners on the restaurant
            // street. Other tenants use a vertical illustrated menu instead.
            if(drawing) {
                const float dial=std::min(r-.35f,1.234f*poster);
                neonDrawing({f.at(0,mid,.308f),u,n},dial,id,address);
                for(float side:{-1.f,1.f})
                    front(0,mid+side*poster*1.37f,.337f,poster*.85f,.064f,trim);
            } else {
                if(address%4==0) {
                    // A stack of individually let arcade floors.
                    for(int i=-1;i<=1;++i)
                        front(0,mid+i*poster,.308f,poster,.29f*poster,neon(ice,1.52f),
                              16+districtTenant(address+3+5*i));
                } else {
                    front(0,mid,.308f,poster,1.5f*poster,neon(ice,1.62f),(address%3?32:64)+id);
                }
            }
            if(!west) continue;
            for(int t=-3;t<=3;++t)
                plate(roof+u*(float(t)*r*.284f)+Y*.021f,u*(r*.051f),slope,neon(cream*.74f,1.16f));
            front(0,3.561f,awning+.022f,r,.037f,neon(warm,1.56f));
            if(!lane) continue;
            // Small lanterns hang from the canopy on either side of the
            // door. The geometric shades have independent upper and lower caps.
            for(float side:{-1.f,1.f}) {
                const float x=side*(r-.546f);
                paperLamp(f.at(x,3.041f,awning-.105f),.284f,side<0?coral:gold);
                front(x,3.488f,awning-.079f,.033f,.206f,bronze);
                front(side*(r-.343f),mid,.376f,.048f,1.52f*poster,neon(source,1.42f));
            }
        }
    }
