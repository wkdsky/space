"""Apply the Noctis exterior to the open space world. All coordinates are mine-local metres."""
from pathlib import Path
import json
import unreal as u
eu=u.get_editor_subsystem(u.UnrealEditorSubsystem)
lv=u.get_editor_subsystem(u.LevelEditorSubsystem)
w=eu.get_editor_world()
ed=u.get_editor_subsystem(u.EditorActorSubsystem)
A={a.get_actor_label():a for a in ed.get_all_level_actors()}
T=A['NM_DistrictA'].get_actor_transform()
M=u.MathLibrary
V=u.Vector
def lp(a):return tuple(round(i*.01,2) for i in M.inverse_transform_location(T,a.get_actor_location()).to_tuple())
def gp(o,k):return o.get_editor_property(k)

assert w.get_name()=='L_SpaceWorld' and not lv.is_in_play_in_editor()
dest='/Game/Space/Planets/MarsSystem/Mars/Environment/Noctis/Mine/'
data=json.loads((Path(__file__).resolve().parents[2]/'Saved/Noctis/maze_checks.json').read_text())
planet=A['Mars_PlanetAnchor']
keep=u.AttachmentRule.KEEP_WORLD
def loc(p):return M.transform_location(T,V(*(100*i for i in p)))
def spawn(cls,key,p,aim=None):
    name='NM_'+key
    rot=T.rotation.rotator() if aim is None else M.find_look_at_rotation(loc(p),loc(aim))
    a=A.get(name)
    if not a:
        a=ed.spawn_actor_from_class(cls,loc(p),rot)
        a.set_actor_label(name)
        a.set_folder_path('Mars/NoctisMine/Exterior')
        a.set_editor_property('tags',['PlanetSurfaceContent'])
        a.root_component.set_mobility(u.ComponentMobility.MOVABLE)
        a.attach_to_actor(planet,'',keep,keep,keep,False)
        a.set_owner(planet)
        A[name]=a
    a.set_actor_location_and_rotation(loc(p),rot,False,True)
    return a

def model(key):
    a=spawn(u.StaticMeshActor,key,(0,0,0))
    sm=a.static_mesh_component
    mesh=u.EditorAssetLibrary.load_asset(dest+'SM_NM_'+key)
    assert mesh,key
    sm.set_static_mesh(mesh)
    sm.set_editor_property('override_materials',[])
    sm.set_collision_profile_name('BlockAll' if key in ['Barriers','BreachRock'] else 'NoCollision')
    if key=='Barriers':
        sm.set_visibility(False)
        sm.set_hidden_in_game(True)
        sm.set_cast_shadow(False)

for k in ['Roads','Rails','Barriers','BreachRock','Trusses']:model(k)
bypass=A['MC_NT_12_PassingBay'].static_mesh_component
assert bypass.static_mesh.get_name()=='SM_NR_Bypass'
bypass.set_material(3,u.EditorAssetLibrary.load_asset(dest+'M_Noctis_MarsRock'))

# UE drops a zero-density height component. Cap the registration layer
# at 0.1% opacity and let local volumes supply the visible extinction.
atmos=spawn(u.ExponentialHeightFog,'DustIntegration',(1,0,0)).root_component
atmos.set_editor_properties(dict(fog_density=.000001,fog_height_falloff=0.,fog_max_opacity=.001,enable_volumetric_fog=True,volumetric_fog_distance=29000.,
    volumetric_fog_scattering_distribution=.38,volumetric_fog_extinction_scale=1.0))
def dust(key,p,r,strength):
    a=spawn(u.LocalFogVolume,key,p)
    a.set_actor_scale3d(V(r/5,r/5,r/5))
    a.root_component.set_editor_properties(dict(radial_fog_extinction=strength,height_fog_extinction=.012,height_fog_falloff=1.,
        fog_albedo=u.LinearColor(.86,.41,.19,1),fog_emissive=u.LinearColor(.0011,.00038,.00016,1),fog_phase_g=.38))

def light(key,p,tint,lumens,radius,aim=None):
    a=spawn(u.SpotLight if aim else u.PointLight,key,p,aim)
    c=a.light_component
    c.set_editor_properties(dict(intensity_units=u.LightUnits.LUMENS,intensity=lumens,
        use_inverse_squared_falloff=True,attenuation_radius=radius*100.,source_radius=145. if aim else 85.,
        light_color=u.Color(r=tint[0],g=tint[1],b=tint[2],a=255),cast_shadows=bool(aim),volumetric_scattering_intensity=.78 if aim else .075))
    if aim:
        c.set_editor_properties(dict(inner_cone_angle=11.,outer_cone_angle=23.,cast_volumetric_shadow=True))

for j,(x,y,_,_,_) in enumerate(data['sky']):
    z=[96,89,90,88,96][j]
    aim=[(170,-144,40),(143,113,26),(46,176,-22),(22,-183,-19),(29,-9,-5)][j]
    light('Skylight'+str(j),(x,y,z),(255,190,123),[26000,35000,112000,112000,92000][j],170,aim)
    light('Rim'+str(j),(x,y,z-4),(255,190,128),4900,28)
    dust('Aerosol'+str(j),(x,y,(z+aim[2])*.5),[93,86,86,80,88][j],.55)
for j,p in enumerate([(-44,-68,18),(-44,68,17),(-73,0,18)]):dust('Dust'+str(j),p,66,.24)
for j,(p,color,power,radius) in enumerate([
    ((128,-137,52),(179,213,255),12500,49),((168,-122,53),(255,173,90),15500,51),
    ((129,84,34),(113,224,255),9500,31),((130,128,34),(255,110,63),9200,33),
    ((40,152,-12),(255,84,31),13800,35),((40,198,-12),(255,86,38),13800,35),
    ((9,175,-10),(165,208,255),14500,52),((3,-162,-8),(128,241,217),10200,40),
    ((25,-185,-11),(255,181,108),9800,38),((7,4,10),(168,211,255),10800,41),
    ((-111,-37,1),(223,212,201),900,19),((-120,-36,-2),(213,190,164),235,10)]):
    light('Wash'+str(j),p,color,power,radius)

# Broad low-contrast ceiling bounce keeps the far bridges legible.
for j,p in enumerate([(-66,-37,25),(-66,37,25),(-37,-128,15),(-37,128,15),
                      (47,-98,52),(47,98,45),(13,0,46),(130,-138,71),
                      (136,99,59),(27,168,13),(6,-163,12)]):
    light('VaultFill'+str(j),p,(204,213,242) if j%2 else (255,209,166),48000,98)
for label,p in [('Arrival',(-113.37,-30.58,-5.01)),('Stair',(-112.79,-27.35,-4.79))]:
    for suffix in ('','_Light'):
        a=A['IL_'+label+suffix]
        a.set_actor_location(loc((p[0],p[1],p[2]+(2.13 if suffix else 0))),False,True)
        if suffix:a.light_component.set_editor_properties(dict(intensity=455,source_radius=42.,volumetric_scattering_intensity=.08))
for name,a in list(A.items()):
    if name.startswith(('IL_PP_NM_District','IL_PP_NM_Mine')):
        pp=gp(a,'settings')
        pp.set_editor_properties(dict(override_bloom_intensity=True,bloom_intensity=.12,
            override_auto_exposure_bias=True,auto_exposure_bias=.35,
            override_color_contrast=True,color_contrast=u.Vector4(1.,1.,1.,1.035),
            override_dynamic_global_illumination_method=True,dynamic_global_illumination_method=u.DynamicGlobalIlluminationMethod.LUMEN,
            override_reflection_method=True,reflection_method=u.ReflectionMethod.LUMEN))
        a.set_editor_property('settings',pp)
    if not name.startswith(('IL_Node_','IL_Span_')):continue
    node=name.startswith('IL_Node_')
    if name.endswith('_Light'):
        c=a.light_component
        c.set_editor_properties(dict(intensity=730 if node else 32,attenuation_radius=1580 if node else 745,
            light_color=u.Color(r=255,g=212,b=168,a=255) if node else u.Color(r=156,g=207,b=226,a=255),
            source_radius=42. if node else 18.,volumetric_scattering_intensity=.075,cast_shadows=False))
    if name.startswith('IL_Node_D1_') or name=='IL_Node_D1':
        a.set_actor_location(loc((-113.1,-42.2,-2.88 if name.endswith('_Light') else -5.01)),False,True)
    if not node:
        key=name.split('_')[2]
        if key not in data['paths']:continue
        path,width=data['paths'][key]
        P,Q=path[0],path[-1]
        dx,dy=Q[0]-P[0],Q[1]-P[1]
        L=(dx**2+dy**2)**.5
        nx,ny=-dy/L,dx/L
        x,y,z=lp(a)
        side=(x-P[0])*nx+(y-P[1])*ny
        shift=(1 if side>=0 else -1)*(width/2-.14)-side
        a.set_actor_location(loc((x+nx*shift,y+ny*shift,z)),False,True)
print('NM2 author complete')

