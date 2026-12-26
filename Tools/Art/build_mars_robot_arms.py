"""Bake joint-local replacement hardware in centimetres. Run in background Blender."""
import math
from pathlib import Path
import bpy
import bmesh
from mathutils import Matrix, Vector
from math import sin, cos, pi

assert bpy.app.background
root = Path(__file__).resolve().parents[2]
out = root / 'Saved/SkillTreeRelay/R7'
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
scene.unit_settings.scale_length = .01
materials = [bpy.data.materials.new(n) for n in ('Gunmetal','Steel','Flux','Insulator','Badge','Plasma')]
dark, steel, glow, black, ice, plasma = range(6)
mesh = bmesh.new()
origin = Vector()
factor = 1.


def finish(verts, xyz, mat, bevel=0):
    faces = {f for v in verts for f in v.link_faces}
    for f in faces:
        f.material_index = mat
    for v in verts:
        v.co = origin + factor * (v.co + Vector(xyz))
    if bevel:
        bmesh.ops.bevel(mesh, geom=list(verts)+list({e for v in verts for e in v.link_edges}),
                        offset=bevel*factor, segments=2, affect='EDGES', material=mat)


def box(xyz, dims, mat=dark, bevel=.18, turn=0):
    m = Matrix.Rotation(turn,4,'Z') @ Matrix.Diagonal((*dims,1))
    vs = bmesh.ops.create_cube(mesh, size=1, matrix=m)['verts']
    finish(vs, xyz, mat, min(bevel,min(dims)*.35))


def pin(p, radius, length, mat, axis='X', n=24):
    m = Matrix.Rotation(pi/2,4,'Y') if axis=='X' else Matrix.Rotation(-pi/2,4,'X') if axis=='Y' else Matrix.Identity(4)
    verts = bmesh.ops.create_cone(mesh, cap_ends=True, cap_tris=False, segments=n, radius1=radius,
                                  radius2=radius, depth=length, matrix=m)['verts']
    finish(verts,p,mat,min(.13,length*.18,radius*.1))


def emit(name):
    global mesh
    objmesh = bpy.data.meshes.new(name)
    for mat in materials:
        objmesh.materials.append(mat)
    # FBX importer reflects Y (same conversion as prepare_mars_robot_ue.py).
    for v in mesh.verts:
        v.co.y=-v.co.y
    bmesh.ops.reverse_faces(mesh,faces=list(mesh.faces))
    mesh.normal_update()
    # Local planar UVs give every bevel and cut end a non-degenerate tangent frame.
    uv=mesh.loops.layers.uv.new()
    for face in mesh.faces:
        axis=face.normal.orthogonal().normalized()
        across=face.normal.cross(axis)
        for loop in face.loops:
            p=loop.vert.co
            loop[uv].uv=(p.dot(axis)/32,p.dot(across)/32)
        if name=='Orb':
            face.smooth=True
    mesh.to_mesh(objmesh)
    mesh.free()
    mesh=bmesh.new()
    ob=bpy.data.objects.new(name,objmesh)
    scene.collection.objects.link(ob)
    ob.select_set(True)
    bpy.context.view_layer.objects.active=ob
    bpy.ops.export_scene.fbx(filepath=str(out/('SM_R7_'+name+'.fbx')),use_selection=True,
        axis_forward='-Z',axis_up='Y',apply_unit_scale=True,apply_scale_options='FBX_SCALE_UNITS',
        mesh_smooth_type='FACE',bake_anim=False,add_leaf_bones=False)
    print('R7',name,ob.dimensions[:],len(objmesh.polygons))
    bpy.data.objects.remove(ob,do_unlink=True)


def receiver(kind):
    # 10 cm octagonal pressure housing with two armour cheeks, rails and rear vents.
    pin((0,0,0),4.82,15,dark,n=12)
    for x,r,w,m in [(-7.7,4.66,.8,steel),(-8.25,4,.38,black),(-8.5,2.5,.26,glow),
                    (-5.6,4.94,.57,glow),(6.9,5,.9,steel),(7.7,4.6,.8,black)]:
        pin((x,0,0),r,w,m,n=12)
    for s in (-1,1):
        box((.7,s*4.27,0),(11,1.55,5.7),steel,.55)
        box((.6,s*5,0),(8.5,.24,3.55),black)
        box((1.6,s*5.14,.52),(5.8,.13,.89),glow)
        for k in range(3):
            box((-3+k*.92,s*5.16,-.76),(.4,.18,1.03),steel)
        box((.4,0,s*4.45),(11,5,1.46),dark,.48)
        box((1.3,0,s*5.18),(6.3,1.34,.22),glow)
    # The two small diagonals share the rig's enhancement bit.
    for s in (-1,1):
        box((-3.2,s*.92,5.23),(.85,2.24,.22),ice,.08,s*.52)
    if kind=='Pistol':
        box((13.15,0,0),(10.4,6.5,7.75),dark,.72)
        box((15,0,3.86),(8.5,2,.7),steel)
        for s in (-1,1):
            box((13,s*3.23,.8),(7,.3,1),glow)
        pin((18.5,0,0),3.7,3,steel,n=8)
        pin((20,0,0),3.1,.6,black)
        pin((20.35,0,0),1.94,.16,glow)
    if kind=='Gun':
        for i in range(6):
            y,z=2.82*cos(i*pi/3),2.82*sin(i*pi/3)
            pin((18,y,z),1.14,20,steel,n=12)
            pin((28,y,z),1.16,1.1,dark,n=12)
            pin((28.56,y,z),.76,.08,black,n=12)
            pin((28.61,y,z),.41,.04,glow,n=12)
        for x in (10,22,25):
            pin((x,0,0),4.44,1.66,dark)
            pin((x,0,0),4.52,.53,glow)
    if kind=='Laser':
        pin((14.8,0,0),3.42,13.6,black)
        for x in (9,11,13,15,17,19):
            pin((x,0,0),3.73,1,glow)
        for s in (-1,1):
            box((15.8,0,s*3.99),(17.2,6.6,1.77),steel,.52)
            box((16,0,s*4.91),(14.5,1.5,.26),glow)
        pin((21.6,0,0),3.65,2.1,dark)
        pin((22.74,0,0),2.88,.37,glow)
        pin((23,0,0),1.83,.26,plasma)
    if kind=='Cannon':
        for s in (-1,1):
            box((22,0,s*3.25),(30,6.7,3.84),dark,.66)
            box((23,0,s*1.38),(29,4.9,.54),glow)
            box((36.5,0,s*3.25),(3,7.2,4.52),steel,.38)
            box((38,0,s*3.25),(.25,5.6,2.12),black)
            box((38.14,0,s*3.25),(.13,3.9,.96),glow)
        for i in range(5):
            x=10+4.5*i
            box((x,0,0),(2.66,10,12),steel,.46)
            box((x,0,0),(.74,10.2,12.2),glow,.15)


# Original J_Pitch to bore separations from Gatling and Twin_rails.
for arm,side in [('Front',0),('Carriage',-1),('LaserSeat',1),('Prism',-1),('Rail',1)]:
    kinds=['Pistol','Gun','Laser'] if arm not in ('Rail','Prism') else ['Cannon' if arm=='Rail' else 'Laser']
    for kind in kinds:
        origin=Vector()
        factor=1.
        if arm=='Front':
            # Long_rifle begins at X=4.6, just under the 60.14 cm deck.
            pin((.76,0,0),1.65,.92,dark)
            pin((2.65,0,0),3.45,3.2,steel)
            pin((3.9,0,0),3.54,.47,glow)
            origin=Vector((10,0,0))
            factor=.66
        else:
            if arm in ('Carriage','Rail'):
                d=7 if arm=='Carriage' else 6.8
                pin((0,side*1.45,0),3.76,3.14,steel,'Y')
                pin((0,side*1,0),3.89,.56,glow,'Y')
                pin((0,side*3,0),3.34,2.8,dark,'Y')
                origin=Vector((0,side*d,0))
            elif arm=='Prism':
                # Left carrier already has a cast boss at Y=-22.8 Z=64.4.
                pin((0,2.2,-3.1),1.62,2.4,steel,'Y')
                pin((0,.3,0),3.55,3.8,dark,'Y')
                pin((0,1.9,0),3.6,.46,glow,'Y')
                origin=Vector((0,-2.5,0))
            else:
                # Jaw on the ring, riser and cross-pin of the original saddle.
                h=7.79
                box((0,-side*5.9,-h+1.2),(8,4.2,2.4),steel,.42)
                box((0,-side*6,-h/2),(5.5,3.2,h),dark,.57)
                pin((0,-side*5.7,0),3.48,4.7,steel,'Y')
                pin((0,-side*7.6,0),3.6,.43,glow,'Y')
            pin((0,side*5.21,0),3.6,.94,dark,'Y')
            pin((0,side*5.74,0),2.76,.27,glow,'Y')
            pin((0,side*5.94,0),1.96,.29,steel,'Y',8)
            pin((0,side*6.12,0),1.03,.18,black,'Y',8)
        receiver(kind)
        emit(arm+'_'+kind)
factor=1.
origin=Vector()
for size in (0,1,2):
    if size!=1:
        vs=bmesh.ops.create_uvsphere(mesh,u_segments=40,v_segments=24,radius=9 if not size else 7.1)['verts']
        finish(vs,(0,0,0),plasma)
    if size==1:
        for s in (-1,1):
            vs=bmesh.ops.create_icosphere(mesh,subdivisions=1,radius=1)['verts']
            for v in vs:v.co=Vector((v.co.x*6.8,v.co.y*5.2,v.co.z*13.5))
            finish(vs,(0,s*7.8,0),plasma)
    if size==2:
        # Three open bands, coaxial and banked towards the viewer.
        for j in range(3):
            r=10+j*4.75
            for k in range(8):
                rings=[]
                for i in range(10):
                    a=(k+i*.84/9+j*.25)*pi/4
                    ring=[]
                    for dr,dz in ((-1.25,-1.15),(1.25,-1.15),(1.25,1.15),(-1.25,1.15)):
                        p=Vector(((r+dr)*cos(a),(r+dr)*sin(a),dz))
                        ring.append(mesh.verts.new(Matrix.Rotation(math.radians(39),3,'Y')@p))
                    if rings:
                        for m in range(4):
                            mesh.faces.new((rings[-1][m-1],rings[-1][m],ring[m],ring[m-1])).material_index=glow
                    rings.append(ring)
                mesh.faces.new(rings[0][::-1]).material_index=steel
                mesh.faces.new(rings[-1]).material_index=steel
    emit(('Orb','Pair','Reactor')[size])
