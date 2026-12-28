"""Blender 5.2, -b --factory-startup -P build.py. Centimetres. UE Y = -Blender Y."""
import bpy, bmesh, math, sys
from math import sin,cos,pi,tau,sqrt,exp,radians,atan2
from pathlib import Path
from mathutils import Vector as V,Matrix as Mat
from mathutils.bvhtree import BVHTree
import numpy as np
here=Path(__file__).resolve().parent
base=here.parent
def run(f):exec(compile((here/f).read_text(encoding='utf8'),f,'exec'),globals())
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version=0
S=bpy.context.scene
S.unit_settings.system='METRIC'
S.unit_settings.scale_length=.01
S['Frame']='cm | +X bow | UE Y reversed | pad -192'
C={};M={}
def group(name):
    global layer
    if name not in C:
        c=C[name]=bpy.data.collections.new(name)
        S.collection.children.link(c)
    layer=C[name]
def obj(name,data):
    o=bpy.data.objects.new(name,data);layer.objects.link(o);return o
def mat(n,c,metal=.25,rough=.3,coat=0,glow=0):
    m=M[n]=bpy.data.materials.new('R4.1 | '+n);m.use_nodes=True;m.diffuse_color=(*c,1)
    nt=m.node_tree;b=next(i for i in nt.nodes if i.type=='BSDF_PRINCIPLED')
    for key,val in [('Base Color',(*c,1)),('Metallic',metal),('Roughness',rough),('Coat Weight',coat),('Coat Roughness',.13),('Emission Color',(*c,1)),('Emission Strength',glow)]:b.inputs[key].default_value=val
    return nt,b
mat('silk',(.63,.704,.752),.41,.235,.62)
mat('frost',(.82,.84,.83),.26,.225,.5)
mat('teal',(.006,.097,.121),.57,.23,.6)
mat('foil',(.32,.402,.461),.86,.24,.24)
mat('nickel',(.63,.717,.78),.91,.19)
mat('graphite',(.049,.066,.085),.73,.29,.3)
mat('deep',(.008,.013,.02),.39,.35)
mat('tread',(.013,.019,.028),.06,.56)
mat('copper',(.57,.248,.121),.85,.265)
mat('orange',(.98,.142,.007),.35,.265,.45)
mat('oled',(.003,.019,.032),.51,.16,.53)
mat('ion',(.05,.69,1),glow=4)
mat('ice',(.52,.945,1),glow=6)
mat('gold',(1,.16,.008),glow=3.6)
mat('etch',(.66,.84,.91),glow=.35)
mat('floor',(.039,.054,.076),.33,.35)
nt,b=mat('carbon',(.026,.034,.046),.56,.33,.25)
new=nt.nodes.new;ln=nt.links.new
geo=new('ShaderNodeNewGeometry');rot=new('ShaderNodeVectorRotate');rot.inputs['Axis'].default_value=(0,1,0);rot.inputs['Angle'].default_value=.785
ln(geo.outputs['Position'],rot.inputs[0]);check=new('ShaderNodeTexChecker');check.inputs['Scale'].default_value=2.1
check.inputs[1].default_value=(.022,.029,.041,1);check.inputs[2].default_value=(.035,.047,.057,1)
ln(rot.outputs[0],check.inputs[0]);ln(check.outputs[0],b.inputs['Base Color'])
nt,b=mat('canopy',(.009,.083,.123),.58,.106,.31)
new=nt.nodes.new;ln=nt.links.new
mix=new('ShaderNodeMixShader');tr=new('ShaderNodeBsdfTransparent');tr.inputs[0].default_value=(.66,.88,.94,1)
fr=new('ShaderNodeFresnel');fr.inputs[0].default_value=1.55
bias=new('ShaderNodeMath');bias.operation='ADD';bias.inputs[1].default_value=.193
ln(fr.outputs[0],bias.inputs[0]);ln(bias.outputs[0],mix.inputs[0]);ln(tr.outputs[0],mix.inputs[1]);ln(b.outputs[0],mix.inputs[2]);ln(mix.outputs[0],next(i for i in nt.nodes if i.type=='OUTPUT_MATERIAL').inputs[0])
X=V((1,0,0));Y=V((0,1,0));Z=V((0,0,1))
def mesh(n,v,f,m,sub=0,bev=0,flip=False,smooth=True):
    me=bpy.data.meshes.new(n);me.from_pydata(v,[],f);me.update()
    bm=bmesh.new();bm.from_mesh(me);bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    if flip:bmesh.ops.reverse_faces(bm,faces=list(bm.faces))
    for p in bm.faces:p.smooth=smooth
    if bev:
        for e in bm.edges:e.smooth=e.calc_face_angle(0)<.55
    bm.to_mesh(me);bm.free()
    me.materials.append(M[m]);o=obj(n,me)
    if sub:
        mod=o.modifiers.new('Curvature | Catmull-Clark','SUBSURF');mod.levels=mod.render_levels=sub
    if bev:
        mod=o.modifiers.new('Edge radius','BEVEL');mod.width=bev;mod.segments=4
        mod=o.modifiers.new('Machined normals','WEIGHTED_NORMAL');mod.keep_sharp=True
    return o
def grid(n,rows,m,sub=0,wrap=True,cap=True,loop=False,bev=0,flip=False):
    a=len(rows);k=len(rows[0])
    f=[(i*k+j,i*k+(j+1)%k,(i+1)%a*k+(j+1)%k,(i+1)%a*k+j) for i in range(a-1+loop) for j in range(k-1+wrap)]
    if cap:f.extend([tuple(range(k)),tuple(range((a-1)*k,a*k))])
    return mesh(n,[p for r in rows for p in r],f,m,sub,bev,flip)
def axis(d):
    d=V(d).normalized();u=(Z if abs(d.z)<.95 else X).cross(d).normalized();return d,u,d.cross(u)
def turn(n,p,d,profile,m,k=64,loop=False,bev=0,sub=0):
    d,u,v=axis(d)
    return grid(n,[[V(p)+d*z+r*(u*cos(t)+v*sin(t)) for t in angles(k)] for z,r in profile],m,sub,cap=not loop,loop=loop,bev=bev)
def ring(p,d,r,w,h,m,bev=.23):
    a=h/2;return turn('Annulus',p,d,[(-a,r),(a,r),(a,r-w),(-a,r-w)],m,loop=True,bev=bev)
def rod(a,b,r,m,bev=.3,k=24):
    return turn('Axle',a,V(b)-V(a),[(0,r),((V(b)-V(a)).length,r)],m,k,bev=bev)
def disc(p,d,r,h,m,bev=.3,k=48):return rod(V(p)-V(d)*h/2,V(p)+V(d)*h/2,r,m,bev,k)
def angles(k):return [i*tau/k for i in range(k)]
def steps(k):return [i/k for i in range(k+1)]
def box(p,size,m,b=1,n='Detail'):
    x,y,z=[v/2 for v in size]
    return grid(n,[[V(p)+V((i*x,j*y,d*z)) for i,j in [(1,1),(-1,1),(-1,-1),(1,-1)]] for d in [-1,1]],m,bev=b)
def pipe(pts,r,m,n='Bead',loop=False):
    c=bpy.data.curves.new(n,'CURVE');c.dimensions='3D';c.bevel_depth=r;c.bevel_resolution=3;c.use_fill_caps=True
    sp=c.splines.new('POLY');sp.points.add(len(pts)-1);sp.use_cyclic_u=loop
    for a,p in zip(sp.points,pts):a.co=(*p,1)
    c.materials.append(M[m]);return obj(n,c)
def oval(n,rows,m,sub=2,k=32):
    return grid(n,[[(x,y+w*cos(t),z+h*sin(t)) for t in angles(k)] for x,y,z,w,h in rows],m,sub)
def spline(rows,t):
    i=min(len(rows)-4,max(0,int(t)));u=t-i
    w=((1-u)**3,4-6*u*u+3*u**3,1+3*u+3*u*u-3*u**3,u**3)
    return tuple(sum(a*b for a,b in zip(w,q))/6 for q in zip(*rows[i:i+4]))
font=bpy.data.fonts.load('C:/Windows/Fonts/arialbd.ttf');font.pack()
def text(s,p,size,d,m='etch',up=Z):
    c=bpy.data.curves.new(s,'FONT');c.body=s;c.font=font;c.size=size;c.align_x=c.align_y='CENTER';c.space_character=1.09;c.resolution_u=5
    c.materials.append(M[m]);o=obj(s,c);o.location=p
    a=up.cross(d).normalized();o.rotation_euler=Mat((a,d.cross(a),d)).transposed().to_euler();return o
def read(path,keys):
    with bpy.data.libraries.load(str(base/path)) as (src,dst):
        dst.objects=[n for n in src.objects if n.startswith(keys) and '.' not in n]
    return {o.name.split('.')[0]:o.data for o in dst.objects}
lib=read('../ShipDocks/ShipDocks.blend',('SM_Dock_','SM_Ship_'))
lib.update(read('Mechanics/ShipMechanics.blend','SM_Mech_MainCannon'))
lib.update(read('ShipRefit.blend',('SM_Laser_','SM_Refit_Col_')))
lib.update(read('ScannerNose/ScannerNose.blend','SM_Nose_'))
def part(key,p,rot=0,k=1,roll=0):
    o=obj(key,lib[key].copy());o.location=p;o.rotation_euler=(roll,0,rot);o.scale=(k,)*3
    if key.startswith('SM_Mech_'):o.data.transform(Mat.Diagonal((-1,-1,1,1)))
    elif key.startswith(('SM_Nose','SM_Laser','SM_Refit')):
        o.data.transform(Mat.Diagonal((1,-1,1,1)));o.data.flip_normals()
    for i,m in enumerate(o.data.materials):
        name=m.name.split('.')[0].split('_')[-1] if m else 'Frame'
        o.data.materials[i]=M[dict(GlowTeal='ion',GlowOrange='gold',Screen='oled',Ink='foil',Graphite='graphite',Ivory='silk',Ceramic='silk',Orange='orange',Teal='teal',Metal='foil',Panel='carbon',Frame='graphite',Glow='ion',White='etch',Steel='nickel').get(name,'foil')]
    return o
for script in ['forks.py','cell.py','chassis.py','fit.py','interface.py','comms.py','stage.py','motion.py','audit.py']:run(script)
if 'check' not in sys.argv:bpy.ops.wm.save_as_mainfile(filepath=str(here/'Twinfork_R4_1.blend'),compress=True)