#include "hellforge_shader_transparent.hlsli"

Out main(In i)
{
    // The SDK has no arbitrary per-unit shader constant. The integer portion
    // of uniform scale holds the radius, its fractional part the opacity.
    // Derivatives cancel translation and rotation; this is actual alpha,
    // independent of view distance. CPU reserves a <1m radius margin.
    float denominator=dot(ddx(i.obj.xyz),ddx(i.obj.xyz))+dot(ddy(i.obj.xyz),ddy(i.obj.xyz));
    float numerator=dot(ddx(i.world),ddx(i.world))+dot(ddy(i.world),ddy(i.world));
    float scale=sqrt(max(numerator,1e-15)/max(denominator,1e-15));
    float alpha=saturate((frac(scale)-0.02)/0.96)*hf_opacity();
    clip(alpha-0.002);
    // The supplied GLB already contains both faces; halve the light per face.
    return hf_transparent(i,float3(3.8,6.6,8.8),alpha*0.5);
}
