() => {
 // Isolate graphics representation from labels, paths and invisible UI colliders.
 initRun();view('orbit');renderSim();camSet=false;updateCam(0);world.updateMatrixWorld(true);
 const titles=new Map(),ignored=new Set([ShopUI.loft.mine,shortcuts,warningFX,accessRig,outlineRoot,jointMarks,lightcloud,...routes.map(a=>a.overlay)]);
 let mark=(node,tag)=>titles.set(node,tag),gname='MineV4_Socket';
 for(let [o,name] of [[env,'Geology'],[outcrops,'Geology.Shelves'],[player,'Walkways'],[main,'HubAndLift'],[transport,'Freight.Rail'],[transit,'Patrol'],[deep,'Tubes.Response'],[stockroom,'Storage'],[bulk,'Tubes.Cargo'],[roof,'Roof']])mark(o,name);
 for(let [j,w] of walls.entries())mark(w.g,'Wall.'+String(j).padStart(2,'0'));
 for(let [i,s] of insideRoutes.entries()){
  let l=i?'Right':'Left';mark(s.cabin,'Reader.'+l);mark(s.roof,'Reader.'+l+'.Roof');mark(s.glass,'Reader.'+l+'.Glass');
  for(let [k,n] of s.guards.entries())n.foes.forEach((item,j)=>mark(item,'Initial.Guard.'+l+'.'+k+'.'+j))
 }
 for(let a of chain){
  mark(a.g,'Route.'+a.id);mark(a.hall,'Plant.'+a.id);
  a.belts.forEach((b,j)=>mark(b.o,'Initial.Belt.'+a.id+'.'+j));
  a.docks.forEach((b,j)=>mark(b.lift,'Initial.Dock.'+a.id+'.'+j));
  a.rotors.forEach((b,j)=>mark(b.o,'Initial.Rotor.'+a.id+'.'+j));
  a.buffers.forEach((b,j)=>mark(b,'Initial.Buffer.'+a.id+'.'+j));
  for(let n of a.nodes)n.foes.forEach((o,j)=>mark(o,'Initial.Guard.'+a.id+(n.major?'':n.k+1)+'.'+(j+1)));
 }
 shipments.forEach((e,i)=>e.cars.forEach((v,j)=>mark(v.group,'Initial.F'+(i+1)+'.'+j)));
 returnTrains.forEach((v,j)=>mark(v.hook,'Initial.Return.'+j));
 liftDoors.forEach((o,j)=>mark(o,'Initial.LiftDoor.'+j));
 let geometries={},textures={},parts={},ctr=0;
 const raw=v=>Array.from(v.array);
 const mm=new T.Matrix4(),cc=new T.Color();
 function write(o,tag){
  if(!o.isMesh||o===warningFX)return;
  let g=o.geometry,id=g.id,m=o.material;
  if(!g.attributes.position||!g.attributes.normal||!m.color)return;
  if(!geometries[id]){
   let a=g.attributes;
   geometries[id]={position:raw(a.position),normal:raw(a.normal),rgb:a.color?raw(a.color):null,tex:m.map&&a.uv?raw(a.uv):null,tri:g.index?Array.from(g.index.array):null};
  }
  let tex=-1;
  if(m.map&&m.map.image?.toDataURL){tex=m.map.id;if(!textures[tex])textures[tex]=m.map.image.toDataURL('image/png').split(',')[1]}
  let k=[gname,tag,m.isMeshBasicMaterial?'lit':'mat',tex,m.opacity].join('|');
  let sub=parts[k]??=[];
  for(let j=0;j<(o.isInstancedMesh?o.count:1);j++){
   if(o.isInstancedMesh){
    o.getMatrixAt(j,mm);mm.premultiply(o.matrixWorld);
    if(o.instanceColor)o.getColorAt(j,cc);else cc.setHex(0xffffff);cc.multiply(m.color)
   }else{mm.copy(o.matrixWorld);cc.copy(m.color)}
   if(Math.abs(mm.determinant())<1e-12)continue;
   sub.push([id,...cc.toArray(),...mm.elements]);ctr++;
  }
 }
 function descend(o,tag='Infrastructure',root=false){
  if(ignored.has(o)||(!root&&!o.visible))return;
  tag=titles.get(o)||tag;write(o,tag);
  for(let item of o.children)descend(item,tag)
 }
 for(let [id,o] of Object.entries(fieldKit.ports))mark(o,'Link.'+id);
 mark(fieldKit.pot,'Link.C.Crucible');fieldKit.balls.forEach(o=>mark(o,'Pickup.'+o.name));
 mark(fieldKit.wheel,'Link.B.Valve');mark(fieldKit.warning,'Link.D.Lamp');
 fieldKit.locks.forEach((q,i)=>mark(q,'Link.C.Chain'+i));
 for(let child of world.children){
  if(child===roof||walls.some(w=>w.g===child&&!child.visible)){gname='CavernClosure';descend(child,'Shell',true)}
  else {gname='MineV4_Socket';descend(child)}
 }
 return {parts,geometries,textures,ctr}
}
