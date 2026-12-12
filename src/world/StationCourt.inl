    // Transit shelter, street newsstand or an open seated terrace. All sit
    // inside a 7.2 by 2.6 metre reservation in the sidewalk occupancy grid.
    void stationCourt(const ShopFront& f,unsigned key) {
        const int style=int((key>>11)%5), tenant=districtTenant(int(key%729));
        const V hue=shopHue(tenant), warm{1,.614f,.236f};
        const auto stripe=neon(hue*.72f,1.74f);
        const auto panel=neon(ice,1.48f);
        const auto lit=neon(warm*.79f,1.43f);
        const auto finish=style%2?bronze:alloy;
        auto rect=[&](float x,float y,float z,float w,float h,Material mat,int id=-1) {
            plate(f.at(x,y,z),f.u*w,Y*h,mat,id);
        };
        auto unitBox=[&](float x,float y,float z,float w,float h,float d,Material mat) {
            block(f.at(x,y,z),f.u*w,Y*h,f.n*(-d),mat);
        };
        const float r=style==3?2.62f:3.36f;
        const bool open=style==4;
        const bool stand=style==2 || style==3;
        if(!open) {
            // Overlapping rolled roof and metal valance. A bright leading
            // edge and narrow underlighting remain visible in a wet street.
            const V center=f.at(0,3.024f,0);
            const V rise=Y+f.n*.107f;
            const V slope=Y*.107f-f.n;
            block(center,f.u*r,rise*.106f,slope*1.17f,finish);
            plate(center+rise*.118f,f.u*(r-.14f),slope*.98f,neon(hue*.18f,1.25f));
            plate(center-rise*.119f,f.u*(r-.35f),slope*-.16f,lit);
            rect(0,2.901f,1.187f,r,.059f,stripe);
            if(stand) {
                const auto sign=std::min(1.80f,r*.67f);
                rect(0,2.56f,1.201f,sign,.25f*sign,panel,16+tenant);
                plate(f.at(0,2.56f,1.182f),f.u*(-sign),Y*(.25f*sign),carbon);
            } else {
                // A split roof stripe and the circular route exchange mark.
                for(float s:{-1.f,1.f})
                    plate(center+rise*.129f+f.u*(s*r*.81f),f.u*.09f,slope*1.11f,lit);
                plate(center+rise*.132f,f.u*.684f,unit(slope)*.684f,panel,48+tenant);
            }
            for(float s:{-1.f,1.f}) {
                const float x=s*(r-.24f);
                unitBox(x,1.522f,-.79f,.085f,1.522f,.098f,finish);
                beam(f.at(x,1.99f,-.79f),f.at(x,2.882f,.09f),.061f,.079f,pearl);
                rect(x,1.38f,-.682f,.039f,1.205f,stripe);
            }
            const float adX=r-.367f;
            for(float s:{-1.f,1.f})
                plate(f.at(adX+.033f*s,1.431f,.144f),f.n*(-.773f*s),Y*1.16f,panel,
                      (s>0?32:64)+tenant);
            unitBox(adX,1.482f,.943f,.044f,1.482f,.042f,bronze);
            rect(adX,1.488f,1.001f,.048f,1.311f,stripe);
        }
        if(stand) {
            // News rack, parallel return counter, books grouped by edition.
            const float w=r-.57f;
            unitBox(0,.508f,.562f,w,.508f,.284f,finish);
            rect(0,.914f,.854f,w-.08f,.058f,lit);
            rect(0,.139f,.854f,w-.08f,.049f,stripe);
            rect(0,1.387f,-.818f,w,1.38f,Material{warm,.18f,.11f,1.74f,29});
            plate(f.at(0,1.39f,-.849f),f.u*(-w),Y*1.38f,carbon);
            for(int k=-2;k<=2;++k) {
                const int ad=(tenant+4*k+16)%16;
                const V slope=Y*.386f-f.n*.122f;
                const V p=f.at(k*.616f,1.415f,.563f);
                plate(p,f.u*.257f,slope,panel,(style==2?32:64)+ad);
                plate(p-f.n*.014f,f.u*-.257f,slope,alloy);
            }
            for(float s:{-1.f,1.f})
                silkShade(f.at(s*(w-.21f),2.317f,.778f),.253f,s>0?hue:warm);
        } else {
            const float w=open?2.27f:1.81f;
            const float a=open?0.f:-.59f;
            for(float s:{-1.f,1.f})
                unitBox(a+s*w*.79f,.20f,-.171f,.145f,.2f,.25f,alloy);
            unitBox(a,.426f,-.171f,w,.061f,.288f,bronze);
            rect(a,.408f,.129f,w,.027f,lit);
            for(int k=0;k<3;++k)
                plate(f.at(a,.494f,-.35f+k*.18f),f.u*(w-.06f),f.n*-.077f,
                      neon(V{.27f,.096f,.031f},1.24f));
            const V tilt=Y*.276f-f.n*.042f;
            plate(f.at(a,.814f,-.46f),f.u*w,tilt,finish);
            plate(f.at(a,.922f,-.463f),f.u*w,tilt*.12f,lit);
            if(!open) {
                // A route board facing both the waiting area and the shops.
                for(float s:{-1.f,1.f})
                    plate(f.at(1.967f,1.446f,-.646f+s*.037f),f.u*(s*.666f),Y,panel,
                          64+(tenant+3)%16);
                unitBox(1.967f,.225f,-.646f,.188f,.225f,.188f,alloy);
                rect(0,2.615f,-.655f,r-.32f,.062f,stripe);
            } else {
                // Twin lamp standards on the public bench.
                for(float s:{-1.f,1.f}) {
                    unitBox(s*2.77f,1.14f,0,.086f,1.14f,.086f,alloy);
                    silkShade(f.at(s*2.77f,2.617f,0),.288f,s<0?warm:hue);
                }
            }
        }
    }
