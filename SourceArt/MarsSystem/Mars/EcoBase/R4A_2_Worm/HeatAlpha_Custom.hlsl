// UE Material Custom node body. Main output Float3 -> Base Color.
// Additional outputs: Radiance (Float3), SurfaceRoughness and Metalness (Float1).
// Inputs: HeatAlpha (scalar parameter), Seconds (Time), Slot (constant 0..4),
// Young (constant 0 or 1), Masks (vertex RGB), Cool and Hot (linear RGB),
// HeatMask, SeamMask, EyeMask, Rough and Metal (linear R channel).
// Connect tangent-space Normal separately. Flip green on OpenGL import.
float h = saturate(HeatAlpha);
float r = saturate(Masks.r);
float4 t = smoothstep(float4(0, .20, .45, .70), float4(.20, .45, .70, 1), float4(h,h,h,h));
float3 tint = lerp(float3(1,1,1),float3(.47,1.05,1.36),t.x);
tint = lerp(tint,float3(.89,.71,1.9),t.y);
tint = lerp(tint,float3(1.1,.61,.72),t.z);
tint = lerp(tint,float3(1,1,1),t.w);
float3 glow = lerp(float3(.015,.59,1),float3(.12,.43,1),t.x);
glow = lerp(glow,float3(.93,.18,.72),t.y);
glow = lerp(glow,float3(1,.065,.105),t.z);
glow = lerp(glow,float3(1,.035,.002),t.w);
float3 rock = lerp(Cool,Hot,h) * tint * lerp(.105,1.28,r);
float gain = h * lerp(1,.73,Young);
SurfaceRoughness = saturate(Rough + .078*h);
Metalness = saturate(Metal + .105*h);
if (Slot > 3.5) {
    SurfaceRoughness = .12;
    Radiance = lerp(glow,float3(1,1,1),Masks.b) * EyeMask * r * (1.67+2.85*h);
    return lerp(float3(.001,.006,.017),glow,r);
}
float strength = .22 + 9.8*gain;
if (Slot > 2.5) strength = (.01+2.6*gain)*r*r;
else if (Slot > 1.5) strength = 0;
else if (Slot > .5) strength = (.48+6.2*gain)*SeamMask*(1+.045*(1-h)*sin(1.570796327*Seconds));
Radiance = glow * HeatMask * strength;
return rock;
