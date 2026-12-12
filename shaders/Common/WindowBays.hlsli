#ifndef NIGHTLINE_WINDOW_BAYS
#define NIGHTLINE_WINDOW_BAYS
// Shared by raster surfaces, probe shading and specular rays. A facade
// keeps the same bay spacing and occupancy whichever side reflects it.
struct WindowBay {
    float2 grid, uv, border;
    float3 floorLight, suiteLight;
    float glazing;
    bool warm;
};

WindowBay Bays(float3 p,float3 n,float3 tangent,float3 base) {
    WindowBay bay;
    float address=round(abs(dot(p,n))*.5);
    float3 style=Hash23(float2(address,round(53*base.b+12*base.r)));
    // Ribbon offices, narrow residential frames, deep factory spandrels
    // and full-height hotel panes have four different rhythms.
    bool office=style.x<.27;
    bool flats=style.x>.46 && style.x<.79;
    bool loft=style.x>=.79;
    float2 spacing=office?float2(4.72,3.36):(flats?float2(2.61,3.16):
                   (loft?float2(5.05,5.63):float2(3.32,4.52)));
    bay.border=office?float2(.034,.165):(flats?float2(.091,.109):
                  (loft?float2(.116,.19):float2(.055,.063)));
    bay.grid=float2(dot(p,tangent),p.y-4.5)/spacing+float2(style.y,0);
    float2 cell=floor(bay.grid);
    bay.uv=saturate((frac(bay.grid)-bay.border)/(1-2*bay.border));
    float suiteSize=office?5:(flats?2:(loft?1:3));
    bay.floorLight=Hash23(float2(address,floor(cell.y/(office?1:2))));
    bay.suiteLight=Hash23(float2(floor(cell.x/suiteSize),cell.y)+float2(address*.373,address*.263));
    bay.glazing=style.z;
    bay.warm=base.r>base.b*.85 || (flats && style.y<.74) || style.z<.12;
    return bay;
}

float BayGain(WindowBay bay,float night,float distanceToEye) {
    float dim=smoothstep(420,1550,distanceToEye);
    float gain=lerp(.45,1.42,night)*lerp(.68,1.39,bay.floorLight.y)*lerp(.84,1.11,bay.glazing);
    float stripe=frac(bay.uv.y*9);
    float openness=smoothstep(.19,.37,stripe)*(1-smoothstep(.88,1,stripe));
    float blind=bay.suiteLight.z>.65 ? lerp(.56+.44*openness,.82,smoothstep(58,207,distanceToEye)) : 1;
    float rolled=bay.suiteLight.y>.53 && bay.suiteLight.z<.41?
        1-.65*smoothstep(.47+bay.suiteLight.z,.52+bay.suiteLight.z,bay.uv.y) : 1;
    return gain*blind*rolled*lerp(1,.85,dim);
}
#endif
