"""HLSL fragments shared by the port's emissive glass, power rails and ruptured structures."""
def effects(noise):
    # UV tiles carry individual start phases without per-actor dynamic instances.
    pre=noise+"""
float seed=floor(UV.x*.5);
float x=2.*(UV.x-2.*seed)-1., y=UV.y;
float t=T+seed*12.39;
"""
    discharge="""float clockTime=T*(.81+.049*id)+id*3.814;
float cycle=floor(clockTime);
float phase=frac(clockTime);
float a=nf.h(float2(cycle,id));
float b=nf.h(float2(id,cycle+37.));
float age=phase-(.035+.32*a);
float time2=age-(.085+.067*b);
float onset=step(0.,age)*exp(-max(0.,age)*39.);
float flash=onset+step(0.,time2)*exp(-max(0.,time2)*26.)*step(.23,a);
float activity=step(.08,b);
float current=activity*(flash+.67*step(0.,age)*step(age,.043+ .036*b));
"""
    shaders={
    'Flame':pre+"""
float2 p=float2(x*2.4+seed*4.,y*3.-t*3.6);
float f=nf.fb(p+nf.n(p*1.2+t*.25)*1.23);
float base=1.-smoothstep(0.,.44,y);
float heat=1.-abs(x+(f-.45)*.52)*(1.21+y)-y*1.29+(f-.54)*1.45;
float a=smoothstep(.035,.24,heat)*smoothstep(0.,.074,y)*(1.-smoothstep(.78,1.,y));
float3 flame=lerp(float3(2.6,.063,.007),float3(12.,2.,.08),smoothstep(.27,.74,heat));
flame+=float3(12.,8.,1.5)*smoothstep(.71,1.12,heat)*base;
return float4(flame,a*(1.-smoothstep(.75,1.,abs(x))));
""",
    'Smoke':pre+"""
float2 p=float2(x*2.65+seed*8.,y*4.-t*.61);
float f=nf.fb(p+1.65*nf.fb(p*.67+t*.09));
float edge=abs(x+.33*(f-.53))+.41*(1.-y);
float a=smoothstep(.06,.67,.45+1.4*f-edge)*smoothstep(0.,.18,y)*(1.-smoothstep(.51,1.,y));
float3 c=lerp(float3(.009,.004,.016),float3(.117,.064,.089),smoothstep(.33,.75,f));
c+=float3(1.47,.115,.012)*exp(-y*6.)*(f+.46);
return float4(c,.95*a);
""",
    'Arc':noise+"""
float id=floor(UV.x/32.);
float k=floor(UV.x)-32.*id;
"""+discharge+"""if(k<2.){
    float on=k<.5?current:flash*activity*.43;
    return float4(float3(5.,14.,32.),saturate(on));
}
if(k<3.){
    float2 p=float2((frac(UV.x)-.5)/.438,UV.y*2.-1.);
    float glow=exp(-dot(p,p)*8.);
    return float4(float3(.79,2.25,6.)+glow*glow*float3(11.,13.,14.),saturate(current*glow));
}
float delay=nf.h(float2(k,cycle))*.058;
float travel=(age-delay)*(2.31+2.*nf.h(float2(k,id)));
float head=UV.y-travel;
float live=step(0.,travel)*step(.24,nf.h(float2(cycle+83.,k)))*(1.-smoothstep(.33,.95,travel));
float streak=1.-smoothstep(.021,.11,abs(head));
return float4(lerp(float3(21.,15.,7.),float3(8.,.98,.08),saturate(travel*1.43)),live*streak*activity);
""",
    'Inductor':"""
float3 p=(P-Origin)*.01;
float wave=.5+.5*cos(p.z*.72-T*1.58);
float sweep=pow(.5+.5*cos(atan2(p.y,p.x)*3.-2.1*T),12.);
return float3(.062,.69,1.47)+float3(.23,.92,1.68)*(.49*wave+.68*sweep);
""",
    'Cell':noise+"""
// A solid luminous dielectric. Retain a darker facing surface, polished
// edges and the shadows of the two end fittings instead of a white ray.
float3 p=(P-Origin)*.01;
float2 normal=normalize(p.xy);
float face=abs(dot(normalize(V.xy),normal));
float rim=pow(saturate(1.-face),1.34);
float angle=atan2(normal.y,normal.x);
float rib=pow(.5+.5*cos(12.*angle),13.);
float h=saturate((p.z-5.06)/14.91);
float cuff=smoothstep(0.,.105,min(h,1.-h));
float energy=.5+.5*cos(T*1.64-h*5.+normal.x*1.2);
float eddy=nf.n(float2(normal.y*3.1+p.z*.21,p.z*.38-.31*T));
float3 glass=lerp(float3(.011,.138,.45),float3(.023,.69,1.39),.48*eddy+.52*energy);
float3 inset=float3(.16,.74,1.2)*(.63*rim+.31*rib);
return (glass+inset)*(.24+.76*cuff)+float3(.014,.038,.082);
""",
    'Flux':noise+"""
float3 p=(P-Origin)*.01;
float2 axis=normalize(p.xy);
float face=saturate(dot(axis,V.xy));
float angle=atan2(axis.y,axis.x);
float energy=pow(.5+.5*cos(2.*angle+.84*p.z-2.18*T),4.);
float contact=smoothstep(4.9,6.6,p.z)*(1.-smoothstep(18.6,20.28,p.z));
return float3(.017,.26,.62)*face*contact*(.2+.8*energy);
""",
    'Storm':"""
// R and A contain adjacent density slices with a wrapped one-pixel gutter.
struct StormField {
    float sampleCloud(Texture2D atlas, SamplerState samp, float3 p) {
        float3 q=frac(p)*62.;
        float z=floor(q.z);
        float2 tile=float2(z-8.*floor(z*.125),floor(z*.125));
        float2 uv=(tile*64.+q.xy+1.5)/512.;
        float2 pair=Texture2DSampleLevel(atlas,samp,uv,0).ra;
        return lerp(pair.x,pair.y,frac(q.z));
    }
};
StormField field;
float3 start=(P-Origin)*PORT_TO_LOCAL;
float3 dir=-normalize(V);
float slope=smoothstep(.34,.61,dir.z);
if(slope<.001) return float4(0,0,0,0);
// A cool low shelf and a high hot bank torn up and back around the beam.
// March vertically spaced planes, with distances measured along the ray.
float dz=3.75;
float ds=dz/max(dir.z,.32);
float3 advance=dir*ds;
float jitter=frac(52.982*frac(dot(floor(Parameters.SvPosition.xy),float2(.06711056,.00583715))));
float3 p=start+advance*(.37+.26*jitter);
float trans=1.;
float3 radiance=0.;
// Closest point on this finite ray segment, independent of the step jitter.
float endStep=clamp(-dot(start.xy,advance.xy)/max(dot(advance.xy,advance.xy),.0001),0.,40.);
float minRadius=length(start.xy+endStep*advance.xy);
if(minRadius>=382.)return float4(0,0,0,0);
float2 wind=float2(.96,-.62)*T;
[loop] for(int i=0;i<40;i++,p+=advance) {
    float r=length(p.xy);
    if(r<49.9 || trans<.012)break;
    if(r>382.) {
        if(dot(p.xy,dir.xy)>0.)break;
        continue;
    }
    float2 axis=p.xy/max(r,1.);
    float2 tangent=float2(-axis.y,axis.x);
    float h=p.z-215.;
    float bend=.0037*(r-80.)+.001*h+.012*T;
    float sn,cs;sincos(bend,sn,cs);
    float2 flow=cs*p.xy+sn*tangent*r;
    float scallop=9.*sin(3.*axis.y+axis.x*4.)+6.*axis.x;
    float wall=69.+max(0.,257.-p.z)*.55+scallop;
    float profile=(r-wall)*.015;
    float bank=min(.19,profile)-.45*pow(abs((h-29.)/47.),2.);
    float lower=min(.13,(r-158.-scallop*2.)*.011)-.50*pow(abs((h+24.)/34.),2.);
    float cover=max(bank,lower);
    if(cover<=-.51)continue;
    float3 cell=float3(flow-wind,p.z*1.25+.48*T)/230.;
    float base=field.sampleCloud(Cloud,CloudSampler,cell);
    float3 curl=cell.zxy*3.82+float3(2.3,4.8,.019*T)+.37*base;
    float grit=field.sampleCloud(Cloud,CloudSampler,curl);
    float fluff=field.sampleCloud(Cloud,CloudSampler,curl.yzx*3.09+float3(0,.026*T,0)+.25*grit);
    float textureMass=base*.69+grit*.23+fluff*.08;
    float density=smoothstep(.49,.636,textureMass+cover);
    float envelope=smoothstep(148.,164.,p.z)*(1.-smoothstep(272.,298.,p.z))*(1.-smoothstep(248.,376.,r));
    float tau=density*envelope*.157*ds;
    if(tau<.001)continue;
    // Probe towards the central emitter. Thick folds cast warm shadows
    // over their neighbours while thin strands transmit the hot centre.
    float3 lightDir=normalize(float3(-axis,.46-h*.004));
    float3 L=lightDir/230.;
    L.xy=cs*L.xy+sn*float2(-L.y,L.x);
    float nearD=field.sampleCloud(Cloud,CloudSampler,cell+L*6.);
    float midD=field.sampleCloud(Cloud,CloudSampler,cell+L*18.);
    float farD=field.sampleCloud(Cloud,CloudSampler,cell+L*45.);
    float shade=.72*smoothstep(.39,.62,nearD+min(.17,cover-.04))
               +1.49*smoothstep(.39,.62,midD+min(.17,cover-.14))
               +2.56*smoothstep(.39,.62,farD+min(.17,profile-.49));
    float edge=saturate(.41+3.5*(base-nearD)+1.2*(textureMass-grit)+.64*(grit-fluff));
    float heat=exp(-max(0.,r-61.)*.016);
    float3 sky=lerp(float3(.024,.014,.035),float3(.071,.049,.084),1.-density);
    float3 direct=float3(7.2,1.91,.50)*exp(-shade*float3(1.2,1.52,1.93))*(.16+1.32*edge);
    float3 bounce=float3(1.16,.153,.058)*(.26+.84*textureMass)*exp(-.52*shade);
    float3 energy=sky+heat*(direct+bounce+float3(1.41,.31,.051)*heat*heat);
    float opacity=1.-exp(-tau);
    radiance+=trans*opacity*energy;
    trans*=1.-opacity;
}
// High-altitude haze closes the view past the foreground banks.
float cap=1.-smoothstep(207.,336.,length(start.xy+advance.xy*35.));
// Let the uninterrupted white core show through up to its intersection
// with the cloud deck. Only attenuate rays that go past the cylinder.
cap*=smoothstep(43.,50.,minRadius);
float hot=exp(-max(0.,minRadius-50.)*.030);
float3 haze=lerp(float3(.088,.028,.055),float3(6.8,2.11,.50),hot*hot);
radiance+=trans*cap*haze;
trans*=1.-cap;
if(trans<.017)trans=0.;
float a=1.-trans;
return float4(radiance/max(.001,a),a*slope);
""",
    'Transit':"""
float s=frac(T*.32-(P.z+P.x*.34)*.00059);
float glow=exp(-10.*s)+.5*exp(-80.*s);
return float3(.13,1.02,1.93)+float3(2.4,6.1,7.9)*glow;
""",
    'Facade':noise+"""
// One UV unit per mullion bay. Shoot through the pane to the interior planes.
float3 n=normalize(float3(N.xy,.0001));
float3 view=normalize(V);
float2 oblique=float2(dot(view,float3(-n.y,n.x,0)),view.z)/max(.32,dot(n,view));
bool burnt=UV.y>1.5;
float y=saturate(UV.y-(burnt?2.:0.));
float2 pane=float2(UV.x,y);
float2 dir=-oblique*float2(.65,.84);
float wallDist=min(.8,max(0.,((dir.y>0.?1.:0.)-y)/(dir.y+.00001)));
float2 wall=pane+dir*wallDist;
float bay=floor(wall.x*.25);
float lit=nf.h(float2(bay,17.8));
float3 light=lerp(float3(.21,.54,.75),float3(.94,.58,.28),smoothstep(.68,.96,lit));
float inside=lerp(.17,.8,smoothstep(.1,.78,lit));
float ceiling=step(.999,wall.y);
float2 lines=abs(frac(float2(wall.x*2.,wallDist*3.))-.5);
float3 room=light*inside*(.1+.29*wall.y);
room*=.36+.64*smoothstep(.01,.06,abs(frac(wall.x)-.5));
room+=ceiling*light*(.22+.93*(1.-smoothstep(.04,.13,lines.y)));
room+=(1.-smoothstep(.011,.036,abs(wall.y-.74)))*light*inside*1.9;
float2 mid=pane+dir*.37;
float railing=1.-smoothstep(.014,.045,abs(mid.y-.235));
float pillar=1.-smoothstep(.028,.064,abs(frac(mid.x*.5)-.5));
float equipment=1.-smoothstep(.0,.043,mid.y-.13-.21*nf.h(float2(floor(mid.x*4.),27.)));
room*=1.-.86*max(max(railing,pillar),equipment);
float screens=step(.68,nf.h(float2(floor(mid.x*5.),32.)));
room+=float3(.035,.44,.72)*screens*(1.-smoothstep(.012,.032,abs(mid.y-.296)))*step(.23,frac(mid.x*5.));
room+=light*inside*step(.56,frac(mid.x*.5))*(1.-smoothstep(.012,.03,abs(mid.y-.92)));
float3 reflected=reflect(-view,normalize(N));
float facing=saturate(dot(n,view));
float angle=atan2(reflected.x,reflected.y);
float warm=exp(-5.*abs(angle+.37));
float sky=pow(saturate(.63+reflected.z),2.);
float3 coat=lerp(float3(.018,.067,.136),float3(.125,.32,.52),sky);
coat+=warm*float3(1.6,.36,.135)+float3(.134,.42,.5)*pow(saturate(1.-abs(reflected.x-.63)),21.);
float3 col=room*.63+coat*(.4+pow(1.-facing,2.)*1.5);
col+=float3(.043,.098,.13)*smoothstep(.52,.98,y);
float edge=min(y,1.-y);
col*=.43+.57*smoothstep(.0,.22,edge);
float bar=abs(frac(UV.x+.5)-.5);
float aa=clamp(fwidth(UV.x)*.63,.007,.125);
float frame=1.-smoothstep(.018,.018+aa,bar);
float bevel=1.-smoothstep(.005,.009+aa,abs(bar-.035));
col=lerp(col,float3(.011,.02,.045),frame);
col+=float3(.09,.148,.21)*bevel;
col+=float3(.16,.39,.61)*(1.-smoothstep(.006,.026,abs(y-.105)))*(1.-frame);
if(burnt){
    float id=5.;
"""+discharge+"""
    float2 hit=pane-float2(0.,.39);
    float d=length(hit);
    float grain=nf.n(17.*pane)+.46*nf.n(49.*pane);
    float soot=1.-smoothstep(.13,1.64,abs(hit.x)+.35*(1.-y)+.7*(grain-.7));
    float crack=pow(saturate(1.-abs(sin(atan2(hit.y,hit.x)*6.+d*3.+.39*grain))),6.);
    col=lerp(col,float3(.016,.009,.014)*grain,soot);
    col+=soot*(.04+crack*.21)*float3(.68,.57,.45);
    col+=float3(.12,.55,1.85)*current*exp(-3.2*d)*(1.+grain+crack);
    col+=float3(.47,.067,.004)*pow(y,5.)*soot;
}
return col;
"""}
    cracks="""// Shear stress runs from the frame. No radial impact decals.
float win=floor(UV.x);
float nick=nf.h(float2(win,5.72));
float2 st=float2(frac(UV.x),y);
st.x=lerp(st.x,1.-st.x,step(.5,nick));
float grit=nf.n(53.*st+nick*17.);
float chip=.15*nf.n(st*7.+nick)+.036*grit;
float seam=st.y-.84*st.x-.42*nick+chip;
float split=min(abs(seam),abs(st.y+.45*st.x-.64+chip)+.14*max(seam,0.));
float stress=(1.-frame)*step(.73,nick)*(1.-smoothstep(.04,.085,aa));
float craze=1.-smoothstep(.0009,.0026+aa*.46,split);
col*=1.-stress*(.38*step(seam,0.)+.25*grit);
col+=float3(.52,.83,.93)*craze*stress;
"""
    shaders['FracturedGlass']=shaders['Facade'].replace('if(burnt){',cracks+'if(burnt){')
    return shaders

def discharge_offset(noise):
    return noise+"""
float id=floor(UV.x/32.);
float strand=floor(UV.x)-32.*id;
if(strand>=2.)return float3(0,0,0);
float t=UV.y;
float frame=floor(T*31.)+strand*117.;
float2 noise2=float2(nf.h(float2(t,frame)),nf.h(float2(t,frame+8.1)))-.5;
return float3(noise2.x,noise2.y,.28*noise2.x)*sin(t*3.14159265)*(id>4.?29.:54.);
"""

# A shared clock drives the local flash, pressure wave and the tug's
# reaction. Six uneven beats leave quiet time between pairs of blasts.
burst_clock="""
float phase=fmod(T+47.,50.);
float site=phase>=41. ? 5. : phase>=35.5 ? 4. : phase>=25. ? 3. : phase>=14. ? 2. : phase>=8. ? 1. : 0.;
float age=phase-(site==5. ? 41. : site==4. ? 35.5 : site==3. ? 25. : site==2. ? 14. : site==1. ? 8. : 0.);
float sideSign=(site==1. || site==3. || site==4.) ? 1. : -1.;
float strength=site==4. ? .76 : site==1. ? .93 : site==2. ? 1.06 : 1.;
"""
suspension=burst_clock+"""
if(Rig.y<.001) return 0.;
float t=age-(site==2. ? .065 : sideSign>0. ? .136 : .095);
float3 off=P-Origin-float3(-36.,240.,0.);
float3 X=float3(-.913545,.406737,0.);
float3 Y=float3(-.406737,-.913545,0.);
float3 Z=float3(0,0,1);
float fore=dot(off,X), side=dot(off,Y);
// Continuous servo corrections. Keep the contact patch and ship end fixed.
// The slow envelope varies their amplitude without a calm idle interval.
float stress=.86+.18*sin(T*3.71)+.10*sin(T*9.16);
float fast=sin(39.3*T+.54*sin(4.7*T));
float crossShake=sin(52.8*T+.41*sin(6.13*T));
float quiver=(.70*fast+.35*crossShake+.21*sin(T*25.61))*stress;
float twist=(.71*sin(T*35.2)+.44*cos(T*47.23))*stress;
float tractor=1.-smoothstep(-139.,-46.,fore);
float dt=max(t,0.);
float slam=strength*smoothstep(0.,.046,dt)*exp(-dt*3.32)*(1.-smoothstep(1.3,1.58,dt));
float rattle=sin(41.*dt)*slam;
float kick=sin(27.*dt)*slam;
float heave=kick*13.6+rattle*5.6;
float pitch=kick*.067;
float roll=sideSign*rattle*.109;
float3 bounce=Y*(roll*(off.z-39.))+X*(pitch*(off.z-39.));
bounce.z=heave-fore*pitch-side*roll;
float3 delta=saturate(Rig.y)*(bounce*lerp(.102,1.,tractor)
            +tractor*(Y*.77*twist+Z*.83*quiver));
if(Rig.y<1.5) return delta;

// Flinch, recoil twice on the dampers, then keep watching the danger
// until the pressure reading pulls the instrument back to the coupling.
float tuck=smoothstep(.052,.157,dt)*(1.-smoothstep(.53,1.09,dt));
float watch=smoothstep(.51,.716,dt)*(1.-smoothstep(1.37,1.625,dt));
float startle=smoothstep(.0,.043,dt)*(1.-smoothstep(.043,.125,dt));
float guard=1.-smoothstep(1.72,2.55,dt);
float checkTime=fmod(T+1.1,4.73);
float check=smoothstep(.12,.222,checkTime)*(1.-smoothstep(.49,.685,checkTime))*(1.-guard);
float turn=sideSign*(.59*watch-.238*kick)+.048*twist-.17*check;
float nod=-.13+.038*quiver+.23*startle-.108*tuck+.224*watch+.15*check+.156*rattle;
float tilt=.042*twist+sideSign*(.2*kick+.085*rattle);
float slide=clamp(2.96*quiver+10.*startle-31.*tuck+10.8*kick+7.8*rattle,-34.,14.);
float3 p=float3(fore+217.,side,off.z-240.8);
float3 q=p;
// The keyed mast follows the vertical stroke only. The antenna has
// a delayed tip response. The tracking optic stays inside its bezel.
if(Rig.y<4.5) {
    if(Rig.y>3.5) {
        float lag=max(0.,dt-.068);
        float lash=sin(lag*33.)*exp(-lag*3.28)*strength;
        q.x+=max(0.,q.z-54.)*(.084*fast+.552*lash);
    } else if(Rig.y>2.5) {
        q.y+=3.3*watch*sideSign+.78*twist;
        q.z+=3.1*check-1.8*tuck;
    }
    float sn,cs;
    sincos(tilt,sn,cs);
    q.yz=float2(cs*q.y-sn*q.z,sn*q.y+cs*q.z);
    sincos(nod,sn,cs);
    q.xz=float2(cs*q.x+sn*q.z,-sn*q.x+cs*q.z);
    sincos(turn,sn,cs);
    q.xy=float2(cs*q.x-sn*q.y,sn*q.x+cs*q.y);
}
return delta+X*(q.x-p.x)+Y*(q.y-p.y)+Z*(q.z-p.z+slide);
"""
service_glint=burst_clock+"""
float lamp=round(Rig.x);
float3 light=lamp==5. ? float3(.66,5.4,7.8) : lamp==7. ? float3(6.1,2.13,.2) :
             lamp==2. ? float3(.006,.029,.053) : 0.;
float cone=saturate(dot(N,normalize(float3(sideSign,.72,.49)))+.24);
float flash=exp(-age*7.)+.34*exp(-abs(age-.22)*9.);
return light+strength*flash*cone*float3(3.25,.94,.16);
"""
# UV0 identifies the site and the layer. Collapse inactive sites in
# the vertex stage instead of shading transparent quads over the whole screen.
burst_tile=burst_clock+"""
float tile=floor(UV.x*.5+.001);
float id=tile-site*64.;
float2 q=float2(UV.x-tile*2.,UV.y);
bool ground=site==1. || site==2.;
float3 right=normalize(float3(1.,sideSign>0. ? -.79 : .89,0.));
float drift=site==4. ? 1. : site==5. ? -.74 : site==2. ? -.51 : .23;
"""
burst_path=burst_tile+"""
if(id<0. || id>60. || age>3.65) return -(P-Origin);
if(id==60.) return 0.;
if(id<8.) return right*((id-3.)*27.+drift*220.)*min(age,1.5);
float h=frac(id*.618034);
float a=id*2.39996+site;
float3 dir=float3(cos(a),sin(a),.38+h*(site==1. ? 2.15 : 1.28))+right*drift;
float speed=(810.+750.*frac(id*.38297))*strength;
float t=clamp(age-(.018+.15*frac(id*.316)),0.,1.58);
float3 v=dir*speed;
float3 p=v*(1.-exp(-1.37*t))*.729927;
p.z-=490.*t*t;
float3 heading=normalize(v*exp(-1.37*t)-float3(0,0,980.*t));
return p+(heading-float3(0,0,1))*UV.y*72.;
"""
def backdraft(noise):
    return burst_tile+"""
if(id<0. || id>60. || age>3.65) return 0.;
float flash=exp(-age*8.)+.36*exp(-abs(age-.17)*10.);
if(id==60.) {
    float r=length(q-.5)*2.;
    float ring=exp(-abs(r-2.32*age)*19.)*(1.-smoothstep(.16,.43,age));
    float hot=pow(saturate(1.-r),2.)*(flash+.39*exp(-age*2.8));
    return float4(float3(17.,3.21,.18),saturate(hot+.22*ring)*(1.-smoothstep(.85,1.,r)));
}
if(id>=8.) {
    float t=age-(.018+.15*frac(id*.316));
    float glow=step(0.,t)*(1.-smoothstep(.28,.62+.94*frac(id*.71),t));
    return float4(float3(38.,9.6,.8),glow*(.18+.82*q.y));
}
""" + noise + """
float2 p=(q-.5)*2.;
float edge=1.-smoothstep(.79,.989,max(abs(p.x),abs(p.y)));
p.y+=.66;
if(id==0.) return float4(float3(48.,13.,1.4),strength*edge*flash*pow(saturate(1.-length(p)*.93),1.85));
bool smoke=id>=5.;
float seed=site*5.7+id*2.35;
float delay=.033*(id-1.)+(site==3. && id==4. ? .29 : 0.);
float t=age-delay;
if(t<0.) return 0.;
float grow=1.-exp(-t*10.);
float rise=smoke ? .32*t+.15 : (site==1. ? 1.14 : site==2. ? .39 : .72)*t;
p.y-=rise+.11*grow*sin(seed);
p.x-=grow*(.21*sin(seed*1.7)+drift*.14);
float2 stretch=site==1. ? float2(1.36,.72) : site==2. ? float2(.76,1.34) :
               site==4. ? float2(.78,1.54) : site==5. ? float2(1.,.93) : float2(1.,.88);
if(smoke) stretch=float2(.96,.88);
float2 uv=p*float2(5.1,4.3)+float2(seed,-2.1*t);
float f=nf.fb(uv+nf.n(uv*1.8+t)*1.72);
float d=length(p*stretch)+(f-.45)*.44;
float r=(smoke ? .39 : .41)*grow*strength;
float fade=smoke ? 1.-smoothstep(.63,3.3,t) : 1.-smoothstep(.23,site==5. ? 1.21 : .96,t);
float cover=(1.-smoothstep(r-.137,r+.053,d))*smoothstep(0.,.046,t)*fade*edge;
float heat=saturate(1.-d*1.51-.77*t+(.5-f)*.66);
float3 flame=lerp(float3(3.5,.103,.004),float3(32.,6.25,.14),smoothstep(.05,.65,heat));
flame+=float3(28.,21.,6.)*smoothstep(.61,.94,heat);
float3 ash=float3(.059,.041,.058)*(.39+f)+float3(6.9,.64,.032)*exp(-4.1*t)*heat;
return float4(smoke ? ash : flame,cover*(smoke ? .86 : .99));
"""
