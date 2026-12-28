earth=bpy.context.view_layer
earth.name='01 | EarthMenu'
space=S.view_layers.new('02 | SpaceGameplay');space.use=False
C['Datum   /   Collision'].hide_viewport=True
for n in (W,D,F,G,COM):
    C[n].hide_render=False
    earth.layer_collection.children[n].exclude=True
for n in (W,D,F):space.layer_collection.children[n].exclude=True
group('Movement')
pod=obj('CABIN  |  +X release',None)
for n in ('04   /   Monocoque','05   /   Interior',SHOE,TAIL,G,COM,'Practical'):
    for o in C[n].objects:
        if not o.parent and not o.name.startswith('Core'):o.parent=pod
def slide(root,idx,points):
    for frame,x in points:
        root.location[idx]=x;root.keyframe_insert('location',index=idx,frame=frame)
    for fcu in root.animation_data.action.layers[0].strips[0].channelbags[0].fcurves:
        for pt in fcu.keyframe_points:pt.interpolation='LINEAR'
for s,parts in heads:
    ctrl=obj('Release  |  '+str(s),None)
    for o in parts:o.parent=ctrl
    slide(ctrl,1,[(1,0),(13,s*86)])
slide(pod,0,[(1,0),(13,0),(113,1000)])
S.frame_end=113
for frame,n in [(1,'Docked'),(13,'Arms clear'),(63,'Half'),(113,'Detached')]:
    S.timeline_markers.new(n,frame=frame)
S.frame_set(1)
S['Loadout']='01 | EarthMenu   /   02 | SpaceGameplay with magnetic rack and axial payload'
S['Datum']='X302 terminal plane, X308 pivot, ground -192 cm. UE Y = -Y.'
S.cycles.device='GPU'
for area in bpy.context.screen.areas:
    if area.type=='VIEW_3D':area.spaces.active.overlay.show_overlays=False
