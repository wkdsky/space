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
 total=[];saved=[];err=[];closest=[];throat=[]
 for t in sorted(set(list(np.arange(0,36.01,1 if fast else .25))+[12.6,25.2])):
  coords=geometry(t);vs=coords.tolist()
  def tree(k):return BVHTree.FromPolygons(vs,part[k],all_triangles=True)
  fang=tree('Enamel');pad=tree('Muzzle');gullet=tree('Gullet')
  hits=len(fang.overlap(pad));gh=len(gullet.overlap(pad))
  if hits:total.append([float(t),hits])
  if gh:throat.append([float(t),gh])
  h=obj.data.materials[0].node_tree.nodes['HeatAlpha'].outputs[0].default_value
  err.append(abs(h-heat(t/36)))
  if t in (0,12.6,25.2,36):
   saved.append(dict(frame=float(t),heat=h,neck=tuple(rig.pose.bones[COL].head),keys=[k.value for k in obj.data.shape_keys.key_blocks[1:]]))
  if t==36:
   external={k:len(fang.overlap(tree(k))) for k in part if k not in ('Gullet','Enamel')}
   enclosure={k:len(gullet.overlap(tree(k))) for k in part if k not in ('Enamel','Gullet')}
   nearest=min(pad.find_nearest(vs[j])[-1] for j in F.groups['Enamel'])
   margin=(coords[F.groups['Muzzle'],0].max()-coords[F.groups['Enamel'],0].max())
   print('SEALED',external,enclosure,nearest,margin)
   stats.update(closed_teeth_hits=external,closed_sheath_hits=enclosure,closed_tooth_vertex_pad_min_mm=nearest*1000,closed_axial_setback_mm=float(margin*1000))
  if t%1==0:closest.append(coords)
 print('TOOTH',total[:4],total[-4:],'THROAT',throat[:3],throat[-3:],max(err))
 rig.animation_data.action=rev
 diff=max(float(np.max(np.abs(geometry(36-i)-p))) for i,p in enumerate(closest))
 rig.animation_data.action=act
 stats.update(samples=len(err),teeth_pad_intersections=total,gullet_pad_intersections=throat,heat_max_error=max(err),reverse_max_error_m=diff,keys=saved)
 print('REVERSE',diff,flush=True)
if __name__=='__main__':
 fresh()
 for y in [False,True]:audit(*make(y),fast=True)
