"""Apply the BM rail hall to the loaded SpaceWorld without rebuilding the mine."""
from pathlib import Path
import json, math, runpy
import unreal as u

root=Path(__file__).resolve().parents[2]
ed=u.get_editor_subsystem(u.EditorActorSubsystem)
eu=u.get_editor_subsystem(u.UnrealEditorSubsystem)
assert eu.get_editor_world().get_name()=='L_SpaceWorld' and not eu.get_game_world()
actors={a.get_actor_label():a for a in ed.get_all_level_actors()}
planet=actors['Mars_PlanetAnchor']
mine=actors['NM_Settlement']
cfg=json.loads((root/'Saved/Noctis/layout.json').read_text())
p,x,z=cfg['poses']['-256']
M,V=u.MathLibrary,u.Vector
t=mine.get_actor_transform()
basis=u.Transform(location=M.transform_location(t,V(*(i*100 for i in p))),
                  rotation=M.compose_rotators(M.make_rot_from_zx(V(*z),V(*x)),t.rotation.rotator()))
def pos(x,y,z):return M.transform_location(basis,V(100*x,100*y,100*z))
def rot(yaw=0,pitch=0):return M.compose_rotators(u.Rotator(yaw=yaw,pitch=pitch),basis.rotation.rotator())
lib=u.EditorAssetLibrary
path='/Game/Space/Planets/MarsSystem/Mars/Environment/Noctis/Mine/SM_NM_'
rail=runpy.run_path(str(root/'Tools/Art/noctis_rail.py'))
models={k[4:]:lib.load_asset(path+k) for k in rail['pieces']}
assert all(models.values()) and models['Car'].find_socket('WormCargoSocket')
models['Stop']=lib.load_asset('/Engine/BasicShapes/Cube')
keep=u.AttachmentRule.KEEP_WORLD
def place(cls,key,xyz,yaw=0,pitch=0):
    label='NM_Rail_'+key
    actor=actors.get(label)
    if not actor:
        actor=ed.spawn_actor_from_class(cls,pos(*xyz),rot(yaw,pitch))
        actor.set_actor_label(label)
        actor.set_folder_path('Mars/NoctisMine/Rail')
        actor.set_editor_property('tags',['PlanetSurfaceContent'])
        actor.root_component.set_mobility(u.ComponentMobility.MOVABLE)
        actor.attach_to_actor(planet,'',keep,keep,keep,False)
        actor.set_owner(planet)
        actors[label]=actor
    actor.set_actor_location_and_rotation(pos(*xyz),rot(yaw,pitch),False,True)
    return actor

def part(kind,index,xyz,yaw=0,scale=(1,1,1)):
    a=place(u.StaticMeshActor,kind+str(index),xyz,yaw)
    a.set_actor_scale3d(V(*scale))
    sm=a.static_mesh_component
    sm.set_static_mesh(models[kind])
    sm.set_collision_profile_name('BlockAllDynamic' if kind in ('Stop','Arch','Hall') else 'NoCollision')
    if kind=='Stop':
        sm.set_visibility(False)
        sm.set_hidden_in_game(True)
    if kind in ('Frost','Sides','Lens','Shaft','Glow','Stop'):sm.set_cast_shadow(False)
    return a

# Keep the access tunnel's three posts, outside the flat double-track section.
for label,actor in list(actors.items()):
    if label.startswith(('IL_Rail_','IL_RailEdge_','MC_NT_Light_Sconce')):
        q=M.inverse_transform_location(basis,actor.get_actor_location())
        if -3800<q.x<4000 and abs(q.y)<620:ed.destroy_actor(actor)

part('Hall',0,(0,0,0))
for i in range(19):
    part('Grate',i,(-36+4*i,0,0))
    part('Arch',i,(-35 if not i else -36+4*i,0,0))
for side,y,yaw in [('Walk',.12,0),('Back',5.61,180)]:
    part('Stop',side,(.5,y,2.5),0,(71.18,.14,5.4))
    for i in range(18):
        q=(-33.5 if not i else -34+4*i,y,0)
        scale=(.75 if not i else 1,1,1)
        k=side+str(i)
        part('Bay',k,q,yaw,scale)
        window=i%3==1 if side=='Walk' else i in (0,1,16,17)
        for kind in (('Sides','Lens','Port') if window else ('Frost',)):
            part(kind,k,q,yaw,scale)
for s in (-1,1):
    q=(-35 if s<0 else 36,2.865,0)
    part('Stop',s,(*q[:2],2.5),0,(.15,5.62,5.4))
    for kind in ('Bay','Sides','Lens','Port'):part(kind,s,q,90*s,(1.375,1,1))

for i,x in enumerate(range(-35,39,6)):
    for k in ('Lamp','Glow','Shaft'):part(k,i,(x,-2.79,0))
    lamp=place(u.SpotLight,'Warm'+str(i),(x,-2.79,3.43),0,-90)
    lamp.light_component.set_editor_properties(dict(intensity_units=u.LightUnits.LUMENS,intensity=610,
        attenuation_radius=630,inner_cone_angle=22,outer_cone_angle=52,use_temperature=True,temperature=3640,
        volumetric_scattering_intensity=2.2,source_radius=21,cast_shadows=False))
    fill=place(u.PointLight,'Cold'+str(i),(x,3.83,2.98))
    fill.light_component.set_editor_properties(dict(intensity_units=u.LightUnits.LUMENS,intensity=1120,
        attenuation_radius=535,light_color=u.Color(146,201,245,255),source_radius=28,cast_shadows=False))
    bounce=place(u.PointLight,'Bounce'+str(i),(x,-2.05,2.74))
    bounce.light_component.set_editor_properties(dict(intensity_units=u.LightUnits.LUMENS,intensity=430,
        attenuation_radius=550,use_temperature=True,temperature=4600,source_radius=65,cast_shadows=False))
    if i%2==0:
        fog=place(u.LocalFogVolume,'Haze'+str(i),(x,-1.4,2.2))
        fog.set_actor_scale3d(V(1.34,1.34,1.34))
        fog.get_component_by_class(u.LocalFogVolumeComponent).set_editor_properties(dict(
            radial_fog_extinction=.14,height_fog_extinction=0.,fog_emissive=u.LinearColor(.085,.078,.067,1)))

for s in (-1,1):
    for j,y in enumerate((7.15,11.6)):
        fill=place(u.PointLight,'Yard%d_%d'%(s,j),(s*32.7,y,3.1))
        fill.light_component.set_editor_properties(dict(intensity_units=u.LightUnits.LUMENS,intensity=1050,
            attenuation_radius=640,use_temperature=True,temperature=4350,source_radius=38,cast_shadows=False))
points=[pos(x+256,y,z) for x,y,z in rail['rail_path']()]
route=u.JTSMineRoute()
route.set_editor_properties(dict(points=points+[points[0]],source=0,destination=64))
# The guide must take the outside path past the return loop, not cross the rails.
guide=mine.get_editor_property('guide')
waypoints=list(guide.get_editor_property('points'))
waypoints[:2]=[pos(37.45,8,.4),pos(37.45,-2.4,.4)]
guide.set_editor_property('points',waypoints)
mine.set_editor_properties(dict(track=route,guide=guide,waiting=[pos(-32.6,7.45+i*1.56,.4) for i in range(4)],
    receiving=[pos(32.6,7.45+i*1.56,.4) for i in range(4)]))
for i in range(4):
    car=actors['NM_Cart%d'%i]
    sm=car.static_mesh_component
    sm.set_editor_property('override_materials',[])
    sm.set_static_mesh(models['Car'])
    sm.set_collision_profile_name('NoCollision')
    car.set_actor_scale3d(V(1,1,1))
    car.set_actor_location_and_rotation(points[(0,34,112,146)[i]],rot(180 if i>=2 else 0),False,True)
    car.set_editor_property('static_mesh_replicate_movement',True)
    car.set_replicates(True)
    car.set_replicate_movement(True)

runpy.run_path(str(root/'Tools/Editor/author_bm_transfer.py'))
