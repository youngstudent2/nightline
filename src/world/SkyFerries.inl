// Scheduled upper air transit. Called by BuildTraffic, shares the dynamic
// draw and never adds moving triangles to the static ray tracing structure.
namespace {
struct SkyBoat {
    WorldMesh& mesh;
    // Local forward is +z. Signed altitude selects the axis of the air lane,
    // signed speed gives the travel direction. Distances are all in metres.
    XMFLOAT2 departure;
    float height, speed;
    XMFLOAT3 livery, stripe;
    static constexpr XMFLOAT3 ceramic{.77f,.851f,.904f}, dark{.023f,.037f,.059f},
        steel{.157f,.199f,.265f}, brass{1,.459f,.073f}, glass{.026f,.18f,.284f},
        ice{.105f,.72f,1}, flame{1,.027f,.013f}, green{.062f,1,.571f};
    enum Surface { Paint, Grille, Panorama, Windows, Flash, Turbine, Container, Pod };
    using V = XMVECTOR;
    static V xyz(float x,float y,float z) {return XMVectorSet(x,y,z,0);}
    void face(V a,V b,V c,V d,XMFLOAT3 rgb,Surface panel=Paint,float emit=0.f) const {
        Quad(mesh,a,b,c,d,{rgb.x,rgb.y,rgb.z,float(panel)},
             {height,speed,emit,85},departure);
        // Spare alpha bits carry the corner, leaving xy for the flight plan.
        const size_t i=mesh.vertices.size()-4;
        mesh.vertices[i+1].color.w+=.125f;
        mesh.vertices[i+2].color.w+=.250f;
        mesh.vertices[i+3].color.w+=.375f;
    }
    void sheet(V p,V r,V u,XMFLOAT3 rgb,Surface panel=Paint,float emit=0.f) const {
        face(p-r+u,p+r+u,p+r-u,p-r-u,rgb,panel,emit);
    }
    void block(V p,float x,float y,float z,XMFLOAT3 rgb,Surface side=Paint,float emit=0.f) const {
        V a=xyz(x,0,0),b=xyz(0,y,0),c=xyz(0,0,z);
        for(float s:{1.f,-1.f}) {
            sheet(p+c*s,a*(-s),b,rgb,side,emit);
            sheet(p+a*s,c*s,b,rgb,side,emit);
            sheet(p+b*s,a,c*s,rgb,side==Container?Grille:side,emit);
        }
    }
    // Rolled shoulders, a nearly vertical rub rail and a double chine.
    // One strip follows each rail so the glass UV stays horizontal even
    // when the section turns in sharply at the front of a cabin.
    struct Station { float z,y,rx,ry; };
    template<size_t N>
    void hull(float x,const Station (&stations)[N],XMFLOAT3 tint,Surface side) const {
        constexpr float depth[]={1,.936f,.794f,.529f,-.41f,-.66f,-.882f,-1};
        constexpr float span[]={.542f,.741f,.902f,1,1,.93f,.751f,.51f};
        auto point=[&](const Station& p,int k,float s) {
            return xyz(x+s*p.rx*span[k],p.y+p.ry*depth[k],p.z);
        };
        for(size_t j=1;j<N;++j) {
            const auto& p=stations[j-1]; const auto& q=stations[j];
            for(float s:{-1.f,1.f}) for(int k=0;k<7;k++) {
                const bool window=k==3;
                const auto colour=window?(side==Windows?glass:dark):k==4?stripe:k==5?steel:k==6?dark:tint;
                face(point(p,k,s),point(q,k,s),point(q,k+1,s),point(p,k+1,s),
                     colour,window?side:Paint,k==4?.26f:0);
            }
            for(int k:{0,7})face(point(p,k,-1),point(p,k,1),point(q,k,1),point(q,k,-1),k?dark:tint,k?Grille:Paint);
        }
        for(bool aft:{true,false}) {
            const auto& p=stations[aft?0:N-1];
            for(int k=0;k<7;k++) {
                bool glazing=!aft && side==Windows && k==3;
                face(point(p,k,-1),point(p,k,1),point(p,k+1,1),point(p,k+1,-1),
                     aft?steel:glazing?glass:tint,aft && k==3?Grille:glazing?Panorama:Paint,glazing?.58f:0.f);
            }
        }
    }
    // A wrap-around windshield sits directly on the rounded bow. Match
    // the pitch of the roof and seal the glazing with an anodised border.
    template<size_t N>
    void windshield(const Station (&shell)[N]) const {
        constexpr float x[]={-.902f,-.741f,-.542f,.542f,.741f,.902f};
        constexpr float y[]={.794f,.936f,1,1,.936f,.794f};
        auto pane=[&](size_t row,int k,float lift) {
            const auto& t=shell[N-4+row];
            return xyz(x[k]*t.rx,t.y+y[k]*t.ry+lift,t.z);
        };
        for(int k=0;k<5;k++) {
            for(size_t j=0;j<2;j++) {
                V a=pane(j,k,.039f),b=pane(j,k+1,.039f);
                V c=pane(j+1,k+1,.039f),d=pane(j+1,k,.039f);
                face(a,b,c,d,glass,Panorama,j?.49f:.38f);
            }
            V f=pane(2,k,.052f),g=pane(2,k+1,.052f);
            V p=pane(0,k,.052f),q=pane(0,k+1,.052f);
            V brow=xyz(0,.056f,-.191f),edge=xyz(0,-.074f,.11f);
            face(p+brow,q+brow,q,p,steel);
            face(f,g,g+edge,f+edge,k==2?dark:stripe,Paint,k==2?0:1.74f);
        }
    }
    // Turn the lip of a fan or drive nozzle about its own axis. The centre
    // sheet remains a single panel for the animated stator in the shader.
    void rim(V centre,V right,V up,V axis,float r0,float h0,float r1,float h1,
             XMFLOAT3 dye,int segments,float glow=0) const {
        auto radial=[&](int k){
            float a=XM_2PI*(k%segments)/segments;
            return right*std::cos(a)+up*std::sin(a);
        };
        for(int k=0;k<segments;k++) {
            V a=radial(k),b=radial(k+1);
            face(centre+a*r0+axis*h0,centre+b*r0+axis*h0,centre+b*r1+axis*h1,centre+a*r1+axis*h1,dye,Paint,glow);
        }
    }
    // Low-profile louvred air scoop with upturned front fairing and two
    // end walls. Also used for the dorsal electronics spine on the liner.
    void scoop(V p,float width,float length,float lift,XMFLOAT3 dye) const {
        V r=xyz(width,0,0),f=xyz(0,0,length),u=xyz(0,lift,0);
        V a=p-f,b=p-f*.77f+u*.89f,c=p+f*.48f+u,d=p+f;
        V l=r*.83f;
        face(a-r,a+r,b+l,b-l,steel,Grille);
        face(b-l,b+l,c+l,c-l,dye);
        face(c-l,c+l,d+r,d-r,dark,Grille);
        for(float s:{-1.f,1.f}) {
            face(a+r*s,b+l*s,c+l*s,d+r*s,dye);
            face(b+l*s,c+l*s,c+l*s-u*.21f+r*(s*.044f),b+l*s-u*.21f+r*(s*.044f),stripe,Paint,1.29f);
        }
    }
    void ferry(unsigned seed,bool freight) const {
        const auto shell=freight?livery:ceramic;
        const float bow=freight?12.5f:15.7f;
        // Twin lifting hulls, two transverse spars and a shallow keel.
        block(xyz(0,-.16f,-7.9f),5.94f,.61f,1.29f,steel,Grille);
        block(xyz(0,.05f,6.36f),5.94f,.58f,1.71f,shell);
        block(xyz(0,-.11f,-.66f),1.71f,.38f,10.34f,dark);
        for(float s:{-1.f,1.f}) {
            float x=6.04f*s;
            Station pts[]={{-14.57f,-.06f,1.388f,1.29f},{-13.59f,.014f,1.61f,1.55f},
                {-11.62f,.13f,1.86f,1.83f},{-6.05f,.175f,1.81f,1.79f},
                {2.06f,.17f,1.79f,1.74f},{6.94f,.16f,1.75f,1.68f},
                {bow-3.35f,.21f,1.63f,1.51f},{bow-1.86f,.25f,1.42f,1.28f},
                {bow-.66f,.334f,1.08f,.916f},{bow,.41f,.58f,.54f}};
            hull(x,pts,shell,Paint);
            V stern=xyz(x,-.06f,-14.57f),radial=xyz(1.38f,0,0),vert=xyz(0,1.27f,0),aft=xyz(0,0,-1);
            rim(stern,radial,vert,aft,1,0,1,.31f,steel,14);
            rim(stern,radial,vert,aft,1,.31f,.921f,.47f,ceramic,14);
            rim(stern,radial,vert,aft,.921f,.47f,.81f,.44f,ice,14,1.56f);
            rim(stern,radial,vert,aft,.81f,.44f,.639f,.204f,dark,14);
            sheet(stern+aft*.157f,radial*.68f,vert*.68f,ice,Turbine,2.4f);
            sheet(xyz(x,.41f,bow+.02f),xyz(.52f,0,0),xyz(0,.227f,0),ceramic,Paint,5.f);
            // The outboard gallery is set inside the chine. Continuous
            // light strips and metallic sills follow the shrinking section.
            for(size_t j=1;j<std::size(pts);j++) {
                const auto& from=pts[j-1]; const auto& to=pts[j];
                auto outboard=[&](const Station& t,float y,float gap) {
                    return xyz(x+(t.rx+gap)*s,t.y+t.ry*y,t.z);
                };
                auto belt=[&](float y,float thickness,float gap,XMFLOAT3 dye,float power) {
                    face(outboard(from,y,gap),outboard(to,y,gap),outboard(to,y-thickness,gap),
                         outboard(from,y-thickness,gap),dye,Paint,power);
                };
                belt(.466f,.064f,.019f,steel,0);
                belt(.312f,.106f,.028f,stripe,1.93f);
                belt(-.287f,.063f,.019f,ceramic,.23f);
            }
            for(int j=0;j<2;j++) {
                float z=-3.79f+j*6.177f;
                V p=xyz(x+s*(1.846f-j*.02f),.043f,z);
                sheet(p,xyz(0,0,3.014f),xyz(0,.298f,0),freight?steel:glass,freight?Grille:Windows);
                for(int k=0;k<4;k++) {
                    V mullion=p+xyz(s*.019f,0,-3.041f+k*1.53f);
                    sheet(mullion,xyz(0,0,.046f),xyz(0,.338f,0),ceramic);
                }
            }
            // Backlit side destination strip, amber guide arrows and
            // stepped sockets ahead of the brake marker.
            V gate=xyz(s*7.825f,.041f,6.48f);
            sheet(gate,xyz(0,0,.694f),xyz(0,.237f,0),steel,Grille);
            sheet(gate+xyz(s*.016f,.061f,0),xyz(0,0,.562f),xyz(0,.107f,0),brass,Paint,1.29f);
            for(int j=0;j<3;j++){
                V a=xyz(s*7.942f,.053f,-9.52f+.61f*j);
                V d=xyz(0,0,.214f),u=xyz(0,.281f,0);
                face(a-u-d,a-u,a+d,a,j?stripe:brass,Paint,1.41f);
                face(a,a+d,a+u,a+u-d,j?stripe:brass,Paint,1.41f);
            }
            // Recessed lift fans have rolled lips and inner rings. The
            // underside read is intentionally different from a rear drive.
            for(float z:{-8.f,4.7f}) {
                V hub=xyz(x,-1.89f,z),a=xyz(1.48f,0,0),b=xyz(0,0,1.89f),up=xyz(0,1,0);
                rim(hub,a,b,up,1,.59f,1,.101f,steel,12);
                rim(hub,a,b,up,1,.101f,.88f,0,dark,12);
                rim(hub,a,b,up,.88f,0,.657f,.072f,stripe,12,1.32f);
                sheet(hub+up*.138f,a*.677f,b*.677f,ice,Pod,1.53f);
                float h=z>0?1.79f:1.89f;
                V intake=xyz(x,h,z);
                scoop(intake,1.081f,1.736f,.42f,shell);
                for(int j=0;j<4;++j) {
                    V slot=intake+xyz(0,.391f+.011f*j,-.998f+.461f*j);
                    sheet(slot,xyz(.724f,0,0),xyz(0,0,.145f),j==0?stripe:dark,Paint,j==0?1.48f:0.f);
                }
            }
            // Shoulder guides and swept stabilisers with running lights.
            auto a=xyz(x,1.24f,-12),b=xyz(x,1.24f,-6.9f);
            auto c=xyz(x+1.04f*s,4.17f,-11.3f),d=xyz(x+1.04f*s,4.17f,-13.7f);
            auto t=xyz(s*.125f,0,0);
            face(a-t,b-t,c-t,d-t,shell);
            face(a+t,b+t,c+t,d+t,livery);
            face(a-t,d-t,d+t,a+t,steel);
            face(b-t,c-t,c+t,b+t,steel);
            face(c-t,d-t,d+t,c+t,s>0?green:flame,Flash,3.35f);
            for(float q:{-.67f,.67f}) {
                auto marking=[&](float u,float f) {
                    V start=a*(1-u)+d*u,finish=b*(1-u)+c*u;
                    return start*(1-f)+finish*f+t*(q>0?1.12f:-1.12f);
                };
                for(int j=0;j<2;j++) {
                    float u=.431f+.177f*j;
                    face(marking(u,.083f),marking(u,.913f),marking(u+.09f,.913f),marking(u+.09f,.083f),
                         j?dark:stripe,Paint,j?0:.77f);
                }
            }
            block(xyz(x+1.052f*s,4.156f,-12.48f),.152f,.131f,1.172f,s>0?green:flame,Flash,2.89f);
            block(xyz(x+1.89f*s,.241f,-10.94f),.153f,.227f,.59f,flame,Paint,3.03f);
        }
        if(freight) {
            // Containers hang below a central spine. Colour and count vary
            // per dispatch, while independent corner rails support each load.
            Station bridge[]={{3.22f,1.1f,3.06f,1.06f},{4.42f,1.32f,3.61f,1.41f},
                {7.18f,1.51f,3.75f,1.64f},{9.56f,1.34f,3.54f,1.38f},{10.87f,1.09f,3.33f,1.17f},
                {11.7f,.82f,2.91f,.84f}};
            hull(0,bridge,ceramic,Windows);
            windshield(bridge);
            scoop(xyz(0,2.79f,6.26f),1.77f,2.53f,.813f,steel);
            sheet(xyz(0,3.633f,6.18f),xyz(1.29f,0,0),xyz(0,0,.19f),stripe,Paint,1.73f);
            const int rows=seed%3?3:2;
            for(int i=0;i<rows;++i) {
                const auto paint=i==0?stripe:i==1?ceramic:livery;
                const float z=.43f-5.03f*i;
                block(xyz(0,-2.15f,z),3.73f,1.92f,2.38f,paint,Container);
                for(float s:{-1.f,1.f}) {
                    block(xyz(3.52f*s,-1.89f,z-1.95f),.269f,2.281f,.127f,steel);
                    block(xyz(3.52f*s,-1.89f,z+1.95f),.269f,2.281f,.127f,steel);
                    sheet(xyz(3.816f*s,-3.57f,z),xyz(0,0,1.96f),xyz(0,.095f,0),brass,Paint,1.41f);
                    // Paired bolsters carry the twist locks above the
                    // corrugated cargo skin. A reflective tag spans the door.
                    V jamb=xyz(3.751f*s,-2.11f,z);
                    sheet(jamb,xyz(0,0,.527f),xyz(0,.613f,0),dark,Grille);
                    sheet(jamb+xyz(s*.009f,.351f,0),xyz(0,0,.447f),xyz(0,.108f,0),ceramic,Paint,.76f);
                    for(float side:{-1.f,1.f}) {
                        V latch=xyz(3.729f*s,-.322f,z+side*1.953f);
                        block(latch,.213f,.269f,.26f,brass);
                    }
                }
            }
            // Rear load doors are framed by vertical locking bars. Two
            // steel rails bridge the top corners of the suspended modules.
            const float rear=.43f-5.03f*(rows-1)-2.38f;
            for(float side:{-1.f,1.f}) {
                V door=xyz(1.83f*side,-2.15f,rear-.029f);
                sheet(door,xyz(1.764f,0,0),xyz(0,1.789f,0),steel,Container);
                sheet(door+xyz(0,.92f,-.014f),xyz(.76f,0,0),xyz(0,.313f,0),dark,Grille);
                for(float x:{-.141f,1.41f}) {
                    V latch=door+xyz(x*side,0,-.132f);
                    block(latch,.063f,1.623f,.093f,ceramic);
                    sheet(latch+xyz(0,-.47f,-.099f),xyz(.181f,0,0),xyz(0,.149f,0),brass,Paint,1.24f);
                }
                block(xyz(3.517f*side,.36f,(rear+2.81f)*.5f),.233f,.141f,(2.81f-rear)*.5f,steel,Grille);
            }
            block(xyz(0,.56f,-4.96f),1.59f,.392f,7.39f,livery,Grille);
            block(xyz(0,1.252f,-8.5f),.452f,.354f,1.06f,brass,Flash,1.467f);
        } else {
            Station cabin[]={{-11.56f,.71f,2.82f,1.25f},{-10.28f,.76f,3.59f,1.67f},
                {-7.04f,.86f,4.57f,2.15f},{-.13f,.88f,4.57f,2.22f},{6.54f,.81f,4.57f,2.03f},
                {9.47f,.85f,4.34f,1.88f},{12.31f,.84f,3.91f,1.47f},{13.84f,.76f,3.45f,1.18f},
                {14.7f,.58f,2.81f,.91f}};
            hull(0,cabin,livery,Windows);
            windshield(cabin);
            // Raised observation lounge with a swept canopy, a lower
            // shadow reveal and a separate glazed front brow.
            Station lounge[]={{-7.74f,2.94f,1.43f,.193f},{-5.59f,3.15f,2.58f,.511f},
                {2.94f,3.24f,2.69f,.648f},{6.39f,3.07f,2.56f,.501f},{8.54f,2.71f,2.08f,.26f}};
            hull(0,lounge,ceramic,Windows);
            scoop(xyz(0,3.747f,-.4f),1.12f,3.51f,.346f,steel);
            sheet(xyz(0,4.117f,-.92f),xyz(.42f,0,0),xyz(0,0,1.42f),stripe,Paint,1.65f);
            // An upper gangway, louvred return vents and a stern strobe.
            block(xyz(0,3.498f,-6.22f),.352f,.248f,.342f,steel,Grille);
            block(xyz(0,3.94f,-6.22f),.199f,.374f,.18f,flame,Flash,3.35f);
            sheet(xyz(0,.65f,-11.59f),xyz(.74f,0,0),xyz(0,.606f,0),dark,Grille);
            for(int j=0;j<4;j++)
                sheet(xyz(0,.26f+j*.257f,-11.605f),xyz(.62f,0,0),xyz(0,.028f,0),stripe,Paint,.91f);
            // Daylight from the main windows spills over the upper deck.
            for(float s:{-1.f,1.f}) {
                sheet(xyz(4.595f*s,1.804f,-.25f),xyz(0,0,6.58f),xyz(0,.086f,0),stripe,Paint,2.2f);
                for(int j=1;j<5;j++) {
                    const auto& a=lounge[j-1];const auto& b=lounge[j];
                    auto lamp=[&](const Station& t,float f) {
                        return xyz((t.rx+.031f)*s,t.y+t.ry*f,t.z);
                    };
                    face(lamp(a,.71f),lamp(b,.71f),lamp(b,.48f),lamp(a,.48f),stripe,Paint,1.48f);
                    face(lamp(a,-.31f),lamp(b,-.31f),lamp(b,-.48f),lamp(a,-.48f),steel);
                }
                V bar=xyz(1.73f*s,1.17f,-11.605f);
                sheet(bar,xyz(.723f,0,0),xyz(0,.142f,0),ice,Paint,1.35f);
                sheet(xyz(1.71f*s,.68f,-11.58f),xyz(.76f,0,0),xyz(0,.192f,0),flame,Paint,2.98f);
            }
        }
    }
    void courier(bool boxed) const {
        // A compact glazed cab wraps around the parcel clamps. Its swept
        // back and the staggered lift pods are visible even in profile.
        Station body[]={{-2.019f,.19f,.733f,.38f},{-1.19f,.212f,1.07f,.556f},
                        {.66f,.22f,1.033f,.58f},{1.793f,.184f,.762f,.437f}};
        hull(0,body,livery,Windows);
        block(xyz(0,-.772f,-.204f),.91f,.539f,1.317f,boxed?brass:steel,Container);
        sheet(xyz(0,.241f,-2.04f),xyz(.674f,0,0),xyz(0,.111f,0),flame,Paint,2.13f);
        scoop(xyz(0,.721f,-.352f),.618f,1.202f,.221f,ceramic);
        sheet(xyz(0,.953f,-.41f),xyz(.33f,0,0),xyz(0,0,.412f),stripe,Paint,2.1f);
        for(float s:{-1.f,1.f}) {
            block(xyz(s*.924f,-.789f,-.59f),.076f,.498f,.138f,steel);
            block(xyz(s*1.48f,.057f,.02f),.568f,.141f,1.11f,steel);
            float x=s*2.439f;
            for(float z:{-1.05f,1.05f}) {
                V centre=xyz(x,0,z),a=xyz(.767f,0,0),b=xyz(0,0,.93f),up=xyz(0,1,0);
                rim(centre,a,b,up,.648f,-.172f,1,-.079f,steel,10);
                rim(centre,a,b,up,1,-.079f,1,.147f,dark,10);
                rim(centre,a,b,up,1,.147f,1,.477f,ceramic,10);
                rim(centre,a,b,up,1,.477f,.648f,.59f,livery,10);
                sheet(centre+up*.411f,a*.67f,b*.67f,stripe,Pod,1.76f);
                sheet(centre-up*.043f,a*.67f,b*.67f,ice,Pod,2.3f);
            }
            // Navigation light housings project slightly beyond the ducts.
            block(xyz(x,.225f,1.907f),.448f,.161f,.086f,dark);
            sheet(xyz(x,.225f,2.003f),xyz(.377f,0,0),xyz(0,.113f,0),ceramic,Paint,2.5f);
            sheet(xyz(x,.225f,-1.946f),xyz(.211f,0,0),xyz(0,.118f,0),s>0?green:flame,Flash,2.61f);
        }
    }
};

void AppendSkyFerries(WorldMesh& mesh) {
    // These straight corridors have been swept against the tower volumes,
    // triangle bounds and both gate-to-gate tracks. Outside the two central
    // shuttle lines, arrivals and departures take place above the outer bay.
    struct Line { float altitude, axis, velocity, anchor; int count; };
    constexpr Line lines[]={
        {-375,-1100,-29, -84, 5}, {-168,-800, 28,  101, 6},
        {-343, -500,  31,-474, 7}, {-291,-200,-32, -192, 7},
        {-337,  100, -27, 135, 5}, {-394, 500,  34,   53, 5},
        {-155,  900,  26, 288, 6}, {-222,   0, -51,  196, 5},
        { 327,-1320, -33,  96, 5}, { 321,-500.5f,29, -304,6},
        { 314,-136.5f,-26,-582,7}, { 275,227.5f,37,  173,6},
        { 359,955.5f,-31, 210, 5}, { 317,1319.5f,39,-852,6},
        { 205,-773.5f,34, 274, 5}
    };
    constexpr Line drops[]={
        {-183,-100, 58,  0,11}, {-185,-400,-47,20,15},
        {-304,-600, 33,150,17}, {-145,600,-38,184,13},
        {-347,1200,44,361,13}, {133,-227.5f,-41,125,14},
        {325,-409.5f,-45,-177,14}, {300,318.5f,-35,143,13},
        {191,682.5f,42,381,12}, {282,1046.5f,-46,-90,12},
        {328,-1137.5f,41,471,12}, {125,1228.5f,48,230,11}
    };
    constexpr XMFLOAT3 paint[]={{.96f,.22f,.054f},{.055f,.573f,.625f},{.72f,.892f,.947f},
        {.878f,.466f,.083f},{.188f,.266f,.532f},{.741f,.035f,.19f}};
    constexpr XMFLOAT3 trim[]={SkyBoat::ice,SkyBoat::brass,SkyBoat::green,
        {.943f,.107f,.15f},SkyBoat::ice,SkyBoat::brass};
    unsigned seed=3411127u;
    auto emit=[&](Line line,bool drone) {
        const float period=std::abs(line.velocity)>=50 ? 2240.f:3320.f;
        for(int k=0;k<line.count;++k) {
            seed=seed*1664525u+1013904223u;
            float stagger=k==0 ? 0.f : (float(seed%251u)/250-.5f)*.67f;
            float along=line.anchor+(k+stagger)*period/line.count;
            along-=period*std::floor(.5f+along/period);
            auto i=(seed>>11)%6u;
            SkyBoat craft{mesh,{along,line.axis},line.altitude,line.velocity,paint[i],trim[i]};
            if(drone) craft.courier(seed%4<3);
            else craft.ferry(seed,(seed>>17)%5<2);
        }
    };
    for(auto lane:lines) emit(lane,false);
    for(auto lane:drops) emit(lane,true);
}
} // namespace
