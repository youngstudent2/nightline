#include "SignalPost.inl"

    // Reserve the ground footprints of the support bents before placing
    // street furniture. Several highway decks pass the grid at an angle.
    static bool signalClear(V base) {
        for(const auto& deckSpan:CitySpans) {
            if(deckSpan.a.y>=48)continue;
            const V span=deckSpan.b-deckSpan.a;
            const float length=norm(span);
            const int n=int(length/65);
            if(!n)continue;
            const V axis=span*(1.f/length);
            const V local=base-deckSpan.a;
            const float across=local.x*axis.z-local.z*axis.x;
            if(std::abs(across)>deckSpan.halfWidth*.38f+1.87f)continue;
            const float along=local.x*axis.x+local.z*axis.z;
            if(along<=0 || along>=length)continue;
            const float pitch=length/n;
            if(std::abs(std::remainder(along-.5f*pitch,pitch))<3.5f)return false;
        }
        return true;
    }

    // Concentric cast-iron access cover with a polished rain lip and a
    // recessed central strainer. Shared top rings keep the rim continuous.
    void utilityCover(V p,V right,V axis) {
        const auto first=std::uint32_t(mesh->vertices.size());
        constexpr unsigned teeth=12;
        vertex(p+Y*.005f,Y,{.5f,.5f},carbon);
        for(unsigned j=0;j<teeth;++j) {
            const float a=XM_2PI*j/teeth;
            const V d=right*std::cos(a)+axis*std::sin(a);
            vertex(p+d*.438f+Y*.005f,Y,{d.x*.438f,d.z*.438f},alloy);
            vertex(p+d*.513f+Y*.017f,unit(Y+d*.22f),{d.x*.513f,d.z*.513f},j%3?pearl:bronze);
            const auto u=first+1+j*2,v=first+1+((j+1)%teeth)*2;
            mesh->indices.insert(mesh->indices.end(),{first,v,u,u,v,u+1,u+1,v,v+1});
        }
        for(int k=-3;k<=3;++k) {
            const float x=k*.099f;
            plate(p+Y*.013f+right*x,right*.025f,axis*std::sqrt(.158f-x*x),carbon);
        }
    }

    void roadMarkings(V stop,V right,V axis,float width,unsigned key,bool busy,bool bay) {
        constexpr Material chalk{{.64f,.758f,.789f},.34f,.02f,.27f,30};
        constexpr Material ochre{{.93f,.53f,.089f},.38f,.05f,.26f,30};
        constexpr Material blue{{.074f,.336f,.524f},.36f,.03f,.19f,30};
        auto paint=[&](V p,float w,float h,Material m) {plate(p,right*w,axis*h,m);};
        // White thermoplastic with visibly coarser bars on the wide streets.
        const float gap=width*.25f;
        for(int k=-3;k<=3;++k)
            paint(stop+right*(k*gap),gap*.29f,1.48f,chalk);
        const V mid=stop+right*2.85f;
        paint(stop+right*(width*.455f)-axis*2.51f,width*.39f,.16f,chalk);
        // Two alternative manoeuvres share the same arrow shaft. A shallow
        // chevron marks a joining lane instead of duplicating the shaft.
        const V arrow=mid-axis*9.28f;
        const bool bend=(key>>9)%5==2;
        paint(arrow-axis*.59f,.154f,1.61f,chalk);
        if(bend) {
            paint(arrow+right*.514f+axis*1.17f,.68f,.136f,chalk);
            for(float s:{-1.f,1.f})
                plate(arrow+right*.861f+axis*(1.17f+s*.372f),right*.45f-axis*(s*.439f),axis*.152f,chalk);
        } else {
            for(float s:{-1.f,1.f})
                plate(arrow+axis*1.04f+right*(s*.421f),right*.144f,axis*1.072f-right*(s*.453f),chalk);
        }
        if(bay) {
            // Tapered bus stop hatch. The lead-in and the end of the bay
            // remain in the coloured shoulder inside the outer lane line.
            const V p=stop+right*(width-1.61f)-axis*21.5f;
            paint(p,.80f,6.51f,blue);
            for(int i=-2;i<=2;++i)
                plate(p+axis*(i*2.35f)+Y*.009f,right*.71f+axis*.684f,axis*.158f,ochre);
            for(float s:{-1.f,1.f})
                paint(p+axis*(s*6.591f),.842f,.069f,ochre);
        } else if((key&3u)==1u) {
            // Split hollow warning diamond on approaches to the crossing.
            const V p=mid-axis*22.64f;
            for(float s:{-1.f,1.f}) for(float t:{-1.f,1.f})
                plate(p+axis*(s*1.22f)+right*(t*.432f),right*.117f,axis*1.226f-right*(s*t*.432f),chalk);
        }
        const int n=busy?6:4;
        for(int i=0;i<n;++i) {
            const V p=stop-axis*(4.1f+float(i)*(busy?5.08f:8.17f))+right*(width-.65f);
            if(std::abs(p.z)>1535.66f)continue;
            paint(p+Y*.012f,.104f,.221f,neon((i%2?gold:ice)*(busy?.87f:.69f),1.4f));
        }
        if(busy || (key&7u)==3u) {
            const V drain=stop-axis*15.616f+right*(width-.287f);
            paint(drain,.218f,1.122f,carbon);
            for(int j=-4;j<=4;++j)paint(drain+axis*(j*.231f)+Y*.008f,.191f,.029f,pearl);
        }
        if((key>>6)%4==1)utilityCover(stop-axis*18.41f+right*1.12f,right,axis);
    }

    // Street centres and phase selection match Traffic.hlsli. Keep the
    // lighthouse forecourt, central canal and northern promenade separate.
    void crosswalks() {
        for(int col=-16;col<=15;++col)for(int row=-15;row<=15;++row) {
            if(col==-1 || col==0)continue;
            if((row==4 || row==5) && col>=1 && col<5)continue;
            const float x=(col+.5f)*91.f;
            const V junction{x,4.603f,100.f*row};
            const bool busy=(std::abs(x)<645 || col==-9) && row>=-6 && row<=2;
            const int district=col+16, crossRoad=row+15;
            const unsigned pattern=unsigned(district*397+crossRoad*71)*2654435761u;
            const bool transit=busy || (pattern>>28)%4==1;
            // Reflective keep-clear box at interchange nodes only. Slightly
            // offset the hatch where it crosses a parallel direction.
            if((pattern>>21)%7==2 && col!=-6 && !(col==5 && busy)) {
                constexpr Material paint{{.906f,.528f,.112f},.41f,.03f,.24f,30};
                for(float s:{-1.f,1.f}) {
                    plate(junction+X*(s*5.63f),X*.084f,Z*6.75f,paint);
                    plate(junction+Z*(s*6.75f),X*5.714f,Z*.084f,paint);
                    for(int k=-2;k<=2;++k) {
                        const float fraction=k*.334f;
                        const V center=junction+X*(5.63f*fraction)+Z*(6.75f*fraction*s);
                        const V across=(X*5.63f-Z*(s*6.75f))*(1-std::abs(fraction));
                        plate(center+Y*(.009f*s),across,Z*.079f,paint);
                    }
                }
            }
            for(int branch=0;branch<4;++branch) {
                const bool across=branch>=2;
                // The west avenue is carried on the flyover at this point.
                if(col==-6 && !across)continue;
                const float sign=branch%2==0 ? 1.f:-1.f;
                const V axis=(across?X:Z)*sign;
                const V right=cross(Y,axis);
                const float width=across?8.2f:6.3f;
                const V stop=junction-axis*(across?9.f:10.9f);
                const int route=across?40+crossRoad:1+district;
                const unsigned key=pattern^((branch+1u)*2246822519u);
                const bool bay=across && transit && (((pattern>>16)&3u)==1);
                roadMarkings(stop,right,axis,width,key,busy,bay);
                // The airport coaches take the wide radius around the
                // interchange columns (see StreetOffset on routes 19 and 63).
                const bool wide=(col==5 && branch==0 && row>=-4 && row<=1) ||
                                ((col==5 || col==6) && branch==2 && row==1);
                const V post=stop+right*(width+(wide?1.36f:.49f))-axis*1.78f;
                if(!signalClear(post))continue;
                const V shade=route%4==1 ? gold : route%4==2 ? V{.036f,.91f,.563f} :
                              route%4==3 ? V{1,.15f,.22f} : ice;
                const bool led=across && (busy || ((key>>22)%3!=0));
                trafficMast(post,right,axis,across,led,transit && (across || (pattern&3u)==0),
                            route,shade);
            }
        }
    }
