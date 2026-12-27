"""Apply the platform registry and gallery to the existing mine in SpaceWorld."""
import math
import runpy
from pathlib import Path

import unreal as u

level = '/Game/Space/Maps/L_SpaceWorld'
editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
if editor.get_editor_world().get_name() != 'L_SpaceWorld':
    assert u.EditorLoadingAndSavingUtils.load_map(level)
assert not editor.get_game_world()
actors = {a.get_actor_label(): a for a in u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors()}
mine = actors['NM_Settlement']
frame = mine.get_actor_transform()
get = lambda a, key: a.get_editor_property(key)
world = lambda p: u.MathLibrary.transform_location(frame, u.Vector(*p))
local = lambda p: u.MathLibrary.inverse_transform_location(frame, p)
walk = actors['NM_Walk'].static_mesh_component
rails = actors['NM_Barriers'].static_mesh_component
plan = runpy.run_path(str(Path(__file__).with_name('noctis_guard_roster.py')))
sites, links = plan['platforms']()
original, extra = plan['watch_posts']()
ids = list(sites)
sectors = []
for key, site in sites.items():
    x, y, z = site['center']
    point = (-100*z, 100*x, 100*y)
    radius = 100 * site['radius']
    # Use the fixed landing outside the moving cabin.
    if key == 'LIFT':
        point, radius = (-40, 0, -500), 120
    sector = u.JTSMineSector()
    sector.set_editor_properties(dict(code=key, center=world(point), radius=radius,
                                      neighbours=sorted(ids.index(k) for k in links[key])))
    sectors.append(sector)

# Hidden bodies may not have a Chaos scene in an unattended editor. In that case
# intersect the exact triangles exported by build_noctis_mine.py in the same frame.
def raycast(mesh):
    import numpy as np
    path = Path(__file__).resolve().parents[2]/'Saved/Noctis'/(mesh.static_mesh.get_name()+'.npz')
    with np.load(path) as model:
        faces = model['v'][model['f']]*100
    low,high = faces.min(1),faces.max(1)
    def intersect(a,b):
        x,y,z = a
        j,k,l = b
        keep = ((low[:,0] <= max(x,j)) & (high[:,0] >= min(x,j)) &
                (low[:,1] <= max(y,k)) & (high[:,1] >= min(y,k)) &
                (low[:,2] <= max(z,l)) & (high[:,2] >= min(z,l)))
        q = faces[keep]
        if not len(q):
            return None
        edge,side = q[:,1]-q[:,0],q[:,2]-q[:,0]
        delta = np.subtract(b,a)
        cross = np.cross(delta,side)
        det = (edge*cross).sum(1)
        valid = abs(det)>1e-8
        det[~valid] = 1
        rel = a-q[:,0]
        h = np.cross(rel,edge)
        u0 = (rel*cross).sum(1)/det
        v0 = (h*delta).sum(1)/det
        t = (h*side).sum(1)/det
        mask = valid & (u0>=-1e-6) & (v0>=-1e-6) & (u0+v0<1.000001) & (t>=0) & (t<=1)
        return z+delta[2]*t[mask].min() if mask.any() else None
    return intersect


offline = {}
if not walk.line_trace_component(world((-7933,-2560,67)),world((-7933,-2560,-108)),True,False,False):
    offline = {m:raycast(m) for m in (walk,rails)}


def trace(mesh, a, b):
    if offline:
        return offline[mesh](a,b)
    hit = mesh.line_trace_component(world(a),world(b),True,False,False)
    if not hit or hit[0] is False:
        return None
    return local(next(v for v in hit if isinstance(v,u.Vector))).z


def footprint(p, radius):
    x, y, z = p
    h = trace(walk, (x,y,z+60), (x,y,z-115))
    if h is None:
        return False
    for i in range(24):
        a = math.tau*i/24
        xx, yy = x+radius*math.cos(a), y+radius*math.sin(a)
        edge = trace(walk, (xx,yy,z+60), (xx,yy,z-115))
        if edge is None or abs(edge-h)>42 or trace(rails, (x,y,h+28), (xx,yy,h+28)) is not None:
            return False
    return True


guards = list(get(mine,'guards'))
assert len(guards) in (len(original), len(original)+len(extra))
guards = guards[:len(original)]
points = [local(get(g,'point')).to_tuple() for g in guards]
radii = (68,87,120)
for index, spec in enumerate(original):
    g = guards[index]
    tier = ('small','medium','heavy').index(spec['body'])
    assert math.dist(points[index], (-100*spec['xyz'][2],100*spec['xyz'][0],100*spec['xyz'][1]))<600, index
    g.set_editor_properties(dict(sector=ids.index(spec['sector']),model=tier,hp=spec['hp']))
for spec in extra:
    k = ids.index(spec['sector'])
    g = u.JTSMineGuard()
    center = local(get(sectors[k],'center')).to_tuple()
    points.append(center)
    g.set_editor_properties(dict(sector=k,point=world(center),**{a:b for a,b in spec.items() if a!='sector'}))
    guards.append(g)

sizes = [radii[get(g,'model')] for g in guards]
for i, g in enumerate(guards):
    k = get(g,'sector')
    key = ids[k]
    start = points[i]
    x,y,z = start
    offsets = [(0,0)]
    if key in ('L_PC','R_PC','KEY','P1','P2'):
        offsets = [(0,245 if y<0 else -245),(-225,0),(170,135)]
    if key == 'LIFT':
        offsets = [(0,70),(0,-70),(0,0)]
    def fits(q):
        return not any(j!=i and math.dist(q,o)<sizes[i]+sizes[j]+6 for j,o in enumerate(points)) and footprint(q,sizes[i])
    def options():
        for dx,dy in offsets:
            yield x+dx, y+dy, z
        for distance in range(25,326,25):
            for step in range(16):
                a = math.tau * step / 16
                yield x+distance*math.cos(a), y+distance*math.sin(a), z
    pos = next((q for q in options() if fits(q)),None)
    assert pos is not None,(i,key,start)
    if pos != start:
        points[i] = pos
        g.set_editor_property('point',world(pos))
        u.log('WATCH_FIT %d %s %s'%(i,key,pos))


# One continuous query plane spans all four former route drawings.
front = [actors['NM_Assign'+d] for d in 'ABCD']
pad = front[0]
pose = local(pad.get_actor_location())
pose.y = 0
pad.modify()
pad.set_actor_location(world(pose.to_tuple()),False,True)
pad.set_actor_scale3d(u.Vector(.93,7.4,.023))
pad.set_editor_property('title','全景指挥台')
for part in front[1:]:
    part.modify()
    part.set_editor_property('action',u.JTSMineAction.VISUAL)
    part.set_actor_hidden_in_game(True)
    part.set_actor_enable_collision(False)

cover = [actors['NM_Cavern'],actors['NM_Trusses']]
surface = get(get(mine,'planet'),'gameplay_surface_actor')
if surface:
    cover.append(surface)
mine.modify()
mine.set_editor_properties(dict(sectors=sectors,guards=guards,observation_eye=u.Vector(-14500,0,28000),
                                visor_occluders=cover))
u.log('WATCH_READY %d platforms %d guards %s'%(len(sectors),len(guards),[a.get_actor_label() for a in cover]))
if globals().get('SAVE_WATCH', True):
    assert u.EditorLoadingAndSavingUtils.save_map(editor.get_editor_world(),level)
    u.log('WATCH_SAVED')
