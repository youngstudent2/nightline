// Same centreline, hairpins and phase offsets as Common/Matsuri.hlsli.
// Position is sampled once on the game thread. No render objects or mutable
// flight data cross into the sound worker.
struct ParadeMix {
    struct Part { float level=0, pan=0; };
    // Fish leads the flute, drum carries the taiko, lunar lantern the bells.
    std::array<Part,3> part{};
    bool live=false;
};

XMFLOAT3 ParadeAnchor(float offset,float seconds) {
    constexpr float straight=720.f, curve=81.681409f, half=straight+curve;
    float s=Frac((offset+10.5f*seconds)/(2.f*half))*(2.f*half);
    const float sign=s<half?1.f:-1.f;
    if(sign<0) s-=half;
    const float angle=std::max(0.f,s-straight)/26.f;
    const float phase=1.41f*seconds+.024f*offset;
    return {26.f*std::cos(angle)*sign,
            119.5f+.67f*std::sin(.68f*phase)+.22f*std::sin(1.21f*phase),
            -555.f+(360.f-std::min(straight,s)-26.f*std::sin(angle))*sign};
}

ParadeMix ParadeAt(const FlightState& f,float seconds,bool race) {
    using world_detail::ramp;
    const auto& p=f.position;
    ParadeMix mix{};
    if(std::abs(p.x)>218 || std::abs(p.y-119.5f)>105 || std::abs(p.z+555)>580) return mix;
    const float rightX=std::cos(f.yaw),rightZ=-std::sin(f.yaw);
    // Keep navigation cues intelligible on the high-speed course and
    // prevent procession music bleeding into street-level shop radios.
    const float altitude=1-ramp(47,103,std::abs(p.y-119.5f));
    const float scene=altitude*(race?.19f:1.f)*(1-.47f*ramp(42,143,f.speed));
    if(scene<.0001f) return mix;
    constexpr float offsets[]={152.f,96.f,40.f};
    for(size_t i=0;i<mix.part.size();++i) {
        auto& part=mix.part[i];
        float power=0;
        for(int group=0;group<3;++group) {
            const auto anchor=ParadeAnchor(offsets[i]+534.454f*group,seconds);
            const float x=anchor.x-p.x,y=anchor.y-p.y,z=anchor.z-p.z;
            const float d2=x*x+y*y+z*z;
            if(d2>=192.f*192.f) continue;
            const float distance=std::sqrt(d2);
            const float direction=1.f/std::sqrt(11.f*11.f+d2);
            const float rear=(rightZ*x-rightX*z)*direction;
            // A second convoy on the far bank should not mask the one
            // in front. Avoid a volume swing on a close broadside pass.
            const float cabin=1.f-.45f*ramp(.07f,.76f,rear)*ramp(14,62,distance);
            const float level=cabin*(1-ramp(33,192,distance))/(1.f+.000016f*d2);
            const float pan=(rightX*x+rightZ*z)*direction;
            part.pan+=pan*level*level;
            power+=level*level;
        }
        // One ensemble is heard even as two columns pass opposite banks.
        // Pan follows their energy centroid rather than switching abruptly.
        if(power>1.e-8f) {
            part.pan/=power;
            part.level=scene*Unit(std::sqrt(power));
            mix.live=true;
        }
    }
    return mix;
}
