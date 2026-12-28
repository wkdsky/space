"""Blender -b -t 8 --factory-startup -P build_twinfork_r3.py. Source units cm.
X forward, Z up. UE Y is reversed for the right-handed display scene.
"""
import bpy,bmesh,sys,math,os
from math import sin,cos,pi,tau,radians
from mathutils import Vector as V, Matrix as Mat
from pathlib import Path
HERE=Path(__file__).resolve().parent
BASE=HERE.parent
def run(file):
    exec(compile((HERE/file).read_text('utf8'),file,'exec'),globals())
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version=0
S=bpy.context.scene
S.unit_settings.system='METRIC'
S.unit_settings.scale_length=.01
S['Axes']='cm, +X bow, -Y UE starboard, ground -192'
M={}
run('finishes.py')
C={}
def col(path):
    if path not in C:
        p,_,n=path.rpartition('/')
        c=bpy.data.collections.new(n)
        (col(p) if p else S.collection).children.link(c)
        C[path]=c
    return C[path]
def group(path,name):
    global layer,tag
    layer=col(path)
    tag=name
def obj(n,data):
    o=bpy.data.objects.new(n,data)
    layer.objects.link(o)
    return o
# Batch by assembly. Apply bevels before merging so small fasteners
# cannot reduce the radius on larger pressure castings.
batches={}
def mesh(v,f,m,b=0):
    key=(layer,tag)
    if key not in batches:batches[key]=(bmesh.new(),[])
    bm,ms=batches[key]
    if m not in ms:ms.append(m)
    vv=[bm.verts.new(p) for p in v]
    faces=[bm.faces.new([vv[i] for i in face]) for face in f]
    bmesh.ops.recalc_face_normals(bm,faces=faces)
    for face in faces:face.material_index=ms.index(m)
    if b:
        edges=list({e for face in faces for e in face.edges if e.calc_face_angle(0)>.23})
        bmesh.ops.bevel(bm,geom=edges+vv,offset=b,segments=3 if b>=1 else 2,affect='EDGES',clamp_overlap=True,material=ms.index(m))
def flush():
    for (c,n),(bm,ms) in batches.items():
        me=bpy.data.meshes.new(n)
        for m in ms:me.materials.append(M[m])
        for e in bm.edges:e.smooth=e.calc_face_angle(0)<.86
        for f in bm.faces:f.smooth=True
        bm.to_mesh(me);bm.free();me.update()
        o=bpy.data.objects.new(n,me);c.objects.link(o)
        w=o.modifiers.new('Machined highlights','WEIGHTED_NORMAL');w.keep_sharp=True
    batches.clear()
def joinrings(a,k,wrap=False):
    return [(j*k+i,j*k+(i+1)%k,((j+1)%a)*k+(i+1)%k,((j+1)%a)*k+i) for j in range(a-1+int(wrap)) for i in range(k)]
def loft(rows,m,b=0):
    k=len(rows[0])
    mesh(sum(rows,[]),[tuple(range(k)),tuple(range(-k,0))]+joinrings(len(rows),k),m,b)
def hull(y,rows,m,b=1.4):
    # Stations: x, half breadth, keel, crown, lower and upper horizontal cuts, vertical cut
    rr=[]
    for x,w,l,h,a,t,d in rows:
        rr.append([(x,y+i,z) for i,z in [(-w+a,l),(w-a,l),(w,l+d),(w,h-d),(w-t,h),(-w+t,h),(-w,h-d),(-w,l+d)]])
    loft(rr,m,b)
def slab(axis,center,depth,points,m,b=.4):
    loft([[((q,u,v),(u,q,v),(u,v,q))[axis] for u,v in points] for q in (center-depth/2,center+depth/2)],m,b)
def box(p,d,m,b=.55,cut=0,axis=2):
    x,y,z=p;dx,dy,dz=d
    u,v,w,h=((y,z,dy,dz),(x,z,dx,dz),(x,y,dx,dy))[axis]
    l=u-w/2;r=u+w/2;k=v-h/2;t=v+h/2;a=cut
    pts=[(l,k),(r,k),(r,t),(l,t)] if not cut else [(l+a,k),(r-a,k),(r,k+a),(r,t-a),(r-a,t),(l+a,t),(l,t-a),(l,k+a)]
    slab(axis,p[axis],d[axis],pts,m,b)
X=V((1,0,0));Y=V((0,1,0));Z=V((0,0,1))
def frame(d):
    d=V(d).normalized();u=(Z if abs(d.z)<.9 else X).cross(d).normalized()
    return d,u,d.cross(u)
def beam(a,b,r,m,k=12,bevel=0):
    a=V(a);b=V(b);d,u,v=frame(b-a)
    ring=[(u*cos(tau*(j+.5)/k)+v*sin(tau*(j+.5)/k))*r for j in range(k)]
    loft([[p+t for t in ring] for p in (a,b)],m,bevel)
def pipe(pts,r,m,k=10):
    for a,b in zip(pts,pts[1:]):beam(a,b,r,m,k)
def disk(p,d,r,h,m,k=32,b=.35):
    a=V(d).normalized()*h/2
    beam(V(p)-a,V(p)+a,r,m,k,b)
def turn(p,d,profile,m,k=48):
    d,u,v=frame(d)
    mesh([V(p)+d*x+(u*cos(tau*i/k)+v*sin(tau*i/k))*r for x,r in profile for i in range(k)],joinrings(len(profile),k,True),m)
def ring(p,d,r,t,h,m,k=40):
    a=h/2
    turn(p,d,[(-a,r),(a,r),(a,r-t),(-a,r-t)],m,k)
def bolts(p,d,r,count,size,m='Inox',offset=0):
    d,u,v=frame(d)
    for j in range(count):
        a=tau*j/count+offset
        disk(V(p)+(cos(a)*u+sin(a)*v)*r,d,size,size*.68,m,6,0)
font=bpy.data.fonts.load('C:/Windows/Fonts/arialbd.ttf')
font.pack()
def ink(body,p,size,m='Chalk',normal=Z,up=Y):
    d=bpy.data.curves.new('Marking','FONT');d.body=body;d.font=font;d.size=size
    d.align_x='CENTER';d.align_y='CENTER';d.space_character=1.08;d.resolution_u=4
    d.materials.append(M[m]);o=obj(body,d);o.location=p
    right=V(up).cross(normal).normalized();o.rotation_euler=Mat((right,V(normal).cross(right),normal)).transposed().to_euler()
def pivot(c,p):
    global layer
    layer=col(c);o=obj(tag+' pivot',None);o.location=p;o.empty_display_size=12
    for child in list(layer.objects):
        if child!=o:
            child.parent=o;child.location-=V(p)
    return o
run('forks.py')
run('command.py')
run('drive.py')
flush()
run('assembly.py')
run('studio.py')
audit()
bpy.ops.wm.save_as_mainfile(filepath=str(HERE/'Twinfork_R3.blend'),compress=True)
