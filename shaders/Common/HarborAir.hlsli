#ifndef NIGHTLINE_HARBOR_AIR
#define NIGHTLINE_HARBOR_AIR
// Diffuse skyglow from the port and the financial district, trapped beneath
// a rain inversion. Sky, ocean and distant towers must share the horizon.
float3 HarborSkyglow(float3 ray) {
    float warm = pow(saturate(dot(ray,normalize(float3(.39,.03,.92)))),10);
    float harbor = pow(saturate(dot(ray,normalize(float3(-.83,.045,.58)))),6);
    float stratus = FastFbm3D(ray*float3(5.3,13,5.3)+float3(time*.009,0,-time*.012));
    float humid = (.76+.44*stratus) * (1-.26*weatherParamsA.w);
    float3 air = lerp(float3(.052,.096,.147),float3(.16,.103,.121),warm*.84);
    return (air+float3(.012,.070,.079)*harbor)*humid;
}

float3 HarborMist(float3 source,float3 p) {
    float3 delta=p-cameraPos;
    float distance=length(delta);
    float3 ray=delta/max(distance,.01);
    float basin=exp(-max(0,p.y)*.018);
    float high=smoothstep(85,315,cameraPos.y);
    float3 fog=HarborSkyglow(ray);
    float3 mid=lerp(float3(.026,.072,.114),float3(.09,.038,.065),
                 .5+.5*sin(p.z*.007+p.x*.011));
    float turbulence=FastFbm3D(p*float3(.004,.014,.004)+windParams.w*float3(.00035,0,.0001));
    float humidity=lerp(.68,1.21,turbulence) * (1+.19*weatherParamsA.y);
    // Above the inversion the air is much clearer. Preserve the gradual
    // transition from street-level vapour to silhouettes beyond the bay.
    float highRay=high*smoothstep(34,283,.64*p.y+.36*cameraPos.y);
    float extinction=lerp(.0022,.00081,high)*(1-.38*highRay);
    float optical=(1+.7*basin)*max(0,distance-50)*extinction*humidity;
    float opacity=1-exp(-optical);
    float3 light=lerp(mid*.72,fog,smoothstep(235,1800,distance));
    // Warm diffusion behind the tower helps separate the end of the canal.
    float3 spire=p-float3(0,150,410);
    float onSpire=1-smoothstep(60,116,length(spire.xz));
    light+=float3(.078,.032,.016)*exp(-dot(spire,spire)*.000018);
    // In-scatter at the traffic hub. Integrate a localized halo even
    // when the visible facade is well beyond the intersection.
    float3 hub=float3(0,83,317)-cameraPos;
    float3 closest=hub-ray*clamp(dot(hub,ray),0,distance);
    closest.y*=.76;
    float aureole=exp(-dot(closest,closest)/18500.0);
    float aboveDock=exp(-max(p.y-35,0)*.0093);
    float3 harborScatter=lerp(float3(.16,.065,.116),float3(.61,.214,.12),aboveDock);
    light+=aureole*harborScatter*(.46+.67*turbulence)*smoothstep(90,490,distance);
    // A denser fog bank between the pier lights and the shaded tower,
    // with the tower reflecting the colder sky above the inversion.
    float pierHeight=33+27*turbulence+8*sin(p.x*.022);
    float pier=exp(-abs(p.y-pierHeight)*.019);
    float breakup=FastFbm3D(p*float3(.014,.035,.014)+float3(time*.076,0,time*.02));
    float reveal=onSpire*(1-pier*.75)*smoothstep(90,350,distance);
    light*=lerp(1.0,.38,reveal);
    opacity*=lerp(1.0,.62,reveal);
    light+=float3(.095,.045,.124)*pier*breakup*aureole;
    // A continuous, backlit layer of rain drifts up from each working quay.
    // The ray crosses the vapour bank on the way to the lit glass. Integrating
    // it in world space avoids building-sized slabs of tinted fog.
    float3 front=lerp(cameraPos,p,saturate((cameraPos.y-94)/max(1,cameraPos.y-p.y)));
    float bank=FastFbm2D((front.xz+time*float2(2.8,1.1))*.0023);
    float port=.5+.5*sin(front.x*.006+front.z*.003+2.4*bank);
    float low=exp(-max(p.y-26,0)*.0102);
    float3 glow=lerp(float3(.006,.095,.207),float3(.174,.026,.075),port);
    float3 dock=front-float3(527,98,-106);
    glow+=float3(.18,.066,.011)*exp(-dot(dock.xz,dock.xz)*.000013);
    light+=high*glow*low*humidity*(.22+.85*breakup);
    // City light carries less strongly through the upper layer. Dark,
    // warm-windowed towers stand off against the cold atmospheric limb.
    float tower=highRay*smoothstep(420,1400,distance);
    float crest=smoothstep(65,300,p.y);
    float3 cold=lerp(float3(.016,.048,.113),float3(.06,.046,.105),port*.5);
    light=lerp(light,cold+float3(.014,.007,.003)*breakup,tower*(.23+.55*crest));
    light*=1-high*(.13+.20*bank);
    float beyond=smoothstep(1420,3310,distance)*high;
    light+=beyond*float3(.018,.038,.062)*(.52+.48*breakup);
    // Slant-lit sheets of rain behind the downtown district. The first
    // line of roofs stays clean against the light pouring over the harbour.
    float layer=smoothstep(654,1280,distance)*(1-smoothstep(1840,2230,distance));
    float bankLight=.5+.5*sin(front.x*.006+front.z*.004+.44+2*bank);
    float3 back=lerp(float3(.01,.17,.27),float3(.30,.068,.059),bankLight);
    float backFade=exp(-max(0,p.y-26)*.0068);
    light+=back*layer*high*backFade*(.4+.75*turbulence);
    opacity*=1-.18*tower+.056*beyond;
    return lerp(source,light,opacity*starVisibility*.96);
}
#endif
