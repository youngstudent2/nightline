#ifndef NIGHTLINE_STALL_LIGHT
#define NIGHTLINE_STALL_LIGHT

// The axes and measurements below follow nightKitchen(). These two short
// tube fixtures and seven lanterns cast light close to the display. The
// contact terms are also available on adapters without ray tracing.
float MarketContact(float2 centre, float2 halfSize, float falloff) {
    float2 outside=max(abs(centre)-halfSize,0);
    return exp2(-dot(outside,outside)*falloff);
}

float3 StallBounce(float3 c,float3 p,float3 n,float3 v,float3 base,float rough,int tag,float night) {
    if(marketInfo.x<.5 || p.y>15 || p.y<3.8) return c;
    float3 eye=p-cameraPos;
    if(dot(eye,eye)>11025) return c;
    [loop] for(int i=0;i<int(marketInfo.x);++i) {
        float3 d=p-steamOrigin[i].xyz;
        if(dot(d,d)>130) continue;
        float3 outDir=steamAxis[i].xyz, across=float3(-outDir.z,0,outDir.x);
        float3 q=float3(dot(d,across),d.y,dot(d,outDir));
        if(q.z< -2.47 || q.z>10 || abs(q.x)>8) continue;
        float3 tint=steamColor[i].rgb;
        float3 blue=float3(.022,.57,1.00);
        float3 amber=float3(1,.264,.051);
        float distanceFade=1-smoothstep(72,104,length(eye));
        float weight=distanceFade*smoothstep(-2.47,-2.19,q.z)*(1-smoothstep(5.5,8,abs(q.x)));
        float2 pixel=q.xz;
        float floorPatch=step(.48,n.y)*(1-smoothstep(-1.13,-.97,q.y));
        float occlusion=0;
        // Prevent legs and feet from appearing to float above the paving.
        if(floorPatch>0) {
            float2 b=pixel-float2(4.325,.253);
            float shade=MarketContact(pixel+float2(.332,.02),float2(2.47,.47),5.73);
            float table=MarketContact(b,float2(.70,.55),2.6);
            float stools=MarketContact(float2(abs(b.x)-1.0,b.y),.235,12);
            float foot=MarketContact(pixel-float2(.346,1.29),float2(.17,.084),20);
            float eave=MarketContact(pixel+float2(.33,.48),float2(2.52,1.17),.81);
            occlusion=saturate(.88*shade+.52*table+.71*stools+.78*foot+.34*eave);
            c*=1-occlusion*.93*floorPatch*weight;
        }
        float3 spill=0;
        float3 spec=0;
        float3 mirrored=reflect(-v,n);
        float3 ex=float3(dot(mirrored,across),mirrored.y,dot(mirrored,outDir));
        [unroll] for(int s=-1;s<=1;s+=2) {
            float3 color=s==1?blue:tint;
            float3 l=float3(2.38*s,clamp(q.y,-.137,1.13),1.15)-q;
            float r2=dot(l,l);
            float3 target=l*rsqrt(.01+r2);
            float facing=dot(n,across*target.x+outDir*target.z+float3(0,target.y,0));
            spill+=color*(.29+.82*saturate(facing))/(1+1.4*r2);
            float3 h=float3(2.38*s,1.13,1.15)-q;
            float gleam=pow(saturate(dot(ex,h*rsqrt(.01+dot(h,h)))),lerp(118,18,rough));
            spec+=color*gleam*(.41+.69*weatherParamsA.x)/(1+.024*r2);
        }
        float bulb=clamp(round((q.x+.332)/.763),-3.,3.)*.763-.332;
        float3 h=float3(bulb,.72,.74)-q;
        float lamp=1/(1+dot(h,h)*2.23);
        spill+=amber*lamp*(.45+.66*saturate(n.y));
        float rim=1-saturate(dot(n,v));
        float3 lit=spill*(base*.79+.107+rim*rim*.36)+spec*(.19+.56*floorPatch)*(1-rough);
        // The top of the work surface is lit from below the eaves.
        if(tag==6 && q.y<1.03 && q.z>-.97 && q.x<5.9) {
            float inner=smoothstep(-.97,-.12,q.z)*(1-smoothstep(.74,1.03,q.y));
            c*=1-weight*inner*(.32-.23*saturate(n.y));
        }
        c+=weight*(.27+.87*night)*(1-.81*occlusion)*lit;
    }
    return c;
}
#endif
