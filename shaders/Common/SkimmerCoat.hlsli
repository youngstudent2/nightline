#ifndef NIGHTLINE_SKIMMER_COAT
#define NIGHTLINE_SKIMMER_COAT
// Soft images of the illuminated facades either side of the central canal.
// The clear coat sits above the metallic flake layer, so its reflectivity is
// independent of the base pigment. Filter distant stripes in angular space.
float3 DockCoat(float3 p, float3 reflected, float rough, float NoV, float glass) {
    float side=reflected.x<0 ? -1:1;
    float rx=max(.08,abs(reflected.x));
    float travel=(57-side*p.x)/rx;
    float2 hit=p.zy+reflected.zy*travel;
    float2 uv=(hit+float2(side*6,-3))/float2(100,8.1);
    float blur=rough*max(0,travel);
    float fade=(1-smoothstep(155,259,hit.y))*smoothstep(-18,17,hit.y)
        * (1-smoothstep(33,49,abs(p.x))) * (1-smoothstep(440,630,abs(p.z+90)))
        * smoothstep(.10,.54,rx);
    float2 edge=abs(frac(uv)-.5);
    float signMask=1-smoothstep(.038,.085+.0042*blur,edge.x);
    float mullion=1-smoothstep(.020,.033+.0025*blur,.5-edge.x);
    float windowMask=.5+.5*cos(uv.y*6.28318);
    float rails=.12+.88*windowMask*windowMask;
    float3 sign=side<0?float3(1.52,.059,.32):float3(.031,1.04,1.7);
    float3 tube=lerp(float3(.098,.32,.87),float3(.87,.09,.34),.5+.5*sin(hit.x*.039));
    float narrow=1-smoothstep(.16,.37,edge.x);
    float3 outside=(tube*.32*rails*narrow + sign*(1.13*signMask+.34*mullion));
    float fresnel=.13+.87*pow(1-saturate(NoV),3);
    return outside*fade*(fresnel+.22*glass)*saturate(1.2-1.45*rough)*(.72+.40*weatherParamsA.x);
}

// Minute variations in clear lacquer scatter grazing light. Entire pattern
// follows the wing, including its roll, rather than swimming in world space.
float Pearlescent(float3 hull,float3 n,float3 v,float grain) {
    float3 halfVec=normalize(v+normalize(float3(-.45,.83,-.56)));
    float gloss=pow(saturate(dot(halfVec,n)),24);
    float metallicFlake=.7+.3*grain;
    return gloss*metallicFlake*(.69+.31*cos(hull.x*4.4+hull.z*.32));
}
#endif
