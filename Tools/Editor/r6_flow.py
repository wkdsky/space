"""R6 Noctis visual freight. Editor entry points operate on the open map only."""
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DATA = next(p.parent for p in (ROOT / 'Docs/Mars/Noctis').glob('*/data/balance.json'))
OUT = ROOT / 'Saved/R6/flow'
SPEED = 2.2
TILE = 3.0


def routes():
    """Return bottom pivots in mine metres. Rail hooks and freight share the same pivot."""
    factories = json.loads((DATA / 'factories.json').read_text(encoding='utf8'))
    result = []
    for site in factories['sites']:
        for i, belt in enumerate(site['belts']):
            width = 4 if i < 2 else 4.2 if belt['branch'] else 2.69 if belt['id'] == 'D_belt_4' else 3.9
            # Top of the retained conveyor rollers sits 47.5 cm above its structural centre.
            lift = .493 + i * .003
            path = [[-z, x, round(y + lift, 4)] for x, y, z in belt['path']]
            result.append(dict(id=belt['id'], cargo=belt['cargo'].title(), path=path, width=width,
                               slots=len(belt['offsets']), seconds=belt['length']/SPEED, scale=1.0))
    assert len(result) == 19
    duct_file = ROOT / 'Saved/R6/curves/routes.json'
    ducts = json.loads(duct_file.read_text(encoding='utf8')) if duct_file.is_file() else {}
    for route in factories['rail']:
        key = route['id']
        points = ducts.get(key, [[-z, x, y] for x, y, z in route['route']])
        scale = .8 if route['tube'] else 1.
        # The gantry centerline sits 73.5 cm above the running surface.
        drop = .975 * scale if route['tube'] else 1.95 + .735
        result.append(dict(id=key, cargo=route['type'].title(), path=[[x, y, z-drop] for x, y, z in points],
                           slots=route['slots'], seconds=route['travelSeconds'], scale=scale))
    return result


def treads():
    """Blender background export. Joined mitres preserve continuous phase at belt corners."""
    import bpy
    from mathutils import Vector
    bpy.ops.wm.read_factory_settings(use_empty=True)
    verts, faces, coords = [], [], []
    for belt in routes()[:19]:
        path = [Vector((x, -y, z)) for x, y, z in belt['path']]
        tangents = [(b-a).normalized() for a, b in zip(path, path[1:])]
        sides = [Vector((-v.y, v.x, 0.)) for v in tangents]
        distance = 0.
        for i, pos in enumerate(path):
            prev, side = sides[max(i-1, 0)], sides[min(i, len(sides)-1)]
            across = (prev+side) * (belt['width']*.454/(1+prev.dot(side)))
            if i:
                distance += (pos - path[i-1]).length
                j = len(verts)
                faces.append((j-2, j, j+1, j-1))
            verts.extend((pos-across, pos+across))
            coords.extend(((distance/TILE, 0.), (distance/TILE, 1.)))
    mesh = bpy.data.meshes.new('SM_R6_Treads')
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    layer = mesh.uv_layers.new(name='BeltUV')
    for loop in mesh.loops:
        layer.data[loop.index].uv = coords[loop.vertex_index]
    assert len(mesh.polygons) == 23 and all(p.normal.z > .99 for p in mesh.polygons)
    mesh.materials.append(bpy.data.materials.new('M_R6_Treads'))
    obj = bpy.data.objects.new(mesh.name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.export_scene.fbx(filepath=str(OUT / 'SM_R6_Treads.fbx'), use_selection=True, axis_forward='-Y',
                             axis_up='Z', mesh_smooth_type='FACE', use_tspace=True)


def material(path):
    """Build and recompile a dedicated conveyor graph. The caller owns save and locks."""
    import unreal as u
    lib, ml = u.EditorAssetLibrary, u.MaterialEditingLibrary
    folder, name = path.rsplit('/', 1)
    assert name == 'M_R6_Treads'
    if lib.does_asset_exist(path):
        mat = lib.load_asset(path)
    else:
        mat = u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.Material, u.MaterialFactoryNew())
    assert mat
    ml.delete_all_material_expressions(mat)

    def node(kind, x, y, **kw):
        result = ml.create_material_expression(mat, getattr(u, 'MaterialExpression'+kind), x, y)
        if kw:
            result.set_editor_properties(kw)
        return result

    def link(a, b, pin='', ch=''):
        assert ml.connect_material_expressions(a, ch, b, pin), (a, b, pin)
        return b

    def output(a, prop, ch=''):
        assert ml.connect_material_property(a, ch, getattr(u.MaterialProperty, 'MP_'+prop)), prop

    pan = node('Panner', -2140, 0, speed_x=-SPEED/TILE, speed_y=0.)
    root = '/Game/Space/Planets/MarsSystem/Mars/Environment/Noctis/Mine/T_Noctis_DeckGrate_'
    for k, y, sampler in [('BaseColor', -620, 'COLOR'), ('Normal', -320, 'NORMAL'), ('ORM', 0, 'MASKS')]:
        tex = lib.load_asset(root+k)
        assert tex
        sample = node('TextureSample', -690, y, texture=tex,
                      sampler_type=getattr(u.MaterialSamplerType, 'SAMPLERTYPE_'+sampler))
        link(pan, sample)
        if k == 'ORM':
            for key, channel in zip(('AMBIENT_OCCLUSION', 'ROUGHNESS', 'METALLIC'), 'RGB'):
                output(sample, key, channel)
        elif k == 'Normal':
            output(sample, 'NORMAL')
        else:
            output(sample, 'BASE_COLOR', 'RGB')
    # V-shaped reflective strips moving at the carrier speed.
    along = link(pan, node('ComponentMask', -1890, 310, r=True, g=False))
    across = link(pan, node('ComponentMask', -1890, 520, r=False, g=True))
    side = link(across, node('Subtract', -1690, 520, const_b=.5), 'A')
    slope = link(link(side, node('Abs', -1500, 520)), node('Multiply', -1310, 520, const_b=.34), 'A')
    phase = link(slope, link(along, node('Add', -1120, 310), 'A'), 'B')
    stripe = link(link(phase, node('Cosine', -960, 310, period=1.)), node('Saturate', -810, 310))
    narrow = link(stripe, node('Power', -660, 310, const_exponent=54.))
    tint = node('Constant3Vector', -690, 520, constant=u.LinearColor(.74, .40, .09, 1.))
    output(link(tint, link(narrow, node('Multiply', -370, 350), 'A'), 'B'), 'EMISSIVE_COLOR')
    ml.recompile_material(mat)
    return mat


def audit(settlement, apply=False):
    """Probe the live hidden walk surface and all guard rails in their own deck frame."""
    import unreal as u
    actors = {a.get_actor_label(): a for a in u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors()}
    assert actors['NM_Settlement'] == settlement
    walk = actors['NM_Walk'].static_mesh_component
    rails = actors['NM_Barriers'].static_mesh_component
    frame = actors['NM_Walk'].get_actor_transform()
    guards = list(settlement.get_editor_property('guards'))
    assert len(guards) == 147
    prop = lambda g, k: g.get_editor_property(k)
    local = lambda p: u.MathLibrary.inverse_transform_location(frame, p)
    world = lambda x, y, z: u.MathLibrary.transform_location(frame, u.Vector(x, y, z))
    points = [local(prop(g, 'point')) for g in guards]
    # Horizontal circumscribed radius from the robot combat body's box plus 10 cm.
    radii = [(68, 87, 120)[prop(g, 'model')] for g in guards]
    directions = [(math.cos(i*math.tau/64), math.sin(i*math.tau/64)) for i in range(64)]

    def trace(mesh, a, b):
        hit = mesh.line_trace_component(a, b, True, False, False)
        if not hit or hit[0] is False:
            return None
        return next(v for v in hit if isinstance(v, u.Vector))

    def probe(index, p):
        x, y, z = p.x, p.y, p.z
        radius = radii[index]
        ground, guardrail = [], False
        for dx, dy in [(0., 0.), *directions]:
            xx, yy = x+radius*dx, y+radius*dy
            hit = trace(walk, world(xx, yy, z+60), world(xx, yy, z-115))
            if hit is not None:
                ground.append(local(hit).z)
            if dx or dy:
                guardrail |= trace(rails, world(x, y, z+29), world(xx, yy, z+29)) is not None
        if len(ground) != 1 + len(directions) or max(ground)-min(ground) > 46:
            return 'floor'
        if guardrail:
            return 'rail'
        return None

    defects, fixes = {}, {}
    for i, p in enumerate(points):
        problem = probe(i, p)
        if not problem:
            continue
        defects[i] = problem
        # Same deck, nearest safe footprint with room for the adjacent sentries.
        for distance in range(25, 326, 25):
            for dx, dy in directions[::4]:
                q = u.Vector(p.x+dx*distance, p.y+dy*distance, p.z)
                if any(j != i and math.dist(q.to_tuple(), other.to_tuple()) < radii[i]+radii[j]+15
                       for j, other in enumerate(points)):
                    continue
                if not probe(i, q):
                    fixes[i] = tuple(round(v*.01, 3) for v in q.to_tuple())
                    points[i] = q
                    break
            if i in fixes:
                break
    if apply and defects:
        assert len(fixes) == len(defects), (defects, fixes)
        assert set(fixes) <= {58, 116}, 'Unexpected scene changes. Review before moving additional guards.'
        for i in fixes:
            guards[i].set_editor_property('point', world(*points[i].to_tuple()))
        settlement.modify()
        settlement.set_editor_property('guards', guards)
    return dict(count=len(guards), defects=defects, fixes=fixes, applied=bool(apply and fixes))


if __name__ == '__main__':
    treads()
