selected=["SM_Mech_CabinArmor","SM_Ship_CentralTerminal","SM_Mech_ForkArmor","SM_Mech_ForkArmorBays","SM_Mech_GearUpper","SM_Mech_GearUpperRear","SM_Mech_GearShin","SM_Mech_GearShinRear","SM_Mech_GearFoot","SM_Mech_GearFootRear","SM_Dock_Weapon_Mount","SM_Dock_Weapon_UpperDoor","SM_Dock_Material_Mount","SM_Dock_Material_UpperDoor","SM_Dock_Strut"]
fbx=source('fbx')
fbx=fbx[:fbx.index('    for key in [\'Cabin\'')]+fbx[fbx.index('    def totals('):]
fbx=fbx.replace("for n,me in lods[0].items():","for n in selected:\n        me=lods[0][n]").replace('Twinfork R4.2 / 2A','Twinfork R4.3 / 2C')
fbx=fbx.replace('original=old_asset(n)','original="/Game/Space/Ships/TwinforkR4/Meshes/"+n').replace('See pose.py','See build.py')
# Project each triangle along its dominant normal. Procedural finishes use local space,
# but MikkTSpace still needs a non-singular UV derivative on every face.
def uv_basis(cp):
    uv=cp.uv_layers.new(name='Surface')
    for face in cp.polygons:
        axis=max(range(3),key=lambda i:abs(face.normal[i]))
        for loop in face.loop_indices:
            p=cp.vertices[cp.loops[loop].vertex_index].co
            uv.data[loop].uv=(p[(axis+1)%3]/100,p[(axis+2)%3]/100)
fbx=fbx.replace("mesh_smooth_type='OFF'","mesh_smooth_type='FACE'").replace('    cp.normals_split_custom_set(normals)','    cp.normals_split_custom_set(normals)\n    uv_basis(cp)')
run43(fbx)
