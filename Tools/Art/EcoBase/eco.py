import bpy, bmesh, math, terrain as t, numpy as np
from math import *
from mathutils import Vector,Matrix
from mathutils.bvhtree import BVHTree
tree=BVHTree.FromPolygons(t.verts.tolist(),t.idx.tolist(),all_triangles=True)
def ground(x,y):
    p=tree.ray_cast((x,y,30),(0,0,-1),170)[0]
    return p.z if p else None
def radial(x,y):
    p=tree.ray_cast((0,0,-t.R),Vector((x,y,t.R)).normalized(),410)[0]
    return tuple(p) if p and p.z>-140 else None

mats={}
def matl(name,color,metal=0,rough=.5,emit=0,alpha=1):
    if name in mats:return mats[name]
    mat=mats[name]=bpy.data.materials.new('MI_Eco_'+name)
    mat.use_nodes=True
    c=(*color[:3],1)
    mat.diffuse_color=(*color[:3],alpha)
    mat.metallic=metal
    mat.roughness=rough
    nt=mat.node_tree
    bs=nt.nodes.get('Principled BSDF')
    def p(k,v):bs.inputs[k].default_value=v
    def node(k):return nt.nodes.new('ShaderNode'+k)
    link=nt.links.new
    p('Base Color',c);p('Roughness',rough);p('Metallic',metal);p('Alpha',alpha)
    if emit:p('Emission Color',c);p('Emission Strength',emit)
    if name=='glass':
        p('Coat Weight',.45);p('Coat Roughness',.07)
        layer=node('LayerWeight')
        m=node('MapRange')
        m.inputs[3].default_value=.066;m.inputs[4].default_value=.325
        link(layer.outputs['Facing'],m.inputs[0]);link(m.outputs[0],bs.inputs['Alpha'])
    if name in ['mars','floor','concrete','white','titan']:
        coords=node('TexCoord').outputs['Object']
        def noise(scale,detail):
            nd=node('TexNoise')
            nd.inputs['Scale'].default_value=scale;nd.inputs['Detail'].default_value=detail
            link(coords,nd.inputs['Vector']);return nd.outputs[0]
        n=noise(dict(mars=4,floor=165,concrete=45,white=130,titan=190)[name],4)
        bump=node('Bump')
        bump.inputs['Strength'].default_value=dict(mars=.55,floor=.33,concrete=.35,white=.09,titan=.09)[name]
        bump.inputs['Distance'].default_value=.085 if name=='mars' else .0013
        link(n,bump.inputs['Height']);link(bump.outputs[0],bs.inputs['Normal'])
        if name=='mars':
            mix=node('MixRGB');mix.inputs[0].default_value=.47
            link(noise(.19,7),mix.inputs[1]);link(n,mix.inputs[2])
            ramp=node('ValToRGB');cr=ramp.color_ramp
            cr.elements[0].position=.25;cr.elements[0].color=(.102,.031,.021,1)
            cr.elements[1].position=.76;cr.elements[1].color=(.61,.286,.122,1)
            cr.elements.new(.5).color=(.348,.118,.054,1)
            link(mix.outputs[0],ramp.inputs[0]);link(ramp.outputs[0],bs.inputs['Base Color'])
    if name=='pv':
        sep=node('SeparateXYZ');link(node('TexCoord').outputs['Generated'],sep.inputs[0])
        def op(k,u,v):
            nd=node('Math');nd.operation=k;link(u,nd.inputs[0])
            if isinstance(v,(float,int)):nd.inputs[1].default_value=v
            else:link(v,nd.inputs[1])
            return nd.outputs[0]
        def grid(i,f):return op('LESS_THAN',op('FRACT',op('MULTIPLY',sep.outputs[i],f),0),.042)
        mix=node('MixRGB');mix.inputs[1].default_value=c;mix.inputs[2].default_value=(.46,.56,.69,1)
        link(op('MAXIMUM',grid(0,12),grid(1,18)),mix.inputs[0]);link(mix.outputs[0],bs.inputs['Base Color'])
    for i,nd in enumerate(nt.nodes):
        nd.location=((i%5-5)*300,-(i//5)*550) if i>=2 else (300*i,250)
    return mat
def palette():
    for k,v in dict(white=((.83,.811,.75),.12,.55),titan=((.55,.399,.245),.85,.29),
        dark=((.064,.081,.103),.47,.36),black=((.014,.021,.028),.2,.51),orange=((1,.145,.014),.21,.37),
        blue=((.012,.148,.89),.27,.32),yellow=((1,.62,.016),.17,.39),glass=((.09,.355,.53),.52,.063,0,.18),
        cyan=((.165,.78,1),.07,.24,3),light=((1,.9,.74),0,.28,4),amber=((1,.24,.023),.1,.38,.48),
        red=((.91,.034,.014),.13,.32,.65),concrete=((.37,.337,.30),.08,.76),floor=((.22,.26,.29),.49,.43),
        pv=((.018,.053,.155),.55,.23),steel=((.43,.49,.56),.78,.29),grey=((.43,.48,.51),.2,.46),
        mars=((.38,.14,.08),0,.94),visor=((.031,.067,.085),.83,.12)).items():matl(k,*v)

def group(name):
    global current
    current=bpy.data.collections.get(name)
    if current is None:
        current=bpy.data.collections.new(name)
        bpy.context.scene.collection.children.link(current)
    return current
def attach(name,data,mat):
    o=bpy.data.objects.new(name,data);current.objects.link(o)
    m=mats[mat] if isinstance(mat,str) else mat
    data.materials.append(m)
    if m==mats['glass']:o.visible_shadow=False
    return o
def place(o,center,rot):
    o.location=center
    if rot is not None:o.rotation_euler=rot.to_euler() if isinstance(rot,Matrix) else rot
    return o
def mesh(name,verts,faces,mat,smooth=False,bev=0):
    me=bpy.data.meshes.new(name)
    me.from_pydata(verts,[],faces)
    bm=bmesh.new();bm.from_mesh(me)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    for edge in bm.edges:
        edge.smooth=edge.calc_face_angle(0)<.55
    for f in bm.faces:f.smooth=bool(smooth or bev)
    bm.to_mesh(me);bm.free()
    o=attach(name,me,mat)
    if bev:
        b=o.modifiers.new('Rolled edges','BEVEL')
        b.segments=3 if bev>=.045 else 2;b.width=bev;b.angle_limit=.56
        b.harden_normals=True
    return o
def box(name,center,size,mat,bev=.03,rot=None):
    x,y,z=[v/2 for v in size]
    v=[(i,j,k) for k in (-z,z) for i,j in ((-x,-y),(x,-y),(x,y),(-x,y))]
    return place(mesh(name,v,[(3,2,1,0),(4,5,6,7)]+[(i,(i+1)%4,4+(i+1)%4,i+4) for i in range(4)],mat,False,min(bev,min(size)*.425)),center,rot)
def cyl(name,center,r,h,mat,bev=.01,rot=None,seg=64):
    v=[(r*cos(tau*i/seg),r*sin(tau*i/seg),k) for k in (-h/2,h/2) for i in range(seg)]
    f=[tuple(reversed(range(seg))),tuple(range(seg,2*seg))]+[(i,(i+1)%seg,seg+(i+1)%seg,i+seg) for i in range(seg)]
    o=place(mesh(name,v,f,mat,True,min(bev,.43*h,r*.4)),center,rot);o['segments']=seg
    return o
def beam(name,a,b,width,depth,mat,bev=.02):
    a,b=Vector(a),Vector(b)
    return box(name,(a+b)*.5,(width,depth,(b-a).length),mat,bev,(b-a).to_track_quat('Z','Y').to_matrix())
def rod(name,a,b,r,mat,seg=48):
    a,b=Vector(a),Vector(b)
    return cyl(name,(a+b)*.5,r,(b-a).length,mat,0,(b-a).to_track_quat('Z','Y').to_matrix(),seg)
def sweep(name,rows,mat,closed,bev):
    n=len(rows);d=len(rows[0]);f=[]
    for i in range(n if closed else n-1):
        a=i*d;b=(i+1)%n*d
        for j in range(d):
            k=(j+1)%d;f.append((a+j,a+k,b+k,b+j))
    if not closed:f.extend([tuple(reversed(range(d))),tuple(range(d*(n-1),d*n))])
    o=mesh(name,[tuple(p) for row in rows for p in row],f,mat,True,bev);o['segments']=n-int(not closed)
    return o
def ring(name,center,ri,ro,h,mat,bev=.01,seg=96,start=0,end=tau):
    full=abs(abs(end-start)-tau)<1e-6
    rows=[[(r*cos(a),r*sin(a),z) for r,z in ((ri,-h/2),(ro,-h/2),(ro,h/2),(ri,h/2))] for a in np.linspace(start,end,seg+int(not full),endpoint=not full)]
    return place(sweep(name,rows,mat,full,min(bev,.43*h,.43*(ro-ri))),center,None)
def pipe(name,points,r,mat,closed=False,seg=16):
    pts=[Vector(p) for p in points]
    if (pts[-1]-pts[0]).length<1e-6:pts.pop();closed=True
    rows=[];u=None
    for i,p in enumerate(pts):
        a=pts[i-1] if i or closed else p;b=pts[(i+1)%len(pts)] if closed or i+1<len(pts) else p
        t=((b-p).normalized()+(p-a).normalized()).normalized()
        if u is None:u=Vector((0,0,1)) if abs(t.z)<.9 else Vector((1,0,0))
        v=t.cross(u).normalized();u=v.cross(t).normalized()
        rows.append([p+u*(r*cos(tau*j/seg))+v*(r*sin(tau*j/seg)) for j in range(seg)])
    return sweep(name,rows,mat,closed,0)
def label(name,txt,center,size,mat,rot=(pi/2,0,0)):
    data=bpy.data.curves.new(name,'FONT')
    data.body=txt;data.size=size;data.align_x='CENTER';data.align_y='CENTER';data.resolution_u=5
    data.extrude=.0015
    return place(attach(name,data,mat),center,rot)

def human(x,y,z,yaw=0):
    old=current.name
    group('Scale | 1800 mm')
    R=Matrix.Rotation(yaw,3,'Z')
    def at(p):return Vector((x,y,z))+R@Vector(p)
    def oval(p,s,m):
        rows=[[(s[0]*cos(q)*cos(a),s[1]*cos(q)*sin(a),s[2]*sin(q)) for a in np.linspace(0,tau,48,endpoint=False)] for q in np.linspace(-1.49,1.49,13)]
        return place(sweep('EVA | '+m,rows,m,False,0),at(p),R)
    def part(a,b,r,m):rod('EVA | '+m,at(a),at(b),r,m)
    for i in [-1,1]:
        foot=(i*.137,i*.052,.125);knee=(i*.126,-.035,.51);hip=(i*.107,0,.91)
        shoulder=(i*.231,0,1.37);elbow=(i*.287,.01,1.099);hand=(i*.267,-.112,.887)
        box('EVA | sole',at((foot[0],foot[1]-.044,.065)),(.186,.304,.13),'dark',.054,R)
        part(foot,knee,.089,'white');part(knee,hip,.105,'grey')
        oval(knee,(.097,.102,.11),'dark')
        part(shoulder,elbow,.073,'white');part(elbow,hand,.073,'white')
        oval(shoulder,(.092,.106,.10),'orange');oval(elbow,(.079,.083,.09),'dark');oval(hand,(.062,.071,.094),'black')
    oval((0,0,.93),(.222,.163,.186),'dark')
    oval((0,0,1.22),(.242,.172,.335),'white')
    box('EVA | O2',at((0,.164,1.25)),(.331,.174,.48),'dark',.05,R)
    box('EVA | regulator',at((0,-.159,1.29)),(.244,.061,.142),'titan',.016,R)
    cyl('EVA | seal',at((0,0,1.49)),.158,.085,'dark')
    oval((0,0,1.65),(.146,.154,.1505),'white')
    oval((0,-.068,1.65),(.137,.132,.112),'visor')
    group(old)
