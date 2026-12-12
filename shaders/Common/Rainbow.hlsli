#ifndef WW_RAINBOW
#define WW_RAINBOW
// Outside to inside of the primary bow. Reverse the color sequence for the secondary.
float3 RainbowBands(float coordinate) {
    static const float3 colors[7] = {
        float3(.97,.18,.16),float3(1,.49,.13),float3(.98,.83,.23),float3(.33,.83,.38),
        float3(.18,.74,.79),float3(.23,.39,.92),float3(.54,.26,.78)};
    float3 spectrum = 0;
    [unroll] for (uint j=0; j<7; ++j) {
        float d = (coordinate-(float(j)-3)/3)*3.4;
        spectrum += colors[j]*exp(-d*d);
    }
    return spectrum;
}

float3 RainbowRadiance(float3 ray) {
    if (weatherParamsB.y <= .01 || sunIntensity <= .05) return 0;
    float antiSunCos = dot(ray,-sunDir);
    float3 bow = RainbowBands((antiSunCos-.7431)/.011)
               + .16*RainbowBands((.6293-antiSunCos)/.014);
    return bow*weatherParamsB.y*smoothstep(0,.10,ray.y)*.44;
}
#endif
