    // Kit assembled directly into the parent lot mesh. Local axes are screen
    // right, up and OUT of the unit, towards a person standing on the kerb.
    struct ShopFront {
        V foot, u, n;
        V at(float x, float y, float out = 0) const { return foot + u * x + Y * y + n * out; }
    };

#include "NightArcade.inl"

    static V shopHue(int tenant) {
        // Same tenancy order as the fascia, wall poster and projecting blade.
        constexpr V colours[] = {
            {1,.095f,.024f}, {1,.34f,.035f}, {.04f,.68f,1}, {1,.16f,.036f},
            {.46f,1,.36f}, {.037f,1,.68f}, {1,.032f,.013f}, {1,.52f,.092f},
            {.014f,.94f,.41f}, {1,.7f,.064f}, {.063f,.57f,1}, {.32f,.21f,1},
            {1,.145f,.45f}, {1,.034f,.091f}, {.99f,.53f,.13f}, {.68f,1,.043f}
        };
        return colours[tenant];
    }

#include "ShopProps.inl"
#include "NeonTubes.inl"
#include "RetailFixtures.inl"

    void marketGuest(V floor, V forward, V dye, bool cook, bool seated = false,
                     const V* soup = nullptr) {
        const V arm=cross(forward,Y);
        const float seat=seated?-.34f:0.f;
        const float lean=cook?.083f:seated?.117f:.047f;
        const int look=std::abs(int(floor.x*28.7f+floor.z*41.3f))%9;
        auto local=[&](float x,float y,float z) { return floor+arm*x+Y*(y+seat)+forward*z; };
        auto cloth=[](V rgb) { return neon(rgb,1.23f); };
        const auto sole=cloth({.016f,.013f,.025f});
        const auto pant=cloth((look%3==0)?V{.058f,.069f,.087f}:V{.025f,.044f,.084f});
        const auto skin=cloth(look%2 ? V{.572f,.253f,.14f}:V{.69f,.36f,.184f});
        const auto hair=cloth(look%4==0 ? V{.152f,.064f,.038f}:V{.031f,.025f,.042f});
        const auto jacket=cloth(cook ? V{.76f,.69f,.52f}:dye*.43f);
        const auto trim=cloth(cook?dye*.55f:V{.70f,.72f,.678f});
        const auto bib=cloth(cook?V{.035f,.095f,.161f}:V{.13f,.049f,.021f});
        auto patch=[&](float x,float y,float z,float w,float h,Material m) {
            plate(local(x,y,z),arm*w,Y*h,m);
        };
        const V grip=cook ? local(-.243f,1.327f,.38f) : local(-.271f,1.565f,.364f);
        // A boot, articulated shin and thigh keep the foot on the paving
        // in both the seated and standing poses.
        for(float s:{-1.f,1.f}) {
            const V heel=floor+arm*(s*.097f)+forward*(seated?.39f:s*.093f);
            const V knee=floor+arm*(s*.112f)+Y*.418f+forward*(seated?.34f:s*.038f);
            const V hip=local(s*.094f,.819f,-.012f);
            if(cook) {
                stallBand(heel,hip,arm,.078f,.098f,.115f,.124f,pant,10);
            } else {
                stallBand(heel+forward*.047f,heel+Y*.096f+forward*.027f,arm,.09f,.143f,.084f,.112f,sole,12,true);
                stallBand(heel+Y*.073f,knee,arm,.068f,.076f,.084f,.093f,pant,12);
                stallBand(knee,hip,arm,.084f,.094f,.10f,.115f,pant,12);
            }
            // Rubber toe cap, welt, turned hem and a reflective boot stripe.
            stallBand(heel+Y*.014f+forward*.071f,heel+Y*.046f+forward*.07f,arm,.099f,.16f,.095f,.159f,sole,12,true);
            stallBand(heel+Y*.046f+forward*.074f,heel+Y*.098f+forward*.038f,arm,.098f,.153f,.089f,.116f,bib,12,true);
            stallBand(heel+Y*.096f,heel+Y*.141f,arm,.094f,.105f,.092f,.102f,trim,12,true);
            stallBand(heel+Y*.136f,heel+Y*.183f,arm,.094f,.106f,.09f,.096f,pant,12,true);
            const V shoulder=local(.17f*s,1.341f,lean);
            const bool raised=s<0 && (cook || soup);
            const V elbow=raised ? local(-.318f,cook?1.125f:1.237f,lean+.074f)
                                 : local(.25f*s,soup?1.202f:1.083f,lean+.063f);
            const float lift=cook?-.027f:seated?.024f:s*.072f;
            const V wrist=raised ? grip-forward*.047f-Y*.013f :
                          soup ? local(.203f,1.225f,.314f) :
                          local(.171f*s,1.154f+lift,lean+(seated?.40f:.28f));
            stallBand(elbow,shoulder,arm,.076f,.071f,.098f,.096f,jacket,12,true);
            stallBand(elbow,wrist,arm,.078f,.074f,.052f,.054f,cook?skin:jacket,12,raised);
            if(raised) {
                stallBand(elbow+Y*.023f,elbow-Y*.027f,arm,.081f,.077f,.079f,.074f,jacket,10);
                stallBand(elbow-Y*.027f,elbow-Y*.059f,arm,.079f,.074f,.048f,.044f,jacket,10,true);
            }
            stallBand(wrist,wrist+forward*.087f+Y*.018f,arm,.058f,.063f,.042f,.044f,skin,10,true);
            const V cuff=wrist+(elbow-wrist)*.22f;
            stallBand(cuff,cuff+(wrist-cuff)*.78f,arm,.075f,.079f,.068f,.064f,trim,13,true);
            stallBand(shoulder-Y*.065f,shoulder+Y*.03f,arm,.112f,.109f,.087f,.097f,jacket,12,true);
            stallBand(wrist+forward*.025f-arm*(s*.04f),wrist+forward*.067f+Y*.053f-arm*(s*.057f),arm,.022f,.026f,.017f,.021f,skin,9,true);
            const V ear=local(.109f*s,1.558f,lean+.037f);
            stallBand(ear-Y*.037f,ear+Y*.034f,arm,.018f,.023f,.019f,.027f,skin,10,true);
            if(!cook && look%2)
                stallBand(ear-Y*.061f,ear-Y*.028f,arm,.014f,.014f,.009f,.01f,trim,9,true);
        }
        // Corded collar, waist sash, stitched edge and a separate wind flap.
        stallBand(local(0,.773f,0),local(0,.812f,.002f),arm,.244f,.188f,.238f,.186f,trim,16,true);
        stallBand(local(0,.956f,.022f),local(0,1.02f,lean*.46f),arm,.22f,.172f,.215f,.162f,bib,16,true);
        stallBand(local(0,1.381f,lean),local(0,1.45f,lean+.012f),arm,.165f,.152f,.136f,.131f,trim,16,true);
        stallBand(local(0,1.432f,lean+.011f),local(0,1.457f,lean+.015f),arm,.148f,.142f,.14f,.136f,bib,16,true);
        for(float x:{-.072f,.072f}) for(int h=0;h<3;++h) {
            V button=local(x,1.098f+.097f*h,lean*(.68f+.15f*h)+.157f);
            stallBand(button,button+forward*.012f,arm,.013f,.013f,.011f,.011f,bronze,8,true);
        }
        stallBand(local(0,.744f,0),local(0,1.022f,lean*.50f),arm,.239f,.181f,.198f,.143f,jacket,15);
        stallBand(local(0,1.022f,lean*.50f),local(0,1.315f,lean),arm,.198f,.143f,.251f,.171f,jacket,15);
        stallBand(local(0,1.315f,lean),local(0,1.416f,lean),arm,.251f,.171f,.143f,.122f,jacket,14,true);
        const V neck=local(0,1.41f,lean+.017f);
        stallBand(neck,neck+Y*.093f,arm,.078f,.076f,.073f,.073f,skin,12);
        // Slanted jaw, temples and a hairline separate the face from the
        // hood. Eyes and a brow sit on the forward facet.
        const V chin=local(0,1.458f,lean+.074f);
        const V brow=local(0,1.612f,lean+.062f);
        stallBand(chin,brow,arm,.082f,.081f,.111f,.119f,skin,18);
        stallBand(brow-Y*.015f,brow+Y*.108f-forward*.019f,arm,.123f,.146f,.104f,.110f,hair,16,true);
        if(cook || soup) {
            const auto white=neon({1,.895f,.724f},1.49f);
            for(float s:{-1.f,1.f}) {
                const V tangent=arm-forward*(s*.49f);
                const V eye=local(s*.044f,1.563f,lean+.166f);
                plate(eye,tangent*.020f,Y*.012f,white);
                plate(eye+forward*.002f-Y*.003f-tangent*(s*.005f),tangent*.011f,Y*.010f,sole);
                plate(eye+forward*.004f+Y*.001f-tangent*(s*.009f),tangent*.0035f,Y*.0035f,white);
                plate(eye+Y*.023f+forward*.006f,tangent*.025f+Y*(s*(cook?.005f:-.004f)),Y*.005f,hair);
                if(!cook) {
                    const V corner=local(.016f*s,1.504f,lean+.164f);
                    plate(corner,arm*.016f+Y*(s*.005f)-forward*(s*.002f),Y*.004f,
                          cloth({.235f,.044f,.016f}));
                }
            }
        } else {
            for(float s:{-1.f,1.f}) patch(.048f*s,1.573f,lean+.174f,.016f,.009f,sole);
        }
        stallBand(brow+Y*.082f-forward*.019f,brow+Y*.126f-forward*.012f,arm,.114f,.121f,.059f,.064f,hair,16,true);
        if(!cook) {
            const V nape=brow-forward*.102f;
            stallBand(nape-Y*.112f,nape+Y*.044f,arm,.086f,.047f,.107f,.055f,hair,16,true);
            for(float x:{-.094f,.094f}) {
                const auto fringe=brow+arm*x+forward*.058f;
                stallBand(fringe-Y*.073f,fringe+Y*.062f,arm,.013f,.029f,.043f,.043f,hair,12,true);
            }
        }
        if(!cook && !soup) patch(0,1.598f,lean+.183f,.094f,.012f,hair);
        if(cook) {
            // Double-breasted chef jacket, apron and tied head cloth.
            const V top=brow+Y*.155f;
            stallBand(brow+Y*.023f,top,arm,.141f,.159f,.163f,.148f,jacket,16,true);
            patch(0,1.649f,lean+.226f,.099f,.018f,trim);
            patch(0,1.507f,lean+.178f,.092f,.038f,cloth(ice*.73f));
            for(float h:{1.499f,1.516f})
                patch(0,h,lean+.18f,.081f,.003f,cloth(ice*.45f));
            plate(local(0,1.025f,lean+.142f),arm*.145f,Y*.294f+forward*.041f,bib);
            patch(0,1.151f,lean+.17f,.065f,.041f,trim);
            for(float s:{-1.f,1.f})
                plate(local(s*.082f,1.342f,lean+.143f),arm*.016f,Y*.084f+forward*-.029f,bib);
            patch(0,.963f,lean+.121f,.197f,.019f,trim);
            // Tip the open cup towards the street, above the far rim of the wok.
            const V cup=local(.228f,1.468f,.86f);
            const V up=unit(Y+forward*.49f);
            const V shaft=unit(cup-grip);
            const auto silver=neon({.68f,.87f,1},1.74f);
            const auto gleam=neon({.94f,1,1},2.54f);
            beam(grip-shaft*.14f,grip+shaft*.119f,.024f,.024f,cloth({.24f,.043f,.012f}));
            beam(grip+shaft*.113f,grip+shaft*.153f,.025f,.025f,neon(gold,1.62f));
            beam(grip+shaft*.149f,cup-shaft*.067f,.015f,.018f,silver);
            beam(grip+shaft*.153f+Y*.016f,cup-shaft*.07f+Y*.016f,.014f,.004f,gleam);
            stallBand(cup-up*.072f,cup-up*.074f,arm,.035f,.033f,.035f,.033f,pearl,14,true);
            stallBand(cup-up*.072f,cup-up*.039f,arm,.035f,.033f,.079f,.071f,
                      neon({.12f,.27f,.43f},1.33f),14);
            stallBand(cup-up*.039f,cup,arm,.079f,.071f,.098f,.088f,silver,14);
            const V lip=cup+up*.012f;
            const V depth=cross(up,arm);
            stallBand(cup,lip,arm,.098f,.088f,.10f,.09f,gleam,14);
            stallBand(lip,cup-up*.022f,arm,.087f,.077f,.054f,.047f,
                      neon({.135f,.283f,.399f},1.28f),14);
            stallBand(cup-up*.023f,cup-up*.021f,arm,.054f,.047f,.056f,.048f,
                      neon({.041f,.136f,.221f},1.28f),14,true);
            auto edge=[&](int k,float inset) {
                const float theta=XM_PI*(2*k+1)/14.f;
                return lip+arm*((.10f-inset)*std::cos(theta))+depth*((.09f-inset)*std::sin(theta));
            };
            for(int i=0;i<14;++i)
                face(edge(i,0),edge(i+1,0),edge(i+1,.013f),edge(i,.013f),gleam);
        } else {
            const V back=local(0,1.245f,lean-.16f);
            stallBand(back-Y*.10f,back+Y*.163f,arm,.097f,.068f,.196f,.106f,cloth(dye*.217f),14,true);
            if(look%3==0) {
                const V tie=brow-forward*.105f;
                stallBand(tie-Y*.176f-forward*.08f,tie,arm,.065f,.05f,.081f,.074f,hair,12);
            } else if(look%3==1) {
                plate(brow+forward*.124f+Y*.043f,arm*.112f,forward*-.091f,jacket);
            }
            if(soup) {
                const V bite=*soup+Y*.212f-forward*.018f;
                const V along=unit(bite-grip);
                const V split=unit(Y-along*along.y);
                for(float s:{-1.f,1.f}) {
                    const V tip=bite+along*.038f+split*(s*.007f);
                    const V end=grip-along*.147f+split*(s*.034f);
                    const V joint=end+(tip-end)*.29f;
                    beam(end,joint,.010f,.010f,neon({.62f,.055f,.014f},1.41f));
                    beam(joint,tip,.0075f,.0075f,neon({1,.67f,.315f},1.55f));
                    beam(end,end+(tip-end)*.042f,.011f,.011f,neon(gold,1.83f));
                }
                // Shared cross-sections keep the strands continuous around each bend.
                const V across=unit(cross(Y,along));
                const V run=unit(cross(across,Y));
                for(int k=-2;k<=2;++k) {
                    const float phase=float(k)*1.33f;
                    const auto pasta=neon(k%2?V{1,.41f,.037f}:V{1,.718f,.195f},1.72f);
                    const V top=bite+along*(k*.014f)+Y*.006f;
                    const V root=*soup+run*(k*.023f)-Y*.006f;
                    auto curve=[&](float t) {
                        const float bend=std::sin(XM_PI*t);
                        return top+(root-top)*t+run*(bend*.012f*std::sin(phase+9*t))+
                               across*(bend*(.017f+.014f*std::cos(phase+7*t)));
                    };
                    const V ring[]={run*.007f,across*.007f,run*(-.007f),across*(-.007f)};
                    V a=top;
                    for(int j=1;j<=9;++j) {
                        const V b=curve(float(j)/9.f);
                        for(int i=0;i<4;++i) {
                            const V p=ring[i],q=ring[(i+1)%4];
                            face(a+q,a+p,b+p,b+q,pasta);
                        }
                        a=b;
                    }
                }
            } else if(!seated) {
                // Woven sling and satchel, on the visible back of the guest.
                const V bag=local(-.096f,.928f,-.162f);
                plate(back-Y*.131f-forward*.095f,arm*-.022f,Y*.283f+arm*.165f,trim);
                block(bag,arm*.141f,Y*.114f,forward*-.082f,bib);
                plate(bag-forward*.091f,arm*-.113f,Y*.012f,trim);
                patch(.176f,1.254f,lean+.366f,.056f,.096f,neon(ice,1.37f));
            }
        }
    }


    // Open-air kitchen with a stepped refrigerated display, a paper-lantern
    // valance, a chef behind the counter and a separate pavement dining table.
    void nightKitchen(const ShopFront& f, int tenant, int variant) {
        const V colour=shopHue(tenant);
        const V flame{1,.33f,.048f}, warm{1,.715f,.39f};
        const Material strip = neon(warm,1.87f), apron = neon(colour*.315f,1.23f);
        auto unitBox=[&](float x,float y,float z,float w,float h,float d,Material mat){
            block(f.at(x,y,z),f.u*w,Y*h,f.n*(-d),mat);
        };
        auto front=[&](float x,float y,float z,float w,float h,Material mat,int id=-1){
            plate(f.at(x,y,z),f.u*w,Y*h,mat,id);
        };
        // The storefront is 9.4 m wide. All furniture is inside the walk.
        unitBox(-1.83f,.572f,2.26f,2.46f,.49f,.47f,apron);
        unitBox(-1.83f,1.087f,2.26f,2.58f,.055f,.57f,pearl);
        front(-1.83f,.944f,2.748f,2.43f,.043f,strip);
        front(-1.83f,.232f,2.748f,2.43f,.045f,neon(colour));
        front(-1.82f,.593f,2.757f,1.25f,.301f,neon(ice),16+tenant);
        for(float s : {-1.f,1.f}) {
            // Open timber frame with an inclined fabric roof. The sign
            // projects far enough to be seen from the street mouth.
            unitBox(-1.83f+2.39f*s,1.93f,2.32f,.056f,.815f,.065f,bronze);
            unitBox(-1.83f+2.39f*s,1.93f,.51f,.056f,.82f,.066f,bronze);
            plate(f.at(-1.83f+2.45f*s,2.92f,1.58f),f.n*(-.65f*s),Y*.64f,neon({1,1,1},2.13f),48+tenant);
        }
        const V roof = f.at(-1.83f,2.907f,1.76f);
        block(roof,f.u*2.762f,(Y+f.n*.222f)*.056f,(Y*.222f-f.n)*1.426f,apron);
        unitBox(-1.83f,2.54f,3.175f,2.749f,.107f,.037f,apron);
        // Thin canvas seams and a central maker's mark are visible from
        // above even when the player passes too high to see the table.
        const V roofSlope=Y*.222f-f.n;
        for(int i=-3;i<=3;++i) {
            if(i==0) continue;
            const float w=i%2?.026f:.044f;
            plate(roof+f.u*(i*.78f)+Y*.064f,f.u*w,roofSlope*1.421f,strip);
        }
        plate(roof+Y*.072f,f.u*.587f,unit(roofSlope)*.587f,neon(ice,1.38f),48+tenant);
        front(-1.83f,2.477f,3.225f,2.704f,.038f,strip);
        for(int i=-3;i<=3;i++) {
            const float x=-1.83f+.763f*i;
            const bool white=(i+variant+4)%3==0;
            const auto paper=white?strip:neon(variant%2 ? coral : flame,2.4f);
            // Glowing oval paper shades with dark metal end caps.
            tier(f.at(x,2.01f,3.02f),.138f,.138f,.124f,0,paper,1.37f,6);
            tier(f.at(x,2.134f,3.02f),.189f,.189f,.212f,0,paper,.725f,6);
            front(x,2.009f,3.127f,.13f,.029f,carbon);
            front(x,2.407f,3.097f,.026f,.077f,bronze);
        }
        stallDishes(f,tenant);
        neonBadge(f,tenant,variant,false);
        addSteam(f.at(-1.498f,1.408f,2.28f),f.n,tenant,variant);
        // The menu is tipped toward the customer.
        plate(f.at(.098f,1.561f,2.512f),f.u*.297f,(Y-f.n*.21f)*.444f,neon({1,1,1},1.87f),32+tenant);
        unitBox(2.827f,.852f,2.535f,.83f,.052f,.688f,bronze);
        unitBox(2.827f,.466f,2.535f,.124f,.39f,.135f,alloy);
        // Slatted timber and clear lacquer pick up the light below the sunshade.
        for(float s:{-1.f,1.f}) {
            front(-1.82f+1.837f*s,.578f,2.739f,.554f,.301f,bronze);
            for(int j=0;j<6;++j)
                front(-1.82f+(1.397f+.178f*j)*s,.578f,2.747f,.017f,.299f,carbon);
            front(-1.82f+1.26f*s,.593f,2.762f,.022f,.317f,strip);
        }
        const auto lacquer=neon(V{.134f,.036f,.017f},1.22f);
        front(2.827f,.872f,3.232f,.808f,.017f,strip);
        for(int j=-2;j<=2;++j)
            plate(f.at(2.827f,.906f,2.535f+j*.269f),f.u*.824f,f.n*-.129f,lacquer);
        const V leftSoup=f.at(2.827f-.426f,1.034f,2.583f);
        const V rightSoup=f.at(2.827f+.426f,1.034f,2.583f);
        for (float side : {-1.f,1.f}) {
            unitBox(2.827f+1.002f*side,.443f,2.535f,.247f,.074f,.248f,apron);
            unitBox(2.827f+1.002f*side,.241f,2.535f,.081f,.153f,.08f,alloy);
            const V soup=side<0?leftSoup:rightSoup;
            const V bowl=soup-Y*.126f;
            const V tea=f.at(2.827f+.546f*side,.908f,2.214f);
            const auto glaze=neon({1,.784f,.485f},1.41f);
            const auto blue=neon({.018f,.093f,.219f},1.32f);
            const auto broth=neon({.453f,.108f,.017f},1.43f);
            stallBand(bowl,bowl+Y*.019f,f.u,.09f,.09f,.095f,.095f,blue,14);
            stallBand(bowl+Y*.019f,soup-Y*.024f,f.u,.095f,.095f,.158f,.158f,
                      neon(warm*.725f,1.3f),14);
            stallBand(soup-Y*.024f,soup-Y*.015f,f.u,.158f,.158f,.163f,.163f,blue,14);
            stallBand(soup-Y*.015f,soup-Y*.002f,f.u,.163f,.163f,.17f,.17f,glaze,14,true);
            stallBand(soup-Y*.002f,soup,f.u,.151f,.151f,.151f,.151f,broth,14,true);
            // Two sheets of nori, a tilted egg half and slices of rolled pork.
            for(float s:{-1.f,1.f}) {
                const V base=soup-f.n*.101f+f.u*(s*.033f-.019f);
                const V leaf=Y*(.042f+s*.007f)-f.n*.014f+f.u*(s*.014f);
                const V width=f.u*.031f-Y*(s*.01f);
                block(base+leaf-Y*.013f,width,leaf,f.n*(-.003f),neon({.014f,.071f,.042f},1.28f));
                plate(base+leaf+f.n*.004f,width*.13f,leaf*.63f,neon({.069f,.221f,.088f},1.24f));
            }
            const auto white=neon({1,.936f,.697f},1.59f);
            const V tilt=unit(Y+f.n*.686f+f.u*.22f);
            const V egg=soup-f.u*.087f+f.n*.028f+Y*.027f;
            stallBand(egg-tilt*.049f,egg,f.u,.023f,.024f,.053f,.046f,white,12,true);
            stallBand(egg,egg+tilt*.013f,f.u,.032f,.03f,.026f,.025f,
                      neon({1,.247f,.009f},1.63f),10,true);
            plate(egg+tilt*.014f-f.u*.009f,f.u*.006f,cross(tilt,f.u)*.004f,white);
            const V cut=unit(Y+f.n*.38f);
            for(float s:{-1.f,1.f}) {
                const V meat=soup+f.u*(.088f-s*.009f)+f.n*(s*.035f)+Y*(.026f-s*.007f);
                stallBand(meat-cut*.04f,meat,f.u,.042f,.038f,.052f,.044f,
                          neon({.34f,.047f,.012f},1.35f),10,true);
                stallBand(meat,meat+cut*.003f,f.u,.044f,.037f,.043f,.036f,
                          neon({.99f,.27f,.131f},1.41f),10,true);
                for(float d:{-1.f,1.f})
                    plate(meat+cut*.004f+cross(cut,f.u)*(.012f*d),f.u*.031f,
                          cross(cut,f.u)*.004f,glaze);
            }
            for(int j=0;j<6;++j) {
                const V onion=soup+f.u*(.026f*(j-2.5f))+f.n*(.089f+.021f*(j%2));
                const V cap=onion+Y*(.019f+.006f*(j%3));
                stallBand(onion,cap,f.u,.014f,.014f,.016f,.016f,
                          neon(j%2?V{.188f,.86f,.04f}:V{.046f,.568f,.058f},1.44f),6,true);
                plate(cap+Y*.001f,f.u*.006f,f.n*(-.006f),neon({.023f,.151f,.015f},1.22f));
            }
            // Small curls in the broth show through between toppings.
            for(int j=0;j<3;++j) {
                const V st=soup+f.n*(.023f*(j-1))+Y*.004f;
                const auto noodle=neon({1,.565f,.088f},1.56f);
                beam(st-f.u*.049f,st+f.n*.012f,.006f,.006f,noodle);
                beam(st+f.n*.012f,st+f.u*.044f,.006f,.006f,noodle);
            }
            stallBand(tea,tea+Y*.163f,f.u,.064f,.064f,.077f,.077f,neon(ice*.51f,1.24f),5,true);
            plate(tea+Y*.068f+f.n*.077f,f.u*.042f,Y*.013f,strip);
        }
        const V dish=f.at(2.827f,.909f,2.74f);
        stallBand(dish,dish+Y*.041f,f.u,.168f,.157f,.214f,.19f,pearl,7,true);
        for(int j=-1;j<=1;j++) {
            V garnish=dish+f.u*(j*.087f)+Y*.041f;
            stallBand(garnish,garnish+Y*.069f,f.u,.056f,.078f,.041f,.053f,
                      neon(j==0?mint*.49f:flame,1.27f),4,true);
        }
        marketGuest(f.at(-1.683f,.124f,1.447f),f.n,variant%3 ? V{.98f,.85f,.53f} : coral,true);
        marketGuest(f.at(-1.152f,.127f,3.571f),f.n*-1.f,variant%2 ? cyan : coral,false);
        marketGuest(f.at(1.805f,.123f,2.534f),f.u,variant%3 ? lilac : mint,false,true,&leftSoup);
        if (variant%2==0)
            marketGuest(f.at(3.852f,.123f,2.534f),f.u*-1.f,gold,false,true,&rightSoup);
    }

    // All districts get fitted shopfronts. The traditional covered markets
    // have additional door curtains, merchandise and working kitchens.
    void shopBay(const ShopFront& f,float half,int tenant,int variation,float walk,
                 bool close,bool kitchen) {
        const auto screen = neon({1,1,1},1.95f);
        const V tint = shopHue(tenant);
        const V amber{1,.56f,.214f};
        const V lit=tenant<4 || tenant==6 || tenant==7 || tenant==13 ? amber :
                    (tenant==10 || tenant==11 ? ice : V{1,.843f,.623f});
        auto front=[&](float x,float y,float z,float w,float h,Material mat,int id=-1){
            plate(f.at(x,y,z),f.u*w,Y*h,mat,id);
        };
        auto unitBox=[&](float x,float y,float z,float w,float h,float d,Material mat){
            block(f.at(x,y,z),f.u*w,Y*h,f.n*(-d),mat);
        };
        const float rise=variation%3*.162f;
        const float base=4.03f+rise;
        const float signCeiling=close && !kitchen?6.625f:6.287f;
        const float nameHalf=std::min(half*.88f,2.f*(signCeiling-base));
        const bool industrial=tenant==9 || tenant==10;
        const bool eatery=tenant<5 || tenant==6 || tenant==7 || (tenant>=12 && tenant<=14);
        const float out=std::min(walk*.92f,industrial?1.27f:1.77f);
        // Warm recessed retail lighting is deliberately less bright than
        // the coloured nameplates so lettering survives in heavy rain.
        front(0,1.82f,.044f,half-.14f,1.72f,close ? neon(lit*(kitchen?.33f:.165f),.81f)
              : Material{lit,.17f,.15f,1.12f+.18f*(variation%4),29});
        front(0,base+nameHalf*.25f,.36f,nameHalf,nameHalf*.25f,screen,16+tenant);
        front(half-.99f,1.796f,.093f,.762f,1.14f,screen,32+tenant);
        front(-half*.48f,1.56f,.09f,half*.186f,1.40f,glass[variation%6]);
        front(-half*.48f,1.56f,.122f,.047f,1.40f,bronze);
        front(0,.225f,.109f,half-.11f,.079f,neon(tint,1.67f));
        const float pitch=industrial?.072f:(eatery?.245f:.163f);
        const V roof=f.at(0,3.359f+pitch+rise,.5f*out);
        const V slope=Y*pitch-f.n*(.5f*out);
        const auto cloth=industrial?alloy:neon(tint*(.31f+.107f*(variation%4)),1.2f);
        plate(roof,f.u*(half-.046f),slope,cloth);
        front(0,3.258f+rise,out,half-.046f,.116f,neon(lit,1.63f));
        if(!close) {
            neighbourhoodStore(f,half,tenant,variation,lit,out,roof,slope,base,nameHalf);
            return;
        }
        if(!kitchen) marketShowcase(f,half,tenant,variation,walk);

        unitBox(0,base+nameHalf*.25f,.155f,nameHalf+.11f,nameHalf*.25f+.09f,.18f,carbon);
        shopDisplay(f,half,tenant,variation,lit);
        // Glass entry with paired extruded reveals. A broad rail under the
        // sill separates the exterior masonry from brightly lit merchandise.
        for(int j=0;j<4;++j) {
            const float x=half*float(j-2)*.5f;
            const Material casing=j==0?bronze:alloy;
            front(x,1.697f,.242f,.05f,1.62f,casing);
            for(float side:{-1.f,1.f})
                plate(f.at(x+side*.05f,1.697f,.125f),f.n*(-side*.117f),Y*1.62f,casing);
        }
        const float door=-half*.48f;
        const float opening=half*.192f;
        const auto trim=neon(lit*.49f,1.25f);
        for(float s:{-1.f,1.f}) {
            front(door+s*opening,1.572f,.193f,.061f,1.422f,alloy);
            front(door+s*.163f,1.244f,.211f,.028f,.283f,trim);
            front(door+s*.47f,1.865f,.163f,.351f,.016f,neon(tint*.83f,1.34f));
        }
        front(door,2.99f,.177f,opening+.073f,.047f,neon(lit,1.64f));
        if(eatery && !kitchen) {
            // Split hanging door curtains. The panels fan outward slightly
            // along the hem so each one catches a different strip of light.
            for(int i=-1;i<=1;++i) {
                const float w=opening/3.f, x=door+2*w*i;
                const float sway=.096f+.026f*float((i+variation+1)%3);
                const V down=Y*.511f-f.n*sway;
                const V c=f.at(x,2.459f,.227f+sway);
                plate(c,f.u*(w-.031f),down,neon(tint*(i==0?.34f:.24f),1.24f));
                plate(c-down*.84f+f.n*.008f,f.u*(w-.031f),down*.022f,trim);
                if(i==0)
                    plate(c+f.n*.016f,f.u*(w*.76f),unit(down)*(w*.76f),screen,48+tenant);
            }
        } else if(tenant==8) {
            const auto crossLight=neon(mint,2.16f);
            front(door,2.428f,.281f,.314f,.082f,crossLight);
            front(door,2.428f,.283f,.082f,.311f,crossLight);
        } else if(tenant==11 || tenant==5 || tenant==4 || tenant==14) {
            // Event notice or opening hours suspended in the glass.
            front(door-opening*.46f,2.36f,.219f,.249f,.342f,screen,
                  tenant==11?68+variation%6:32+tenant);
        }

        // Name and insignia are visible head-on as well as in a fly-by.
        const float bladeX=-half+.69f;
        const float bladeZ=std::max(.94f,out-.36f);
        const bool bentGlass=(variation%7==1 && !industrial) || tenant==14 ||
                             ((tenant==11 || tenant==12) && variation%3==0);
        if(!kitchen && walk>=2.34f && bentGlass) {
            neonBadge(f,tenant,variation,true,bladeX);
        } else {
            unitBox(bladeX,4.988f,bladeZ,.081f,.748f,.74f,alloy);
            unitBox(bladeX,5.776f,bladeZ*.77f,.092f,.069f,bladeZ*.77f,bronze);
            for(float s : {-1.f,1.f})
                plate(f.at(bladeX+.086f*s,4.988f,bladeZ),f.n*(-s*.685f),Y*.685f,screen,48+tenant);
            front(bladeX,4.988f,bladeZ+.744f,.077f,.688f,neon(tint,2.37f));
        }
        if(industrial) {
            for(int i=-3;i<=3;++i) {
                const float x=i*half*.27f;
                plate(roof+f.u*x+Y*.015f,f.u*.048f,slope,pearl);
            }
            front(0,3.303f+rise,out+.014f,half-.05f,.021f,neon(ice,2.1f));
        } else if(tenant==11 || tenant==5 || tenant==8 || tenant==14) {
            // Continuous illuminated bands identify newsagents and the
            // record shop even from above the cornice.
            const auto ribbon=neon(lit*.64f,1.26f);
            for(float s:{-1.f,1.f}) {
                plate(roof+slope*(.68f*s)+Y*.012f,f.u*(half-.04f),slope*.074f,ribbon);
                plate(roof+slope*(.43f*s)+Y*.012f,f.u*(half-.04f),slope*.029f,ribbon);
            }
            const float stamp=norm(slope)*.82f;
            plate(roof+Y*.029f,f.u*stamp,unit(slope)*stamp,screen,48+tenant);
        } else {
            const auto canvas=neon(lit*.68f,1.24f);
            for(int i=-3;i<=3;i++) {
                if(variation%3==1 && i%2) continue;
                const float x=i*half*.259f;
                const V width=f.u*(half*(variation%2?.064f:.046f));
                plate(roof+f.u*x+Y*.012f,width,slope,canvas);
                if(!kitchen)
                    plate(f.at(x,3.19f+rise,out+.018f),width,Y*.176f,canvas);
            }
        }

        // Side fins and under-awning light spill, legible from ground level.
        plate(roof-Y*.025f,f.u*(half-.047f),slope*-1.f,neon(lit*.272f,1.36f));
        front(0,3.046f+rise,.182f,half-.1f,.064f,neon(lit,1.89f));
        if (kitchen) nightKitchen(f,tenant,variation);
    }

#include "WestArcade.inl"

    // Each base owns its four street faces. Non-podium round towers have
    // twelve sides; align each sign with the actual chord, not a tangent.
    void marketLot(int column,int row,V p,float lotW,float lotD,float podium,
                   bool canal,bool core,V tint,bool round) {
        if(core) wrapCorners(p,lotW,lotD,podium,(row+17)*61+(column+19)*29);
        const bool westBank=column>=-10 && column<=-6 && row>=-6 && row<=1;
        if(!core) dockCorners(column,row,p,lotW,lotD,round,westBank);
        for(int side=0;side<4;++side) {
            const float dir=side%2==0 ? 1.f : -1.f;
            const bool along=side<2;
            const float axis=along?p.x+45.5f*dir:100.f*row+50.f+50.f*dir;
            const bool quay=along && std::abs(axis)==45.5f;
            const bool promenade=canal && quay;
            const bool retail=along && std::abs(axis)==136.5f && row>=-5 && row<=0;
            const bool west=along && axis==-773.5f && row>=-5 && row<=0;
            const bool east=along && (axis==500.5f || axis==591.5f) && row>=-4 && row<=0;
            const bool crossStreet=!along && axis==-300.f && std::abs(column)<=3;
            const bool close=retail || promenade || west || east || crossStreet;
            const float depth=along?lotW:lotD, span=along?lotD:lotW;
            const V n=(along?X:Z)*dir, u=cross(n,Y);
            const float clear=along ? (quay?91.f-depth-49.7f:45.5f-depth-6.3f) :
                                      dir*(axis-p.z)-depth-8.2f;
            if(clear<.55f) continue;
            // Use a separate, nonnegative tenancy key. The architecture
            // generator must consume exactly the same random stream.
            const int plot=(column+17)*97+(row+16)*53+side*43+(row+17)*(column+18)*11;
            const int key=plot+((column<=-6)?79+(row+23)*21:(column>=3)?113+(column-2)*71:0);
            const bool kitchen=close && clear>4.30f && !round;
            // Add one counter to selected broad forecourts. These face
            // cross streets, leaving the north/south umbrella paths clear.
            const int junction=row+(dir>0?1:0);
            const bool crossing=std::abs(column)<=4 &&
                (junction==-4 || junction==-3 || junction==-1 || junction==1);
            const unsigned lottery=std::uint32_t(key)*2654435761u ^ std::uint32_t(row+19)*2246822519u;
            const bool supper=!close && !along && !crossing && !round && clear>7.65f && (lottery>>29)==1;
            const float walk=std::min(clear-.1f,kitchen?4.15f:close?2.44f:1.83f);
            const int sectors=round ? 2:1;
            for(int panel=0;panel<sectors;++panel) {
                ShopFront wall{p+n*depth,u,n};
                float spanHalf=span*.746f;
                if(round) {
                    const float a=panel?-1.f:1.f;
                    const V chord=u*(span*.5f)-n*(a*.1339746f*depth);
                    wall.foot=wall.foot+chord*(a*.5f);
                    wall.u=unit(chord);
                    wall.n=cross(Y,wall.u);
                    spanHalf=norm(chord)*.462f;
                }
                // The near chord of a round tower adjoins the final
                // (third) bay of the preceding block. Stagger both sides.
                const int address=(column+17)*5+(row+16)*11+side*3+panel*14+(key/19)*17;
                const bool secondary=!core && !close;
                const float unitWidth=5.18f+.53f*(address%4);
                const int count=round ? 1 : (secondary ? std::clamp(int(spanHalf/unitWidth),2,4) :
                                                          std::max(2,int(spanHalf/5.18f)));
                const float half=spanHalf/float(count);
                const int stand=(plot/13)%count;
                const bool cooking=kitchen || (supper && half>4.86f);
                constexpr int cooks[]={0,1,2,3,6,7,13,0};
                const auto variant=[&](int i){return secondary?(address+i*59)%67:(key+i*59+panel*37)%67;};
                const int chef=cooks[variant(stand)%8];
                for(int j=0;j<count;++j) {
                    const int variation=variant(j);
                    const bool serve=cooking && j==stand;
                    int tenant=secondary ? districtTenant(address+j*7) : (key+j*5+panel*3)%16;
                    if(serve) tenant=chef;
                    else if(cooking && tenant==chef)
                        tenant=secondary?districtTenant(address+j*7+1):(tenant+3)%16;
                    ShopFront bay{wall.at((2*j+1-count)*half,0),wall.u,wall.n};
                    shopBay(bay,half,tenant,variation,serve?4.15f:walk,close || serve,serve);
                }
                if(secondary) sideArcade(wall,spanHalf,count,address,walk,westBank);
                if(core || close) upperShops(wall,spanHalf,podium,key,close,walk);
                if(!close) continue;
                if(count>1 && walk>=1.7f) {
                    const int shopper=(stand+1+plot%(count-1))%count;
                    const float x=(2*shopper+1-count)*half;
                    const V here=wall.at(x,.128f,walk-.871f);
                    const V facing=(key%2 ? wall.u : wall.u*-1.f);
                    marketGuest(here,facing,shopHue((key+5)%16),false);
                    if(key%3!=0) {
                        // Two-tone umbrellas provide a silhouette on low passes.
                        const V pole=here+facing*.272f;
                        plate(pole+Y*1.623f,wall.u*.019f,Y*.556f,pearl);
                        const V hub=pole+Y*2.229f;
                        const auto edge=[&](int i) {
                            const float theta=float(i)*XM_2PI/8;
                            return hub+wall.u*(.693f*std::cos(theta))+wall.n*(.693f*std::sin(theta))-Y*.328f;
                        };
                        for(int i=0;i<8;++i) {
                            const V a=edge(i), b=edge(i+1);
                            const auto canopy=neon((i%2 ? tint : ice)*.586f,1.2f);
                            face(hub+(b-hub)*.035f,hub+(a-hub)*.035f,a,b,canopy);
                        }
                    }
                }
                const V paving=wall.at(0,.062f,walk*.5f);
                block(paving,wall.u*spanHalf,Y*.062f,wall.n*(-.5f*walk),deck);
                plate(wall.at(0,.13f,walk-.097f),wall.u*spanHalf,wall.n*-.052f,neon(tint,1.57f));
                // One conservative street-level volume protects the unit as
                // well as the stalls and furniture without blocking the road.
                const float h=std::min(podium>0 ? podium : 8.f,6.82f);
                solid(wall.at(0,h*.5f,walk*.5f),{spanHalf,.5f*h,.5f*walk},
                      std::atan2(-wall.u.z,wall.u.x));
                if(panel==0) {
                    const float offset=(2*stand+1-count)*half;
                    const V warmth=promenade || west ? V{1,.35f,.092f}:V{1,.64f,.265f};
                    const V spill=kitchen ? warmth : shopHue(key%16)*.65f+ice*.35f;
                    light(wall.at(offset,3.16f,walk+.24f),spill,20.f,45.f,wall.u*(half*.77f),.56f,3);
                }
            }
        }
    }
