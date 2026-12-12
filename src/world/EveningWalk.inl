// Included inside namespace ww, immediately above BuildTraffic. The walk
// geometry shares its two-sided dynamic draw and does not enter the static AS.
namespace {
struct WalkPath {
    float x, z, halfLength;  // signed length selects north (+) or east (-)
    // Relative coordinates of the raised 124 mm dining terrace, where
    // present, and the two inward-facing normals in cross / along axes.
    float across=0, along=0;
    int inX=0, inZ=0;
    float curbCode() const {
        if(!inX) return 0;
        const int u=int(32.5f+16*across), v=int(256.5f+8*along);
        return float((u<<3)|(v<<9)|((inX>0)<<18)|((inZ>0)<<19)|(1<<20));
    }
};

void AppendEveningWalk(WorldMesh& m) {
    // Pavement centre lines, measured against the occupied volume of the
    // built blocks from deck level up to the top of a parasol. Reserve a
    // 1.29 m swept radius on the straight and around each half-circle.
    // The short runs pass under a truss or stop before lamp / food stalls.
    // Fish market, arcade, west quay, east depot, canal and cross street.
    constexpr WalkPath markets[] = {
        {-144.90f, -472.0f, 13.0f, 0.39f,-1.80f,-1,1}, {-128.10f, -450.0f, 35.0f}, {-146.90f, -350.0f, 31.0f},
        {-128.10f, -332.5f, 17.5f, -1.20f,7.73f,1,-1}, {-144.90f, -267.5f, 17.5f, 0.37f,-6.51f,-1,1}, {-128.10f, -250.0f, 35.0f},
        {-144.90f, -170.5f, 14.5f, 0.92f,-8.23f,-1,1}, {-124.70f, -150.0f, 27.0f}, {-144.90f,  -32.5f, 17.5f, 1.66f,7.40f,-1,-1},
        {-124.70f,  -50.0f, 31.0f}, {-144.90f,   70.5f, 14.5f, 0.57f,5.44f,-1,-1}, {-124.70f,   50.0f, 32.0f},
        {145.66f, -467.5f, 17.5f, 1.66f,-7.97f,-1,1}, {124.70f, -350.0f, 28.0f}, {144.90f, -350.0f, 35.0f},
        {128.10f, -250.0f, 35.0f}, {145.66f, -239.0f, 24.0f, 1.65f,14.69f,-1,-1}, {124.70f, -150.0f, 28.0f},
        {144.90f, -168.5f, 16.5f, 0.34f,-8.55f,1,1}, {124.70f,  -50.0f, 32.0f}, {144.90f,  -71.5f, 13.5f, -0.39f,-1.73f,1,1},
        {124.70f,   50.0f, 31.0f}, {144.90f,   66.0f, 19.0f, 0.70f,8.26f,1,-1}, {-781.90f, -450.0f, 35.0f},
        {-765.10f, -450.0f, 35.0f}, {-781.90f, -350.0f, 35.0f}, {-765.10f, -350.0f, 35.0f},
        {-781.90f, -250.0f, 35.0f}, {-765.10f, -250.0f, 35.0f}, {-781.90f, -150.0f, 35.0f},
        {-765.10f, -150.0f, 35.0f}, {-781.90f,  -50.0f, 35.0f}, {-765.10f,  -50.0f, 35.0f},
        {-781.90f,   73.5f, 11.5f, 0.65f,-1.04f,-1,-1}, {-765.10f,   31.5f, 16.5f, 1.15f,-7.49f,1,1}, {601.90f, -450.0f, 31.0f},
        {599.90f, -332.0f, 17.0f, -0.38f,5.17f,1,-1}, {601.90f, -250.0f, 32.0f}, {599.90f, -150.0f, 35.0f},
        {599.90f,  -50.0f, 35.0f}, {599.90f,   50.0f, 35.0f}, {492.10f, -450.0f, 35.0f},
        {492.10f, -350.0f, 35.0f}, {492.10f, -250.0f, 35.0f}, {490.10f, -150.0f, 30.0f},
        {488.70f,  -50.0f, 27.0f}, {490.10f,   50.0f, 25.0f}, {-51.10f, -450.0f, 35.0f},
        {-51.10f, -350.0f, 35.0f}, {-51.10f, -250.0f, 35.0f}, {-51.10f, -148.5f, 14.5f, 0.61f,-26.31f,-1,1},
        {-51.10f,  -48.5f, 19.5f, -0.14f,-30.24f,-1,1}, {-51.10f,   37.5f, 22.5f, 0.52f,-17.31f,-1,1}, { 51.10f, -450.0f, 35.0f},
        { 51.10f, -344.0f, 14.0f, 0.66f,-31.94f,1,1}, { 51.10f, -250.0f, 35.0f}, { 51.10f, -146.0f, 12.0f, 0.35f,-30.36f,1,1},
        { 51.10f,  -68.5f, 16.5f, -0.40f,-10.85f,1,1}, { 51.10f,   43.0f, 13.0f, 0.27f,-21.31f,1,1}, {-364.00f, -309.8f,-33.0f},
        {-364.00f, -290.2f,-33.0f}, {-273.00f, -309.8f,-33.0f}, {-273.00f, -290.2f,-33.0f},
        {-189.00f, -309.8f,-26.0f, 0.20f,-20.32f,-1,1}, {-182.00f, -290.2f,-33.0f}, {-91.00f, -309.8f,-33.0f},
        {-106.00f, -290.2f,-18.0f, -1.28f,-7.96f,1,1}, { 91.00f, -309.8f,-33.0f}, { 74.00f, -290.2f,-16.0f, 0.01f,-6.39f,1,1},
        {204.50f, -309.8f,-10.5f, -0.35f,0.55f,-1,-1}, {182.00f, -290.2f,-33.0f}, {273.00f, -311.7f,-29.0f},
        {273.00f, -290.2f,-33.0f}, {364.00f, -309.8f,-33.0f}, {364.00f, -290.2f,-33.0f},
    };
    constexpr WalkPath neighborhoods[] = {
        {-235.90f, -450.0f, 35.0f}, {-235.90f, -350.0f, 35.0f}, {-235.90f, -250.0f, 35.0f},
        {-235.90f, -150.0f, 35.0f}, {-235.90f,  -50.0f, 35.0f}, {-235.90f,   50.0f, 35.0f},
        {219.10f, -450.0f, 35.0f}, {219.10f, -350.0f, 35.0f}, {219.10f, -250.0f, 35.0f},
        {219.10f, -150.0f, 35.0f}, {219.10f,  -50.0f, 35.0f}, {219.10f,   50.0f, 35.0f},
        {310.10f, -450.0f, 35.0f}, {306.70f, -350.0f, 32.0f}, {310.10f, -250.0f, 35.0f},
        {310.10f, -150.0f, 35.0f}, {310.10f,  -50.0f, 35.0f}, {310.10f,   50.0f, 35.0f},
        {-417.90f, -450.0f, 35.0f}, {-417.90f, -350.0f, 35.0f}, {-417.90f, -250.0f, 35.0f},
        {-417.90f, -150.0f, 35.0f}, {-417.90f,  -50.0f, 35.0f}, {-417.90f,   50.0f, 35.0f},
        {856.10f, -450.0f, 35.0f}, {856.10f, -350.0f, 35.0f}, {856.10f, -250.0f, 35.0f},
        {856.10f, -150.0f, 35.0f}, {856.10f,  -50.0f, 35.0f}, {856.10f,   50.0f, 35.0f},
        {1129.10f, -450.0f, 35.0f}, {1129.10f, -350.0f, 35.0f}, {1129.10f, -250.0f, 35.0f},
        {1129.10f, -150.0f, 35.0f}, {1129.10f,  -50.0f, 35.0f}, {1129.10f,   50.0f, 35.0f},
        {-1054.90f, -450.0f, 35.0f}, {-1054.90f, -350.0f, 35.0f}, {-1054.90f, -250.0f, 35.0f},
        {-1054.90f, -150.0f, 35.0f}, {-1054.90f,  -50.0f, 35.0f}, {-1054.90f,   50.0f, 35.0f},
        {-364.00f, -109.8f,-33.0f}, {-273.00f, -109.8f,-33.0f}, {-182.00f, -109.8f,-33.0f},
        {-91.00f, -109.8f,-33.0f}, { 91.00f, -109.8f,-33.0f}, {182.00f, -109.8f,-33.0f},
        {273.00f, -112.8f,-27.0f}, {364.00f, -109.8f,-33.0f}, {-364.00f,   90.2f,-33.0f},
        {-273.00f,   90.2f,-33.0f}, {-182.00f,   90.2f,-33.0f}, {-91.00f,   88.3f,-29.0f},
        { 91.00f,   90.2f,-33.0f}, {182.00f,   90.2f,-33.0f}, {273.00f,   90.2f,-33.0f},
        {364.00f,   90.5f,-33.0f}, {-364.00f, -409.8f,-33.0f}, {-273.00f, -409.8f,-33.0f},
        {-182.00f, -409.8f,-33.0f}, {-91.00f, -409.8f,-33.0f}, { 91.00f, -409.8f,-33.0f},
        {182.00f, -409.8f,-33.0f}, {273.00f, -409.8f,-33.0f}, {364.00f, -409.8f,-33.0f},
        {-947.10f,-1250.0f, 35.0f}, {-947.10f, -850.0f, 35.0f}, {-963.90f,  350.0f, 35.0f},
        {-963.90f,  650.0f, 35.0f}, {-963.90f, 1150.0f, 35.0f}, {-128.10f,-1250.0f, 35.0f},
        {-128.10f, -850.0f, 35.0f}, {-148.30f,  350.0f, 32.0f}, {-144.90f,  650.0f, 35.0f},
        {-144.90f, 1150.0f, 35.0f}, {326.90f,-1250.0f, 35.0f}, {326.90f, -850.0f, 35.0f},
        {310.20f,  350.0f, 35.0f}, {310.10f,  650.0f, 35.0f}, {310.10f, 1150.0f, 35.0f},
        {781.90f,-1250.0f, 35.0f}, {781.90f, -850.0f, 35.0f}, {765.10f,  350.0f, 35.0f},
        {765.10f,  650.0f, 35.0f}, {765.10f, 1150.0f, 35.0f},
    };

    constexpr XMFLOAT3 palette[] = {
        {.88f,.051f,.087f}, {.016f,.42f,.84f}, {.97f,.62f,.051f}, {.03f,.62f,.53f},
        {.59f,.113f,.49f}, {.18f,.31f,.48f}, {.92f,.79f,.66f}, {.50f,.23f,.14f},
        {.92f,.25f,.012f}, {.12f,.10f,.25f}, {.05f,.16f,.23f}, {.15f,.24f,.14f}};
    constexpr XMFLOAT3 skin[] = {{.69f,.39f,.21f},{.43f,.20f,.099f},{.88f,.54f,.34f}};
    constexpr XMFLOAT3 night{.021f,.033f,.063f}, denim{.041f,.086f,.142f}, ink{.015f,.013f,.026f};
    constexpr XMFLOAT3 ivory{.83f,.87f,.80f}, aqua{.03f,.85f,1.f}, amber{1.f,.45f,.036f};
    std::uint32_t seed=0xbe423d1bu;
    auto randomValue=[&]() {
        seed^=seed<<13;
        seed^=seed>>17;
        seed^=seed<<5;
        return seed;
    };
    auto fraction=[&]() { return float(randomValue()&65535u)/65536.f; };
    auto go=[&](WalkPath path,bool retail) {
        // Departures share a speed on each path to avoid overtaking.
        const int count=retail ? 2+int(std::abs(path.halfLength)/7.8f) : 1;
        const float offset=fraction();
        const float curb=path.curbCode();
        for(int slot=0;slot<count;++slot) {
            const float phase=(offset+float(slot)+.63f*fraction())/float(count);
            const auto type=randomValue();
            const bool pair=retail && type%9==0;
            const bool umbrella=pair || type%5<2;
            const bool courier=!umbrella && type%3==1;
            // Packed per-person data. The shader transforms the whole local
            // mesh, including a shared canopy for couples, onto one route.
            auto quad=[&](XMVECTOR a,XMVECTOR b,XMVECTOR c,XMVECTOR d,XMFLOAT3 rgb,
                          float joint=0,float glow=0) {
                Quad(m,a,b,c,d,{rgb.x,rgb.y,rgb.z,phase},
                     {curb>0 ? curb+joint+2 : joint,path.halfLength,glow,84},{path.x,path.z});
            };
            auto pos=[](float x,float y,float z){return XMVectorSet(x,y,z,0);};
            auto poster=[&](XMVECTOR point,float w,float h,XMFLOAT3 color,float joint=0,float light=0) {
                const auto x=pos(w,0,0), y=pos(0,h,0);
                quad(point-x+y,point+x+y,point+x-y,point-x-y,color,joint,light);
            };
            // Tapered frusta with shared rings across articulated sections.
            auto mantle=[&](XMVECTOR a,XMVECTOR b,float w,float d,float w1,float d1,
                            XMFLOAT3 color,float joint=0,bool close=false) {
                const auto ring=[&](int idx,float width,float depth) {
                    float a=(idx%10+.5f)*XM_2PI/10;
                    return pos(std::sin(a)*width,0,std::cos(a)*depth);
                };
                for(int i=0;i<10;++i) {
                    int j=i+1;
                    quad(a+ring(i,w,d),a+ring(j,w,d),b+ring(j,w1,d1),b+ring(i,w1,d1),color,joint);
                    if(close) quad(b+ring(i,w1,d1),b+ring(j,w1,d1),
                        b+ring(j,w1*.023f,d1*.023f),b+ring(i,w1*.023f,d1*.023f),color,joint);
                }
            };
            const float poleX=pair?-.073f:.19f;
            for(int index=0;index<=(pair?1:0);++index) {
                const bool hold=umbrella && index==0;
                const float h=.914f+.113f*fraction();
                const float dx=pair?(index==0?-.301f:.301f):0.f;
                const float stride=pair && index==1?-.104f:0.f;
                auto p=[&](float x,float y,float z){return pos(x+dx,y*h,z+stride);};
                const auto uniform=(type>>12)%3==0?amber:((type>>12)%3==1?palette[3]:palette[0]);
                const auto cloth=courier?uniform:palette[randomValue()%std::size(palette)];
                const auto shade=skin[randomValue()%std::size(skin)];
                const auto pants=randomValue()%2?denim:night;
                const auto hair=courier?uniform:(randomValue()%3?ink:palette[7]);
                const auto sole=randomValue()%4==0?ivory:ink;
                const auto trim=randomValue()%2?aqua:ivory;
                const float skirt=(!courier && randomValue()%3==0)?.62f:.765f;

                for(float side:{-1.f,1.f}) {
                    const auto boot=p(.106f*side,.099f,0), knee=p(.108f*side,.43f,.038f);
                    mantle(boot,knee,.056f,.065f,.073f,.079f,pants,side);
                    mantle(knee,p(side*.099f,.846f,0),.073f,.079f,.093f,.104f,pants,side);
                    mantle(p(.106f*side,.007f,.049f),boot,.071f,.14f,.068f,.096f,sole,side,true);

                    const bool grip=hold && side>0;
                    const float joint=grip?0:side*2;
                    const auto wrist=grip ? pos(poleX,1.143f,.22f) : p(.249f*side,.85f,.129f);
                    const auto elbow=p(.262f*side,1.045f,.023f);
                    mantle(elbow,p(.193f*side,1.358f,.053f),.061f,.064f,.085f,.093f,cloth,joint);
                    if(grip) {
                        // Bent elbow, palm towards the parasol shaft.
                        mantle(elbow,wrist,.060f,.071f,.053f,.065f,cloth);
                        poster(wrist+pos(0,0,.052f),.049f,.063f,shade);
                    } else {
                        mantle(wrist,elbow,.049f,.059f,.061f,.064f,cloth,joint);
                        poster(wrist+pos(0,-.049f,.036f),.045f,.055f,shade,joint);
                    }
                }
                const auto waist=p(0,skirt,0);
                const auto shoulder=p(0,1.335f,.045f);
                mantle(waist,shoulder,skirt<.7f?.24f:.201f,.151f,.213f,.142f,cloth);
                mantle(shoulder,p(0,1.441f,.055f),.213f,.142f,.111f,.103f,cloth,0,true);
                poster(p(0,1.311f,-.103f),.17f,.021f,trim,0,.54f);
                // Underlit faces, peaked caps or short hoods.
                mantle(p(0,1.413f,.082f),p(0,1.644f,.084f),.082f,.087f,.118f,.111f,shade);
                mantle(p(0,1.591f,.052f),p(0,1.74f,.04f),.136f,.15f,.099f,.111f,hair,0,true);
                // Folded hood rim, ribbed jacket hem and reflective piping.
                mantle(p(0,1.339f,.04f),p(0,1.451f,.032f),.18f,.122f,.14f,.14f,uniform);
                mantle(p(0,skirt-.013f,0),p(0,skirt+.037f,0),.221f,.169f,.218f,.16f,hair);
                mantle(p(0,1.557f,.072f),p(0,1.595f,.066f),.124f,.128f,.128f,.127f,night);
                for(float s:{-1.f,1.f}) {
                    poster(p(.052f*s,1.574f,.201f),.035f,.007f,trim,0,.31f);
                    mantle(p(.113f*s,.059f,.102f),p(.113f*s,.097f,.112f),
                        .069f,.11f,.071f,.086f,trim,s);
                    quad(p(.146f*s,skirt+.031f,.099f),p(.151f*s,skirt+.151f,.114f),
                         p(.072f*s,skirt+.145f,.15f),p(.069f*s,skirt+.029f,.143f),hair);
                }
                poster(p(0,1.577f,.194f),.103f,.022f,night);
                // Pant hems and shoe bindings remain on each separate ankle.
                for(float hSide:{-1.f,1.f}) {
                    mantle(p(.106f*hSide,.122f,.014f),p(.107f*hSide,.162f,.015f),
                           .075f,.084f,.079f,.079f,hair,hSide);
                    mantle(p(.106f*hSide,.176f,.012f),p(.107f*hSide,.193f,.012f),
                           .076f,.087f,.079f,.081f,uniform,hSide);
                    mantle(p(.106f*hSide,.038f,.056f),p(.107f*hSide,.056f,.052f),
                           .077f,.141f,.081f,.139f,sole,hSide);
                    const float arm=(hold && hSide>0)?0:hSide*2;
                    mantle(p(.256f*hSide,1.023f,.039f),p(.253f*hSide,1.093f,.027f),
                           .074f,.081f,.078f,.083f,uniform,arm);
                }
                mantle(p(0,.972f,0),p(0,1.013f,0),.218f,.157f,.219f,.158f,uniform);
                if(courier) {
                    // Insulated backpack with a luminous rear chevron and
                    // projecting rain peak. Both read on a rear fly-by.
                    mantle(p(0,.89f,-.251f),p(0,1.357f,-.223f),.226f,.15f,.226f,.15f,night,0,true);
                    poster(p(0,1.136f,-.407f),.212f,.182f,uniform,0,.25f);
                    for(float s:{-1.f,1.f})
                        quad(p(0,1.222f,-.414f),p(.141f*s,1.136f,-.414f),
                             p(.141f*s,1.086f,-.414f),p(0,1.172f,-.414f),ivory,0,1.4f);
                    quad(p(-.138f,1.635f,.15f),p(.138f,1.635f,.15f),
                         p(.128f,1.587f,.279f),p(-.128f,1.587f,.279f),uniform);
                } else if(!hold && (type&4u)) {
                    // Small crossbody satchel and a diagonal webbing strap.
                    mantle(p(-.088f,.771f,-.154f),p(-.081f,1.026f,-.151f),.151f,.081f,.141f,.07f,night,0,true);
                    quad(p(-.12f,1.f,-.17f),p(-.069f,1.f,-.17f),p(.193f,1.369f,-.116f),p(.139f,1.369f,-.116f),night);
                    poster(p(-.079f,.945f,-.242f),.093f,.015f,trim,0,.84f);
                }
            }
            if(umbrella) {
                const XMFLOAT3 fabric=palette[randomValue()%std::size(palette)];
                const float radius=pair?.623f:.574f;
                const auto hub=pos(0,2.238f,.006f);
                const auto shaft=pos(poleX,1.039f,.22f);
                for(auto d:{pos(.013f,0,0),pos(0,0,.013f)})
                    quad(shaft-d,shaft+d,hub+d,hub-d,ivory);
                auto spoke=[&](int index,float r,float y) {
                    const float angle=float(index)*XM_2PI/20.f;
                    return hub+pos(std::cos(angle)*radius*r,y,std::sin(angle)*radius*r);
                };
                for(int i=0;i<20;++i) {
                    const auto dye=i%2 || type%3?fabric:ivory;
                    const auto a=spoke(i,1.f,-.306f), b=spoke(i+1,1.f,-.306f);
                    const auto c=spoke(i,.57f,-.073f), d=spoke(i+1,.57f,-.073f);
                    quad(c,d,spoke(i+1,.001f,0),spoke(i,.001f,0),dye,0,.32f);
                    quad(a,b,d,c,dye,0,.21f);
                    quad(spoke(i,1.004f,-.306f),spoke(i+1,1.004f,-.306f),
                         spoke(i+1,1.012f,-.347f),spoke(i,1.012f,-.347f),dye);
                    const auto seam=pos(0,-.029f,0);
                    quad(a+seam,b+seam,b,a,ivory,0,.57f);
                }
            }
        }
    };
    for(auto path:markets) go(path,true);
    for(auto path:neighborhoods) go(path,false);
    // Additional loops use the clear promenade behind the raised kerb,
    // leaving 16m at either end for crossings, corners and signal islands.
    for(int col=-16;col<16;col++) for(int row=-15;row<15;row++) {
        if(col==-1 || col==0 || col==-6 || col==5 || col==6) continue;
        if(std::abs(col)<=10 && row>=-6 && row<=2) continue;
        if((row+3*col+90)%3!=0 || row==7 || row==8) continue;
        const float s=(col+row)%2==0?1.f:-1.f;
        go({91.f*(col+.5f)+8.03f*s,100.f*row+50,29.f},false);
    }
    for(float s:{-1.f,1.f}) for(int row=6;row<15;row++) {
        go({s*20.22f,row*100.f+49.f,27.95f},true);
        go({s*41.74f,row*100.f+50.f,34.f},true);
    }
}
} // namespace
