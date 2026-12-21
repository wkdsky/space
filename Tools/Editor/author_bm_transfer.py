"""Apply the hand-operated rail drive and passage to the loaded SpaceWorld."""
from pathlib import Path
import unreal as u
import math
root=Path(__file__).resolve().parents[2]
ed=u.get_editor_subsystem(u.EditorActorSubsystem)
world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
assert world.get_name()=='L_SpaceWorld'
actors={a.get_actor_label():a for a in ed.get_all_level_actors()}
mine=actors['NM_Settlement']
planet=actors['Mars_PlanetAnchor']
dest='/Game/Space/Planets/MarsSystem/Mars/Environment/Noctis/Mine'
names=['SM_BM_RailHandle','SM_BM_RailConsole','SM_BM_BreachGallery','SM_BM_RefugeJunction']
lib=u.EditorAssetLibrary
V=u.Vector
if __name__=='__main__' or not all(lib.does_asset_exist(dest+'/'+n) for n in names):
    tools=u.AssetToolsHelpers.get_asset_tools()
    tasks=[]
    for n in names:
        t=u.AssetImportTask()
        opt=u.FbxImportUI()
        opt.set_editor_properties(dict(automated_import_should_detect_type=False,mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH,import_mesh=True,import_materials=False,import_textures=False,import_animations=False,original_import_type=u.FBXImportType.FBXIT_STATIC_MESH))
        opt.static_mesh_import_data.set_editor_properties(dict(combine_meshes=True,generate_lightmap_u_vs=False,auto_generate_collision=False,vertex_color_import_option=u.VertexColorImportOption.REPLACE))
        t.set_editor_properties(dict(filename=str(root/'Saved/Noctis'/(n+'.fbx')),automated=True,save=False,replace_existing=True,destination_path=dest,options=opt))
        tasks.append(t)
    tools.import_asset_tasks(tasks)
    mat=lib.load_asset(dest+'/M_NM_Enamel')
    assert mat
    for name in names:
        m=lib.load_asset(dest+'/'+name)
        assert m,name
        m.set_material(0,mat)
        m.get_editor_property('body_setup').set_editor_properties(dict(collision_trace_flag=u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE,double_sided_geometry=True))
        u.log('TRANSFER mesh '+name+' '+str(m.get_bounding_box()))
        assert lib.save_loaded_asset(m,False)
models=[lib.load_asset(dest+'/'+name) for name in names]
assert all(models)
def geometry(a,mesh):
    sm=a.get_component_by_class(u.StaticMeshComponent)
    sm.set_editor_property('override_materials',[])
    sm.set_static_mesh(mesh)
    a.set_actor_scale3d(V(1,1,1))
    return sm
for label,model in zip(('MC_NT_01_Breach','MC_NT_08_Conveyor'),models[2:]):
    geometry(actors[label],model).set_collision_profile_name('BlockAll')
for i in range(12):
    a=actors['NM_Worm%d'%i]
    a.set_editor_properties(dict(active_geometry=None,active_material=None))
    sm=geometry(a,lib.load_asset('/Engine/BasicShapes/Cube'))
    sm.set_visibility(False)
    a.set_replicate_movement(True)
lever=actors['NM_Lever']
base=actors['NM_Pin']
for a,mesh,title in [(lever,models[0],'拾取矿车拉杆'),(base,models[1],'矿车控制台')]:
    a.set_editor_properties(dict(active_geometry=None,active_material=None,title=title))
    geometry(a,mesh).set_mobility(u.ComponentMobility.MOVABLE)
    a.set_replicate_movement(True)
# Set the keyed end just above the cave floor.
if lever.get_attach_parent_actor():
    keep=u.DetachmentRule.KEEP_WORLD
    lever.detach_from_actor(keep,keep,keep)
anchor=actors['MC_NT_06_Shaft1'].get_actor_transform()
M=u.MathLibrary
p=M.transform_location(anchor,V(1180,-1110,52))
q=M.compose_rotators(u.Rotator(yaw=-90),anchor.rotation.rotator())
base.set_actor_location_and_rotation(p,q,False,True)
track=mine.get_editor_property('track').get_editor_property('points')
lengths=[0.]
for a,b in zip(track,track[1:]):lengths.append(lengths[-1]+(b-a).length())
keep=u.AttachmentRule.KEEP_WORLD
cars=[]
model=actors['NM_Cart0'].static_mesh_component.static_mesh
for i in range(20):
    d=i*lengths[-1]/20
    j=next(k for k in range(1,len(lengths)) if lengths[k]>d)
    delta=track[j]-track[j-1]
    location=track[j-1]+delta*((d-lengths[j-1])/delta.length())
    rotation=M.make_rot_from_zx(actors['MC_NT_06_Shaft1'].get_actor_up_vector(),delta)
    label='NM_Cart%d'%i
    car=actors.get(label)
    if not car:
        car=ed.spawn_actor_from_class(u.StaticMeshActor,location,rotation)
        car.set_actor_label(label)
        car.set_folder_path('Mars/NoctisMine/Rail')
        car.set_editor_property('tags',['PlanetSurfaceContent'])
        car.root_component.set_mobility(u.ComponentMobility.MOVABLE)
        car.attach_to_actor(planet,'',keep,keep,keep,False)
        car.set_owner(planet)
    car.set_actor_location_and_rotation(location,rotation,False,True)
    sm=geometry(car,model)
    sm.set_collision_profile_name('NoCollision')
    car.set_editor_property('static_mesh_replicate_movement',True)
    car.set_replicates(True)
    car.set_replicate_movement(True)
    cars.append(car)
mine.set_editor_property('carts',cars)
u.log('TRANSFER applied '+str(len(cars)))
