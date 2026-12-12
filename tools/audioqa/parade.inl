// Same weather and camera as the 8-second game captures in the festival
// district. Render with .372 throttle or hands off for the guided pan.
void RenderParadePass(bool hover) {
    NeonFlight pilot;
    pilot.Configure(CanalCircuit,{});
    Check(pilot.Visit(NeonFlight::Parade),"Missing festival district");
    WeatherSystem weather;
    weather.SetImmediate(WeatherMode::Rain,-.7f);
    SoundScene scene;
    Synth synth,withoutBand;
    StereoBlock block,bare;
    Metrics whole,difference;
    std::ofstream file;
    file.exceptions(std::ios::badbit|std::ios::failbit);
    file.open(hover ? "hover-8s.f32":"parade-8s.f32",std::ios::binary);
    unsigned tick=0;
    std::array<float,3> heard{};
    const auto welcome=ParadeAt(pilot.State(),0,false);
    Check(welcome.part[0].pan>.14f && welcome.part[0].level>.56f,
          "Rear convoy masked the fish ahead");
    const auto start=std::chrono::steady_clock::now();
    for(unsigned i=0;i<8*SampleRate/BlockFrames;++i) {
        while(tick*(SampleRate/60)<=i*BlockFrames) {
            pilot.Update({.throttle=hover ? 0.f:.372f},1.f/60);
            const auto& state=pilot.State();
            const float t=float(++tick)/60;
            weather.Update(1.f/60,WeatherMode::Rain,state.position,-.7f,t,state.forward);
            scene.Capture(pilot,false,&weather.State(),t,t);
            auto listener=state;
            listener.yaw=pilot.CameraYaw();
            const auto facing=ParadeAt(listener,t,false);
            Check(std::abs(scene.target.parade.part[0].pan-facing.part[0].pan)<.001f,"Festival ignored camera pan");
            for(size_t j=0;j<heard.size();++j)
                heard[j]=std::max(heard[j],scene.target.parade.part[j].level);
        }
        synth.Render(scene.target,block);
        whole.Add(block);
        file.write(reinterpret_cast<const char*>(block.data()),sizeof(block));
        auto reference=scene.target;
        reference.parade={};
        withoutBand.Render(reference,bare);
        for(size_t j=0;j<block.size();++j) bare[j]=block[j]-bare[j];
        difference.Add(bare);
    }
    file.close();
    const float seconds=std::chrono::duration<float>(std::chrono::steady_clock::now()-start).count();
    whole.Print(hover ? "hover-8s":"parade-8s");
    difference.Print(hover ? "hover delta":"parade delta");
    std::cout<<"Parade share="<<difference.power/whole.power<<" flute="<<heard[0]<<" drum="<<heard[1]
             <<" bells="<<heard[2]<<" A/B realtime multiplier="<<8/seconds<<'\n';
    Check(tick==480 && *std::min_element(heard.begin(),heard.end())>(hover?.39f:.71f),"Missing parade flyby");
    Check(whole.peak<.65 && std::abs(whole.mean/whole.count)<.0005 && difference.maxStep<.096,
          "Excess gain, DC or sharp transition in festival");
    Check(difference.power>.075*whole.power && difference.power<.86*whole.power,"Festival mix balance");
    Check(difference.stereoDifference>.015*difference.power,"Festival mix lost stereo width");
    scene.Capture(pilot,true,&weather.State());
    CheckSilence(synth,scene.target);
}

void VerifyParade() {
    constexpr float half=720.f+81.681409f;
    const auto north=ParadeAnchor(0,0), bend=ParadeAnchor(720.f+.5f*81.681409f,0);
    const auto south=ParadeAnchor(half,0),wrap=ParadeAnchor(0,half*2.f/10.5f);
    Check(std::abs(north.x-26)<.001f && std::abs(north.z+195)<.001f &&
          std::abs(bend.x)<.001f && std::abs(bend.z+941)<.001f &&
          std::abs(south.x+26)<.001f && std::abs(south.z+915)<.001f &&
          std::abs(wrap.z-north.z)<.001f && std::abs(wrap.x-north.x)<.001f,
          "Parade anchor left the canal");
    FlightState f{};
    f.speed=0; f.yaw=0;
    for(unsigned group=0;group<3;++group) {
        for(unsigned i=0;i<3;++i) {
            f.position=ParadeAnchor(152.f-56.f*i+534.454f*group,4.731f);
            const auto full=ParadeAt(f,4.731f,false);
            const auto race=ParadeAt(f,4.731f,true);
            Check(full.live && full.part[i].level>.997f && race.part[i].level<.20f,"Parade placement or race balance");
        }
    }
    f.position=ParadeAnchor(152,0);
    f.position.x=0;
    const auto right=ParadeAt(f,0,false);
    f.yaw=XM_PI;
    const auto left=ParadeAt(f,0,false);
    Check(right.part[0].pan>.64f && left.part[0].pan<-.64f,"Parade failed to follow yaw");
    f.position.y=8;
    Check(!ParadeAt(f,0,false).live,"Parade audible from street level");
    f.position.x=960;
    f.position.y=119.5f;
    Check(!ParadeAt(f,0,false).live,"Parade audible beyond city centre");

    RenderParadePass(false);
    RenderParadePass(true);
    StereoBlock block;
    // Sustain all voices beyond the end of the 16-bar loop, then leave
    // abruptly. A stale bell, hot retrigger or DC step should fail here.
    ParadeBand band;
    ParadeMix mix;
    mix.live=true;
    for(auto& p:mix.part) p.level=1;
    std::array<float,2> ears{};
    Metrics solo;
    for(unsigned i=0;i<40*SampleRate/BlockFrames;++i) {
        for(size_t n=0;n<BlockFrames;++n) {
            ears={};
            band.Add(mix,ears,0);
            block[n*2]=ears[0]; block[n*2+1]=ears[1];
        }
        solo.Add(block);
    }
    solo.Print("parade full phrase");
    Check(solo.peak<.55 && solo.maxStep<.11 && std::abs(solo.mean/solo.count)<.0005,"Hot festival repeat");
    for(unsigned i=0;i<SampleRate;++i) {
        ears={};
        band.Add({},ears,0);
    }
    Check(!band.audible && ears[0]==0 && ears[1]==0,"Stale parade tail");
}

void RenderMeridian() {
    NeonFlight pilot;
    pilot.Configure(CanalCircuit,{});
    Check(pilot.Visit(NeonFlight::Meridian),"Missing northern market");
    WeatherSystem weather;
    weather.SetImmediate(WeatherMode::Rain,-.7f);
    SoundScene scene;
    Synth synth;
    StereoBlock block;
    Metrics whole;
    std::ofstream file;
    file.exceptions(std::ios::badbit|std::ios::failbit);
    file.open("north-8s.f32",std::ios::binary);
    unsigned tick=0, active=0;
    for(unsigned i=0;i<8*SampleRate/BlockFrames;++i) {
        while(tick*(SampleRate/60)<=i*BlockFrames) {
            pilot.Update({.throttle=.372f},1.f/60);
            const auto& state=pilot.State();
            const float t=float(++tick)/60;
            weather.Update(1.f/60,WeatherMode::Rain,state.position,-.7f,t,state.forward);
            scene.Capture(pilot,false,&weather.State(),t,t);
            auto mix=StreetAt(state,t,1);
            for(auto& cab:mix.air) if(cab.level>.1f) ++active;
        }
        synth.Render(scene.target,block);
        whole.Add(block);
        file.write(reinterpret_cast<const char*>(block.data()),sizeof(block));
    }
    whole.Print("north-8s");
    Check(active>200 && tick==480 && whole.peak<.76 && whole.power>1,"Northern street mix or air passes");
}
