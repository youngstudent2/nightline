#ifndef NIGHTLINE_MATSURI
#define NIGHTLINE_MATSURI

// Continuous tangents on a closed canal circuit. The lead fish, drum and
// lunar lantern of each group are timed individually through the hairpins.
float3 MatsuriPath(float distance,out float2 tangent) {
    const float straight=720.,arc=81.681409,span=2*(straight+arc);
    float s=frac(distance/span)*span;
    bool inbound=s>=straight+arc;
    if(inbound) s-=straight+arc;
    float a=max(0.,s-straight)/26.;
    float sn,cs;
    sincos(a,sn,cs);
    float signD=inbound?-1.:1.;
    tangent=float2(-sn,-cs)*signD;
    return float3(26*cs*signD,119.5,-555.+(360-min(straight,s)-26*sn)*signD);
}
float3 MatsuriPoint(CityVSIn a,float t,out float3 normal) {
    float2 dir;
    float3 anchor=MatsuriPath(a.extra.y+10.5*t,dir);
    float phase=t*1.41+a.extra.y*.024;
    float3 p=a.position;
    int act=(int)round(a.extra.x);
    float sway=.017*sin(phase*.52);
    normal=a.normal;
    if(act==1) {
        // The amplitude travels from the shoulder to the tail. The
        // structure under the fish stays rigid and carries the lanterns.
        float bend=phase*1.72-p.z*.213;
        float tail=smoothstep(-6.,19.6,-p.z);
        p.x+=(.18+tail*3.12)*sin(bend);
        p.y+=.21*sin(phase)+.47*tail*cos(bend*.79);
        normal.z+=.61*tail*cos(bend)*normal.x;
    } else if(act==2) {
        float f=saturate((-p.z-7.)*.063);
        p.y+=f*(.81*sin(phase*2.13+p.z*.84)+.32*sin(p.z*1.52+phase*3.6));
        p.x+=f*1.4*cos(phase*1.28+p.z*.47);
    } else if(act==3) {
        float f=saturate((-p.y-1.52)*.123);
        p.z-=f*(1.5+.36*sin(p.y*.92-phase*1.49+p.x));
        p.x+=f*.51*sin(phase*1.35+p.z*.42);
    } else if(act==4) {
        float seed=a.uv.x;
        p.x+=.85*sin(phase+seed); p.z+=.93*cos(phase*.86+seed);
        p.y+=1.83*sin(phase*.74+seed);
    } else if(act==5) {
        p.x+=sin(phase*.62)*.025*p.y;
    } else if(act==6) {
        p.y+=sin(1.75*phase+.4*p.z)*pow(saturate((abs(p.x)-1.92)/9),1.4)*2.35;
    }
    float3 R=float3(dir.y,0,-dir.x),F=float3(dir.x,0,dir.y);
    float3 U=float3(0,1,0);
    float3x3 basis=float3x3(R+sway*U,U-sway*R,F);
    normal=mul(normal,basis);
    anchor.y+=.67*sin(phase*.68)+.22*sin(phase*1.21);
    return anchor+mul(p,basis);
}

void FloatPose(CityVSIn a,inout CityVSOut o,inout bool hidden) {
    float3 oldNormal;
    float t=marketInfo.y;
    o.world=MatsuriPoint(a,t,o.normal);
    o.previous=MatsuriPoint(a,max(0.,t-max(0.,time-upscaleParams.w)),oldNormal);
    // Local coordinates drive the embossed foil, the paper ribs and seams.
    o.extra.xyz=a.position;
    o.extra.w=86;
    o.color.rgb=a.color.rgb;
    o.color.a=a.color.a+.015625+min(7.7,a.extra.z)/8;
    hidden=length(cameraPos-o.world)>2200;
}

// Approximate the luminous canopy of a passing float as a short
// line source. Find the nearest repeat of each motif on each straight.
// The falloff envelopes overlap under the two bends in the canal.
float3 ParadeLight(float3 p,float3 n,float3 reflection) {
    if(abs(p.x)>79 || abs(p.y-126)>46 || abs(p.z+555)>408) return 0;
    float3 spill=0;
    [unroll] for(int side=0;side<2;side++) {
        float signDir=side ? -1:1;
        float travel=360-(p.z+555)*signDir+side*801.681409;
        [unroll] for(int act=0;act<3;act++) {
            float own=152-act*56+marketInfo.y*10.5;
            float gap=own-travel;
            float nearest=own-round(gap/534.454)*534.454;
            if(abs(nearest-travel)>82) continue;
            float2 dir;
            float3 lamp=MatsuriPath(nearest,dir)+float3(0,5.4,0);
            float2 perp=float2(dir.y,-dir.x);
            float3 delta=lamp-p;
            delta.xz-=dir*clamp(dot(delta.xz,dir),-10,10);
            delta.xz-=perp*clamp(dot(delta.xz,perp),-6,6);
            float dd=dot(delta,delta);
            float3 l=delta*rsqrt(max(.001,dd));
            float3 hue=act==0?float3(1,.395,.082):act==1?float3(1,.104,.039):float3(.96,.059,.507);
            float bounce=saturate(dot(n,l))*.22;
            float flash=pow(saturate(dot(l,reflection)),24)*.84;
            spill+=hue*(bounce+flash)*(1-smoothstep(440,1810,dd));
        }
    }
    return spill;
}

float3 FestivalSurface(CityVSOut i,float3 n,float3 v,float night) {
    float3 p=i.extra.xyz;
    float3 tint=i.color.rgb;
    float3 r=reflect(-v,n);
    float edge=pow(1-saturate(dot(n,v)),2.6);
    float glow=max(0,frac(i.color.a)*8-.125);
    int style=int(floor(i.color.a+.00002));
    float upper=saturate(.48+.48*n.y);
    float3 cool=float3(.018,.52,1.18);
    float3 warm=float3(1.06,.35,.041);
    float3 fill=lerp(float3(.102,.048,.15),float3(.81,.64,.62),upper);
    fill+=warm*saturate(.17+.66*n.x+.22*n.y)*.56+cool*saturate(-n.x)*.49;
    float sheen=pow(saturate(1-abs(r.y-.27)),21)+.77*pow(saturate(1-abs(r.y+.18)),49);
    float3 kick=lerp(float3(1.2,.35,.061),float3(.027,.72,1),smoothstep(-.34,.2,r.x));
    float3 c=tint*fill*.81;
    float detail=1-smoothstep(82,314,length(i.world-cameraPos));
    float beat=.93+.07*sin(time*2.6+p.z*.31+p.x*.17);
    float power=glow*(.62+.71*night);
    if(style>=20) {
        // Vertical banners use the Japanese glyphs at the bottom of the
        // instrument atlas. Mip sampling keeps the strokes stable at range.
        Texture2D<float4> atlas=ResourceDescriptorHeap[315];
        int id=clamp(style-20,0,29);
        float2 glyph=(float2((id%10)*96,1760+(id/10)*96)+3+i.uv*90)/float2(1024,2048);
        float mask=atlas.SampleLevel(linearClamp,glyph,clamp(log2(max(.001,length(i.world-cameraPos)*.039)),0,4)).g;
        float2 f=abs(i.uv-.5);
        float border=smoothstep(.45,.48,f.x);
        float3 silk=float3(.041,.009,.052)+tint*(.052+.59*border);
        return lerp(silk,tint*power,saturate(mask*1.35));
    }
    if(style==0) {
        c+=kick*(.38*edge+.26*sheen)+tint*(.16+sheen*.58);
    } else if(style==1) {
        c=tint*(.19+power*beat*.80)+tint*edge*.17;
    } else if(style==2) {
        // Concentric bamboo ribs and a warm luminous centre inside washi.
        float rib=smoothstep(.61,.99,cos(p.y*29.4));
        float fibre=Noise3(p*float3(9.45,13.6,8.8))-.5;
        float ribs=(1-(.34*rib+fibre*.18)*detail);
        float warmBulb=pow(saturate(dot(n,v)),4);
        float borderShade=1-.39*pow(abs(n.y),4);
        c=tint*(.054+power*(.21+.66*warmBulb)*ribs)*borderShade
          +float3(1,.251,.018)*warmBulb*power*.28;
    } else if(style==3) {
        float weave=cos(15*p.y+sin(p.z*2.5))*cos(9.2*(p.z+p.x));
        float crest=smoothstep(.27,.92,weave);
        c+=tint*(.14+power*.79)+warm*detail*crest*.21+kick*edge*.23;
    } else if(style==4) {
        // Fine body scales nested below the hand-set copper seams.
        float2 uv=float2(p.z*1.43,atan2(p.y-9,p.x)*6.3661977);
        uv.x+=.5*fmod(floor(uv.y),2);
        float2 s=frac(uv)-.5;
        float ridge=1-smoothstep(.025,.116,abs(.21-s.x-s.y*s.y*1.29));
        float ridgeLine=ridge*detail*smoothstep(.01,.16,abs(p.x));
        float rim=smoothstep(.04,.48,upper);
        float flank=saturate(.48+.26*(p.y-8.8));
        c*=.33+.32*flank;
        c+=kick*(.48*edge+.29*sheen)+tint*(power*(.27+.43*flank)+.09+.41*sheen);
        c+=.24*tint*rim*float3(1,.28,.092)*exp2(-.3*abs(p.z-8));
        c+=float3(.063,.27,.84)*pow(1-upper,4.1)*.68;
        c*=.75+.07*sheen;
        float gill=p.y-9;
        c*=1-.27*exp2(-.29*gill*gill-1.57*abs(p.z-6.12));
        c+=float3(1,.48,.075)*(.03+.49*ridgeLine)*(.36+.64*upper);
    } else if(style==5) {
        c=tint*(.3+power)+kick*.17*edge+sheen*.47;
    } else if(style==6 || style==7) {
        float rib=1-smoothstep(.018,.13,min(i.uv.x,1-i.uv.x));
        c+=tint*power*(.82+.38*edge)+.13*kick+.27*warm*detail*rib;
    } else {
        c*=.53;
        c+=tint*power*(.30+.61*upper)+kick*(.23*edge+.12*sheen);
    }
    if(i.extra.w>86.5) return c;
    // Edge light from the lanterns around the float. The lowest parts of
    // each platform are shaded by the overhung lacquered cornice.
    float pool=exp2(-abs(abs(p.x)-7.1)*.94-abs(p.y-.86)*.98);
    c+=warm*pool*(.069+.21*upper)*(.67+.33*cos(p.z*2.3));
    if(style==0) c*=.61+.38*smoothstep(-.4,.89,n.y);
    float well=smoothstep(-3.3,2.66,p.y)*(1-smoothstep(2,5,p.y));
    float occlude=exp2(-.043*(p.x*p.x+p.z*p.z));
    c*=1-.43*well*occlude;
    float opposite=1-smoothstep(5,10,abs(p.x));
    float trim=exp2(-.21*abs(p.y-2.31))*opposite;
    // The underside of a scale falls into the shadow of the adjacent
    // row. Below it, a warmer band reflects from the lacquered deck.
    if(style==4 || style==3) {
        float under=1-smoothstep(-.64,.22,n.y);
        c*=1-.29*under;
        c+=warm*under*.13*exp2(-.187*abs(p.y-4.8));
    }
    c+=float3(.056,.017,.062)*trim;
    return c;
}
#endif
