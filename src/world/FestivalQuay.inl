// Stationary decorations on the canal facades. Keep the bend at the
// north end open for the procession and the two eastern race lots empty.
void AppendFestivalQuay(WorldMesh& mesh) {
    using M=Matsuri;
    using V=M::V;
    using C=M::C;
    const auto first=mesh.vertices.size();
    const M m{mesh,0,0};
    constexpr C vermilion{1,.064f,.014f}, saffron{1,.32f,.033f},
        persimmon{1,.129f,.026f}, rice{1,.733f,.379f}, plum{.92f,.018f,.107f};

    // Attachment points in the gaps above and below each existing sign.
    // The z limits stop short of the projected corner signs and junctions.
    struct Span {
        float bank, from, to, height;
        int banner;
        bool doubleRow;
    };
    constexpr Span spans[]={
        {-1,-771,-729, 86,4,false}, {-1,-669,-631,111,6,false},
        {-1,-569,-531, 63,2,false}, {-1,-472,-428, 81,1,true},
        {-1,-369,-331,147, 0,true}, {-1,-271,-229,137,3,false},
        {-1,-171,-129,134, 1,false},{-1, -74, -26, 50,5,false},
        {-1,  29,  71,113, 0,true}, {-1, 129, 147,104,2,false},
        { 1,-772,-728,130, 3,true}, { 1,-672,-628,102,7,false},
        { 1,-372,-328,111, 0,true}, { 1,-271,-229,112,1,true},
        { 1,-170,-130,111, 2,true}, { 1, -70, -30,122,0,true},
        { 1,  28,  72,126, 5,false},{ 1, 129, 147, 88,6,false}
    };

    // Lathed washi, black lacquer ferrules and a narrow brass lip at
    // both ends. The underside is closed for pilots approaching from below.
    auto lamp=[&](V hook,float radius,C dye,bool pendant) {
        const V p=hook-M::Y(radius*1.63f);
        m.rod(hook,p+M::Y(radius*1.22f),.083f,M::gold,.51f,4);
        constexpr float y[]={1.30f,1.15f,1.09f,.69f,0,-.69f,-1.09f,-1.15f,-1.30f};
        constexpr float r[]={.55f,.55f,.57f,.911f,1,.911f,.57f,.55f,.55f};
        constexpr int sides=10;
        V circle[sides];
        for(int j=0;j<sides;++j) {
            float a=j*XM_2PI/sides;
            circle[j]=M::v(std::cos(a)*radius,0,std::sin(a)*radius);
        }
        auto point=[&](int i,int j) {return p+M::Y(y[i]*radius)+circle[j%sides]*r[i];};
        for(int i=0;i<8;++i) {
            const bool lip=i==1 || i==6, paper=i>=2 && i<=5;
            for(int j=0;j<sides;++j)
                m.face(point(i,j),point(i,j+1),point(i+1,j+1),point(i+1,j),
                       paper?dye:lip?M::gold:M::ink,paper?1.86f:lip?1.12f:0,
                       paper?M::Paper:lip?M::Neon:M::Metal);
        }
        for(int j=0;j<sides/2-1;++j) {
            int k=sides-1-j;
            m.face(point(0,j),point(0,k),point(0,k-1),point(0,j+1),M::ink);
            m.face(point(8,j+1),point(8,k-1),point(8,k),point(8,j),M::ink);
        }
        if(!pendant) return;
        V end=p-M::Y(radius*1.29f);
        m.rod(end,end-M::Y(.54f),.15f,M::gold,1.44f,6);
        for(int j=-1;j<=1;++j) {
            const V base=end-M::Y(.5f)+M::Z(.12f*j);
            const V tip=base+M::v(-.19f,-(j?1.33f:1.84f),.36f*j+.14f);
            const V e=M::Z(.089f)+M::X(.061f);
            m.face(base-e,base+e,tip+e*1.6f,tip-e*1.6f,j?vermilion:rice,1.03f,M::Membrane);
        }
    };

    // Summer festival, brocade carp festival, cherry blossoms, taiko,
    // moon viewing, night market, fireworks and the star festival.
    constexpr int words[][4]={{0,1,2,3},{4,5,6,-1},{13,14,15,-1},{16,17,18,-1},
                              {23,22,-1,-1},{10,11,-1,-1},{19,20,-1,-1},{9,6,3,-1}};
    auto nobori=[&](V post,float side,float width,int text) {
        // Blades project obliquely so a pilot flying along either bank
        // can read the vertical script. Reverse the U axis on the back.
        const V right=M::v(.8f,0,-side*.6f);
        const V front=XMVector3Cross(M::Y(),right);
        const V across=right*(width*.5f);
        const V top=post-right*(side*(width*.5f+.23f));
        const C dye=text==0?M::pearl:text==2?C{1,.43f,.58f}:text==3?M::cyan:rice;
        const int count=words[text][3]>=0?4:words[text][2]>=0?3:2;
        const V bottom=top-M::Y(width*count);
        m.rod(top-across*1.19f,top+across*1.19f,.166f,M::gold,.81f,6);
        for(int k=0;k<count;++k) {
            const V at=top-M::Y((k+.5f)*width);
            for(float face:{-1.f,1.f})
                m.tile(at+front*(face*.044f),across*face,M::Y(width*.5f),dye,2.41f,
                       M::Style(M::Brush+words[text][k]));
        }
        // The lower hem carries a plum-blossom mon on a contrasting field.
        const float h=width*.342f;
        const V heart=bottom-M::Y(h);
        m.tile(heart,across,M::Y(h),text==2?M::navy:M::wine,.68f,M::Brocade);
        m.rod(bottom-across,bottom+across,.079f,M::gold,.95f,5);
        for(float face:{-1.f,1.f}) {
            const V centre=heart+front*(.051f*face);
            for(int j=0;j<5;++j) {
                const float a=XM_2PI*j/5;
                const V radial=(right*std::sin(a)+M::Y(std::cos(a)))*h;
                const V edge=(right*std::cos(a)-M::Y(std::sin(a)))*(h*.31f);
                m.face(centre+radial*.07f,centre+radial*.51f+edge,centre+radial*.86f,
                       centre+radial*.51f-edge,rice,1.37f,M::Petal);
            }
        }
        const V hem=heart-M::Y(h);
        m.rod(hem-across*1.07f,hem+across*1.07f,.127f,vermilion,1.72f,6);
        for(float s:{-1.f,1.f}) {
            V end=hem+across*(s*.84f);
            m.rod(end,end-M::Y(.37f),.098f,M::gold,.87f,4);
            m.tile(end-M::Y(.91f),right*.139f,M::Y(.55f),plum,1.17f,M::Membrane);
        }
    };

    for(const Span& span:spans) {
        const float side=span.bank, length=span.to-span.from;
        const bool shortRun=length<30;
        const float x=side*52.f;
        const int lamps=shortRun?4:length>46?11:9;
        for(int i=0;i<2;++i) {
            const V corner=M::v(x,span.height,i?span.to:span.from);
            // Cantilever brackets and braces extend into the tower skins.
            const V wall=corner+M::X(side*33);
            m.rod(corner,wall,.29f,M::ink,0,6);
            m.rod(corner+M::Y(.23f),wall+M::Y(.23f),.08f,saffron,.82f,4);
            m.rod(corner-M::Y(.31f),wall-M::Y(8),.202f,M::ink,0,5);
            m.rod(corner-M::Y(span.doubleRow?7.f:2.f),corner+M::Y(3.05f),.191f,M::gold,.42f,6);
            m.orb(corner+M::Y(3.16f),.42f,.69f,.42f,rice,1.68f,M::Paper,M::Fixed,6,4);
            if(shortRun && i) continue;
            const int word=i?(span.banner+3)%8:span.banner;
            const float width=shortRun || span.height<60?2.84f:i?3.45f:4.66f;
            nobori(corner+M::Y(2.31f),side,width,word);
        }
        for(int row=0;row<=(span.doubleRow?1:0);++row) {
            const int count=lamps+row;
            const float drop=shortRun?1.68f:row?4.97f:3.48f;
            const float radius=shortRun?1.07f:row?1.09f:1.41f;
            // Every hook is a vertex of the cable. The lower row bows
            // slightly further towards the water and hangs half a pitch off.
            auto anchor=[&](int j) {
                const float u=float(j)/(count+1), sag=4*u*(1-u);
                return M::v(x-side*sag*(row?1.43f:.56f),
                            span.height-5.65f*row-drop*sag,span.from+u*length);
            };
            for(int j=1;j<=count+1;++j) {
                const V hook=anchor(j);
                m.rod(anchor(j-1),hook,row?.083f:.113f,row?M::ink:M::gold,row?0:.74f,4);
                if(j>count) continue;
                const int k=(j+span.banner+row)%6;
                const bool featured=2*j==count+1;
                const C dye=featured?rice:k==1?plum:k==3?rice:k==4?persimmon:vermilion;
                lamp(hook,radius*(featured?1.22f:1.f),dye,featured || (!row && j%3==0));
            }
        }
    }
    // Keep all vertices in world space, with the same material encoding
    // as the mobile floats. None of the earlier traffic joins this pass.
    for(auto i=first;i<mesh.vertices.size();++i) mesh.vertices[i].extra.w=87.f;
}
