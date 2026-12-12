#ifndef WW_OCEAN_CASCADES
#define WW_OCEAN_CASCADES
static const float CascadeLength[3] = {256,64,14};
// Different lattice orientations prevent a shorter cascade from lining up with the swell grid.
static const float2 CascadeAxes[3] = {float2(1,0),float2(.79863551,.60181502),float2(.94551858,-.32556815)};
float2 ToCascade(float2 world, uint c) {
    float2 axis = CascadeAxes[c];
    return float2(dot(world,axis),dot(world,float2(-axis.y,axis.x)));
}
float2 FromCascade(float2 local, uint c) {
    float2 axis = CascadeAxes[c];
    return axis*local.x + float2(-axis.y,axis.x)*local.y;
}
float3 OceanUv(float2 xz, uint c) { return float3(ToCascade(xz,c)/CascadeLength[c] + .5/256,c); }
#endif
