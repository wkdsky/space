"""Unreal editor authoring. Call import_kit(), then arrange() in a clean editor world."""
import unreal as u
A=u.get_editor_subsystem(u.EditorActorSubsystem)
L=u.get_editor_subsystem(u.LevelEditorSubsystem)
E=u.get_editor_subsystem(u.UnrealEditorSubsystem)
V=u.Vector
R=u.Rotator
dest='/Game/Space/FrontEnd'
maps=[dest+'/Maps/L_Entry',dest+'/Maps/L_PreLaunchLobby','/Game/Space/Maps/L_EarthLaunchPrototype']
def prop(a,n):return a.get_editor_property(n)
def put(obj,**kw):
 for n,v in kw.items():obj.set_editor_property(n,v)
def log(*x):u.log('PORT '+' '.join(map(str,x)))

from pathlib import Path
root=Path(u.Paths.project_dir()).resolve()
kit=dest+'/Spaceport'
EA=u.EditorAssetLibrary
AT=u.AssetToolsHelpers.get_asset_tools()
ME=u.MaterialEditingLibrary
MP=u.MaterialProperty
color=u.LinearColor
# Linear reflectance, roughness, metalness
surface={
 'Inox':((.36,.43,.52),.285,.86),'Ceramic':((.54,.597,.68),.45,.33),
 'Ivory':((.72,.76,.83),.34,.18),'Frame':((.042,.059,.095),.36,.54),
 'Alloy':((.18,.226,.29),.31,.62),'Silver':((.5,.61,.71),.25,.58),
 'Glass':((.02,.085,.15),.15,.38),'Rubber':((.014,.019,.026),.72,.04),
 'Paint':((.96,.38,.052),.41,.18),'Deck':((.107,.138,.20),.33,.42),
 'DeckB':((.127,.156,.215),.37,.38),'Fissure':((.235,.13,.125),.81,.04),'Stone':((.235,.13,.125),.81,.04),
 'Basalt':((.153,.079,.067),.88,.03),'Rock':((.136,.108,.164),.92,.01),
 'ScorchedCoil':((.54,.585,.63),.71,.22),
 'Weathered':((.41,.45,.49),.63,.26),'City':((.145,.17,.28),.57,.18)}
emission={'Cyan':(42,322,470),'Amber':(464,162,15),'PadLight':(40,344,560),
 'Gold':(490,290,26),'Green':(83,475,110),'Heat':(985,56,112),
 'Haze':(138,12,18),'Mist':(8,85,132),'Bloom':(500,96,9),'Lava':(890,158,13),'Flare':(2400,1150,780)}

# Both player and flight cameras use EV 0. Match presentation cameras to them.
exposure=2**-6.25
emission={k:tuple(c*exposure for c in rgb) for k,rgb in emission.items()}
sky="""// Directional dusk sky. Cloud detail is anchored to the launch site, not to the UI.
struct NoiseField {
 float h(float2 p){
  float3 q=frac(float3(p.xyx)*float3(.1031,.1030,.0973));
  q+=dot(q,q.yzx+33.33);
  return frac((q.x+q.y)*q.z);
 }
 float n(float2 p){
  float2 g=floor(p),f=frac(p); f=f*f*(3.-2.*f);
  return lerp(lerp(h(g),h(g+float2(1,0)),f.x),lerp(h(g+float2(0,1)),h(g+1.),f.x),f.y);
 }
 float fb(float2 p){
  float f=0;float w=.54;
  [unroll] for(int i=0;i<5;i++){f+=w*n(p);p=mul(float2x2(1.66,1.23,-1.23,1.66),p)+5.6;w*=.49;}
  return f;
 }
};
NoiseField nf;
float3 d=-normalize(V);
float x=atan2(-d.x,d.y),y=asin(clamp(d.z,-1.,1.));
float2 uv=float2(x,y);

float2 dst=(uv-float2(.27,.22))*float2(.76,1.43);
float red=exp(-dot(dst,dst)*4.15);
float3 col=lerp(float3(.105,.141,.32),float3(.009,.012,.048),smoothstep(-.07,.39,y));
col+=float3(.42,.021,.014)*red+float3(.54,.085,.046)*exp(-abs(y-.075)*12.)*red;
float2 p=float2(d.x*6.+T*.011,d.z*15.+d.y*3.+d.x*2.8);
float drift=nf.fb(p*.63+float2(1.,3.4));
float cloud=nf.fb(p+float2(drift*1.72,drift*2.9-T*.013));
float rim=smoothstep(.394,.53,cloud)*(1.-smoothstep(.53,.702,cloud));
float shade=smoothstep(.48,.7,cloud);
float horizon=smoothstep(-.05,.16,y);
float3 hot=lerp(float3(.25,.045,.079),float3(1.95,.23,.05),red);
col=lerp(col,col*.22+float3(.042,.011,.045),shade*horizon);
col+=hot*rim*(.16+red)*horizon*(.25+drift);
float2 stars=uv*221;
col+=smoothstep(.985,.999,nf.h(floor(stars)))*saturate(1.-length(frac(stars)-.5)*4.)*smoothstep(.02,.28,y)*1.3*(1.-shade);
float2 m=(uv-float2(-.119,.385))/.039;
float r=length(m);
float moon=nf.fb(m*3.4);
float sun=saturate(.29+.76*m.x+.44*sqrt(saturate(1.-r*r)));
col+=float3(.85,.86,1.)*(exp(-r*1.4)*.29+(1.-smoothstep(.96,1.,r))*(.12+moon*moon*1.65)*sun);
return 1.025*col;"""
# A steady column. Advection carries distorted plasma down its perimeter;
# the core stays clean, with no rings, secondary rays or timed pulses.
noise=sky[sky.index("struct NoiseField"):sky.index("float3 d=")]
flow=noise+"""
float z=(P.z-Origin.z)*PORT_TO_LOCAL;
float facing=saturate(dot(normalize(P.xy-Origin.xy),normalize(V.xy)));
float side=sqrt(saturate(1.-facing*facing));
float2 xy=normalize(P.xy-Origin.xy);
// Advect broad features together at 316 m/s. A shared characteristic
// preserves their direction across the core and sheath even at 30 fps.
float down=z+T*316.;
float2 q=float2(dot(xy,float2(7.4,3.9)),down*.025);
float swirl=nf.n(q+float2(T*.49,0.));
float plasma=nf.n(q*1.52+swirl*.67);
float wash=exp(-abs(z-7.)*.074);
"""
beam=flow+"""
float outer=smoothstep(.14,.98,side);
float3 core=lerp(float3(19.,12.,7.),float3(5.7,1.33,.235),outer);
return core*(1.+outer*(plasma-.5)*.58);
"""
corona=flow+"""
// Measure from the enlarged core; retain the thickness of its fast sheath.
float d=side*85.-30.;
// A sharp lower lip and diffused wake in the same sheet of plasma.
float2 along=q+float2(T*.49,0.);
float wake=nf.n(along-float2(.09,.42));
float front=smoothstep(.42,.82,swirl*.72+plasma*.28);
float cut=saturate((swirl-wake)*2.6)*front;
float edge=6.*(swirl-.5)+5.5*(plasma-.5)+front*3.8;
float x=max(0.,d-17.5-edge);
float depth=exp(-x*.175);
float halo=exp(-x*.075)*(1.-smoothstep(38.,55.,d));
float3 hot=float3(10.,3.1,.46)*depth*depth;
float3 vapor=float3(3.4,.119,.048)*halo*(.22+1.18*plasma+.41*wake);
float3 shear=float3(10.,2.35,.38)*cut*halo*(1.-depth);
float contact=nf.n(float2(q.x*3.1,z*.18+T*6.3));
// Leave the bore transparent on the front of the additive shell. Otherwise
// the enlarged shell washes out opaque fragments and the foreground rim.
float mantle=smoothstep(10.,22.,d);
return (1.-smoothstep(186.,384.,z))*mantle*(hot+vapor+shear+float3(4.6,1.39,.29)*wash*(.53+contact)*halo*2.3);
"""
# Heated dust rolling locally over an already open crater.
ash=noise+"""
float2 q=float2(UV.x*25.,UV.y*3.5-T*.68);
float body=nf.fb(q+nf.n(q*1.8+T*.41));
float curls=nf.n(q*4.7+body*2.6+T*.31);
float density=saturate(body*1.32+curls*.26-UV.y*1.32);
float3 dust=lerp(float3(.12,.024,.014),float3(2.2,.56,.087),saturate(body+curls*.45-UV.y*.92));
return float4(dust,.57*density);
"""

# Hard upward ejecta. Only the bright ascent is visible. Independent delays
# avoid a synchronized volley, while each launch varies direction and life.
spark_time="""
float id=round(UV.x*256.);
float period=1.39+frac(id*.754877)*2.07;
float t=T/period+frac(id*.41421356);
float3 h=frac((id+floor(t)*257.)*float3(.1031,.1030,.0973));
h+=dot(h,h.yzx+33.33);
float3 r=frac((h.xxy+h.yxx)*h.zyx);
float life=.21+.24*r.z;
float age=frac(t)*period;
"""
spark_path=spark_time+"""
float side=r.x<.5?-1.:1.;
float angle=(r.x-.5)*2.67+side*.17;
float2 radial=float2(sin(angle),-cos(angle));
float speed=110.+r.z*53.;
float slope=.16+.32*r.y+(r.z<.18?.34:0.);
float u=min(age,life)-UV.y*.034*(.57+.85*r.y);
float reach=52.+9.*r.z+u*speed*slope;
float z=11.+u*(speed-u*28.);
if(age>life)return float3(0.,0.,-PORT_SPARK_HIDE);
return float3(radial*reach,z+2.8*UV.y)*PORT_TO_WORLD;
"""
spark_color=spark_time+"""
float glow=1.-.86*smoothstep(.69,1.,age/life);
return lerp(float3(58.,31.,10.),float3(5.,.29,.016),sqrt(saturate(UV.y)))*glow;
"""
# Local triplanar relief aligns the bedding across neighboring triangles.
relief="""
float3 p=(P-Origin)*PORT_TO_LOCAL;
float3 n=normalize(cross(ddy(p),ddx(p)));
n*=dot(n,V)<0.?-1.:1.;
float3 w=pow(abs(n),float3(5.,5.,5.));
w/=max(dot(w,1.),.0001);
float3 u=p/15.;
u.z+=u.x*.27-u.y*.14;
float3 a=Texture2DSample(Tile,TileSampler,u.yz).rgb;
float3 b=Texture2DSample(Tile,TileSampler,u.xz+.36).rgb;
float3 c=Texture2DSample(Tile,TileSampler,u.xy+.79).rgb;
float3 slope=w.x*float3(0.,a.xy-.5)+w.y*float3(b.x-.5,0.,b.y-.5)+w.z*float3(c.xy-.5,0.);
float grain=dot(w,float3(a.b,b.b,c.b));
float3 normal=normalize(n+(slope-n*dot(n,slope))*2.85);
return float4(normal,grain);
"""
patina=noise+"""
float3 p=(P-Origin)*PORT_TO_LOCAL;
float r=length(p.xy);
float2 q=float2(dot(p.xy,float2(.093,.063)),p.z*.13);
float scorch=nf.n(q+nf.n(q*2.7)*.44);
float seam=1.-smoothstep(.18,.432,Rock.a);
float heat=(1.-smoothstep(36.,94.,r))*smoothstep(.28,.67,scorch);
float rim=saturate(dot(Rock.xyz,normalize(float3(-p.xy,18.-p.z))));
float occlusion=smoothstep(.07,.68,Rock.a);
float glow=heat*seam*seam*(.36+rim);
float3 bounce=float3(.39,.058,.018)*rim*rim*occlusion;
// Hot suspended dust separates the distant rim from the viaduct.
float dust=.18+.35*(1.-smoothstep(.0,14.,p.z));
float3 rock=float3(.049,.028,.043)*occlusion+bounce+float3(4.,.49,.039)*glow;
return lerp(rock,float3(.54,.171,.102),dust);
"""

# Hot pockets between the exposed beds, cooling towards the outer lip.
fissure=noise+"""
float3 p=(P-Origin)*.01;
float2 q=p.xy+float2(.53,-.84)*p.z;
float mask=nf.n(q*.043)+.46*nf.n(q*.154)+.23*Rock.a;
float melt=smoothstep(.71,1.13,mask);
float core=(1.-smoothstep(630.,699.,length(p.xy)))*(1.-smoothstep(8.,17.,p.z));
float3 hot=float3(3.8,.39,.021)*melt*melt+float3(.69,.041,.002)*melt;
return float3(.032,.012,.014)+hot+core*float3(4.,.48,.029);
"""
# Cold crust tumbling over a hot spall interior. Independent ballistic arcs,
# including the return behind the stationary rim, never animate the terrain.
spall="""
float id=round(UV.x*256.);
// The large meshes are chips 0,4,8,12. A longer impulse and a
// higher apex give them a slower screen cadence, including the descent.
float heavy=1.-step(.5,fmod(id,4.));
float size=heavy+(1.-heavy)*(.12+.26*frac(id*.37));
float period=7.5+20.*size+frac(id*.754877)*3.;
float t=T/period+frac(id*.381966);
float3 h=frac((id+floor(t)*17.+.8)*float3(.1031,.1030,.0973));
h+=dot(h,h.yzx+33.33);
float3 r=frac((h.xxy+h.yxx)*h.zyx);
float duration=3.4+size*17.+r.z*2.7;
float life=frac(t)*period/duration;
if(life>=1.)return float3(0.,0.,-PORT_ROCK_HIDE);
float a=(r.x<.5?-1.:1.)*(.21+1.15*r.y);
float2 dir=float2(sin(a),-cos(a));
float reach=49.+5.*r.z+life*(19.+r.y*21.+size*15.);
float apex=17.+size*61.+r.z*21.;
float z=-3.+4.*life*(1.-life)*apex-life*4.;
float3 local=P-Origin;
float3 axis=normalize(r.yzx-float3(.42,.24,.57));
float s,c;
sincos(life*lerp(9.+r.y*7.,2.7+r.y*3.,size)+id,s,c);
float3 turn=c*local+s*cross(axis,local)+(1.-c)*axis*dot(axis,local);
return PORT_TO_WORLD*float3(dir*reach,z)+turn*1.52-local;
"""
shell="""
float3 p=(P-Origin)*PORT_TO_LOCAL;
float3 n=normalize(cross(ddy(p),ddx(p)));
n*=dot(n,V)<0.?-1.:1.;
float hot=saturate(dot(n,normalize(float3(-p.xy,-p.z*.36))));
float molten=pow(saturate(1.-UV.y),5.)+.39*pow(hot,4.);
return float3(.015,.009,.017)+float3(1.16,.108,.018)*molten;
"""
import runpy
# Sand-blasted enamel on the surviving skins. The same pits drive the
# exposed primer/metal transition and the grazing normal of the broken edge.
scuff=relief.replace('PORT_TO_LOCAL','.01').replace('p/15.', 'p/3.4').replace('*2.85','*.54')
wear="""
float flake=smoothstep(.245,.39,Rock.a);
float oxide=smoothstep(.28,.34,Rock.a)*(1.-smoothstep(.35,.42,Rock.a));
float3 steel=float3(.042,.039,.047)+oxide*float3(.18,.063,.016);
return lerp(steel,float3(.41,.45,.49)*(.23+1.26*Rock.a),flake);
"""
dust="""
return float3(.017,.023,.034)*saturate(.28+Rock.a+.19*Rock.z);
"""
# Impact heat follows the missing cladding on one wing. Actor-relative metres
# keep soot, wind streaks and split edges attached in all three layouts.
coil_field=noise+scuff.replace('* .54','* .38').replace('*.54','*.38').replace('return float4(normal,grain);',"""
float2 q=float2(p.x+.28*p.y,p.z+.16*p.y);
float fleck=nf.n(q*13.4)+grain-.95;
float cloud=nf.fb(q*1.28)+.18*fleck;
float drip=nf.fb(q*float2(3.4,.44)+2.3);
float2 side=float2(abs(q.x),q.y);
float2 flare=(side-float2(9.4,q.x>0.?16.3:10.2))/float2(3.9,q.x>0.?6.5:3.2);
float2 curl=(side-float2(6.8,q.x>0.?24.3:22.6))/float2(3.0,3.2);
float blast=min(length(flare),length(curl));
blast=min(blast,length((float2(p.x,p.z)-float2(-5.,2.55))/float2(3.4,1.65)));
float ash=saturate(.42*cloud+.46*drip+.25*max(n.z,0.));
float soot=1.-smoothstep(.46,1.26,blast-.72*(cloud-.43)-.54*(drip-.45));
// Offset the fracture bands independently. Fine splinters taper away
// from their junctions instead of forming a regular cellular pattern.
float h=q.y+.38*abs(q.x)+.17*p.y;
float band=floor(h/4.7);
float seed=nf.h(float2(band,sign(q.x)));
float x=q.x+.31*p.y;
float z=h-(band+.28+.42*seed)*4.7;
float tear=.39*(nf.n(q*2.3)-.5)+.118*fleck+.67*(nf.n(q*.96)-.5);
float root=z+tear;
float run=frac((x+seed*9.)/1.53)-.5;
float fork=abs(root-1.86*run)*(1.+3.6*abs(run));
float dist=min(abs(root),fork+.024);
float width=.031+.076*seed;
float aa=clamp(fwidth(h),.009,.14);
float split=(1.-smoothstep(width*.3,width+aa,dist)) * smoothstep(.19,.38,cloud+.15*seed);
float chip=(1.-smoothstep(.08,.29,dist))*smoothstep(.4,.61,cloud);
float finish=.97-.43*ash-.84*soot-.14*fleck-.38*chip;
float coverage=saturate(finish)*(1.-.97*split);
float3 bevel=cross(ddy(p),n)*ddx(coverage)+cross(n,ddx(p))*ddy(coverage);
normal=normalize(normal+.016*bevel/max(length(cross(ddx(p),ddy(p))),.00001));
return float4(normal,coverage);
""")
coil_color="""
float a=Rock.a;
float3 burnt=lerp(float3(.004,.005,.008),float3(.06,.044,.036),smoothstep(.04,.31,a));
float oxide=smoothstep(.22,.34,a)*(1.-smoothstep(.34,.48,a));
float3 enamel=float3(.54,.585,.63)*(.29+.71*a);
return lerp(burnt,enamel,smoothstep(.35,.76,a))+float3(.104,.039,.013)*oxide;
"""
coil_bounce="""
return float3(.013,.021,.032)*smoothstep(.27,.86,Rock.a);
"""
port_fx=runpy.run_path(str(root/'Tools/Art/spaceport_lighting.py'))
fx_shaders=port_fx['effects'](noise)
fx_shaders['Backdraft']=port_fx['backdraft'](noise)
# The same scale converts world distances to the original effect's metre grid
# and expands the two vertex-animation trajectories back to world centimetres.
strike_scale=9
strike_pos=(-440,1540,-18)
def strike_shader(src):
    return (src.replace('PORT_TO_LOCAL',f'(.01/{strike_scale}.)')
            .replace('PORT_TO_WORLD',f'{100*strike_scale}.')
            .replace('PORT_SPARK_HIDE',f'{1900*strike_scale}.')
            .replace('PORT_ROCK_HIDE',f'{1800*strike_scale}.'))

def strike_point(offset):
    return tuple(p+strike_scale*v for p,v in zip(strike_pos,offset))

# The amber and blue lines run in opposite directions. Turnarounds are
# inside the two enclosed station throats at the ends of the viaduct.
express_path="""
float lane=step(8.,UV.x);
float phase=T*.099+lane*3.14159265;
return float3(22400.*sin(phase),0.,0.);
"""
# Same UV lane and clock as the cars. Keep the feet pinned to the breach.
# Sample the track at emission time for the trailing edge, so old smoke
# continues drifting through a reversal instead of snapping to the other side.
def rail_plume(name):
    smoke=name=='TrainSmoke'
    header=express_path.split('return float3')[0]
    motion=header+"""
float seed=floor(UV.x*.5);
float layer=seed-4.*lane;
float signLane=1.-2.*lane;
float speed=cos(phase);
float gust=sin(T*6.7+seed*3.)*.68+sin(T*10.4+seed)*.32;
float height=layer<1.5?1080.:(layer<2.5?767.:536.);
float skew=layer<1.5?95.*signLane:(layer<2.5?-86.*signLane:87.);
float age=height*.00048*(1.+.24*gust);
float lift=.30*abs(speed)+.105*gust;
"""
    if smoke:
        motion+="""
height=2600.;
skew=900.*signLane;
age=1.91+.19*sin(T*1.7+seed);
lift=.24*abs(speed)+.066*sin(T*1.37);
"""
    motion+="""
float trail=22400.*(sin(phase-.099*age)-sin(phase));
float sway=height*.062*sin(T*2.9+seed*6.)*(.36+abs(speed));
// Without edge spread the sheared quad collapses to a thin diagonal.
float edge=2.*(UV.x-2.*seed)-1.;
float spread=edge*height*abs(speed)*(height>1200.?.58:.24);
return float3(22400.*sin(phase),0.,0.)+UV.y*float3(trail-skew+sway+spread,0.,-height*lift);
"""
    source=fx_shaders['Smoke' if smoke else 'Flame']
    # Advected eddies deform the interior separately from the card tips.
    flow=header+"""
float wind=cos(phase);
float strength=abs(wind);
float wave=sin(y*11.-T*4.3+seed)+.57*sin(y*21.-T*7.4-seed*4.);
x+=wind*(.28*wave*y-.74*y*(1.-y));
float tunnel=1.-smoothstep(.814,.935,abs(sin(phase)));
"""
    source=source.replace('float2 p=float2(x',flow+'float2 p=float2(x')
    source=source.replace('return float4(', 'a*=tunnel;\nreturn float4(')
    source=source.replace('y*3.-t*3.6','y*(3.+1.32*strength)-t*4.1').replace('y*4.-t*.61','y*(4.+1.44*strength)-t*1.09')
    return motion,source
for effect in ('TrainFire','TrainSmoke'):
    fx_shaders[effect]=rail_plume(effect)[1]
express_color="""
float m=fmod(floor(UV.x+.1),8.);
if(m<.5)return float3(.31,.37,.48);
if(m<1.5)return float3(.012,.021,.046);
if(m<2.5)return float3(.19,.56,.84);
if(m<3.5)return UV.x<8.?float3(5.6,1.45,.09):float3(.09,2.36,4.6);
return float3(5.4,4.1,2.8);
"""
badlands=noise+"""
float3 p=(P-Origin)*.01;
float3 n=normalize(cross(ddy(p),ddx(p)));
n*=dot(n,V)<0.?-1.:1.;
float r=length(p.xy);
float2 l=p.xy+float2(1.23,.73)*p.z;
float2 q=float2(dot(p.xy,float2(.83,-.55)),p.z+.17*dot(p.xy,float2(.55,.83)));
float fold=nf.fb(l*.0037);
float ravine=nf.fb(l*.015+fold*2.);
float fissure=abs(nf.fb(float2(q.x*.16,q.y*.038)+ravine*1.9)-.49);
float grit=nf.n(l*.35)*.4+nf.n(l*.094)*.6;
float h=p.z+18.*fold+2.3*ravine+.24*grit;
float band=sin(h*.44)+.41*sin(h*1.1)+.27*sin(h*1.86);
float bed=smoothstep(.39,.65,nf.n(float2(h*.122,.1)));
float layer=.57+.51*ravine+.16*grit+.066*band+.13*bed;
float fracture=smoothstep(.0,.135,fissure);
float cliff=1.-smoothstep(.39,.97,n.z);
float3 light=normalize(float3(-.82,.41,.5));
float sun=saturate(dot(n,light)*.74+.13);
float3 umber=lerp(float3(.045,.023,.042),float3(.266,.102,.06),sun);
float3 pale=lerp(float3(.069,.046,.062),float3(.38,.197,.123),sun);
float3 earth=lerp(umber,pale,saturate(fold+.49*bed-.3*cliff))*layer;
earth*=.74+.28*fracture-.33*cliff*(1.-fracture);
float scree=smoothstep(.74,.96,n.z);
earth+=float3(.066,.036,.018)*scree*grit;
float hot=pow(saturate(dot(p.xy/max(.1,r),float2(-.275,.961))),5.);
float haze=1.-exp(-r*.00039*exp(-max(0.,p.z)*.002));
float3 air=lerp(float3(.19,.128,.26),float3(.72,.183,.093),hot);
return lerp(earth,air,.025+.94*haze);
"""
paving=noise+"""
float2 p=(P-Origin).xy*.01;
float2 grid=p/5.;
float2 local=frac(grid);
float2 edge=min(local,1.-local)*5.;
float aa=clamp(fwidth(p.x)+fwidth(p.y),.01,.32);
float seam=smoothstep(.006,.021+aa*.27,min(edge.x,edge.y));
float slab=nf.h(floor(grid));
float aggregate=nf.n(p*5.)*.24+nf.n(.46*p)*.27;
float stains=nf.fb(p*.086);
float joint=1.-smoothstep(.015,.052+aa,min(edge.x,edge.y));
float wear=smoothstep(.35,.69,stains);
float3 base=lerp(float3(.073,.076,.1),float3(.151,.129,.132),.28*slab+.53*wear+.19*stains);
float glint=pow(saturate(dot(reflect(-V,float3(0,0,1)),normalize(float3(-.34,.88,.28)))),22.);
return base*(.66+aggregate)*(.73+.27*seam)+float3(.196,.069,.028)*glint*(.45+wear)+.008*joint;
"""
road_pool="""
float2 q=UV*2.-1.;
float r=dot(q,q);
float wide=1.-smoothstep(.16,1.,r);
float lobe=exp(-2.25*dot(q,q));
float beam=pow(saturate(1.-abs(q.y-.11)*.9),1.8);
float grit=frac(52.982*frac(dot(floor(P.xy*.17),float2(.06711056,.00583715))));
return float3(.29,.186,.103)*wide*(.73*lobe+.25*beam)*(.87+.22*grit);
"""
asphalt=noise+"""
float3 p=(P-Origin)*.01;
float2 q=p.xy;
float grit=nf.n(q*7.)*.63+nf.n(q*.54)*.37;
float mottled=nf.fb(.17*q);
float seal=nf.n(.045*q);
float3 light=reflect(-V,float3(0,0,1));
float dusk=pow(saturate(dot(light,normalize(float3(-.3,.89,.25)))),12.);
float3 tar=lerp(float3(.017,.019,.033),float3(.093,.069,.08),.3*grit+.3*mottled+.16*seal);
return tar+float3(.127,.047,.016)*dusk*(.28+.64*mottled);
"""

def import_surface(name='T_Port_Surface'):
    task=u.AssetImportTask()
    put(task,filename=str(root/'SourceArt/FrontEnd/Spaceport'/(name+'.png')),destination_path=kit,automated=True,replace_existing=True,save=False)
    AT.import_asset_tasks([task])
    tile=EA.load_asset(kit+'/'+name)
    put(tile,srgb=False,compression_settings=u.TextureCompressionSettings.TC_MASKS)
    if name=='T_Port_Cloud':
        put(tile,never_stream=True,mip_gen_settings=u.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    assert EA.save_loaded_asset(tile,False)
def make_mat(name):
    path=kit+'/M_Port_'+name
    mat=EA.load_asset(path) if EA.does_asset_exist(path) else AT.create_asset('M_Port_'+name,kit,u.Material,u.MaterialFactoryNew())
    ME.delete_all_material_expressions(mat)
    def node(cls,x=-450,y=0,**kw):
        a=ME.create_material_expression(mat,cls,x,y)
        put(a,**kw)
        return a
    def output(a,k):assert ME.connect_material_property(a,'',k)
    def vec(v,y=0):return node(u.MaterialExpressionConstant3Vector,y=y,constant=color(*v,1))
    def shader(code,inputs,size=3):
        if name in ('Beam','Corona','Shards','Ballistic','Sparks','Fissure','Stone','Basalt','Storm'):
            code=strike_shader(code)
        pins=[]
        for k in inputs:
            p=u.CustomInput()
            put(p,input_name=k)
            pins.append(p)
        custom=node(u.MaterialExpressionCustom,inputs=pins,output_type=u.CustomMaterialOutputType.CMOT_FLOAT3 if size==3 else u.CustomMaterialOutputType.CMOT_FLOAT4,code=code)
        for j,(k,cls) in enumerate(inputs.items()):
            if k=='Cloud':
                source=node(cls,-860,j*160,texture=EA.load_asset(kit+'/T_Port_Cloud'),sampler_type=u.MaterialSamplerType.SAMPLERTYPE_MASKS)
            elif k=='Tile':
                source=node(cls,-860,j*160,texture=EA.load_asset(kit+'/T_Port_Basalt'),sampler_type=u.MaterialSamplerType.SAMPLERTYPE_MASKS)
            else:source=node(cls,-860,j*160) if isinstance(cls,type) else cls
            assert ME.connect_material_expressions(source,'',custom,k)
        return custom
    if name in ('Service','UEC'):
        rig=node(u.MaterialExpressionTextureCoordinate,-1150,620,coordinate_index=1)
        output(shader(port_fx['suspension'],dict(P=u.MaterialExpressionWorldPosition,Origin=u.MaterialExpressionActorPositionWS,T=u.MaterialExpressionTime,Rig=rig)),MP.MP_WORLD_POSITION_OFFSET)
        if name=='UEC':
            patches=EA.load_asset('/Game/Space/Characters/ExoSurveyor/T_JTS_Patches')
            assert patches
            tex=node(u.MaterialExpressionTextureSample,-920,-170,texture=patches)
            output(shader("return lerp(float3(.008,.012,.021),float3(.63,.67,.74),smoothstep(.055,.47,Ink.r));",dict(Ink=tex)),MP.MP_BASE_COLOR)
            output(node(u.MaterialExpressionConstant,y=390,r=.39),MP.MP_ROUGHNESS)
            output(node(u.MaterialExpressionConstant,y=520,r=.16),MP.MP_METALLIC)
        else:
            # One draw call for the moving rig. Reuse the apron paint palette.
            keys=('Frame','Ivory','Glass','Alloy','Silver','Cyan','Paint','Amber','Rubber')
            samples=[surface.get(k,((.25,.26,.27),.33,.15)) for k in keys]
            tex=node(u.MaterialExpressionTextureSample,-920,-160,texture=EA.load_asset(kit+'/T_Port_Surface'),sampler_type=u.MaterialSamplerType.SAMPLERTYPE_MASKS)
            def ramp(values):
                return ''.join(f'if(Rig.x<{i+.5}) return {v};\n' for i,v in enumerate(values[:-1]))+'return '+values[-1]+';'
            output(shader(ramp(['float3'+str(rgb)+('' if k in ('Glass','Rubber') else '*(.18+.92*Grain.r)') for k,(rgb,_,_) in zip(keys,samples)]),dict(Rig=rig,Grain=tex)),MP.MP_BASE_COLOR)
            finish=shader(ramp([f'float3({rough},{metal},0.)' for _,rough,metal in samples]),dict(Rig=rig))
            for pin,r in [(MP.MP_ROUGHNESS,True),(MP.MP_METALLIC,False)]:
                channel=node(u.MaterialExpressionComponentMask,-190,420 if r else 580,r=r,g=not r,b=False,a=False)
                assert ME.connect_material_expressions(finish,'',channel,'')
                output(channel,pin)
            output(shader(port_fx['service_glint'],dict(Rig=rig,N=u.MaterialExpressionPixelNormalWS,T=u.MaterialExpressionTime)),MP.MP_EMISSIVE_COLOR)
    elif name in surface:
        rgb,rough,metal=surface[name]
        if name in ('Stone','Basalt','Weathered','Fissure','ScorchedCoil'):
            coil=name=='ScorchedCoil'
            damaged=name=='Weathered'
            put(mat,tangent_space_normal=False)
            field=shader(coil_field if coil else scuff if damaged else relief,dict(P=u.MaterialExpressionWorldPosition,Origin=u.MaterialExpressionActorPositionWS,V=u.MaterialExpressionCameraVectorWS,Tile=u.MaterialExpressionTextureObject),4)
            normal=node(u.MaterialExpressionComponentMask,-180,330,r=True,g=True,b=True,a=False)
            assert ME.connect_material_expressions(field,'',normal,'')
            output(normal,MP.MP_NORMAL)
            output(shader(coil_color if coil else wear if damaged else f'return float3{rgb}*(.058+1.68*Rock.a*Rock.a*Rock.a);',dict(Rock=field)),MP.MP_BASE_COLOR)
            output(shader(coil_bounce if coil else dust if damaged else fissure if name=='Fissure' else patina,dict(Rock=field,P=u.MaterialExpressionWorldPosition,Origin=u.MaterialExpressionActorPositionWS)),MP.MP_EMISSIVE_COLOR)
            output(node(u.MaterialExpressionConstant,y=220,r=rough),MP.MP_ROUGHNESS)
        elif name in ('Glass','Rubber'):
            output(vec(rgb),MP.MP_BASE_COLOR)
            output(node(u.MaterialExpressionConstant,y=220,r=rough),MP.MP_ROUGHNESS)
        else:
            tex=node(u.MaterialExpressionTextureSample,-930,0,texture=EA.load_asset(kit+'/T_Port_Surface'),sampler_type=u.MaterialSamplerType.SAMPLERTYPE_MASKS)
            def curve(pin,k,c,channel,y):
                mul=node(u.MaterialExpressionMultiply,-490,y,const_b=k)
                add=node(u.MaterialExpressionAdd,-290,y,const_b=c)
                assert ME.connect_material_expressions(tex,pin,mul,'A')
                assert ME.connect_material_expressions(mul,'',add,'A')
                if channel==MP.MP_BASE_COLOR:
                    tint=node(u.MaterialExpressionMultiply,-100,0)
                    assert ME.connect_material_expressions(add,'',tint,'A')
                    assert ME.connect_material_expressions(vec(rgb,-250),'',tint,'B')
                    output(tint,channel)
                else:output(add,channel)
            if name in ('Inox','Ceramic'):
                # Reflection of the cool overhead light and hot horizon in the facing trim.
                finish="""float3 r=reflect(-normalize(V),normalize(N));
float rim=pow(1.-saturate(abs(dot(V,N))),4.);
float3 cold=float3(.032,.081,.132)*smoothstep(-.3,.5,r.z);
float3 warm=float3(.48,.132,.055)*pow(saturate(dot(r,normalize(float3(-.47,.92,.23)))),15.);
float glint=pow(saturate(1.-abs(r.z-.21)),26.);
return (cold+warm+float3(.19,.29,.39)*glint+.09*rim)*"""
                output(shader(finish+('1.;' if name=='Inox' else '.19;'),dict(N=u.MaterialExpressionPixelNormalWS,V=u.MaterialExpressionCameraVectorWS)),MP.MP_EMISSIVE_COLOR)
            rock=name=='Rock'
            curve('B' if rock else 'R',1.12 if rock else .92,.34 if rock else .18,MP.MP_BASE_COLOR,0)
            curve('G',.34,rough-.17,MP.MP_ROUGHNESS,210)
        output(node(u.MaterialExpressionConstant,y=320,r=metal),MP.MP_METALLIC)
        if name in ('City','Rock','Glass'):output(vec(tuple(exposure*c for c in ((3,3.9,8) if name!='Glass' else (.5,2.2,4))),440),MP.MP_EMISSIVE_COLOR)
    else:
        put(mat,two_sided=True,shading_model=u.MaterialShadingModel.MSM_UNLIT)
        if name in ('Ash','Flame','Arc','Smoke','Storm','TrainFire','TrainSmoke','Backdraft'):
            put(mat,two_sided=name!='Ash',blend_mode=u.BlendMode.BLEND_TRANSLUCENT)
            if name=='Backdraft':
                output(shader(port_fx['burst_path'],dict(P=u.MaterialExpressionWorldPosition,Origin=u.MaterialExpressionActorPositionWS,UV=u.MaterialExpressionTextureCoordinate,T=u.MaterialExpressionTime)),MP.MP_WORLD_POSITION_OFFSET)
            if name in ('TrainFire','TrainSmoke'):
                output(shader(rail_plume(name)[0],dict(UV=u.MaterialExpressionTextureCoordinate,T=u.MaterialExpressionTime)),MP.MP_WORLD_POSITION_OFFSET)
            if name=='Arc':
                output(shader(port_fx['discharge_offset'](noise),dict(UV=u.MaterialExpressionTextureCoordinate,T=u.MaterialExpressionTime)),MP.MP_WORLD_POSITION_OFFSET)
            inputs=dict(UV=u.MaterialExpressionTextureCoordinate,T=u.MaterialExpressionTime)
            if name=='Storm':
                inputs=dict(P=u.MaterialExpressionWorldPosition,Origin=u.MaterialExpressionActorPositionWS,V=u.MaterialExpressionCameraVectorWS,T=u.MaterialExpressionTime,Cloud=u.MaterialExpressionTextureObject)
            rgba=shader(ash if name=='Ash' else fx_shaders[name],inputs,4)
            out=node(u.MaterialExpressionComponentMask,-195,0,r=True,g=True,b=True,a=False)
            opacity=node(u.MaterialExpressionComponentMask,-185,180,r=False,g=False,b=False,a=True)
            for channel in (out,opacity):assert ME.connect_material_expressions(rgba,'',channel,'')
            output(opacity,MP.MP_OPACITY)
        elif name in ('Flux','Inductor','Cell'):
            args=dict(P=u.MaterialExpressionWorldPosition,Origin=u.MaterialExpressionActorPositionWS,T=u.MaterialExpressionTime)
            if name=='Cell':args['V']=u.MaterialExpressionCameraVectorWS
            if name=='Flux':
                put(mat,two_sided=False,blend_mode=u.BlendMode.BLEND_ADDITIVE)
                args['V']=u.MaterialExpressionCameraVectorWS
                output(node(u.MaterialExpressionConstant,y=250,r=.94),MP.MP_OPACITY)
            out=shader(fx_shaders[name],args)
        elif name=='Transit':
            out=shader(fx_shaders[name],dict(P=u.MaterialExpressionWorldPosition,T=u.MaterialExpressionTime))
        elif name in ('Facade','ImpactGlass','FracturedGlass'):
            out=shader(fx_shaders[name],dict(UV=u.MaterialExpressionTextureCoordinate,T=u.MaterialExpressionTime,N=u.MaterialExpressionPixelNormalWS,V=u.MaterialExpressionCameraVectorWS))
        elif name=='Express':
            output(shader(express_path,dict(UV=u.MaterialExpressionTextureCoordinate,T=u.MaterialExpressionTime)),MP.MP_WORLD_POSITION_OFFSET)
            out=shader(express_color,dict(UV=u.MaterialExpressionTextureCoordinate))
        elif name=='RoadPool':
            put(mat,two_sided=False,blend_mode=u.BlendMode.BLEND_ADDITIVE)
            output(node(u.MaterialExpressionConstant,y=200,r=.5),MP.MP_OPACITY)
            out=shader(road_pool,dict(UV=u.MaterialExpressionTextureCoordinate,P=u.MaterialExpressionWorldPosition))
        elif name in ('Badlands','Paving','Asphalt'):
            put(mat,two_sided=False)
            out=shader(dict(Badlands=badlands,Paving=paving,Asphalt=asphalt)[name],dict(V=u.MaterialExpressionCameraVectorWS,P=u.MaterialExpressionWorldPosition,Origin=u.MaterialExpressionActorPositionWS))
        elif name in ('Beam','Corona'):
            put(mat,two_sided=False)
            if name=='Corona':
                put(mat,blend_mode=u.BlendMode.BLEND_ADDITIVE)
                output(node(u.MaterialExpressionConstant,y=200,r=.5),MP.MP_OPACITY)
            out=shader(beam if name=='Beam' else corona,dict(UV=u.MaterialExpressionTextureCoordinate,T=u.MaterialExpressionTime,V=u.MaterialExpressionCameraVectorWS,P=u.MaterialExpressionWorldPosition,Origin=u.MaterialExpressionActorPositionWS))
        elif name in ('Ballistic','Shards'):
            args=dict(UV=u.MaterialExpressionTextureCoordinate,P=u.MaterialExpressionWorldPosition,Origin=u.MaterialExpressionActorPositionWS)
            output(shader(spall,dict(args,T=u.MaterialExpressionTime)),MP.MP_WORLD_POSITION_OFFSET)
            out=shader(shell,dict(args,V=u.MaterialExpressionCameraVectorWS))
        elif name=='Sparks':
            args=dict(UV=u.MaterialExpressionTextureCoordinate,T=u.MaterialExpressionTime)
            output(shader(spark_path,args),MP.MP_WORLD_POSITION_OFFSET)
            out=shader(spark_color,args)
        elif name=='Sky':
            put(mat,is_sky=True)
            out=shader(sky,dict(V=u.MaterialExpressionCameraVectorWS,T=u.MaterialExpressionTime))
        elif name in ('Haze','Mist','Bloom'):
            put(mat,two_sided=False,blend_mode=u.BlendMode.BLEND_ADDITIVE)
            intensity='.125' if name=='Bloom' else '1.'
            out=shader(f'return float3{emission[name]}*{intensity}*pow(saturate(dot(N,V)),6.);',dict(N=u.MaterialExpressionPixelNormalWS,V=u.MaterialExpressionCameraVectorWS))
            output(node(u.MaterialExpressionConstant,y=250,r=.45),MP.MP_OPACITY)
        elif name=='Lava':
            out=shader('return float3(5.9,.71,.039)*(1.+.09*sin(T*4.+P.x*.009));',dict(P=u.MaterialExpressionWorldPosition,T=u.MaterialExpressionTime))
        elif name in ('Heat','Flare','Cyan'):
            rgb=emission[name]
            out=shader(f"return float3{rgb}*(.88+.12*sin(T*2.6-P.z*.009)+.06*sin(T*5.9+P.x*.018));",dict(P=u.MaterialExpressionWorldPosition,T=u.MaterialExpressionTime))
        else:out=vec(emission[name])
        output(out,MP.MP_EMISSIVE_COLOR)
    ME.recompile_material(mat)
    assert EA.save_loaded_asset(mat,False)
    return mat
def import_kit():
    import_surface()
    import_surface('T_Port_Basalt')
    import_surface('T_Port_Cloud')
    materials={k:make_mat(k) for k in [*surface,*emission,'Service','UEC','Sky','Beam','Corona','Sparks','Shards','Ballistic','Ash','Express','Badlands','Paving','RoadPool','Asphalt',*fx_shaders]}
    import_meshes(materials)
def reserve_suspension_uv(sm):
    # A reimport can retain the original one-channel FBX's lightmap target.
    # Keep the artist UVs (0 = paint, 1 = suspension) and bake light into 2.
    sub=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
    settings=sub.get_lod_build_settings(sm,0)
    assert sub.get_num_uv_channels(sm,0)>=2
    if prop(settings,'dst_lightmap_index')!=2 or not prop(settings,'generate_lightmap_u_vs'):
        put(settings,src_lightmap_index=0,dst_lightmap_index=2,generate_lightmap_u_vs=True)
        sub.set_lod_build_settings(sm,0,settings)
    put(sm,light_map_coordinate_index=2)
def import_meshes(materials,only=None):
    for p in sorted((root/'SourceArt/FrontEnd/Spaceport').glob('SM_Port_*.fbx')):
        if p.stem[8:] in ('Horizon','Basin','District','Rift'):continue
        if only and p.stem.removeprefix("SM_Port_") not in only:continue
        task=u.AssetImportTask()
        options=u.FbxImportUI()
        put(options,import_as_skeletal=False,import_materials=False,import_textures=False,automated_import_should_detect_type=False,mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH)
        put(options.static_mesh_import_data,combine_meshes=True,auto_generate_collision=False,generate_lightmap_u_vs=False)
        if p.stem[8:] in ("BrokenCoil","Fueling","Pad","Orb","Tanker","Hangar","TornHall","BrokenBay","AirTerminal","SouthHall","BentSpire","FracturedDrum","Wreck","Beacon","Aftershock","Playa","RivenCrust"):
            put(options.static_mesh_import_data,normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
        put(task,filename=str(p),destination_path=kit,destination_name=p.stem,automated=True,replace_existing=True,save=False,options=options,factory=u.FbxFactory())
        AT.import_asset_tasks([task])
        sm=EA.load_asset(kit+'/'+p.stem)
        assert sm,p
        if p.stem[8:] in ('Fueling','Tanker'):reserve_suspension_uv(sm)
        slots=[str(prop(slot,'imported_material_slot_name')) for slot in prop(sm,'static_materials')]
        log(p.stem,slots,sm.get_bounds().box_extent)
        for j,key in enumerate(slots):
            if p.stem=="SM_Port_BrokenCoil" and key in ("Ceramic","Inox"):key="ScorchedCoil"
            if key in materials:sm.set_material(j,materials[key])
            else:raise ValueError((p,key))
        assert EA.save_loaded_asset(sm,False)

# A single datum in metres relative to the landed ship for all three worlds.
P=lambda x,y,z: V(-840+100*x,340+100*y,100*z)
def spawn(cls,label,loc,rot=None):
    a=A.spawn_actor_from_class(cls,loc,rot or R())
    a.set_actor_label('Port_'+label)
    a.set_folder_path('LaunchPort/'+label.split('_')[0])
    return a
def mesh(label,asset,pos,scale=1,yaw=0,mat=None,shadow=True):
    a=spawn(u.StaticMeshActor,label,P(*pos),R(yaw=yaw))
    sm=a.static_mesh_component
    assert asset,label
    sm.set_static_mesh(asset)
    sm.set_collision_profile_name('NoCollision')
    sm.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    sm.set_cast_shadow(shadow)
    if mat:sm.set_material(0,mat)
    a.set_actor_scale3d(V(*(scale if isinstance(scale,tuple) else (scale,)*3)))
    return a
def material(k):return EA.load_asset(kit+'/M_Port_'+k)
def prop_mesh(k,pos,scale=1,yaw=0,suffix=''):
    source={'Gate':'BrokenCoil','Hangar':'TornHall','Breach':'BrokenBay','Pavilion':'FracturedDrum','Pavilion_South':'FracturedDrum',
            'Terminal':'AirTerminal','Terminal_South':'SouthHall','Spire_South':'BentSpire',
            'LaunchDistrict':'Aftershock','Highlands':'Playa','Scarps':'RivenCrust'}.get(k+suffix,k)
    actor=mesh(k+suffix,EA.load_asset(kit+'/SM_Port_'+source),pos,scale,yaw,shadow=k not in ('LaunchDistrict','Highlands','Scarps','Apron','SecurityRail'))
    if source in ('TornHall','BrokenBay','FracturedDrum','AirTerminal','SouthHall','BentSpire','Aftershock'):
        sm=actor.static_mesh_component
        slot=sm.get_material_index('Facade')
        assert slot>=0,source
        sm.set_material(slot,material('FracturedGlass'))
    return actor
def glow(k,pos,r,suffix):
    return mesh('FX_'+suffix,EA.load_asset('/Engine/BasicShapes/Sphere'),pos,tuple(v*2 for v in r),mat=material(k),shadow=False)
def solid(label,pos,dims,yaw=0,visible=False):
    a=mesh('Foundation_'+label,EA.load_asset('/Engine/BasicShapes/Cube'),pos,dims,yaw,material('Frame'),False)
    c=a.static_mesh_component
    c.set_collision_profile_name('BlockAll')
    c.set_collision_enabled(u.CollisionEnabled.QUERY_AND_PHYSICS)
    if not visible:
        a.set_actor_hidden_in_game(True)
        c.set_visibility(False)
    return a
def light(name,pos,r,flux,rgb):
    a=spawn(u.PointLight,'Lights_'+name,P(*pos))
    c=a.light_component
    put(c,mobility=u.ComponentMobility.MOVABLE,attenuation_radius=r*100,source_radius=85,cast_shadows=False,intensity=flux*exposure)
    c.set_light_color(color(*rgb,1))
def lighting(playable):
    sun=spawn(u.DirectionalLight,'Lights_Sun',P(0,0,25),R(pitch=-30,yaw=-34))
    put(sun.light_component,mobility=u.ComponentMobility.MOVABLE,intensity=290*exposure,light_source_angle=4,atmosphere_sun_light=False)
    sun.light_component.set_light_color(color(1,.54,.445,1))
    sky=spawn(u.SkyLight,'Lights_Sky',P(0,0,15))
    put(sky.light_component,mobility=u.ComponentMobility.MOVABLE,intensity=1.1,lower_hemisphere_is_black=False)
    post=spawn(u.PostProcessVolume,'Lights_Grade',P(0,0,1))
    put(post,unbound=True)
    settings=prop(post,'settings')
    for k,v in dict(auto_exposure_method=u.AutoExposureMethod.AEM_MANUAL,auto_exposure_bias=0,
                    auto_exposure_apply_physical_camera_exposure=False,motion_blur_amount=0,bloom_intensity=.52,
                    bloom_threshold=.8,vignette_intensity=.28).items():
        put(settings,**{'override_'+k:True,k:v})
    put(post,settings=settings)
    light('Key',(4,-22,5.8),16,20500,(.61,.79,1))
    light('Bow',(4,-10,7),22,32000,(.51,.69,1))
    light('Rim',(-10,2,7),24,52000,(1,.21,.125))
    light('Gate',(30,34.6,5.4) if playable else (17,22,5.4),28,93000,(.08,.62,1))
    light('Fault',strike_point((15,-61,25)),71*strike_scale,620000*strike_scale**2,(1,.165,.037))
    light('Fill',(-6,-19,4.7),13,12800,(1,.62,.48))
    light('Rupture',(-9.11,55,15),13,112000,(1,.095,.008))
    light('Roof',(-45,7,9) if playable else (-23,13,9),9,65000,(1,.155,.018))
def roof_burst():
    # Six localized blasts are modelled relative to the centre of the apron.
    burst=mesh('RoofBurst',EA.load_asset(kit+'/SM_Port_Backdraft'),(0,0,0),shadow=False)
    put(burst.static_mesh_component,bounds_scale=2.4)
    return burst
def set_scene(playable):
    mesh('Sky',EA.load_asset(dest+'/Models/SM_FE_Moon'),(0,0,0),20000,mat=material('Sky'),shadow=False)
    prop_mesh('LaunchDistrict',(0,0,0))
    prop_mesh('Apron',(0,0,0))
    prop_mesh('Highlands',(0,0,-.22))
    # The lobby owns the departure shot. Only the destination map opens the apron.
    gx,gy,yaw=(30,43.5,0) if playable else (18.37,30.9,-14)
    prop_mesh('Gate',(gx,gy,0),(.89,.955,.913),yaw)
    glow('Mist',(gx,gy,12.4),(3.43,3.43,10.1),'Guide')
    prop_mesh('Terminal',(155.4,119,0),(1.22,1.22,.84),-9)
    prop_mesh('Wreck',(-7.36,60,0),.695)
    prop_mesh('Pavilion',(8.6,44,0),.84)
    prop_mesh('Orb',(8.6,44,6.21),1.49,suffix='_Roof')
    if playable:
        prop_mesh('Hangar',(53,8,0))
        prop_mesh('Breach',(-53,8,0))
        prop_mesh('SecurityRail',(0,0,0))
    else:
        prop_mesh('Hangar',(34,5,0),1,-14)
        prop_mesh('Breach',(-34,14,0),1,23)
        roof_burst()
    prop_mesh('Terminal',(-69,-71,0),.97,29,'_South')
    prop_mesh('Spire',(30,-77,0),.93,suffix='_South')
    prop_mesh('Pavilion',(0,-47,0),1,180,'_South')
    pump=(-7.45,-13.25,0) if playable else (-9.6,-11.6,0)
    mesh('Tanker',EA.load_asset(kit+('/SM_Port_Tanker' if playable else '/SM_Port_Fueling')),pump,.70,156)
    prop_mesh('Orb',(7.6,-12.6,0),.78)
    glow('Mist',(7.6,-12.6,1.30),(.60,.60,.60),'Orb')
    for j,(x,y) in enumerate([(12,-13),(-21,6),(21,6),(-17,-16),(17,-16)]):
        prop_mesh('Beacon',(x,y,0),.94,0,'_'+str(j))
    k=strike_scale
    # Keep the laser and ash at full scale; the ejecta bed rises only slightly above grade.
    beds=prop_mesh('Scarps',(*strike_pos[:2],-5.8),(k,k,.94)).static_mesh_component
    beds.set_material(beds.get_material_index('Lava'),material('Fissure'))
    prop_mesh('Strike',strike_pos,k).static_mesh_component.set_cast_shadow(False)
    debris=prop_mesh('Ejecta',strike_pos,k).static_mesh_component
    debris.set_material(debris.get_material_index('Shards'),material('Ballistic'))
    debris.set_cast_shadow(False)
    put(debris,bounds_scale=60)
    for m,offset,r,label in [('Haze',(0,0,49),(76,76,122),'Column'),
                              ('Bloom',(10,-53,14),(66,27,17),'Embers'),
                              ('Haze',(0,0,53),(81,81,10),'Crown')]:
        glow(m,strike_point(offset),tuple(k*v for v in r),label)
    for j in range(16):
        v=j*4-30
        for s in (-1,1):
            prop_mesh('Barrier',(v,32*s,0),1,0,'_Y%d_%d'%(j,s))
            if abs(v)>12:prop_mesh('Barrier',(32*s,v,0),1,90,'_X%d_%d'%(j,s))
    lighting(playable)
def arrange():
    assert not E.get_game_world()
    assert not u.EditorLoadingAndSavingUtils.get_dirty_map_packages()
    # Keep the assembled craft as the only interactive ship. Front-end worlds get visual components only.
    assert L.load_level(maps[2])
    ship=next(a for a in A.get_all_level_actors() if isinstance(a,u.JTSSpacecraftActor))
    ship.set_actor_location_and_rotation(P(0,0,1.92),R(yaw=-55),False,False)
    visuals=[]
    for c in ship.get_components_by_class(u.StaticMeshComponent):
        if c.static_mesh and c.is_visible() and not prop(c,'hidden_in_game') and not c.get_name().startswith(('Col','Plume_')):
            visuals.append((c.get_name(),c.static_mesh.get_path_name(),c.get_world_transform(),[m.get_path_name() if m else '' for m in c.get_materials()]))
    assert visuals
    log('ship',[(n,m.split('/')[-1]) for n,m,_,_ in visuals])
    # The lens starts in front of the row and retreats through the gap
    # between the last two slots. Keep the playable spawn line independent.
    lanes=(3.45,1.15,-1.15,-3.45)
    crew_y=-23.9
    pads=[P(x,crew_y,.004) for x in lanes]
    home=(P(-2.55,-22.4,1.22),R(yaw=90,pitch=20.4))
    home_fov=95
    cam=P(0,crew_y-7.48,1.11)
    facing=R(yaw=90,pitch=-1.25)
    for i in (2,1,0):
        if i!=2:assert L.load_level(maps[i])
        actors=list(A.get_all_level_actors())
        for a in actors:
            label=a.get_actor_label()
            if label.startswith('Port_') or (i!=2 and label.startswith('FE_') and not isinstance(a,(u.JTSEntryPresentationStage,u.JTSPreLaunchLobbyStage,u.AmbientSound))) or (i==2 and label in ['DirectionalLight','SkyAtmosphere','SkyLight','ExponentialHeightFog','VolumetricCloud','SM_SkySphere']):
                assert A.destroy_actor(a),label
        set_scene(i==2)
        actors=A.get_all_level_actors()
        if i==2:
            floor=next(a for a in actors if a.get_actor_label()=='Floor')
            floor.set_actor_location(P(0,0,-.01),False,False)
            floor.static_mesh_component.set_material(0,material('Frame'))
            starts=[a for a in actors if isinstance(a,u.PlayerStart)]
            for j,x in enumerate(lanes):
                v=P(x,-17.5,.004)
                a=starts[j] if j<len(starts) else spawn(u.PlayerStart,'Spawn_'+str(j),v+V(0,0,100))
                a.set_actor_location_and_rotation(v+V(0,0,100),R(yaw=90),False,False)
            # The continuous wall overlaps at all four corners. Lower edge below
            # the deck, top well above the 4 m gate plinth plus jump clearance.
            for s in (-1,1):
                solid('X'+str(s),(s*31.95,0,7.5),(.52,64.8,17))
                solid('Y'+str(s),(0,s*31.95,7.5),(64.8,.52,17))
            solid('Hangar',(53,8,3.9),(21.3,12.3,7.8))
            solid('East',(-53,8,3.9),(21.3,12.3,7.8))
            solid('Gate',(30,43.5,2),(19,10,4))
            solid('GateBase',(30,43.5,2),(14,17,4))
            solid('Tanker',(-7.45,-13.25,.99),(4.62,1.84,1.98),156)
            solid('Orb',(7.6,-12.6,.8),(1.13,1.13,1.6))
            # Keep random placement on the open apron. Crew and ship exclusions remain server-owned.
            area=next(a for a in actors if isinstance(a,u.JTSResourceSpawnArea))
            area.set_actor_location(P(0,-3,0),False,False)
            area.set_actor_scale3d(V(1.44,1.4,1))
            put(area,ground_trace_start_height=10)
        else:
            # Selection lights exist only on the two presentation maps.
            for j,v in enumerate(pads):
                a=prop_mesh('Pad',(0,0,0),suffix='_'+str(j))
                a.set_actor_location(v,False,False)
                c=a.static_mesh_component
                slot=c.get_material_index('PadLight')
                assert slot>=0
                c.set_material(slot,material(['Amber','PadLight','Gold','Green'][j]))
            for n,asset,t,mats in visuals:
                a=mesh('Ship_'+n,EA.load_asset(asset),(0,0,0))
                a.set_actor_transform(t,False,True)
                c=a.static_mesh_component
                for idx,m in enumerate(mats):
                    if m and m.startswith('/Game/') and EA.does_asset_exist(m):c.set_material(idx,EA.load_asset(m))
        if i==1:
            stage=next(a for a in actors if isinstance(a,u.JTSPreLaunchLobbyStage))
            pawn=u.get_default_object(u.load_class(None,dest+'/Blueprints/BP_FE_LobbyAstronaut.BP_FE_LobbyAstronaut_C'))
            lift=9.5-pawn.mesh.get_relative_transform().translation.z
            view=spawn(u.CameraActor,'Departure',P(0,crew_y-4,1.8),R(yaw=90,pitch=0))
            put(view.camera_component,constrain_aspect_ratio=False,field_of_view=90)
            put(stage,presentation_offsets=[v+V(0,0,lift) for v in pads],presentation_rotation=R(yaw=-90),departure_view=view)
            c=prop(stage,'lobby_camera')
            c.set_relative_transform(u.Transform(location=cam,rotation=facing),False,False)
            c.set_field_of_view(76)
            # An inactive camera on the stage is the start of the lobby dolly.
            arrival,=stage.get_components_by_tag(u.CameraComponent,'Arrival')
            put(arrival,auto_activate=False,constrain_aspect_ratio=False)
            arrival.set_world_transform(u.Transform(location=home[0],rotation=home[1]),False,False)
            arrival.set_field_of_view(home_fov)
        if i==0:
            stage=next(a for a in actors if isinstance(a,u.JTSEntryPresentationStage))
            stage.set_actor_transform(u.Transform(),False,True)
            preview=prop(stage,'preview_mesh')
            foot=pads[2]+V(0,0,9.5)
            preview.set_relative_location(foot,False,False)
            preview.set_relative_rotation(R(yaw=194),False,False)
            preview.set_visibility(False,True)
            views={}
            for key,loc,rot,fov in [('Home',*home,home_fov),('Full',foot+V(125,-570,135),R(yaw=90,pitch=-3.6),50),('Head',foot+V(88,-264,180),R(yaw=98,pitch=-3),35)]:
                v=u.JTSMenuCameraView()
                put(v,transform=u.Transform(location=loc,rotation=rot),fov=fov)
                views[key]=v
            put(stage,views=views)
            stage.show_view('Home')
        E.set_level_viewport_camera_info(*(home if i==0 else (cam,facing)))
        assert L.save_current_level()
        log('SAVED',maps[i],len(A.get_all_level_actors()))
