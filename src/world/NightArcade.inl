    // Lanterns have different shades above and below the light source.
    void paperLamp(V hanger,float r,V dye) {
        const auto rim=neon(dye*.73f,1.34f);
        const auto silk=neon(dye,2.23f);
        const auto light=neon(V{1,.63f,.17f},1.89f);
        plate(hanger+Y*(r*1.69f),X*.038f,Y*(.72f*r),carbon);
        plate(hanger+Y*(r*1.69f),Z*.038f,Y*(.72f*r),carbon);
        V lo=Z*r;
        for(int k=1;k<=8;k++) {
            float a=float(k)*XM_PIDIV4;
            V hi=V{std::sin(a),0,std::cos(a)}*r;
            const V d=Y*(r*.58f);
            face(hanger+lo*.62f+d*1.82f,hanger+hi*.62f+d*1.82f,
                 hanger+hi+d,hanger+lo+d,rim);
            face(hanger+lo+d,hanger+hi+d,hanger+hi-d,hanger+lo-d,(k%4==0)?rim:silk);
            face(hanger+lo-d,hanger+hi-d,hanger+hi*.64f-d*1.82f,hanger+lo*.64f-d*1.82f,rim);
            lo=hi;
        }
        box(hanger-Y*(r*1.12f),{r*.37f,r*.15f,r*.37f},light);
        box(hanger-Y*(r*1.52f),{r*.13f,r*.38f,r*.13f},neon(coral,.85f));
    }

    // Second-floor izakayas, arcade entrances, karaoke signs and steel
    // galleries are made to the actual width and depth of this podium.
    void upperShops(const ShopFront& f,float half,float podium,int key,bool close,float walk) {
        const float limit=podium>0?podium-5.26f:15.f;
        const int style=(key/7)%5;
        const int tenant=(key*11+3)%16;
        const auto accent=shopHue(tenant);
        const V warm{1,.45f,.122f}, cream{1,.86f,.65f};
        const auto casing=(style==3 || style==1)?bronze:alloy;
        const auto stripe=neon(style==3?warm:accent,1.91f);
        const float ceiling=std::max(9.1f,limit);
        const float opening=6.93f;
        const int floors=std::clamp(int((ceiling-opening)/3.67f),1,4);
        const float part=(ceiling-opening)/floors;
        const int bays=std::clamp(int(half/4.7f),2,7);
        const float r=half/bays;
        auto panel=[&](float x,float y,float z,float w,float h,Material m,int pic=-1) {
            plate(f.at(x,y,z),f.u*w,Y*h,m,pic);
        };
        auto beamBox=[&](float x,float y,float z,float w,float h,float d,Material m) {
            block(f.at(x,y,z),f.u*w,Y*h,f.n*(-d),m);
        };
        if(podium>0) {
            panel(0,opening-.25f,.105f,half,.26f,casing);
            for(int k=0;k<floors;++k) {
                const float y=opening+part*(k+.5f);
                for(int j=0;j<bays;++j) {
                    int unit=key*73+k*11+j*71;
                    const float x=(2*j+1-bays)*r;
                    const V light=(unit%7<4)?cream:((unit%7<6)?ice:accent);
                    const float lamp=unit%9==0?.21f:(.71f+.101f*float((unit/7)%5));
                    const auto pane=Material{light,.19f,.28f,lamp,29};
                    panel(x,y,.14f,r-.16f,.46f*part,pane);
                    panel(x-r,y,.204f,.13f,.5f*part,casing);
                    if(!close) continue;
                    for(int t=-2;t<=2;t++)
                        panel(x+t*r*.33f,y,.214f,.052f,.453f*part,carbon);
                    panel(x,y+.24f*part,.22f,r-.21f,.054f,casing);
                    if(unit%4==0) {
                        panel(x,y,.29f,.65f*part,.40f*part,neon(cream,1.21f),16+unit%16);
                    } else if(unit%3==0) {
                        panel(x,y,.31f,.31f*part,.39f*part,neon(ice,1.22f),64+unit%16);
                    }
                }
                panel(0,y-.47f*part,.28f,half,.13f,casing);
                if(close || k==0)
                    panel(0,y-.46f*part,.31f,half,.043f,neon(k%2?warm:accent,1.15f));
                if(close && style!=0 && k%2==0) {
                    const float len=std::min(.84f,walk*.37f);
                    beamBox(0,y-.458f*part,len*.55f,half,.113f,len*.57f,casing);
                    panel(0,y-.458f*part+.99f,len*1.09f,half,.064f,casing);
                    for(int j=-bays;j<=bays;j++)
                        panel(j*r,y-.46f*part+.52f,len*1.09f,.055f,.50f,pearl);
                }
            }
            panel(0,ceiling,.23f,half,.105f,casing);
        }
        if(!close) return;
        const float eave=std::min(1.91f,walk*.9f);
        beamBox(0,6.87f,eave*.46f,half,.112f,eave*.53f,casing);
        panel(0,6.85f,eave+.045f,half,.085f,stripe);
        // Face the cross street with a double-sided projecting portrait sign.
        const float h=std::min(ceiling-opening,8.2f);
        const float d=std::min({1.52f,h*.33f,walk*.42f});
        for(int j=0;j<(bays+1)/2;++j) {
            const float x=(2*j+1)*half/float((bays+1)/2)-half+r*.52f;
            const float y=opening+.45f+h*.5f+float((j+key)%2)*.29f;
            const int index=(tenant+9*j+key/5+(key/23)*7+3*j*j)%16;
            const bool tall=(key+j)%2==0 && h>d*4;
            const int count=tall?2:1;
            const float hh=tall?d*1.38f:std::min(d*1.51f,h*.49f);
            const float mid=d+.69f;
            const auto logo=neon(shopHue(index),1.66f);
            beamBox(x,y,mid,.145f,hh*count+.15f,d+.15f,carbon);
            for(float s : {-1.f,1.f}) {
                beamBox(x,y+s*hh*count,mid*.5f,.09f,.071f,mid*.5f,bronze);
                for(int k=0;k<count;++k) {
                    plate(f.at(x+s*.159f,y+(2*k+1-count)*hh,mid),f.n*(-d*s),Y*(hh-.08f),
                        neon(cream,1.57f),(k?64:32)+(index+3*k)%16);
                }
                plate(f.at(x+s*.16f,y,mid+d+.09f),f.n*(s*.05f),Y*(hh*count),logo);
            }
            panel(x,y,mid+d+.17f,.13f,hh*count,logo);
        }
        if(style!=0 && walk>1.75f) {
            const float deep=std::min(walk-.17f,2.41f);
            const float length=half*.87f;
            const int n=std::clamp(int(length*.58f),5,15);
            const V lantern=(style==1 || style==3)?V{1,.062f,.011f}:warm;
            for(int j=0;j<n;++j) {
                const float t=(2*j+1-n)/float(n);
                const float y=6.1f-.53f*(1-t*t);
                paperLamp(f.at(t*length,y,deep),j%2?.318f:.387f,j%3?lantern:V{1,.55f,.15f});
            }
            beamBox(0,6.56f,deep,length,.033f,.035f,carbon);
            for(int k=-1;k<2;k++)
                beamBox(length*k,6.54f,deep*.5f,.03f,.03f,.5f*deep,alloy);
        }
    }

    // The diagonal corners leave a natural landmark at every intersection.
    void wrapCorners(V p,float w,float d,float podium,int address) {
        const float trim=.145f;
        for(float sx : {-1.f,1.f}) for(float sz : {-1.f,1.f}) {
            const V c=p+V{sx*(1-.5f*trim)*w,0,sz*(1-.5f*trim)*d};
            const V n=unit({sx*d,0,sz*w});
            const V u=cross(n,Y);
            const int code=(address+(sx>0?19:0)+(sz>0?7:0))%16;
            const float r=.5f*trim*std::sqrt(w*w+d*d);
            const auto trimMat=neon(shopHue(code),1.55f);
            auto panel=[&](float x,float y,float z,float ww,float hh,Material m,int pic=-1) {
                plate(c+u*x+Y*y+n*z,u*ww,Y*hh,m,pic);
            };
            for(float s:{1.f,-1.f}) {
                panel(s*(r-.11f),.5f*podium,.39f,.21f,.486f*podium,alloy);
                panel(s*(r-.11f),.5f*podium,.47f,.094f,.486f*podium,trimMat);
            }
            const float height=std::min(podium-5.35f,r*2.49f);
            panel(0,5.35f+height*.5f,.43f,r-.31f,height*.5f,carbon);
            panel(0,5.35f+height*.5f,.47f,r-.48f,height*.49f,neon(ice,1.48f),64+code);
            panel(0,4.37f,.44f,r-.18f,.77f,neon(ice,1.92f),16+(code+7)%16);
            panel(0,1.73f,.12f,r-.18f,1.65f,Material{ice,.13f,.05f,.74f,29});
            for(int k=-2;k<=2;++k) panel(.31f*k*r,1.73f,.15f,.073f,1.65f,bronze);
            block(c+Y*3.48f+n*.37f,u*r,Y*.115f,n*(-.49f),alloy);
            panel(0,3.41f,.88f,r,.055f,trimMat);
        }
    }
