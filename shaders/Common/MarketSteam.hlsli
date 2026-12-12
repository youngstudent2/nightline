#ifndef NIGHTLINE_MARKET_STEAM
#define NIGHTLINE_MARKET_STEAM
// Premultiplied single-scattering integral over the cooking area in the
// cloud composite. The bounds are in metres from the actual pan centre.
// Depth uses the same jittered opaque surface as the cloud resolve.
float KitchenCone(float3 p,float3 source,float3 axis,float slope) {
    float3 delta=p-source;
    float x=dot(delta,axis);
    float r=.112+max(0,x)*slope;
    float3 side=delta-axis*x;
    float d=dot(side,side)/(r*r);
    return (exp2(-d*1.26)+.51*(1-smoothstep(.45,1.01,d)))*smoothstep(-.12,.14,x)/(1+.056*x*x);
}

void SteamColumn(inout float4 volume,int id,float3 ro,float3 ray,float distanceLimit,float jitter) {
    float3 emissary=steamOrigin[id].xyz;
    float3 N=steamAxis[id].xyz;
    float phase=steamAxis[id].w;
    float3 R=float3(-N.z,0,N.x);
    float3 delta=ro-emissary;
    float3 p0=float3(dot(delta,R),delta.y,dot(delta,N));
    float3 dir=float3(dot(ray,R),ray.y,dot(ray,N));
    // Coarse interval in an oriented volume on the street side of the stall.
    float3 inv=1/(sign(dir)*max(abs(dir),1.e-5)+.0000001);
    float3 slab0=(float3(-5.3,-.12,-.44)-p0)*inv;
    float3 slab1=(float3(5.3,8.9,8.74)-p0)*inv;
    float3 amin=min(slab0,slab1),amax=max(slab0,slab1);
    float a=max(0,max(max(amin.x,amin.y),amin.z));
    float b=min(distanceLimit,min(min(amax.x,amax.y),amax.z));
    if(a>=b || volume.a<.013) return;
    float span=b-a;
    float distanceToShop=steamOrigin[id].w;
    float range=(1-smoothstep(94,205,distanceToShop))*(1-smoothstep(75,117,cameraPos.y));
    int steps=min(distanceToShop<34 ? 53:20,max(5,int(span*6.79)));
    float dt=span/steps;
    float3 p=p0+dir*(a+dt*jitter);
    float3 stepDir=dir*dt;
    float3 lampColor=steamColor[id].rgb;
    float3 ice=float3(.009,.57,1.20);
    float3 bronze=float3(1,.373,.087);
    float3 key=float3(1,.58,.31);
    float t=time;
    float eddy=t*1.43+phase;
    float dusk=saturate(.37+starVisibility);
    float3 crossBeam=normalize(float3(1,.78+.24*sin(phase),.53));
    float3 stage=normalize(float3(-1,.41+.13*cos(phase),.45));
    float wrap=.33+.67*pow(saturate(dot(dir,-crossBeam)*.5+.5),2);
    float view=.47+.53*pow(saturate(dot(dir,-stage)*.5+.5),2);
    [loop] for(int stepIndex=0;stepIndex<steps;++stepIndex,p+=stepDir) {
        float h=p.y;
        float height=max(h,0);
        float spill=smoothstep(.01,.90,h);
        float breeze=height*height*.031;
        float ripple=sin(2.04*height-eddy+.28*p.x);
        float2 track=float2((.13+.116*height)*ripple+.18*breeze,
                           spill*.98+height*.255+breeze+.156*ripple*spill);
        float2 q=p.xz-track;
        // Three adjacent pots feed one billowing plume under the fascia.
        float radius=.161+.46*min(height,4.3)+.20*max(0,height-4.3);
        float grate=1-smoothstep(.51,3.43,height);
        float d1=length(q*float2(.81,1));
        float d2=length((q-float2(-1.24,-.035))*float2(.91,1));
        float d3=length((q-float2(.97,.096))*float2(.94,1));
        float radial=lerp(d1,min(d1,min(d2,d3)*1.26),grate)/radius;
        float taper=(1-smoothstep(3.11,8.76,h))*smoothstep(-.11,.14,h);
        float towardRoad=smoothstep(-.44,.012,p.z)*(1-smoothstep(6.46,8.74,p.z));
        float streetFog=exp2(-.093*p.x*p.x-.21*(h-2.29)*(h-2.29)-.084*(p.z-3.12)*(p.z-3.12));
        // Radiance is scattered by both cooking vapour and suspended rain.
        float3 nuv=float3(q.x,p.y*.84-t*.98+phase,q.y);
        float curlX=Noise3(nuv*.82+float3(phase,0,0))-.5;
        float curlY=Noise3(nuv*.91+float3(0,11.73,phase))-.5;
        float3 curl=float3(curlX,curlY,curlX*curlY*2);
        float smoke=Fbm3(nuv*1.52+curl*1.81+float3(.157*t,0,phase));
        float d=radial+.97*curl.x+.85*(smoke-.5);
        float rolling=smoothstep(.382,.599,smoke+.54*curl.z);
        float boil=1.31+.19*cos(eddy*.76-.87*h);
        float plume=exp2(-1.78*d*d)*(.068+3.78*rolling*rolling)*boil/(1+.33*height);
        float medium=range*taper*towardRoad*(plume+streetFog*(.022+.071*rolling));
        if(medium<.00095) continue;
        float pink=KitchenCone(p,float3(-2.38,1.13,1.15),crossBeam,.058);
        float blue=KitchenCone(p,float3(2.38,1.13,1.15),stage,.048);
        float overhead=KitchenCone(p,float3(-1.8,4.8,1.43),normalize(float3(.64,-.70,.69)),.115);
        // Each two-colour lamp has a broader reflector behind a narrow core.
        // Near the glass itself the haze is backlit by the fixture.
        float3 socket = float3(abs(p.x)-2.38,h-1.13,p.z-1.15);
        float pointGlow=exp2(-6.6*dot(socket,socket));
        float spray=exp2(-.80*abs(h-1)-.26*p.z*p.z);
        float shade=exp2(-.35*abs(h-2.8)-.045*p.x*p.x);
        float3 scatter=lerp(float3(.24,.28,.39),float3(.028,.023,.061),dusk);
        scatter+=key*spray*.34+shade*(lampColor*.045+ice*.031);
        // Limit a second shaft in a warm and cool overlap, giving the
        // front, pink source visual priority without clipping its centre.
        float3 shafts=lampColor*(15.8*wrap*pink+.92*overhead)
                     +ice*(10.7*view*blue/(1+12.8*pink)+.94*overhead);
        scatter+=dusk*shafts/(1+.24*max(shafts.x,max(shafts.y,shafts.z)));
        scatter+=dusk*lerp(lampColor,ice,step(0,p.x))*pointGlow*9.8;
        scatter+=bronze*(.08+.31*rolling)*exp2(-1.33*height);
        float plumeLight=exp2(-.62*abs(h-2.4))*(.16+.77*rolling);
        float warm=exp2(-3.9*abs(h-.378)-1.48*abs(q.y));
        float billow=exp2(-1.74*abs(h-1.14))*(.05+1.22*rolling*rolling);
        scatter+=plumeLight*key*.21+float3(1,.61,.22)*warm*1.38;
        scatter+=float3(.62,.43,.38)*billow;
        scatter*=1-.25*smoothstep(12,80,distanceToShop);
        // Break the steam apart at fascia height, retaining dense steam
        // at the grill and the hot, backlit shafts near the lamps.
        float opening=smoothstep(2.1,3.8,h)*(1-smoothstep(4.8,7.35,h));
        medium*=1-opening*(.38+.24*(1-rolling));
        float tr=exp2(-1.4427*medium*dt);
        volume.rgb+=volume.a*(1-tr)*scatter;
        volume.a*=tr;
        if(volume.a<.014) break;
    }
}

float4 SteamAir(float4 layer,float2 pixel,float depth) {
    if(marketInfo.x<.5) return layer;
    float3 w=FrustumVector(pixel*invScreenSize-taaParams.xy*float2(.5,-.5));
    float farPlane=depth<=0 ? 32000:OpticalViewDepth(depth)*length(w);
    float3 ray=normalize(w);
    float4 medium=float4(0,0,0,1);
    float dither=frac(52.982*frac(dot(floor(pixel),float2(.06711056,.00583715))));
    [loop] for(int i=0;i<(int)marketInfo.x;++i) {
        float3 aim=steamOrigin[i].xyz+steamAxis[i].xyz*3.5+float3(0,3.61,0)-cameraPos;
        float at=dot(aim,ray);
        if(at<-8 || at>farPlane+8) continue;
        float3 side=aim-ray*at;
        if(dot(side,side)<72) SteamColumn(medium,i,cameraPos,ray,farPlane,.11+.78*dither);
    }
    return float4(medium.rgb+medium.a*layer.rgb,medium.a*layer.a);
}
#endif
