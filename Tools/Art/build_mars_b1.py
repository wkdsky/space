"""B1 mesh primitives. Coordinates in deck cm. X across, Y into the room, Z up."""
import bpy, math, json
from math import sin, cos, pi, tau
from mathutils import Vector as V, Matrix
from pathlib import Path

out=Path(__file__).resolve().parents[2]/"Saved/B1Workshop"
tiles=out.joinpath("tiles.txt").read_text().split()
assets={}
signs=(-1,1)

class Model:
    def __init__(self):
        self.v=[]; self.faces=[]; self.uv=[]; self.slots=[]; self.colors=[]
        self.mask=(0,0,0,1)
        self.mat="Alloy"
    def part(self,points,faces,tile,overrides=None,wrap=0):
        points=list(map(V,points))
        center=sum(points,V())/len(points)
        idx=len(self.v)
        self.v.extend(points)
        mins=list(map(min,zip(*points)))
        ext=[max(.0001,b-a) for a,b in zip(mins,map(max,zip(*points)))]
        self.colors.extend([self.mask]*len(points))
        for fi,f in enumerate(faces):
            pts=[points[i] for i in f]
            n=(pts[1]-pts[0]).cross(pts[2]-pts[0])
            if not wrap and n.dot(pts[0]-center)<0:
                f=f[::-1];n=-n
            axis=max(range(3),key=lambda i:abs(n[i]))
            key='xyz'[axis]+('+' if n[axis]>0 else '-')
            t=(overrides or {}).get(key,tile)
            if t is None:continue
            a,b=[(1,2),(0,2),(0,1)][axis]
            self.faces.append([idx+i for i in f])
            self.slots.append("Pane" if t=="pane" else self.mat)
            k=tiles.index(t if t!="pane" else "glass")
            for i in f:
                x=(points[i][a]-mins[a])/ext[a]
                y=(points[i][b]-mins[b])/ext[b]
                if wrap and fi<wrap:
                    x=((fi+1) if i%wrap==(fi+1)%wrap else fi)/wrap
                    y=float(i>=wrap)
                self.uv.append(((k%8+.027+.946*x)/8,1-(k//8+.973-.946*y)/8))
    def prism(self,loop,axis,lo,hi,t,over=None):
        n=len(loop)
        def pos(a,b,c):
            return [(c,a,b),(a,c,b),(a,b,c)][axis]
        self.part([pos(a,b,c) for c in (lo,hi) for a,b in loop],
                  [[i,(i+1)%n,(i+1)%n+n,i+n] for i in range(n)]+[list(range(n)),list(range(n,n*2))],t,over)
    def box(self,p,d,t="ice",bevel=0,axis=2,front=None,top=None,side=None):
        i,j=[(1,2),(0,2),(0,1)][axis]
        a,b=d[i]/2,d[j]/2
        r=min(bevel,a*.92,b*.92)
        loop=[(-a,-b),(a,-b),(a,b),(-a,b)] if not r else [
            (-a+r,-b),(a-r,-b),(a,-b+r),(a,b-r),(a-r,b),(-a+r,b),(-a,b-r),(-a,-b+r)]
        over={}
        if front:over["y-"]=front
        if top:over["z+"]=top
        if side:over.update({"x+":side,"x-":side})
        self.prism([(p[i]+u,p[j]+v) for u,v in loop],axis,p[axis]-d[axis]/2,p[axis]+d[axis]/2,t,over)
    def rod(self,p,q,r,t='steel',n=8,end=None,wrap=False):
        p,q=V(p),V(q)
        z=(q-p).normalized()
        a=z.orthogonal().normalized()
        b=z.cross(a)
        pts=[c+(a*cos(i*tau/n)+b*sin(i*tau/n))*rad for c,rad in [(p,r),(q,r if end is None else end)] for i in range(n)]
        self.part(pts,[[i,(i+1)%n,(i+1)%n+n,i+n] for i in range(n)]+[list(reversed(range(n))),list(range(n,n*2))],t,wrap=n if wrap else 0)
    def disk(self,p,rad,depth,t,n=12,axis=2,cap=None):
        i,j=[(1,2),(0,2),(0,1)][axis]
        loop=[(p[i]+rad*cos(a*tau/n),p[j]+rad*sin(a*tau/n)) for a in range(n)]
        self.prism(loop,axis,p[axis]-depth/2,p[axis]+depth/2,t,{k:cap for k in ("x+","y-","z+")} if cap else None)
    def rim(self,p,axis,n,profile,t):
        # Axial coordinate, radius. Visible face is +X, -Y or +Z.
        for j,((z,r),(zz,rr)) in enumerate(zip(profile,profile[1:])):
            for i in range(n):
                pts=[]
                for k,h,w in [(i,z,r),(i+1,z,r),(i+1,zz,rr),(i,zz,rr)]:
                    a,b=w*cos(k*tau/n),w*sin(k*tau/n)
                    pts.append(V(p)+V([(h,a,b),(a,-h,b),(a,b,h)][axis]))
                self.part(pts,[[0,1,2,3]],t if isinstance(t,str) else t[j],wrap=-1)
    def blob(self,p,d,t,n=9,m=5):
        pts=[]
        for j in range(1,m):
            a=pi*j/m
            for i in range(n):
                b=i*tau/n
                pts.append((p[0]+d[0]*cos(b)*sin(a),p[1]+d[1]*sin(b)*sin(a),p[2]+d[2]*cos(a)))
        pts.extend([(p[0],p[1],p[2]+s*d[2]) for s in signs])
        faces=[]
        for i in range(n):
            k=(i+1)%n
            faces.extend([[len(pts)-1,i,k],[len(pts)-2,i+n*(m-2),k+n*(m-2)]])
            for j in range(m-2):
                v=j*n;faces.append([i+v,k+v,k+v+n,i+v+n])
        self.part(pts,faces,t)
    def turn(self,start,pivot,axis,degrees):
        mat=Matrix.Rotation(math.radians(degrees),3,axis)
        for i in range(start,len(self.v)):self.v[i]=V(pivot)+mat@(self.v[i]-V(pivot))
    def save(self,name,dim=None,origin='floor',lod=0):
        a="SM_B1_"+name+('_LOD'+str(lod) if lod else '')
        lo=list(map(min,zip(*self.v)));hi=list(map(max,zip(*self.v)))
        size=[hi[i]-lo[i] for i in range(3)]
        originpt=[(lo[i]+hi[i])/2 for i in range(3)]
        if origin=='floor':originpt[2]=lo[2]
        if origin=='fixed':originpt=[0,0,0]
        d=dim or size
        mesh=bpy.data.meshes.new(a)
        obj=bpy.data.objects.new(a,mesh)
        bpy.context.collection.objects.link(obj)
        verts=[tuple((p[i]-originpt[i])*d[i]/max(.000001,size[i])*s*.01 for i,s in enumerate((1,-1,1))) for p in self.v]
        mesh.from_pydata(verts,[],self.faces)
        mats=list(dict.fromkeys(self.slots))
        for s in mats:mesh.materials.append(bpy.data.materials.get(s) or bpy.data.materials.new(s))
        for f,s in zip(mesh.polygons,self.slots):f.material_index=mats.index(s)
        uv=mesh.uv_layers.new(name="UVMap")
        for loop,coord in zip(uv.data,self.uv):loop.uv=coord
        if name in ('Adult','Young'):
            vc=mesh.color_attributes.new(name='Motion',type='BYTE_COLOR',domain='POINT')
            for v,c in zip(vc.data,self.colors):v.color_srgb=c
        # Mirroring Y to Blender coordinates reverses winding and per-loop UV order together.
        mesh.flip_normals()
        mesh.update()
        assert not mesh.validate(),a
        bpy.context.view_layer.objects.active=obj
        obj.select_set(True)
        tris=sum(len(f.vertices)-2 for f in mesh.polygons)
        if lod:
            assets[name].setdefault("lods",[]).append(tris)
        else:
            assets[name]=dict(tri=tris,dim=[round(x,2) for x in d],mats=mats)
        print('B1 mesh',name,tris,flush=True)
        bpy.ops.export_scene.fbx(filepath=str(out/(a+'.fbx')),use_selection=True,axis_forward='-Y',axis_up='Z',
                                 mesh_smooth_type='FACE',add_leaf_bones=False,bake_anim=False)
        obj.select_set(False)

def model():
    global m,B,D,R,T,S
    m=Model()
    B,D,R,T,S=m.box,m.disk,m.rod,m.rim,m.blob
    return m
def instruments():
    model()
    # Incubator with an actual hollow chamber and slide racks.
    B((0,48,81),(122,16,141),'service',4)
    for s in signs:
        B((53*s,0,82),(14,108,135),'pearl',5,side='service')
        B((49*s,-53,82),(14,9,136),'ice',3)
        B((49*s,-58,82),(4,2,108),'slate')
        B((s*46,0,6),(21,105,12),'ink',3)
        for z in (42,119):B((s*55,-61,z),(13,6,14),'steel',2,1,front='darkpanel')
    for z in (13,151):
        B((0,0,z),(126,114,15),'ice',8,front='panel')
        B((0,0,z+7),(121,111,3),'lagoon',6)
    B((0,-58,157),(96,2,2.5),'brass')
    B((0,0,162),(123,112,6),'steel',10,top='tread')
    B((0,-58,151),(84,5,11),'ink',3,1,front='dash')
    B((0,-58,12),(68,3,7),'radiator')
    for z in (21,142):B((0,-51,z),(92,6,4),'ink')
    B((0,-52,81),(87,1,118),'pane')
    for z in (30,60,90,120):
        B((0,-1,z),(92,89,2),'steel',0,top='grille')
        for i in signs:
            D((i*20,-14,z+6),16,10,'sample',10,cap='steel')
            D((i*20,-14,z+12),16,2,'pearl',10)
    for z in (65,93): B((-48,-63,z),(5,13,6),'slate')
    B((-48,-68,79),(7,7,37),'steel',2)
    m.save("Incubator",(125,115,165))
    model()
    # Biosafety cabinet, two glove ports and side transfer drum.
    for i in signs:
        B((76*i,1,40),(11,142,76),'pearl',3,side='service')
        B((76*i,1,5),(16,143,10),'ink')
        B((76*i,0,101),(14,141,69),'slate',5,1,side='panel')
    B((0,51,77),(145,27,132),'ice',4,front='panel')
    B((0,36,95),(137,6,64),'pearl',2,1,front='radiator')
    B((0,0,62),(168,151,12),'slate',6,top='steel')
    B((0,0,68),(133,136,3),'steel',top='grille')
    B((0,0,135),(169,143,11),'ink',6)
    B((0,0,153),(168,147,24),'pearl',9,front='panel',top='vent')
    B((0,-74,144),(137,2,3),'brass')
    B((0,-63,129),(103,10,4),'strip')
    j=len(m.v)
    B((0,-62,99),(142,2,62),'pane')
    for i in signs:
        B((76*i,-63,100),(12,8,67),'ice',2,1)
        x=i*35
        D((x,-66,84),16,12,'steel',16,1,'seal')
        T((x,-72,84),1,16,[(0,16),(4,15),(4,12),(0,11)],['slate','steel','ink'])
    m.turn(j,(0,-62,99),'X',-17)
    D((99,0,93),29,39,'pearl',16,0,'hatch')
    for a in (84,113):D((a,0,93),30,4,'slate',16,0)
    m.save("Biosafety",(210,155,165))
    model()
    for sx in signs:
        for sy in signs:
            x,y=sx*72,sy*62
            B((x,y,4),(29,28,8),'slate',5,top='panel')
            R((x,y,7),(.76*x,.76*y,56),7,'steel')
            R((x*.94,y*.94,16),(x*.82,y*.82,40),10,'slate')
            R((x,y,7),(.45*x,.45*y,47),4,'ink',6)
        B((sx*86,0,98),(6,112,87),'steel',3,0,side='service')
        for z in (75,123):
            R((sx*92,-32,z),(sx*92,32,z),2)
            for y in (-32,32):R((sx*86,y,z),(sx*92,y,z),2)
    B((0,0,47),(125,120,34),'slate',14,front='vent')
    B((0,0,57),(172,150,13),'ink',13)
    B((0,0,99),(173,151,77),'ice',12,front='panel')
    B((0,0,137),(174,152,6),'slate',12)
    B((0,0,146),(174,153,12),'pearl',12,top='panel')
    B((0,-76,138),(132,2,3),'brass')
    D((0,0,154),66,5,'slate',24)
    D((0,0,160),61,8,'ice',24,cap='lid')
    for i in range(6):
        j=len(m.v)
        B((0,63,161),(12,16,8),'steel',2)
        m.turn(j,(0,0,0),'Z',60*i)
    j=len(m.v)
    B((0,-82,118),(74,14,42),'ink',5,1,front='display')
    m.turn(j,(0,-82,118),'X',-23)
    m.save("Centrifuge",(180,160,165))
    model()
    for z in (37,145):
        B((0,0,z),(158,148,63 if z<100 else 45),'ice',11,front='panel',side='service',top='hatch')
    B((0,0,6),(157,149,12),'slate',8)
    B((0,0,101),(141,146,75),'ink',7,front='darkpanel')
    for i in signs:
        D((i*71,0,95),34,13,'steel',16,0,'hatch')
        B((i*73,60,94),(14,18,104),'slate',3)
        B((i*73,-64,94),(14,18,104),'slate',3)
        B((i*65,-76,97),(22,6,38),'ink',2,1,front='dash')
    D((0,-77,96),45,11,'slate',24,1)
    D((0,-85,96),40,10,'steel',24,1,'gauge')
    T((0,-90,96),1,24,[(0,42),(2,39),(1,37)],'brass')
    for i in range(8):
        j=len(m.v);B((0,-93,133),(8,9,14),'pearl',2,1)
        m.turn(j,(0,0,96),'Y',45*i)
    for z in (83,109):B((-48,-92,z),(44,10,5),'steel')
    B((-64,-90,96),(8,8,39),'ink')
    B((0,-75,160),(115,2,3),'brass')
    for z in (47,146):B((0,-75,z),(35,3,3),'sky')
    m.save("Autoclave",(165,165,170))

def fans():
    model()
    # Housing, safety grille, wall flange. Local +X points into the room.
    T((0,0,0),0,32,[(-39,110),(-32,110),(-28,103),(23,103),(31,99),(33,94),(29,87),(-28,87)],
      ['slate','steel','ice','pearl','steel','ink','slate'])
    D((-34,0,0),104,9,'seal',24,0,'radiator')
    for a in range(8):
        j=len(m.v)
        B((0,102,0),(54,5,12),'slate',2)
        B((17,107,0),(13,6,11),'steel')
        R((35,20,0),(35,90,0),1.45,'steel',5)
        m.turn(j,(0,0,0),'X',45*a)
    for r in (29,40,52,64,76,87):
        T((0,0,0),0,24,[(33,r+1.15),(36,r),(33,r-1.15)],'steel')
    D((34,0,0),23,11,'slate',20,0,'hatch')
    D((40,0,0),15,2,'pearl',16,0,'panel')
    for i in range(12):
        j=len(m.v)
        B((31.8,96,0),(5,4,30),'sky' if i%3 else 'amber',1,0)
        m.turn(j,(0,0,0),'X',30*i+15)
    m.save('Fan',(82,220,220),'center')
    model()
    for a in range(6):
        j=len(m.v)
        m.prism([(7,3),(40,-11),(72,-9),(84,0),(79,24),(53,23),(20,13)],0,-4,4,'slate',{'x+':'carbon'})
        m.prism([(64,-4),(71,-4),(74,20),(67,19)],0,3,5,'amber' if a==0 else 'ice')
        m.turn(j,(0,0,0),'Y',-11)
        m.turn(j,(0,0,0),'X',60*a)
    D((0,0,0),23,28,'ink',16,0,'steel')
    m.save('Impeller',origin='center')
    model()
    B((0,0,0),(34,46,60),'ice',6,0,side='panel',front='service')
    B((17,0,0),(5,34,51),'slate',4,0,side='lock')
    B((20,0,-12),(2,26,16),'ink',3,0,side='off')
    for z in (4,19):B((20,0,z),(2,26,5),'seal')
    m.save("Reader",origin='fixed')
    model()
    for z in (4,19):B((21.2,0,z),(1,22,3),'sky')
    m.save("Diodes",origin='fixed')
    # Sparse streaks advect along a helical path as the outlet spins. UV.y is
    # distance across each ribbon, UV.x is travel along the jet plus a phase.
    model()
    m.mat='Wind'
    for i in range(28):
        phi=i*2.399963
        radius=24+((i*17)%52)
        length=145+(i*43)%115
        half=1.1+(i%5)*.56
        for k in range(10):
            points=[]
            for step,side in ((k,-1),(k+1,-1),(k+1,1),(k,1)):
                f=step*.1
                a=phi+f*1.67
                r=radius*(1.+f*.31)
                w=side*half
                points.append((42.+length*f,r*cos(a)-w*sin(a),r*sin(a)+w*cos(a)))
            m.part(points,[[0,1,2,3]],'sky',wrap=-1)
            m.uv[-4:]=[(i+k*.1,0),(i+(k+1)*.1,0),(i+(k+1)*.1,1),(i+k*.1,1)]
    m.save('Wind',origin='fixed')

def jar(x,y,z,r,h,kind='sample',cap='slate',n=8):
    R((x,y,z),(x,y,z+h*.78),r,kind,n,wrap=True)
    R((x,y,z+h*.78),(x,y,z+h*.89),r,kind,n,r*.66)
    D((x,y,z+h*.94),r*.75,h*.12,cap,n)

def crate(x,y,z,w,d,h):
    B((x,y,z+h*.47),(w,d,h*.94),'pearl',3,front='case',side='panel')
    B((x,y,z+h*.87),(w+1,d+1,h*.19),'ice',3,top='panel')
    for i in signs:B((x+i*w*.33,y-d*.5,z+h*.72),(w*.1,3,h*.32),'slate')

def racks():
    for name,w in [('CryoRack',355),('Specimen',220),('Reagent',275)]:
        model()
        for i in signs:
            x=i*(w/2-12)
            for j in signs:
                y=j*62
                B((x,y,4),(24,24,8),'steel',3)
                R((x,y,6),(x*.89,y*.82,63),9,'slate',6)
                R((x,y,6),(x*.64,y*.86,62),5,'blue',5)
                B((x,y,158),(18,18,194),'cold',3,front='bluepanel')
                B((x,y,157),(10,21,157),'steel',2)
            B((x,0,156),(13,115,184),'blue',3,side='coolpanel')
        B((0,0,66),(w-3,146,12),'cold',6,front='bluepanel')
        B((0,62,156),(w-26,10,171),'ink',front='darkpanel')
        B((0,0,236),(w-2,148,10),'steel',4)
        m.prism([(-74,241),(74,241),(60,294),(-48,294)],0,1-w/2,w/2-1,'pearl',{'y-':'hood','y+':'hood','x+':'bluepanel','x-':'bluepanel','z+':'radiator'})
        B((0,-75,238),(w*.12,4,5),'lagoon')
        for s in signs:
            # Twin service spines with inset telemetry on both faces of each rack.
            x=s*(w/2-22)
            B((x,0,264),(19,152,55),'ice',6,0,side='service')
            for side in signs:
                B((x,side*76,265),(11,5,37),'ink',3,1)
                B((x,side*79,269),(5,2,20),'sky',1,1)
                B((x,side*79,253),(5,2,4),'amber')
                B((s*w*.21,side*74,237),(w*.29,6,4),'sky')
        if name=='Specimen':
            B((0,0,153),(w-28,122,166),'cold',3)
            for s in signs:
                x=s*45
                B((x,-63,154),(87,15,161),'blue',6,1,front='bluepanel')
                for z in (104,203):B((s*89,-72,z),(16,7,18),'steel',3,1,front='panel')
                B((s*13,-75,156),(18,10,39),'ink',3,1,front='lock')
                B((s*13,-82,156),(7,5,22),'steel')
            B((44,-74,190),(41,6,54),'slate',5,1,front='glass')
            B((42,-75,154),(29,3,4),'jade')
        else:
            for j in range(3):
                z=73+53*j
                if j:B((0,0,z-4),(w-18,131,8),'steel',front='rail')
                if name=='CryoRack':
                    for i in range(5):
                        x=(i-2)*60
                        if (i+2*j)%5<2:crate(x,-11,z,52,79,41)
                        else:
                            jar(x-14,-37,z,12,45,'tank')
                            jar(x+14,-37,z,12,45,'tank')
                else:
                    for i in range(4):
                        x=(i-1.5)*55
                        if (i+j)%4<2:jar(x,-26,z,21,44,'tank' if i%2 else 'cold')
                        else:
                            for s in signs:jar(x+12*s,-39,z,10,35,'chemical','steel',6)
                    B((0,-65,z+15),(w-22,5,5),'steel')
        m.save(name,(w,150 if name!='CryoRack' else 155,290 if name=='Specimen' else 300))

def terminal():
    # Cradle jaws. Separate the pads from the shoulders on all three axes.
    for s in signs:
        model()
        B((0,0,0),(12,22,9),'steel',2.3)
        B((0,0,7),(11,18,8),'ice',1.7)
        for y in (-6,6):
            B((-s*6,y,7),(12,4,6),'amber',1)
            B((-s*11,y,5),(4,5.4,9),'ink',1)
        m.save('LeftClamp' if s<0 else 'RightClamp',origin='fixed')

    for screens,w in [(1,210),(2,175),(3,200)]:
        model()
        for s in signs:
            x=s*(29 if screens==1 else w*.41)
            B((x,4,36),(19,43,69),'pearl',4,side='service',front='darkpanel')
            B((x,5,8),(23,86,14),'slate',5,1,side='darkpanel')
            B((x,5,2),(24,88,4),'seal')
        if screens==1:
            B((0,22,7),(131,39,10),'slate',5)
            B((0,-1,69),(209,104,7),'ink',11)
            B((0,-1,74),(210,105,7),'ice',11,top='panel')
            B((64,-12,78),(39,48,2),'steel',5,top='off')
            B((-54,-8,78),(37,17,2),'slate',2,top='keyboard')
            B((0,37,98),(29,13,48),'slate',4)
            # The live readout and two side widgets fit this curved bezel.
            for s in (-1,0,1):
                start=len(m.v)
                B((s*74,31 if s==0 else 24,122),(97 if s==0 else 56,7,65),'ink',3,1,front='off')
                m.turn(start,(s*74,24,122),'Z',s*-14)
            m.save('MainConsole',origin='fixed')
            continue
        B((0,28,55),(w-21,20,36),'pearl',4,front='service')
        B((0,0,73),(w,95,13),'ice',8)
        j=len(m.v)
        B((0,-8,80),(w*.91,71,8),'slate',4,top='darkpanel')
        B((-8,-21,85),(w*.36,29,3),'ink',2,top='keyboard')
        for i in signs:
            B((i*w*.33,1,85),(34,26,3),'ink',2,top='console')
            for l in range(3):D((i*w*.33-10+l*10,-21,86),3,5,'steel',7)
        B((0,10,85),(43,19,2),'seal',2,top='off')
        m.turn(j,(0,-8,80),'X',9)
        B((0,35,108),(26,11,50),'slate',2)
        B((0,35,116),(w*.77,8,9),'steel')
        for i in range(screens):
            x=(i-(screens-1)*.5)
            sw=w*.96/screens
            j=len(m.v)
            B((x*sw,24-6*abs(x),119),(sw-1,6,51),'slate',2,1)
            B((x*sw,20-6*abs(x),119),(sw-4,3,48),'ink',2,1,front='display' if i%2 else 'console')
            m.turn(j,(x*sw,24,119),'Z',-x*10)
        m.save('Dual' if screens==2 else 'Triple',(w,95,145))

def furniture():
    model()
    B((0,0,75),(230,110,10),'pearl',6,top='deck')
    B((0,0,69),(228,108,5),'ink',5)
    for i in signs:
        B((i*96,0,35),(32,105,66),'ice',4,front='drawer',side='service')
        B((i*96,0,5),(34,106,10),'slate',3)
        for z in (22,48):B((i*96,-53,z),(27,6,24),'pearl',2,1,front='drawer')
    B((0,40,39),(168,18,59),'pearl',2,front='panel')
    B((0,-51,65),(142,5,5),'sky')
    for s in signs:
        B((s*91,0,79),(15,99,4),'slate',5)
        B((s*91,0,81),(4,69,2),'jade',1)
    B((0,0,80),(115,67,1.5),'ice',10,top='panel')
    m.save("Registry",(230,110,80))

    model()
    for i in range(5):
        j=len(m.v)
        R((0,0,15),(28,0,8),3,'slate',6)
        B((28,0,9),(8,8,5),'slate',1)
        D((28,0,5),5,6,'seal',8,1,'steel')
        m.turn(j,(0,0,0),'Z',72*i)
    D((0,0,28),4,33,'steel',10)
    D((0,0,37),6,18,'ink',10)
    T((0,0,23),2,16,[(0,23),(2,22),(2,20),(0,19),(-1,22),(0,23)],'steel')
    R((-21,0,23),(21,0,23),1.5)
    B((0,0,45),(56,48,8),'ice',10)
    B((0,-2,51),(51,45,9),'slate',9,top='fabric')
    j=len(m.v)
    B((0,21,66),(50,9,38),'ice',7,1)
    B((0,15,68),(46,9,32),'slate',6,1,front='fabric')
    m.turn(j,(0,21,47),'X',-10)
    for i in signs:
        R((i*23,1,43),(i*29,-8,65),3,'ice',6)
        B((i*29,0,65),(8,29,5),'ink',3,top='fabric')
    m.save("TaskSeat",(68,68,85))
    model()
    B((0,-49,79),(129,2,3),'lagoon')
    for z in (17,47,81):
        B((0,0,z),(158,97,6),'ice',5,top='steel')
        for i in signs:
            for j in signs:B((i*74,j*44,z),(13,13,7),'slate',3)
    for i in signs:
        for j in signs:
            R((i*74,j*44,11),(i*74,j*44,81),3)
            D((i*74,j*40,8),8,8,'seal',8,0,'steel')
            B((i*74,j*40,13),(11,9,10),'slate')
        R((-77,35*i,69),(-97,35*i,78),2)
    R((-97,35,78),(-97,-35,78),2)
    for i in range(4):
        for j in range(2):
            x,z=-52+i*34,20+j*30
            if (j+i)%3:crate(x,-10,z,30,53,22)
            else:jar(x,-21,z,13,23,'sample','steel',8)
    m.save('SampleCart',(180,100,85))

    for buffer in (False,True):
        model()
        w,d=(170,95) if buffer else (200,110)
        B((0,0,40),(w-4,d-2,72),'ice',9,side='service')
        for i in signs:
            x=i*(w*.5-8)
            B((x,0,41),(16,d+2,76),'slate',4)
            B((x,0,5),(20,d,10),'ink',4)
            for z in (18,61):B((x,0,z),(17,d+4,3),'lagoon',4)
        B((0,-d*.5,76),(w*.78,2,2),'lagoon')
        B((0,0,77),(w-1,d+1,7),'slate',6,top='tread')
        B((0,-d/2,69),(w-44,5,12),'ink',4,1,front='rail')
        for s in signs:
            x=s*(w-34)/4
            if buffer:
                B((x,-d/2,35),((w-36)*.5,4,55),'ice',3,1,front='panel')
                B((s*11,-d/2-3,35),(14,5,21),'slate',2,1,front='grip')
            else:
                for z in (21,48):B((x,-d/2,z),((w-36)*.5,4,26),'pearl',3,1,front='drawer')
        m.save('Buffer' if buffer else 'ToolChest',(w,d,80 if buffer else 82))

    for name,w,d,h in [('Scope',230,110,85),('Culture',210,110,85),('Pipette',175,100,82),('Balance',210,110,85)]:
        model()
        satin=name=='Culture'
        B((0,0,h-9),(w-3,d-3,9),'ice',5,front='panel')
        B((0,0,h-3),(w,d,6),'steel' if satin else 'slate',6,top='panel' if satin else 'darkpanel')
        for i in signs:
            x=(w/2-14)*i
            B((x,0,6),(25,d-6,12),'slate',4,1)
            B((x,12,h/2),(18,35,h-13),'pearl',3,side='service',front='panel')
            if name=='Balance' or satin:
                for j in signs:
                    D((x,j*36,h/2),5,65,'steel',8)
                    D((x,j*36,43),7,38,'slate',8)
        if satin:
            B((0,0,13.5),(w-14,d-7,5),'steel',5)
            for i in range(2):
                for j in range(3):crate(-62+45*i,-9,16+j*16,41,56,14)
                jar(27+32*i,-19,16,14,44,'steel','slate')
        else:B((0,32,51),(w-31,10,43),'pearl',front='panel')
        if name=='Scope':
            B((-61,22,h+3),(45,45,6),'pearl',4,top='lock')
            B((-61,36,h+26),(11,13,46),'slate',3)
            B((-61,21,h+50),(19,36,13),'ice',3)
            for i in signs:
                R((-61+i*5,13,h+54),(-61+i*5,-1,h+68),4,'ink')
                R((-61+i*5,16,h+47),(-61+i*6,13,h+37),3,'steel')
            B((-61,12,h+27),(33,26,3),'ink',top='micros')
            D((-61,35,h+19),7,17,'steel',10,0,'hatch')
            B((-17,22,h+.55),(33,41,1),'steel',top='micros')
        if name=='Pipette':
            B((54,34,h+17),(44,15,34),'slate',3,1,front='darkpanel')
            for a in range(4):
                x=39+a*10
                R((x,23,h+8),(x,23,h+31),1,'steel',6,3)
                D((x,23,h+34),3,10,'ice',6)
            B((0,15,h+1),(39,24,2),'pearl',top='micros')
            B((0,-16,64),(124,59,12),'pearl',3,front='drawer')
        if name=='Balance':
            B((64,16,h+4),(46,54,8),'pearl',3,top='off')
            B((64,20,h+27),(41,39,38),'pane')
            D((64,20,h+10),15,5,'steel',12)
            for i in signs:
                for j in signs:B((64+i*20,20+j*19,h+27),(2,2,39),'steel')
            B((64,20,h+47),(43,41,3),'ice',2)
            B((-46,29,h+1),(54,21,2),'steel',top='darkpanel')
            for i in range(3):jar(-62+i*16,29,h+2,6,19,'chemical','ice')
        for side in signs:
            B((0,side*d*.5,h-9),(w*.67,3,4),'sky',1,1)
            for sx in signs:
                B((sx*(w*.5-14),side*(d*.5-2),h-7),(16,6,11),'pearl',3,1)
                B((sx*(w*.5-14),side*(d*.5+1),h-6),(10,2,3),'amber')
        m.save(name,origin='fixed')
if __name__=='__main__':
    bpy.ops.wm.read_factory_settings(use_empty=True)
    instruments()
    fans()
    racks()
    terminal()
    furniture()
    import runpy
    for module in ("b1_brood.py","b1_shell.py"):
        runpy.run_path(str(Path(__file__).with_name(module)))["build"](model)
    (out/"catalog.json").write_text(json.dumps(assets,indent=2))
