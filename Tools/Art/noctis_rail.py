"""Rail hall modules in metres, centred on the flat part of the Noctis deck."""
import math


pieces='RailHall RailArch RailGrate RailLamp RailGlow RailShaft RailBay RailPort RailFrost RailSides RailLens RailCar'.split()
steel,edge,dark,orange='1e2731','515f6b','070a0e','fa4f05'

def rail_path():
    path=[]
    for s in (1,-1):
        path.extend([[-256+s*x,3.1+1.5*s,.43] for x in range(-32,33)])
        path.extend([[-256+s*(32+1.5*math.sin(t)),3.1+1.5*s*math.cos(t),.43]
                     for t in (j*math.pi/48 for j in range(1,48))])
    return path

def build_rail(add):
    import numpy as np
    def quad(points,c):
        add(key,points,[(0,1,2),(0,2,3)],c)
    def beam(a,b,width,height,c,n=4):
        a,b=np.array(a),np.array(b)
        axis=(b-a)/np.linalg.norm(b-a)
        side=np.cross(axis,[0,0,1] if abs(axis[2])<.99 else [0,1,0])
        side/=np.linalg.norm(side)
        up=np.cross(axis,side)
        r=math.sqrt(.5) if n==4 else .5
        ring=[r*(width*math.cos(t)*side+height*math.sin(t)*up)
              for t in (np.arange(n)+.5)*2*math.pi/n]
        faces=[]
        for i in range(n):
            j=(i+1)%n
            faces.extend([(i,j,n+j),(i,n+j,n+i)])
        for i in range(1,n-1):
            faces.extend([(0,i+1,i),(n,n+i,n+i+1)])
        add(key,np.vstack([a+ring,b+ring]),faces,c)
    def box(x,y,z,l,w,h,c=steel):
        beam((x-l/2,y,z),(x+l/2,y,z),w,h,c)
    key='RailHall'
    rng=np.random.default_rng(42)
    # Faceted excavated crown and recessed wall. Leave both service yards open.
    def section(x):
        return [(x,y+rng.uniform(-.09,.09),z+rng.uniform(-.09,.09))
                for y,z in [(-4.99,-.3),(-4.87,1.3),(-4.97,3),(-4.1,4.27),(-2.6,4.92),
                            (-.7,5.1),(1.8,5.03),(4.5,4.87),(5.85,4.48),(10,4.3),(14.5,3.86)]]
    prev=section(-38)
    for x in np.linspace(-38,40,55)[1:]:
        row=section(x)
        for j in range(len(row)-1):
            quad([prev[j],prev[j+1],row[j+1],row[j]],rng.choice(['151619','1d1b19','24201e','181819']))
        prev=row
    box(0,3,-.026,72,5.5,.045,dark)
    for x in np.arange(-32,32.1,.62):
        box(x,3.1,.026,.19,4.52,.055,steel)
    for y in (1.06,2.14,4.06,5.14):
        box(0,y,.094,64,.105,.096,edge)
    for s in (-1,1):
        for r in (.96,2.04):
            last=None
            for a in np.linspace(-math.pi/2,math.pi/2,49):
                q=(s*(32+r*math.cos(a)),3.1+r*math.sin(a),.094)
                if last:beam(last,q,.105,.096,edge)
                last=q
        for a in np.linspace(-1.35,1.35,9):
            beam(*[(s*(32+r*math.cos(a)),3.1+r*math.sin(a),.026) for r in (.77,2.23)],.16,.055,steel)
    for y in (-3,-2.79,-2.58):
        beam((-38,y,4.15),(39,y,4.15),.115,.115,dark,8)
    for z in (2.02,2.29,2.55):
        beam((-38,-4.42,z),(39,-4.42,z),.16,.16,dark,8)
    for j in range(4):
        x,y=-32.6,7.45+j*1.56
        box(x,y,.001,1.48,1.46,.08,steel)
        for s in (-1,1):
            box(x+s*.66,y,.048,.075,1.42,.022,orange)
            beam((x,y-.55,.052),(x+s*.32,y-.26,.052),.085,.02,orange)
    for x in (-32.6,32.6):
        for side in (-1,1):
            box(x+side*.92,9.74,.086,.105,6.34,.19,steel)
            box(x+side*.92,9.74,.19,.082,6.34,.022,orange)
    key='RailGrate'
    box(0,-2.29,-.017,4,4.46,.055,dark)
    for y in (-4.29,-.31):box(0,y,.043,3.93,.105,.027,orange)
    for y in (-3.65,-2.29,-.93):
        for dy in (-.57,0,.57):box(0,y+dy,.034,4,.068,.046,edge)
        for x in np.arange(-1.95,2,.105):box(x,y,.03,.052,1.115,.045,steel)
    for x in (-1.96,0,1.96):box(x,-2.29,.04,.066,3.86,.04,edge)
    key='RailArch'
    chain=[(-4.64,0),(-4.64,2.98),(-3.86,4.05),(-2.25,4.69),(-.86,4.73),(.12,3.34),(.12,0)]
    for a,b in zip(chain,chain[1:]):
        beam((0,*a),(0,*b),.24,.21,steel)
        for x in (-.123,.123):beam((x,*a),(x,*b),.036,.26,edge)
    for y in (-4.64,.12):
        for z in (.26,1.84,3):box(0,y,z,.36,.35,.19,steel)
    key='RailLamp'
    for x in (-.27,.27):beam((x,0,3.73),(x,0,4.19),.046,.046,steel,8)
    def ring(r,z):
        return [(r*math.cos(a),r*math.sin(a),z) for a in np.arange(7)*math.pi/3]
    for r,z in ((.43,3.85),(.58,3.68),(.49,3.49)):
        pts=ring(r,z)
        for a,b in zip(pts,pts[1:]):beam(a,b,.054,.057,edge)
    for a,b,c,d in zip(ring(.43,3.85),ring(.58,3.68),ring(.49,3.49),ring(.43,3.85)[1:]):
        beam(a,b,.065,.065,steel)
        beam(b,c,.052,.052,steel)
        beam(c,(c[0]*.26,c[1]*.26,3.48),.027,.025,steel)
    beam((0,0,3.7),(0,0,3.83),.99,.99,steel,6)
    key='RailGlow'
    beam((0,0,3.515),(0,0,3.71),.95,.95,'ffd08a',6)
    # Fade the local scattering proxy down the beam. No planet-wide fog override.
    key='RailShaft'
    for i in range(3):
        verts=[]
        faces=[]
        colors=[]
        for j in range(9):
            t=j/8
            for a in np.arange(24)*math.pi/12:
                r=.32+t*(.8+i*.44)
                verts.append((r*math.sin(a),r*math.cos(a),3.49-3.44*t))
                colors.append(np.array([1.,.78,.48])*(1-t)**2)
                if j:
                    k=len(verts)-1
                    l=k+1 if k%24!=23 else k-23
                    faces.extend([(k,l,l-24),(k,l-24,k-24)])
        add(key,verts,faces,colors)
    key='RailBay'
    for z,h in ((.17,.43),(2.65,.22),(3.39,.19),(4.35,1.77)):
        box(0,0,z,4,.14,h)
        box(0,-.084,z-h*.42,4,.047,.046,edge)
    for i in range(6):
        beam((-2+i*2/3,0,2.72+i%2*.62),(-2+(i+1)*2/3,0,3.34-i%2*.62),.098,.093,edge)
    box(-1.92,0,2.38,.145,.24,4.92)
    beam((-1.92,-.28,.07),(-1.92,-.069,.64),.19,.15,edge)
    for z in (.21,2.67,3.37):
        beam((-1.92,-.151,z),(-1.92,-.12,z),.077,.077,dark,8)
    key='RailPort'
    for s in (-1,1):
        beam((s*.956,-.06,.38),(s*.666,-.06,2.55),.16,.175,orange)
        for z,r in ((.5,.94),(2.41,.69)):
            beam((s*r,-.166,z),(s*r,-.134,z),.068,.068,dark,8)
    for z,w in ((.44,1.96),(2.48,1.44)):box(0,-.06,z,w,.16,.164,orange)
    key='RailLens'
    quad([(-.94,0,.4),(.94,0,.4),(.66,0,2.51),(-.66,0,2.51)],edge)
    key='RailSides'
    for s in (-1,1):
        quad([(s*.96,0,.37),(s*2,0,.37),(s*2,0,2.56),(s*.67,0,2.56)],edge)
    key='RailFrost'
    quad([(-2,0,.37),(2,0,.37),(2,0,2.56),(-2,0,2.56)],edge)
    key='RailCar'
    box(0,0,.054,1.67,1.05,.146,dark)
    box(0,0,.159,1.58,.91,.09,steel)
    for s in (-1,1):
        y=s*.53
        beam((-.82,y,.36),(.82,y,.36),.095,.42,steel)
        box(0,s*.54,.58,1.82,.147,.089,edge)
        for x in (-.72,0,.72):
            box(x,s*.588,.365,.083,.076,.42,edge)
            box(x,s*.636,.45,.084,.028,.067,orange)
        box(s*.8,0,.36,.094,1.05,.42)
        box(s*.84,0,.58,.14,1.15,.089,edge)
        for x in (-.52,.52):
            beam((x,s*.415,-.095),(x,s*.623,-.095),.39,.39,dark,16)
            beam((x,s*.623,-.095),(x,s*.654,-.095),.26,.26,edge,12)
            beam((x,s*.654,-.095),(x,s*.68,-.095),.105,.105,orange,8)
