COM='13   /   Portable communicators'
group(COM)
mat('magnesium',(.083,.12,.15),.67,.38)
mat('phosphor',(.006,.088,.12),.41,.2,.33,.52)
mat('display',(.08,.73,.93),.12,.3,glow=1.35)
palette=dict(Graphite='magnesium',Elastomer='tread',Titanium='nickel',Contact='copper',Glass='phosphor',Indicator='display',Amber='gold')
radio={}
for part_id in ('Cradle','Terminal'):
    file=base.parent/'Communicator'/('SM_Comms'+part_id+'.fbx')
    bpy.ops.import_scene.fbx(filepath=str(file),use_anim=False)
    o=next(o for o in bpy.context.selected_objects if o.type=='MESH')
    data=radio[part_id]=o.data
    data.transform(o.matrix_world)
    for i,m in enumerate(data.materials):data.materials[i]=M[palette[m.name.split('.')[0].split('_')[-1]]]
    bpy.data.objects.remove(o,do_unlink=True)
bpy.context.view_layer.update()
trim_trees=[bvh(o) for o in C['04   /   Monocoque'].objects if o.type=='CURVE' and o.name.startswith('Bead')]
for i in range(4):
    s=1 if i%2==0 else -1
    t=i//2
    # Match UE pairing order. Blender local +Y projects to the observer's right.
    p=V((310-1*t,s*(112.5-1*t),25-34*t))
    yaw=radians(s*(26+2*t))
    normal=V((cos(yaw),sin(yaw),0));lat=Z.cross(normal)
    root=obj('Slot %02d | magnetic cradle'%(i+1),None)
    root.location=p;root.rotation_euler.z=yaw;root.empty_display_size=3
    root['UE mount cm']=[p.x,-p.y,p.z];root['UE yaw']=-math.degrees(yaw)
    # The back of the saddle traces the actual pressure cell.
    def lip(w,h,r,offset):
        result=[]
        outline=rounded(w,h,r)
        for k,(u0,v0) in enumerate(outline):
          u1,v1=outline[(k+1)%len(outline)]
          for j in range(32 if k%13==12 else 2):
            f=j/(32 if k%13==12 else 2)
            u=u0+(u1-u0)*f;v=v0+(v1-v0)*f
            q=p+lat*u+Z*v
            point=skin_tree.ray_cast(q+normal*42,-normal,130)[0]
            hit=[pt for tr in trim_trees if (pt:=tr.ray_cast(q+normal*42,-normal,130)[0]) is not None]
            result.append(max([point]+hit,key=lambda pt:pt.dot(normal))+normal*.28 if offset is None else q+normal*offset)
        return result
    back=lip(22,15.7,6,None)
    for k,v in enumerate(back):
        a=max((back[(k+j)%len(back)]-v).dot(normal)-abs(j)*.23 for j in range(-6,7))
        back[k]=v+normal*a
    grid('Magnetic plinth',[back,lip(22,15.7,6,-1.5),lip(20.6,14.8,5,-.12)],'foil',cap=False)
    before=set(layer.objects)
    box((-.8,0,0),(1.6,40,28),'tread',.65,'Isolator')
    obj('SM_CommsCradle.%02d'%i,radio['Cradle'])
    device=obj('SM_CommsTerminal.%02d'%i,radio['Terminal'])
    device.location.x=6.4
    # Short magnetic standoffs mate to the flat back without cutting the FBXs.
    for a in (-1,1):disc((3.35,a*9,0),X,5,2.68,'graphite',.17)
    box((7.668,0,.18),(.065,30.65,18.74),'phosphor',.025,'Active matrix')
    text('0'+str(i+1),(7.75,-7,1.3),11,X,'ice')
    text('LINK',(7.75,6,4.3),3.2,X,'display')
    for j in range(4):box((7.75,3+j*2.2,-2+j*.58),(.07,1.4,2+j*1.16),'display',.02)
    box((7.742,0,-6.8),(.08,24,.58),'teal',.02)
    box((7.83,-3,-6.8),(.08,18,.56),'display',.02)
    for o in set(layer.objects)-before:o.parent=root
