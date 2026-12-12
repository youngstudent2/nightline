// Computed on the game thread from the same flight pose and world clock as
// the traffic vertex shader. The audio thread receives only scalar targets.
struct RoadSource {
    float level=0, pan=0, shift=1;
};

struct StreetMix {
    std::array<RoadSource,8> cars{};
    std::array<RoadSource,4> air{}; // two directions of trams and low air cabs
    float crowd=0, kitchen=0, tablePan=0, music=0, musicPan=0, wetness=0;
    bool live=false;
};

float Frac(float n) { return n-std::floor(n); }

// Mirror the ground-lane alignment and signal plan in Common/Traffic.hlsli.
// Only sample the nearest north/south and east/west blocks. A 30 m falloff
// fades each vehicle out before a source is reused for the next departure.
float LaneOffset(int route, float z, float s) {
    using world_detail::ramp;
    const auto pier=[&](float at){return 1-ramp(9,38,std::abs(z-at));};
    if(route>=140) return s*(route==140?5.52f:11.53f);
    const float lane=2.85f*s;
    if(route==14) return lane+1.53f*s*pier(-784)-1.83f*(pier(-519)+pier(44));
    if(route==16) return lane+(1.7f*s-.43f)*pier(-542)+.98f*pier(800);
    if(route==19) return lane+(4.11f-1.55f*s)*(1-ramp(212,270,std::abs(z+118)))
        +(1.91f*s-.7f)*pier(228);
    if(route==21) return lane+.92f*s*pier(800);
    if(route>=42 && route<=58 && (route&1)==0) return lane+3.29f*pier(-504);
    if(route==53) return lane+2.41f*pier(544);
    if(route==57) return lane+(1.51f*s-1.32f)*pier(77);
    if(route==63) return lane+(5.85f-1.18f*s)*(1-ramp(53,87,std::abs(z-540)));
    if(route==76 || route==77) return 4.43f*s;
    return lane;
}

StreetMix StreetAt(const FlightState& f,float time,float wetness) {
    using world_detail::ramp;
    StreetMix a;
    const auto [x,y,z]=f.position;
    const float edge=std::max(std::abs(x),std::abs(z));
    if(y>106 || edge>1570) return a;
    const float rightX=std::cos(f.yaw), rightZ=-std::sin(f.yaw);
    const float pace=1-.49f*Unit(f.speed/NeonFlight::CruiseSpeed);
    const auto stripe=[](float delta,float width) { return 1-ramp(.25f*width,width,std::abs(delta)); };
    const auto range=[](float p,float lo,float hi) { return ramp(lo-32,lo,p)*(1-ramp(hi,hi+32,p)); };
    const float fish=std::max(stripe(std::abs(x)-136.5f,38),stripe(x+773.5f,38))*range(z,-500,100);
    const float east=std::max(stripe(x-500.5f,38),stripe(x-591.5f,38))*range(z,-400,100);
    const float quay=stripe(std::abs(x)-51,29)*range(z,-690,215);
    const float boulevard=stripe(z+300,38)*range(std::abs(x),55,341);
    const float northStar=(1-ramp(29,58,std::abs(x)))*range(z,540,1500);
    const float market=std::max({fish,east,quay,boulevard,northStar});
    const float streetLevel=pace*(1-ramp(9,60,y))*(1-ramp(1430,1570,edge));
    const float shops=streetLevel*std::max(market, .19f*range(std::abs(x),79,1480));
    // Street-relative positions of the alternating food stalls and speakers.
    // Neighbouring awnings crossfade at their midway point.
    const bool eastWest=boulevard>std::max(fish,east);
    const float blockAxis=eastWest ? x:z;
    const float cross=eastWest ? -rightZ:rightX;
    const float food=std::cos(.06283f*blockAxis+.7f);
    const float club=std::cos(.033f*blockAxis-.59f);
    a.crowd=shops*(.86f+.14f*food);
    a.kitchen=shops*(.55f+.45f*food*food)*(1-ramp(10,32,y));
    a.tablePan=cross*food;
    a.music=shops*(.59f+.41f*club*club);
    a.musicPan=cross*club;
    a.wetness=wetness;
    a.live=shops>0;

    const auto avenue=[&](int route,float along,float across,float mid,float count,float spacing,float phase) {
        const bool north=route<30 || route>=140;
        if(std::abs(across)>40 || std::abs(along-mid)>.5f*spacing*count+30) return;
        for(int way=0;way<2;++way) {
            const float s=way==0?1.f:-1.f;
            const float angle=.88f*time+route*.811f+s;
            const float pulse=time*.15384615f+.076f*(Frac(route*.618034f+.274f*s)-.5f)
                +.012f*std::sin(angle)+phase;
            const float slotPos=s*(along-mid)/spacing-pulse;
            const float k=std::floor(slotPos+.5f);
            const float slot=k-std::floor(k/count)*count;
            const float spread=Frac((slot*37+route*17+(s>0?13:57))/101.f);
            const float clear=ramp(.16f,.42f,std::abs(Frac(pulse+.5f)-.5f));
            const float gap=std::min(6.f+7.5f*spread,7.5f+6*clear);
            const float speed=s*spacing*(.15384615f+.01056f*std::cos(angle));
            for(int car=0;car<2;++car) {
                const float front=s*((k-slotPos)*spacing+(car==0 ? gap:-gap));
                const float side=LaneOffset(route,along+front,s)-across;
                const float depth=.5f*spacing*count-std::abs(along+front-mid);
                const float dx=north ? side:front, dz=north ? front:-side, dy=5.235f-y;
                const float distance=std::sqrt(dx*dx+dy*dy+dz*dz+1);
                if(distance>=30 || depth<=1) continue;
                const float radial=(f.velocity.x*dx+f.velocity.y*dy+f.velocity.z*dz-speed*front)/distance;
                auto& carSound=a.cars[(north?0:4)+2*way+car];
                carSound.level=ramp(1,16,depth)*(1-ramp(9,30,distance))*6.8f/(distance+3.9f);
                carSound.shift=std::clamp(1.f+radial/343.f,.73f,1.27f)*(.9f+.22f*spread);
                carSound.pan=(dx*rightX+dz*rightZ)/distance;
                a.live=true;
            }
        }
    };
    if(y<36) {
        const int col=int(std::floor(x/91)), row=int(std::round(z*.01f));
        if(col>=-16 && col<=15 && col!=-6 && (col<-1 || col>0))
            avenue(col<0?col+16:col+14,z,x-(col+.5f)*91,0,30,100,0);
        if(std::abs(x)<42 && z>540) {
            const bool outer=std::abs(x)>=8.44f;
            avenue(outer?141:140,z,x,1050,10,100,outer?.239f:0.f);
        }
        if(std::abs(row)<=15) {
            const float count=(row==4 || row==5) ? (x>0?11.f:15.f):16.f;
            avenue(30+2*(row+15)+(x>0),x,100*row-z,(x>0?1.f:-1.f)*(16.5f-.5f*count)*91,
                   count,91,count==16?.5f:0.f);
        }
    }
    // Close fly-bys along the night-market routes. Reduce each tram to a
    // travelling source spanning its three coaches. The nearest departure
    // and its immediate neighbours suffice for each short-range taxi line.
    const auto flying=[&](int channel,float dx,float dy,float dz,float relative,
                          float distance,float level) {
        auto& source=a.air[channel];
        if(level<=source.level) return;
        source.level=level;
        source.pan=(dx*rightX+dz*rightZ)/distance;
        const float closing=f.velocity.x*dx+f.velocity.y*dy+f.velocity.z*dz-relative;
        source.shift=std::clamp(1.f+closing/(distance*343.f),.71f,1.26f);
        a.live=true;
    };
    for(int way=0;way<2;++way) {
        const float s=way==0?1.f:-1.f;
        if(std::abs(z+300)<71 && std::abs(x)<1555) {
            const float slot=(s*x+12.1f-time*26.5f)*(8.f/2980.f)-(way?.076f:.607f);
            const float middle=(std::round(slot)-slot)*(s*2980.f/8);
            const float dx=middle-std::clamp(middle,-12.1f,12.1f);
            const float tramX=x+dx;
            const float avoidPier=5.8f*(1-ramp(69,116,std::abs(x+middle+504.f)));
            const float dy=28.45f-y, dz=-300.f-s*1.72f-avoidPier-z;
            const float d=std::sqrt(dx*dx+dy*dy+dz*dz+2);
            const float pulse=(.88f+.12f*std::cos(middle*(XM_2PI/12.1f)))*
                              ramp(1,24,1490.f-std::abs(tramX));
            flying(way,dx,dy,dz,s*dx*26.5f,d,pulse*(1-ramp(14,65,d))*16.f/(d+12));
        }
        struct Line {float x,z,height; int count;};
        constexpr Line paths[]={
            {-773.5f,-180,41,18},{-136.5f,-180,54,20},{136.5f,-180,42,17},{591.5f,-180,56,19},
            {0,-400,27,21},{0,-200,47,18},{0,-100,26,20},
            {0,1030,31,21},{0,1030,56,19},{0,1030,98,18},
            {0,900,66,12},{0,1000,72,11},{0,1100,78,13},
            {0,1200,84,10},{0,1300,90,11},{0,1400,66,10}
        };
        for(int j=0;j<int(std::size(paths));++j) {
            const auto [cx,cz,h,count]=paths[j];
            const bool north=j<4 || (j>=7 && j<10);
            const float width=j<4?2.14f:j<7?1.91f:j==7?13.f:j==8?24.f:j==9?7.f:2.47f;
            const float lateral=north ? cx-x+s*width:cz-z-s*width;
            if(std::abs(lateral)>49 || std::abs(h-y)>50) continue;
            const int lane=2*(j<7?128+j:135+j)+way;
            const float speed=23.f+1.38f*(lane%6);
            const float along=north?z-cz:x-cx, len=j>=7?(north?974.f:980.f):north?1700.f:2210.f;
            if(std::abs(along)>.5f*len) continue;
            const float slot=Frac((s*along-time*speed)/len+.5f)*count;
            const int nearSlot=int(std::floor(slot));
            for(int k=nearSlot-1;k<=nearSlot+1;++k) {
                const int index=(k+count)%count;
                uint32_t seed=uint32_t(lane+29)*0x85ebca6bu ^ uint32_t(index+103)*0x9e3779b9u;
                seed^=seed>>16; seed*=0x7feb352du; seed^=seed>>15;
                const float stagger=.18f+.63f*float(seed&255)/255.f;
                const float front=s*(k+stagger-slot)*len/count;
                const float bob=.37f*std::sin(2.13f*time+(index+stagger)*43/count);
                const float dx=north?lateral:front, dz=north?front:lateral, dy=h+bob-y;
                const float d=std::sqrt(dx*dx+dy*dy+dz*dz+2);
                const float visible=ramp(1,24,.5f*len-std::abs(along+front));
                flying(way+2,dx,dy,dz,s*speed*front,d,visible*(1-ramp(14,49,d))*10.f/(d+8));
            }
        }
    }
    return a;
}
