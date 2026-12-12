#ifndef NIGHTLINE_TURBINE_MIST
#define NIGHTLINE_TURBINE_MIST

// Integrate the light from a tapering ion column in hull space. A ray crossing
// the two nacelles at an oblique angle sees a much shorter length of hot gas.
// Clip each integral against the opaque hull and scenery in the depth buffer.
float3 TurbineColumn(float3 eye,float3 dir,float limit,float reach,float boost) {
    float3 invD=rcp(dir+1e-7);
    float3 p=(float3(-.54,-.54,0)-eye)*invD;
    float3 q=(float3(.54,.54,reach)-eye)*invD;
    float3 lo=min(p,q),hi=max(p,q);
    float a=max(max(0,lo.x),max(lo.y,lo.z));
    float b=min(min(limit,hi.x),min(hi.y,hi.z));
    if(a>=b) return 0;

    const int slices=14;
    float stepLength=(b-a)/slices;
    float3 at=eye+dir*(a+.5*stepLength);
    float2 sum=0;
    [loop] for(int i=0;i<slices;i++,at+=stepLength*dir) {
        float u=saturate(at.z/reach);
        float wave=at.z*10-time*38;
        float2 swirl=float2(sin(wave+sin(at.z*4.2)),cos(wave*.83+time*13));
        float2 radial=at.xy+.019*u*swirl;
        float rsq=dot(radial,radial);
        float cell=.5+.5*cos(at.z*9.3-.36*sin(time*21));
        float width=(.20+.028*cell)*(1-.58*u);
        float core=exp2(-rsq*2.05/(width*width));
        float mist=exp2(-rsq*2.92/(.145+.035*u));
        float thermal=pow(1-u,1.24);
        sum+=float2(core*(.8+.36*cell),mist*(1+.17*swirl.x))*thermal;
    }
    return (float3(.58,4.8,7.4)*sum.x+float3(.039,.31,1.95)*sum.y)
        *stepLength*(.86+boost*.78);
}

float3 TurbineMist(float2 uv,float depth) {
    if(witchHeadUp.w>.5) return 0;
    float2 xy=(uv*float2(2,-2)+float2(-1,1))*tan(.5*fovY);
    float3 viewRay=cameraForward+cameraRight*(xy.x*aspect)+cameraUp*xy.y;
    float rayLength=length(viewRay);
    float limit=OpticalViewDepth(depth)*rayLength;
    float3x3 toLocal=float3x3(witchHeadRight.xyz,witchHeadUp.xyz,-witchHeadForward.xyz);
    float3 eye=mul(toLocal,cameraPos-witchPos)-float3(0,0,3.235);
    float3 dir=mul(toLocal,viewRay/rayLength);
    float boost=hudParams.w;
    float cruise=smoothstep(9,67,witchSpeed);
    float reach=lerp(1.87,1.32,cruise)+.0035*witchSpeed+3.0*boost;
    float3 c=eye-float3(0,0,reach*.5);
    float3 nearest=c+dir*clamp(-dot(dir,c),0,limit);
    if(dot(nearest,nearest)>5.1+.25*reach*reach) return 0;
    return TurbineColumn(eye-float3(1.52,0,0),dir,limit,reach,boost)
          +TurbineColumn(eye+float3(1.52,0,0),dir,limit,reach,boost);
}
#endif
