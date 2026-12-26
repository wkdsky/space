() => {
 const xyz=p=>p.toArray(),vecs=ps=>ps.map(xyz),UE=p=>[-p.z*100,p.x*100,p.y*100];
 const out={},roster=['small','medium','heavy'];
 const stage={schema:'noctis.terrain.1',units:'m',frame:'right handed, +Y up, +X east, -Z inward, origin below central junction at reclamation floor level',ue:'[X,Y,Z] cm = 100*[-z,x,y]',seeds:{mine:2375,rock:4069},surfaces:[...surfaces.values()],sockets,terraces,embankments,
 axis:{hub,lift,keyP,crossroads,ports},underground:{bore,steelStore,kitStore},
 routeOrderInternal:routes.map(a=>a.id),flowOrder:chain.map(a=>a.id),
 outpostRadius:8.4,distributionRadius:10.5,gateRadius:12,mainWidth:4.45,
 caveAxes:[-1,1].flatMap(q=>[[[q*95,1,-1],[q*95,1,-18]],[[q*60,-5,80],[q*48,-5,69]]]),
 lighting:{fogColor:'#233846',fogDensity:.00115,exposure:1,sun:xyz(sun.position),fill:xyz(rim.position),power:[1.57,2.54,1.27]},};
 out.terrain=stage;
 out.encounter=ZRules;
 let graph=[],anchors=[],guardRows=[];
 const anchor=(id,kind,p,owner='')=>{if(p)anchors.push({id,kind,owner,xyz:xyz(p),ue_cm:UE(p)})};
 for(let t of stage.surfaces)anchor(t.id,t.kind,t.center);
 const siteId=n=>routes[n.i].id+(n.major?'':(n.k+1));
 function guards(n,id){
  return n.foes.map((o,j)=>{
   let p={id:id+'_enemy_'+(j+1),home:id,body:roster[guardType(n,j)],hp:n.hp[j],xyz:xyz(o.position),slot:n.major&&j>=2?(j-2)%routes[n.i].posts.length+1:null};guardRows.push(p);return p
  })
 }
 const factories=[],logistics=[];
 for(let a of chain){
  let gatePt=a.p.at(-1),stations=a.nodes.map(n=>{
    let id=siteId(n);anchor(id+'_relay','relay',n.heart,a.id);
    for(let [j,o] of (n.plugs||[]).entries())anchor(id+'_lock'+j,'lock',o.getWorldPosition(V()),a.id);
    return {id,title:n.title,center:n.p,chainIndex:n.j,s:n.d,enemy:guards(n,id).map(r=>r.id),count:n.initial,major:n.major,locks:n.seals,signal:n.heart,utility:n.bay,props:n.slots}
  });
  const waypoints=[a.p[0],...a.spans.flatMap(e=>[e.lo,e.hi,e.b])];
  graph.push({id:a.id,name:a.name,idx:a.i,sector:a.level,controlPoints:a.p,distance:a.total,cumulative:a.lens,spanIds:a.spans.map(s=>s.id),walkSurface:waypoints,walkDistance:trail(waypoints).total,waystations:stations,serviceToPatrol:a.branch,distributionToGate:a.tail,reinforcement:a.pipe.p,patrolWell:'P'+(a.i%2+1),branchWalk:a.apron});
  let p=a.p.at(-1),posts=a.posts.map((d,j)=>{
   let coord=aisle(a,d),id=a.id+'_post_'+(j+1);
   anchor(id,'guard',coord,a.id);
   return {id,index:j,aisle:d,xyz:coord,kind:Math.abs(d)>400?'gantry':'floor',approach:Math.abs(d)>400?[aisle(a,spur(a,d).x),offset(p,spur(a,d).x,.1,-14),offset(p,spur(a,d).x,spur(a,d).h+.1,-26),coord]:null}
  });
  anchor(a.id+'_pipe_exit','reinforcement',a.exit,a.id);anchor(a.id+'_loader','outlet',a.outlet,a.id);anchor(a.id+'_receive','inlet',a.inlet,a.id);anchor(a.id+'_drop','drop',a.dropoff,a.id);
  let belts=[...new Set(a.belts.map(b=>b.path))].map((path,j)=>{
   let cars=a.belts.filter(b=>b.path===path),base=cars[0].o.parent;
   return {id:a.id+'_belt_'+(j+1),cargo:cars[0].type,branch:cars[0].branch||null,offsets:cars.map(x=>x.start),path:path.p.map(p=>base.localToWorld(p.clone())),length:path.total}
  });
  factories.push({id:a.id,name:a.name,difficulty:a.grade,color:hex(a.color),plan:a.story,center:a.center,gate:gatePt,walkable:[a.w,a.d],deckCenter:offset(gatePt,0,0,-1-a.d/2),machineryOrigin:a.local.getWorldPosition(V()),stock:a.stock,inlet:a.inlet,outlet:a.outlet,dropoff:a.dropoff,docks:a.docks.map(d=>({type:d.entry?'input':'output',lift:d.lift.getWorldPosition(V())})),belts,
 rotors:a.rotors.map(r=>({p:r.o.getWorldPosition(V()),speed:r.v,axis:r.axis,amplitude:r.range,phase:r.off})),storageTrays:a.buffers.map(r=>r.getWorldPosition(V())),
 posts,aisleLimit:a.limit,aisle:[-a.limit,16-a.w/2,0,a.w/2-16,a.limit].map(x=>aisle(a,x)),patrolGatePoint:offset(p,0,0,-10),reinforcement:a.pipe.p})
 }
 out.routes={schema:'noctis.graph.1',main:graph,patrol:patrol.map(p=>({id:'P'+(p.i+1),well:ports[p.i],loop:patrolPath(p.i).p})),cross:constructNetwork.cross,
 reclaim:chain.flatMap(a=>chain.filter(b=>a!==b).map(b=>({from:a.id,to:b.id,path:spath(a,b).p})))};
 out.factories={schema:'noctis.production.1',sites:factories,rail:shipments.map((e,i)=>({id:'F'+(i+1),src:e.src.id,dest:e.dest.id||e.dest,type:e.kind,tube:e.duct,slots:e.ticks,travelSeconds:e.ticks*cycle,route:e.path.p,length:e.path.total,color:hex(e.color),initial:e.loads.map(z=>z.qty),emptyReturn:returnTrains.find(t=>t.e===e)?.back.p||[]}))};
 const sides=insideRoutes.map((r,i)=>{
  let q=i?'R':'L';anchor(q+'_seat','reader_use',r.seat,q);anchor(q+'_reader','reader',r.reader.getWorldPosition(V()),q);
  return {id:q,room:r.roomPt,angle:r.ang,computer:r.display.getWorldPosition(V()),reader:r.reader.getWorldPosition(V()),seat:r.seat,accessFromLift:getFoot(i),toKey:r.key,toComputer:r.bridge,oldRoad:r.old,cable:r.cord.points,samples:r.cord.getPoints(48),guards:r.guards.map((n,k)=>guards(n,q+(k?'_BACK':'_CTRL')).map(o=>o.id))}
 });
 out.access={schema:'noctis.access.1',spots:accessNode,sides,links:[['lift','left'],['lift','right'],['left','key'],['right','key'],['left','pc0'],['right','pc1']],condition:'key && ok[0] && ok[1]',returnCondition:"ready() && at==='lift' && !journey",onHandoff:'noctis:lift-ready',requireFactories:0};
 out.enemies={schema:'noctis.enemies.1',spawns:guardRows};out.anchors=anchors;
 out.balance={schema:'noctis.balance.1',materials:ico,initial:inventory,models:models.map((m,i)=>({...m,c:hex(m.c),levels:[0,1,2].map(k=>specs(i,false,[k,k,k]))})),branches:btns,
  dispatch:{capacity:12,berthOrigin:[-4.65,.18,95.1],grid:[4,3],pitch:[3.1,2.93],laneOffsets:[-.81,0,.81],maxTier:2,techPrice:[[2,0,0,0],[3,0,0,0]],installBaseSec:12,additionalSec:4,repairSec:6,defendHealPerSec:1.25,alarmDistance:43,patrolSpeed:.89},
  combat:{initialHp:[14,42,104],indexScale:.017,incomingFlat:1.6,perEngaged:.85,groupRadius:12,intercept:7.6,dropBasic:[1,2,3],eliteSecondary:{A:'轴',B:'板',C:'板',D:'轴'},lockHp:18,locks:2,relayWorkSeconds:4},
  economy:{cycle,defaultSplit:2,splitRange:[0,4],smeltYield:4,stockCaps:[null,8,7,26],enemyReserve:enemyGoods,enemyStorageCap:10,enemyUseEach:1,initialStock:chain.map(a=>a.stock),missedAlarm:2,conveyorSpeed:2.2},
  waves:{patrol:{start:patrol.map(x=>x.next),afterDefeat:35,speed:4.4,life:38,damage:2.3},deep:{delay:24,repeat:65,tubeSpeed:13,groundSpeed:4.2,hpWithKits:84,hpBare:58,steelBonus:18,kitCost:2,steelCost:2},reclaim:{repeat:82,noSourceRetry:5,speed:6.1,life:100,hold:12,reboot:9,order:chain.map(a=>[a.id,[...new Set([a.next,a.prev,...chain])].filter(t=>t!==a).map(t=>t.id)])},arrivalDelay:1.25,otherSquadDamage:5.2},
  timing:{maxStep:.09,frameClamp:.35,previewWalk:15,enterComputer:8}};
 return JSON.parse(JSON.stringify(out,(k,v)=>v&&v.isVector3?v.toArray():v))
}
