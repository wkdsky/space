let paths=[];
for(let a of routes){
let add=(label,p)=>paths.push([a.id+label,p]);
for(let j=0;j<a.total;j+=.59)add('line',surf(a,j).addScaledVector(Y,1.3));
for(let e of shipments)if(e.src===a&&!e.duct){
for(let j=1;j<e.path.total-1;j+=.6)add('rail',offset(locate(e.path,j)[0],0,-3.6,0))}

for(let d=-a.limit;d<a.limit;d+=.8)add('inside',offset(aisle(a,d),0,1.38,0));
for(let d=0;d<10;d+=.5)add('door',offset(a.p.at(-1),0,1.21,-d));
if(a.i<2)for(let ps of [getFoot(a.i),insideRoutes[a.i].old,insideRoutes[a.i].key]){
 let line=trail(ps);for(let d=0;d<line.total;d+=.69)add('man',offset(locate(line,d)[0],0,1.42,0))
}
for(let id of [-501,501])for(let f=0;f<1;f+=.02)add('spur',offset(spurPoint(a,id,f),0,1.13,0))
if(a.i<2){let road=trail(insideRoutes[a.i].bridge); for(let d=.1;d<road.total;d+=.4)add('pc',offset(locate(road,d)[0],0,1.35,0))}
let roadPart=trail(a.branch);for(let j=1;j<roadPart.total;j+=.64)add('side',offset(locate(roadPart,j)[0],0,1.26,0))
}
world.updateMatrixWorld(true);let blockers={},m4=new T.Matrix4(),pt=V(),p=V(),sc=V();
world.traverse(ch=>{
 if(ch.parent?.parent===outlineRoot||ch.parent===outlineRoot||shipments.some(e=>e.cars.some(c=>ch.parent===c.group||ch.parent===c.load||ch.parent?.parent===c.load))||routes.some(a=>a.docks.some(d=>ch.parent===d.lift||ch.parent===d.load)||a.belts.some(b=>ch.parent===b.o))||!ch.isInstancedMesh||ch.parent===roof||ch.parent===shortcuts||ch.parent===transport)return;
 let typ=ch.geometry.type;for(let i=0;i<ch.count;i++){
 ch.getMatrixAt(i,m4);m4.premultiply(ch.matrixWorld);p.setFromMatrixPosition(m4);sc.setFromMatrixScale(m4);
 if(sc.length()<2)continue;
 let dist=sc.lengthSq(),inv=m4.clone().invert();
 for(let [name,x] of paths){
 if(x.distanceToSquared(p)>dist)continue;
 pt.copy(x).applyMatrix4(inv);
 let hit=typ==='BoxGeometry'?Math.max(...pt.toArray().map(Math.abs))<.499:typ==='CylinderGeometry'?Math.hypot(pt.x,pt.z)<.97&&Math.abs(pt.y)<.49:pt.length()<.89;
 if(hit){let k=name+' '+typ.slice(0,3)+' '+p.toArray().map(Math.round);blockers[k]??=[];blockers[k].push(x.toArray().map(Math.round))}
 }
 }
});
return Object.entries(blockers).map(([s,l])=>[s,l.length,l[0]]).slice(0,45)
