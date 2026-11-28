"""Add the M2.1 ice garden and weather to the existing station in L_SpaceWorld."""
import math
import unreal as u

MAP = '/Game/Space/Maps/L_SpaceWorld'
REF = '/Game/Space/Environment/MarsSystem/Chapter/Refined'
ART = REF + '/SurfaceWeather'
BP = '/Game/Space/Blueprints/Planets/Mars/Chapter'
V = u.Vector


def setp(obj, **values):
    for name, value in values.items():
        obj.set_editor_property(name, value)
    return obj


def save(asset):
    assert u.EditorAssetLibrary.save_loaded_asset(asset, False), asset.get_path_name()
    return asset


def asset(name, cls, factory, directory=ART):
    path = directory + '/' + name
    if u.EditorAssetLibrary.does_asset_exist(path):
        return u.load_asset(path)
    return u.AssetToolsHelpers.get_asset_tools().create_asset(name, directory, cls, factory)


def material(name, color, opacity=None, emission=False, palette=False):
    lib = u.MaterialEditingLibrary
    m = asset(name, u.Material, u.MaterialFactoryNew())
    lib.delete_all_material_expressions(m)
    setp(m, two_sided=True, blend_mode=u.BlendMode.BLEND_TRANSLUCENT if opacity else u.BlendMode.BLEND_OPAQUE)
    def node(kind, x, y, **props):
        return setp(lib.create_material_expression(m, kind, x, y), **props)
    tint = node(u.MaterialExpressionConstant3Vector, -500, 0, constant=u.LinearColor(*color, 1))
    output = tint
    if palette:
        tex = node(u.MaterialExpressionTextureSample, -500, 150, texture=u.load_asset(REF+'/T_MP_Palette'))
        output = node(u.MaterialExpressionLinearInterpolate, -240, 40, const_alpha=.53)
        lib.connect_material_expressions(tex, 'RGB', output, 'A')
        lib.connect_material_expressions(tint, '', output, 'B')
    lib.connect_material_property(output, '', u.MaterialProperty.MP_BASE_COLOR)
    if emission:
        lib.connect_material_property(tint, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
    if opacity:
        op = node(u.MaterialExpressionConstant, -240, 230, r=opacity)
        lib.connect_material_property(op, '', u.MaterialProperty.MP_OPACITY)
    rough = node(u.MaterialExpressionConstant, -200, 320, r=.31 if palette else .68)
    lib.connect_material_property(rough, '', u.MaterialProperty.MP_ROUGHNESS)
    lib.recompile_material(m)
    return save(m)


def tube_mesh(name, tubes, mat):
    """Faceted closed rings. Vertices are in UE centimetres relative to the attachment's foot."""
    path = ART+'/'+name
    if u.EditorAssetLibrary.does_asset_exist(path):
        return u.load_asset(path)
    vs, tris = [], []
    for rings in tubes:
        n = len(rings[0])
        offset = len(vs)
        vs.extend(v for ring in rings for v in ring)
        for j in range(len(rings)-1):
            for i in range(n):
                a = offset+j*n+i
                b = offset+j*n+(i+1)%n
                tris.extend((u.IntVector(a, a+n, b), u.IntVector(b, a+n, b+n)))
        if rings[0]==rings[-1]: continue
        for i in range(1, n-1):
            last = offset+(len(rings)-1)*n
            tris.extend((u.IntVector(offset, offset+i, offset+i+1), u.IntVector(last, last+i+1, last+i)))
    vertices, faces, normals, uv = [], [], [], []
    for tri in tris:
        a,b,c = (vs[k] for k in (tri.x,tri.y,tri.z))
        normal = (c-a).cross(b-a).normal()
        idx = len(vertices)
        vertices.extend((a,b,c))
        faces.append(u.IntVector(idx,idx+1,idx+2))
        normals.extend([normal]*3)
        uv.extend([u.Vector2D(0,0),u.Vector2D(0,1),u.Vector2D(1,1)])
    dm = u.DynamicMesh()
    dm.append_buffers_to_mesh(u.GeometryScriptSimpleMeshBuffers(vertices=vertices, triangles=faces,
                                                               normals=normals, uv0=uv), 0)
    opts = u.GeometryScriptCreateNewStaticMeshAssetOptions(enable_collision=False, enable_recompute_normals=True,
                                                            enable_recompute_tangents=True)
    mesh, _ = u.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(dm, path, opts)
    assert mesh, path
    setp(mesh, static_materials=[u.StaticMaterial(material_interface=mat, material_slot_name='Surface')])
    return save(mesh)


def ring(x, y, z, r, count=10, phase=0):
    return [V(x+r*math.cos(i*math.tau/count+phase), y+r*math.sin(i*math.tau/count+phase), z)
            for i in range(count)]


def visuals():
    dust = material('M_RovingDust', (.37,.115,.052), .23)
    warm = material('M_LanternETFE', (2.4,1.13,.39), .36, True)
    frost = material('M_FrozenCrops', (.62,.78,.82), palette=True)
    trunk = [ring(0,0,0,9,7), ring(4,1,77,6,7), ring(-5,5,131,3,7), ring(1,8,170,1,7)]
    branches = [trunk]
    for i in range(8):
        a = i*2.4
        dx, dy = math.cos(a), math.sin(a)
        z = 43+i*8
        branches.append([ring(1,2,z,4.2,6), ring(24*dx,24*dy,z+15,3,6),
                         ring(44*dx,44*dy,z+25,2,6), ring(59*dx,59*dy,z+51,1,6)])
        branches.append([ring(35*dx,35*dy,z+22,2.4,5),ring(38*dx-12*dy,38*dy+12*dx,z+49,.6,5)])
        branches.append([ring(42*dx,42*dy,z+10,1,8), ring(42*dx,42*dy,z+17,6,8),
                         ring(42*dx,42*dy,z+22,4,8),ring(42*dx,42*dy,z+25,1,8)])
    tree = tube_mesh('SM_FrozenDwarfTree', branches, frost)
    shell = []
    for j in range(13):
        t = j/12
        row = []
        for i in range(30):
            a = i*math.tau/30
            r = (300+300*t)*(1+.065*math.sin(3*a-9*t)+.045*math.cos(5*a-13*t))
            row.append(V(r*math.cos(a)+60*t*math.sin(t*6), r*math.sin(a)+70*t*t, 3500*t))
        shell.append(row)
    column = tube_mesh('SM_RovingDustColumn', [shell], dust)
    # A low, hollow dust ring reads before the tall column forms.
    rings = [ring(0,0,9,215,40),ring(0,0,30,263,40),ring(0,0,6,311,40),ring(0,0,9,215,40)]
    ground = tube_mesh('SM_RovingDustRing', [rings], dust)
    return warm, frost, tree, column, ground


def setup_wind_bp(column, ground):
    bp = asset('BP_Mars_DustDevil', u.Blueprint, setp(u.BlueprintFactory(), parent_class=u.JTSDustDevil), BP)
    cdo = u.get_default_object(bp.generated_class())
    cdo.column.set_static_mesh(column)
    cdo.ground_dust.set_static_mesh(ground)
    original = '/Game/Space/FrontEnd/Audio/S_Amb_Wind'
    sound = u.load_asset(original)
    if not sound.get_editor_property('looping'):
        path = ART+'/S_RovingDustWind'
        sound = u.load_asset(path) if u.EditorAssetLibrary.does_asset_exist(path) else u.EditorAssetLibrary.duplicate_asset(original,path)
        setp(sound, looping=True)
        save(sound)
    attenuation = setp(u.SoundAttenuationSettings(), attenuate=True, spatialize=True,
                       attenuation_shape=u.AttenuationShape.SPHERE, attenuation_shape_extents=V(300,0,0),
                       falloff_distance=2700)
    setp(cdo.wind, sound=sound, override_attenuation=True, attenuation_overrides=attenuation, volume_multiplier=.85)
    u.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    return bp.generated_class()


def author():
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    if u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world().get_path_name().split('.')[0] != MAP:
        assert levels.load_level(MAP)
    sub = u.get_editor_subsystem(u.EditorActorSubsystem)
    aa = {a.get_actor_label(): a for a in sub.get_all_level_actors()}
    planet = next(a for a in aa.values() if isinstance(a,u.JTSPlanetAnchor) and str(a.get_planet_id())=='Mars')
    basis = aa['MC_R_Lift_Housing'].get_actor_transform()
    power = aa['MC_Power']
    protected = [planet, planet.get_gameplay_surface_actor(), power, aa['MC_CoreSupplyRack'],
                 aa['MC_R_EcologyEntranceDoor'], aa['MC_R_Flow_DiagnosisDesk'],
                 aa['MC_R_Guide_DomeOperations'], aa['MC_R_Dome_Ribs'], aa['MC_R_Dome_Glazing']]
    protected += [a for label,a in aa.items() if label.startswith(('MC_S22_', 'MC_S25_', 'MC_Sector_')) or isinstance(a,u.JTSInteriorZone)]
    def signature(a):
        t = a.get_actor_transform()
        v = lambda p: (p.x,p.y,p.z)
        return (v(t.translation), v(t.rotation.euler()),v(a.get_actor_scale3d()),
                [(c.static_mesh.get_path_name() if c.static_mesh else '', str(c.get_collision_profile_name()),
                  str(c.get_collision_enabled())) for c in a.get_components_by_class(u.StaticMeshComponent)])
    before = [signature(a) for a in protected]
    warm, frost, tree, column, ground = visuals()
    storm = setup_wind_bp(column, ground)

    def place(label, cls, position, rotation, scale=V(1,1,1)):
        a = aa.get(label)
        if a is None:
            a = sub.spawn_actor_from_class(cls,position,rotation)
            a.set_actor_label(label)
            a.set_folder_path('MarsChapter/StationSurface')
            aa[label] = a
        assert isinstance(a,cls), label
        a.modify()
        if isinstance(a,u.StaticMeshActor):
            a.static_mesh_component.set_mobility(u.ComponentMobility.MOVABLE)
        a.set_actor_transform(u.Transform(location=position,rotation=rotation,scale=scale),False,False)
        if a.get_attach_parent_actor()!=planet:
            keep = u.AttachmentRule.KEEP_WORLD
            a.attach_to_actor(planet,'',keep,keep,keep,False)
        a.set_owner(planet)
        a.tags = list(dict.fromkeys([str(t) for t in a.tags]+['PlanetSurfaceContent']))
        return a

    def local(label, cls, x,y,z, angle=0, scale=V(1,1,1)):
        rot = (basis.rotation*u.Rotator(yaw=angle).quaternion()).rotator()
        return place(label,cls,basis.transform_location(V(x,y,z)),rot,scale)

    triangles = []
    def surface(point):
        hit = planet.project_point_to_surface(point)
        if hit and hit.blocking_hit:
            return hit.impact_point
        # An editor world can load the render mesh before its Chaos body exists.
        # Trace the copied LOD triangles in mesh space, without touching the source asset.
        component = planet.get_gameplay_surface_actor().get_component_by_class(u.StaticMeshComponent)
        t = component.get_world_transform()
        if not triangles:
            dm, _ = u.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(component.static_mesh,u.DynamicMesh(),
                    u.GeometryScriptCopyMeshFromAssetOptions(),u.GeometryScriptMeshReadLOD())
            queries = u.GeometryScript_MeshQueries
            for i in range(queries.get_num_triangle_i_ds(dm)):
                valid,a,b,c = queries.get_triangle_positions(dm,i)
                if valid: triangles.append((a,b-a,c-a))
        origin = t.inverse_transform_location(planet.get_planet_center())
        direction = (t.inverse_transform_location(point)-origin).normal()
        farthest = 0
        for a,e1,e2 in triangles:
            h = direction.cross(e2)
            det = e1.dot(h)
            if abs(det)<1e-9: continue
            d = origin-a
            u_coord = d.dot(h)/det
            if not 0<=u_coord<=1: continue
            q = d.cross(e1)
            v_coord = direction.dot(q)/det
            if v_coord>=0 and u_coord+v_coord<=1:
                farthest = max(farthest,e2.dot(q)/det)
        assert farthest>0, 'No radial hit on the source LOD triangles'
        return t.transform_location(origin+direction*farthest)

    # Return the rover and weather mast to exterior ground beside the service approach.
    for label,x,y in [('MC_R_Survey_Rover',-2580,-1700),('MC_R_Weather_Mast',-2860,-1240)]:
        pos = surface(basis.transform_location(V(x,y,0)))
        rot = u.MathLibrary.make_rot_from_zx(planet.get_radial_up_vector(pos),basis.rotation.get_axis_x())
        place(label,u.StaticMeshActor,pos,rot)

    # Each piece fits one radial band. Existing service furniture occupies gaps in the outer bed.
    def fit(label, mesh, radius, angle, length, width, height_scale, mat=None):
        a = math.radians(angle)
        box = mesh.get_bounding_box()
        extent = box.max-box.min
        cx,cy = (box.max.x+box.min.x)/2,(box.max.y+box.min.y)/2
        yaw = angle+90 if extent.x>=extent.y else angle
        sx,sy = ((length/extent.x,width/extent.y) if extent.x>=extent.y else (width/extent.x,length/extent.y))
        b = math.radians(yaw)
        x = radius*math.cos(a)-cx*sx*math.cos(b)+cy*sy*math.sin(b)
        y = radius*math.sin(a)-cx*sx*math.sin(b)-cy*sy*math.cos(b)
        actor = local(label,u.StaticMeshActor,x,y,-box.min.z*height_scale,yaw,V(sx,sy,height_scale))
        c = actor.static_mesh_component
        c.set_static_mesh(mesh)
        if mat: c.set_material(0,mat)
        c.set_collision_profile_name('BlockAll')
        half_diagonal_radius = math.hypot(radius+width/2,length/2)
        assert (radius-width/2>=700 and half_diagonal_radius<=1000) or (radius-width/2>=1200 and half_diagonal_radius<=1575)
        assert abs(radius*math.cos(a))-abs(math.sin(a))*length/2-abs(math.cos(a))*width/2>=200
        return actor
    beds = sorted(l for l in aa if l.startswith('MC_R_Dome_Grow_'))
    assert len(beds)==16
    grow_mesh = aa[beds[0]].static_mesh_component.static_mesh
    old_furniture = sorted(l for l in aa if l.startswith(('MC_R_Dome_Nursery_','MC_R_Dome_Recycler_',
                           'MC_R_Dome_Seed_','MC_R_Dome_Bench_')) or l=='MC_R_Dome_Lab')
    slots = []
    for radius,count,length,width in [(850,22,214,218),(1390,36,212,270)]:
        for i in range(count):
            angle=i*360/count
            a=math.radians(angle)
            x,y=radius*math.cos(a),radius*math.sin(a)
            if abs(x)-abs(math.sin(a))*length/2-abs(math.cos(a))*width/2<210: continue
            if radius>1000 and y< -950 and abs(x)<1050: continue  # folder, spare parts and log
            slots.append((radius,angle,length,width))
    outer = [s for s in slots if s[0]>1000]
    # Allow service equipment and supplies to share the outer ring without entering the walkways.
    fixtures = old_furniture+['MC_R_Dome_Frozen_Woodlouse','MC_R_Recovery_WaterReserve','MC_R_Recovery_SeedReserve']
    used=set()
    for i,label in enumerate(fixtures):
        s=outer[(i*7)%len(outer)]
        if s in used: s=next(k for k in outer if k not in used)
        used.add(s)
        radius,angle,length,width=s
        a=aa[label]
        if isinstance(a,u.StaticMeshActor):
            fit(label,a.static_mesh_component.static_mesh,radius,angle,length*.91,width*.88,1,
                frost if 'Nursery' in label else None)
        else:
            # Supplies keep their original authored size and interactable class.
            q=math.radians(angle)
            local(label,type(a),radius*math.cos(q),radius*math.sin(q),0,angle+90,a.get_actor_scale3d())
    garden_slots=[s for s in slots if s not in used]
    assert len(garden_slots)>=len(beds), (len(garden_slots),len(outer))
    for i,(r,angle,length,width) in enumerate(garden_slots):
        label=beds[i] if i<len(beds) else 'MC_Garden_FrozenBed_%02d'%i
        fit(label,grow_mesh,r,angle,length,width,.78,frost)
        if i%3==0 or r>1000:
            a=math.radians(angle)
            tree_actor=local('MC_Garden_FruitTree_%02d'%i,u.StaticMeshActor,r*math.cos(a),r*math.sin(a),60,angle+i*47)
            tree_actor.static_mesh_component.set_static_mesh(tree)
            tree_actor.static_mesh_component.set_collision_profile_name('NoCollision')

    skin=aa['MC_R_Dome_Glazing']
    # Emissive inner glazing follows the existing aperture and lights only after power returns.
    t=skin.get_actor_transform()
    glow=place('MC_Garden_LanternLining',u.StaticMeshActor,t.translation,t.rotation.rotator(),skin.get_actor_scale3d()*.994)
    c=glow.static_mesh_component
    c.set_static_mesh(skin.static_mesh_component.static_mesh)
    c.set_material(0,warm)
    c.set_collision_profile_name('NoCollision')
    c.set_cast_shadow(False)
    glow.set_actor_hidden_in_game(True)
    powered=list(power.get_editor_property('powered_actors'))
    for label in ('MC_Dome_Lantern','MC_R_Dome_Light_-350','MC_R_Dome_Light_350'):
        light=aa[label]
        assert light in powered
        light.modify()
        c=light.point_light_component
        c.set_light_color(u.LinearColor(1,.59,.28,1))
        c.set_intensity(6500 if label=='MC_Dome_Lantern' else 3000)
        c.set_attenuation_radius(2500)
    if glow not in powered: powered.append(glow)
    power.modify()
    setp(power,powered_actors=powered)
    spawner=local('MC_Surface_DustDevilSpawner',u.JTSDustDevilSpawner,0,0,0)
    spawner.tags=list(dict.fromkeys([str(t) for t in spawner.tags]+['Mars']))
    pad=aa['MC_Station_Landing'].get_editor_property('landing_volume').get_scaled_box_extent()
    zones=[('MC_R_Dome_Ribs',2000,True),('MC_Station_Landing',max(1500,math.hypot(pad.x,pad.y)),False),
           ('MC_S22_SurfaceCollapsePit',1250,False),('MC_Noctis_Entrance',5000,False)]
    # Reserve shaft footprints at the two tunnel thirds when no finished shaft landmark exists.
    start=planet.get_radial_up_vector(basis.translation)
    end=planet.get_radial_up_vector(aa['MC_Noctis_Entrance'].get_actor_location())
    arc=math.acos(max(-1,min(1,start.dot(end))))
    for i in (1,2):
        label='Mars_Site_Shaft_'+str(i)
        if label not in aa:
            f=i/3
            direction=(start*math.sin((1-f)*arc)+end*math.sin(f*arc)).normal()
            pos=surface(planet.get_planet_center()+direction*planet.get_approximate_radius())
            place(label,u.TargetPoint,pos,u.MathLibrary.make_rot_from_z(direction))
        zones.append((label,1220,False))
    exclusions=[setp(u.JTSDustExclusion(),center=aa[label],radius=r,shelter=shelter) for label,r,shelter in zones]
    classes=[u.load_asset(BP+'/BP_Mars_'+name).generated_class() for name in ('Woodlouse','Larva','DuskMoth','Moth','Worm')]
    setp(spawner,storm_class=storm,susceptible_species=classes,exclusions=exclusions)
    assert len(spawner.get_editor_property('exclusions'))==len(zones)
    assert before==[signature(a) for a in protected], 'Protected structure or planet changed'
    assert levels.save_current_level()
    u.log('MARS_SURFACE_STAGE1_SAVED beds=%d furniture=%d exclusions=%d protected=%d'%
          (len(garden_slots),len(fixtures),len(zones),len(protected)))


if __name__=='__main__':
    author()
