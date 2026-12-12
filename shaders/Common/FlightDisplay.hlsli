// GPU flight display. Coordinates below are virtual pixels at 900p.
// Integer atlas rows correspond to the strings rasterized in HudAtlas.h.
float AtlasMask(float2 p, float2 extent, float2 origin, float s, float scale) {
    float2 uv = p/s;
    if(any(uv<0) || any(uv>=extent)) return 0;
    Texture2D<float4> atlas = ResourceDescriptorHeap[315];
    return saturate(1.17 * atlas.SampleLevel(linearClamp,(uv+origin)/float2(1024,2048),max(0,log2(1/(s*scale))-.35)).g);
}

float Label(float2 p, int row, float height, float scale) {
    return AtlasMask(p,float2(512,64),float2((row%2)*512,128+(row/2)*64),height/64,scale);
}

float Digit(float2 p, uint digit, float h, float scale) {
    return AtlasMask(p,float2(64,96),float2(64*digit,0),h/96,scale);
}

float Readout(float2 p, float value, int count, float h, float scale) {
    float width=.51*h;
    p.x += (p.y-.5*h)*.105;
    int pos=(int)floor(p.x/width);
    if(pos<0 || pos>=count || p.y<0 || p.y>=h) return 0;
    int digit=(int)floor(floor(value+.5)/round(pow(10.0,count-1-pos)))%10;
    return Digit(float2(p.x-width*pos+h*.078,p.y),digit,h,scale);
}

float Box2(float2 p,float2 ext) {
    float2 d=abs(p)-ext;
    return 1-smoothstep(-.5,.5,max(d.x,d.y));
}

#include "Common/HudInstruments.hlsli"

// Match the 3D marker before and after a gate handoff. The cue follows
// the same point in the world until the pilot has started the turn.
float3 BendCue(float3 c,float2 q,float2 size,float3 destination,float bend,float alpha) {
    float4 aim=mul(float4(destination,1),viewProjNoJitter);
    float2 projected=.5*size*(1+aim.xy*float2(1,-1)/max(.1,aim.w));
    float bendSign=sign(bend);
    if(aim.w<1) projected=float2(size.x*(.5+.5*bendSign),size.y*.4);
    float2 pointOnScreen=clamp(projected,float2(105,projected.x<450?302:116),size-float2(105,178));
    float2 bp=(q-pointOnScreen)*float2(bendSign,1);
    if(abs(bp.x)<54 && abs(bp.y)<35) {
        float h=bp.x+abs(bp.y)*.83;
        float arrow=max(abs(bp.y)-16,min(abs(h+3),abs(h-15))-3);
        c=lerp(c,HudAccent(float3(.013,.04,.091)),Ink(arrow-3)*alpha*.9);
        c=lerp(c,HudAccent(float3(1,.78,.24)),Ink(arrow)*alpha);
    }
    return c;
}

float3 FlightHUD(float3 c, float2 pixel) {
    if(hudParams.x <= .01 && abs(approachOrigin.w)<.001) return c;
    const float scale = min(displayMetrics.x/1090,displayMetrics.y/900);
    const float2 size = displayMetrics.xy / scale;
    const float2 q = pixel / scale;
    const bool race = raceInfo.x>=0;
    const bool pad = hudParams.z>.5;
    const float3 white=HudAccent(float3(.976,.99,1));
    const float3 aqua=HudAccent(float3(.34,1,.87));
    const float3 coral=HudAccent(float3(1,.42,.195));
    const float3 deep=HudAccent(float3(.013,.04,.091));
    const float3 accent=lerp(aqua,coral,hudParams.w);
    if(abs(approachOrigin.w)>.001) {
        float2 toast=q-float2(size.x-132,62);
        bool ok=approachOrigin.w>0;
        float opacity=smoothstep(0,.24,abs(approachOrigin.w));
        float label=AtlasMask(toast+float2(55.2,18),float2(184,60),float2(840,ok?0:64),.60,scale);
        c=lerp(c,deep,opacity*.87*Box2(toast,float2(77,24)));
        c=lerp(c,ok?aqua:coral,opacity*label);
    }
    if(hudParams.x<=.01) return c;
    if(hudParams.x>1.5) {
        float2 pos=q-float2(.5*size.x,size.y-58);
        c=lerp(c,deep,.73*Box2(pos,float2(363,25)));
        c=lerp(c,white,Label(pos+float2(337,19),pad?7:6,36,scale));
        c=lerp(c,aqua,Label(pos+float2(9,19),pad?21:13,36,scale));
        return c;
    }
    const float edge=saturate(dot(q/size-.5,q/size-.5)*3.8);
    c+=coral*edge*edge*renderParams.y*.29;

    // A heading-independent navigation marker, pinned to the safe area
    // when the actual gate leaves the screen.
    if(race) {
        float3 d=nextGate.xyz-witchPos;
        float4 ndc=mul(float4(nextGate.xyz,1),viewProjNoJitter);
        float2 vpos=ndc.xy*float2(1,-1)/max(.05,abs(ndc.w));
        if(ndc.w<=0) vpos.x=vpos.x>=0?2:-2;
        float2 marker=.5*size*(1+vpos);
        marker.y-=clamp(17.0*size.y/(max(1,ndc.w)*tan(fovY*.5)*2)+30,37,158);
        // Feedback and ranges used to cross each other at the crest of a hill.
        bool underTime=marker.x<421;
        float2 safe=clamp(marker,float2(105,underTime?(splitInfo.y>.5?282:232):86),size-float2(105,142));
        float2 p=q-safe;
        float dist=length(d);
        float3 guide=raceInfo.x==circuitInfo.x-1?coral:aqua;
        if(any(abs(safe-marker)>1)) {
            float2 dir=normalize(marker-safe);
            float2 b=float2(dot(dir,p),dot(float2(-dir.y,dir.x),p));
            float arrow=Ink(min(abs(b.x-15+abs(b.y)*.83),abs(b.x+3+abs(b.y)*.83))-3)*Ink(abs(b.y)-16);
            c=lerp(c,deep,Box2(p,26)*.72);
            c=lerp(c,HudAccent(float3(1,.78,.24)),arrow);
        } else if(dist>22 && abs(p.x)<100 && abs(p.y)<48) {
            bool far=dist>=999.5;
            float2 b=p+float2(far?30:23,15);
            c=lerp(c,deep,Box2(p,float2(far?48:42,15))*.82);
            c=lerp(c,white,Readout(b,dist,far?4:3,28,scale));
            c=lerp(c,guide,Label(b-float2(far?60:46,5),3,19,scale));
            float tip=Ink(abs(p.y-26+abs(p.x)*.56)-1.7)*Ink(abs(p.x)-12);
            c=lerp(c,guide,tip);
        }
        // The diamond indicates the intersection of the *velocity*, not the
        // model's nose or the camera, with the exact gate plane used by physics.
        float3 normal=gateNormals[0].xyz;
        float closing=dot(witchVel,normal);
        float remaining=dot(d,normal);
        if(closing>3 && remaining>0 && dist<200 && ndc.w>0 && nextGate.w<.5) {
            float3 hit=witchPos+witchVel*(remaining/closing);
            float radial=length(hit-nextGate.xyz)/max(1,gateOrigins[0].w);
            float4 clip=mul(float4(hit,1),viewProjNoJitter);
            float2 where=.5*size*(1+clip.xy*float2(1,-1)/max(.1,clip.w));
            float2 b=abs(q-where);
            if(max(b.x,b.y)<21 && clip.w>0) {
                float a=smoothstep(1.2,8,remaining)*(1-smoothstep(105,200,dist));
                a*=1-smoothstep(1.35,2.7,radial);
                float stroke=min(abs(b.x+b.y-8)-1.7,length(b)-2);
                float3 ink=lerp(white,aqua,1-smoothstep(.37,.45,radial));
                ink=lerp(ink,coral,smoothstep(.94,1.04,radial));
                c=lerp(c,deep,Ink(stroke-2.4)*a*.84);
                c=lerp(c,ink,Ink(stroke)*a);
            }
        }
        if(nextGate.w<.5 && ndc.w>0) {
            // Amber always means the following gate. At the handoff it
            // yields to the aim diamond instead of sharing its centre.
            if(splitInfo.w>.5 && abs(splitInfo.z)>.27 && dist<254) {
                float a=(1-smoothstep(149,254,dist))*(1-smoothstep(.66,.98,abs(vpos.x)));
                // Before a gate sweeps past, its rim briefly fills the area
                // occupied by the following marker. Preserve the arc silhouette.
                a*=smoothstep(9.,31.,dist);
                if(a>0) c=BendCue(c,q,size,gateOrigins[1].xyz,splitInfo.z,a);
            }
        }
        if(raceInfo.z>0 || raceInfo.y<.64) {
            float2 p0=q-float2(size.x*.5,204);
            float h=108+16*frac(raceInfo.z);
            float a=raceInfo.z>0 ? Digit(p0+h*float2(.333,.5),uint(ceil(raceInfo.z)),h,scale)
                                   : Label(p0+float2(54,44),12,88,scale);
            c=lerp(c,deep,Box2(p0,float2(79,53))*.66);
            c=lerp(c,raceInfo.z>0?white:aqua,a);
        } else if(nextGate.w>.5 || abs(raceInfo.w)>.015) {
            bool miss=nextGate.w>.5;
            // Keep the target area clear of banners, even when it moves up
            // during an ascent. Align feedback with the left telemetry stack.
            float2 pt=q-float2(179,splitInfo.y>.5?227:173);
            float fade=miss?1:smoothstep(0,.42,abs(raceInfo.w));
            float label=Label(pt+float2(miss?92:52,20),miss?(pad?11:10):(raceInfo.w>0?8:9),40,scale);
            c=lerp(c,deep,.82*fade*Box2(pt,float2(miss?123:72,23)));
            c=lerp(c,miss?coral:aqua,fade*label);
        }
    }
    if(q.x<420 && q.y<180) {
        float2 p=q-float2(47,38);
        float2 b=p-float2(142,45);
        b.x+=.14*b.y;
        if(race) {
            float edgeFade=(1-smoothstep(65,199,q.y))*(1-smoothstep(218,380,q.x));
            c=lerp(c,deep,edgeFade*.82);
        }
        if(race) {
            c=lerp(c,aqua,Label(p-float2(9,1),circuitInfo.y>.5?20:4,33,scale));
            c=lerp(c,white,Readout(p-float2(179,2),raceInfo.x,2,32,scale));
            c=lerp(c,aqua,Digit(p-float2(219,2),12,30,scale));
            c=lerp(c,white,Readout(p-float2(247,2),circuitInfo.x,2,32,scale));
            float sec=floor(raceInfo.y*100);
            float2 t=p-float2(5,34);
            float clock=Readout(t,floor(sec/6000)%100,2,49,scale)+Digit(t-float2(48,0),10,48,scale)
                    + Readout(t-float2(78,0),floor(sec/100)%60,2,49,scale)+Digit(t-float2(125,0),11,48,scale)
                    + Readout(t-float2(154,0),sec%100,2,49,scale);
            c=lerp(c,white,saturate(clock));
            float px=p.x+5;
            float spacing=284/max(1,circuitInfo.x);
            float bars=Box2(float2(px-142,p.y-92),float2(142,2.5))*step(1.45,px%spacing);
            c=lerp(c,aqua,bars*(px/spacing<raceInfo.x?1:.23));
        } else {
            c=FreeDistrict(c,q,scale,deep,white,aqua);
        }
    }
    if(race && splitInfo.y>.5 && q.x<380 && q.y>140 && q.y<194) {
        float2 e=q-float2(46,151);
        float2 rect=e-float2(123,18);
        rect.x+=rect.y*.14;
        c=lerp(c,deep,.76*Box2(rect,float2(145,19)));
        float d=round(min(abs(splitInfo.x),99.99)*100);
        float3 ink=splitInfo.x>.00499?coral:aqua;
        if(d==0) {
            c=lerp(c,aqua,Label(e+float2(-49,0),26,35,scale));
        } else {
            float w=Label(e+float2(3,0),splitInfo.x<0?24:25,34,scale);
            float2 t=e-float2(106,0);
            float digits=Readout(t,floor(d/100),2,35,scale)+Digit(t-float2(31,0),11,35,scale)
                         +Readout(t-float2(52,0),d%100,2,35,scale);
            c=lerp(c,ink,saturate(w+digits+Label(t-float2(97,2),27,31,scale)));
        }
    }
    if(q.x>size.x-314 && q.y>size.y-294)
        c=SpeedArc(c,q-size+float2(160,146),scale,deep,white,aqua,coral);
    c=TakeoffTips(c,q,size,scale,race,pad,deep,white,aqua);
    return c;
}
