#ifndef NIGHTLINE_EVENING_WALK
#define NIGHTLINE_EVENING_WALK

// A constant-speed, closed pedestrian path. Two opposite streams join via
// tangent half-circles at the ends, never wrapping a walker across a road.
// Locomotion uses the same clock as traffic for actual motion vectors.
float3 EveningWalkVertex(CityVSIn actor,float seconds,out float3 normal) {
    const float radius=.638;
    float extent=abs(actor.extra.y);
    float halfPath=2*extent+3.14159265*radius;
    float speed=1.15+.39*frac(dot(actor.uv,float2(.2517,.5371)));
    float d=frac(actor.color.a+seconds*(.5*speed/halfPath))*2;
    float signDir=d<1 ? 1:-1;
    float progress=frac(d)*halfPath;
    float s,c;
    sincos(max(0,progress-2*extent)/radius,s,c);
    float2 turn=signDir*float2(radius*c,min(progress,2*extent)-extent+radius*s);
    float2 forward=signDir*float2(-s,c);
    if(actor.extra.y<0) {
        forward=forward.yx*float2(1,-1);
        turn=turn.yx*float2(1,-1);
    }
    float2 right=float2(forward.y,-forward.x);

    float3 p=actor.position;
    float joint=actor.extra.x;
    float deck=4.6095;
    if(joint>3) {
        // The vertex payload carries the two nearest terrace boundaries.
        // Fit both feet to the small pavement height transition, smoothly
        // lifting the torso as its centre passes over the curb.
        uint code=uint(joint);
        joint=float(code&7)-2;
        float2 edge=float2((code>>3)&63,(code>>9)&511)*float2(.0625,.125)-float2(2,32);
        float2 inward=float2((code>>18)&1,(code>>19)&1)*2-1;
        float2 contact=turn+right*p.x*(1-smoothstep(.1,.8,p.y));
        float2 local=actor.extra.y<0 ? contact.yx:contact;
        float2 inside=(local-edge)*inward;
        deck+=.008*smoothstep(-.16,.084,min(inside.x,inside.y));
    }
    float gait,lift;
    sincos(4.63*speed*seconds+actor.color.a*27.53,gait,lift);
    // +/-1 legs, +/-2 arms. The support foot stays down while the other
    // clears the ground. The upper body bobs twice per stride.
    float side=sign(joint);
    float knee=max(0,side*lift);
    float swing=side*gait;
    float height=p.y;
    p.y+=.024*lift*lift*smoothstep(.12,.79,height);
    if(abs(joint)==1) {
        float weight=saturate((.827-height)/.725);
        p.z+=weight*.286*swing+.134*knee*(1-abs(2*weight-1));
        p.y+=.139*knee*knee*weight;
    } else if(abs(joint)==2) {
        float weight=saturate((1.365-height)/.55);
        p.z-=.175*swing*weight;
        p.y+=.031*swing*swing*weight;
    }
    float2 centre=actor.uv+turn+right*p.x+forward*p.z;
    float2 nxz=right*actor.normal.x+forward*actor.normal.z;
    normal=float3(nxz.x,actor.normal.y,nxz.y);
    return float3(centre.x,deck+p.y,centre.y);
}

void EveningWalkPose(CityVSIn actor,inout CityVSOut o,inout bool hidden) {
    // Cull entire paths together, including all seam vertices. Course-level
    // distant traffic remains independent of the ground-level detail pass.
    float3 delta=cameraPos-float3(actor.uv.x,5.5,actor.uv.y);
    float limit=316+abs(actor.extra.y);
    if(dot(delta,delta)>limit*limit) {
        hidden=true;
        return;
    }
    float3 oldNormal;
    o.world=EveningWalkVertex(actor,time,o.normal);
    o.previous=EveningWalkVertex(actor,upscaleParams.w,oldNormal);
    o.extra.xy=float2(.56,0);
}

float3 EveningWalkColor(float3 tint,float emit,float3 n,float3 v,float3 p,float night) {
    float rim=pow(saturate(1-dot(n,v)),3);
    // Warm stall light on jackets and cool wet highlights on umbrellas.
    float3 lamp=lerp(float3(.39,.79,1),float3(1,.43,.16),
                     .5+.5*sin(p.x*.245+p.z*.307));
    float high=saturate(n.y);
    float ground=smoothstep(4.49,5.48,p.y);
    float3 bounce=lamp*(.19+.21*high)*(.41+.59*night);
    float3 base=tint*(.34+.41*high+bounce)*(.57+.43*ground);
    float rain=saturate(weatherParamsA.x);
    float3 sheen=lerp(lamp,float3(.62,.88,1),high);
    return base+tint*emit+sheen*rim*(.049+.143*rain)+high*high*.038;
}
#endif
