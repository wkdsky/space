"""Launch apron hose-handling tractor and pressure trailer, before 0.70 instance scale."""
wheels.clear()
hx=-3.10
hz=3.44
def axle(x,y,z,s,r):
    profile=[(0,r,B),(.083,r*.93,M),(.132,r*.77,D),(.149,r*.64,S),(.157,r*.48,B),(.183,r*.32,O),(.19,r*.17,B)]
    skin([[(x+rad*cos(i*tau/24),s*(y+d),z-s*rad*sin(i*tau/24)) for i in range(24)]
           for d,rad,k in profile],[k for d,rad,k in profile[:-1]])

# Low twin tracks, independent road wheels and exposed transverse grousers.
box(D,hx,0,.69,2.64,1.96,.79,.22)
for s in (-1,1):
    first=len(verts)
    def track(t):
        # Stadium outline ordered clockwise when seen along the axle.
        a=pi*t/14
        return ((.87 if t<=14 else -.87)+.495*sin(a),.544+.495*cos(a),a)
    outer=[track(j) for j in range(15)]+[(-x,1.088-z,a+pi) for x,z,a in [track(j) for j in range(15)]]
    for x,z,a in outer:
        box(B,hx+x,1.02*s,z,.112,.655,.094,tilt=a)
    for i in range(12):
        for z in (.049,1.039):
            box(B,hx-.7975+i*.145,1.02*s,z,.137,.654,.093)
    for y in (.754,1.266):
        link([[(hx+x,y*s,z),(hx+x-.134*sin(a),y*s,z-.134*cos(a)),
               (hx+x-.134*sin(a),(y+.031)*s,z-.134*cos(a)),(hx+x,(y+.031)*s,z)]
              for x,z,a in outer+outer[:1]],D,False)
    for x,r,z in [(-.86,.385,.544),(-.283,.224,.363),(.283,.224,.363),(.86,.385,.544)]:
        tube(B,(hx+x,.77*s,z),(hx+x,1.146*s,z),r,n=24)
        axle(hx+x,1.145,z,s,r)
    wheels.update(range(first,len(verts)))
    box(D,hx,1.039*s,1.113,2.39,.789,.134,.065)
    box(O,hx-.25,1.437*s,1.141,1.53,.044,.092)
    for x in (-.89,.82):
        box(A,hx+x,1.45*s,1.144,.19,.043,.076)

# Recessed pump block. Cast shoulder mounts and two lock arms brace the hose.
def casing(levels):
    skin([[(hx+x+dx,y,z) for x,y in rounded(rx,ry,b,3)]
          for z,dx,rx,ry,b,m in levels],[v[-1] for v in levels[:-1]])
casing([(.87,0,1.12,.89,.21,D),(1.14,.03,1.23,1.04,.22,S),
        (1.21,.03,1.23,1.04,.22,W),(1.62,.1,1.16,1.02,.19,W),
        (1.89,.19,.99,.95,.15,O),(1.97,.19,.98,.95,.14,B),
        (2.03,.19,.91,.88,.14,D)])
inlet=Vector((hx-1.554,0,1.243))
for d,e,r,m in [(.99,1.31,.401,D),(1.31,1.394,.34,S),(1.394,1.486,.31,O),
                (1.486,1.55,.23,M),(1.55,1.616,.194,B)]:
    tube(m,(hx-d,0,1.243),(hx-e,0,1.243),r,n=24)
def brace(m,a,b,w,d):
    v=b-a
    mid=(b+a)*.5
    start=len(verts)
    box(m,0,0,0,w,d,v.length,.046)
    frame=v.to_track_quat('Z','Y').to_matrix()
    for j in range(start,len(verts)):verts[j]=mid+frame@Vector(verts[j])
for s in (-1,1):
    shoulder=Vector((hx+.42,.987*s,1.657))
    elbow=Vector((hx-.55,1.425*s,1.846))
    wrist=Vector((hx-1.359,.683*s,1.285))
    brace(D,shoulder,elbow,.437,.43)
    brace(O,shoulder.lerp(elbow,.21),shoulder.lerp(elbow,.84),.49,.476)
    brace(M,elbow,wrist,.372,.328)
    brace(W,elbow.lerp(wrist,.12),elbow.lerp(wrist,.746),.456,.42)
    for k in (.3,.43):brace(D,elbow.lerp(wrist,k),elbow.lerp(wrist,k+.036),.46,.428)
    for p,r in ((shoulder,.343),(elbow,.289),(wrist,.208)):
        tube(D,p-Vector((0,.21*s,0)),p+Vector((0,.183*s,0)),r,n=24)
        axle(p.x,abs(p.y)+.11,p.z,s,r)
    swept(B,[(hx+.76,.97*s,1.74),(hx+.96,1.33*s,1.93),
             (hx+.7,1.45*s,2.068),(hx-.39,1.55*s,2.112),(hx-.58,1.48*s,2.034)],.069,10)
    for h in (-1,1):
        grip=Vector((hx-1.341,.316*s,1.243+.16*h))
        brace(D,wrist,grip,.183,.158)
        tube(O,grip,grip-Vector((0,.095*s,0)),.096)
    for j in range(4):box(B,hx+.81+j*.076,.975*s,1.428,.041,.141,.236)
    box(A,hx-1.202,.696*s,1.354,.056,.276,.072,.023)
# The upper assembly runs on a keyed telescopic column.
for z,h,r,m in [(1.951,.138,.655,D),(2.089,.071,.598,O),(2.16,.087,.538,M)]:
    cyl(m,z,h,r,x=hx)
head_start=len(verts)
cyl(S,1.836,.966,.399,x=hx)
for z in (2.292,2.389,2.486,2.583):cyl(B,z,.044,.415,x=hx)
for s in (-1,1):
    cyl(D,1.88,.803,.089,x=hx+.045,y=s*.424,n=16)
cyl(D,2.61,.109,.537,x=hx)
cyl(O,2.719,.075,.481,x=hx)
# A faceted pressure housing. Offset survey lens, thermal rangefinder and
# signal ladder share a deep hood. The side trunnions are the pitch axis.
gimbal_start=len(verts)
def shroud(rows):
    skin([[(hx-d,-y,hz+z+v) for y,v in
         [(w-b,h),(-w+b,h),(-w,h-b),(-w,-h+b),(-w+b,-h),(w-b,-h),(w,-h+b),(w,h-b)]]
          for d,w,h,b,z,m in rows],[row[-1] for row in rows[:-1]])
shroud([(-1.01,.8,.462,.176,.033,D),(-.86,1.034,.619,.198,.038,S),
        (-.6,1.198,.692,.229,.041,W),(.324,1.226,.743,.277,.026,O),
        (.45,1.235,.751,.282,.027,W),(.566,1.248,.758,.289,.028,W),
        (.673,1.193,.698,.258,.028,D),(.72,1.124,.636,.218,.022,B),
        (.738,1.039,.569,.187,.015,B)])
for s in (-1,1):
    tube(D,(hx,1.132*s,hz),(hx,1.289*s,hz),.431,n=32)
    axle(hx,1.261,hz,s,.391)
    for j in range(4):
        box(D,hx+.44+j*.087,1.191*s,hz+.13,.051,.137,.39,.017,tilt=-.16)
    box(D,hx-.306,.801*s,hz+.79,1.051,.154,.126,.048)
    box(S,hx-.273,.795*s,hz+.855,.56,.116,.029,.02)
    box(A,hx-.697,.796*s,hz+.795,.098,.158,.085,.015)
box(D,hx-.815,0,hz+.665,.459,1.938,.114,.052)
box(O,hx-.808,0,hz+.728,.491,1.91,.058,.052)
box(B,hx+.055,0,hz+.769,.625,.968,.12,.052)
for j in range(5):box(M,hx-.18+.115*j,0,hz+.829,.051,.905,.071,.022)
# Meter stack to the camera's right. Individual apertures sit inside the black bezel.
box(M,hx-.761,.756,hz,.057,.479,.892,.02)
box(D,hx-.803,.756,hz,.064,.417,.832,.02)
box(G,hx-.848,.756,hz+.139,.055,.325,.36,.018)
for j in range(3):box(A if j<2 else S,hx-.857,.755,hz-.318+.107*j,.063,.268,.051,.019)
for k in range(5):box(S,hx-.78,-.887,hz-.248+k*.124,.085,.165,.048)
# Rubber isolator, machined focus rings and an inset optical aperture.
oy=-.139
def optic(m,a,b,r,end=None):
    tube(m,(hx-a,oy,hz),(hx-b,oy,hz),r,end,n=40)
for m,a,b,r,re in [(M,.721,.793,.58,.554),(D,.793,.849,.554,.548),
                    (O,.849,.872,.548,.544),(B,.872,.963,.544,.498),
                    (S,.963,.988,.497,.468),(G,.988,.996,.468,.445),
                    (C,.996,1.001,.391,.391),(G,1.001,1.012,.352,.338)]:
    optic(m,a,b,r,re)
for j in range(12):
    a=tau*j/12
    tube(M,(hx-.944,oy+.502*cos(a),hz+.502*sin(a)),
         (hx-.975,oy+.502*cos(a),hz+.502*sin(a)),.027,n=8)
aerial_start=len(verts)
box(D,hx+.481,.856,hz+.74,.254,.182,.212,.051)
box(M,hx+.508,.856,hz+1.058,.117,.081,.549,.029,tilt=.092)
box(O,hx+.536,.856,hz+1.269,.134,.098,.152,.024,tilt=.092)
optic_start=len(verts)
optic(B,1.005,1.039,.253,.245)
optic(C,1.039,1.073,.197,.156)
optic(W,1.073,1.08,.093)
head_end=len(verts)
pivot=Vector((hx,0,hz))
aim=Matrix.Rotation(math.radians(-18),3,'Z')
for i in range(gimbal_start,head_end):
    verts[i]=pivot+aim@(Vector(verts[i])-pivot)
# The tank sits on two bogies, with a drawbar and the transfer pump
# exposed between the forward bulkhead and the tractor.
# Extend the drawbar so the end cap clears the survey head in the low menu shot.
tow_gap=.76
trailer_start=len(verts)
box(D,3.54,0,.929,7.825,2.55,.539,.16)
box(M,3.54,0,1.23,7.69,2.913,.13,.046)
for s in (-1,1):
    tube(M,(hx+1.11-tow_gap,.33*s,.775),(-.04,1.12*s,.83),.154)
    tube(O,(-1.34,.596*s,.792),(-.77,.824*s,.811),.169)
    swept(B,[(hx+.95-tow_gap,.49*s,1.46),(-1.44-tow_gap*.5,.788*s,1.21),(-.46,.918*s,1.49),(.45,.918*s,1.48)],.093,12)
    first=len(verts)
    for x in (.891,2.286,5.044,6.439):
        profile=[(.88,.531,B),(.955,.627,B),(1.513,.627,B),(1.606,.565,B),(1.61,.479,D)]
        skin([[(x+r*cos(k*tau/28),s*y,.627-s*r*sin(k*tau/28)) for k in range(28)] for y,r,m in profile],
             [m for y,r,m in profile[:-1]])
        axle(x,1.61,.627,s,.464)
    wheels.update(range(first,len(verts)))
    for x in (1.588,5.742):
        box(D,x,1.37*s,1.38,2.91,.816,.119,.052)
        box(S,x,1.786*s,1.39,2.88,.051,.125)
        for dx in (-1.18,1.18):box(A,x+dx,1.823*s,1.39,.239,.04,.084)
    box(B,3.67,1.33*s,.889,1.044,.529,.80,.094)
    for j in range(4):box(M,3.67,1.617*s,.692+j*.141,.85,.09,.058)
# Pivot between the two tow links.
pin=-1.41-.5*tow_gap
box(D,pin,0,.81,.32,1.46,.18,.063)
cyl(D,.753,.483,.36,x=pin)
cyl(S,1.,.117,.285,x=pin)
# Short dished ends, thick retaining hoops and ceramic insulation.
tank_z=3.073
def barrel(profile):
    skin([[(x,r*cos(i*tau/56),tank_z+r*sin(i*tau/56)) for i in range(56)] for x,r,m in profile],
         [m for x,r,m in profile[:-1]])
barrel([(-.34,.661,D),(-.315,.963,M),(-.24,1.204,W),(-.09,1.423,W),(.13,1.603,W),
        (.433,1.718,W),(.64,1.76,W),(6.807,1.76,W),(7.01,1.718,W),(7.31,1.611,W),
        (7.52,1.407,W),(7.708,1.052,M),(7.77,.711,D)])
for d,e,r,m in [(-.31,-.43,.947,D),(-.43,-.49,.831,S),(-.49,-.534,.708,B),
                (-.534,-.566,.542,M),(-.566,-.608,.437,O),(-.608,-.645,.346,D)]:
    tube(m,(d,0,tank_z),(e,0,tank_z),r,n=40)
for j in range(12):
    a=j*tau/12
    tube(D,(-.491,.762*cos(a),tank_z+.762*sin(a)),(-.528,.762*cos(a),tank_z+.762*sin(a)),.043,n=6)
for k,x in enumerate((.672,1.513,5.984,6.757)):
    barrel([(x-.13,1.751,B),(x-.114,1.79,M),(x-.089,1.82,D),(x+.089,1.82,S),(x+.12,1.791,B),(x+.13,1.751,D)])
    if k in (0,3):
        barrel([(x-.069,1.817,O),(x-.064,1.83,O),(x+.064,1.83,O),(x+.069,1.817,D)])
    for s in (-1,1):
        box(D,x,s*1.499,1.998,.216,.239,1.249,.052,tilt=0)
        box(M,x,s*1.74,2.401,.34,.179,.383,.039)
        box(O,x,s*1.834,2.401,.247,.031,.092)
for s in (-1,1):
    # Use the existing suit art without stretching the circular orbit.
    for x0,x1,l,t,r,b in [(1.824,3.49,1083,65,1472,296),(3.598,5.692,1146,300,1414,426)]:
        for j in range(10):
            for i,(a,v) in enumerate(((0,0),(1,0),(1,1),(0,1))):
                fxuv[len(verts)+i]=((l+(r-l)*a)/2048,1-(b+(t-b)*(j+v)/10)/1024)
            def pos(x,k):
                a=(k-5)*.059+.047
                return (3.754+s*(x-3.754),s*1.774*cos(a),tank_z+1.774*sin(a))
            poly([pos(x0,j),pos(x1,j),pos(x1,j+1),pos(x0,j+1)],[(3,2,1,0)],'UEC')
    for z,mat in [(1.72,M),(1.926,O)]:
        tube(mat,(.323,1.635*s,z),(7.09,1.635*s,z),.075,n=12)
    for x in (1.1,6.355):
        box(D,x,1.751*s,tank_z,.43,.092,.277,.042)
        box(C,x,1.806*s,tank_z,.296,.035,.057)
    # Rollover guards protect the two fill hatches.
    swept(M,[(.612,s*.54,4.65),(.891,s*.54,5.04),(1.221,s*.54,5.14),(6.24,s*.54,5.14),(6.71,s*.54,4.65)],.062,10)
    for x in (1.513,3.691,5.984):cyl(D,4.66,.49,.056,x=x,y=.54*s,n=12)
for x in (2.06,5.292):
    cyl(D,4.69,.195,.511,x=x)
    cyl(O,4.87,.073,.497,x=x)
    cyl(S,4.936,.094,.421,x=x)
for s in (-1,1):
    swept(M,[(-.615,.056*s,tank_z),(-.78,.419*s,tank_z-.04),(-.787,.591*s,2.717),
             (-.787,.591*s,1.654),(-.688,.653*s,1.428),(.211,.653*s,1.427)],.106,14)
    for z in (1.794,2.511):cyl(O,z,.116,.146,x=-.787,y=.591*s,n=16)
for i in range(trailer_start,len(verts)):
    verts[i]=Vector(verts[i])+Vector((tow_gap,0,0))
body_end=len(verts)
connect_fuel()
save('Fueling')
