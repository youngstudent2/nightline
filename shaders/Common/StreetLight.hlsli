#ifndef NIGHTLINE_STREET_LIGHT_HLSLI
#define NIGHTLINE_STREET_LIGHT_HLSLI

// Approximate the coloured light cast beyond the limited set of local lights.
// All positions are in metres, with a common wet film across painted markings.
float3 StreetPalette(float id) {
    float3 amber=lerp(float3(1.27,.106,.037),float3(1.36,.62,.174),smoothstep(.035,.44,id));
    float3 blue=lerp(float3(.035,.6,1.18),float3(.96,.04,.292),smoothstep(.75,.94,id));
    return lerp(amber,blue,smoothstep(.45,.54,id));
}

float3 LanternLight(float3 p,float3 n,float3 base,float night) {
    float3 cell=floor(p/float3(13,60,13));
    float tint=Hash23(cell.xz).x;
    float close=exp2(-abs(p.y-8.8)*.28);
    float phase=lerp(p.z,p.x,abs(n.z));
    float band=pow(abs(cos(phase*.247)),3);
    return (base+.047)*StreetPalette(tint)*close*(.33+band*.43)*(.42+.58*night);
}

// Resolve one row of storefronts. Project the view ray across the wet film
// to the bottom of the lightboxes. Turbulence broadens reflected lettering
// in depth, leaving the lights long and narrow on a low approach.
float3 ArcadeReflection(float across,float along,float row,float2 ray,float2 jitter,
                        float wet,float grazing,float pitch,float strength) {
    float2 hit=float2(across,along)+ray*4.73;
    float side=hit.x<0?-1:1;
    float key=row*.91+side*133.f;
    float bay=hit.y*.092+key*.538;
    float3 choice=Hash23(float2(key,floor(bay)));
    float offset=abs(frac(bay)-.5);
    float gap=1-smoothstep(.31,.499,offset);
    float width=abs(hit.x)-(8.73+choice.y*4.1);
    float source=exp2(-width*width*(.041+.068*pitch));
    float3 paint=StreetPalette(choice.x);
    float scatter=clamp(.54+.41*jitter.y+.31*jitter.x,.08,1.26);
    float glint=exp2(-2.6*width*width)*(.18+.82*choice.z);
    float3 reflection=paint*(source*.27+glint*.39)*gap*scatter;
    // Narrow head-on reflections of overhead lights. Use the same x,z
    // offsets used to hang the lamps in AvenueFace.inl.
    float2 lamp=float2(across,along)+ray*6.24;
    float x=abs(lamp.x)-4.4;
    float z=abs(frac(lamp.y*.01)-.5)*100;
    float l=min(abs(z-9),abs(z-27));
    float shimmer=exp2(-x*x*2.69-l*l*.061)*saturate(.69+jitter.x*.57);
    float3 bulb=lerp(float3(1,.54,.207),float3(.33,.69,1),choice.z);
    reflection+=bulb*shimmer*.39;
    return reflection*strength*wet*(.17+.83*grazing);
}

float3 WetStreetSurface(float3 p,float3 v,float3 n,float roughness,float night,int tag,
                        float3 incoming,float3 albedo,float pixelSpan) {
    float depth=length(p-cameraPos);
    float wet=saturate(weatherParamsA.x);
    float near=1-smoothstep(128,423,depth);
    float pitch=max(.125,v.y);
    float grazing=saturate(1-v.y);
    float below=1-smoothstep(7,19,p.y);
    float2 grid=float2((floor(p.x/91)+.5)*91,round(p.z*.01)*100);
    if(abs(p.x)<73) grid.x=sign(p.x)*51;
    float2 a=p.xz-grid;
    float2 d=abs(a);
    float ew=smoothstep(-3,3,d.x-d.y);
    float edge=lerp(d.x,d.y,ew);
    float lightAtKerb=saturate(1-abs(edge-8.8)*.089);
    float3 ambient=float3(.027,.047,.091)*(.95+lightAtKerb*.33);
    float3 light=0;
    float outline=1;
    float grain=0;
    float pool=.28;
    if(near>.001) {
        // Aggregate, fines and gathered rain share stable world space. Fade
        // each frequency at its own footprint instead of blurring the whole
        // material when it recedes into the distance.
        float2 uv=float2(.821*p.x+.571*p.z,.821*p.z-.571*p.x);
        float fine=1-smoothstep(.024,.102,pixelSpan);
        float coarse=1-smoothstep(.071,.328,pixelSpan);
        float aggregate=FastFbm2D(uv*5.37);
        float chip=Noise3(float3(uv*44.65,13.71));
        grain=((aggregate-.5)*.97*coarse+(chip-.5)*.84*fine)*near;
        float hollows=FastFbm2D(uv*.23)*.63+FastFbm2D(p.xz*.72)*.26+.11*aggregate;
        float track=abs(abs(edge-2.84)-.83);
        float rut=(1-smoothstep(.115,.406,track))*smoothstep(8,21,max(d.x,d.y));
        pool=smoothstep(.489,.563,hollows+.067*rut+.022*grain);
        float liquid=wet*(.27+.73*pool);
        float2 ripples=FastFbm2Grad(uv*2.17)*coarse*.67+FastFbm2Grad(p.xz*.843)*.48;
        if(weatherParamsA.y>.05 && depth<57 && liquid>.12) {
            float2 ring=RainRing(p.xz*1.93,.93);
            ripples+=ring*(1.89*liquid*weatherParamsA.y*(1-smoothstep(28,57,depth)));
        }
        float2 jitter=ripples*(1-.42*pool)+grain*float2(.66,1.19);
        float2 ray=(-v.xz+jitter*(.039+.023*wet))/pitch;
        float sheen=(.13+liquid*.92)*(1-.41*roughness);
        float2 fade=1-smoothstep(13,24,d);
        if(fade.x>.005)
            light+=ArcadeReflection(a.x,p.z,grid.x,ray,jitter,sheen,grazing,pitch,fade.x);
        if(fade.y>.005)
            light+=ArcadeReflection(a.y,p.x,grid.y,ray.yx,jitter.yx,sheen,grazing,pitch,fade.y);
        // Blend diffuse spill across intersections. Sharp nearest-axis
        // switches would leave an X-shaped edge across every crossing.
        float3 west=StreetPalette(FastFbm2D(float2(p.x*.081,p.z*.061)));
        float3 east=StreetPalette(FastFbm2D(float2(p.z*.081,p.x*.061)+9.17));
        float3 diffuse=lerp(west,east,ew);
        float spread=.026+.057*lightAtKerb;
        float2 hot=abs(d-float2(4.4,23));
        float lamp=exp2(-.18*hot.x*hot.x-.036*hot.y*hot.y);
        light+=diffuse*spread*(.60+.6*aggregate)+float3(.16,.093,.041)*lamp;
        outline=1-.19*rut;
        if(tag==0) {
            // Staggered concrete sidewalk slabs with inlaid joints. Pixel
            // coverage keeps the bevels from blinking under fast motion.
            float2 tile=p.xz/float2(1.24,.68);
            tile.x+=frac(floor(tile.y)*.5);
            float2 gap=abs(frac(tile+.5)-.5)*float2(1.24,.68);
            float w=max(.008,pixelSpan*.49);
            float grout=1-smoothstep(.006-w,.018+w,min(gap.x,gap.y));
            float slab=Hash23(floor(tile)).x;
            outline*=1+(.26*(slab-.5)-.71*grout*saturate(.045/w))*near;
            light*=.69;
            ambient*=1.11;
        }
        if(tag==30) {
            // Reflective grit is slightly brighter on old thermoplastic,
            // even where the wet surrounding asphalt reflects a bright sign.
            float intact=smoothstep(.10,.39,max(albedo.r,albedo.b));
            light+=albedo*(.12+.47*intact)*(.95+.53*grain);
        }
        light*=near;
    }
    float3 boost=ambient+light*(.67+.33*below);
    float3 surface=incoming*lerp(.99,.70+.23*pool,night*near);
    surface+=boost*(.34+.72*night)*saturate(n.y);
    return max(0,surface*outline*clamp(1+grain*(.58-.39*pool),.52,1.55));
}

// Keep the additive call available to raster variants that do not expose
// the incoming surface colour or its depth gradients.
float3 StreetBounce(float3 p,float3 v,float3 n,float roughness,float night,bool road) {
    return WetStreetSurface(p,v,n,roughness,night,road?2:0,0,0,length(cameraPos-p)*.002);
}
#endif
