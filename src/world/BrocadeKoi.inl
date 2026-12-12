// Nishikigoi lantern. The ribs in this paper skin follow a fair curve,
// with each side painted individually in lacquer, sumi and vermilion.
void Matsuri::koi() const {
    const C spot=colorway==0?red:colorway==1?cyan:rose;
    const C bright=colorway==0?cyan:colorway==1?violet:gold;
    const C paper=colorway==0?silk:colorway==1?XMFLOAT3{.45f,.83f,1.f}:pearl;
    const C orange{1,.167f,.017f};
    constexpr int around=24;
    struct Rib {float z,h,w,d;};
    constexpr Rib spine[]={
        {-12,8.64f,.77f,1.20f},{-10.6f,8.4f,.92f,1.33f},{-9.1f,8.31f,1.28f,1.57f},
        {-7.6f,8.27f,1.87f,2.09f},{-6,8.29f,2.51f,2.72f},{-4.58f,8.39f,3.06f,3.23f},
        {-3.1f,8.54f,3.51f,3.64f},{-1.58f,8.76f,3.91f,3.96f},{0,8.94f,4.13f,4.17f},
        {1.48f,9.19f,4.26f,4.26f},{3.07f,9.48f,4.31f,4.27f},{4.63f,9.69f,4.22f,4.13f},
        {6.04f,9.85f,3.99f,3.87f},{7.54f,9.91f,3.61f,3.44f},{8.86f,9.94f,3.17f,2.94f},
        {10.18f,9.91f,2.53f,2.21f},{11.16f,9.92f,1.79f,1.47f},{11.82f,9.91f,1.04f,.82f}};
    // Cubic interpolation through the paper ribs lets the belly run into
    // the taper at the tail with no steps in the silhouette.
    auto profile=[&](float j) {
        int i=std::clamp(int(j),0,16);
        float t=j-i;
        const Rib &a=spine[std::max(0,i-1)],&b=spine[i],&c=spine[i+1],&d=spine[std::min(17,i+2)];
        auto blend=[&](float p,float q,float r,float s) {
            return q+.5f*t*((r-p)+t*((2*p-5*q+4*r-s)+(3*(q-r)+s-p)*t));
        };
        return Rib{blend(a.z,b.z,c.z,d.z),blend(a.h,b.h,c.h,d.h),
                   blend(a.w,b.w,c.w,d.w),blend(a.d,b.d,c.d,d.d)};
    };
    auto at=[&](float j,float k,float extra=0.f) {
        const auto rib=profile(j);
        float a=XM_2PI*k/around;
        return v((rib.w+extra)*std::cos(a),rib.h+(rib.d+extra)*std::sin(a),rib.z);
    };
    auto seam=[&](V a,V b,float r,C col,float strength){rod(a,b,r,col,strength,5,Fish);};
    constexpr int along=51,girth=72;
    uint32_t first=static_cast<uint32_t>(m.vertices.size());
    for(int row=0;row<=along;row++) for(int k=0;k<girth;k++) {
        float j=row/3.f,step=k/3.f;
        float a=XM_2PI*step/around;
        float x=j-.5f+.69f*std::cos(3*a)+.32f*std::sin(5*a+.42f*j);
        float y=std::sin(a)+.21f*std::sin(x*1.81f);
        bool verm=(std::abs(x-12.74f)<1.30f && y>.26f)
             || ((x-7.34f)*(x-7.34f)*.142f+(y-.66f)*(y-.66f)*.77f<.77f)
             || ((x-2.69f)*(x-2.69f)*.32f+(y-.01f)*(y-.01f)*1.46f<.68f)
             || (x>15.5f && y>.24f);
        bool sumi=(std::abs(x-9.6f)<1.32f && y>.125f && y<.63f) ||
                   (std::abs(x-5.11f)<.91f && y>-.47f && y<.2f);
        V side=at(j,step+.02f)-at(j,step-.02f);
        V forward=at(j+.02f,step)-at(j-.02f,step);
        vertex(at(j,step),XMVector3Cross(side,forward),sumi?ink:verm?spot:paper,
               sumi?.16f:verm?.75f:.43f,Scale,Fish);
    }
    for(int row=0;row<along;row++)stitch(first+row*girth,first+(row+1)*girth,girth);
    cap(v(0,8.64f,-12),Z(-1),first,girth,orange,.69f,Scale,Fish);
    for(int i=0;i<17;i++)for(int k=0;k<around;k++) {
        if(i%3==1 || i==12) for(int j=0;j<3;j++)
            seam(at(float(i),k+j/3.f,.024f),at(float(i),k+(j+1)/3.f,.024f),
                 i==12?.061f:.032f,gold,i==12?1.42f:1.06f);
        if(k%3==0) seam(at(float(i),float(k),.041f),at(i+1.f,float(k),.041f),.034f,gold,1.07f);
    }
    // Each flank has raised gilt scale edges, staggered like overlapping
    // scales in a cloisonne panel. The fine body pattern shows between them.
    for(float side:{0.f,12.f})for(int row=-3;row<=3;row++)for(int i=0;i<16;i++) {
        float x=2.25f+.574f*i+.28f*(row%2);
        auto scaleLip=[&](int k,float width,float raised) {
            float t=(k-3)*.3333333f;
            float f=1-.941f*t*t;
            return at(x-f*(.281f+width),side+.84f*row+t*.421f,.013f+raised*f);
        };
        for(int k=0;k<6;k++) {
            // A rolled return narrows each open lip back into the skin.
            face(scaleLip(k,-.109f,.006f),scaleLip(k+1,-.109f,.006f),
                 scaleLip(k+1,-.057f,.025f),scaleLip(k,-.057f,.025f),pearl,.31f,Metal,Fish);
            face(scaleLip(k,-.057f,.025f),scaleLip(k+1,-.057f,.025f),
                 scaleLip(k+1,0,.081f),scaleLip(k,0,.081f),gold,.78f,Metal,Fish);
            face(scaleLip(k,0,.081f),scaleLip(k+1,0,.081f),
                 scaleLip(k+1,.066f,.013f),scaleLip(k,.066f,.013f),wine,.25f,Metal,Fish);
        }
    }
    for(float s:{-1.f,1.f}){
        // Stacked glass cabochons and a forward-pointing pupil.
        V eye=v(3.06f*s,10.58f,9.12f);
        V gaze=v(s*.87f,.14f,.48f);
        V across=v(-.482f,0,s*.876f);
        orb(eye,.91f,1.073f,1.1f,ink,.21f,Eye,Fish,14,8);
        hoop(eye+gaze*.554f,across*1.06f,Y(1.04f),.156f,gold,2.22f,22,Fish);
        orb(eye+gaze*.716f,.52f,.88f,.836f,bright,1.57f,Eye,Fish,12,6);
        orb(eye+gaze*1.036f,.378f,.64f,.515f,ink,.053f,Eye,Fish,12,6);
        orb(eye+gaze*1.33f+Y(.29f)+Z(.061f),.192f,.232f,.183f,silk,3.1f,Eye,Fish);
        // Paired gold and lacquer facets between the raised iris and pupil.
        for(int j=0;j<32;j++) {
            float t=XM_2PI*j/32;
            V spoke=across*std::cos(t)+Y(std::sin(t));
            V tangent=Y(std::cos(t))-across*std::sin(t);
            V centre=eye+gaze*.997f+spoke*.745f;
            face(centre-spoke*.11f+gaze*.086f,centre-tangent*.041f,centre+spoke*.083f-gaze*.073f,
                 centre+tangent*.041f,j%4?pearl:gold,.84f,Metal,Fish);
        }
        // Gilded jaw, gill plates and curling paired sensory barbels.
        for(int ring=0;ring<3;ring++) {
            V prev{};
            for(int i=0;i<=14;i++) {
                float u=i/14.f;
                V a=v(s*(3.46f+.727f*std::sin(u*XM_PI)-ring*.096f),6.91f+5.52f*u,
                      6.73f-1.57f*std::sin(u*XM_PI)+.38f*ring);
                if(i) seam(prev,a,.093f,ring==1?spot:gold,1.57f);
                prev=a;
            }
        }
        // Small dark nostrils and raised rims, raked forward with the snout.
        V nostril=at(16.17f,s>0?2.49f:9.51f,.074f);
        V tangent=v(.64f*s,0,-.77f),rise=v(-.27f*s,.91f,-.24f);
        hoop(nostril,tangent*.28f,rise*.19f,.062f,gold,1.31f,13,Fish);
        orb(nostril,.185f,.146f,.189f,ink,.07f,Eye,Fish,8,5);
        V prev=v(1.17f*s,9.64f,11.75f);
        for(int i=1;i<=29;i++) {
            float t=i/29.f;
            V end=v(s*(1.17f+4.77f*t+.447f*std::sin(t*6.28f)),9.64f+1.47f*std::sin(-t*4.92f),
                    11.75f+2.52f*std::sin(t*4.36f));
            seam(prev,end,.134f-.082f*t,gold,2.34f);
            prev=end;
        }
        // Pleated pectoral fins flare away from the ribcage and curl down
        // at the rear. Each fold is edged in a different metal thread.
        auto wing=[&](int j,float t){
            float q=j/24.f;
            float reach=std::sin(q*XM_PI)*2.1f+4.89f;
            return v(s*(3.79f-.94f*q+t*reach),7.58f-.48f*q+
                        t*(2.17f-4.41f*q+.17f*std::sin(j*XM_PIDIV2))+.71f*std::sin(XM_PI*t),
                        5-4.8f*q-t*(1.19f+6.05f*q));
        };
        for(int j=0;j<24;j++)for(int i=0;i<7;i++){
            const float t=i/7.f;
            V a=wing(j,t),b=wing(j+1,t),c=wing(j+1,t+1.f/7),d=wing(j,t+1.f/7);
            face(a,b,c,d,i==6?bright:(j%2?spot:orange),i==6?1.92f:.94f,Membrane,Fish);
            if(j%2==0) seam(a,d,.083f-.048f*t,j%4?gold:pearl,1.37f);
            if(i==6) seam(c,d,.084f,gold,2.27f);
        }
        for(float u:{5.f/7,6.f/7}) for(int j=0;j<24;j++)
            seam(wing(j,u),wing(j+1,u),u>.8f?.046f:.034f,u>.8f?pearl:wine,u>.8f?1.31f:.46f);
        // Short pleated pelvic fins behind the shoulder fans. Their roots
        // enter the belly and the folded tips trail clear of the rear wave.
        auto pelvic=[&](int j,float t) {
            float u=j/14.f;
            float r=1.82f-.19f*u+t*(1.58f+.51f*std::sin(u*XM_PI));
            float h=5.75f+.48f*u+t*(-.92f+.49f*u+.147f*(j%2))+.14f*std::sin(XM_PI*t);
            return v(r*s,h,-3.71f-1.48f*u-t*(3.17f+1.72f*u));
        };
        for(int j=0;j<14;j++)for(int k=0;k<6;k++) {
            float t=k/6.f,u=(k+1)/6.f;
            V a=pelvic(j,t),b=pelvic(j+1,t),c=pelvic(j+1,u),d=pelvic(j,u);
            face(a,b,c,d,k==5?bright:j%2?spot:orange,k==5?1.24f:.81f,Membrane,Fish);
            if(j%2==0)seam(a,d,.059f-.028f*t,j%4?pearl:gold,1.03f);
            if(k==5)seam(c,d,.052f,pearl,1.17f);
        }
        // Swept fork in the tail, with contrasting rays inset from the hem.
        auto fan=[&](int j,float t) {
            float u=j/20.f;
            return v(.29f*t*std::sin(u*3.9f)+.32f*t*(j%2),8.64f+s*(1.09f*u+
                     t*(.11f+5.24f*u)+1.012f*std::sin(t*XM_PI)*u),-11.71f-t*(3.46f+5.19f*u));
        };
        for(int j=0;j<20;j++)for(int i=0;i<7;i++){
            const float t=i/7.f;
            V a=fan(j,t),b=fan(j+1,t),c=fan(j+1,t+1.f/7),d=fan(j,t+1.f/7);
            face(a,b,c,d,i==6?bright:j%2?spot:orange,i==6?1.86f:1.20f,Membrane,Fish);
            if(j%2==0) seam(a,d,.087f-.041f*t,j%4?gold:pearl,1.65f);
            if(i==6) seam(c,d,.086f,pearl,1.73f);
        }
        for(float u:{5.f/7,6.f/7}) for(int j=0;j<20;j++)
            seam(fan(j,u),fan(j+1,u),u>.8f?.051f:.038f,u>.8f?pearl:wine,u>.8f?1.18f:.54f);
    }
    auto dorsal=[&](int k,float t) {
        float u=k/32.f;
        V p=at(1+11*u,6,-.14f);
        float run=std::sin(XM_PI*u),crease=.14f*std::sin(k*XM_PIDIV2);
        float h=.38f+2.43f*run+1.26f*u+crease;
        return p+v((.43f*run+crease)*t+.16f*std::sin(t*XM_PI),h*t,-t*(2.59f+.67f*run));
    };
    for(int j=0;j<32;j++)for(int i=0;i<6;i++) {
        float t=i/6.f,u=(i+1)/6.f;
        V a=dorsal(j,t),b=dorsal(j+1,t),c=dorsal(j+1,u),d=dorsal(j,u);
        face(a,b,c,d,i==5?bright:j%4<2?spot:orange,i==5?1.04f:.89f,Membrane,Fish);
        if(j%2==0)seam(a,d,.092f-.049f*t,j%4?gold:pearl,1.47f);
        if(i==5)seam(d,c,.073f,gold,2.18f);
    }
    for(int j=0;j<6;j++)seam(dorsal(32,j/6.f),dorsal(32,(j+1)/6.f),.064f,pearl,1.47f);
    for(float u:{4.f/6,5.f/6}) for(int k=0;k<32;k++)
        seam(dorsal(k,u),dorsal(k+1,u),u>.8f?.047f:.036f,u>.8f?pearl:wine,u>.8f?1.19f:.51f);
    V mouth=v(0,9.91f,11.91f);
    orb(mouth,1.09f,.75f,.26f,wine,.24f,Eye,Fish);
    hoop(mouth+Z(.15f),X(1.16f),Y(.82f),.19f,orange,1.13f,20,Fish);
    hoop(mouth+Z(.21f),X(.96f),Y(.61f),.076f,gold,1.72f,20,Fish);
    // A moon disk framing the fish, raised above a sculpted wave plinth.
    V halo=v(0,10.54f,-5.4f);
    hoop(halo,X(8.74f),Y(8.74f),.21f,bright,2.7f,52);
    hoop(halo,X(9.23f),Y(9.23f),.076f,gold,2.63f,52);
    for(int i=0;i<32;i++){
        float a=XM_2PI*i/32;
        V pos=halo+v(9.21f*std::cos(a),9.21f*std::sin(a),0);
        orb(pos,.19f,.19f,.19f,pearl,2.28f,Eye,Fixed,6,4);
    }
    // A rising swell takes the weight of the belly. Successive bands of
    // lacquer and laid silver roll in opposite directions around the base.
    const C lapis{.009f,.118f,.56f}, surf{.67f,.94f,1}, teal{.013f,.38f,.56f};
    struct Tide { float w,h,l,roll; C col; float power; };
    const Tide tide[]={
        {6.32f,.06f,10.72f,0,navy,.18f},{6.21f,.56f,10.44f,.22f,teal,.45f},
        {5.88f,.81f,10.15f,.32f,cyan,1.37f},{5.77f,.92f,10.f,.33f,navy,.18f},
        {5.32f,1.61f,8.37f,.58f,lapis,.48f},{5.57f,1.84f,8.3f,.54f,surf,.88f},
        {5.63f,1.98f,8.31f,.51f,navy,.32f},{4.76f,2.35f,7.28f,.49f,teal,.34f},
        {4.13f,2.89f,5.86f,.42f,cyan,1.18f},{3.91f,3.04f,5.66f,.42f,lapis,.29f},
        {3.35f,3.61f,4.27f,.44f,teal,.32f},{3.4f,3.92f,4.18f,.38f,surf,.68f},
        {3.4f,4.01f,4.1f,.36f,navy,.28f},{2.26f,4.76f,2.87f,.37f,teal,.7f},
        {1.56f,5.36f,1.43f,.14f,cyan,.81f},{.47f,5.8f,.56f,.02f,navy,.1f}};
    auto swell=[&](const Tide& layer,int k) {
        float a=XM_2PI*(k%48)/48;
        float phase=a*7+layer.h*1.24f;
        float swellY=layer.roll*(std::sin(phase)+.32f*std::sin(11*a-layer.h));
        float r=1+.059f*std::sin(phase);
        return v(layer.w*r*std::sin(a),layer.h+swellY,layer.l*r*std::cos(a)-layer.h*.16f);
    };
    for(int j=0;j<15;j++) for(int k=0;k<48;k++) {
        const auto &a=tide[j],&b=tide[j+1];
        face(swell(a,k),swell(a,k+1),swell(b,k+1),swell(b,k),a.col,a.power,a.power>.8f?Neon:Metal);
    }
    // Carved breaking waves. Each volute has a deep indigo back, a tapering
    // cross-section, a pale ridge of foam and separate fingers of spray.
    auto breaker=[&](V center,V along,V out,float r) {
        constexpr int slices=32, facets=10;
        auto lip=[&](int i,int j) {
            float t=i/float(slices),u=1-t;
            float a=-2.16f+8.37f*t,b=XM_2PI*(j%facets)/facets;
            V ray=along*std::sin(a)+Y(std::cos(a));
            float w=.171f+1.09f*u+(.051f+.32f*u+.31f*u*u*u*u)*std::cos(b);
            return center+(ray*w+out*((.084f+.78f*u)*std::sin(b)+.24f*t))*r;
        };
        for(int i=0;i<slices;i++) for(int j=0;j<facets;j++) {
            bool cap=(j==0 || j==9) && i>=5 && i<17;
            C col=cap?surf:j==1 || j==8?cyan:j==2 || j==7?lapis:j==3 || j==6?teal:navy;
            face(lip(i,j),lip(i+1,j),lip(i+1,j+1),lip(i,j+1),
                 col,cap?1.01f:j==1 || j==8?1.19f:.43f,cap?Crest:Metal);
        }
        // Follow the inside of each volute with a fine foamed crest.
        // Taper it into a pearl so the last turn reads against dark blue.
        auto ridge=[&](int i) {
            return lip(i,3)+out*(r*.022f);
        };
        for(int i=5;i<slices;i++) {
            float thickness=(.042f-.024f*i/slices)*r;
            rod(ridge(i),ridge(i+1),thickness,surf,1.12f,5);
        }
        V end=ridge(slices);
        orb(end,.079f*r,.079f*r,.079f*r,surf,1.31f,Eye,Fixed,7,4);
        for(int f=0;f<4;f++) {
            int i=6+f;
            float l=f%2?.93f:.77f;
            V root=lip(i,1);
            auto foam=[&](int k,int j) {
                float t=k*.25f,a=XM_2PI*(j%5)/5;
                V p=root+(along*(l*t)+Y((.81f-.09f*f)*t-.74f*t*t)+out*(.31f*t))*r;
                V across=Y()+along*(1.48f*t-.78f);
                return p+(out*std::cos(a)+across*std::sin(a))*((.144f-.12f*t)*r);
            };
            for(int k=0;k<4;k++) for(int j=0;j<5;j++)
                face(foam(k,j),foam(k+1,j),foam(k+1,j+1),foam(k,j+1),surf,1.15f,Crest);
            if(f%2) {
                V drop=foam(4,0)+along*(.16f*r)-Y((.15f+.05f*f)*r);
                orb(drop,.072f*r,.108f*r,.072f*r,surf,1.62f,Eye,Fixed,5,3);
            }
            // Fine sprays split off at different heights in front of the
            // crest. Give each strand a bright top and a turquoise underside.
            V start=foam(1,0);
            auto jet=[&](int k,float width){
                float t=k*.25f;
                return start+(along*(.33f*t)+out*(.182f*t)+
                    Y((.73f-.081f*f)*t-.33f*t*t+width*(.073f-.06f*t)))*r;
            };
            for(int k=0;k<4;k++) {
                face(jet(k,0),jet(k+1,0),jet(k+1,1),jet(k,1),surf,1.27f,Crest);
                face(jet(k,-1),jet(k+1,-1),jet(k+1,0),jet(k,0),cyan,.94f,Metal);
            }
        }
    };
    for(float s:{-1.f,1.f}) {
        breaker(v(5.34f*s,2.54f,-6.64f),Z(),X(s),1.95f);
        breaker(v(5.68f*s,1.73f,-1.38f),Z(),X(s),1.43f);
        breaker(v(5.21f*s,2.31f,4.62f),Z(),X(s),1.95f);
        breaker(v(2.21f*s,1.82f,9.26f),X(-s),Z(),1.42f);
        breaker(v(2.23f*s,1.49f,-9.55f),X(-s),Z(-1),1.19f);
    }
}
