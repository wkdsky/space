"""Probe the saved Mars v3 station in PIE and capture the Step 1 views."""
import importlib
import itertools
import json
import math
import sys
import time
import traceback
import uuid
from pathlib import Path

import unreal as u

sys.path.insert(0, str(Path(__file__).resolve().parent))
import author_mars_v3_step1 as design
from audit_mars_lift_shaft import ShaftAudit

design = importlib.reload(design)
V = u.Vector
P = design.P
ROOT = Path(u.Paths.project_dir()).resolve()
OUT = ROOT/'Saved/Screenshots/MarsV3_Step1'
OUT.mkdir(parents=True,exist_ok=True)
QA = ROOT/'Saved/MarsV3Step1QA'
QA.mkdir(parents=True,exist_ok=True)
EDITOR = u.get_editor_subsystem(u.UnrealEditorSubsystem)
LEVEL = u.get_editor_subsystem(u.LevelEditorSubsystem)


def spawn(world, cls, transform):
    gs = u.get_default_object(u.GameplayStatics)
    scale = u.SpawnActorScaleMethod.MULTIPLY_WITH_ROOT
    actor = gs.call_method('BeginDeferredActorSpawnFromClass', (
        world,cls,transform,u.SpawnActorCollisionHandlingMethod.ALWAYS_SPAWN,None,scale))
    return gs.call_method('FinishSpawningActor',(actor,transform,scale))


def frame_camera(pc, camera, frame, position, target, fov, exposure):
    start, end = (frame.transform_location(V(*xyz)) for xyz in (position,target))
    camera.set_actor_location_and_rotation(start,u.MathLibrary.make_rot_from_xz(end-start,design.axes(frame)[2]),False,True)
    lens = camera.get_component_by_class(u.CameraComponent)
    lens.set_field_of_view(fov)
    lens.set_editor_property('constrain_aspect_ratio',False)
    pp = lens.get_editor_property('post_process_settings')
    design.setp(pp,override_auto_exposure_method=True,auto_exposure_method=u.AutoExposureMethod.AEM_MANUAL,
                override_auto_exposure_apply_physical_camera_exposure=True,auto_exposure_apply_physical_camera_exposure=False,
                override_auto_exposure_bias=True,auto_exposure_bias=exposure)
    lens.set_editor_property('post_process_settings',pp)
    pc.set_view_target_with_blend(camera,0.)


def screenshot(world, path):
    u.SystemLibrary.execute_console_command(world,f'Shot -nosuffix filename="{path.as_posix()}"')


def traces(world,a,hub,rooms,sections):
    keep = [actor for label,actor in a.items() if
            label.startswith(('MC_S22_Hub_','MC_S22_BR_','MC_S22_B1_','MC_S22_B2_','MC_S22_B3_','MC_S22_BM_',
                              'MC_Joint_','MC_BM_Transfer','MC_V3_'))]
    ignore = list(set(a.values())-set(keep))
    failures,counts = [],{}

    def ray(name, start, end, expected=True, specific=None):
        hit = u.SystemLibrary.line_trace_single(world,start,end,u.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                True,ignore,u.DrawDebugTrace.NONE,True)
        actor = hit.to_tuple()[9] if hit else None
        counts[name] = counts.get(name,0)+1
        if bool(actor)!=expected or specific is not None and actor!=specific:
            failures.append((name,actor.get_actor_label() if actor else None,
                             design.station.vec(hub.inverse_transform_location(start)),
                             design.station.vec(hub.inverse_transform_location(end))))

    for degree in range(0,360,2):
        heading = design.direction(hub,degree)
        for height in (15,240,496,510,710,985):
            if height<500 and min((degree+36)%72,72-(degree+36)%72)>18:
                # At the five intended mouths the hall is sampled separately.
                continue
            base = hub.translation+design.axes(hub)[2]*height
            ray('Hub walls',base+heading*700,base+heading*1190)
    for x,y in itertools.product(range(-850,851,85),repeat=2):
        if math.hypot(x,y)>975:
            continue
        for z,target in ((40,-95),(940,1120)):
            if z==940 and math.hypot(x,y)<300:
                # The elevator bore replaces the roof here. Probe its enclosure below.
                continue
            ray('Hub deck and roof',hub.transform_location(V(x,y,z)),hub.transform_location(V(x,y,target)))

    for n,hall in sections.items():
        start = hall[0]
        for index,(first,second) in enumerate(zip(hall,hall[1:])):
            for t in (.08,.25,.5,.75,.92):
                # Avoid the intentional overlap with the Hub and airlock floor.
                p,x,up = [f+(s-f)*t for f,s in zip(first,second)]
                if index==0 and (p-start[0]).length()<100:
                    continue
                for flank in (-220,0,220):
                    foot = p+x*flank
                    ray(n+' corridor deck',foot+up*35,foot-up*100)
                    ray(n+' corridor ceiling',foot+up*460,foot+up*620)
                for height in (18,190,495):
                    mid = p+up*height
                    for side in (-1,1):
                        ray(n+' corridor sides',mid+x*(side*205),mid+x*(side*420))
                ray(n+' corridor centre',p+up*100,p+up*360,False)

    for n,room in rooms.items():
        w,d,h =  (1200,1200,1000) if n=='BR' else (2700,3600,design.HEIGHT[n])

        def local(name,begin,end):
            ray(n+' room '+name,room.transform_location(V(*begin)),room.transform_location(V(*end)))
        for x,y in itertools.product(range(-w+10,w,175),range(-d+10,d,175)):
            local('ceiling',(x,y,h-35),(x,y,h+85))
            # B3's icy pool has a recessed solid basin under breakable tiles.
            local('deck',(x,y,15),(x,y,-930 if n=='B3' else -85))
        for s in (-1,1):
            for y,z in itertools.product(range(-d+8,d,115),range(8,h,90)):
                local('side',(s*(w-30),y,z),(s*(w+86),y,z))
            for x,z in itertools.product(range(-w+8,w,115),range(8,h,90)):
                if s==-1 and abs(x)<(202 if n=='BR' else 302) and z<(402 if n=='BR' else 502):
                    continue
                if n!='BR' and s==1 and ((-553<x<-247 and 297<z<653) or (-103<x<603 and 397<z<653)):
                    continue
                local('ends',(x,s*(d-28),z),(x,s*(d+86),z))
        if n in ('B2','B3','BR'):
            for s, rise in itertools.product((-1,1),(45,70,95)):
                for y in range(-d,d+1,50):
                    local('side roof joint',(s*(w-65),y,h-60),(s*(w+95),y,h+rise))
                for x in range(-w,w+1,50):
                    local('end roof joint',(x,s*(d-65),h-60),(x,s*(d+95),h+rise))
    shaft = ShaftAudit(world,a['MC_CentralElevator'])
    shaft.seams_and_skins()
    shaft.sightlines()
    counts.update(shaft.counts)
    return {'counts':counts,'samples':sum(counts.values()),'errors':failures+shaft.failures}


def run(world, pc, pawn, capture_b1):
    a = {x.get_actor_label():x for x in u.GameplayStatics.get_all_actors_of_class(world,u.Actor)}
    planet = next(x for x in a.values() if isinstance(x,u.JTSPlanetAnchor) and str(x.get_planet_id())=='Mars')
    instance = u.GameplayStatics.get_game_instance(world)
    exp = next(s for s in u.ObjectIterator(u.JTSExpeditionSubsystem) if s.get_outer()==instance)
    hub,rooms,sections = design.current_layout(a)
    camera = spawn(world,u.CameraActor,u.Transform())
    pawn.set_gameplay_planet(planet)
    pawn.set_actor_location(hub.transform_location(V(530,145,122)),False,True)
    pawn.initialize_planet_frame()
    pawn.get_component_by_class(u.CharacterMovementComponent).disable_movement()
    pawn.set_actor_hidden_in_game(True)
    u.SystemLibrary.execute_console_command(world,'ShowHUD')
    u.SystemLibrary.execute_console_command(world,'r.MotionBlurQuality 0')
    audit = traces(world,a,hub,rooms,sections)
    (QA/'Geometry.json').write_text(json.dumps(audit,indent=2),encoding='utf8')
    wall = a[P+'BM_SealedBreachWall']
    mesh = wall.get_component_by_class(u.StaticMeshComponent)
    sign = a['MC_R2_Hub_BR_Neon']
    br = a['MC_BR_Door']
    lights = [x.point_light_component for k,x in a.items() if k.startswith(P+'BR_Combat_')]
    mains = [x.get_component_by_class(u.LightComponent) for k,x in a.items() if design.main_light(k)]
    airlocks = [x for k,x in a.items() if design.ACCESS_LIGHT.fullmatch(k)]
    assert len(airlocks)==8 and all(design.MAIN_LIGHT_TAG in [str(t) for t in x.tags] for x in airlocks)
    assert len(mains)==48
    pillars = [x for k,x in a.items() if k.startswith('MC_Tuantuan_ChargePillar_')]
    assert len(pillars)==2
    for pillar in pillars:
        end = pillar.get_actor_location()
        start = end-pillar.get_actor_forward_vector()*160
        hit = u.SystemLibrary.line_trace_single(world,start,end,u.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                True,[pawn],u.DrawDebugTrace.NONE,True)
        assert hit and hit.to_tuple()[9]==pillar,'BR cover pillar lost collision'

    def breach_obstruction():
        start,end = (rooms['BM'].transform_location(V(x,1800,240)) for x in (2670,2800))
        hit = u.SystemLibrary.line_trace_single(world,start,end,u.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                True,[pawn],u.DrawDebugTrace.NONE,True)
        return hit.to_tuple()[9] if hit else None

    initial = [mesh.is_visible(),str(mesh.get_collision_profile_name()),sign.neon.get_material(0).get_name(),
               br.get_editor_property('authorized'),sum(x.is_visible() for x in lights),sum(x.is_visible() for x in mains)]
    signals = {n:a[f'MC_R2_Hub_{n}_Neon'].neon.get_material(0).get_name().rsplit('_',1)[-1] for n in design.WINGS}
    u.log(f'MARS_V3_PIE_INITIAL {initial}')
    assert initial[0] and initial[1]=='BlockAll' and initial[2].endswith('LockedRed') and not initial[3]
    assert initial[4:]==[4,0],initial
    assert all(s==('ClearedGreen' if n=='BM' else 'LockedRed') for n,s in signals.items()),signals
    assert breach_obstruction()==wall,'Sealed BM breach does not block the chamber'
    u.GameplayStatics.apply_damage(wall,10000,None,pawn,None)
    assert not wall.get_editor_property('can_be_damaged') and mesh.is_visible() and breach_obstruction()==wall, \
        'Damage affected the BM seal'
    exp.set_facility_flag('Mars_Power')
    yield .9
    assert not any(x.is_visible() for x in mains) and all(x.is_visible() for x in lights)

    def hub_point(angle,r,z):
        angle=math.radians(angle)
        return (r*math.cos(angle),r*math.sin(angle),z)

    views = [
        (OUT/'01_Hub_72deg_Overview.png',hub,(360,-55,172),hub_point(-33,1030,525),110,1.4),
        (QA/'02_Hub_B1.png',hub,(-360,-260,185),hub_point(216,970,460),100,2.2),
        (QA/'02_Hub_B2.png',hub,(-360,260,185),hub_point(144,970,460),100,2.2),
        (QA/'02_Hub_B3.png',hub,(133,435,185),hub_point(72,970,460),100,2.2),
        (OUT/'03_B1_Dark_FlickerOnly.png',rooms['B1'],(2200,-3270,370),(-420,965,275),89,.3),
        (OUT/'04_B2_CornerWarningLights_NoFlicker.png',rooms['B2'],(2240,-3040,297),(-1450,-1550,145),83,3.),
        (OUT/'05_B3_CornerWarningLights_Pool.png',rooms['B3'],(2300,-3210,365),(-490,580,-45),83,2.9),
        (QA/'06_BM_WallMark.png',rooms['BM'],(-1890,design.BM_WALLMARK_Y,335),
         (-2692,design.BM_WALLMARK_Y,327),95,3.7),
        (QA/'06_BM_Breach.png',rooms['BM'],(2040,2230,245),(2701,1800,245),78,4.2),
        (QA/'07_BR_HubSign.png',hub,(405,0,185),hub_point(0,970,490),92,2.0),
        (QA/'07_BR_SealedDoor.png',rooms['BR'],(-120,-1900,205),(0,-1200,209),74,2.4),
        (QA/'07_BR_Interior.png',rooms['BR'],(90,-1040,495),(325,650,530),94,1.4),
    ]
    for path,frame,eye,target,fov,ev in views:
        if not capture_b1 and path.name.startswith('03'):
            continue
        frame_camera(pc,camera,frame,eye,target,fov,ev)
        yield 3.6 if path.name.startswith(('04','05')) else .65
        if path.name.startswith('03'):
            flashes = [x.flash_light for x in a.values() if isinstance(x,u.JTSFaultyFlickerLight)]
            until = time.monotonic()+30
            while not any(x.is_visible() for x in flashes) and time.monotonic()<until:
                yield 0.
        screenshot(world,path)
        yield .6
    exp.set_facility_flag(design.AUTH)
    yield .4
    assert sign.neon.get_material(0).get_name().endswith('ClearedGreen')
    assert not br.get_editor_property('authorized') and br.exterior_seal.is_visible()
    assert mesh.is_visible() and mesh.get_collision_enabled()!=u.CollisionEnabled.NO_COLLISION
    exp.set_facility_flag(design.BREACH)
    yield .45
    assert not mesh.is_visible() and mesh.get_collision_enabled()==u.CollisionEnabled.NO_COLLISION
    assert not breach_obstruction(),'Open BM breach still blocks passage'
    assert sum(x.is_visible() for x in lights)==4 and not any(x.is_visible() for x in mains)
    (QA/'Runtime.json').write_text(json.dumps({'initial':initial,'initial_signals':signals,'BR_signal_after_authorization':'green',
        'BR_still_sealed_before_reader_swipe':True,'BM_seal_blocks_after_damage_test':True,'breach_collision_after_flag':'disabled',
        'BR_lights_after_flag':4,'BR_cover_pillars_blocking':len(pillars),
        'main_lights_after_surface_power':0,
        'airlock_lights_off':len(airlocks),'tagged_main_lights':len(mains)},indent=2),
        encoding='utf8')
    assert not audit['errors'],f'{len(audit["errors"])} enclosure failures in Geometry.json'
    u.log(f'MARS_V3_PIE_DONE traces={audit["samples"]} errors={len(audit["errors"])}')


def start(capture_b1=True):
    assert not EDITOR.get_game_world()
    (QA/'Error.txt').unlink(missing_ok=True)
    assert LEVEL.load_level(design.MAP)
    u.EditorPythonScripting.set_keep_python_script_alive(True)
    play = u.get_default_object(u.load_class(None,'/Script/UnrealEd.LevelEditorPlaySettings'))
    expedition = u.get_default_object(u.JTSExpeditionSubsystem)
    prefix = 'JTS_MarsV3Audit_'+uuid.uuid4().hex[:10]
    settings = [(expedition,'save_slot_prefix',prefix),(expedition,'save_slot_name',prefix),
                (play,'PlayNumberOfClients',1),(play,'RunUnderOneProcess',True),
                (play,'NewWindowWidth',1600),(play,'NewWindowHeight',900)]
    previous = [(o,k,o.get_editor_property(k)) for o,k,_ in settings]
    for o,k,v in settings:
        o.set_editor_property(k,v)
    state = {'session':None,'wait':time.monotonic()+1,'timeout':time.monotonic()+85,'started':False}

    def finish():
        u.unregister_slate_post_tick_callback(tick_handle)
        if EDITOR.get_game_world():
            LEVEL.editor_request_end_play()
        for o,k,v in previous:
            o.set_editor_property(k,v)

    def tick(_):
        try:
            now = time.monotonic()
            if now<state['wait']:
                return
            if not state['started']:
                LEVEL.editor_request_begin_play()
                state['started'] = True
                return
            world = EDITOR.get_game_world()
            pc = u.GameplayStatics.get_player_controller(world,0) if world else None
            pawn = pc.get_controlled_pawn() if pc else None
            if not isinstance(pawn,u.JTSCharacter):
                assert now<state['timeout'],'PIE has no controlled character'
                if pc and not state.get('travel'):
                    pc.call_method('ServerRequestDebugPlanet',('Mars',False))
                    state['travel'] = True
                return
            if not state['session']:
                state['session'] = run(world,pc,pawn,capture_b1)
            state['wait'] = now+next(state['session'])
        except StopIteration:
            finish()
        except Exception:
            message = traceback.format_exc()
            (QA/'Error.txt').write_text(message,encoding='utf8')
            u.log_error(message)
            finish()

    tick_handle = u.register_slate_post_tick_callback(tick)


if __name__=='__main__':
    start()
