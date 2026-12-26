"""Blender, Run Script or --background --python kit_mesh.py. UE-local metres."""
from pathlib import Path
from math import pi, tau, sin, cos
import sys
import bpy
from mathutils import Vector as V, Matrix
import numpy as np

sys.dont_write_bytecode = True
out = Path(__file__).resolve().parent
sys.path.insert(0, str(out))
from kit_atlas import TILES

bpy.ops.wm.read_factory_settings(use_empty=True)
S,T,A = 'GunmetalSteel','TitaniumArmor','AccentTrim'
paint, amber = 'ec8c1a', '+b95009'
sides = (-1,1)
I = Matrix.Identity(3)
front = Matrix.Rotation(-pi/2,3,'Y')
axis_y = Matrix.Rotation(-pi/2,3,'X')


class Part:
    def __init__(self, name):
        self.label = name
        self.v, self.f, self.m, self.c = [], [], [], []

    def section(self, loops, mat):
        start, n = len(self.v), len(loops[0])
        for loop in loops:
            self.v.extend(loop)
        self.c.extend([[1.]*4 if mat in (S,T) else [
            x/255 for x in bytes.fromhex(mat.lstrip('+!'))] + [1.]] * (n*len(loops)))
        top = start + n*(len(loops)-1)
        for i in range(start,top,n):
            for j in range(n):
                a,b = i+j,i+(j+1)%n
                self.f.extend([(a,b,b+n),(a,b+n,a+n)])
        for i in range(1,n-1):
            self.f.extend([(start,start+i+1,start+i),(top,top+i,top+i+1)])
        self.m.extend([mat]*(len(self.f)-len(self.m)))

    def box(self, p, dims, mat, cut=0., bevel=0., r=I):
        x,y,z = (s*.5 for s in dims)
        def ring(d,h):
            a,b = x-d,y-d
            c = min(cut,a*.84,b*.84)
            corners = [(-a,-b),(a,-b),(a,b),(-a,b)] if not cut else [
                (-a+c,-b),(a-c,-b),(a,-b+c),(a,b-c),(a-c,b),(-a+c,b),(-a,b-c),(-a,-b+c)]
            return [V(p)+r@V((u,v,h)) for u,v in corners]
        t = min(bevel,x*.7,y*.7,z*.7)
        self.section([ring(t,-z),ring(0,-z+t),ring(0,z-t),ring(t,z)]
                     if t else [ring(0,-z),ring(0,z)], mat)

    def panel(self, p, width, height, depth, mat, cut=.025, bevel=0.):
        self.box(p,(height,width,depth),mat,cut,bevel,front)

    def roll(self, p, dims, mat, n=8, r=I):
        self.section([[V(p)+r@V((rad*cos((i+.5)*tau/n),rad*sin((i+.5)*tau/n),z))
                       for i in range(n)] for z,rad in dims], mat)

    def save(self, bounds):
        tris = len(self.f)
        label = 'SM_N4_'+self.label
        verts = np.asarray(self.v)*[1,-1,1]
        faces = np.asarray(self.f)[:,::-1]
        print(label, tris, 'bounds', np.round(verts.min(0),4), np.round(verts.max(0),4))
        assert np.all(np.ptp(verts,axis=0) <= np.array(bounds)+1.e-5)
        tri = verts[faces]
        norms = np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
        assert np.min(np.linalg.norm(norms,axis=1)) > 1.e-8
        if self.label in TILES:
            assert tris == 2 and (norms[:,2] > 0).all()
            x,y,w,h,_,_ = TILES[self.label]
            uv = np.array([(x,2048-y),(x+w,2048-y),(x+w,2048-y-h),(x,2048-y-h)])[faces]/2048
            materials = ['Stencil','Stencil']
        else:
            assert 200 <= tris <= 800
            materials = [m if m in (S,T) else A for m in self.m]
            dim = abs(norms).argmax(1)[:,None]
            uv = np.stack([np.where(dim==0,tri[:,:,1],tri[:,:,0]),
                           np.where(dim==2,tri[:,:,1],tri[:,:,2])],2)
            # Close inspection props use tighter grain than the factory armour panels.
            uv /= np.array([1.45 if m==T else 1.15 for m in self.m])[:,None,None]
            uv -= np.floor(uv.mean(1))[:,None,:]
            for i,mat in enumerate(self.m):
                if materials[i] != A:
                    continue
                row = 2 if mat.startswith('+') else 1 if mat.startswith('!') else 0
                v = uv[i,:,1]
                v[:] = 1-(row+.5+.31*(v-v.mean())/max(1,np.ptp(v)))/4
        mesh = bpy.data.meshes.new(label)
        mesh.from_pydata(verts.tolist(),[],faces.tolist())
        mesh.update()
        slots = sorted(set(materials))
        for slot in slots:
            name = 'NM2_'+slot
            mesh.materials.append(bpy.data.materials.get(name) or bpy.data.materials.new(name))
        mesh.polygons.foreach_set('material_index',np.asarray([slots.index(m) for m in materials],np.int32))
        mesh.uv_layers.new(name='UVMap').data.foreach_set('uv',uv.astype(np.float32).ravel())
        mesh.color_attributes.new(name='Tint',type='BYTE_COLOR',domain='POINT').data.foreach_set(
            'color', np.asarray(self.c,np.float32).ravel())
        obj = bpy.data.objects.new(label,mesh)
        bpy.context.scene.collection.objects.link(obj)
        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)
        status = bpy.ops.export_scene.fbx(filepath=str(out/(label+'.fbx')),use_selection=True,
                  axis_forward='-Y',axis_up='Z',mesh_smooth_type='FACE',colors_type='LINEAR',use_tspace=True)
        assert 'FINISHED' in status
        obj.select_set(False)


# Sealed ore case. Clear fork entries, corner shoes and four external over-centre catches.
c = Part('Crate')
c.box((0,0,.5),(.94,1.34,.77),S,.09,.034)
c.box((0,0,.915),(1.025,1.42,.15),T,.086,.025)
c.box((0,0,.15),(.98,1.38,.12),T,.087)
c.box((0,0,.99),(.76,1.03,.044),S,.073)
for y in (-.58,0,.58):
    c.box((0,y,.055),(.91,.148,.11),S)
for s in sides:
    c.panel((s*.475,0,.515),.656,.424,.044,T,.059)
    c.panel((s*.496,0,.538),.48,.23,.024,S,.038)
    for i in range(3):
        c.panel((s*.51,0,.47+i*.067),.342-.06*i,.026,.02,paint,0)
    c.box((0,s*.669,.515),(.631,.058,.409),T,.027)
    c.box((0,s*.701,.576),(.371,.038,.109),S)
    for j in sides:
        c.box((s*.424,j*.521,.516),(.174,.147,.662),T,.032)
        c.box((s*.51,j*.521,.801),(.025,.116,.249),S)
        c.box((s*.518,j*.521,.772),(.014,.089,.103),paint)
        c.box((s*.417,j*.515,1.004),(.153,.144,.058),S)
c.save((1.05,1.45,1.05))

# Weatherproof fuse cabinet. Wall datum x=0. Service cover, louvres and key cylinder.
c = Part('Cabinet')
c.box((-.046,0,0),(.092,.684,1.22),S,.025)
c.panel((-.182,0,0),.814,1.16,.274,T,.078,.028)
c.panel((-.319,0,0),.744,1.086,.037,S,.061)
c.panel((-.341,0,.009),.697,1.027,.038,T,.048)
c.panel((-.363,.015,.293),.546,.28,.02,S,.026)
c.panel((-.376,.072,.29),.344,.129,.016,'12232a',0)
for j,col in enumerate(('+116878',paint,paint)):
    c.panel((-.376,-.198,.356-.064*j),.067,.031,.014,col,0)
for j in range(6):
    c.box((-.368,.042,-.162-.047*j),(.031,.404,.024),S,0,0,Matrix.Rotation(.35,3,'Y'))
for s in sides:
    c.roll((-.324,.366,s*.321),[(-.068,.032),(.068,.032)],S,6)
    c.roll((-.215,.192*s,-.584),[(-.056,.037),(.028,.037)],S)
    c.box((-.204,.397*s,.083),(.147,.046,.676),S,.02)
    for i in range(3):
        c.box((-.215,.419*s,.23-i*.11),(.107,.016,.046),paint)
c.roll((-.362,-.255,-.087),[(-.009,.043),(.028,.043)],S,8,front)
c.panel((-.383,-.255,-.172),.032,.158,.029,S,0)
c.panel((-.364,.043,.028),.395,.072,.021,'!'+paint,0)
c.box((-.174,0,.594),(.34,.86,.058),S,.031)
c.save((.40,.86,1.28))

# A slack three-line conduit loom, parallel-transported along each sagging wire.
c = Part('Loom')
for j in range(3):
    cable = []
    for k in range(12):
        y = -1.28+k*2.56/11
        f = y/1.28
        sag = .535+.087*j
        z = .274-.082*j-sag*(1-f*f)
        p = V((-.134-.021*j-.036*(1-f*f),y,z))
        up = V((0,-2*sag*f/1.28,1)).normalized()
        radius = (.039,.026,.036)[j]
        cable.append([p+(V((cos(a),0,0))-up*sin(a))*radius for a in (i*tau/6 for i in range(6))])
    c.section(cable,(S,'b95613',S)[j])
for s in sides:
    c.panel((-.057,s*1.258,.22),.272,.56,.114,S,.04)
    c.box((-.153,s*1.26,.207),(.178,.159,.416),T,.033)
    c.panel((-.241,s*1.26,.22),.11,.215,.025,S,0)
    c.panel((-.252,s*1.26,.254),.082,.055,.019,paint,0)
    c.roll((-.125,s*1.26,.424),[(-.021,.037),(.02,.037)],T,6,front)
    c.box((-.176,s*.572,-.304),(.166,.059,.449),S,.016,0,Matrix.Rotation(s*.38,3,'X'))
c.save((.28,2.8,1.2))

# Eight-sided impact post. The only bright strip sits below a protective metal lip.
c = Part('Bollard')
c.box((0,0,.049),(.44,.44,.098),S,.072,.013)
c.roll((0,0,0),[(.083,.196),(.164,.196),(.227,.149),(.916,.127),(.977,.151),
                 (1.057,.151),(1.071,.117),(1.166,.117)],S)
c.roll((0,0,0),[(.214,.154),(.276,.154),(.303,.15),(.842,.137),(.86,.148),(.914,.148)],paint)
for z,r in ((.374,.155),(.75,.15)):
    c.roll((0,0,0),[(z-.052,r),(z+.052,r)],S)
for i in range(4):
    a = i*pi/2
    c.box((.132*cos(a),.132*sin(a),.563),(.024,.076,.221),T,.009,0,
           Matrix.Rotation(a,3,'Z'))
    c.roll((.145*cos(a+.7854)*1.38,.145*sin(a+.7854)*1.38,.103),[(-.012,.028),(.017,.028)],T,6)
c.roll((0,0,0),[(1.072,.123),(1.141,.123)],amber)
c.roll((0,0,0),[(1.139,.154),(1.19,.154),(1.22,.101)],T)
c.save((.44,.44,1.22))

for label, (*_,width,height) in TILES.items():
    c = Part(label)
    c.v = [(x*height*.5,y*width*.5,0.) for x,y in ((1,-1),(1,1),(-1,1),(-1,-1))]
    c.f = [(0,1,2),(2,3,0)]
    c.c = [[1.]*4]*4
    c.save((height,width,0))
