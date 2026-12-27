float3 worm(float HeatAlpha, float Seconds, float Slot, float Young, float3 Masks, float3 Cool, float3 Hot, float HeatMask, float SeamMask, float EyeMask, float Rough, float Metal, out float3 Radiance, out float SurfaceRoughness, out float Metalness) {
#include "../../../SourceArt/MarsSystem/Mars/EcoBase/R4A_2_Worm/HeatAlpha_Custom.hlsl"
}
float4 main(float4 uv : TEXCOORD0, float4 m : TEXCOORD1, float3 cold : TEXCOORD2, float3 hot : TEXCOORD3) : SV_Target {
    float3 e;
    float r, metal;
    float3 c = worm(uv.x,uv.y,uv.z,uv.w,m.rgb,cold,hot,m.a,m.g,m.b,.5,.08,e,r,metal);
    return float4(c+e,r+metal);
}