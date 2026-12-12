// A torii carried on a taiko float. The open space between the two lintels
// frames a gilt chrysanthemum, and the big rear fan rises behind the roof.
// Front is local +Z. Two smaller drums and fans turn toward the canal banks.
void Matsuri::festival() const {
    const C lacquer=colorway==0 ? C{.816f,.046f,.009f} :
                    colorway==1 ? C{.834f,.019f,.045f} : C{.708f,.032f,.015f};
    const C shadow=colorway==0 ? wine:colorway==1 ? C{.19f,.008f,.062f}:C{.228f,.016f,.023f};
    const C rim=colorway==0?cyan:colorway==1?sakura:jade;
    const C leaf=colorway==0 ? C{.945f,.332f,.028f} :
                 colorway==1 ? C{.91f,.253f,.029f}: C{.86f,.394f,.037f};
    constexpr C brass{.486f,.154f,.022f}, bone{.98f,.65f,.326f}, charcoal{.009f,.009f,.026f};

    // A lacquered flower made from pointed, folded petals. Visible on the
    // plaque and the two sides of the fan pivots, even at street height.
    auto kiku=[&](V centre,V right,V up,V normal,float r,int count) {
        for(int i=0;i<count;++i) {
            float a=i*(XM_2PI/count);
            V d=right*std::cos(a)+up*std::sin(a);
            V t=up*std::cos(a)-right*std::sin(a);
            V heel=centre+d*(.11f*r),tip=centre+d*r;
            V ridge=centre+d*(.73f*r)+normal*(.083f*r);
            V edge=t*(r*1.55f/count);
            V left=centre+d*(.59f*r)+edge,rightEdge=centre+d*(.59f*r)-edge;
            V outer=centre+d*(.838f*r);
            face(heel,left,outer+edge*.72f,ridge,gold,.92f,Metal);
            face(heel,ridge,outer-edge*.72f,rightEdge,leaf,.46f,Metal);
            face(ridge,outer+edge*.72f,tip,outer-edge*.72f,pearl,.83f,Metal);
        }
        tile(centre+normal*(.07f*r),right*(r*.157f),up*(r*.157f),pearl,1.25f,Neon);
    };

    // Pleated gold leaf, satin inset and a contrasting chevron border. Each
    // section has a real ridge: a moving camera sees alternating lit facets.
    auto fan=[&](V base,V right,V up,V forward,float radius,int segments,bool mainFan) {
        float spread=mainFan?.906f:1.047f;
        auto point=[&](int i,float f,float h=0.f) {
            float a=spread*(2.f*i/segments-1.f);
            float fold=(i&1)?-.022f:.023f;
            return base+(right*std::sin(a)+up*std::cos(a)+forward*fold)*(radius*f)+forward*h;
        };
        for(int i=0;i<segments;++i) {
            const bool light=(i&1)==0;
            C cloth=light ? leaf:brass;
            auto segment=[&](float lowerA,float lowerB,float upperA,float upperB,C c,float e,Style surface) {
                face(point(i,lowerA),point(i+1,lowerB),point(i+1,upperB),point(i,upperA),c,e,surface);
            };
            auto stripe=[&](float a,float b,C c,float e,Style surface) {
                segment(a,a,b,b,c,e,surface);
            };
            stripe(.283f,.343f,ink,.03f,Metal);
            stripe(.343f,.391f,gold,.91f,Metal);
            stripe(.391f,.629f,light?lacquer:shadow,light?.35f:.22f,Brocade);
            stripe(.629f,.649f,pearl,1.13f,Neon);
            // The folded edge has a repeating, punched mountain silhouette.
            float a=light?.849f:.769f,b=light?.769f:.849f;
            segment(.649f,.649f,a,b,cloth,light?.91f:.58f,Brocade);
            segment(a,b,a+.026f,b+.026f,pearl,1.37f,Neon);
            segment(a+.026f,b+.026f,.928f,.928f,light?lacquer:shadow,.43f,Brocade);
            stripe(.928f,.969f,ink,.02f,Metal);
            // The pattern is laid along the pleats. Twin gilt arches are
            // visible on both sides, even from the back of the procession.
            auto textile=[&](float t,float width,float radiusAt,float depth) {
                float f=radiusAt+width;
                return point(i,f,depth)*(1-t)+point(i+1,f,depth)*t;
            };
            for(float side:{-1.f,1.f}) {
                auto shell=[&](int k,float h) {
                    float u=k*.2f;
                    return textile(u,h,.667f+.052f*std::sin(u*XM_PI),side*.027f);
                };
                for(int k=0;k<5;k++) {
                    face(shell(k,0),shell(k+1,0),shell(k+1,.01f),shell(k,.01f),leaf,.82f,Metal);
                    face(shell(k,-.008f),shell(k+1,-.008f),shell(k+1,0),shell(k,0),shadow,.24f,Metal);
                }
                // Small diamond punch in each lacquered top rail.
                face(textile(.5f,0,.933f,side*.017f),textile(.83f,0,.95f,side*.017f),
                     textile(.5f,0,.964f,side*.017f),textile(.17f,0,.95f,side*.017f),pearl,.96f,Metal);
            }
            stripe(.969f,1.f,gold,1.41f,Neon);
            face(point(i,1),point(i+1,1),point(i+1,1,-.14f),point(i,1,-.14f),brass,.26f);
        }
        for(int i=0;i<=segments;i+=2) {
            bool edge=i==0 || i==segments;
            rod(point(i,.012f),point(i,.997f),radius*(edge?.013f:.0054f),edge?ink:gold,edge?0.f:.63f,5);
            if(edge) rod(point(i,.09f,.085f),point(i,.978f,.085f),.045f,rim,1.47f,5);
            if(!edge && i%4==2) {
                V at=point(i,.523f,.074f);
                V d=XMVector3Normalize(point(i,.79f)-base);
                V t=XMVector3Normalize(XMVector3Cross(forward,d));
                // Pearlescent lozenge seated on a raised rib.
                face(at+d*(radius*.079f),at+t*(radius*.043f),at-d*(radius*.079f),
                     at-t*(radius*.043f),pearl,.93f,Metal);
            }
        }
        for(int j=1;j<segments;j+=2) {
            rod(point(j,.018f,-.031f),point(j,.986f,-.031f),radius*.0047f,brass,.41f,5);
            if(j%4!=1)continue;
            V centre=point(j,.514f,-.091f);
            // The reverse face carries the same flower as the tie beam.
            V ray=XMVector3Normalize(point(j,.77f)-base);
            V across=XMVector3Normalize(XMVector3Cross(forward,ray));
            kiku(centre,across,ray,-forward,.065f*radius,8);
        }
        rod(base-forward*.17f,base+forward*.21f,radius*.09f,ink,0,12);
        for(int i=0;i<6;++i) {
            auto disk=[&](int j) {
                float a=j*(XM_2PI/12);
                return base+forward*.213f+(right*std::cos(a)+up*std::sin(a))*(radius*.09f);
            };
            face(base+forward*.213f,disk(2*i),disk(2*i+1),disk(2*i+2),ink);
        }
        hoop(base+forward*.22f,right*(radius*.088f),up*(radius*.088f),.046f,gold,1.25f,14);
        kiku(base+forward*.247f,right,up,forward,radius*.081f,10);
        hoop(base-forward*.19f,right*(radius*.083f),up*(radius*.083f),.046f,gold,1.18f,12);
        kiku(base-forward*.238f,right,up,-forward,radius*.075f,10);
    };
    const V boss=v(0,5.34f,-5.014f);
    for(float s:{-1.f,1.f}) {
        rod(v(3.96f*s,.27f,-7.36f),boss,.26f,shadow,0,8);
        rod(v(2.87f*s,.28f,-2.18f),boss,.19f,brass,.22f,8);
        block(v(3.96f*s,.216f,-7.36f),.56f,.216f,.56f,ink);
    }
    fan(boss,X(),Y(),Z(),13.1f,32,true);
    // A vermilion fret beneath the large fan hides the plain timber braces.
    // Its woodwork repeats the hexagonal hemp-leaf motif of the side rails.
    for(float s:{-1.f,1.f}) {
        V base=v(4.06f*s,.35f,-7.55f),top=v(3.72f*s,3.16f,-7.47f);
        rod(base,top,.138f,shadow,.29f);
        rod(top,top-X(3.72f*s),.156f,lacquer,.54f);
        rod(base,base-X(4.06f*s),.166f,ink,0);
        rod(top,boss-Z(.61f),.15f,lacquer,.56f);
        for(int i=0;i<3;i++) {
            V hub=v(s*(.61f+1.24f*i),1.68f,-7.54f);
            for(int j=0;j<6;j++){
                auto spoke=[&](int k,float r){
                    float a=XM_2PI*k/6;
                    return hub+v(r*.617f*std::sin(a),r*1.31f*std::cos(a),0);
                };
                rod(spoke(j,1),spoke(j+1,1),.046f,gold,.62f);
                rod(hub,spoke(j,1),.035f,leaf,.51f);
                V middle=(spoke(j,.67f)+spoke(j+1,.67f))*.5f;
                face(hub-Z(.024f),spoke(j,.69f),middle-Z(.06f),spoke(j+1,.69f),
                     j%2?lacquer:shadow,.31f,Metal);
            }
            kiku(hub-Z(.11f),X(),Y(),Z(-1),.37f,8);
        }
    }
    for(float s:{-1.f,1.f}) {
        V pivot=v(6.57f*s,2.06f,-4.49f);
        block(v(6.57f*s,.43f,-4.49f),.605f,.43f,.975f,shadow);
        rod(pivot-Y(1.39f),pivot,.313f,brass,.27f,8);
        V n=XMVector3Normalize(v(s,-.132f,0));
        V up=XMVector3Normalize(v(.132f*s,1,0));
        fan(pivot,Z(-s),up,n,7.57f,24,false);
    }

    // The red posts lean inward. Black foot sleeves, brass collars, wedge
    // blocks on the tie beam and a raised cap separate the structural layers.
    constexpr float gateZ=.377f;
    auto post=[](float s,float h) {return v(s*(6.14f-.041f*h),h,gateZ);};
    for(float s:{-1.f,1.f}) {
        block(v(6.14f*s,.226f,gateZ),.956f,.226f,.999f,charcoal);
        block(v(6.14f*s,.476f,gateZ),.902f,.055f,.948f,leaf,.92f);
        rod(post(s,.48f),post(s,13.5f),.682f,lacquer,.436f,14);
        rod(post(s,.46f),post(s,2.19f),.784f,ink,0,14);
        for(float h:{.64f,1.65f,2.22f,9.975f,11.14f,12.73f}) {
            float r=h<2.3f?.839f:.765f;
            rod(post(s,h-.084f),post(s,h+.084f),r,brass,.18f,12);
            rod(post(s,h-.026f),post(s,h+.026f),r+.012f,gold,1.9f,12);
        }
        // Reflected LED in a vertical reveal, just inside the main posts.
        rod(post(s,2.35f)+v(-.396f*s,0,.554f),post(s,9.79f)+v(-.396f*s,0,.554f),.034f,pearl,1.2f,5);
        block(post(s,13.06f),1.02f,.276f,.95f,ink);
        block(post(s,13.308f),1.27f,.096f,1.041f,brass,.29f);
        block(post(s,10.571f),.81f,.475f,.821f,shadow,.185f);
        block(v(8.56f*s,10.561f,gateZ),.167f,.425f,.464f,ink);
        block(v(8.688f*s,10.561f,gateZ),.059f,.388f,.439f,gold,.94f);
        // Stepped brackets under the eaves, with pinned scrollwork.
        for(float z:{-1.f,1.f}) {
            V joint=post(s,12.72f)+Z(.727f*z);
            block(joint,.907f,.104f,.112f,leaf,.49f);
            block(joint+Y(.13f),.821f,.117f,.108f,lacquer,.32f);
            kiku(joint+Y(.06f)+Z(.156f*z),X(),Y(),Z(z),.287f,8);
            for(float dir:{-1.f,1.f}) {
                auto support=[&](int i,float h) {
                    float t=i/10.f;
                    return joint+v(dir*(.26f+t*1.31f),-.99f*(1-t)*(1-t)+h,.089f*z);
                };
                for(int i=0;i<10;i++) {
                    face(support(i,0),support(i+1,0),support(i+1,.156f),support(i,.156f),shadow,.47f);
                    rod(support(i,0),support(i+1,0),.049f,gold,.69f);
                }
            }
        }
        // Diagonal ties from the post to the rear of the deck.
        rod(v(6.14f*s,.44f,-2.312f),post(s,4.41f),.24f,shadow,.19f,8);
    }
    block(v(0,10.56f,gateZ),8.46f,.397f,.423f,lacquer,.393f);
    block(v(0,10.255f,gateZ),8.43f,.038f,.459f,gold,.94f);

    // Horizontally swept kasagi. The copper fascia, shadow line, black roof
    // and knife-edge gold trim rise together at the tips.
    auto roof=[](int i) {
        float t=i/21.f;
        return v(10.47f*t,13.37f+.27f*t*t+1.05f*t*t*t*t,gateZ);
    };
    for(int i=-21;i<21;++i) {
        V a=roof(i),b=roof(i+1);
        auto course=[&](float low,float high,float half,C dye,float glow) {
            for(float s:{-1.f,1.f}) {
                V lower=v(0,low,half*s),upper=v(0,high,half*s);
                face(a+lower,b+lower,b+upper,a+upper,dye,glow);
            }
        };
        course(0,.357f,.64f,lacquer,.42f);
        course(.357f,.489f,.76f,gold,1.15f);
        course(.489f,1.119f,1.005f,ink,.026f);
        course(1.119f,1.211f,1.026f,leaf,.63f);
        face(a-Z(.64f),b-Z(.64f),b+Z(.64f),a+Z(.64f),shadow,.132f);
        for(float s:{-1.f,1.f}) {
            V edge=Z(s*1.026f)+Y(1.21f),crown=Y(1.507f);
            face(a+edge,b+edge,b+crown,a+crown,navy,.06f);
            face(a+Y(.36f)+Z(.64f*s),b+Y(.36f)+Z(.64f*s),b+Y(.49f)+Z(s),a+Y(.49f)+Z(s),brass,.22f);
            rod(a+edge,b+edge,.045f,pearl,.873f,5);
            // Alternate half-round copper tiles and carved eave disks.
            V drip=a+edge;
            if((i&1)==0) {
                V axis=Z(s);
                rod(a+crown,drip,.073f,brass,.36f);
                V front=drip-Y(.297f);
                rod(front-axis*.093f,front+axis*.084f,.199f,shadow,.12f,8);
                kiku(front+axis*.093f,X(),Y(),axis,.168f,6);
            }
        }
    }
    for(int i:{-21,21}) {
        V p=roof(i);
        tile(p+Y(.85f),Z(1.028f),Y(.37f),gold,.75f);
        tile(p+Y(.236f),Z(.68f),Y(.245f),shadow,.24f);
        face(p+Y(1.21f)-Z(1.012f),p+Y(1.51f),p+Y(1.21f)+Z(1.012f),p+Y(1.206f),ink,.09f);
    }
    for(int k=-7;k<=7;k++) {
        if(std::abs(k)<=1)continue;
        V centre=v(k*1.06f,10.588f,gateZ+.462f);
        face(centre-X(.43f),centre+Y(.236f),centre+X(.43f),centre-Y(.236f),gold,.77f,Metal);
        centre+=Z(.021f);
        face(centre-X(.27f),centre+Y(.148f),centre+X(.27f),centre-Y(.148f),shadow,.31f,Metal);
    }
    const V plaque=v(0,12.1f,gateZ+.38f);
    block(plaque,1.074f,1.466f,.324f,brass,.54f);
    block(plaque+Z(.08f),.932f,1.312f,.278f,charcoal);
    kiku(plaque+Z(.379f),X(),Y(),Z(),.826f,12);
    for(float s:{-1.f,1.f})
        tile(plaque+Z(.376f)+Y(s*1.036f),X(.684f),Y(.034f),pearl,1.42f,Neon);

    // Braided rope under the tie beam. The paper shide are short enough
    // to leave the painted drum skin visible from the centre of the canal.
    auto cord=[](int i) {
        float t=i/8.f;
        return v(5.42f*t,9.47f+.52f*t*t,gateZ+.69f);
    };
    for(int i=-8;i<8;++i) {
        rod(cord(i),cord(i+1),.105f,(i&1)?leaf:bone,.467f,6);
        if(i%3==0) {
            V p=cord(i);
            for(int k=0;k<3;++k) {
                float side=k==1?-1.f:1.f;
                V q=p+v(.161f*side,-.209f,.04f);
                face(p-X(.093f),p+X(.093f),q+X(.093f),q-X(.093f),silk,.73f,Paper,Fringe);
                p=q;
            }
        }
    }

    // The three drums all have a bulged stave profile, brass tacks, rolled
    // black rims and a raised three-comma crest painted on the front skin.
    auto taiko=[&](V centre,V horizontal,float r,int segments,bool principal) {
        const V axis=XMVector3Normalize(horizontal+Y(principal?.151f:.21f));
        const V right=XMVector3Normalize(XMVector3Cross(Y(),axis));
        const V up=XMVector3Cross(axis,right);
        auto radial=[&](int i) {
            float a=(i%segments)*XM_2PI/segments;
            return right*std::cos(a)+up*std::sin(a);
        };
        auto at=[&](int i,float radius,float depth) {
            return centre+axis*(depth*r)+radial(i)*(radius*r);
        };
        for(int i=0;i<segments;++i) {
            auto band=[&](float r1,float z1,float r2,float z2,C dye,float glow,Style surface=Metal) {
                face(at(i,r1,z1),at(i+1,r1,z1),at(i+1,r2,z2),at(i,r2,z2),dye,glow,surface);
            };
            C wood=(i%8<2)?shadow:lacquer;
            for(float s:{1.f,-1.f}) {
                band(1.023f,0,1.006f,s*.286f,wood,.27f,Brocade);
                band(1.006f,s*.286f,.956f,s*.496f,wood,.21f,Brocade);
                band(.956f,s*.496f,.973f,s*.527f,gold,.94f);
                band(.973f,s*.527f,.946f,s*.624f,ink,.03f);
                band(.946f,s*.624f,.907f,s*.649f,leaf,.84f);
                band(.907f,s*.649f,.79f,s*.653f,bone,.61f);
                band(.79f,s*.653f,.747f,s*.656f,shadow,.29f);
                if((i&1)==0) {
                    V mid=centre+axis*(s*r*.656f);
                    face(mid,at(i,.747f,s*.656f),at(i+1,.747f,s*.656f),at(i+2,.747f,s*.656f),
                        s>0?silk:bone,s>0?.634f:.346f,Membrane);
                }
            }
            if((i&1)==0) {
                // Black leather washers with a domed brass stud on both
                // skins. Cross-laced hide straps follow the barrel bulge.
                V outer=radial(i),tangent=XMVector3Cross(axis,outer);
                for(float s:{1.f,-1.f}) {
                    V stud=at(i,.849f,s*.661f);
                    float h=r*(principal?.033f:.042f);
                    face(stud-outer*h,stud+tangent*h,stud+outer*h,stud-tangent*h,ink,.07f);
                    orb(stud+axis*(s*.21f*h),h*.65f,h*.65f,h*.65f,leaf,.74f,Metal,Fixed,6,3);
                    if(i%4==0) {
                        V clamp=at(i,.986f,s*.486f);
                        V elbow=at(i+1,1.022f,s*.27f);
                        V tail=at(i+2,1.038f,0);
                        rod(clamp,elbow,.047f,brass,.59f,5);
                        rod(elbow,tail,.047f,leaf,.67f,5);
                        rod(tail,at(i+3,1.022f,s*.27f),.047f,brass,.57f,5);
                        rod(at(i+3,1.022f,s*.27f),at(i+4,.986f,s*.486f),.047f,leaf,.67f,5);
                    }
                }
            }
        }
        V centreSkin=centre+axis*(r*.665f);
        for(int curl=0;curl<3;++curl) {
            auto point=[&](int j,float side) {
                float t=j/32.f;
                float a=curl*(XM_2PI/3)-.19f+1.922f*t;
                float w=.007f+.235f*std::sqrt(std::max(0.f,std::sin(t*XM_PI)))*(1.43f-1.39f*t);
                float radius=.408f+.211f*t+w*side;
                return centreSkin+(right*std::cos(a)+up*std::sin(a))*(radius*r);
            };
            for(int j=0;j<32;++j) {
                V a=point(j,-1),b=point(j,+1),c=point(j+1,+1),d=point(j+1,-1);
                face(a,b,c,d,principal?charcoal:shadow,.061f);
                if(principal) {
                    V f=axis*(r*.006f);
                    face(b+f,c+f,c+(d-c)*.13f+f,b+(a-b)*.13f+f,leaf,.387f);
                }
            }
        }
        kiku(centreSkin+axis*.031f,right,up,axis,r*.114f,6);
    };

    // Lacquered stepped dais, split timber cradles and diagonal braces.
    block(v(0,.244f,4.32f),4.07f,.244f,3.38f,ink);
    block(v(0,.531f,4.32f),3.96f,.057f,3.25f,gold,.918f);
    block(v(0,.838f,4.32f),3.77f,.258f,3.063f,shadow,.24f,Brocade);
    for(float s:{-1.f,1.f}) {
        block(v(1.494f*s,1.534f,4.32f),.29f,.48f,2.432f,charcoal);
        for(float t:{-1.f,1.f}) {
            rod(v(.57f*s,1.09f,4.32f+t*1.35f),v(2.96f*s,2.68f,4.32f+t*1.35f),.231f,brass,.18f,8);
            rod(v(2.36f*s,1.037f,4.32f+t*1.35f),v(2.96f*s,2.68f,4.32f+t*1.35f),.189f,ink,0,8);
        }
        float side=5.824f*s;
        block(v(side,.215f,5.98f),1.636f,.215f,1.79f,ink);
        block(v(side,.484f,5.98f),1.536f,.071f,1.73f,leaf,.72f);
        for(float t:{-1.f,1.f}) {
            rod(v(side,.534f,5.98f),v(side,2.33f,5.98f+t*1.57f),.197f,shadow,.27f,7);
            rod(v(side,.533f,5.98f+t*1.1f),v(side,2.33f,5.98f+t*1.57f),.148f,brass,.25f,7);
        }
        taiko(v(side,3.73f,5.98f),v(.876f*s,0,.482f),2.07f,36,false);
    }
    taiko(v(0,5.131f,4.32f),Z(),3.43f,60,true);

    // Two cedar bachi in front of the main drum splay to either side
    // without obscuring the painted crest. Wrapped grips and rounded tips.
    for(float s:{-1.f,1.f}) {
        V base=v(1.823f*s,.237f,8.166f),tip=v(4.481f*s,5.851f,7.77f);
        V step=tip-base;
        block(base,.553f,.237f,.417f,brass,.23f);
        rod(base,tip,.139f,bone,.53f,8);
        rod(base+step*.031f,base+step*.365f,.157f,shadow,.295f,8);
        for(int k=0;k<5;++k) {
            float h=.086f+k*.066f;
            rod(base+step*h,base+step*(h+.019f),.163f,gold,.83f,7);
        }
        orb(tip,.175f,.209f,.175f,pearl,.824f,Metal,Fixed,8,4);
    }

    // Two catenaries and their own support poles float clear of the outer
    // fans. Paper lanterns alternate warm colours against a cool edge light.
    for(float s:{-1.f,1.f}) {
        auto line=[&](int i) {
            float t=i*.25f;
            return v(s*8.449f,10.58f+1.82f*t*t,9.184f*t);
        };
        for(float end:{-1.f,1.f}) {
            V foot=v(7.322f*s,.258f,9.184f*end);
            V top=v(7.322f*s,12.397f,9.184f*end);
            block(foot,.361f,.258f,.398f,charcoal);
            rod(foot,top,.109f,ink,0,7);
            rod(top-X(s*.486f),top+X(s*1.438f),.119f,brass,.42f,7);
            rod(top-Y(1.422f),top+X(1.12f*s),.064f,leaf,.42f,6);
            for(float y:{.57f,1.417f,7.01f,11.23f,12.157f}) {
                V collar=v(7.322f*s,y,9.184f*end);
                rod(collar-Y(.073f),collar+Y(.073f),.14f,gold,.97f,6);
            }
            orb(top+Y(.263f),.184f,.356f,.184f,pearl,1.05f,Metal,Fixed,7,4);
        }
        for(int i=-4;i<4;++i) {
            rod(line(i),line(i+1),.078f,ink,0,5);
            rod(line(i)+Y(.092f),line(i+1)+Y(.092f),.042f,rim,1.26f,5);
        }
        for(int j=-3;j<=3;++j) {
            float r=j==0?.777f:((j&1)?.624f:.68f);
            V p=line(j)-Y(.28f+1.32f*r);
            rod(line(j),p,.053f,brass,.32f,5);
            lantern(p,r,(j&1)?red:(j==0?rim:pearl));
            V drop=p-Y(1.27f*r);
            rod(drop,drop-Y(.226f),.064f,leaf,.83f,5);
            for(int k=-1;k<=1;++k) {
                V start=drop-Y(.226f)+Z(.059f*k);
                V finish=start-Y(.427f-.082f*std::abs(k))+Z(k*.108f);
                face(start-Z(.04f),start+Z(.04f),finish+Z(.057f),finish-Z(.057f),
                     k==0?gold:rose,.802f,Brocade,Fringe);
            }
        }
    }
}
