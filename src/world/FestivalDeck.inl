// A suspended mikoshi platform. Inverted stepped gunnels, grooved lacquer
// rails and rows of paper lanterns make the underside visible from the quay.
void Matsuri::deck() const {
    const C glaze=colorway==1?navy:colorway==2?wine:ink;
    const C accent=colorway==1?jade:colorway==2?sakura:rose;
    const C lamp=colorway==1?cyan:colorway==2?sakura:red;
    const int craft=int(offset/534.454f+.001f);
    const float dist=offset-craft*534.454f;
    const int model=dist>130?0:dist>72?1:2;
    auto contour=[&](int i,float k,float h) {
        constexpr float pts[8][2]={{-5.2f,11.9f},{5.2f,11.9f},{8.3f,8.8f},{8.3f,-8.8f},
                {5.2f,-11.9f},{-5.2f,-11.9f},{-8.3f,-8.8f},{-8.3f,8.8f}};
        return v(pts[i%8][0]*k,h,pts[i%8][1]*k);
    };
    auto hull=[&](float k,float h,float j,float y,C col,float g,Style panel){
        for(int i=0;i<8;i++) face(contour(i,k,h),contour(i+1,k,h),contour(i+1,j,y),contour(i,j,y),col,g,panel);
    };
    hull(1,0,1,-.35f,gold,.79f,Metal);
    hull(1,-.35f,.98f,-1.72f,glaze,.16f,Brocade);
    hull(.99f,-1.72f,.98f,-1.97f,accent,2.68f,Neon);
    hull(.98f,-1.97f,.69f,-3.6f,ink,.05f,Metal);
    hull(.69f,-3.6f,.63f,-3.86f,gold,1.78f,Neon);
    // Inlaid corner plates fill the chamfers between the lantern strings.
    // Each chrysanthemum has folded blades and a pearl-set hub.
    for(int k:{1,3,5,7}) {
        V start=contour(k,1,-1.02f),end=contour(k+1,1,-1.02f);
        V p=(start+end)*.5f;
        V d=XMVector3Normalize(end-start),n=XMVector3Cross(d,Y());
        auto applique=[&](V centre,float r) {
            for(int i=0;i<12;i++) {
                float a=XM_2PI*i/12;
                V l=(d*std::cos(a)+Y(std::sin(a)))*r;
                V h=(d*std::sin(a)-Y(std::cos(a)))*r;
                V root=centre+l*.16f+n*(.084f*r),tip=centre+l;
                V ridge=centre+l*.59f+n*(.21f*r),outer=centre+l*.84f;
                for(float side:{-1.f,1.f}) {
                    V leaf=h*(.147f*side);
                    face(root,ridge,outer+leaf*.79f,centre+l*.55f+leaf,gold,.71f,Metal);
                    face(ridge,outer+leaf*.79f,tip,outer+n*(.092f*r),pearl,.73f,Metal);
                }
            }
            orb(centre+n*(r*.14f),r*.23f,r*.23f,r*.23f,pearl,1.15f,Eye,Fixed,6,4);
        };
        tile(p,d*2.116f,Y(.612f),wine,.24f,Brocade);
        for(float s:{-1.f,1.f}) {
            rod(p-d*2.09f+Y(s*.57f),p+d*2.09f+Y(s*.57f),.046f,gold,.87f);
            V q=p+d*(s*1.37f)+n*.047f;
            face(q+d*.56f,q+Y(.49f),q-d*.56f,q-Y(.49f),navy,.22f,Metal);
            applique(q+n*.024f,.423f);
        }
        applique(p+n*.031f,.612f);
    }
    // Recessed silk panels continue underneath the hull. The scalloped
    // gold foot rail follows every bevel instead of stretching a decal.
    for(int k=0;k<8;k++) {
        int count=k%2?3:k%4?12:7;
        for(int j=0;j<count;j++) {
            auto moulding=[&](int step,float offsetY) {
                float t=step/6.f,u=(t+j)/count;
                float h=.19f+.45f*std::sin(t*XM_PI)+offsetY;
                float size=.996f-.29f*h;
                return contour(k,size,-1.97f-h*1.63f)*(1-u)+contour(k+1,size,-1.97f-h*1.63f)*u;
            };
            for(int i=0;i<6;i++) {
                face(moulding(i,0),moulding(i+1,0),moulding(i+1,.097f),moulding(i,.097f),gold,.79f,Metal);
                face(moulding(i,.097f),moulding(i+1,.097f),moulding(i+1,.17f),moulding(i,.17f),
                     j%2?accent:cyan,.67f,Neon);
            }
        }
    }
    constexpr int panels[][4]={{0,1,2,7},{2,3,6,7},{3,4,5,6}};
    for(const auto& ring:panels) {
        auto layer=[&](float scale,float h,C dye){
            face(contour(ring[0],scale,h),contour(ring[1],scale,h),contour(ring[2],scale,h),
                 contour(ring[3],scale,h),dye,.13f,Brocade);
        };
        layer(1,0,glaze);
        layer(.63f,-3.86f,navy);
    }
    for(float s:{-1.f,1.f}) {
        // Twin nacelles and shielded cyan lift rings, clearly visible from below.
        for(float side:{-1.f,1.f}) {
            V pivot=v(s*4.5f,-3.91f,5.83f*side);
            rod(pivot+Y(.61f),pivot-Y(.48f),2.12f,glaze,0,14);
            hoop(pivot-Y(.49f),X(2.11f),Z(2.11f),.152f,gold,1.35f,14);
            hoop(pivot-Y(.56f),X(1.76f),Z(1.76f),.169f,cyan,3.17f,14);
            orb(pivot-Y(.55f),1.57f,.264f,1.57f,cyan,1.3f,Eye,Fixed,10,4);
            // Fixed swept guide vanes over the recessed ion ring.
            auto vane=[&](int i,float r,float twist,float y) {
                float t=XM_2PI*i/18+twist;
                return pivot+v(r*std::cos(t),-y,r*std::sin(t));
            };
            for(int i=0;i<18;i++) {
                V inner=vane(i,.47f,0,.91f),tip=vane(i,1.62f,.61f,.71f);
                V fin=vane(i,1.1f,.25f,.87f);
                V edge=vane(i,.47f,.16f,.88f);
                face(inner,fin,tip,vane(i,1.62f,.68f,.69f),gold,.55f,Metal);
                face(inner,vane(i,1.62f,.68f,.69f),vane(i,1.62f,.83f,.65f),edge,glaze,.11f,Metal);
            }
            rod(pivot-Y(.79f),pivot-Y(.956f),.5f,glaze);
            rod(pivot-Y(.957f),pivot-Y(.99f),.341f,pearl,1.48f);
            for(int i=0;i<12;i++) {
                float a=XM_2PI*i/12;
                V radial=X(std::cos(a))+Z(std::sin(a));
                V tangent=X(-std::sin(a))+Z(std::cos(a));
                V collar=pivot+radial*2.139f+Y(.054f);
                tile(collar,tangent*.29f,Y(.23f),gold,.56f);
                tile(collar+radial*.014f,tangent*.21f,Y(.151f),ink,.12f);
            }
        }
        for(int i=-4;i<=4;i++) {
            V p=v(8.08f*s,0,i*2.08f);
            rod(p-Y(1.58f),p+Y(1.64f),.115f,gold,.53f);
            orb(p+Y(1.79f),.22f,.31f,.22f,pearl,1.59f,Paper,Fixed,6,4);
            rod(p+Y(1.39f),p+Y(1.47f),.181f,glaze);
            rod(p+Y(.03f),p+Y(.16f),.18f,gold,.81f,8);
            V p2=p+X(s*.33f)-Y(1.11f);
            lantern(p2,.66f,i%3?lamp:pearl);
            if(i%2==0) {
                rod(p2-Y(.76f),p2-Y(1.18f),.077f,gold,.64f);
                for(int j=0;j<3;j++) {
                    V base=p2-Y(1.17f+.56f*j);
                    face(base-Z(.11f),base+Z(.11f),base+Z(.11f)-Y(.56f),base-Z(.11f)-Y(.56f),red,.75f,Membrane,Fringe);
                }
            }
        }
        for(float y:{.41f,1.21f}) rod(v(8.08f*s,y,-8.65f),v(8.08f*s,y,8.65f),.128f,red,1.12f);
        for(int k=-3;k<=3;k++) {
            V p=v(k*1.57f,-1.08f,s*11.93f);
            lantern(p,.691f,k%2?pearl:lamp);
        }
        // Arched shimenawa ropes and knotted silk bows across the open
        // ends. Keep the centre low so the approaching pilot sees the cargo.
        for(float dir:{-1.f,1.f}) {
            V post=v(5.13f*dir,0,11.58f*s);
            rod(post,post+Y(1.96f),.158f,glaze);
            rod(post+Y(1.62f),post+Y(1.84f),.194f,gold,1.3f);
            orb(post+Y(2.02f),.263f,.34f,.263f,pearl,1.37f,Eye,Fixed,6,4);
            rod(post+Y(.41f),v(8.08f*dir,.41f,8.48f*s),.11f,red,.68f);
            rod(post+Y(1.32f),v(8.08f*dir,1.32f,8.48f*s),.091f,gold,1.02f);
        }
        auto rope=[&](float u,float strand) {
            float t=XM_2PI*u*4;
            return v(5.13f*(2*u-1),1.71f-4.18f*u*(1-u)+.088f*strand*std::cos(t),
                     s*(11.58f+.088f*strand*std::sin(t)));
        };
        for(float dir:{-1.f,1.f}) {
            for(int k=0;k<16;k++)
                rod(rope(k/16.f,dir),rope((k+1)/16.f,dir),.118f,dir>0?pearl:gold,.98f,4);
            V knot=rope(.5f,0)+Z(s*.15f);
            auto silkEnd=[&](int k,float r) {
                float a=XM_2PI*k/12;
                return knot+v(dir*(.75f+r*std::cos(a)),.21f+r*(.53f*std::sin(a)+.31f*std::cos(a)),
                              s*(.08f+.15f*std::sin(a)));
            };
            for(int k=0;k<12;k++) {
                face(silkEnd(k,.51f),silkEnd(k+1,.51f),silkEnd(k+1,.79f),silkEnd(k,.79f),red,.6f,Brocade);
                face(silkEnd(k,.79f),silkEnd(k+1,.79f),silkEnd(k+1,.84f),silkEnd(k,.84f),gold,1.77f,Neon);
            }
            face(knot,knot+X(.26f*dir),knot+v(.97f*dir,-.57f,.09f*s),
                 knot+v(.56f*dir,-.67f,.09f*s),red,.83f,Membrane);
        }
        orb(rope(.5f,0)+Z(s*.25f),.34f,.31f,.23f,gold,1.35f,Eye,Fixed,7,4);
        // Japanese vertical noren: summer festival / brocade carp /
        // festival drums / cherry blossoms. Each face reads top to bottom.
        constexpr int glyph[4][4]={{0,1,2,3},{4,5,6,-1},{16,17,18,-1},{13,14,15,-1}};
        for(int side:{-1,1}) {
            const int text=side>0?model+1:0;
            // Set the carp standard aft of its eye, forward of the moving fin.
            // The kitsune needs the opposite offset. Its swept cheek paint
            // is visible broadside between the front standard and the ear.
            bool outrigger=model==2 && side>0;
            float frontPlane=model==0?5.92f:outrigger?11.28f:8.69f;
            // Keep the three-letter carp pennant below the eye line,
            // even as the viewer passes the bow and sees it in profile.
            const bool lowPennant=model==0 && side>0;
            const float pole=lowPennant?6.86f:13.49f;
            const float printSize=lowPennant?1.31f:2.37f;
            V above=v(s*8.38f,pole,side>0?frontPlane:-8.69f);
            if(outrigger) {
                V socket=v(8.27f*s,.12f,frontPlane);
                V sideFoot=v(8.13f*s,.13f,8.55f),bowFoot=v(5.19f*s,.13f,11.63f);
                rod(sideFoot,socket,.19f,glaze);
                rod(bowFoot,socket,.19f,glaze);
                rod(sideFoot+Y(.072f),socket+Y(.072f),.142f,gold,.74f);
                rod(bowFoot+Y(.072f),socket+Y(.072f),.142f,gold,.74f);
                rod((sideFoot+bowFoot)*.5f-Y(1.41f),socket,.16f,red,.64f);
                rod(sideFoot+Y(1.07f),socket+Y(1.07f),.087f,red,.87f);
                rod(bowFoot+Y(1.07f),socket+Y(1.07f),.087f,red,.87f);
            }
            rod(above-Y(pole+.38f),above+Y(.73f),.136f,gold,.43f);
            orb(above+Y(.89f),.33f,.58f,.33f,pearl,1.84f,Eye,Fixed,8,4);
            V bar=above+X(s*1.35f);
            // Lacquered sockets and brass stops secure the standards.
            block(v(s*8.22f,.29f,XMVectorGetZ(above)),.33f,.29f,.29f,glaze);
            for(float height:{.51f,.94f,2.13f,pole-.56f,pole+.23f})
                rod(above-Y(pole+.04f-height),above-Y(pole-.08f-height),.205f,gold,1.13f,8);
            rod(above-X(s*.26f),bar+X(s*1.54f),.146f,gold,.69f);
            int count=text?3:4;
            for(int i=0;i<count;i++) {
                V p=bar-Y(.23f+printSize*(i+.5f));
                tile(p,X(-.50f*printSize),Y(.50f*printSize),side>0?pearl:cyan,2.76f,Style(Brush+glyph[text][i]));
                tile(p-Z(.027f),X(.50f*printSize),Y(.50f*printSize),side>0?pearl:cyan,2.76f,Style(Brush+glyph[text][i]));
            }
            V lower=bar-Y(count*printSize+.33f);
            rod(lower-X(1.33f),lower+X(1.33f),.121f,accent,2.13f);
            lantern(lower-Y(.83f),.561f,lamp);
        }
        // Streaming ribbons have stitched, luminous edges on both sides.
        for(int j=0;j<3;j++) {
            V p=v(s*(4.2f+.62f*j),-1.25f-.921f*j,-10.77f);
            for(int k=0;k<16;k++) {
                V q=p+v(s*.22f,.07f*std::cos(float(k)),j==0?-.82f:-.67f);
                V edge=Y(.242f-.008f*k);
                face(p+edge,q+edge,q-edge,p-edge,j==1?cyan:accent,1.61f,Membrane,Streamer);
                face(p+edge,q+edge,q+edge+Y(.048f),p+edge+Y(.048f),pearl,2.43f,Neon,Streamer);
                p=q;
            }
        }
    }
    // Flecks of gold leaf and sakura petals caught in the slipstream.
    // A phase per petal keeps all of its vertices together as it tumbles.
    for(int i=0;i<125;i++){
        float phi=i*2.399963f+offset, u=std::fmod(.618034f*i+.15f,1.f);
        float side=i%2?-1.f:1.f, r=.057f+.115f*(.5f+.5f*std::cos(i*1.71f));
        V p=v(side*(8.21f+1.49f*std::cos(phi)),2.8f+6.52f*std::sin(phi*.76f),5.2f-27.4f*u);
        V a=v(r*std::cos(phi),r*.68f,r*std::sin(phi));
        V b=v(-r*std::sin(phi),r*1.1f,r*std::cos(phi));
        face(p+a,p+b,p-a,p-b,i%3==0?pearl:i%3==1?accent:gold,2.73f,Petal,Sparks);
        for(int j=1;j<=4;j++) m.vertices[m.vertices.size()-j].uv.x=phi;
    }
    hoop(v(0,-3.9f,0),X(2.8f),Z(2.8f),.22f,accent,2.18f,24);
    hoop(v(0,-3.9f,0),X(2.2f),Z(2.2f),.082f,pearl,2.16f,24);
    for(int j=0;j<5;j++) {
        float t=j*XM_2PI/5;
        orb(v(1.12f*std::cos(t),-3.95f,1.12f*std::sin(t)),.72f,.19f,.72f,accent,1.37f,Petal,Fixed,8,4);
    }
}
