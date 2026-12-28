# Collar stations are in centimetres. The return is a closed blind pocket.
BR='06   /   Gull bridge'
TAIL='10   /   Escape drive'
ARM='11   /   Coupler'
SHOE='12   /   CabinSocket'
group(BR)
def rounded(w,h,r,n=12):
    return [(sy*(w-r)+r*cos(t),sz*(h-r)+r*sin(t))
            for i,(sy,sz) in enumerate([(1,1),(-1,1),(-1,-1),(1,-1)])
            for j in range(n+1) for t in [(i+j/n)*pi/2]]
def path(x,w,h,r,y=0,z=56):
    return [V((x,y+u,z+v)) for u,v in rounded(w,h,r)]
def band(n,profiles,m,y=0,z=56,edge=.35):
    return grid(n,[path(*a,y,z) for a in profiles],m,loop=True,cap=False,bev=edge)
def cover(n,x1,x2,w,h,r,m,y=0,z=56,edge=.35):
    return grid(n,[path(x,w,h,r,y,z) for x in [x1,x2]],m,bev=edge)
# A rolled machined rim follows the exact last pressure-cell section.
def rim(x,w,h):
    return [cpoint((x,w,56-h,56+h,.335),t) for t in angles(96)]
fair=[(-610,55,31),(-589,97,49),(-542,127,68),(-496,140,80),(-455,146,85),
      (-416,149,87.5),(-408,150,88),(-406.5,150,88),(-406.5,148,86),(-409.8,145,83),(-410.8,143,81)]
# Solid return to the blind pocket wall, underneath the removable metal liner.
def liner(x,offset):
    w,h,r=104+offset,48+offset,32+offset
    return [V((x,y,56+z)) for y,z in rounded(w,h,r,23)]
rows=[rim(*a) for a in fair]+[liner(-410.8,8),liner(-409.7,6),liner(-407,5),
                               liner(-409,5),liner(-477,5),liner(-484,5),liner(-484,2)]
o=grid('RearCradle | swept backbone',rows,'silk',2)
for m in ['nickel','graphite','carbon']:o.data.materials.append(M[m])
for p in o.data.polygons:
    i,j=divmod(p.index,96)
    if i>=9:p.material_index=2
    elif i>=7:p.material_index=1
    elif 52<=j<92:p.material_index=3
# Hollow sleeve. Machined shoulders engage reliefs along both plug flanks.
def profile(x,d):
    pts=path(x,104+d,48+d,32+d)
    for idx,s in [(51,1),(25,-1)]:
        pts[idx+1:idx+1]=[V((x,s*(y+d),56+s*z)) for y,z in
            [(104,-12+d),(96,-12+d),(96,12-d),(104,12-d)]]
    return pts
sleeve=grid('RearPiston | captive slideways',[profile(-406.5,1.5),profile(-478,1.5),profile(-478,4.8),profile(-406.5,4.8)],'foil',cap=False,loop=True,bev=.26)
sleeve.data.materials.append(M['nickel'])
for p in sleeve.data.polygons:
    if p.index in (27,57):p.material_index=1
cover('Cradle | thrust stop',-483,-478,108.7,52.7,36.7,'carbon')
# Two precision guide runners and four ceramic capture jaws on the recess face.
for s in (-1,1):
    y=s*124
    cover('Rail carriage',-425,-408.65,12,37,11,'graphite',y,56)
    for z in [34,78]:
        disc((-409.5,y,z),X,8.6,4.6,'nickel')
        disc((-407.7,y,z),X,6.7,1.7,'deep')
        disc((-407.25,y,z),X,4.2,1.5,'copper',.15,8)
    for a in [-1,1]:
        z=56+64*a
        cover('Capture jaw',-422,-408.45,22,9,5,'foil',s*56,z)
        cover('Ceramic latch',-410,-407.15,16,6,3,'frost',s*56,z)
        for j in range(3):box((-407.3,s*(48+7*j),z),(1.6,3,8),'orange' if j==0 else 'graphite',.2)
    for a in (-1,1):
        for j in range(3):
            cover('Inspection tab',-412,-408,4.6,2.6,1.5,'orange' if j==0 else 'foil',s*(6+j*12),56+63*a)
    # Linear wear strips on the upper and lower faces of the blind pocket.
    for a in [-1,1]:
        z=56+49.56*a
        box((-441,s*50,z),(67,16,.12),'nickel',.04)
        box((-441,s*50,z-a*.08),(66,8,.1),'graphite',.03)
    # Clamp toes look into the receiver, below the lip.
    for x in [-420,-446,-467]:
        box((x,101*s,56),(13,6.4,17),'graphite',1.1)
        box((x,97.9*s,56),(7,.8,12),'orange' if x==-422 else 'nickel',.3)
# Independent cabin module. Tail flange is flush at X -405.
group(TAIL)
grid('Seal | compression land',[rim(-405,149.7,87.7),rim(-402.5,149.7,87.7),rim(-402.5,134,72),rim(-405,134,72)],'foil',cap=False,loop=True,bev=.38)
grid('Seal | dielectric break',[rim(-405,132,71),rim(-402,132,71),rim(-402,129,68),rim(-405,129,68)],'orange',cap=False,loop=True,bev=.3)
for s in [-1,1]:
    for z in (34,78):disc((-403.9,s*124,z),X,7,2.2,'nickel')
    for a in [-1,1]:cover('Latch seat',-405,-401,19,7,4,'deep',s*56,56+a*62)
# The jacket is closed at the base, open at the exhaust face.
jacket=grid('Slip case | twin keyways',[profile(x,d) for x,d in
    [(-402,0),(-466,0),(-475,0),(-476.5,-1),(-476.5,-2.75),(-475,-3),(-411,-3),(-408,-3)]],'graphite',bev=.32)
for m in ['foil','nickel','carbon']:jacket.data.materials.append(M[m])
for p in jacket.data.polygons:
    i,j=divmod(p.index,60)
    if i==0:p.material_index=3 if j not in (27,57) else 1
    if i in [1,2,3]:p.material_index=i if i<3 else 1
for x,m in [(-416,'copper'),(-421,'foil'),(-457,'foil')]:
    grid('Heat break',[profile(x,.09),profile(x-1.75,.09),profile(x-1.75,-.4),profile(x,-.4)],m,cap=False,loop=True)
# Internal insulating panel. Pair of nested racetrack accelerator throats.
cover('Thrust deck',-432,-411,91,42,29,'deep')
mat('plasma',(.015,.52,.9),.3,.2,glow=2.7)
for s in [-1,1]:
    y=45*s
    band('Vector cowl',[(-429,43.5,34,22),(-456,43.5,32,22),(-472,42,29,21),
         (-472,39,26,18),(-464,37,25,18),(-431,35,24,16)],'foil',y)
    band('Nozzle lip',[(-471,40,27,19),(-474,39,26,18),(-474,36,23,16),(-470,35,22,16)],'nickel',y)
    band('Expansion bell',[(-434,35,24,16),(-472,36,23,16),(-472,34,21,15),(-440,29,16,12)],'carbon',y)
    for x,w,h,r,m in [(-467,34,21,15,'plasma'),(-452,31,18,13,'ion'),(-444,29,16,11,'copper')]:
        band('Field loop',[(x,w,h,r),(x-2,w,h,r),(x-2,w-1.7,h-1.7,r-1.7),(x,w-1.7,h-1.7,r-1.7)],m,y,edge=.16)
    cover('Accelerator',-444,-430,30,17,12,'deep',y)
    for j in range(-5,6):box((-445,y+j*4.5,56),(3,2.1,22-.28*j*j),'foil',.6)
    cover('Split vane',-454,-443,23,5,4,'graphite',y)
    cover('Emitter',-454.7,-454,19,1.35,1,'ice',y,edge=.18)
    for a in (-1,1):
        for i in range(8):
            box((-452,y+(i-3.5)*6,56+34*a),(43,4.6,9),'graphite' if i%3 else 'foil',1)
        for i in range(6):disc((-476.52,y+(i-2.5)*7,56+a*45.3),X,1.18,.2,'nickel',.09,8)
# Skin-conforming saddles are sampled from evaluated hulls.
bpy.context.view_layer.update()
def bvh(o):return BVHTree.FromObject(o,bpy.context.evaluated_depsgraph_get())
skin_tree=bvh(bpy.data.objects['One-piece pressure cell'])
trims=[bvh(o) for o in C['04   /   Monocoque'].objects if o.type=='CURVE' and o.name.startswith('Bead')]
group(SHOE)
for s in (-1,1):
    outline=rounded(61,43,17,32)
    contour=[]
    for k,(a,b) in enumerate(outline):
        x,z=outline[(k+1)%len(outline)]
        for j in range(96 if k%33==32 else 1):
            contour.append((a+(x-a)*j/96,b+(z-b)*j/96))
    def seat(d,w=1):
        ring=[]
        for x,z in contour:
            if d:pt=V((x*w,s*d,32+z*w))
            else:
                pt=skin_tree.ray_cast((x,s*270,32+z),-s*Y,180)[0]
                extra=[tr.ray_cast((x,s*270,32+z),-s*Y,180)[0] for tr in trims]
                pt=max([pt]+[p for p in extra if p],key=lambda p:p.y*s)+Y*s*.3
            ring.append(pt)
        if not d:
            for j,q in enumerate(ring):
                q.y=s*max(ring[(j+k)%len(ring)].y*s-.23*abs(k) for k in range(-8,9))
        return ring
    grid('CabinSocket | conformal boot',[seat(0),seat(194),seat(197,.975),seat(197,.83)],'graphite',cap=False)
    box((0,s*199,32),(111,9,80),'silk',4)
    box((0,s*205.75,32),(99,7.65,68),'carbon',3)
    for x in (-29,29):
        p=V((x,s*210,32))
        ring(p-Y*s*1.5,Y,15,3,3,'nickel')
        disc(p-Y*s*1.1,Y,11,1.9,'deep')
        ring(p-Y*s*.75,Y,9,2,1.5,'teal')
    for a in (-1,1):box((0,s*208,32+a*25),(57,4,3),'orange',.7)
group(ARM)
heads=[]
for s in (-1,1):
    box((0,s*426,32),(124,44,99),'graphite',10,'Coupler | root')
    box((0,s*379,32),(110,92,83),'silk',10,'Coupler | sleeve')
    for a in (-1,1):
        box((a*55,s*378,32),(2.3,63,18),'teal',1)
        box((a*56,s*378,32),(1.1,52,4),'foil',.48)
    box((0,s*336,32),(101,14,74),'graphite',4)
    box((0,s*330,32),(92,6,63),'foil',2)
    box((0,s*327.5,32),(84,4,57),'deep',1.7)
    before=set(layer.objects)
    box((0,s*300,32),(69,149,45),'graphite',5,'Coupler | sliding spar')
    for a in (-1,1):
        box((a*34,s*300,32),(9,145,24),'nickel',3)
        box((0,s*298,32+a*22),(33,145,4),'foil',1)
    box((0,s*226,32),(98,23,73),'graphite',5,'Coupler | capture head')
    box((0,s*215.6,32),(91,6.8,66),'foil',3)
    for x in (-29,29):
        p=V((x,s*211.5,32))
        disc(p+Y*s*1.7,Y,14,2.75,'deep')
        ring(p+Y*s*1.15,Y,12,2,2,'copper')
        disc(p+Y*s*1.5,Y,8,3,'nickel',.5,8)
    for a in (-1,1):
        box((0,s*213.15,32+a*24),(58,2.8,6),'deep',1.3)
        box((0,s*213,32+a*24),(31,3,2),'orange',.4)
    heads.append((s,list(set(layer.objects)-before)))
