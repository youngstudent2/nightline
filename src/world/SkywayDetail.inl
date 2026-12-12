    // Structural bays are measured from the existing deck centreline. Keep
    // the underside inside the depth of the transverse clamps and leave the
    // original tunnel envelope and collision prisms untouched.
    void skywayBays(V a,V b,float halfWidth,V color,bool rail,bool quay) {
        const V forward=unit(b-a), right=cross(Y,forward);
        const int count=std::max(1,int(norm(b-a)/11.f));
        const float pitch=norm(b-a)/count;
        const V route=color*.71f+ice*.29f;
        const Material stripe=neon(route,1.38f);
        const Material amber=neon(gold,1.42f);
        const Material inset{{.057f,.093f,.136f},.39f,.57f,0,1};
        for(int j=0;j<count;++j) {
            const V p=a+forward*((j+.5f)*pitch);
            const float k=pitch*.5f;
            const bool service=j%4==1;
            const V beamEnd=p+forward*(k-.33f);
            // Cross-ties, stiffeners and recessed work lights are visible
            // from the low route over the water and along the west ramp.
            const V rib=beamEnd-Y*1.526f;
            block(rib,right*(halfWidth-.79f),Y*.131f,forward*.193f,alloy);
            block(rib-Y*.151f,right*(halfWidth-.87f),Y*.054f,forward*.357f,pearl);
            block(p-Y*1.486f,right*.78f,Y*.123f,forward*(k-.86f),carbon);
            plate(p-Y*1.624f,right*.429f,forward*(-(service?1.74f:3.21f)),
                  service?amber:neon(ice*.72f,1.49f));
            for(float s:{-1.f,1.f}) {
                const V n=right*s,u=forward*s;
                const V deckSide=p+n*halfWidth;
                const V web=deckSide+n*.548f+Y*.278f;
                const V guide=deckSide+n*.653f;
                const V pivot=deckSide+forward*(k-.33f);
                // Box girder web with diagonal stiffeners, a keyed shear
                // joint and a lit identification mark on each outer flange.
                plate(web,u*(k-.164f),Y*.641f,inset);
                const V joint=pivot+n*.361f;
                block(joint,right*.293f,Y*1.23f,forward*.154f,pearl);
                for(float edge:{-1.f,1.f}) {
                    V start=web+n*.063f-Y*.522f+u*(edge*(k-.61f));
                    V end=web+n*.063f+Y*.511f+u*(edge*.21f);
                    beam(start,end,.082f,.099f,j%2==0?bronze:alloy);
                }
                plate(guide+Y*.91f,u*(k-.49f),Y*.065f,stripe);
                plate(guide-Y*.285f,u*(k-.64f),Y*.047f,j%3?alloy:amber);
                if(rail) {
                    // Window dividers sit between the existing diagonal
                    // braces. Thin illuminated returns frame the glass.
                    const V frame=pivot+Y*5.18f-n*.178f;
                    block(frame,right*.39f,Y*2.82f,forward*.151f,carbon);
                    plate(frame+n*.404f,u*.073f,Y*2.43f,service?amber:stripe);
                    block(deckSide+Y*7.84f-n*.261f,right*.423f,Y*.178f,forward*(k-.146f),alloy);
                    plate(deckSide+Y*8.37f+n*.054f,u*(k-.55f),Y*.128f,stripe);
                    // Roof equipment is flush with the raised expansion
                    // cover. Space the grilles differently on the tramway.
                    const float x=halfWidth*(quay?.479f:.56f);
                    V roof=p+n*x+Y*8.917f;
                    const float w=halfWidth*.274f;
                    block(roof,right*w,Y*.081f,forward*(k-.62f),inset);
                    for(int i=-2;i<=2;++i) {
                        const V slat=roof+forward*(i*1.72f)+Y*.103f;
                        plate(slat,right*(w*.94f),forward*.38f+Y*.071f,
                              i==0 && service?bronze:alloy);
                    }
                    plate(roof+n*(w*.828f)+Y*.182f,right*.079f,forward*(k-.94f),
                          service?neon(ice*.65f,1.3f):pearl);
                } else {
                    // Energy-absorbing guard plates, light shields and
                    // flush road studs. Leave the widths of both lanes clear.
                    const V lamp=deckSide+Y*4.43f;
                    block(lamp+Y*.297f,right*.742f,Y*.074f,forward*.453f,alloy);
                    block(lamp-Y*.403f,right*.475f,Y*.122f,forward*.35f,carbon);
                    plate(lamp+n*.701f,u*.201f,Y*.119f,s>0?amber:stripe);
                    const V bumper=guide+Y*1.51f;
                    for(int i=-1;i<=1;++i) {
                        const V pad=bumper+u*(i*pitch*.308f);
                        block(pad-n*.103f,right*.155f,Y*.208f,forward*(pitch*.142f),inset);
                        plate(pad+n*.062f,u*(pitch*.106f),Y*.044f,i?pearl:stripe);
                    }
                    const V railLamp=p-n*(-halfWidth+1.49f)+Y*1.514f;
                    plate(railLamp,right*.093f,forward*.239f,amber);
                    if(service) {
                        const V hint=p+Y*1.504f+n*(halfWidth*.43f);
                        for(float r:{-1.f,1.f})
                            plate(hint+right*(r*.384f),right*.147f,forward*(s*.81f)-right*(r*.39f),
                                  Material{{.69f,.737f,.78f},.31f,.09f,.25f,30});
                    }
                }
            }
        }
    }

    // Shear keys and enclosed drain chases on the rectangular road piers.
    // Cylindrical canal-tram pier shoes are modelled separately in tramPier.
    void skywayPier(V foot,V forward,V right,float h,float halfWidth,V color) {
        const float width=.38f*halfWidth;
        const V base=foot-Y*h;
        const float shoulder=h*.498f;
        for(float t:{.38f,shoulder}) {
            const V ring=base+Y*t;
            block(ring,right*(width+.13f),Y*.33f,forward*2.13f,alloy);
            block(ring+Y*.237f,right*(width+.174f),Y*.067f,forward*2.166f,bronze);
        }
        for(float s:{-1.f,1.f}) {
            const V normal=forward*s;
            const V u=right*(-s);
            const V panel=base+normal*2.f+Y*(shoulder*.50f+.29f);
            const float extent=shoulder*.408f;
            block(panel+normal*.044f,right*(width*.47f),Y*extent,forward*.087f,pearl);
            plate(panel+normal*.151f,u*(width*.431f),Y*(extent*.93f),carbon);
            for(int j=-2;j<=2;++j) {
                const V vent=panel+normal*.168f+Y*(j*extent*.32f);
                plate(vent,u*(width*.358f),Y*.107f,j%2?alloy:neon(color*.68f,1.41f));
            }
            for(float edge:{-1.f,1.f}) {
                const V pipe=panel+u*(edge*width*.743f)+normal*.109f;
                block(pipe,right*.143f,Y*(extent*1.08f),forward*.128f,bronze);
                plate(pipe+normal*.135f,u*.057f,Y*(extent*.65f),neon(ice*.71f,1.14f));
            }
        }
    }

    // Inset tide gates and ladder bays between the canal lamps. The main
    // drains alternate with smaller louvred sluices and water-level strips.
    void seawallBay(V lamp,float side,V tint,int index) {
        const V n=X*(-side),u=Z*(-side);
        const V wall{42.196f*side,2.08f,lamp.z-10.f};
        const Material band=neon(tint*.58f+ice*.16f,1.46f);
        const Material hazard=neon(gold*.78f,1.42f);
        const bool intake=(index%3)==1;
        // Retaining panels, skirting and a projecting rain collector.
        block(wall-n*.071f,u*7.89f,Y*1.367f,n*(-.136f),deck);
        for(float s:{-1.f,1.f}) {
            const V runner=wall+Y*(s*1.305f)+n*.151f;
            block(runner,u*7.97f,Y*.117f,n*(-.13f),s<0?alloy:bronze);
            if(s>0) plate(runner+n*.14f,u*7.51f,Y*.042f,band);
            const V stop=wall+u*(s*7.15f)+n*.295f;
            block(stop,u*.345f,Y*1.58f,n*(-.248f),carbon);
            for(int j=-1;j<=1;++j)
                plate(stop+n*.26f+Y*(j*.74f),u*.28f,Y*.132f+u*.074f,j?hazard:pearl);
        }
        const float cover=intake?4.56f:3.19f;
        const V drain=wall-u*1.23f+n*.164f;
        block(drain,u*cover,Y*.924f,n*(-.122f),carbon);
        for(int i=-3;i<=3;++i) {
            const V slat=drain+n*.115f+Y*(i*.242f);
            const V lip=slat+n*.229f-Y*.122f;
            const V span=u*(cover*.947f);
            face(slat-span,slat+span,lip+span,lip-span,i==3?bronze:alloy);
            plate(lip,span,Y*.041f,(i+index)%5==0?band:pearl);
        }
        for(float s:{-1.f,1.f}) {
            const V post=drain+u*(s*cover*.69f)+n*.31f;
            block(post,u*.078f,Y*.993f,n*(-.091f),alloy);
            plate(post+n*.097f,u*.044f,Y*.647f,band);
        }
        const V access=wall+u*5.13f+n*.597f;
        for(float s:{-1.f,1.f})
            block(access+u*(s*.492f),u*.083f,Y*1.611f,n*(-.078f),bronze);
        for(int j=-3;j<=3;++j)
            block(access+Y*(j*.457f),u*.489f,Y*.073f,n*(-.077f),j==3?hazard:pearl);
        // Two heavy shoes hold the cable ladder off the damp concrete.
        for(float s:{-1.f,1.f}) {
            const V shoe=access+Y*(s*1.39f)-n*.284f;
            block(shoe,u*.687f,Y*.096f,n*(-.301f),alloy);
        }
    }
