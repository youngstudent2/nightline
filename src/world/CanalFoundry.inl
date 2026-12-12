    // Meridian brackets track the existing twelve-sided shell. The guard
    // ring sits below the fan cap, leaving the old skyline envelope intact.
    void condenserFittings(V foot, float r, float height) {
        const V throat=foot+Y*(height*.62f), top=foot+Y*height;
        const float rib=std::min(.132f,r*.015f);
        const auto radial=[](int step) {
            const float a=float(step%12)*XM_2PI/12;
            return V{std::cos(a),0,std::sin(a)};
        };
        for(int i=0;i<12;++i) {
            const V n=radial(i), next=radial(i+1);
            const V a=foot+n*(r+.078f)+Y*.12f;
            const V b=throat+n*(r*.62f+.126f);
            const V c=top+n*(r*.825f+.113f)-Y*.09f;
            beam(a,b,rib,rib,pearl);
            beam(b,c,rib,rib,alloy);
            // The external return pipes taper with the lower flue. Bronze
            // bands sit on alternating ribs just below the waist.
            const V pipe=(n+next)*.5f;
            const V start=foot+pipe*(r+.23f)+Y*.21f;
            const V end=throat+pipe*(r*.62f+.23f)-Y*.12f;
            beam(start,end,rib*1.54f,rib*1.48f,i%2?bronze:alloy);
            for(float t:{.27f,.78f}) {
                const V coupling=start+(end-start)*t;
                const V half=unit(end-start)*rib;
                beam(coupling-half,coupling+half,rib*1.89f,rib*1.95f,i%2?pearl:bronze);
            }
            const V rim=top+n*(r*.85f);
            beam(rim-Y*.285f,rim+Y*.381f,.081f,.077f,bronze);
            beam(rim+Y*.361f,top+next*(r*.85f)+Y*.361f,.058f,.077f,
                 i%3?alloy:neon(gold,1.47f));
        }
        // Rain eyebrows over the rectangular air intakes at the foot.
        for(float side:{-1.f,1.f}) {
            const V n=X*side, u=Z*side;
            const V grill=foot+n*(r+1.568f)+Y*1.51f;
            plate(grill,u*(r*.654f),Y*1.16f,carbon);
            for(int i=-3;i<=3;++i) {
                const V a=grill+Y*(i*.311f), b=a+n*.148f-Y*.087f;
                const V w=u*(r*.62f);
                face(a-w,a+w,b+w,b-w,pearl);
                plate(b,w,Y*.049f,i==2?neon(gold,.88f):bronze);
            }
        }
    }

    // Removable splice plates and triangular bracing on the outside
    // and underside of each segment of the original parabolic ribs.
    void archJoint(V a,V b,V outward,float side,int i,V color) {
        const V dir=unit(b-a), up=unit(cross(dir,outward));
        const V n=outward*side, u=dir*side;
        const V mid=(a+b)*.5f;
        const float half=norm(b-a)*.5f;
        const V shoe=mid-up*.835f;
        block(shoe,dir*(half-.137f),up*.099f,outward*(-.752f),carbon);
        block(shoe-up*.109f,dir*(half-.295f),up*.052f,outward*(-.27f),bronze);
        plate(shoe-up*.175f,dir*(half-.414f),outward*.093f,
              i%3?neon(color*.69f,1.17f):neon(ice*.72f,1.52f));
        const V join=a+dir*.214f;
        block(join,dir*.145f,up*.954f,outward*(-.895f),pearl);
        const V seam=join+n*.947f;
        block(seam,dir*.228f,up*.823f,outward*(-.086f),alloy);
        for(float edge:{-1.f,1.f}) {
            const V end=seam+up*(edge*.574f);
            block(end+n*.109f,dir*.138f,up*.132f,outward*(-.066f),bronze);
            const V first=mid-u*(half-.521f)+n*.878f+up*(edge*.353f);
            const V last=mid+u*(half-.474f)+n*.878f+up*(edge*.708f);
            beam(first,last,.071f,.083f,pearl);
            const V rail=mid-n*.826f+up*(edge*.51f);
            beam(rail-dir*(half-.202f),rail+dir*(half-.202f),.098f,.109f,bronze);
        }
    }

    void archPierCladding(V pier,V color) {
        const Material lightBand=neon(color*.71f+ice*.16f,1.64f);
        for(float y:{-11.68f,-6.41f,10.14f,18.93f}) {
            const V collar=pier+Y*y;
            box(collar,{1.98f,.211f,2.055f},bronze);
            box(collar+Y*.256f,{1.91f,.065f,1.967f},pearl);
        }
        // Doors and louvred cabinets face along the canal, above and below
        // the deck level. Keep the stays and the tram glazing unobstructed.
        for(float side:{-1.f,1.f}) {
            const V n=Z*side,u=X*(-side);
            for(float y:{-8.91f,14.44f}) {
                const float h=y<0?2.08f:3.51f;
                const V panel=pier+Y*y+n*1.893f;
                box(panel,{1.515f,h,.125f},carbon);
                for(int i=-4;i<=4;++i) {
                    const V edge=panel+Y*(i*h*.198f)+n*.164f;
                    const V lip=edge+n*.133f-Y*(h*.058f);
                    face(edge-u*1.314f,edge+u*1.314f,lip+u*1.314f,lip-u*1.314f,alloy);
                    plate(lip,u*1.316f,Y*.044f,i%4==0?lightBand:pearl);
                }
                for(float sx:{-1.f,1.f}) {
                    const V post=panel+u*(sx*1.425f)+n*.137f;
                    box(post,{.094f,h,.142f},bronze);
                    plate(post+n*.151f,u*.058f,Y*(h*.857f),lightBand);
                }
            }
        }
    }

    void southCoolingPlant() {
        const V base{454, 4.5f, -450};
        tier(base, 31, 33, 13, .19f, deck);
        tier(base + Y * 10, 31.25f, 33.25f, 1.18f, .19f, neon(ice, 1.87f));
        solid(base + Y * 6.5f, {31, 6.5f, 33});
        for (float s : {-1.f, 1.f})
            for (float t : {-1.f, 1.f})
                condenser(base + V{s * 14.5f, 13, t * 15}, 11.5f, t < 0 ? 23.f : 34.f);
        // Saltwater manifolds run below the glowing ring. Each pair of
        // intake bays shares a shut-off cabinet and a short return pipe.
        for(V n:{X,X*(-1),Z,Z*(-1)}) {
            const V u=cross(n,Y);
            const V centre=base+n*(n.x==0?33.06f:31.06f)+Y*5.2f;
            for(float s:{-1.f,1.f}) {
                const V room=centre+u*(s*12.1f);
                block(room,u*9.1f,Y*3.32f,n*(-.164f),carbon);
                for(int i=-3;i<=3;++i) {
                    const V vent=room+Y*(i*.811f)+n*.33f;
                    block(vent,u*8.63f,Y*.146f,n*(-.192f),i==2?bronze:alloy);
                    plate(vent+n*.206f,u*8.46f,Y*.054f,i==2?neon(gold,1.19f):pearl);
                }
                block(room-Y*3.63f,u*9.64f,Y*.19f,n*(-.49f),bronze);
                const V feed=room-u*(s*10.05f)+n*.299f;
                beam(feed-Y*4.19f,feed+Y*4.215f,.265f,.311f,bronze);
                beam(feed+Y*4.215f,feed+Y*4.215f+u*(s*15.4f),.268f,.31f,alloy);
            }
            block(centre,u*1.18f,Y*2.75f,n*(-.399f),alloy);
            plate(centre+n*.429f,u*.87f,Y*2.15f,carbon);
            for(int i=-3;i<=3;++i)
                plate(centre+n*.455f+Y*(i*.55f),u*.68f,Y*.103f,i>1?neon(gold,1.18f):neon(ice,.83f));
        }
    }

    void eastApproachPylon(V p,float h,float side,int index) {
        const V color=index%3==0?gold:cyan;
        tier(p,3.4f,4.8f,h,.31f,carbon,.73f);
        solid(p+Y*(h*.5f),{3.2f,h*.5f,4.6f});
        const V top=p+Y*h;
        beam(p-X*(side*3.48f),top-X*(side*2.6f),.56f,.56f,neon(color));
        box(top,{3.5f,2,4.8f},pearl);
        box(top+Y*1.89f,{3.8f,.44f,5},neon(ice));
        light(p+V{-side*4,h*.5f,0},color,39,105,Y*(h*.45f),1,3);
        // Tie bands follow the taper, with alternating copper collector
        // rings and narrow luminous slots on the exposed tower faces.
        for(float fraction:{.048f,.331f,.671f,.937f}) {
            const float r=1-.27f*fraction;
            const V mid=p+Y*(h*fraction);
            tier(mid-Y*.56f,r*3.57f,r*5.01f,1.12f,.29f,alloy,1,8,true);
            tier(mid-Y*.17f,r*3.66f,r*5.09f,.34f,.29f,bronze,1,8,true);
        }
        for(float s:{-1.f,1.f}) {
            const V n=Z*s, u=X*(-s);
            for(int i=0;i<3;++i) {
                const float f=.181f+i*.321f;
                const float size=1-.27f*f;
                const float rise=h*.097f;
                const V panel=p+Y*(h*f)+n*(4.8f*size+.102f);
                block(panel,u*(2.11f*size),Y*rise,n*(-.252f),alloy);
                const V facePoint=panel+n*.281f;
                plate(facePoint,u*(1.92f*size),Y*(rise*.946f),carbon);
                for(float edge:{-1.f,1.f}) {
                    const V rail=facePoint+u*(edge*1.62f*size);
                    beam(rail-Y*(rise*.89f),rail+Y*(rise*.89f),.116f,.122f,bronze);
                    plate(rail+n*.138f,u*.071f,Y*(rise*.817f),neon(color,1.54f));
                }
                for(int k=-2;k<=2;++k) {
                    const V blade=facePoint+Y*(k*rise*.248f)+n*.067f;
                    block(blade,u*(1.33f*size),Y*.129f,n*(-.173f),pearl);
                    plate(blade+n*.184f,u*(1.27f*size),Y*.067f,k?alloy:neon(ice,1.42f));
                }
            }
        }
    }
