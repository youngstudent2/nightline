    // Service galleries and lighted conservatories. A bay has its own
    // shallow return, drip mouldings, a folded awning, brackets and a
    // circular shutter. They tuck beneath the existing perimeter rail.
    void crownBay(V c,V u,float w,float h,V tint,int kind,float depth) {
        const V n=cross(Y,u);
        auto at=[&](float x,float y,float z){return c+u*x+Y*y+n*z;};
        const Material metal=kind%2?bronze:alloy;
        const auto bulb=neon(tint*.56f+ice*.28f,1.72f);
        auto slab=[&](float x,float y,float z,float w0,float h0,float d0,Material m) {
            block(at(x,y,z),u*w0,Y*h0,n*(-d0),m);
        };
        slab(0,0,.19f-depth*.5f,w,h,.19f+depth*.5f,carbon);
        slab(0,-h,.58f,w+.1f,.085f,.59f,metal);
        slab(0,h,.572f,w+.1f,.079f,.57f,pearl);
        for(float s:{-1.f,1.f}) {
            slab(s*(w-.076f),0,.52f,.073f,h,.53f,metal);
            beam(at(s*w,-h,.24f),at(s*w,h*.24f,1.17f),.072f,.055f,alloy);
            slab(s*(w-.143f),h*.25f,.745f,.062f,h*.56f,.066f,pearl);
            slab(s*(w-.085f),-h*.42f,1.086f,.024f,h*.372f,.025f,bulb);
        }
        for(int i=0;i<5;i++) {
            auto v=at(0,h-.114f*i,.82f+.078f*i);
            beam(v-u*w,v+u*w,.036f,.094f,i==4?metal:alloy);
        }
        slab(0,-h+.21f,1.08f,w,.054f,.061f,alloy);
        slab(0,-h+.44f,1.08f,w,.041f,.046f,pearl);
        slab(0,-h+.09f,1.17f,w,.037f,.028f,bulb);
        // Inlaid fan and a perforated brass grille or a radial shop crest.
        const float r=std::min(h*.76f,w*.69f);
        auto radial=[&](int j,float size,float z) {
            float a=XM_2PI*(j%16)/16;
            return at(std::cos(a)*r*size,std::sin(a)*r*size,z);
        };
        for(int k=0;k<16;k++) {
            auto rim=[&](float a,float b,float x,float y,Material m) {
                face(radial(k,a,x),radial(k+1,a,x),radial(k+1,b,y),radial(k,b,y),m);
            };
            rim(1.015f,.923f,.414f,.594f,metal);
            rim(.923f,.872f,.594f,.593f,k%4==0?bulb:pearl);
            rim(.872f,.842f,.593f,.453f,carbon);
            rim(.221f,.113f,.554f,.614f,pearl);
            face(radial(k,.211f,.559f),radial(k+1,.211f,.572f),
                 radial(k+3,.82f,.492f),radial(k+2,.8f,.433f),k%3==0?metal:alloy);
        }
        slab(0,0,.496f,r*.14f,r*.143f,.065f,metal);
        if(kind%3==0) {
            for(int j=0;j<7;j++)
                slab(0,(j-3)*r*.237f,.675f,w*.886f,.027f,.039f,alloy);
        } else {
            for(float side:{-1.f,1.f}) for(int k=0;k<4;k++) {
                float x=side*(r*1.07f+(.774f*w-r)*k*.252f);
                slab(x,0,.44f,.025f,.68f*h,.068f,k==1?metal:alloy);
            }
        }
    }
    void crownGallery(V top,float w,float d,float span,int sides,int col,int row,V tint) {
        const int bank=std::abs(col);
        const bool inner=bank<=10 && row>=-7 && row<=4;
        const bool canal=bank==1 && row>=-7 && row<2;
        const bool terminal=((col==-8 || col==-9 || col==7 || bank==2 || col==5) && row>=-5 && row<=0)
                       || (bank==3 && (row==-3 || row==0));
        // The central towers use several stepped service floors, with
        // their most prominent sides overlooking the two main waterways.
        const int decks=canal?(row==-3 || row==-4?6:4):terminal?(bank<=3?4:3):1;
        const int bays=canal || terminal ? 6:inner?4:1;
        const int id=(col+22)*73+(row+19)*53;
        const float gap=std::min(4.7f,(span-3.2f)/decks);
        const float height=std::min(1.74f,.399f*gap);
        for(int axis=0;axis<4;++axis) {
            const V u=axis==0?X:axis==1?Z:axis==2?X*(-1):Z*(-1);
            const V front=cross(Y,u);
            const float extent=axis%2?w:d;
            const float half=axis%2?d:w;
            const float step=half*(sides==8?1.29f:1.21f)/bays;
            for(int level=0;level<decks;++level) {
                const auto base=top-Y*(2.37f+height+gap*level);
                for(int j=0;j<bays;j++) {
                    float x=step*(j+.5f-bays*.5f);
                    float width=std::min(3.48f,step*.456f);
                    // Rotate each module tangent to the round upper floor.
                    float a=sides==8?0:std::asin(x/half);
                    V n=unit(front*(std::cos(a)/extent)+u*(std::sin(a)/half));
                    V side=cross(n,Y);
                    V v=base+front*(extent*std::cos(a))+u*x;
                    crownBay(v,side,width,height,level%2?tint:accents[(axis+id)%12],
                             id+j+axis+level,sides==8?.096f:.93f);
                }
            }
        }
    }
    void meridianGallery(V root) {
        // Four bands of glass and brass skyboxes looking over the canal.
        for(int band=0;band<4;band++) {
            int count=band==3?72:36;
            const float radius=band==3?72.4f:34.f-(band*1.83f);
            const float h=band==3?166.f:27.2f+48.f*band;
            for(int j=0;j<count;j++) {
                const float a=XM_2PI*(j+.5f)/count;
                const V n{std::cos(a),0,std::sin(a)},u=cross(n,Y);
                if(band!=3 && std::abs(n.z)<.769f) continue;
                const V c=root+Y*h+n*radius;
                crownBay(c,u,band==3?2.92f:2.21f,1.54f,band==3?ice:gold,j+band,1.56f);
            }
        }
        // The marker has a north face too. Brass fins follow the taper
        // and sweep around the lookout instead of ending at a blank wall.
        for(float side:{-1.f,1.f}) {
            V bay=root+X*(side*42);
            for(float s:{-1.f,1.f}) {
                V a=bay+V{s*13,0,47.9f},b=bay+V{s*9,217,35.1f},c=bay+V{s*4,292,19.1f};
                beam(a,b,.98f,1.24f,bronze); beam(b,c,.94f,1.18f,pearl);
                beam(a+Z*1.3f,b+Z*1.3f,.25f,.26f,neon(ice,2.33f));
                beam(b+Z*1.3f,c+Z*1.3f,.23f,.26f,neon(gold,2.36f));
            }
            for(int j=0;j<11;j++) {
                const float h=15.46f*j+8.22f;
                const V deckEdge=bay+Y*h+Z*(48.15f-.0591f*h);
                block(deckEdge,X*(12-.014f*h),Y*1.03f,Z*1.08f,bronze);
                plate(deckEdge+Z*1.12f,X*(-10.f+.014f*h),Y*.32f,neon(j%3?gold:ice,2.52f));
            }
        }
    }
