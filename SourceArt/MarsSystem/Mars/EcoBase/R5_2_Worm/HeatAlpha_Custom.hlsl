// R5.2 custom node. Vertex RGB = relief occlusion, thin tissue, corneal glint.
// The two age-specific atlas sets are sampled in linear space except Hot and Cool (sRGB).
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
float thinTissue = saturate(Masks.g);
float3 pigment = lerp(Cool, Hot, h) * tint;
float gain = h * lerp(1,.73,Young);
float occlusion = lerp(.16,1,smoothstep(.03,.68,r));
float3 rock = pigment * lerp(.12,1.24,r);
Cavity = occlusion;
Transmission = 1 - .32*thinTissue;
ScatterTint = thinTissue * (.12*glow + .14*pigment);
SurfaceRoughness = saturate(Rough);
Metalness = min(.2,Metal);
if (Slot > 3.5) {
    // A thin ring of luminous fibres sits between the dark pupil and outer limbus.
    float glint = saturate(Masks.b);
    float iris = smoothstep(.14,.86,r) * lerp(.22,.85,HeatMask) * (1-glint);
    SurfaceRoughness = clamp(Rough,.08,.18);
    Cavity = .92;
    Radiance = EyeMask * (glow*iris*(.82+1.32*h) + glint*float3(2.4,2.6,2.8));
    return float3(.002,.006,.012) + pigment*.21 + glow*iris*.33 + .72*glint;
}
float strength = .18 + 6.5*gain;
if (Slot > 2.5) strength = (.01+2.6*gain)*r*r;
else if (Slot > 1.5) strength = 0;
else if (Slot > .5) {
    // Mouth grooves retain an ember at high heat, well below the exposed dorsal seams.
    strength = (.32+4.1*gain)*SeamMask*(1+.045*(1-h)*sin(1.570796327*Seconds));
    strength *= lerp(1,.24,thinTissue);
    rock *= lerp(1,.34,thinTissue);
    Cavity = min(.6,occlusion);
} else {
    float crest = smoothstep(.76,.96,r);
    SurfaceRoughness = clamp(Rough-.06*crest,.42,.78);
}
Radiance = glow * HeatMask * strength;
return rock * lerp(.46,1,occlusion);
