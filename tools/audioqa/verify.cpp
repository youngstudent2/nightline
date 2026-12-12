// Standalone offline render. Compiling the same implementation lets this
// executable audit the internal synth without initializing an audio device.
// Keep this file out of the main game target.
#include "../../src/audio/ProceduralAudio.cpp"
#include "world/Airspace.h"
#include "world/WestCircuit.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace ww;

void Check(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}

struct Metrics {
    double power = 0, peak = 0, mean = 0, maxStep = 0;
    double previous[2]{}, stereoDifference = 0;
    size_t count = 0;

    void Add(const StereoBlock& block) {
        for (size_t i = 0; i < block.size(); ++i) {
            const double v = block[i];
            Check(std::isfinite(v) && std::abs(v) < 1, "Non-finite or clipped sample");
            power += v * v;
            if (i % 2 == 0) {
                const double diff = v - block[i + 1];
                stereoDifference += diff * diff;
            }
            mean += v;
            maxStep = std::max(maxStep, std::abs(v - previous[i % 2]));
            previous[i % 2] = v;
            peak = std::max(peak, std::abs(v));
            ++count;
        }
    }

    void Print(const char* label) const {
        Check(count > 0 && power > 0 && peak > 0, "Empty signal");
        std::cout << label << " rms=" << 10 * std::log10(power / count)
                  << " dBFS, peak=" << 20 * std::log10(peak) << " dBFS, dc=" << mean / count
                  << " stereoDifference=" << stereoDifference / power << " maxStep=" << maxStep << '\n';
    }
};

void CheckSilence(Synth& synth, const Ambience& muted) {
    StereoBlock block;
    for (int i = 0; i < 30; ++i) synth.Render(muted, block);
    Check(std::all_of(block.begin(), block.end(), [](float v) { return v == 0; }), "Mute failed to settle");
}

void RenderRace(const char* path, WeatherMode mode, bool west, int seconds) {
    // This is the same controller used by the hidden game replay. No user
    // file paths, controller, display, graphics hardware or audio device.
    constexpr unsigned physicsRate = 60;
    constexpr unsigned samplesPerTick = SampleRate / physicsRate;
    constexpr unsigned blocksPerSecond = SampleRate / BlockFrames;
    static_assert(SampleRate % physicsRate == 0 && SampleRate % BlockFrames == 0);
    NeonFlight pilot;
    pilot.Configure(west ? WestCircuit : CanalCircuit, {});
    pilot.Start(true);
    WeatherSystem weather;
    weather.SetImmediate(mode, -.7f);
    SoundScene scene;
    Synth synth;
    StereoBlock block;
    std::ofstream file;
    file.exceptions(std::ios::badbit | std::ios::failbit);
    file.open(path, std::ios::binary);
    unsigned tick = 0, finishTick = 0, missed = 0;
    float minRain = 1;
    Metrics whole;
    const auto start = std::chrono::steady_clock::now();
    for (unsigned i = 0; i < seconds * blocksPerSecond; ++i) {
        while (tick * samplesPerTick <= i * BlockFrames && !pilot.Race().finished) {
            const auto& state = pilot.State();
            const auto target = pilot.Course().at(pilot.Race().next);
            const float angle = std::atan2(target.x - state.position.x, target.z - state.position.z);
            const float steer = std::clamp(3.f * std::remainder(angle - state.yaw, XM_2PI), -1.f, 1.f);
            const auto lastGate = pilot.Race().next;
            pilot.Update({.throttle = 1, .steer = steer, .boost = true}, 1.f / physicsRate);
            ++tick;
            if (lastGate != pilot.Race().next)
                std::cout << path << " gate " << pilot.Race().next << " tick " << tick << '\n';
            if (pilot.Race().finished) finishTick = tick;
            weather.Update(1.f / physicsRate, mode, state.position, -.7f, float(tick) / physicsRate, state.forward);
            minRain = std::min(minRain, weather.State().rainIntensity);
            scene.Capture(pilot, false, &weather.State(),float(tick)/physicsRate,float(tick)/physicsRate);
            if (pilot.Race().missed) ++missed;
        }
        if (pilot.Race().finished) scene.Capture(pilot, true, &weather.State());
        synth.Render(scene.target, block);
        whole.Add(block);
        file.write(reinterpret_cast<const char*>(block.data()), sizeof(block));
    }
    file.close();
    const float duration = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
    std::cout << path << ": " << pilot.Race().next << " gates, " << missed << " missed. FinishTick=" << finishTick
              << ", race time=" << pilot.Race().elapsed << ", min rain=" << minRain
              << ", wall time=" << duration << ", realtime multiplier=" << seconds / duration << '\n';
    whole.Print(path);
    const auto& cues = scene.target.cues;
    std::cout << "Boosts=" << cues[Charge] << ", ticks=" << cues[Tick] << ", starts=" << cues[Launch]
              << ", perfect=" << cues[Perfect] << ", finishes=" << cues[Finish] << ", thunder=" << cues[Strike] << '\n';
    Check(pilot.Race().finished && !missed && pilot.Race().next == pilot.Course().size(), "Incomplete race");
    Check(cues[Perfect] + 1 == pilot.Course().size() && cues[Finish] == 1, "Gate cues");
    Check(cues[Tick] == 3 && cues[Launch] == 1 && cues[Charge] > 0, "Countdown and boost");
    Check(whole.peak < .93 && std::abs(whole.mean / whole.count) < .005, "Headroom or DC offset");
    Check(whole.stereoDifference > .04 * whole.power, "Stereo channels collapsed");
    if (mode == WeatherMode::Storm)
        Check(cues[Strike] >= 2 && cues[Strike] <= 7, "Duplicate or missing thunder");
    else
        Check(cues[Strike] == 0 && minRain > .72f, "Rain weather mismatch");
    scene.target.gain = 0;
    CheckSilence(synth, scene.target);
}

#include "parade.inl"

void RenderMarket() {
    // Same 480 simulation frames as --district 0 --drive --clip60 0.
    NeonFlight pilot;
    pilot.Configure(CanalCircuit,{});
    Check(pilot.Visit(0),"Missing market district");
    const auto startPose=pilot.State();
    const auto market=StreetAt(startPose,0,1);
    auto high=startPose;
    high.position.y=134;
    Check(market.live && market.music>.45f && market.crowd>.62f && market.kitchen>.45f,"Missing street mix");
    Check(!StreetAt(high,0,1).live,"Street leakage at altitude");
    high.position.y=32;
    const auto mid=StreetAt(high,0,1);
    Check(mid.crowd<market.crowd && mid.crowd>0 && mid.kitchen==0,"Vertical street attenuation");
    high=startPose;
    high.position.z=-400;
    auto lanes=StreetAt(high,0,1);
    Check(lanes.cars[0].pan>0 && lanes.cars[2].pan<0,"Wrong two-way lane pan");
    high.yaw=XM_PI;
    lanes=StreetAt(high,0,1);
    Check(lanes.cars[0].pan<0 && lanes.cars[2].pan>0,"Yaw did not rotate stereo lanes");

    high.position={(.607f-1.f)*(2980.f/8.f)-12.1f,28.45f,-301.72f};
    Check(StreetAt(high,0,1).air[0].level>.90f,"Muted tram");
    high.position.x-=2980.f/8;
    high.position.z-=5.8f;
    Check(StreetAt(high,0,1).air[0].level>1.18f,"Tram pier offset");
    // At 72 m only the low air traffic is audible, with no stale street tails.
    high.position={-136.5f,72,-180};
    bool heardCab=false;
    for(int i=0;i<40;++i) {
        const auto crossing=StreetAt(high,.1f*i,1);
        heardCab|=crossing.air[2].level>.22f;
        Check(crossing.crowd==0 && crossing.kitchen==0 && crossing.music==0,"Street bleed");
    }
    Check(heardCab,"Muted overhead air cabs");
    WeatherSystem weather;
    weather.SetImmediate(WeatherMode::Rain,-.7f);
    SoundScene scene;
    Synth synth, silentStreet;
    StereoBlock block, bare;
    std::ofstream file;
    file.exceptions(std::ios::badbit | std::ios::failbit);
    file.open("market-8s.f32",std::ios::binary);
    unsigned tick=0, passes=0;
    std::array<bool,8> nearby{};
    Metrics whole, difference;
    // Solo stems exist solely for monitoring balance without engine masking.
    constexpr const char* names[]={"table","crowd","radio","tires"};
    std::array<StreetSynth,4> solo;
    std::array<Metrics,4> meters;
    std::array<std::ofstream,4> stems;
    for(size_t j=0;j<stems.size();++j) {
        stems[j].exceptions(std::ios::badbit | std::ios::failbit);
        stems[j].open(std::string("solo-")+names[j]+".f32",std::ios::binary);
    }
    const auto start=std::chrono::steady_clock::now();
    for(unsigned i=0;i<8*SampleRate/BlockFrames;++i) {
        while(tick*(SampleRate/60)<=i*BlockFrames) {
            pilot.Update({.throttle=.372f},1.f/60);
            const auto& f=pilot.State();
            const float t=float(++tick)/60;
            weather.Update(1.f/60,WeatherMode::Rain,f.position,-.7f,t,f.forward);
            scene.Capture(pilot,false,&weather.State(),t);
            for(size_t j=0;j<nearby.size();++j) {
                const auto& car=scene.target.street.cars[j];
                if(!nearby[j] && car.level>.5f) ++passes;
                nearby[j]=car.level>.5f;
            }
        }
        synth.Render(scene.target,block);
        whole.Add(block);
        file.write(reinterpret_cast<const char*>(block.data()),sizeof(block));
        auto reference=scene.target;
        reference.street={};
        silentStreet.Render(reference,bare);
        for(size_t j=0;j<bare.size();++j) bare[j]=block[j]-bare[j];
        difference.Add(bare);
        for(size_t j=0;j<solo.size();++j) {
            auto pass=scene.target.street;
            if(j!=0) pass.kitchen=0;
            if(j!=1) pass.crowd=0;
            if(j!=2) pass.music=0;
            if(j!=3) { pass.cars={}; pass.air={}; }
            for(size_t frame=0;frame<BlockFrames;++frame) {
                std::array<float,2> pair{};
                solo[j].Add(pass,pair);
                bare[2*frame]=pair[0];
                bare[2*frame+1]=pair[1];
            }
            meters[j].Add(bare);
            stems[j].write(reinterpret_cast<const char*>(bare.data()),sizeof(bare));
        }
    }
    file.close();
    const float seconds=std::chrono::duration<float>(std::chrono::steady_clock::now()-start).count();
    for(size_t j=0;j<meters.size();++j) meters[j].Print(names[j]);
    std::cout<<"Market frames="<<tick<<", close passes="<<passes<<", two mixes + four solos realtime multiplier="<<8/seconds<<'\n';
    whole.Print("market-8s");
    difference.Print("market delta");
    Check(tick==480 && passes>=4,"Street pass timing");
    Check(whole.peak<.74 && std::abs(whole.mean/whole.count)<.0005,"Market overload or DC");
    Check(difference.power>.05*whole.power && difference.power<.79*whole.power,"Market mix balance");
    Check(difference.stereoDifference>.05*difference.power,"Market lost stereo width");
    scene.Capture(pilot,true,&weather.State());
    CheckSilence(synth,scene.target);
}

void CheckMarketLifecycle() {
    // Hold the radio across an entire eight-bar phrase, cycle every district,
    // then cut instantly to the high view and verify complete street fadeout.
    NeonFlight pilot;
    pilot.Configure(CanalCircuit,{});
    SoundScene scene;
    Synth synth;
    StereoBlock block;
    Metrics mix;
    WeatherState shower;
    shower.rainIntensity=.73f;
    shower.wetness=.82f;
    constexpr auto blocks=SampleRate/BlockFrames;
    const auto start=std::chrono::steady_clock::now();
    for(unsigned i=0;i<36*blocks;++i) {
        const float t=float(i)/blocks;
        const size_t destination=t<23.f ? 0 : (i/blocks)%NeonFlight::Districts.size();
        if(!i || (i%blocks==0 && t>=23.f)) Check(pilot.Visit(destination),"District transition");
        scene.Capture(pilot,false,&shower,t);
        synth.Render(scene.target,block);
        mix.Add(block);
    }
    const float seconds=std::chrono::duration<float>(std::chrono::steady_clock::now()-start).count();
    mix.Print("market hold and cuts");
    std::cout<<"Street mix realtime multiplier="<<36/seconds<<'\n';
    Check(mix.peak<.65 && mix.maxStep<.32 && std::abs(mix.mean/mix.count)<.0005,
          "Street loop or district transitions overload");
    Check(pilot.Visit(0),"Cannot return to market");
    scene.Capture(pilot,false,&shower,36.f);
    StreetSynth solo;
    std::array<float,2> pair{};
    for(unsigned i=0;i<SampleRate;++i) {
        pair={};
        solo.Add(scene.target.street,pair);
    }
    for(unsigned i=0;i<SampleRate*2;++i) {
        pair={};
        solo.Add({},pair);
    }
    Check(pair[0]==0 && pair[1]==0,"Stale ambience after climb");
}

void CheckGateWind() {
    // Invert the output soft clip and subtract the isolated chime. The three
    // independent renderers use the same deterministic weather sequences.
    Synth plain, withBell, bellOnly;
    StereoBlock reference, combined, note;
    Ambience air, cue, bell;
    air.gain=cue.gain=bell.gain=1;
    air.wind=cue.wind=1;
    for(int i=0;i<50;++i) {
        plain.Render(air,reference);
        withBell.Render(cue,combined);
        bellOnly.Render(bell,note);
    }
    ++cue.cues[Perfect];
    ++bell.cues[Perfect];
    const auto linear=[](float v){return v/(1.f-std::abs(v));};
    double dip=0, dry=0, release=0, late=0;
    for(int i=0;i<85;++i) {
        plain.Render(air,reference);
        withBell.Render(cue,combined);
        bellOnly.Render(bell,note);
        if((i>=5 && i<15) || i>=75) {
            for(size_t k=0;k<reference.size();++k) {
                const double wind=linear(combined[k])-linear(note[k]);
                const double normal=linear(reference[k]);
                (i<15 ? dip : release)+=wind*wind;
                (i<15 ? dry : late)+=normal*normal;
            }
        }
    }
    std::cout<<"Gate wind dip="<<10*std::log10(dip/dry)<<" dB, recovery="<<10*std::log10(release/late)<<" dB\n";
    Check(dip>.42*dry && dip<.63*dry && release>.98*late && release<=late*1.01,
          "Incorrect cue wind duck or release");
}

void CheckControls() {
    ProceduralAudio muted(true);
    Check(muted.GetStatus() == ProceduralAudio::Status::Muted, "Startup mute");
    NeonFlight pilot;
    pilot.Configure(CanalCircuit, {});
    pilot.Start(false);
    Synth a, b;
    SoundScene rain, clear;
    WeatherState rainWeather;
    rainWeather.rainIntensity = .9f;
    StereoBlock blockA, blockB;
    rain.Capture(pilot, false, &rainWeather);
    clear.Capture(pilot, false, nullptr);
    Metrics dry, wet, delta;
    for (int i = 0; i < 300; ++i) {
        a.Render(rain.target, blockA);
        b.Render(clear.target, blockB);
        wet.Add(blockA);
        dry.Add(blockB);
        for (size_t j = 0; j < blockA.size(); ++j) blockA[j] -= blockB[j];
        delta.Add(blockA);
    }
    wet.Print("hover wet");
    dry.Print("hover dry");
    delta.Print("difference");
    Check(wet.power > dry.power && delta.power > .1 * dry.power, "Rain layer absent");

    // Overlap every event, then confirm that the software pause actually
    // settles to zero and the worker can render the next group of events.
    Metrics overlap;
    for (int i = 0; i < 2; ++i) {
        for (auto& v : rain.target.cues) ++v;
        rain.target.rain = rain.target.wind = rain.target.speed = rain.target.boost = 1;
        for (int j = 0; j < 10; ++j) {
            a.Render(rain.target, blockA);
            overlap.Add(blockA);
        }
        rain.Capture(pilot, true, &rainWeather);
        CheckSilence(a, rain.target);
        rain.Capture(pilot, false, &rainWeather);
    }
    overlap.Print("stress transients");
    Check(overlap.peak < .8, "Stress overload");
}
}

int main() {
    try {
        VerifyParade();
        RenderMeridian();
        CheckControls();
        CheckGateWind();
        CheckMarketLifecycle();
        RenderMarket();
        RenderRace("canal.f32", ww::WeatherMode::Rain, false, 31);
        RenderRace("storm.f32", ww::WeatherMode::Storm, false, 31);
        RenderRace("west.f32", ww::WeatherMode::Rain, true, 102);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
