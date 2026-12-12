// The rear float carries an ivory festival mask above a bed of blossoms.
void Matsuri::moon() const {
    const C clay{.99f,.844f,.631f};
    const C cord=colorway==0?rose:colorway==1?cyan:violet;
    const C neon=colorway==0?violet:colorway==1?gold:rose;
    const V halo=v(0,10.25f,-2.37f);
    hoop(halo,X(9.03f),Y(9.03f),.31f,cord,2.38f,48);
    hoop(halo,X(8.53f),Y(8.53f),.13f,pearl,2.11f,48);
    for(int j=0;j<36;j++){
        float t=j*XM_2PI/36;
        V d=v(std::cos(t),std::sin(t),0);
        rod(halo+d*8.43f,halo+d*(j%3?9.43f:9.73f),.059f,gold,1.93f,5);
    }
    // Contoured cross sections, widening to the temples and narrowing
    // again below the mouth. Slight forward rake of the long muzzle.
    struct Band {float y,w,z,l;};
    constexpr Band sections[]={{3.1f,.41f,4.81f,.79f},{3.9f,1.82f,4.63f,1.99f},
        {5.5f,3.79f,4.08f,2.64f},{7.5f,5.51f,3.04f,2.96f},{9.9f,6.03f,2.24f,3.67f},
        {12.31f,5.79f,1.88f,3.92f},{13.69f,4.77f,1.78f,3.28f},{14.6f,2.01f,1.71f,2.03f},
        {14.94f,.12f,1.6f,.17f}};
    auto profile=[&](float j) {
        int i=std::clamp(int(j),0,7);
        float t=j-i;
        const Band &a=sections[std::max(0,i-1)],&b=sections[i],&c=sections[i+1],&d=sections[std::min(8,i+2)];
        auto blend=[&](float p,float q,float r,float s) {
            return q+.5f*t*((r-p)+t*((2*p-5*q+4*r-s)+(3*(q-r)+s-p)*t));
        };
        return Band{blend(a.y,b.y,c.y,d.y),blend(a.w,b.w,c.w,d.w),
                    blend(a.z,b.z,c.z,d.z),blend(a.l,b.l,c.l,d.l)};
    };
    auto at=[&](float j,float k){
        auto a=profile(j);
        float t=XM_2PI*k/84.f;
        return v(a.w*std::sin(t),a.y,a.z+a.l*std::cos(t));
    };
    auto paint=[&](float x,float y,float relief) {
        float lo=0,hi=8;
        for(int i=0;i<12;i++) {
            float mid=.5f*(lo+hi);
            if(profile(mid).y<y)lo=mid;else hi=mid;
        }
        auto a=profile(.5f*(lo+hi));
        float t=x/a.w;
        return v(x,y,a.z+a.l*std::sqrt(std::max(0.f,1-t*t))+relief);
    };
    // Deep burgundy lacquer behind the pale face. Each edge has its own
    // strip of vertices so the dividing line stays under the gold fillet.
    for(int k:{-24,24}) {
        bool back=k>0;
        int count=back?37:49;
        uint32_t first=static_cast<uint32_t>(m.vertices.size());
        for(int row=0;row<=32;row++) for(int i=0;i<count;i++) {
            float j=row*.25f,t=float(k+i);
            V d=at(j,t+.02f)-at(j,t-.02f);
            V e=at(j+.02f,t)-at(j-.02f,t);
            vertex(at(j,t),XMVector3Cross(d,e),back?wine:clay,back?.22f:.42f,back?Metal:Crest,Fixed);
        }
        for(int row=0;row<32;row++) for(int i=0;i<count-1;i++) {
            uint32_t a=first+row*count+i,b=a+1,c=b+count,d=a+count;
            for(auto ix:{a,b,c,a,c,d})m.indices.push_back(ix);
        }
        for(int row=0;row<32;row++) {
            float j=row*.25f,t=float(k),l=k>0?27.f:-27.f;
            rod(at(j,t),at(j+.25f,t),.099f,gold,1.61f,5);
            rod(at(j,l),at(j+.25f,l),.071f,red,.94f,5);
        }
    }
    orb(v(0,14.89f,1.61f),.48f,.14f,.46f,clay,.42f,Crest,Fixed,12,6);
    // Five cupped petals with split tips, darker throats and raised golden
    // stamens. Each flower has a different tilt on its supporting branch.
    auto blossom=[&](V root,V facing,float r,float angle,C dye) {
        const V n=XMVector3Normalize(facing);
        const V u=XMVector3Normalize(XMVector3Cross(n,Y())),w=XMVector3Cross(u,n);
        auto radial=[&](float a){return u*std::cos(a)+w*std::sin(a);};
        for(int j=0;j<5;++j) {
            float a=angle+XM_2PI*j/5;
            V d=radial(a)*r,h=radial(a+XM_PIDIV2)*r;
            V axis=n*r;
            for(float side:{-1.f,1.f}) {
                V rim=h*side;
                auto petal=[&](int i,float width){
                    constexpr float radius[]={.061f,.33f,.59f,.831f,.996f};
                    constexpr float breadth[]={.051f,.207f,.332f,.347f,.134f};
                    float x=radius[i]-(i==4?.132f*(1-width):0);
                    float depth=.244f*x*x+.141f*x*width*width;
                    return root+d*x+rim*(width*breadth[i])+axis*depth;
                };
                for(int i=0;i<4;i++) {
                    face(petal(i,0),petal(i,.61f),petal(i+1,.61f),petal(i+1,0),
                         i>1?dye:i?sakura:rose,.69f,Crest);
                    face(petal(i,.61f),petal(i,1),petal(i+1,1),petal(i+1,.61f),
                         dye,i==3?1.09f:.89f,Crest);
                }
            }
            V seed=root+d*.254f+axis*.29f;
            face(root+axis*.14f,seed-h*.047f,seed+d*.086f+axis*.052f,seed+h*.047f,pearl,1.85f,Eye);
            V leaf=root-d*.68f-axis*.12f;
            face(root-axis*.06f,leaf+h*.22f,leaf-d*.43f,leaf-h*.22f,j%2?wine:gold,.62f,Metal);
        }
        orb(root+n*(.14f*r),r*.18f,r*.18f,r*.18f,gold,1.56f,Eye,Fixed,6,3);
    };
    auto ear=[&](float s,float scale,float off,C dye) {
        const V pivot=v(5.09f*s,14.63f,2.28f+off);
        V a=pivot+v(-3.17f*s,-1.37f,1.28f)*scale;
        V b=pivot+v(1.03f*s,-3.48f,-.12f)*scale;
        V c=pivot+v(2.06f*s,1.83f,-1.02f)*scale;
        V d=pivot+v(1.92f*s,5.19f,-1.08f)*scale;
        face(a,b,c,d,dye,.51f,Crest);
        if(scale==1) {
            // A folded spine gives each ear depth in profile.
            V fold=pivot+v(.62f*s,.13f,-2.6f),base=pivot+v(-.81f*s,-2.86f,-2.04f);
            face(a,d,fold,base,red,.45f,Crest);
            face(d,c,b,fold,wine,.21f,Metal);
            face(fold,b,a,base,wine,.21f,Metal);
            rod(fold,d,.105f,gold,1.21f,5);
            rod(base,fold,.112f,gold,1.21f,5);
        }
        for(auto pair:{std::pair{a,d},std::pair{c,d},std::pair{b,c}})
            rod(pair.first,pair.second,.112f,gold,1.78f,6);
    };
    for(float s:{-1.f,1.f}) {
        ear(s,1,.32f,clay);ear(s,.74f,.74f,red);
        // Project each brush stroke back on the curved porcelain instead
        // of bridging the concavity between the muzzle and the temples.
        auto eye=[&](float t,float h,float relief){
            float y=8.23f+1.5f*t+h*std::sin(t*XM_PI);
            return paint((.92f+4.45f*t)*s,y,relief);
        };
        for(int j=0;j<24;j++) {
            float t=j/24.f,a=(j+1)/24.f;
            auto lid=[&](float u){return eye(u,-.81f,.086f)-Y(.032f);};
            auto lower=[&](float u){return eye(u,-.19f,.092f)-Y(.014f);};
            V p=eye(t,.49f,.086f),q=eye(a,.49f,.086f);
            face(p,q,lower(a),lower(t),ink,.048f,Eye);
            face(lower(t),lower(a),lid(a),lid(t),ink,.048f,Eye);
            float arc=std::sin((j+.5f)*XM_PI/24);
            rod(p,q,.049f+.072f*arc,red,1.18f);
            rod(eye(t,.045f,.147f),eye(a,.045f,.147f),.043f+.022f*arc,gold,2.01f);
            auto brow=[&](float u,float width){
                float x=1.08f+4.33f*u,arch=std::sin(XM_PI*u);
                return paint(x*s,8.71f+1.59f*u+.83f*arch+width*(.032f+.156f*arch),.088f);
            };
            face(brow(t,-1),brow(a,-1),brow(a,1),brow(t,1),cord,.82f,Crest);
            face(brow(t,1),brow(a,1),brow(a,1.36f),brow(t,1.36f),gold,1.14f,Metal);
        }
        for(int j=0;j<3;j++) {
            auto stripe=[&](int k,float width) {
                float t=k/14.f;
                float x=2.07f-.31f*j+(2.88f-.203f*j)*t;
                float y=7.21f-.72f*j+.98f*t-.13f*std::sin(t*XM_PI);
                return paint(x*s,y+width*(.041f+.142f*std::sin(t*XM_PI)),.093f);
            };
            for(int k=0;k<14;k++) {
                face(stripe(k,-1),stripe(k+1,-1),stripe(k+1,1),stripe(k,1),j==2?gold:red,1.24f,Crest);
                face(stripe(k,1),stripe(k+1,1),stripe(k+1,1.31f),stripe(k,1.31f),pearl,.86f,Metal);
            }
        }
        for(int j=0;j<12;j++) {
            auto lip=[&](int k) {
                float t=k/12.f;
                return paint(1.72f*s*t,3.86f+.73f*t-.073f*std::sin(XM_PI*t),.097f);
            };
            rod(lip(j),lip(j+1),j<7?.075f:.068f,j<7?ink:red,j<7?0:1.28f);
        }
        // Water-drop enamel inlay and a pair of curling flame leaves.
        for(int j=0;j<16;j++){
            auto gem=[&](int k){
                float t=k/16.f;
                return paint((.04f+.59f*std::sin(XM_PI*t))*s,11.18f+2.41f*t,.097f);
            };
            rod(gem(j),gem(j+1),.114f,red,1.24f);
            auto frond=[&](int k,float f){
                float t=k/16.f,q=std::sin(XM_PI*t);
                float x=.99f+1.91f*t;
                return paint(x*s,11.51f+1.71f*t-.18f*std::sin(5.1f*t)+f*(.021f+.205f*q),.085f);
            };
            face(frond(j,-1),frond(j+1,-1),frond(j+1,1),frond(j,1),red,.78f,Crest);
            face(frond(j,1),frond(j+1,1),frond(j+1,1.38f),frond(j,1.38f),gold,1.09f,Metal);
        }
        for(int j=0;j<3;j++){
            V p=v((6.79f+j*.47f)*s,7.63f+j*1.85f,-.9f-j*2.66f);
            rod(p,p-Y(5.9f),.053f,gold,1.43f);
            for(int k=0;k<3;k++) lantern(p-Y(k*2.35f),.803f,k%2?pearl:cord);
        }
        // The temple ties are laced around the back of the head. A pair
        // of gold-threaded loops falls from each large cherry blossom.
        V pin=v(s*6.06f,11.14f,2.04f);
        for(int j=0;j<3;j++) {
            auto tie=[&](int i) {
                float a=XM_PIDIV2*i/16;
                return v(6.19f*s*std::cos(a),10.83f-.371f*j+.6f*std::cos(3*a)+.28f*std::sin(6*a),
                         2.03f-4.72f*std::sin(a));
            };
            for(int i=0;i<16;i++)rod(tie(i),tie(i+1),j==1?.24f:.124f,j==1?red:gold,j==1?.89f:1.32f,6);
        }
        for(float dir:{-1.f,1.f}) {
            V top=pin+Z(dir*.26f);
            auto loop=[&](int k) {
                float a=XM_2PI*k/20;
                return top+v(s*(.23f+.31f*std::sin(.5f*a)),1.66f*(std::cos(a)-1),
                             dir*(.43f*std::sin(a)+.26f*(1-std::cos(a))));
            };
            for(int k=0;k<20;k++)rod(loop(k),loop(k+1),.098f,dir>0?gold:red,1.31f,5);
        }
        V bead=pin+v(s*.43f,-2.86f,.27f);
        rod(pin,bead,.145f,red,1.15f,5);
        orb(bead,.396f,.51f,.396f,gold,1.22f,Eye,Fixed,8,4);
        for(int k=0;k<12;k++) {
            auto strand=[&](int i,float h) {
                float a=XM_2PI*i/12,r=.21f+.39f*h;
                return bead+v(s*(r*std::sin(a)+.29f*h),-.3f-h*(2.28f+.14f*std::cos(4*a)),
                             r*std::cos(a)-.51f*h);
            };
            face(strand(k,0),strand(k+1,0),strand(k+1,1),strand(k,1),k%3?red:pearl,.82f,Membrane);
        }
        blossom(pin+X(.153f*s),v(s,.06f,.36f),1.44f,.12f,pearl);
        blossom(pin+v(-.19f*s,1.28f,-.84f),v(s,.14f,-.25f),.84f,.77f,sakura);

        // Broad lacquered bow knotted over the trailing cords. The silk
        // tails hang clear of the moon ring and turn out at the tips.
        auto bow=[&](int k,float scale) {
            float a=XM_2PI*(k%24)/24,b=.44f+.56f*std::cos(a);
            return v(s*(2.51f+scale*2.16f*std::cos(a)),10.31f+scale*(1.74f*std::sin(a)+1.46f*b),
                     -3.23f+.49f*std::sin(a)+.31f*std::cos(2*a));
        };
        auto tail=[&](float t,float side) {
            return v(s*(.45f+3.34f*t+side*(.55f+.3f*t)+.76f*std::sin(5.84f*t)),
                     10.31f-7.31f*t-.46f*side*t,-3.25f-.73f*std::sin(t*8.66f)-3.6f*t+.21f*side);
        };
        for(int k=0;k<24;k++) {
            face(bow(k,.66f),bow(k+1,.66f),bow(k+1,.97f),bow(k,.97f),red,.63f,Brocade);
            face(bow(k,.97f),bow(k+1,.97f),bow(k+1,1.06f),bow(k,1.06f),gold,1.51f,Neon);
            float t=k/24.f,u=(k+1)/24.f;
            face(tail(t,-1),tail(u,-1),tail(u,1),tail(t,1),red,.54f,Brocade);
            for(float edge:{-1.f,1.f})
                face(tail(t,edge),tail(u,edge),tail(u,1.1f*edge),tail(t,1.1f*edge),gold,1.39f,Neon);
        }
        // Flowering boughs on both shoulders of the cloud bank, with
        // warm ivory at the front and deeper pink towards the stern.
        for(int j=0;j<5;j++){
            float a=XM_PI*(.13f+.187f*j);
            V p=v(5.77f*s*std::sin(a),1.96f+.81f*std::sin(2.01f*j+.68f),8.12f*std::cos(a));
            V n=v(s*std::sin(a),.38f,std::cos(a));
            V twig=v(s*std::cos(a),0,-std::sin(a));
            V budA=p+twig*1.23f+Y(.91f)+n*.32f;
            V budB=p-twig*1.49f+Y(.31f)-n*.31f;
            rod(p-n*1.91f-Y(1.02f),p,.19f,wine,.47f);
            rod(p,budA,.123f,gold,.63f); rod(p,budB,.15f,wine,.52f);
            blossom(p,n,1.68f,j*.73f,j%2?sakura:clay);
            blossom(budA,n+twig*.51f,.95f,j*.52f,j%2?pearl:sakura);
            blossom(budB,n-twig*.39f,1.07f,j*.37f,j%2?neon:sakura);
        }
    }
    blossom(v(0,10.53f,-3.76f),Z(-1),1.71f,.27f,pearl);
    orb(v(0,5.74f,6.51f),1.49f,1.36f,1.29f,clay,.31f,Crest,Fixed,14,7);
    orb(v(0,5.79f,7.6f),.897f,.52f,.56f,ink,.07f,Eye,Fixed,12,6);
    orb(v(0,12.25f,5.84f),.316f,.47f,.33f,gold,2.22f,Eye);
    // Interlocking cloud banks with scalloped gilded lips lead all the
    // way up to the jaw. The widest lower bank also seats the blossom boughs.
    struct Bank {float x,y,z,shift,ruff; C tint; float glow;};
    const Bank banks[]={
        {6.39f,.032f,9.62f,0,0,ink,.23f},{6.61f,.47f,9.74f,0,.13f,neon,.54f},
        {6.54f,.69f,9.66f,0,.17f,gold,.96f},{6.38f,.8f,9.58f,0,.18f,wine,.21f},
        {5.77f,1.04f,8.21f,0,.29f,cord,.41f},{6.04f,1.57f,8.33f,0,.33f,sakura,.64f},
        {5.97f,1.74f,8.29f,0,.33f,pearl,1.09f},{5.83f,1.83f,8.19f,0,.32f,wine,.29f},
        {4.71f,2.14f,6.81f,.29f,.34f,neon,.41f},{4.84f,2.49f,6.87f,.31f,.34f,cord,.48f},
        {4.71f,2.68f,6.74f,.36f,.38f,pearl,1.13f},{4.68f,2.77f,6.66f,.36f,.38f,wine,.26f},
        {3.71f,3.04f,4.88f,.98f,.26f,red,.35f},{3.5f,3.32f,4.65f,1.11f,.25f,gold,1.06f},
        {3.32f,3.44f,4.45f,1.12f,.24f,wine,.29f},{2.93f,3.95f,3.94f,1.28f,.29f,ink,.29f},
        {2.68f,4.21f,3.81f,1.35f,.23f,cord,.67f},{2.55f,4.59f,3.58f,1.43f,.21f,pearl,1.07f},
        {2.47f,4.69f,3.42f,1.52f,.19f,wine,.36f},{2.21f,5.31f,2.72f,1.81f,.19f,neon,.31f},
        {1.57f,6.58f,2.14f,2.21f,.18f,sakura,.48f},{.83f,7.96f,.98f,2.26f,.13f,ink,0}};
    auto cloud=[&](int i,int k) {
        const auto &b=banks[i];
        float t=XM_2PI*(k%72)/72;
        float arch=std::cos(9*t+.34f*b.y);
        float profile=1+.061f*arch;
        return v(b.x*profile*std::sin(t),b.y+b.ruff*arch,b.shift+b.z*profile*std::cos(t));
    };
    for(int i=0;i<21;i++)for(int k=0;k<72;k++)
        face(cloud(i,k),cloud(i,k+1),cloud(i+1,k+1),cloud(i+1,k),banks[i].tint,
             banks[i].glow,banks[i].glow>.9f?Neon:Brocade);
    for(float s:{-1.f,1.f}) {
        V tip=v(1.54f*s,1.46f,8.79f);
        blossom(tip,v(.32f*s,.34f,1),1.31f,.66f,sakura);
        blossom(v(1.42f*s,2.18f,-8.21f),v(.17f*s,.47f,-1),1.52f,.27f,clay);
        blossom(v(1.51f*s,4.33f,-3.74f),v(.44f*s,.43f,-1),1.39f,.29f,sakura);
    }
}
