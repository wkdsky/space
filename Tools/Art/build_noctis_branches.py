"""Author the Noctis branch modules in metres. Local X follows the branch."""
from pathlib import Path
import bpy
import json
import math
import random
from mathutils import Vector, Matrix

root = Path(__file__).resolve().parents[2]
out = root / 'SourceArt/MarsSystem/Mars/Underground/NoctisBranches'
out.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
rng = random.Random(81073)
swatches = {'Basalt':'413c39','BasaltAsh':'504945','Ironstone':'59453b','SlagSkin':'6f4635',
            'Melt':'e04e22','Slate':'36434b','SlateBed':'46535a','Rime':'61757c',
            'Ice':'80b5c1','Cold':'2cc8e8','Shale':'795642','Ochre':'91694e',
            'Silt':'6a4d40','Steel':'505356','Carbon':'373838','Rust':'885f45',
            'Paint':'b0a594','Amber':'e8b040','Mineral':'b07849'}
mats={}
for name,color in swatches.items():
    m=bpy.data.materials.new(name)
    rgb=tuple((int(color[i:i+2],16)/255)**2.2 for i in (0,2,4))+(1,)
    m.diffuse_color=rgb
    m.use_nodes=True
    bs=next(n for n in m.node_tree.nodes if n.type=='BSDF_PRINCIPLED')
    bs.inputs['Base Color'].default_value=rgb
    bs.inputs['Roughness'].default_value=.34 if name=='Ice' else .92
    bs.inputs['Specular IOR Level'].default_value=.19
    mats[name]=m
verts,faces,inks=[],[],[]
models={}
stats={}
def piece(points,polys,ink):
    start=len(verts)
    verts.extend(points)
    faces.extend(tuple(start+i for i in f) for f in polys)
    inks.extend([ink]*len(polys) if isinstance(ink,str) else ink)
def rings(rows,ink):
    n=len(rows[0])
    polys=[tuple(reversed(range(n))),tuple(range((len(rows)-1)*n,len(rows)*n))]
    polys.extend((i*n+j,i*n+(j+1)%n,(i+1)*n+(j+1)%n,(i+1)*n+j) for i in range(len(rows)-1) for j in range(n))
    piece([p for row in rows for p in row],polys,ink)
def tube(a,b,r,ink,n=6,end=None,phase=0):
    a,b=Vector(a),Vector(b)
    basis=(b-a).to_track_quat('Z','Y').to_matrix()
    rings([[p+basis@Vector((radius*math.cos(j*math.tau/n+phase),radius*math.sin(j*math.tau/n+phase),0)) for j in range(n)] for p,radius in ((a,r),(b,r if end is None else end))],ink)
def beam(a,b,w,h,ink):
    a,b=Vector(a),Vector(b)
    basis=(b-a).to_track_quat('Z','Y').to_matrix()
    rings([[p+basis@Vector((s*w/2,t*h/2,0)) for s,t in ((-1,-1),(1,-1),(1,1),(-1,1))] for p in (a,b)],ink)
def rock(p,r,ink,n=7,lean=.15):
    x,y,z=p
    sx,sy,sz=r
    contour=[(math.cos(i*math.tau/n)*rng.uniform(.8,1),math.sin(i*math.tau/n)*rng.uniform(.83,1)) for i in range(n)]
    rings([[(x+sx*(a*s+offset),y+sy*b*s,z+sz*(h+rng.uniform(-.05,.05))) for a,b in contour] for h,s,offset in ((0,.80,0),(.45,1,.03),(.96,.63,lean))],ink)
def finish(name,limit=2200):
    key='SM_Noctis_'+name
    mesh=bpy.data.meshes.new(key)
    # UE FBX mirrors the second horizontal axis. Author in UE local coordinates.
    mesh.from_pydata([(p[0],-p[1],p[2]) for p in verts],[],[f[::-1] for f in faces])
    slots=list(dict.fromkeys(inks))
    for s in slots:mesh.materials.append(mats[s])
    for f,s in zip(mesh.polygons,inks):f.material_index=slots.index(s)
    mesh.update()
    obj=bpy.data.objects.new(key,mesh)
    scene.collection.objects.link(obj)
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    mesh.calc_loop_triangles()
    count=len(mesh.loop_triangles)
    assert count<=limit,(key,count)
    bpy.ops.export_scene.fbx(filepath=str(out/(key+'.fbx')),use_selection=True,axis_forward='-Y',axis_up='Z',mesh_smooth_type='FACE')
    models[name]=obj
    stats[name]=count
    verts.clear();faces.clear();inks.clear()

# Wall ensembles: offset hexagonal prisms, laminar frost slabs, and bolted scree.
for biome in range(3):
    for chamber in (False,True):
        length=8 if chamber else 6
        if biome==0:
            for j in range(2):
                for i in range(9 if chamber else 7):
                    x=-length/2+i*(length/(8 if chamber else 6))+rng.uniform(-.15,.15)
                    y=.64*j+rng.uniform(-.12,.12)
                    height=(3.9 if chamber else 2.7)+j*.98+1.1*math.cos(x*.88+j)+rng.uniform(-.48,.48)
                    tube((x,y,-.23),(x+.17*math.sin(x),y+.26,height),.54 if j else .69,rng.choice(('Basalt','BasaltAsh','Ironstone')),6,.53,.2)
                    if i%3==0:rock((x-.15,y-.53,-.07),(.8,.56,.55),'SlagSkin')
            finish('N6_CalderaArch' if chamber else 'N6_ColumnSeg')
        if biome==1:
            for i in range(4 if chamber else 3):
                x=-length*.40+i*2.08
                for row in range(4):
                    rock((x+row*.23,row*.19,row*.69-.28),(1.85,.78,1.18),('Slate','SlateBed','Slate','Rime')[row],6,-.24)
                tube((x,.63,2.26),(x+.64,-.8,4.9),.71,'SlateBed',5,.37)
                if i%2==0:rock((x+.48,-.48,-.18),(.68,.58,1.36),'Ice',5,-.55)
            finish('N7_FrozenChamber' if chamber else 'N7_RiftSeg')
        if biome==2:
            for row in range(4):
                for i in range(4):
                    rock((-length*.4+length*i*.25+(.38 if row%2 else 0),row*.17,row*.55-.23),(length*.22,.82,.96),('Silt','Ochre','Shale','Ochre')[row],6,-.20)
            # Tensioned wire diamonds span two surface plates, stood off the rock.
            for i in range(-4,11):
                for slope in (-1,1):
                    x0=i*.65-length/2
                    lo=max(0,( -length/2-x0)/slope) if slope>0 else max(0,(length/2-x0)/slope)
                    hi=min(2.6,( length/2-x0)/slope) if slope>0 else min(2.6,(-length/2-x0)/slope)
                    if hi-lo>.08:beam((x0+slope*lo,-.77+.085*lo,.32+lo),(x0+slope*hi,-.77+.085*hi,.32+hi),.035,.035,'Steel')
            for x in (-length*.42,0,length*.42):
                for z in (.39,2.68):
                    beam((x,-.91+z*.085,z),(x,-.71+z*.085,z),.32,.32,'Carbon')
                    tube((x,-.99+z*.085,z),(x,-.86+z*.085,z),.087,'Rust')
            finish('N8_CampCavern' if chamber else 'N8_StrataSeg')

for i in range(14):
    x=rng.uniform(-1.32,1.32);y=rng.uniform(-.55,.55)
    tube((x,y,.13),(x+.08,y-.11,-rng.uniform(.46,1.7)),rng.uniform(.11,.27),'Ice' if i%4 else 'Rime',5,.017)
finish('N7_IcicleCluster')
# Veins follow the faceted strike face on the gallery side.
profile=[(-2.48,-.26),(2.48,-.26),(2.5,2.6),(1.86,3.83),(.14,4.09),(-1.88,3.89),(-2.5,2.7)]
front=[(.27,y,z) for y,z in profile]
inner=[(.44+.15*math.sin(i*2.5),y*.58,1.9+(z-1.9)*.58) for i,(y,z) in enumerate(profile)]
center=(.69,-.24,1.62)
back=[(-.36,y,z) for y,z in profile]
n=len(front)
facets=[]
for i in range(n):
    j=(i+1)%n
    facets.extend([(front[i],front[j],inner[i]),(front[j],inner[j],inner[i]),(inner[i],inner[j],center)])
    piece([back[i],back[j],front[j],front[i]],[(0,1,2,3)],'Slate')
piece(back,[tuple(reversed(range(n)))],'Slate')
for i,tri in enumerate(facets):piece(tri,[(0,1,2)],'SlateBed' if i%5 else 'Slate')
def strike_face(y,z):
    for a,b,c in facets:
        det=(b[1]-a[1])*(c[2]-a[2])-(b[2]-a[2])*(c[1]-a[1])
        if abs(det)<1e-8:continue
        u=((y-a[1])*(c[2]-a[2])-(z-a[2])*(c[1]-a[1]))/det
        v=((b[1]-a[1])*(z-a[2])-(b[2]-a[2])*(y-a[1]))/det
        if min(u,v,1-u-v)>=-.001:return a[0]+u*(b[0]-a[0])+v*(c[0]-a[0])+.012
    return .29
for y,z,dy,dz in [(-1.76,.08,.36,.75),(-1.4,.83,-.11,.65),(-1.51,1.48,.77,.57),(-.74,2.05,.31,.86),(-.43,2.91,.81,.66),(-.74,2.05,-.7,.28),(.94,.32,-.37,.71),(.57,1.03,.45,.52)]:
    for step in range(4):
        a,b=step/4,(step+1)/4
        beam((strike_face(y+a*dy,z+a*dz),y+a*dy,z+a*dz),(strike_face(y+b*dy,z+b*dz),y+b*dy,z+b*dz),.019,.034,'Mineral')
finish('EmptyWallVeined',900)
# Broken pressure hull, ring frames, skin plating, exposed bunk and utility lines.
for i,x in enumerate((-2.8,-1.3,.35,1.85)):
    arc=[(x+.12*math.sin(j+i),2*math.cos(j*math.pi/8),.08+(2.65-i*.17)*math.sin(j*math.pi/8)) for j in range(9)]
    for j,(a,b) in enumerate(zip(arc,arc[1:])):
        beam(a,b,.17,.18,'Rust' if i==0 else 'Steel')
        if i<3 and (j>2 or i==0) and (j+i)%7!=2:
            aa=Vector(a);bb=Vector(b);dx=Vector((1.47,0,-.17))
            rings([[aa,bb,bb+dx,aa+dx],[aa+Vector((0,.035,.045)),bb+Vector((0,.035,.045)),bb+dx+Vector((0,.035,.045)),aa+dx+Vector((0,.035,.045))]],'Paint' if (i+j)%3 else 'Steel')
for x in (-1.9,.1):
    for y in (-.92,.02):beam((x,y,0),(x+.25,y+.19,1.52),.068,.072,'Carbon')
for z in (.45,1.32):beam((-1.92,-.5,z),(.44,-.26,z-.22),.93,.15,'Rust')
for y in (-1.69,1.52):tube((-3.16,y,.47),(2.6,y-.15,.19),.086,'Steel')
finish('N8_HabitatWreck',1800)
for v in range(2):
    for j in range(8):rock((rng.uniform(-1.7,1.7),rng.uniform(-.86,.86),-.17),(rng.uniform(.51,1.1),.58,rng.uniform(.48,1.02)),'Silt' if j%2 else 'Shale',5)
    for j in range(4):
        x,y=rng.uniform(-1.7,1.7),rng.uniform(-.9,.9)
        a=(x,y,.18);b=(x+.58,y+.23,.76);c=(x+1.42,y-.12,.9)
        beam(a,b,.18,.22,'Steel');beam(b,c,.18,.22,'Rust')
    for j in range(2):
        x=-1.15+j*1.64;y=rng.uniform(-.55,.55)
        for t,rr,l,ink in [(0,.42,1.0,'Rust'),(.09,.45,.09,'Carbon'),(.78,.45,.09,'Steel')]:
            tube((x+t*.75,y+t*.35,.42+t*.15),(x+(t+l)*.75,y+(t+l)*.35,.42+(t+l)*.15),rr,ink,8)
    finish('N5_ScrapPile'+('_B' if v else ''),900)
for y in (-1.55,1.55):
    beam((-1.55,y,.76),(1.45,y,.16),.31,.47,'BasaltAsh')
    beam((-.95,y,.87),(1.42,y,.4),.16,.12,'Rust')
    for x in (-.7,.38,1.08):tube((x,y-.12,.7-.19*x),(x,y+.12,.7-.19*x),.09,'Steel')
beam((-1.55,0,.31),(1.55,0,-.31),3.12,.14,'Steel')
finish('ReturnChute')
# Slag crust and a narrow grate skirt. The glowing interior stays under the lips.
for j in range(9):
    x=-2.6+j*.65;y=.18*math.sin(j*1.55)
    beam((x,y,.045),(x+.68,.18*math.sin((j+1)*1.55),.048),.30,.047,'Melt')
    for s in (-1,1):rock((x,y+s*.43,-.09),(.57,.31,.21),'SlagSkin',5)
for x in (-.96,-.78,-.6,-.42,-.24,-.06,.12,.30):beam((x,-.77,.17),(x,.77,.17),.078,.074,'Carbon')
finish('N6_SlagGrate')
for y in (-.47,.47):beam((-1.1,y,.04),(1.1,y,.04),.09,.1,'Steel')
for x in (-.9,-.35,.2,.75):tube((x,-.15,.12),(x+.28,.21,.92),.18,'Melt',5,.025)
finish('N6_Eruption')
# Continuous collision hulls, including the turn, the non-climbable ledge, and the merge.
# All samples below are relative to the branch tangent at the junction.
def floor_z(d,s):
    r=268.20+1.69*max(0,min(1,(61-d)/31))
    return math.sqrt(r*r-d*d-s*s)-260
sections=[(29.4,2.49,4.4),(33,2.9,4.75),(38,3.24,5.6),(40,3.4,6.25),(45,3.4,6.25),(48.6,4.25,5.7),(53.5,5.8,6.45),(58,5.3,6.3),(62,3.8,5.1),(65,4.9,5.45),(68,7.2,6.4),(70.3,8.7,6.6),(75.7,8.7,6.6),(79,7.9,6.5),(83,5,5.6),(87,2.45,4.65)]
route=[(87,0,0),(92,0,.1),(95.5,1,.7),(97.8,3.8,1.5),(98,7,2),(96.4,9.9,2.45),(93.3,11.7,2.75),(89,12.4,2.95),(85,12.6,3.15),(81,12.8,3.25),(81,12.8,-.8),(76,13.2,-.7),(69,13.4,-.6),(61,13.4,-.4),(52,13.3,-.15),(46,12.8,0),(43.7,11.7,0),(42.5,9.3,0),(42.5,6,0),(42.5,3.33,0)]
def ribbon(row1,row2,ink):
    a,b,c,d=row1[0],row1[1],row2[1],row2[0]
    piece([a,b,c,d],[(0,2,1),(0,3,2)],ink)
def perimeter(w,h,kind):
    peak=(.24 if kind==1 else -.06)*w
    return [(-w,0),(w,0),(w,.68*h),(.77*w,.84*h),(peak,h),(-.59*w,.91*h),(-w,.68*h)]
for kind,tag in enumerate(('N6','N7','N8')):
    palette=[('Basalt','BasaltAsh','Ironstone'),('Slate','SlateBed','Rime'),('Shale','Ochre','Silt')][kind]
    last=None
    for i,(d,w,h) in enumerate(sections):
        row=[(d,s,floor_z(d,s)+z-(.23 if i==0 and z==0 else 0)) for s,z in perimeter(w,h,kind)]
        if last:
            for j in range(7):
                if (i==4 and j==1) or (kind==1 and i==12 and j==6):continue
                k=(j+1)%7
                ribbon([last[j],last[k]],[row[j],row[k]],palette[0 if j==0 else (j+i//3)%3])
        last=row
    finish(tag+'_BranchLiner')
    last=None
    for i,(d,s,lift) in enumerate(route):
        p=Vector((d,s))
        prev=next((Vector(t[:2]) for t in route[:i][::-1] if tuple(t[:2])!=(d,s)),p)
        nxt=next((Vector(t[:2]) for t in route[i+1:] if tuple(t[:2])!=(d,s)),p)
        direction=((p-prev).normalized()+(nxt-p).normalized()).normalized()
        right=Vector((-direction.y,direction.x))
        w=(2.45 if i==0 else 2.50 if i>=17 else 1.83)
        h=(4.65 if i==0 else 4.25 if i>=17 else 3.95)
        row=[]
        for width,height in perimeter(w,h,kind):
            q=p+right*width
            crown_extension = 4.05 if i==10 and height>0 else 0
            row.append((q.x,q.y,floor_z(q.x,q.y)+lift+height+crown_extension))
        if last:
            for j in range(7):
                k=(j+1)%7
                # The vertical step has a closed riser, but an open shaft above the lip.
                if i==10 and j not in (0,1,6):continue
                if i==10 and j==0:ribbon([last[0],last[1]],[row[0],row[1]],'Carbon')
                elif i!=10:ribbon([last[j],last[k]],[row[j],row[k]],palette[(i//3+j)%3] if j else palette[0])
                else:ribbon([last[j],last[k]],[row[j],row[k]],palette[0])
        if i==10:
            # Close the upper blind wall facing the approach, leaving full lower exit clearance.
            for j in range(2,6):
                k=j+1
                ribbon([last[j],last[k]],[row[j],row[k]],palette[1])
        if i==len(route)-1:
            # Stitch the polygonal bypass crown to the full-height rectangular
            # opening in the gallery. Both lower edges share its floor plane.
            for j in range(2,6):
                a,b=row[j],row[j+1]
                roof=lambda q:(q[0],3.4,floor_z(q[0],3.4)+4.25)
                ribbon([a,b],[roof(a),roof(b)],palette[1])
        last=row
    finish(tag+'_ReturnLiner')
for x in (-1.95,1.95):
    for y in (-.73,.73):
        beam((x,y,.04),(x*.75,y*.77,3.18),.16,.21,'Steel')
        tube((x,y,-.1),(x,y,.19),.31,'Carbon',8)
    for z in (.65,1.85,2.90):beam((x*(1-.07*z),-.65,z),(x*(1-.07*z),.65,z),.10,.12,'Rust')
for y in (-.61,.61):
    beam((-1.62,y,3.07),(1.62,y,3.07),.18,.24,'Steel')
    for x in (-1.2,-.45,.3,1.05):beam((x,y,2.98),(x+.47,y,3.30),.07,.07,'Paint')
tube((0,-.63,3.05),(0,.63,3.05),.38,'Carbon',10)
for y in (-.35,.35):tube((0,y,2.94),(0,y,1.13),.037,'Steel')
tube((0,0,.19),(0,0,1.19),.11,'Rust')
for i in range(6):rock((1.64-i*.61,1.08,-.16),(.57,.37,.52),'Rime',5)
finish('N7_DrillGantry',1200)
(out/'layout.json').write_text(json.dumps(dict(sections=sections,route=route,triangles=stats,colors=swatches),indent=2))
# Put the editable pieces on separate shelves in the source file.
for i,(name,obj) in enumerate(models.items()):
    obj.location=((i%4)*12,(i//4)*11,0) if 'Liner' not in name else (0,90+12*i,0)
bpy.ops.wm.save_as_mainfile(filepath=str(out/'NoctisBranches.blend'))

