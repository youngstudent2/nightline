#ifndef NIGHTLINE_HUD_INSTRUMENTS
#define NIGHTLINE_HUD_INSTRUMENTS
// Virtual pixels at 900p. Keep all instrumentation against the edges and
// leave the lower-left quadrant open for traffic and low-level turns.
float GaugeLine(float2 p,float2 a,float2 b,float r) {
    float2 v=b-a;
    float2 d=p-a-v*saturate(dot(p-a,v)/max(.001,dot(v,v)));
    return 1-smoothstep(r-.65,r+.65,length(d));
}
float RoundPlate(float2 p,float2 extent,float radius) {
    float2 d=abs(p)-extent+radius;
    float dist=length(max(d,0))+min(0,max(d.x,d.y))-radius;
    return 1-smoothstep(-.59,.59,dist);
}
float KeyLegend(float2 p,int index,float scale) {
    return AtlasMask(p+float2(26.88,16.80),float2(128,80),
        float2(128*(index%8),1600+80*(index/8)),.42,scale);
}
float3 HintKey(float3 c,float2 p,int index,float opacity,float scale,float3 ink,float3 white,float3 aqua) {
    float trigger=index==4 || index==5;
    float bumper=index==6 || index==7;
    float w=trigger?18:bumper?22:index==3?26:17;
    float h=bumper?11:14;
    float2 u=p;
    if(trigger) u.x*=1-.18*p.y/h;
    if(bumper) u.y+=.009*p.x*p.x-1;
    float r=trigger?8:bumper?5:4;
    float cap=RoundPlate(u,float2(w,h),r);
    float fill=RoundPlate(u+float2(0,.5),float2(w-1.67,h-1.92),r-1);
    float lit=index==4 || index==0 ? flightAssist.w : index==7 || index==3 ? hudParams.w:0;
    float3 plate=lerp(white,aqua,saturate(lit));
    c=lerp(c,plate,cap*opacity);
    c=lerp(c,ink,fill*opacity*(.86-.81*lit));
    c=lerp(c,lerp(white,ink,lit),KeyLegend(p,index,scale)*opacity);
    return c;
}
float3 TakeoffTips(float3 c,float2 q,float2 size,float scale,bool race,bool pad,float3 ink,float3 white,float3 aqua) {
    // Three separate gestures on departure. Instructions move into the
    // pause guide automatically as the pilot builds speed.
    float age=hudParams.y;
    // Leave the hull clear when the fixed festival camera starts its pan.
    bool viewing=!race && abs(circuitInfo.w-6)<.5;
    float alpha=(1-(viewing?smoothstep(1.26,2.14,age):smoothstep(3.7,5.3,age)))
                *(1-smoothstep(24,48,witchSpeed));
    if(alpha<.003) return c;
    float2 p=q-float2(size.x*.5,size.y-(viewing?47:69)+12*(1-alpha));
    if(abs(p.x)<239 && abs(p.y)<40) {
        int slot=(int)clamp(floor((p.x+206)/137),0,2);
        float2 local=p-float2((slot-1)*137,0);
        float2 key=local+float2(slot==2?35:31,0);
        float bg=RoundPlate(local,float2(slot==2?67:59,23),9);
        c=lerp(c,ink,bg*.78*alpha);
        int action=slot<2?slot:race?3:2;
        c=HintKey(c,key,(pad?4:0)+action,alpha,scale,ink,white,aqua);
        float2 textAt=local+float2(slot==2?(race?0:6):1,16);
        float mask=Label(textAt,14+action,32,scale);
        c=lerp(c,white,mask*alpha);
    }
    float2 pause=q-float2(size.x-130,61);
    if(abs(pause.x)<90 && abs(pause.y)<37) {
        c=lerp(c,ink,alpha*.64*RoundPlate(pause,float2(77,20),8));
        float2 b=pause+float2(48,0);
        if(pad) {
            float disc=abs(length(b)-12.3);
            float lines=Box2(float2(b.x,abs(b.y)-4.25),float2(6,.94))+
                        Box2(b,float2(6,.93));
            c=lerp(c,aqua,alpha*saturate(Ink(disc-.85)+lines));
        } else {
            c=lerp(c,white,alpha*(RoundPlate(b,float2(21,12),4)-RoundPlate(b,float2(19.5,10.5),3)));
            c=lerp(c,white,alpha*KeyLegend(b,8,scale));
        }
        c=lerp(c,white,alpha*Label(pause+float2(15,15),34,30,scale));
    }
    return c;
}
float3 FreeDistrict(float3 c,float2 q,float scale,float3 ink,float3 white,float3 aqua) {
    float2 p=q-float2(72,73);
    float fade=(1-smoothstep(44,115,q.y))*(1-smoothstep(91,320,q.x));
    c=lerp(c,ink,.73*fade);
    float radius=length(p);
    // Orientation mark turns with the craft, the notches stay at true north.
    float arc=Ink(abs(radius-26)-.89);
    float ticks=GaugeLine(abs(p),float2(0,22),float2(0,29),1.0)
               +GaugeLine(abs(p),float2(22,0),float2(29,0),1.0);
    c=lerp(c,white,saturate(.42*arc+.83*ticks));
    float y=flightAssist.z;
    float2 nose=float2(cos(y)*p.x+sin(y)*p.y,-sin(y)*p.x+cos(y)*p.y);
    float2 k=float2(abs(nose.x),nose.y);
    float tip=Ink(max(k.x-.384*(k.y+17),k.y-6-k.x*.59));
    c=lerp(c,aqua,tip*lerp(1,.63,step(0,nose.x)));
    c=lerp(c,aqua,Label(p-float2(45,-32),5,24,scale));
    c=lerp(c,white,Label(p-float2(44,-8),circuitInfo.w>6.5?45:circuitInfo.w>5.5?44:28+(int)clamp(circuitInfo.w,0,5),39,scale));
    return c;
}

float3 SpeedArc(float3 c,float2 p,float scale,float3 ink,float3 white,float3 aqua,float3 coral) {
    // 246 degree instrument, speed needle on the outside, charge within.
    float r=length(p);
    float degrees=atan2(p.x,-p.y+.00001);
    float tick=(degrees+2.15)/4.30;
    float speed=saturate(witchSpeed/150);
    float3 glow=lerp(aqua,coral,saturate(hudParams.w*1.1));
    c=lerp(c,ink,.78*(1-smoothstep(62,132,r)));
    if(r>80 && r<123 && tick>-.018 && tick<1.018) {
        float outer=Ink(abs(r-109)-1.3);
        float a=frac(tick*36+.5)-.5;
        float major=1-step(.5,fmod(floor(tick*36+.5)+36,6));
        float stripe=Ink(abs(a)*11-lerp(.58,1.01,major))*Ink(abs(r-99+major*2)-3.3-major*1.9);
        float range=step(0,tick)*step(tick,1);
        float thin=Ink(abs(r-109)-2.21)*range;
        c=lerp(c,white,.27*range*outer);
        c=lerp(c,white,stripe*(.46+.50*major));
        c=lerp(c,glow,thin*(1-smoothstep(speed-.002,speed+.002,tick)));
        float needle=1-smoothstep(2.4,4.4,length(float2((tick-speed)*470,r-109)));
        c=lerp(c,white,needle);
    }
    // Preserve the silhouettes of numerals over bright shop signs.
    float kph=clamp(round(witchSpeed*3.6),0,540);
    int digits=kph>=100?3:kph>=10?2:1;
    float2 s=p+float2(21.42*digits,55);
    float mainDigits=Readout(s,kph,digits,84,scale);
    float drop=Readout(s-float2(1.4,2.8),kph,digits,84,scale);
    c=lerp(c,ink,.79*drop);
    c=lerp(c,white,mainDigits);
    c=lerp(c,glow,Label(p+float2(24,-16),0,28,scale));
    // Altitude symbol and numeric altitude share the opening in the dial.
    float2 alt=p-float2(0,-53);
    float2 icon=alt+float2(26,0);
    float mark=GaugeLine(float2(abs(icon.x),icon.y),float2(0,-6),float2(6,2),1.16)
              +GaugeLine(icon,float2(-6,5),float2(6,5),.87);
    float y=round(clamp(witchPos.y,0,999));
    int n=y>=100?3:y>=10?2:1;
    float meters=Readout(alt+float2(14,13),y,n,26,scale);
    meters+=Label(alt+float2(11-n*13,11),3,23,scale);
    c=lerp(c,aqua,saturate(mark));
    c=lerp(c,white,saturate(meters));
    // Segments are individually resolved even at 1280 x 720.
    float2 u=p-float2(0,74);
    u.x+=u.y*.38;
    float bar=Box2(u,float2(76,4))*smoothstep(.7,1.66,abs(frac((u.x+76)/9.5)*9.5-4.75));
    c=lerp(c,glow,bar*(u.x+76<windEnergy*152 ? 1:.17));
    c=lerp(c,white,Label(p+float2(26,-47),1,23,scale)*.91);
    return c;
}
#endif
