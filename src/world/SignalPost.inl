    // Local route number in enamel. The left stop on a corridor uses the
    // same two-digit code as the one serving the opposite platform.
    void routePanel(const ShopFront& f,int route,V hue) {
        constexpr unsigned glyph[]={63,6,91,79,102,109,125,7,127,111};
        constexpr UV offsets[]={{0,1},{1,.5f},{1,-.5f},{0,-1},{-1,-.5f},{-1,.5f},{0,0}};
        const auto ink=neon({.92f,.82f,.53f},1.58f);
        const auto led=neon(hue*.91f,1.59f);
        plate(f.at(0,0),f.u*.426f,Y*.401f,carbon);
        plate(f.at(0,.348f,.011f),f.u*.425f,Y*.049f,led);
        plate(f.at(0,-.341f,.011f),f.u*.425f,Y*.027f,bronze);
        for(int digit=0;digit<2;++digit) {
            const unsigned strokes=glyph[digit?route%10:route/10];
            for(unsigned i=0;i<7;++i) {
                if(!(strokes&(1u<<i)))continue;
                const V p=f.at((digit?.18f:-.18f)+offsets[i].x*.116f,offsets[i].y*.23f-.021f,.021f);
                const bool bar=offsets[i].x==0;
                plate(p,f.u*(bar?.097f:.021f),Y*(bar?.021f:.091f),ink);
            }
        }
    }

    // Four shared rims carry the rolled metal visor. The three lens quads
    // stay 49 cm across so tag 31 can apply its radial mask in metre UVs.
    void trafficVisor(V center,V right,V axis) {
        constexpr UV arch[]={{-.277f,.062f},{-.176f,.248f},{.176f,.248f},{.277f,.062f}};
        const auto first=std::uint32_t(mesh->vertices.size());
        for(unsigned i=0;i<4;++i) {
            const V offset=right*arch[i].x+Y*arch[i].y;
            const V v=center+offset;
            vertex(v,unit(offset),{float(i)*.18f,0},carbon);
            vertex(v-axis*(.18f+arch[i].y*.39f),unit(offset-axis*.058f),{float(i)*.18f,.24f},alloy);
            if(i==0)continue;
            const auto k=first+(i-1)*2;
            mesh->indices.insert(mesh->indices.end(),{k,k+2,k+1,k+1,k+2,k+3});
        }
    }

    // Hexagonal cast shoe flares over the post anchors. Its undercut,
    // waist and cap share vertices, including the longitudinal seam.
    void mastShoe(V base,V right,V axis) {
        constexpr float radius[]={.278f,.274f,.202f,.198f,.149f};
        constexpr float height[]={.006f,.122f,.176f,.582f,.627f};
        constexpr Material metal[]={carbon,alloy,bronze,bronze,pearl};
        const auto first=std::uint32_t(mesh->vertices.size());
        for(unsigned j=0;j<6;++j) {
            const float t=XM_2PI*(float(j)+.5f)/6.f;
            const V direction=right*std::cos(t)+axis*std::sin(t);
            for(unsigned k=0;k<5;++k) {
                const V n=unit(direction+Y*(k==1 || k==4?.575f:.093f));
                vertex(base+Y*height[k]+direction*radius[k],n,{float(j)*.197f,height[k]},metal[k]);
                if(!k)continue;
                const auto i=first+5*j+k,b=first+5*((j+1)%6)+k;
                mesh->indices.insert(mesh->indices.end(),{i-1,i,b,i-1,b,b-1});
            }
        }
    }

    void trafficMast(V base,V right,V axis,bool across,bool lit,bool stop,int route,V shade) {
        const V head=base+Y*4.18f;
        const V lamp{1,.57f,.246f};
        mastShoe(base,right,axis);
        block(base+Y*1.76f,right*.102f,Y*1.8f,axis*.117f,alloy);
        block(head,right*.346f,Y*.912f,axis*.219f,carbon);
        // The metal rear plate and reflective bands remain visible from
        // the outbound lane. Lens phase is shared with the traffic shader.
        for(float s:{-1.f,1.f}) {
            plate(base+axis*(.128f*s)+Y*.736f,right*(-.104f*s),Y*.07f,neon(shade*.73f,1.45f));
        }
        plate(head+axis*.232f,right*-.266f,Y*.807f,alloy);
        constexpr V hues[]={mint,gold,coral};
        constexpr float phase[]={0.f,2.f,1.f};
        for(int k=0;k<3;++k) {
            const V center=head-axis*.232f+Y*((k-1)*.562f);
            plate(center,right*.245f,Y*.245f,{hues[k],.32f,.07f,phase[k]+(across?3.f:0.f),31});
            trafficVisor(center,right,axis);
        }
        const V label=base+Y*2.78f-axis*.124f;
        if(stop) {
            routePanel({label,right,axis*-1.f},route,shade);
            plate(label+axis*.015f,right*-.426f,Y*.401f,bronze);
        } else {
            // Wayfinding stripe on the far side of the cabinet.
            plate(head+axis*.247f+Y*.628f,right*-.269f,Y*.058f,neon(shade*.64f,1.32f));
        }
        if(!lit)return;
        // High, short arms stop above the gutter. Nothing hangs across the
        // driving lane or the centre of the flight corridor.
        const V elbow=base+Y*5.19f;
        const V end=elbow-right*1.334f+Y*.72f;
        beam(elbow-Y*.206f,end,.087f,.081f,pearl);
        block(end,right*.602f,Y*.106f,axis*.217f,alloy);
        plate(end-Y*.12f,right*.534f,axis*-.18f,neon(lamp*.68f+shade*.32f,2.83f));
        for(float s:{-1.f,1.f})
            plate(end+axis*(s*.228f),right*(-s*.57f),Y*.052f,neon(shade,1.86f));
    }
