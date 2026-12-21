"""Unlit hand-dug bypass after the receiving bay. Use the original one-shot patrols."""
import unreal as u
ed=u.get_editor_subsystem(u.EditorActorSubsystem)
actors={a.get_actor_label():a for a in ed.get_all_level_actors()}
mine=actors['NM_Settlement']
planet=mine.get_editor_property('planet')
guide=list(mine.get_editor_property('guide').get_editor_property('points'))
assert len(guide)==91
lights={'MC_NT_Light_'+n for n in 'Bend Bedrock10 Search BayRim Bedrock12 Bedrock13 Lava18 Flow19 Lava20 Flow21'.split()}
for label,a in actors.items():
    if label.startswith('IL_Bend_') or label in lights:
        assert ed.destroy_actor(a),label
k=u.AttachmentRule.KEEP_WORLD
M=u.MathLibrary
for name,posts,deck in [
    ('FlankerL',[(14,-66),(30,58),(51,-72),(73,59)],[(-113,-36.7)]),
    ('FlankerR',[(19,73),(58,63),(81,-75)],[(-109,-31)]),
    ('Hauler',[(26,-82),(66,-65)],[(-111,-28.6)])]:
    patrol=actors['MC_NT_Settlement_'+name]
    points=[actors['MC_NT_Spawn_'+name]]
    def post(key,p,r):
        label='MC_NT_Spawn_Dark_'+name+'_'+key
        a=actors.get(label)
        if not a:
            a=ed.spawn_actor_from_class(u.TargetPoint,p,r)
            a.set_actor_label(label)
            a.set_folder_path('Mars/Noctis/ConveyorTunnels')
            a.root_component.set_mobility(u.ComponentMobility.MOVABLE)
            a.attach_to_actor(planet,'',k,k,k,False)
            a.set_owner(planet)
        a.set_actor_location_and_rotation(p,r,False,True)
        points.append(a)
    for i,side in posts:
        up=actors['NM_Bypass%d'%((i-2+1)//3)].get_actor_up_vector()
        rotation=M.make_rot_from_zx(up,guide[i-1]-guide[i+1])
        post(str(i),guide[i]+M.get_right_vector(rotation)*side,rotation)
    for j,(x,y) in enumerate(deck):
        p=M.transform_location(mine.get_actor_transform(),u.Vector(x*100,y*100,-465))
        post('Exit%d'%j,p,M.make_rot_from_zx(mine.get_actor_up_vector(),guide[-1]-p))
    patrol.set_editor_properties(dict(spawn_anchors=points,enemy_count=len(points),maintain_population=False))
    u.log('DARK POSTS '+name+' '+str(len(points)))
