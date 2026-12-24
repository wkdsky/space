() => {
 const titles=new Map(),ignored=new Set(),gname='ReclaimHub';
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

 const l=ShopUI.loft,{lid,trim,floor,base,deckPlants,ports,gunNodes}=l.parts;
 l.root.updateMatrixWorld(true);
 deckPlants.forEach(({a,lamp},i)=>{titles.set(a.parent,'Trays.Bed'+(i+1));titles.set(a,'Worms.Live'+(i+1));titles.set(lamp,'Lights.Bed'+(i+1))});
 ports.forEach(({b},i)=>titles.set(b.parent,'Hatches.Port'+i));
 gunNodes.forEach(({g},i)=>{titles.set(g.parent,'Gun.Mount'+i);titles.set(g,'Gun.Rotating'+i)});
 for(let [o,tag] of [[lid,'Upper.Roof'],[trim,'Upper.Visor'],[floor,'Upper.Floor'],[base,'Lower.DoorAndStairs']])descend(o,tag,true);
 return {parts,geometries,textures,ctr}
}
