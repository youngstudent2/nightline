    // Neon badges are part of the lot mesh. Each bent tube has two
    // sloping, dyed-glass shoulders and a raised incandescent seam. Sharing
    // the three vertices of each joint keeps the silhouette watertight.
    void bentTube(const ShopFront& panel,float size,V dye,float width,
                  const UV* path,int count,bool closed=false,float z=.021f) {
        const V white{1,.93f,.91f};
        const Material hot=neon(dye*1.11f+white*.183f,4.63f);
        const Material edge=neon(dye*.76f,1.77f);
        const auto first=static_cast<std::uint32_t>(mesh->vertices.size());
        auto perpendicular=[&](int i,int j) {
            return unit(V{path[i].y-path[j].y,path[j].x-path[i].x,0});
        };
        for(int i=0;i<count;++i) {
            const V in=(!closed && i==0)?perpendicular(0,1):perpendicular((i+count-1)%count,i);
            const V out=(!closed && i==count-1)?in:perpendicular(i,(i+1)%count);
            V turn=unit(in+out);
            const float radius=size*width/std::max(.79f,in.x*turn.x+in.y*turn.y);
            const V p=panel.at(path[i].x*size,path[i].y*size,z*size);
            const V across=panel.u*turn.x+Y*turn.y;
            vertex(p+across*radius,unit(panel.n+across),{0,0},edge);
            vertex(p+panel.n*(.69f*size*width),panel.n,{.5f,0},hot);
            vertex(p-across*radius,unit(panel.n-across),{1,0},edge);
        }
        for(int i=0;i<(closed?count:count-1);++i) {
            const auto a=first+3u*i,b=first+3u*((i+1)%count);
            mesh->indices.insert(mesh->indices.end(),{
                a,b,b+1,a,b+1,a+1, a+1,b+1,b+2,a+1,b+2,a+2
            });
        }
    }

    // The fitting faces outwards. Draw both sides of the projecting
    // versions independently so a player approaching from either direction
    // sees an upright drawing with a bright centre.
    void neonDrawing(const ShopFront& f,float size,int tenant,int variation) {
        constexpr V berry{1,.012f,.141f}, tea{.014f,1,.59f}, honey{1,.285f,.017f};
        constexpr V foam{.094f,.637f,1}, rose{1,.043f,.41f};
        const V rim=variation%3==0?berry:variation%3==1?tea:honey;
        auto stroke=[&](V dye,std::initializer_list<UV> points,float width=.049f,bool loop=false,float z=.022f) {
            bentTube(f,size,dye,width,points.begin(),int(points.size()),loop,z);
        };
        auto arc=[&](V dye,float x,float y,float w,float h,float first,float turn,int count,float width) {
            UV path[24];
            const bool loop=turn==360;
            const int n=loop?count:count+1;
            for(int j=0;j<n;++j) {
                const float a=(first+turn*j/count)*(XM_PI/180);
                path[j]={x+w*std::cos(a),y+h*std::sin(a)};
            }
            bentTube(f,size,dye,width,path,n,loop);
        };
        // Break the rim at the sockets, pairing a small amber return with
        // a longer ring. Each radius is relative to its physical housing.
        arc(rim,0,0,.886f,.886f,34,246,16,.026f);
        arc(rim.x<.5f?rose:tea,0,0,.886f,.886f,292,92,6,.033f);
        if(tenant==0 || tenant==2 || tenant==13) {
            // Harbour fish. Tail glass, a separate gill and two wavelets.
            stroke(tenant==0?berry:tea,{{-.699f,.092f},{-.49f,.281f},{-.274f,.39f},
                {-.04f,.396f},{.201f,.314f},{.376f,.159f},{.623f,.366f},{.585f,.051f},
                {.673f,-.19f},{.363f,-.047f},{.129f,-.213f},{-.107f,-.25f},
                {-.322f,-.206f},{-.528f,-.098f}},.052f,true);
            stroke(honey,{{-.253f,.291f},{-.194f,.176f},{-.188f,.01f},{-.25f,-.121f}});
            arc(honey,-.411f,.11f,.052f,.052f,0,360,6,.032f);
            stroke(foam,{{-.564f,-.374f},{-.397f,-.443f},{-.216f,-.394f},{-.072f,-.438f},
                         {.084f,-.386f},{.259f,-.44f},{.434f,-.382f}},.037f);
            stroke(tea,{{-.237f,-.61f},{.178f,-.61f}},.028f);
        } else if(tenant==11) {
            // Twin note heads over the lead-in grooves of a vinyl record.
            arc(foam,0,0,.674f,.674f,121,124,8,.041f);
            arc(rose,0,0,.672f,.672f,289,137,9,.041f);
            arc(tea,0,0,.508f,.508f,115,55,4,.027f);
            stroke(honey,{{-.16f,-.264f},{-.16f,.31f},{.381f,.453f},{.381f,-.11f}},.056f);
            stroke(honey,{{-.154f,.14f},{.387f,.283f}},.04f);
            arc(honey,-.302f,-.278f,.151f,.114f,0,360,9,.057f);
            arc(honey,.242f,-.147f,.146f,.11f,0,360,9,.057f);
        } else if(tenant==8) {
            // Match the shop's mint-green pharmacy cross.
            stroke(tea,{{-.21f,.611f},{.21f,.611f},{.21f,.21f},{.611f,.21f},
                {.611f,-.21f},{.21f,-.21f},{.21f,-.611f},{-.21f,-.611f},
                {-.21f,-.21f},{-.611f,-.21f},{-.611f,.21f},{-.21f,.21f}},.048f,true);
            stroke(honey,{{-.434f,.004f},{-.124f,.004f},{-.041f,.223f},
                {.06f,-.178f},{.15f,.004f},{.434f,.004f}},.032f);
        } else if(tenant==12 || tenant==15 || tenant==10) {
            // Peach blossom on the dessert counters. An icy white version
            // doubles as the laundry's five-petal pinwheel.
            UV petals[30];
            for(int i=0;i<30;++i) {
                constexpr float radii[]{.317f,.546f,.666f,.713f,.666f,.546f};
                const float a=XM_PIDIV2+XM_2PI*float(i-3)/30;
                petals[i]={radii[i%6]*std::cos(a),radii[i%6]*std::sin(a)};
            }
            bentTube(f,size,tenant==10?foam:rose,.051f,petals,30,true);
            arc(honey,0,0,.151f,.151f,0,360,10,.054f);
        } else if(tenant==4 || tenant==14 || tenant==5) {
            // Deep porcelain cup with an open handle, saucer and two
            // differently curved steam filaments.
            stroke(tea,{{-.553f,.142f},{.364f,.142f},{.338f,-.143f},
                {.272f,-.301f},{.135f,-.413f},{-.273f,-.413f},{-.45f,-.32f},
                {-.526f,-.161f}},.054f,true);
            stroke(honey,{{.397f,.08f},{.537f,.12f},{.642f,.056f},{.652f,-.084f},
                {.55f,-.209f},{.362f,-.236f}},.046f);
            stroke(rose,{{-.493f,-.49f},{-.309f,-.581f},{.301f,-.581f},{.494f,-.49f}});
            stroke(honey,{{-.207f,.288f},{-.273f,.406f},{-.176f,.538f},{-.193f,.675f}},.044f);
            stroke(honey,{{.089f,.287f},{.05f,.393f},{.137f,.515f},{.121f,.624f}},.043f);
        } else {
            // Hotpot or noodles. The scalloped line is the broth level
            // and the three raised curls sit on individual sockets.
            stroke(berry,{{-.683f,.043f},{.683f,.043f},{.616f,-.157f},{.494f,-.326f},
                {.301f,-.456f},{.129f,-.504f},{-.129f,-.504f},{-.301f,-.456f},
                {-.494f,-.326f},{-.616f,-.157f}},.057f,true);
            stroke(honey,{{-.264f,-.626f},{.26f,-.626f}},.04f);
            stroke(tea,{{-.437f,-.136f},{-.295f,-.222f},{-.15f,-.152f},{0,-.224f},
                {.155f,-.152f},{.3f,-.222f},{.443f,-.136f}},.038f);
            for(int i=-1;i<=1;++i) {
                const float x=i*.31f;
                const float top=i?.527f:.699f;
                stroke(honey,{{x,.208f},{x-.049f,.29f},{x+.04f,.391f},
                    {x+.052f,top-.064f},{x,top}},.043f);
            }
        }
    }

    void neonBadge(const ShopFront& f,int tenant,int variation,bool projecting,float bladeX=0) {
        // Blade: leave the projecting canopy, its fascia and the outer
        // lantern strand clear. Stall: hang above the dining table, out of
        // the kitchen smoke and more than 2 m to the side of the pot.
        const float size=projecting?.698f:.779f;
        const float thick=projecting?.079f:.059f;
        // Offset the hanger to the outer seat. Leaving room between the
        // nearest lamp post and the wall poster keeps the face unobstructed.
        constexpr float seatEnd=3.573f;
        const V centre=projecting?f.at(bladeX,4.984f,1.126f):f.at(seatEnd,2.762f,3.116f);
        const V n=projecting?f.u:f.n;
        const V u=cross(n,Y);
        const V mount=centre+Y*(size+.122f);
        const float gap=projecting?1.065f:1.642f;
        beam(mount-f.n*gap,mount+f.n*.073f,.053f,.061f,bronze);
        beam(mount,centre+Y*(size-.08f),.051f,.064f,alloy);
        if(!projecting) {
            // The cantilever is bolted to the front edge of the awning.
            beam(mount-f.n*gap,f.at(seatEnd,3.288f,3.116f-gap),.039f,.04f,alloy);
        }
        constexpr int sides=16;
        auto ring=[&](int i) {
            const float theta=-float(i%sides)*XM_2PI/sides;
            return (u*std::cos(theta)+Y*std::sin(theta))*size;
        };
        const V wall=n*thick;
        for(int i=0;i<sides;++i) {
            const V a=centre+ring(i),b=centre+ring(i+1);
            face(a+wall,a-wall,b-wall,b+wall,variation%2?bronze:alloy);
        }
        const auto enamel=neon({.006f,.008f,.026f},1.2f);
        for(float side:{1.f,-1.f}) {
            const V front=centre+wall*side;
            const auto start=static_cast<std::uint32_t>(mesh->vertices.size());
            for(int j=0;j<sides;++j) {
                const V edge=ring(side>0?j:sides-j);
                vertex(front+edge,n*side,{edge.x,edge.y},enamel);
            }
            for(unsigned j=2;j<sides;++j)
                mesh->indices.insert(mesh->indices.end(),{start,start+j-1,start+j});
            if(projecting || side>0)
                neonDrawing({front,u*side,n*side},size,tenant,variation);
        }
    }
