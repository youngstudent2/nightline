// The street sends live in the same 48 kHz graph as the pilot and gates.
// All random streams here are independent of the aircraft and the weather.
// No file I/O, allocations or scene queries on the mixer thread.

struct MarketNoise {
    uint32_t bits;
    float Draw() {
        bits ^= bits << 13;
        bits ^= bits >> 17;
        bits ^= bits << 5;
        return float(bits >> 8) * (1.f / 16777216.f);
    }
    float White() { return 2.f*Draw()-1.f; }
};

// A damped pole pair. Only compute the trigonometric coefficients when a
// dish is struck, a mouth changes shape or the shop radio plays a new note.
struct Mode {
    float x=0, y=0, c=0, s=0;
    void Tune(float hz, float loss) {
        const float r=std::exp(-loss*SampleTime);
        c=r*std::cos(XM_2PI*hz*SampleTime);
        s=r*std::sin(XM_2PI*hz*SampleTime);
    }
    float Tick(float excitation=0) {
        y+=excitation;
        const float next=c*x+s*y;
        y=c*y-s*x;
        if(std::abs(y)<1.e-19f) y=0;
        x=std::abs(next)<1.e-19f ? 0 : next;
        return x;
    }
};

// Overlapping distant conversations. Short trains of glottal pulses excite
// two moving vowel formants. No words or intelligible samples are played.
struct TableVoice {
    float root, pan;
    int remaining=0, phrase=0;
    float cycle=0, pitch=150, target=0, level=0, strength=0, dc=0, drift=0;
    Mode throat, mouth;

    float Next(MarketNoise& random) {
        if (remaining-- <= 0) {
            if(phrase==0) {
                remaining=int((.036f+.48f*random.Draw())*SampleRate);
                phrase=2+int(random.Draw()*6);
                strength=0;
            } else {
                --phrase;
                remaining=int((.089f+.15f*random.Draw())*SampleRate);
                target=root*(.91f+.22f*random.Draw()+(phrase?.04f:-.08f));
                strength=.25f+.75f*random.Draw();
                drift=(phrase?random.White():-1.f)*.0037f;
                const float shape=random.Draw();
                const float scale=.8f+.00128f*root;
                throat.Tune((330+shape*452)*scale,416);
                mouth.Tune((960+1110*random.Draw())*scale,688);
            }
        }
        if (strength>0) target+=drift;
        pitch=Fade(pitch,target,.00073f);
        level=Fade(level,remaining<1480 ? 0 : strength,.002f);
        cycle+=pitch*SampleTime;
        const float impulse=cycle>=1.f ? 1.f:0.f;
        cycle-=impulse;
        if (impulse>0) cycle+=.073f*random.White();
        const float source=level*(impulse+.064f*random.White());
        const float voiced=throat.Tick(source)+.69f*mouth.Tick(source);
        dc=Fade(dc,voiced,.018f);
        return voiced-dc;
    }
};

// A small counter nearby. The utensil impact is followed by a quieter
// return strike, with a different spacing each time. The grill's crackle
// is deliberately separated from the wide stereo rain on the canopy.
struct Counter {
    int next=12240;
    bool second=false;
    Mode bowl,rim,handle;
    float crackle=0, low=0, high=0, heat=0, knock=0;
    float Next(MarketNoise& random) {
        if (--next==0) {
            const float pitch=885.f+random.Draw()*1160.f;
            bowl.Tune(pitch,23.f+random.Draw()*16.f);
            rim.Tune(pitch*1.707f,41.f);
            handle.Tune(pitch*.393f,67.f);
            handle.y+=second?.012f:.028f;
            knock=second?.034f:.092f;
            bowl.y+=second?.018f:.037f;
            rim.y+=second?.012f:.02f;
            next=int(SampleRate*(second ? .48f+1.45f*random.Draw() : .041f+.15f*random.Draw()));
            second=!second;
        }
        const float noise=random.White();
        if (noise>.9977f) crackle=random.Draw()*.034f;
        crackle=crackle<1.e-12f?0:crackle*.992f;
        heat=Fade(heat,crackle,.000056f);
        knock=knock<1.e-10f?0:knock*.9945f;
        low=Fade(low,noise,.21f);
        high=Fade(high,noise,.46f);
        return bowl.Tick()+rim.Tick()+handle.Tick()+knock*high+(high-low)*(.021f+2.f*heat+crackle);
    }
};

// Original eight-bar late-night electric-piano phrase in E major. The
// speaker plays through rests and changes chords under sustained notes.
// The swung clock and resonators retain their phase when leaving a block.
struct ShopRadio {
    struct Key {
        Mode body, upper;
        float attack=0;
        void Hit(float hz,float level,float decay) {
            body.Tune(hz,decay);
            upper.Tune(hz*2.006f,decay+4);
            body.x=upper.x=0;
            body.y=level;
            upper.y=level*.261f;
            attack=0;
        }
        float Next() {
            attack=std::min(1.f,attack+.003f);
            return attack*(body.Tick()+upper.Tick());
        }
    };
    std::array<Key,16> keys{};
    size_t write=0;
    unsigned step=0;
    int beat=0;
    float thud=0, snap=0, membrane=0, low=0, speaker=0;
    float Next(float hiss) {
        // One pair of swung eighths takes exactly 30 000 samples at 96 BPM.
        if(beat==0) {
            const int bar=(step/8)%8;
            const int slot=step%8;
            beat=(step&1) ? 13680:16320;
            ++step;
            // Bass, shell voicing, two fragments of a high answering line.
            constexpr int changes[][7]={
                {40,56,59,63,66,71,68}, {39,54,59,63,66,66,63},
                {37,52,56,59,63,64,68}, {35,52,56,59,64,71,73},
                {33,52,56,59,61,68,64}, {32,51,54,59,63,66,63},
                {30,52,57,61,64,61,64}, {35,51,57,61,68,66,59}
            };
            const auto& notes=changes[bar];
            const auto key=[&](int midi,float gain,float loss) {
                keys[write].Hit(440.f*std::exp2((midi-69)/12.f),gain,loss);
                write=(write+1)%keys.size();
            };
            if(slot==0 || slot==5) {
                for(int j=1;j<5;++j) key(notes[j],slot==0?.010f:.0075f,slot==0?1.76f:3.4f);
            }
            if(slot==0 || slot==3 || slot==6)
                key(notes[0]+(slot==3 ? 12 : 0),slot==0?.028f:.019f,3.15f);
            if(slot==1 || (slot==4 && bar%3!=1)) key(notes[5+(slot==4)],.018f,3.7f);
            if(slot==0 || slot==(bar%2 ? 5:4)) thud=1;
            if(slot==2 || slot==6) snap=1;
        }
        --beat;
        float radio=0;
        for (auto& key:keys) radio+=key.Next();
        Turbine::Advance(membrane,57.f+93.f*thud*thud);
        low=Fade(low,hiss,.17f);
        radio+=.028f*thud*std::sin(membrane)+.037f*snap*low;
        thud*=.99958f;
        snap*=.9994f;
        speaker=Fade(speaker,radio,.127f);
        return speaker;
    }
};

struct PassingCar {
    RoadSource current;
    float wheel=0, traction=0, rough=0, damp=0, spray=0;
    void Add(const RoadSource& target,float wet,float noise,std::array<float,2>& bus) {
        if (target.level==0 && current.level<.0001f) return;
        current.level=Fade(current.level,target.level,.0013f);
        current.pan=Fade(current.pan,target.pan,.0012f);
        current.shift=Fade(current.shift,target.shift,.0011f);
        Turbine::Advance(wheel,131.f*current.shift);
        Turbine::Advance(traction,552.f*current.shift);
        const float tread=.021f*std::sin(wheel)+.011f*std::sin(2.f*wheel)+.008f*std::sin(traction);
        rough=Fade(rough,noise,.057f);
        damp=Fade(damp,noise,.22f);
        spray=Fade(spray,noise,.53f);
        const float road=.074f*rough+(.035f+.041f*wet)*(damp-rough)+(.015f+.040f*wet)*(spray-damp);
        const float sound=.64f*current.level*(tread+road);
        bus[0]+=sound*(1.f-.62f*current.pan);
        bus[1]+=sound*(1.f+.62f*current.pan);
    }
};

struct FlyBy {
    RoadSource current;
    float stator=0, fan=0, bass=0, blade=0;
    void Add(const RoadSource& target,bool tram,float noise,std::array<float,2>& bus) {
        if (target.level==0 && current.level<.0001f) return;
        current.level=Fade(current.level,target.level,.0013f);
        current.pan=Fade(current.pan,target.pan,.0015f);
        current.shift=Fade(current.shift,target.shift,.0012f);
        Turbine::Advance(stator,(tram ? 88.f:236.f)*current.shift);
        Turbine::Advance(fan,(tram ? 294.f:513.f)*current.shift);
        bass=Fade(bass,noise,.019f);
        blade=Fade(blade,noise,.122f);
        const float electric=.033f*std::sin(stator)+.013f*std::sin(fan+.82f*std::sin(stator));
        const float air=.185f*bass+.051f*(blade-bass);
        const float sound=current.level*(electric+air)*(tram ? 1.f:.73f);
        bus[0]+=sound*(1.f-.69f*current.pan);
        bus[1]+=sound*(1.f+.69f*current.pan);
    }
};

struct StreetSynth {
    MarketNoise people{0x277e9ff1u}, cook{0x44421913u}, road{0x4a288b21u}, beat{0x1cd79b63u};
    std::array<TableVoice,6> voices{{{120,-.74f},{184,.71f},{163,-.55f},{143,.34f},{213,-.16f},{102,.06f}}};
    std::array<PassingCar,8> cars{};
    std::array<FlyBy,4> air{};
    ShopRadio radio;
    Counter kitchen;
    float crowd=0, table=0, speaker=0, side=0, channel=0, wetness=0;
    bool audible=false;

    void ResetGains() {
        crowd=table=speaker=side=channel=wetness=0;
        cars={};
        air={};
        audible=false;
    }

    void Add(const StreetMix& target,std::array<float,2>& bus) {
        if(!target.live && !audible) return;
        crowd=Fade(crowd,target.crowd,.00026f);
        table=Fade(table,target.kitchen,.00035f);
        speaker=Fade(speaker,target.music,.00024f);
        side=Fade(side,target.tablePan,.00047f);
        channel=Fade(channel,target.musicPan,.00047f);
        wetness=Fade(wetness,target.wetness,.0002f);
        audible=crowd+table+speaker>.0001f;
        if (audible) {
            const float music=radio.Next(beat.White())*(speaker*1.86f);
            const float stall=kitchen.Next(cook)*(table*1.27f);
            float voicesL=0,voicesR=0;
            for(auto& voice:voices) {
                const float sound=voice.Next(people);
                voicesL+=sound*(1.f-.56f*voice.pan);
                voicesR+=sound*(1.f+.56f*voice.pan);
            }
            bus[0]+=music*(1.f-.51f*channel)+(stall+.029f*voicesL*crowd)*(1.f-.35f*side);
            bus[1]+=music*(1.f+.51f*channel)+(stall+.029f*voicesR*crowd)*(1.f+.35f*side);
        }
        for(size_t i=0;i<cars.size();++i) {
            cars[i].Add(target.cars[i],wetness,road.White(),bus);
            audible|=cars[i].current.level>.0001f;
        }
        for(size_t i=0;i<air.size();++i) {
            air[i].Add(target.air[i],i<2,road.White(),bus);
            audible|=air[i].current.level>.0001f;
        }
    }
};
