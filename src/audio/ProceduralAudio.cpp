#include "ProceduralAudio.h"
#include "../world/CitySpans.h"
#include "../gameplay/NeonFlight.h"
#include "../world/IslandField.h"
#include "../world/WeatherSystem.h"
#include <xaudio2.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <system_error>
#include <thread>

namespace ww {
namespace {
constexpr unsigned SampleRate = 48000;
constexpr size_t BlockFrames = 480;
constexpr size_t BufferCount = 3;
constexpr float SampleTime = 1.0f / SampleRate;
using StereoBlock = std::array<float, BlockFrames * 2>;
enum Event { Charge, Impact, Tick, Launch, Gate, Perfect, Finish, Miss, Strike, EventCount };

float Unit(float n) { return std::clamp(n, 0.f, 1.f); }
float Fade(float current, float target, float rate) {
    const float next = current + (target - current) * rate;
    return std::abs(next)<1.e-15f ? 0.f : next;
}

#include "StreetScene.inl"
#include "ParadeScene.inl"

struct Ambience {
    StreetMix street;
    ParadeMix parade;
    float gain = 0, motor = 0, load = 0, boost = 0, speed = 0, pan = 0;
    float turn = 0, dive = 0, wind = 0, water = 0, spray = 0, rain = 0, canyon = 0, underDeck = 0;
    float thunderDelay = 0, thunderPan = 0;
    size_t gateIndex = 0;
    std::array<unsigned, EventCount> cues{};
};

// Read flight state only on the game thread. A worker receives a value copy
// per buffer, including cumulative cue counts so brief events are preserved.
struct SoundScene {
    Ambience target;
    int countdown = 0;
    size_t passed = 0;
    bool missed = false, primed = false;
    float recoil = 0;
    XMFLOAT3 lastBolt{};

    void Capture(const NeonFlight& pilot, bool paused, const WeatherState* weather, float worldTime = 0,
                 float paradeTime = 0) {
        const auto& f = pilot.State();
        const auto& race = pilot.Race();
        auto& a = target;
        // A results screen may open on the exact tick of the finish.
        // Let the chord ring while the stationary ambience fades away.
        if (paused && !(race.finished && weather)) {
            a.gain = 0;
            return;
        }
        a.gain = 1;
        const int ticks = static_cast<int>(std::ceil(race.countdown));
        if (race.active && ticks != countdown && (primed || ticks > 0)) ++a.cues[ticks ? Tick : Launch];
        if (primed && race.next > passed) {
            ++a.cues[race.finished ? Finish : race.perfect ? Perfect : Gate];
            a.gateIndex = race.next - 1;
        }
        if (race.missed && !missed) ++a.cues[Miss];
        if (primed && f.impactRecoil > recoil + .12f) ++a.cues[Impact];
        if (primed && a.boost < .17f && f.boost >= .17f && !race.finished) ++a.cues[Charge];
        recoil = f.impactRecoil;
        countdown = ticks;
        missed = race.missed;
        passed = race.next;
        primed = true;

        const float active = race.finished ? 0.f : 1.f;
        a.motor = active;
        a.street = active ? StreetAt(f,worldTime,weather ? Unit(weather->wetness):0.f) : StreetMix{};
        // Idle spectators turn the camera while the hull stays still.
        // Only the procession follows that pan, leaving the engine and
        // nearby street traffic in their normal cockpit reference frame.
        auto listener=f;
        listener.yaw=pilot.CameraYaw();
        a.parade = active ? ParadeAt(listener,paradeTime,race.active) : ParadeMix{};
        a.speed = active * Unit(f.speed / NeonFlight::BoostSpeed);
        a.pan = std::clamp(-f.bank, -1.f, 1.f);
        a.turn = std::abs(f.turn) * a.speed;
        a.dive = Unit(-f.velocity.y / 44.f) * a.speed;
        a.load = active * f.throttle;
        a.boost = active * f.boost;
        const float shelter = 1 - world_detail::ramp(58, 245, f.altitudeAGL);
        const float overWater = SampleWorld({f.position.x, f.position.z}).oceanWeight;
        a.canyon = shelter * (1 - world_detail::ramp(1460, 1600,
            std::max(std::abs(f.position.x), std::abs(f.position.z))));
        a.water = active * overWater * (1 - world_detail::ramp(3, 120, f.altitudeAGL));
        a.spray = active * overWater * f.skimFactor;
        a.underDeck = UnderBridge(f.position);
        a.rain = weather ? Unit(weather->rainIntensity) * active * (1-.68f*a.underDeck) : 0.f;
        const float pressure = weather ? Unit(weather->oceanWindSpeed / 22.f) : .5f;
        a.wind = active * pressure * (1 - .6f * a.canyon);
        if (weather && active > 0 && weather->lightningFlash > .12f) {
            // One delayed report per strike, even for a double flash.
            const auto bolt = XMLoadFloat3(&weather->lightningPos);
            if (XMVectorGetX(XMVector3LengthSq(bolt - XMLoadFloat3(&lastBolt))) > .01f) {
                const auto delta = bolt - XMLoadFloat3(&f.position);
                const float dist = std::max(1.f, XMVectorGetX(XMVector3Length(delta)));
                const auto right = XMVectorSet(std::cos(f.yaw), 0, -std::sin(f.yaw), 0);
                a.thunderDelay = dist / 343.f;
                a.thunderPan = XMVectorGetX(XMVector3Dot(delta,right)) / dist;
                lastBolt = weather->lightningPos;
                ++a.cues[Strike];
            }
        }
    }
};

struct Noise {
    uint32_t seed;
    float bass = 0, low = 0, mid = 0, high = 0, gust = 0, air = 0;
    float broadRain = 0, surface = 0, lowRumble = 0, spray = 0;
    float White() {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return static_cast<float>(seed >> 8) * (2.f / 16777216.f) - 1.f;
    }
    void Next(float cutoff) {
        const float x = White();
        gust = Fade(gust, x, .00026f);
        bass = Fade(bass, x, .0058f);
        low = Fade(low, x, .036f);
        mid = Fade(mid, x, .197f);
        high = Fade(high, x, .53f);
        // Broad-band air, narrow-band spray and distant wave wash.
        const float pink = 3.7f*bass + 1.58f*low + .71f*mid + .27f*high;
        air = Fade(air, pink - 4.4f*gust, cutoff);
        surface = mid - low;
        spray = high - low;
        lowRumble = 8.8f*(bass - gust);
        broadRain = 1.2f*(high - mid) + .83f*(mid - low);
    }
};

// Sparse impacts on the canopy excite short, damped modes. Each channel
// has independent drops. At speed the larger number of hits forms a sheet.
struct RainGlass {
    float x = 0, y = 0, cosine = 0, sine = 0;
    float Next(Noise& noise, float wet, float speed) {
        if (wet < .0001f) return 0;
        const float rate = wet * (49.f + 118.f*speed);
        if (noise.White() > 1.f - 2.f*SampleTime*rate) {
            const float radius = .5f + .5f*noise.White();
            const float pitch = XM_2PI * SampleTime * (3290.f - 2210.f*radius);
            const float loss = .991f + .0055f*radius;
            cosine = loss * std::cos(pitch);
            sine = loss * std::sin(pitch);
            y += (.011f + .037f*radius*radius) * (1.f - .46f*speed);
        }
        const float nx = x*cosine - y*sine;
        y = x*sine + y*cosine;
        x = nx;
        return x;
    }
};

enum class Tone { Bell, Mallet, Crystal, Drop };
struct Bell {
    float frequency = 0, age = 2, gain = 0, pan = 0, decay = 3.5f;
    Tone timbre = Tone::Bell;
    float Next() {
        const float t = age;
        if (t >= 1.75f) return 0;
        age += SampleTime;
        if (t < 0) return 0;
        const float omega = XM_2PI * frequency;
        const float angle = omega*t;
        float rise = .006f;
        float tone = 0;
        switch (timbre) {
        case Tone::Mallet: {
            // A short hollow tap. The bar's upper modes vanish before the
            // second note, leaving room for the engine when the player banks.
            const float tap = std::exp(-t*48.f);
            const float phase = angle + omega*.00052f*(1.f-tap);
            tone = std::sin(phase) + .185f*std::sin(phase*3.002f)*std::exp(-t*13.f) +
                   .108f*std::sin(phase*4.13f)*tap;
            break;
        }
        case Tone::Crystal:
            // A lightly split upper partial blooms and then falls back into
            // the pure tone. Limit the brightest mode to the initial strike.
            rise = .009f;
            tone = .96f*std::sin(angle) +
                   (.205f*std::sin(angle*2.003f)+.118f*std::sin(angle*1.995f))*std::exp(-t*3.8f) +
                   .128f*std::sin(angle*2.717f)*std::exp(-t*19.f) +
                   .061f*std::sin(angle*4.103f)*std::exp(-t*36.f);
            break;
        case Tone::Drop: {
            // Integrate the falling pitch to keep phase continuous. A soft
            // descending fourth distinguishes a miss from a collision.
            rise = .012f;
            const float phase = angle + omega*(.185f/12.f)*(1.f-std::exp(-t*12.f));
            tone = std::sin(phase) + .34f*std::sin(phase*2.f)*std::exp(-t*3.8f) +
                   .13f*std::sin(phase*3.f)*std::exp(-t*7.f);
            break;
        }
        case Tone::Bell:
            tone = std::sin(angle) + .21f*std::sin(angle*2.002f)*std::exp(-t*3.4f) +
                   .078f*std::sin(angle*3.007f)*std::exp(-t*5.1f) +
                   .033f*std::sin(angle*4.21f)*std::exp(-t*8.f);
            break;
        }
        const float edge = std::min(Unit(t/rise),Unit((1.75f-t)*8.f));
        return tone * (edge*edge*(3.f-2.f*edge)) * std::exp(-t*decay) * gain;
    }
};

// The low shaft is shared. The two independently rotating fans follow
// throttle, velocity and bank with small, non-periodic speed differences.
struct Turbine {
    float rotor = 0, bladeL = 0, bladeR = 0, inverter = 0, thump = 0;
    float punch = 0, shock = 0, punchEnvelope = 0, shockEnvelope = 0;
    float spool = 0, clutch = 0, spoolPhase = 0;
    static void Advance(float& phase, float frequency) {
        phase += XM_2PI * frequency * SampleTime;
        if (phase >= XM_2PI) phase -= XM_2PI;
    }
    std::array<float,2> Pair(const Ambience& a, float roughness) {
        // The fans take longer to spin up than the electric assist. A short
        // rising or falling whine exposes changes in load, even at top speed.
        spool = Fade(spool,a.load,.000084f);
        clutch = Fade(clutch,a.boost,.000103f);
        const float slip = .66f*(a.load-spool) + .92f*(a.boost-clutch);
        const float hz = 36.f + 37.f*a.speed + 16.f*spool + 19.f*clutch +
                         6.f*a.turn + 2.5f*punch + 1.1f*roughness;
        const float differential = a.pan*(8.f + 7.f*a.turn);
        Advance(rotor, hz);
        Advance(bladeL, hz*3.03f - .7f + differential);
        Advance(bladeR, hz*3.05f + .8f - differential);
        Advance(spoolPhase, hz*(3.8f + 1.6f*spool + 1.1f*clutch) + 46.f*slip);
        Advance(inverter, hz*(5.95f + .86f*a.boost + .95f*punch));
        Advance(thump, 39.f + 127.f*shock*shock + 49.f*punch);
        if (punch < .000001f) punch = 0;
        if (shock < .000001f) shock = 0;
        punch *= .99984f;
        shock *= .99982f;
        punchEnvelope = Fade(punchEnvelope,punch,.009f);
        shockEnvelope = Fade(shockEnvelope,shock,.018f);
        const float bass = (.014f + .032f*a.load + .024f*clutch) *
            (std::sin(rotor) + .54f*std::sin(rotor*2) + .17f*std::sin(rotor*4));
        const float electric = (.0011f + .0033f*a.speed + .005f*a.boost + .012f*punchEnvelope) *
            std::sin(inverter + .43f*std::sin(rotor*2));
        const float whine = (.044f*std::abs(slip) + .009f*a.turn) *
            std::sin(spoolPhase + .21f*std::sin(rotor));
        const float transient = (.151f*punchEnvelope + .25f*shockEnvelope)*std::sin(thump);
        const auto motor = [&](float blade,float ear) {
            const float blades = std::sin(blade + (.24f + .18f*a.boost)*std::sin(rotor)) +
                                 (.21f + .14f*a.load)*std::sin(blade*2);
            const float tone = (.0036f + .010f*a.load + .004f*clutch + .009f*a.turn)*blades + whine;
            return a.motor*(bass + electric + transient + tone*(1.f + .38f*ear*a.pan));
        };
        return {motor(bladeL,-1.f), motor(bladeR,1.f)};
    }
};

#include "StreetSynth.inl"
#include "ParadeBand.inl"

// Slapbacks from the two canal walls. The opposite bank is slightly
// further away. Cross-feedback is low-passed to keep the attacks distinct.
struct Reflections {
    std::array<std::array<float, 4096>,2> delay{};
    std::array<float,2> tail{};
    size_t tick = 0;
    void Apply(std::array<float,2>& bus, float canyon) {
        const float l = delay[0][(tick - 2639) & 4095];
        const float r = delay[1][(tick - 3449) & 4095];
        tail[0] = Fade(tail[0], l, .32f);
        tail[1] = Fade(tail[1], r, .32f);
        delay[0][tick] = bus[0] + tail[1]*.36f;
        delay[1][tick] = bus[1] + tail[0]*.36f;
        tick = (tick+1) & 4095;
        const float amount = .07f + .19f*canyon;
        bus[0] += tail[1]*amount;
        bus[1] += tail[0]*amount;
    }
};

class Synth {
public:
    void Render(const Ambience& goal, StereoBlock& output) {
        if (goal.gain == 0 && current_.gain < .0001f) {
            if (!silent_) {
                // A pause shouldn't replay old chimes, delayed thunder or
                // part of an impact when the player eventually returns.
                bells_.fill({});
                turbine_ = {};
                echoes_ = {};
                current_ = {};
                // Keep the market's position in the musical phrase during
                // pause, but prevent a different district inheriting the mix.
                street_.ResetGains();
                parade_.ResetGains();
                cueDuck_ = duckTime_ = 0;
                thunderAge_ = 4;
                silent_ = true;
            }
            previous_ = goal.cues;
            output.fill(0);
            return;
        }
        silent_ = false;
        for (size_t i = 0; i < previous_.size(); ++i) {
            if (goal.cues[i] != previous_[i]) {
                if (goal.gain > 0) Play(static_cast<Event>(i),goal);
                previous_[i] = goal.cues[i];
            }
        }

        for (size_t i = 0; i < BlockFrames; ++i) {
            constexpr float fade = .00031f; // 67 ms, independent of render frame rate
            auto& a = current_;
            a.gain = Fade(a.gain, goal.gain, .0011f);
            a.motor = Fade(a.motor, goal.motor, fade);
            a.speed = Fade(a.speed, goal.speed, fade);
            a.turn = Fade(a.turn, goal.turn, fade*2);
            a.dive = Fade(a.dive, goal.dive, fade);
            a.pan = Fade(a.pan, goal.pan, fade*1.6f);
            a.boost = Fade(a.boost, goal.boost, fade*1.7f);
            a.load = Fade(a.load, goal.load, fade*1.5f);
            a.water = Fade(a.water, goal.water, fade*.64f);
            a.spray = Fade(a.spray, goal.spray, fade);
            a.wind = Fade(a.wind, goal.wind, fade);
            a.rain = Fade(a.rain, goal.rain, fade);
            a.canyon = Fade(a.canyon, goal.canyon, fade);
            a.underDeck = Fade(a.underDeck,goal.underDeck,fade*1.5f);

            const float cutoff = .033f + .237f*a.speed + .14f*a.dive + .16f*a.turn;
            for (auto& air:noise_) air.Next(cutoff);
            const float buffeting = std::clamp(37.f*(noise_[0].gust + noise_[1].gust), -1.f, 1.f);
            auto bus = turbine_.Pair(a, buffeting);
            // A short reflection from the structure directly overhead.
            // The delay line is always fed so the attack crosses the curb smoothly.
            for(size_t ear=0;ear<2;++ear) {
                auto& line=ceiling_[ear];
                const auto lag=ear?1328u:1157u;
                const float returned=line[(echoTick_+2048-lag)&2047];
                line[echoTick_]=bus[ear];
                bus[ear]+=.28f*a.underDeck*returned;
            }
            echoTick_=(echoTick_+1)&2047;
            for (auto& voice : bells_) {
                const float note = voice.Next();
                bus[0] += note * (.79f - voice.pan*.21f);
                bus[1] += note * (.79f + voice.pan*.21f);
            }
            street_.Add(goal.street,bus);
            parade_.Add(goal.parade,bus,cueDuck_);
            echoes_.Apply(bus,a.canyon+.95f*a.underDeck);

            // A short wind dip lets the gate cue through without changing the
            // perceived spool speed or silencing the rain and city.
            if (duckTime_>0) duckTime_-=SampleTime;
            cueDuck_=Fade(cueDuck_,duckTime_>0 ? 1.f:0.f,duckTime_>0 ? .0021f:.000134f);

            float thunder = 0;
            if (thunderAge_ < 3.f) {
                thunderAge_ += SampleTime;
                if (thunderAge_ > 0) {
                    const float t = thunderAge_;
                    thunder = Unit(t*28.f) * (.43f*std::exp(-t*4.5f) +
                        .25f*std::exp(-t*1.55f)) * Unit((3.f-t)*3.f);
                }
            }
            const float rumble = (noise_[0].lowRumble + noise_[1].lowRumble)*.5f;
            for (size_t side=0; side<2; ++side) {
                const float ear = side==0 ? -1.f : 1.f;
                auto& n = noise_[side];
                const float gust = std::clamp(.91f + 9.f*n.gust, .64f, 1.23f);
                const float rush = (.032f*a.wind + .128f*a.speed + .058f*a.turn + .043f*a.dive) *
                                   (1.f + ear*a.pan*.32f) * gust;
                const float air = n.air * (1.f-.28f*cueDuck_) * (.74f*rush + .024f*a.boost + .16f*turbine_.punchEnvelope);
                const float spray = n.spray * a.spray * (.11f + .07f*gust);
                const float waves = n.surface * a.water * (.026f + .096f*a.wind) * gust;
                const float rain = n.broadRain*a.rain*(.038f + .015f*a.speed) +
                                   glass_[side].Next(n,a.rain,a.speed);
                const float crash = n.surface * turbine_.shockEnvelope * .55f;
                const float storm = thunder * (.73f*rumble + .33f*n.lowRumble) *
                                    (1.f + ear*thunderPan_*.37f);
                const float signal = (bus[side] + air + rain + waves + spray + crash + storm) * a.gain;
                output[i*2 + side] = signal / (1.f + std::abs(signal));
            }
        }
    }

private:
    void Play(Event cue, const Ambience& a) {
        const auto note = [&](float hz, float delay, float gain, float decay, float side,
                              Tone timbre = Tone::Bell) {
            bells_[nextBell_] = {hz, -delay, gain, std::clamp(side, -1.f, 1.f), decay, timbre};
            nextBell_ = (nextBell_+1)%bells_.size();
        };
        if(cue==Gate || cue==Perfect || cue==Miss || cue==Finish) duckTime_=.157f;
        switch(cue) {
        case Charge:
            turbine_.punch = 1.f;
            break;
        case Strike:
            thunderAge_ = -a.thunderDelay;
            thunderPan_ = a.thunderPan;
            break;
        case Impact:
            turbine_.shock = 1.f;
            note(96.f, 0, .19f, 13.f, a.pan);
            note(237.f, .014f, .072f, 9.f, a.pan);
            note(1034.f, .004f, .036f, 18.f, a.pan);
            break;
        case Tick:
            note(440.f, 0, .128f, 22.f, 0);
            break;
        case Launch:
            note(880.f, 0, .115f, 6.f, 0);
            note(220.f, 0, .139f, 4.f, 0);
            break;
        case Miss:
            note(277.18f, 0, .106f, 11.5f, .18f*a.pan, Tone::Drop);
            note(207.65f, .113f, .113f, 8.6f, -.18f*a.pan, Tone::Drop);
            break;
        case Gate:
        case Perfect: {
            // E major. Alternate rising and falling answers from the same
            // five notes, reserving the final voice for precision passes.
            constexpr float phrase[][3] = {
                {329.63f,493.88f,659.25f}, {493.88f,739.99f,659.25f},
                {415.30f,659.25f,830.61f}, {554.37f,415.30f,659.25f},
                {369.99f,554.37f,739.99f}, {493.88f,329.63f,659.25f},
                {415.30f,493.88f,739.99f}, {277.18f,415.30f,554.37f}
            };
            const auto& chord = phrase[a.gateIndex % std::size(phrase)];
            const float side = (a.gateIndex & 1) ? -1.f : 1.f;
            // The call is a muted mallet. A precise pass also gets a glass
            // response with its own stereo tail. Keep the first onset fixed
            // and phrase the following notes a little faster during boost.
            const bool perfect = cue==Perfect;
            const float beat = .077f - .011f*a.speed - .007f*a.boost;
            const float lift = chord[1] > chord[0] ? .94f : 1.13f;
            note(chord[0],0,.112f,9.5f,-.34f*side + .33f*a.pan,Tone::Mallet);
            note(chord[1],beat*lift,perfect?.077f:.067f,perfect?8.2f:12.f,.53f*side + .32f*a.pan,
                 perfect?Tone::Crystal:Tone::Mallet);
            if (perfect) {
                note(2.f*chord[0],.009f,.030f,13.f,.16f*side,Tone::Crystal);
                note(chord[2],beat*(lift+1.12f),.059f,5.6f,-.19f*side + .44f*a.pan,Tone::Crystal);
            }
            break;
        }
        case Finish:
            note(164.81f, 0, .151f, 2.8f, 0);
            note(493.88f, .022f, .100f, 4.4f,-.68f);
            note(659.25f, .113f, .096f, 3.8f,.55f);
            note(739.99f, .207f, .083f, 4.f, -.47f);
            note(830.61f, .298f, .088f, 3.3f,.43f);
            note(987.77f, .442f, .072f, 3.1f, -.35f);
            note(329.63f, .442f, .119f, 2.9f,0);
            break;
        default: break;
        }
    }

    Ambience current_{};
    Turbine turbine_{};
    StreetSynth street_{};
    ParadeBand parade_{};
    float cueDuck_=0, duckTime_=0;
    Reflections echoes_{};
    std::array<Noise,2> noise_{{{0x8a7e4d39u},{0x156da9f7u}}};
    std::array<RainGlass,2> glass_{};
    std::array<std::array<float,2048>,2> ceiling_{};
    size_t echoTick_=0;
    std::array<Bell,18> bells_{};
    std::array<unsigned,EventCount> previous_{};
    size_t nextBell_ = 0;
    float thunderAge_ = 4, thunderPan_ = 0;
    bool silent_ = true;
};


class Callback final : public IXAudio2VoiceCallback, public IXAudio2EngineCallback {
public:
    explicit Callback(HANDLE wake) : wake_(wake) {}
    void STDMETHODCALLTYPE OnBufferEnd(void*) override { SetEvent(wake_); }
    void STDMETHODCALLTYPE OnVoiceError(void*, HRESULT) override { OnCriticalError(E_FAIL); }
    void STDMETHODCALLTYPE OnCriticalError(HRESULT) override {
        failed.store(true, std::memory_order_relaxed);
        SetEvent(wake_);
    }
    void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) override {}
    void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
    void STDMETHODCALLTYPE OnProcessingPassStart() override {}
    void STDMETHODCALLTYPE OnProcessingPassEnd() override {}
    void STDMETHODCALLTYPE OnStreamEnd() override {}
    void STDMETHODCALLTYPE OnBufferStart(void*) override {}
    void STDMETHODCALLTYPE OnLoopEnd(void*) override {}
    std::atomic<bool> failed = false;

private:
    HANDLE wake_;
};

struct Voices {
    Microsoft::WRL::ComPtr<IXAudio2> xaudio;
    IXAudio2MasteringVoice* master = nullptr;
    IXAudio2SourceVoice* source = nullptr;
    IXAudio2EngineCallback* registered = nullptr;
    ~Voices() {
        if (source) source->DestroyVoice();
        if (master) master->DestroyVoice();
        if (registered) xaudio->UnregisterForCallbacks(registered);
    }
};
}

struct ProceduralAudio::Engine {
    Engine() : wake(CreateEventW(nullptr, FALSE, FALSE, nullptr)) {
        if (wake.IsValid()) worker = std::jthread([this](std::stop_token stop) { Run(stop); });
        else status = Status::Unavailable;
    }

    ~Engine() {
        if (worker.joinable()) {
            worker.request_stop();
            SetEvent(wake.Get());
            worker.join();
        }
    }

    void Run(std::stop_token stop) {
        if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
            status = Status::Unavailable;
            return;
        }
        Play(stop);
        CoUninitialize();
        status = Status::Unavailable;
    }

    void Play(std::stop_token stop) {
        if (stop.stop_requested()) return;
        std::array<std::array<float, BlockFrames * 2>, BufferCount> data{};
        Callback callback(wake.Get());
        Voices voices;
        if (FAILED(XAudio2Create(&voices.xaudio, 0, XAUDIO2_DEFAULT_PROCESSOR))) return;
        if (FAILED(voices.xaudio->RegisterForCallbacks(&callback))) return;
        voices.registered = &callback;
        if (FAILED(voices.xaudio->CreateMasteringVoice(&voices.master, 2, SampleRate))) return;
        const WAVEFORMATEX format{WAVE_FORMAT_IEEE_FLOAT, 2, SampleRate, SampleRate * 2 * sizeof(float),
                                  2 * sizeof(float), 32, 0};
        if (FAILED(voices.xaudio->CreateSourceVoice(&voices.source, &format, XAUDIO2_VOICE_NOPITCH, 1.0f,
                                                  &callback))) return;
        Synth synth;
        size_t write = 0;
        const auto fill = [&]() {
            Ambience goal;
            {
                const std::scoped_lock lock(mutex);
                goal = scene.target;
            }
            auto& block = data[write];
            synth.Render(goal, block);
            XAUDIO2_BUFFER buffer{};
            buffer.AudioBytes = static_cast<UINT32>(block.size() * sizeof(float));
            buffer.pAudioData = reinterpret_cast<const BYTE*>(block.data());
            write = (write + 1) % BufferCount;
            return SUCCEEDED(voices.source->SubmitSourceBuffer(&buffer));
        };
        for (size_t i = 0; i < BufferCount; ++i) {
            if (!fill()) return;
        }
        if (FAILED(voices.source->Start())) return;
        status = Status::Playing;
        while (!stop.stop_requested() && !callback.failed.load(std::memory_order_relaxed)) {
            if (WaitForSingleObject(wake.Get(), 100) == WAIT_FAILED || stop.stop_requested()) return;
            XAUDIO2_VOICE_STATE state{};
            voices.source->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
            for (size_t i = state.BuffersQueued; i < BufferCount; ++i) {
                if (!fill()) return;
            }
        }
    }

    Microsoft::WRL::Wrappers::Event wake;
    std::mutex mutex;
    SoundScene scene;
    std::atomic<Status> status = Status::Starting;
    std::jthread worker;
};

ProceduralAudio::ProceduralAudio(bool mute) { SetMuted(mute); }

ProceduralAudio::~ProceduralAudio() = default;

void ProceduralAudio::SetMuted(bool mute) {
    if (mute == muted_) return;
    muted_ = mute;
    if (mute) {
        if (engine_) {
            // Let the synth ramp down already queued audio. Keep the device
            // open so repeated menu toggles don't stall on device startup.
            const std::scoped_lock lock(engine_->mutex);
            engine_->scene.target.gain = 0;
            engine_->scene.primed = false;
        }
    } else if (!engine_ || engine_->status == Status::Unavailable) {
        try {
            engine_ = std::make_unique<Engine>();
        } catch (const std::system_error&) {
            // Thread creation can fail independently of the renderer.
            engine_.reset();
        }
    }
}

void ProceduralAudio::Update(const NeonFlight& pilot, bool paused, const WeatherState* weather, float worldTime,
                             float paradeTime) {
    if (muted_ || !engine_ || engine_->status == Status::Unavailable) return;
    const std::scoped_lock lock(engine_->mutex);
    engine_->scene.Capture(pilot,paused,weather,worldTime,paradeTime);
}

ProceduralAudio::Status ProceduralAudio::GetStatus() const {
    if (muted_) return Status::Muted;
    return engine_ ? engine_->status.load(std::memory_order_relaxed) : Status::Unavailable;
}
}
