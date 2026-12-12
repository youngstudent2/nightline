#ifndef NIGHTLINE_SKY_FERRIES
#define NIGHTLINE_SKY_FERRIES

// One-dimensional routes; the ferry's flight plan and fixed panel coordinates
// fit the same payload as the road vehicles. Fade the silhouette in the outer
// mist and suppress the long motion vector when a dispatch wraps.
float3 SkyFerryPoint(CityVSIn a,float t,float3 local,out float travel) {
    const float speed=a.extra.y;
    const float span=abs(speed)>=50 ? 2240 : 3320;
    travel=(frac(.5+(a.uv.x+t*speed)/span)-.5)*span;
    const float shore=.5*span-abs(travel);
    const float visibility=smoothstep(5,86,shore);
    const float altitude=abs(a.extra.x);
    const float lateral=a.uv.y;
    const float bob=.43*sin(.71*t+a.uv.x*.059)+.21*sin(1.42*t+lateral*.021);
    const float3 anchor=a.extra.x>0 ? float3(lateral,altitude+bob,travel):
                                     float3(travel,altitude+bob,lateral);
    return anchor+local*visibility;
}
float3 FerryWorldVector(float3 p,float2 lane) {
    float s=sign(lane.y);
    return lane.x>0?float3(p.x*s,p.y,p.z*s):float3(p.z*s,p.y,-p.x*s);
}

void SkyFerryPose(CityVSIn a,inout CityVSOut o,inout bool hidden) {
    float track,oldTrack;
    float3 p=FerryWorldVector(a.position,a.extra.xy);
    o.world=SkyFerryPoint(a,time,p,track);
    o.previous=SkyFerryPoint(a,upscaleParams.w,p,oldTrack);
    if(abs(track-oldTrack)>256) o.previous=o.world;
    o.normal=FerryWorldVector(a.normal,a.extra.xy);
    int corner=int(frac(a.color.w)*8);
    o.uv=float2(corner==1 || corner==2?1:0,corner<2?1:0);
    o.color.w=floor(a.color.w);
    o.extra.xy=float2(.235,.42);
    hidden=abs(track)>(abs(a.extra.y)>=50?1115:1655);
}

float3 SkyFerryColor(CityVSOut a,float3 n,float3 v,float night) {
    const int panel=(int)round(a.color.a);
    const float2 uv=a.uv;
    const float2 q=uv*2-1;
    float3 hue=a.color.rgb;
    const float glow=a.extra.z;
    const float top=saturate(n.y);
    const float face=saturate(dot(n,v));
    const float edge=pow(1-face,3);
    float3 r=reflect(-v,n);
    float wash=.5+.5*sin(a.world.x*.043+a.world.z*.029);
    float3 dock=lerp(float3(.036,.37,.79),float3(.85,.069,.17),wash);
    float3 chrome=lerp(dock*.43,float3(.28,.42,.65),smoothstep(-.09,.48,r.y));
    float skyline=exp2(-12*(r.y+.18)*(r.y+.18));
    chrome+=dock*skyline*(.36+.32*cos(74*r.x+11*r.z));
    float3 lit=hue*(.25+.39*top+(.06+.16*night)*dock+.19*(1-night));
    lit+=chrome*(.041+.48*edge);
    float detail=saturate(1-max(fwidth(uv.x),fwidth(uv.y))*9);
    if(panel==1) {
        float slat=smoothstep(.13,.28,abs(frac(uv.x*12)-.5));
        float lip=smoothstep(.8,.94,max(abs(q.x),abs(q.y)));
        return lit*lerp(1,.5+.42*slat+.08*lip,detail)+.047*lip;
    }
    if(panel==2 || panel==3) {
        // Windows, lit vestibules and rolled anodised mullions. The light
        // pattern is locked to this panel, independent of ferry position.
        float bay=uv.x*(panel==2 ? 3:8);
        float mullion=smoothstep(.32,.45,abs(frac(bay)-.5));
        float rim=smoothstep(.77,.98,abs(q.y));
        float clear=1-max(rim,mullion)*detail;
        float cabin=frac(floor(bay)*.618+.27);
        float3 tungsten=lerp(float3(.087,.41,.66),float3(1.03,.432,.139),step(.34,cabin));
        float3 interior=tungsten*(.28+.97*cabin)*(.53+.54*uv.y)*night;
        float3 pane=lerp(interior,chrome,.36+.53*edge);
        if(panel==2) pane=chrome*.74+lit*.38+glow*float3(.18,.54,.74);
        return lerp(float3(.043,.061,.079),pane,clear);
    }
    if(panel==4) {
        float phase=.5+.5*sin(time*4.71+a.world.y*.33);
        return lit+hue*glow*(.33+1.34*phase*phase*phase*phase);
    }
    if(panel==5 || panel==7) {
        float radius=length(q);
        float hot=1-smoothstep(.27,.94,radius);
        float guide=1-smoothstep(.084,.183,abs(radius-.76));
        float3 light=hue*(guide+hot*.37)+hot*hot*.41;
        // A two-pole spinning highlight in the lift-fan stator.
        float s,c;
        sincos(12*time,s,c);
        float blade=abs(dot(q,float2(s,c)));
        float rotor=(1-smoothstep(.027,.142,blade))*detail;
        return lit*.27+light*glow*(1+.19*rotor);
    }
    if(panel==6) {
        float ridge=smoothstep(.34,.49,abs(frac(uv.x*17)-.5));
        float brace=step(.855,max(abs(q.x),abs(q.y)));
        float tape=step(.57,q.y)*step(abs(q.x),.74);
        return lit*(1-(ridge*.33+brace*.45)*detail)+float3(.97,.64,.214)*tape*.64;
    }
    return lit+hue*glow;
}
#endif
