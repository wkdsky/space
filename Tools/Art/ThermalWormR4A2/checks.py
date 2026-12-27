import sys
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).parent))
from studio import *
def audit(obj,rig,act,rev,F,stats,fast=False):
 s=b.context.scene
 tris=np.array([t.vertices[:] for t in obj.data.loop_triangles])
 part={k:tris[np.isin(tris,ids).all(axis=1)].tolist() for k,ids in F.groups.items()}
 def geometry(t):
  s.frame_set(int(t),subframe=t%1)
  ev=obj.evaluated_get(b.context.evaluated_depsgraph_get())
  p=np.empty(len(F.v)*3,'f');ev.data.vertices.foreach_get('co',p)
  return p.reshape(-1,3)

 saved=[];err=[];closest=[];intrusions=[];intersections=[];disconnected=[]
 keys=list(F.hinges)
 assert all(list(F.w[i])[0] in ('Petal_UL','Petal_UR') for i in F.groups['Eye']+F.groups['Orbit']+F.groups['Glint'])
 part['shell']=sum([part[k] for k in keys],[])
 for t in sorted(set(list(np.arange(0,36.01,1 if fast else .25))+[12.6,25.2])):
  coords=geometry(t);vs=coords.tolist()
  def tree(k):return BVHTree.FromPolygons(vs,part[k],all_triangles=True)
  fang=tree('Enamel');pad=tree('shell');gullet=tree('Gullet')
  hits=len(fang.overlap(pad));gh=len(gullet.overlap(pad))
  if hits or gh:intrusions.append([float(t),hits,gh])
  panels=[tree(k) for k in keys]
  collar=tree('Collar')
  assert not fang.overlap(collar) and not gullet.overlap(collar)
  if not all(a.overlap(collar) for a in panels):disconnected.append(float(t))
  if t<36:
   overlaps=sum(len(a.overlap(b)) for j,a in enumerate(panels) for b in panels[j+1:])
   if overlaps:intersections.append((float(t),overlaps))
  h=obj.data.materials[0].node_tree.nodes['HeatAlpha'].outputs[0].default_value
  err.append(abs(h-heat(t/36)))
  if t in (0,12.6,25.2,36):
   saved.append(dict(frame=float(t),heat=h,neck=tuple(rig.pose.bones[COL].head),keys=[k.value for k in obj.data.shape_keys.key_blocks[1:]]))
  if t==36:
   join=max(np.linalg.norm(coords[F.boundary[i][1]]-coords[F.boundary[(i+1)%4][0]],axis=1).max() for i in range(4))
   external={k:len(fang.overlap(tree(k))) for k in part if k not in ('Gullet','Enamel')}
   enclosure={k:len(gullet.overlap(tree(k))) for k in external}
   nearest=min(pad.find_nearest(vs[j])[-1] for j in F.groups['Enamel'])
   margin=(coords[sum([F.groups[k] for k in keys],[]),0].max()-coords[F.groups['Enamel'],0].max())
   print('SEALED',external,enclosure,nearest,margin,join)
   stats.update(closed_teeth_hits=external,closed_sheath_hits=enclosure,closed_tooth_vertex_shell_min_mm=nearest*1000,closed_axial_setback_mm=float(margin*1000),max_join_mm=float(join*1000))
  if t%1==0:closest.append(coords)
 print('intrusions',intrusions[:3],intrusions[-3:],'panel crossings',intersections[:3],intersections[-3:],max(err))
 rig.animation_data.action=rev
 diff=max(float(np.max(np.abs(geometry(36-i)-p))) for i,p in enumerate(closest))
 rig.animation_data.action=act
 print('unseated hinge samples',disconnected)
 assert not disconnected
 stats.update(unseated_frames=disconnected,samples=len(err),intrusions=intrusions,open_panel_contacts=intersections,heat_max_error=max(err),reverse_max_error_m=diff,keys=saved)
 print('REVERSE',diff,flush=True)
if __name__=='__main__':
 fresh()
 for y in [False,True]:audit(*make(y),fast=False)
