"""Blender batch export. Run after the Noctis layout is generated."""
import bpy, bmesh, json, math, random
from pathlib import Path
from mathutils import Vector as V, Matrix as M
import numpy as np

out=Path(__file__).resolve().parents[2]/'Saved/Noctis'
frames=json.loads((out/'layout.json').read_text())['poses']
bpy.ops.wm.read_factory_settings(use_empty=True)
random.seed(903)
steel='505d69'
grey='89959f'
white='bec6c8'
edge='323d49'
rubber='151c24'
orange='ef7928'
brass='ffbd34'
ice='a2e8ff'
verts,faces,colors=[],[],[]
def add(bm,tint,r=0):
    if r:
        bmesh.ops.bevel(bm,geom=list(bm.edges),offset=r,segments=2,affect='EDGES',clamp_overlap=True)
    bm.normal_update()
    bmesh.ops.triangulate(bm,faces=list(bm.faces))
    bm.verts.index_update()
    k=len(verts)
    verts.extend([p.co[:] for p in bm.verts])
    colors.extend([[*(pow(int(tint[i:i+2],16)/255,2.2) for i in (0,2,4)),1]]*len(bm.verts))
    faces.extend([[k+p.index for p in f.verts] for f in bm.faces])
    bm.free()
def box(pos,size,c,r=0,angle=0,axis='Y'):
    bm=bmesh.new()
    bmesh.ops.create_cube(bm,size=1,matrix=M.Translation(pos)@M.Rotation(math.radians(angle),4,axis)@M.Diagonal((*size,1)))
    add(bm,c,r)
def rod(a,b,r,c,n=12,bevel=0):
    a,b=V(a),V(b)
    bm=bmesh.new()
    bmesh.ops.create_cone(bm,cap_ends=True,segments=n,radius1=r,radius2=r,depth=(a-b).length,matrix=M.Translation((a+b)/2)@(b-a).to_track_quat('Z','Y').to_matrix().to_4x4())
    add(bm,c,bevel)
def bar(a,b,w,d,c,r=0):
    a,b=V(a),V(b)
    bm=bmesh.new()
    bmesh.ops.create_cube(bm,size=1,matrix=M.Translation((a+b)/2)@V((0,0,1)).rotation_difference((b-a).normalized()).to_matrix().to_4x4()@M.Diagonal((w,d,(b-a).length,1)))
    add(bm,c,r)
def prism(profile,y,w,c,r):
    bm=bmesh.new()
    rings=[[bm.verts.new((x,y+s*w/2,z)) for x,z in profile] for s in (-1,1)]
    a,b=rings
    for i in range(len(a)):bm.faces.new((a[i-1],a[i],b[i],b[i-1]))
    bm.faces.new(a);bm.faces.new(b)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    add(bm,c,r)
def export(name,warp=False):
    v=np.array(verts,dtype=float)
    if warp:
        p=np.array([frames[str(k)] for k in range(-322,-292)])
        u=np.clip(v[:,0]+322,0,28.999)
        i=u.astype(int)
        p,x,z=(p[i]+(p[i+1]-p[i])*(u-i)[:,None,None]).transpose(1,0,2)
        v=p+np.cross(z,x)*v[:,1,None]+z*v[:,2,None]
    f=np.array(faces)[:,::-1]
    v*=np.array([1,-1,1])
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(v.tolist(),[],f.tolist())
    mesh.update()
    triangles=v[f]
    dim=np.argmax(abs(np.cross(triangles[:,1]-triangles[:,0],triangles[:,2]-triangles[:,0])),axis=1)
    uv=np.stack([np.take_along_axis(triangles,((dim+i)%3)[:,None,None],axis=2)[:,:,0] for i in (1,2)],axis=2)
    mesh.uv_layers.new(name='UVMap').data.foreach_set('uv',np.ascontiguousarray(uv,dtype=np.float32).ravel())
    mesh.color_attributes.new(name='Tint',type='BYTE_COLOR',domain='POINT').data.foreach_set('color',np.array(colors,dtype=np.float32).ravel())
    obj=bpy.data.objects.new(name,mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    bpy.ops.export_scene.fbx(filepath=str(out/(name+'.fbx')),use_selection=True,axis_forward='-Y',axis_up='Z',mesh_smooth_type='FACE',colors_type='LINEAR')
    bpy.data.objects.remove(obj,do_unlink=True)
    print(name,len(f))
    verts.clear();faces.clear();colors.clear()

# Handle pivots at the centre of the toothed sector; the grip is 52 cm above it.
box((0,0,.12),(.076,.087,.37),orange,.009)
box((0,0,.082),(.081,.091,.134),steel,.006)
for s in (-1,1):
    box((s*.038,0,.222),(.006,.034,.143),edge,.002)
    bar((0,0,.285),(0,s*.151,.396),.063,.068,orange,.009)
    bar((0,s*.151,.396),(0,s*.151,.522),.068,.066,orange,.009)
    rod((0,s*.18,.52),(0,s*.193,.52),.029,steel,8,.003)
    rod((0,s*.193,.52),(0,s*.2,.52),.021,grey,6,.002)
rod((0,-.133,.52),(0,.133,.52),.047,orange,10,.005)
for y in (-.114,.114):rod((0,y-.006,.52),(0,y+.006,.52),.049,'bf591c')
export('SM_BM_RailHandle')

# Station base origin 52 cm above the floor.
box((0,0,-.487),(.91,.74,.066),edge,.018)
box((0,0,-.445),(.852,.697,.055),steel,.014)
box((0,0,-.39),(.774,.64,.083),rubber,.009)
for s in (-1,1):
    for i in range(-5,6):
        box((s*.389,i*.051,-.385),(.008,.026,.074),brass,.002,31,'X')
    for i in range(-6,7):box((i*.051,s*.322,-.385),(.026,.009,.074),brass,.002,31)
    for t in (-1,1):
        x,y=s*.378,t*.295
        rod((x,y,-.429),(x,y,-.411),.035,rubber)
        rod((x,y,-.41),(x,y,-.385),.024,grey,6,.003)
prism([(-.341,-.368),(.341,-.368),(.341,.018),(.181,.269),(-.181,.269),(-.341,.018)],0,.534,steel,.015)
for s in (-1,1):
    y=s*.241
    prism([(-.362,-.36),(.362,-.36),(.362,-.034),(.20,.302),(.122,.365),(-.113,.365),(-.216,.284),(-.362,-.034)],y,.112,white,.014)
    prism([(-.284,-.31),(.284,-.31),(.284,-.07),(.132,.228),(-.132,.228),(-.284,-.07)],s*.3,.016,edge,.006)
    prism([(-.261,-.287),(.261,-.287),(.261,-.079),(.121,.199),(-.121,.199),(-.261,-.079)],s*.312,.014,grey,.005)
    for x,z in [(-.235,-.26),(.235,-.26),(-.097,.16),(.097,.16)]:
        rod((x,s*.312,z),(x,s*.333,z),.017,steel,6,.002)
    for w,R,c in [(.33,.086,rubber),(.35,.064,steel),(.37,.037,edge)]:
        rod((0,s*.30,-.095),(0,s*w,-.095),R,c,12,.004)
    box((s*.344,0,-.151),(.028,.355,.296),edge,.01)
    box((s*.36,0,-.151),(.018,.316,.255),grey,.007)
    for z in (-.224,-.193,-.162):box((s*.37,0,z),(.008,.209,.012),steel)
    box((s*.375,0,-.065),(.01,.144,.025),ice,.003)
rod((0,-.185,.346),(0,.185,.346),.173,rubber,36)
for s in (-1,1):
    rod((0,s*.068,.346),(0,s*.174,.346),.191,steel,32,.006)
    rod((0,s*.13,.346),(0,s*.148,.346),.199,grey,32,.004)
    for i in range(-6,7):
        a=i*.235
        box((.193*math.sin(a),s*.089,.346+.193*math.cos(a)),(.026,.048,.025),grey,.003,math.degrees(a))
export('SM_BM_RailConsole')

# Curved approach. The left opening is kept clear for the original escape shaft.
def fragment(p,size,c):
    bm=bmesh.new()
    bmesh.ops.create_icosphere(bm,subdivisions=1,radius=1)
    for v in bm.verts:
        v.co=V([p[i]+size[i]*v.co[i]*random.uniform(.76,1.1) for i in range(3)])
    add(bm,c)
def lining(x,s,w):
    for y,z,d,h,c in [(3.12,1.95,.26,4.04,edge),(2.95,1.56,.16,2.04,grey),(2.94,2.82,.15,.44,steel),
                      (2.89,3.52,.34,.62,white),(2.89,.317,.35,.55,white),(2.79,.134,.18,.22,edge),
                      (2.84,.762,.053,.064,steel),(2.843,2.396,.055,.048,steel)]:
        box((x,s*y,z),(w-.008,d,h),c,.014)
    if w>1.45:
        box((x,2.828*s,1.56),(w-.32,.086,1.43),white,.034)
        box((x,2.83*s,2.87),(w-.42,.06,.36),rubber,.016)
        for k in range(4):box((x,2.78*s,2.74+.082*k),(w-.49,.071,.027),steel)
        for j in (-1,1):
            for k in (.98,2.14):
                rod((x+j*(w/2-.25),s*2.79,k),(x+j*(w/2-.25),s*2.77,k),.032,steel,6)
        box((x-w/2+.075,2.76*s,1.83),(.15,.29,3.64),edge,.025)
        box((x-w/2+.075,2.60*s,1.8),(.109,.052,2.52),grey,.01)
        box((x-w/2+.075,2.59*s,2.42),(.112,.055,.23),orange)
for j in range(28):
    x=-321.5+j
    box((x,0,-.081),(1.002,6.29,.162),'646b73')
    box((x,0,3.93),(1.006,6.39,.22),edge)
    for s in (-1,1):
        box((x,s*2.41,.004),(.994,.027,.008),grey)
        box((x,s*2.03,.006),(.99,.476,.012),rubber)
        for k in range(9):box((x+(k-4)*.11,s*2.03,.013),(.054,.45,.014),steel)
        box((x,s*1.71,.004),(.99,.025,.01),brass)
        if j<6:lining(x,s,1.)
    if j%3==0:
        box((x,0,3.76),(.18,5.88,.16),steel,.023)
        for s in (-1,1):box((x,1.81*s,3.664),(.123,1.02,.046),ice,.012)
    if j>5 and j%2==0:
        for s in (-1,1):
            if s<0 and -306<x<-300:continue
            lining(x+.5,s,2.)
    if j%2==0:box((x-.48,0,.004),(.028,3.39,.008),edge)
# Torn inner shell, tied into the rock bed with exposed reinforcing rods.
for s in (-1,1):
    for j in range(9):
        x=-321.7+.67*j
        for k in range(6):
            fragment((x,s*(2.38+random.uniform(-.14,.19)),.31+k*.666),(.59,.63,.65),random.choice(['625e5c','777069','514e4b','817b74']))
        for k in range(5):
            r=random.uniform(.07,.34)
            fragment((x+random.uniform(-.29,.29),s*random.uniform(1.39,1.98),r*.48),(r*1.24,r*.9,r*.87),random.choice(['736961','625e58','928577']))
    for k in range(6):
        z=.48+k*.49
        a=(-316.42,s*2.81,z)
        b=(-316.97,s*1.99,z+.084)
        rod(a,b,.027,edge,8)
        rod(b,(-317.29,s*1.76,z-.085),.027,edge,8)
export('SM_BM_BreachGallery',True)
# Left-hand doorway and an armoured transition into the preserved junction.
for s in (-1,1):
    for y in [-3.13,-7.45]:
        box((-303+2.43*s,y,1.79),(1.18,.44,3.64),steel,.052)
        box((-303+1.93*s,y,1.55),(.28,.59,3.1),edge,.03)
        box((-303+1.92*s,y+.306,1.53),(.18,.061,2.83),white,.018)
        bar((-303+1.93*s,y,2.74),(-303+1.27*s,y,3.44),.29,.58,edge,.025)
        box((-303+1.92*s,y+.347,2.18),(.16,.033,.46),ice)
    for j in range(2):
        y=-4.36-j*2
        box((-303+2.79*s,y,1.86),(.33,2.04,3.95),steel,.02)
        box((-303+2.6*s,y,1.63),(.12,1.89,2.33),grey,.036)
        box((-303+2.52*s,y,1.63),(.085,1.6,1.98),white,.022)
        for k in range(4):box((-303+2.55*s,y,2.91+k*.11),(.14,1.76,.052),edge)
for y in [-3.13,-7.45]:
    box((-303,y,3.66),(5.96,.58,.59),steel,.046)
    box((-303,y+.31,3.597),(2.15,.06,.088),ice)
    box((-303,y,.016),(3.6,.52,.032),steel,.015)
box((-303,-5.53,-.116),(6,5.10,.23),steel)
box((-303,-5.53,3.94),(6,5.1,.25),edge)
for j in range(24):
    box((-303,-3.33-.19*j,.005),(1.04,.105,.014),grey)
for x in [-304.55,-301.45]:
    box((x,-5.4,.005),(.044,4.72,.012),brass)
# Seal the far unused spur behind the room.
box((-303,-16.65,1.92),(7.91,.51,4.45),steel,.065)
export('SM_BM_RefugeJunction',True)
