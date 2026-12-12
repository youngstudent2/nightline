// 100 BPM, 16 bars in E/F#/A/B/C#. Rhythm and oscillators use the audio
// clock, so a slow graphics frame changes placement but never retriggers a
// beat. Each instrument has its own source on the procession.
struct ParadeFlute {
    float air=0,force=0,level=0,phase=0,vibrato=0,tone=440,pitch=440,motion=0;
    int hold=0;
    Mode breath{};
    void Start(unsigned tick) {
        // Tied notes are 0, rests -1. A pickup, two alternating responses,
        // space for the drummers, and a shorter descending closing phrase.
        static constexpr int tune[16][8]={
            { 3,0,4,5, 6,0,5,4}, {3,0,1,2, 3,0,0,-1},
            { 4,5,6,0, 8,0,7,6}, {5,0,4,3, 4,0,0,-1},
            {-1,3,4,6, 5,0,4,0}, {3,2,1,0, 2,0,0,-1},
            { 3,0,5,4, 3,1,2,0}, {1,0,0,-1,-1,-1,1,2},
            { 3,4,5,0, 6,5,6,0}, {8,0,7,6, 5,0,0,-1},
            { 6,0,4,5, 3,0,2,0}, {1,0,0,-1,-1,-1,-1,-1},
            {-1,1,2,3, 4,0,6,5}, {4,0,5,6, 7,5,6,0},
            { 8,7,6,0, 4,5,3,2}, {1,0,0,0,-1,-1,-1,-1}
        };
        constexpr float notes[]={329.628f,369.994f,440.f,493.883f,554.365f,659.255f,739.989f,880.f};
        const int* bar=tune[tick/16];
        const int step=int((tick%16)/2);
        const int note=bar[step];
        if(note<=0) return;
        int units=1;
        while(step+units<8 && bar[step+units]==0) ++units;
        hold=14400*units-(step%2==0?1690:1140);
        tone=notes[note-1];
        const bool scoop=tick%11==2 || tick%13==0;
        // The bend is integrated into the running phase, not applied to a
        // sampled wave. No discontinuity as the player flies behind a float.
        pitch=tone*(scoop?.881f:.983f);
        motion=0;
        force=(step%4==0?.055f:step%2==0?.048f:.041f)*(1.f-.031f*note);
        breath.Tune(tone*2.18f,1290.f);
    }
    float Sample(float hiss) {
        level=Fade(level,hold>0?force:0,hold>0?.00119f:.00154f);
        if(hold>0) --hold;
        if(level<1.e-6f) return 0;
        air=Fade(air,hiss,.057f);
        pitch=Fade(pitch,tone,.00172f);
        motion=Fade(motion,1.f,.000114f);
        Turbine::Advance(vibrato,4.81f+.77f*motion);
        const float tremolo=std::sin(vibrato);
        Turbine::Advance(phase,pitch*(1.f+.0043f*motion*tremolo+.0034f*air));
        const float jet=breath.Tick(hiss-air);
        const float sound=std::sin(phase+.091f*air)+(.31f-.16f*motion)*std::sin(2*phase+.54f)
              +.105f*std::sin(3*phase+.3f)+.042f*std::sin(4*phase);
        return level*(sound*(1.f+.071f*motion*tremolo+.11f*air)+jet*(.061f-.037f*motion));
    }
};

struct ParadeBand {
    ParadeFlute flute;
    Mode lowSkin,skin,highSkin,rim,block,bamboo,bell,metal,glass;
    MarketNoise gust{0x6f07d4a9u};
    std::array<ParadeMix::Part,3> mix{};
    std::array<float,2> bias{};
    unsigned step=0,clock=0;
    int rebound=0;
    float slap=0,air=0,reboundLevel=0;
    bool audible=false;

    ParadeBand() {
        lowSkin.Tune(77.1f,6.4f); skin.Tune(126.7f,12.3f);
        highSkin.Tune(153.4f,12.7f); rim.Tune(273.2f,26.f);
        block.Tune(849.f,76.f); bamboo.Tune(1497.f,114.f);
        bell.Tune(1318.5f,6.1f); metal.Tune(1897.4f,9.4f); glass.Tune(2861.8f,18.4f);
    }
    void ResetGains() { mix={}; bias={}; audible=false; }

    void Play() {
        // Strong downbeats, answering higher skins, and two quiet pickups
        // at the end of a phrase. Negative strokes sound the smaller taiko.
        static constexpr int rhythm[4][16]={
            {9,0, 0,-3, 0,0, 6,0, 8,0,-4,0, 0,0, 5,0},
            {9,0,-2, 0, 0,0, 6,0, 0,0,-4,0, 7,0,-3,0},
            {8,0, 0, 0,-4,0,-4,0, 7,0, 5,0, 0,0,-3,0},
            {9,0, 0,-3, 0,0, 5,0, 7,0,-4,0,-3,0,-5,4}
        };
        const unsigned bar=step/16, slot=step%16;
        if((slot&1u)==0) flute.Start(step);
        const int strength=rhythm[(bar+bar/5)%4][slot];
        if(strength>0) {
            lowSkin.y+=.014f*strength;
            skin.y+=.0095f*strength;
            rim.y+=.0041f*strength;
            slap=.0043f*strength;
        } else if(strength<0) {
            highSkin.y-=.017f*strength;
            rim.y-=.006f*strength;
            slap=-.005f*strength;
        }
        if(slot==4 || slot==12 || (bar%4==3 && slot==14)) {
            const float intensity=(slot==12?.045f:.035f)*(.91f+.08f*gust.White());
            block.y+=intensity;
            bamboo.y+=.61f*intensity;
            rebound=635+int(132.f*gust.White());
            reboundLevel=intensity*.39f;
        }
        if((slot==0 && bar%2==0) || (slot==6 && bar%2!=0) || (slot==10 && bar%4==3)) {
            const float ring=(slot==0?.018f:.012f);
            bell.y+=ring;
            metal.y+=ring*.68f;
            glass.y+=ring*.35f;
        }
    }
    void Add(const ParadeMix& target,std::array<float,2>& bus,float duck) {
        if(!target.live && !audible) return;
        audible=false;
        for(size_t j=0;j<mix.size();++j) {
            mix[j].level=Fade(mix[j].level,target.part[j].level,.00041f);
            mix[j].pan=Fade(mix[j].pan,target.part[j].pan,.00059f);
            audible|=mix[j].level>.000021f;
        }
        if(!audible) {ResetGains(); return;}
        if(clock==0) Play();
        if(++clock==7200) {clock=0; step=(step+1)%256;}
        if(rebound>0 && --rebound==0) {
            block.y+=reboundLevel;
            bamboo.y+=.47f*reboundLevel;
        }
        const float breath=flute.Sample(gust.White());
        const float noise=gust.White();
        air=Fade(air,noise,.19f);
        slap=Fade(slap,0,.0041f);
        const float drum=lowSkin.Tick()+skin.Tick()+highSkin.Tick()+rim.Tick()+slap*(air+.2f*noise);
        const float sticks=block.Tick()+bamboo.Tick();
        const float chimes=bell.Tick()+metal.Tick()+glass.Tick();
        const float part[]={.89f*breath,drum+.76f*sticks,1.14f*chimes+.34f*sticks};
        std::array<float,2> stereo{};
        for(size_t i=0;i<mix.size();++i) {
            const float mono=part[i]*mix[i].level*(1.f-.53f*duck);
            const float side=mono*mix[i].pan*(i==1?.30f:.49f);
            stereo[0]+=mono-side;
            stereo[1]+=mono+side;
        }
        // The attack of each skin pushes the air in one direction. Keep
        // that pulse out of the DC component of the combined signal.
        for(size_t ear=0;ear<2;++ear) {
            bias[ear]=Fade(bias[ear],stereo[ear],.0028f);
            bus[ear]+=stereo[ear]-bias[ear];
        }
    }
};
