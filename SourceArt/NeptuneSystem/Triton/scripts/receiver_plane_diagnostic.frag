#version 300 es
precision highp float;
in vec3 pos, norm;
in vec2 uv;
in vec4 shadowPoint;
uniform highp sampler2D baseMap, depthMap;
uniform vec3 toSun, eye;
uniform float roughness, flatMode;
out vec4 color;
vec3 linearFromSRGB(vec3 v){
    return mix(v/12.92,pow((v+0.055)/1.055,vec3(2.4)),step(vec3(0.04045),v));
}
vec3 sRGBFromLinear(vec3 v){
    return mix(12.92*v,1.055*pow(v,vec3(1./2.4))-.055,step(vec3(.0031308),v));
}
void main(){
    vec3 base=texture(baseMap,uv).rgb;
    if(flatMode>0.5){color=vec4(base,1.);return;}
    vec3 N=normalize(norm), L=normalize(toSun), V=normalize(eye-pos);
    vec3 sc=0.5*(shadowPoint.xyz/shadowPoint.w)+0.5;
    float visible=1.0;
    // Compare the receiver triangle at the centre of the actual shadow texel
    // sampled by each PCF tap, not at the central camera fragment.
    vec2 px=dFdx(sc.xy), py=dFdy(sc.xy);
    float a=dFdx(sc.z), b=dFdy(sc.z);
    float det=px.x*py.y-px.y*py.x;
    vec2 grad=(abs(det)>1e-15)?vec2(a*py.y-px.y*b,px.x*b-a*py.x)/det:vec2(0.0);
    if(min(sc.x,sc.y)>0.001 && max(sc.x,sc.y)<0.999 && sc.z>0.0 && sc.z<1.0){
        float nl=max(0.03,dot(N,L));
        float edge=0.00012 + 0.00014*min(4.0,sqrt(max(0.,1.-nl*nl))/nl);
        float hits=0.;
        vec2 texel=1.0 / vec2(textureSize(depthMap,0));
        for(int j=-1;j<=1;j++){
            for(int i=-1;i<=1;i++){
                vec2 tap=sc.xy+vec2(float(i),float(j))*texel*1.25;
                vec2 atTexel=(floor(tap/texel)+.5)*texel;
                float receiver=sc.z+clamp(dot(grad,atTexel-sc.xy),-.012,.012);
                float occ=texture(depthMap,tap).r;
                hits += receiver - edge <= occ ? 1.0 : 0.0;
            }
        }
        visible=hits/9.0;
    }
    float nl=max(dot(N,L),0.);
    float hemi=0.46 + .05*max(dot(N,normalize(pos)),0.);
    vec3 fill=vec3(.93,.975,1.025)*hemi;
    vec3 key=vec3(1.03,1.005,.975)*1.02*nl*visible;
    float h=max(dot(normalize(V+L),N),0.);
    vec3 spec=vec3(.02*(1.-.72*roughness)*nl*visible*pow(h,8.));
    color=vec4(clamp(sRGBFromLinear(linearFromSRGB(base)*(fill+key)+spec),0.,1.),1.);
}
