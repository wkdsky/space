// Runs in a fresh scene. Probe the centre, two offset lanes and three heights.
let samples=[],obstacles=[],out=[],hits={},staticCount=0,probeCount=0;
for(let e of sockets){
 let a=[],lane=Math.min(1.11,e.width*.29);
 for(let v of [-lane,0,lane]){
  const st=e.lo.clone().addScaledVector(e.normal,v),end=e.hi.clone().addScaledVector(e.normal,v);
  let near=st.clone(),far=end.clone();
  function off(edge){
   let p=edge[0],q=edge.at(-1);
   for(let j=0;j<edge.length-1;j++){
    p=edge[j];q=edge[j+1];
    let x=p.clone().sub(e.a).dot(e.normal),y=q.clone().sub(e.a).dot(e.normal);
    if(v>=x-1e-5&&v<=y+1e-5)return p.clone().lerp(q,(v-x)/(y-x))
   }
   throw Error('Missing seam')
  }
  for(let [p,q] of [[off(e.edgeA),st],[st,end],[end,off(e.edgeB)]]){
   let n=Math.max(1,Math.ceil(p.distanceTo(q)/.38));
   for(let j=0;j<=n;j++)for(let h of [.52,1.31,2.06])a.push(offset(p.clone().lerp(q,j/n),0,h,0))
  }
 }
 probeCount+=a.length;samples.push([e.id,new T.Box3().setFromPoints(a),a])
}
world.updateMatrixWorld(true);
let inv=new T.Matrix4(),pt=V(),ray=new T.Raycaster(),temp=new T.Matrix4();
let moving=new Set([...chain.flatMap(a=>[a.overlay,a.pod,...a.nodes.flatMap(n=>n.foes),...a.belts.map(b=>b.o),...a.docks.map(d=>d.lift)]),...shipments.flatMap(e=>e.cars.map(c=>c.group)),...insideRoutes.flatMap(s=>s.guards.flatMap(n=>n.foes)),...returnTrains.map(t=>t.hook),outlineRoot,shortcuts,accessRig]);
function check(geo,m,obj=null){
 const type=geo.type;
 if(!geo.boundingBox)geo.computeBoundingBox();
 let bbox=geo.boundingBox.clone().applyMatrix4(m);staticCount++;
 let potential=samples.filter(([id,b])=>b.intersectsBox(bbox));
 if(!potential.length)return;
 inv.copy(m).invert();let center=bbox.getCenter(V()).toArray().map(x=>Math.round(x*10)/10);
 for(let [id,b,list] of potential)for(let x of list){
  if(!bbox.containsPoint(x))continue;
  let hit=false;pt.copy(x).applyMatrix4(inv);
  if(type==='BoxGeometry')hit=Math.max(Math.abs(pt.x),Math.abs(pt.y),Math.abs(pt.z))<.5;
  if(type==='CylinderGeometry')hit=Math.abs(pt.y)<.5&&Math.hypot(pt.x,pt.z)<lerp(geo.parameters.radiusBottom,geo.parameters.radiusTop,pt.y+.5);
  if(geo===rockG)hit=pt.length()<1;
  if(type==='ExtrudeGeometry')hit=geo.boundingBox.containsPoint(pt);
  if(obj&&obj.material.flatShading){
    ray.set(x,Y);hit=ray.intersectObject(obj,false).length%2===1
  }
  if(hit){
    let code=[id,type,center].join(' ');if(!hits[code])hits[code]={at:x.toArray().map(v=>v.toFixed(2)),n:0};
    hits[code].n++
  }
 }
}
world.traverseVisible(ch=>{
 if(!ch.isMesh)return;
 for(let g=ch;g;g=g.parent)if(moving.has(g))return;
 if(ch.isInstancedMesh){
  for(let i=0;i<ch.count;i++){ch.getMatrixAt(i,temp);check(ch.geometry,temp.premultiply(ch.matrixWorld))}
 }else if(ch.material.flatShading||['BoxGeometry','CylinderGeometry'].includes(ch.geometry.type))check(ch.geometry,ch.matrixWorld,ch)
});
return {spans:samples.length,probeCount,staticCount,hits}
