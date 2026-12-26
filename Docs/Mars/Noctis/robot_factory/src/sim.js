const models=[
{name:'轻型',short:'轻型机',drive:'四轮驱动',c:0xeeb14d,price:[24,2],v:[6,9],d:[5,9],h:[40,64],cap:[2,4],mine:[.55,1],note:'速度快，适合改派补防。'},
{name:'中型',short:'中型机',drive:'六足短步',c:0x65bbcf,price:[48,4],v:[3.9,5.4],d:[12,20],h:[96,150],cap:[5,9],mine:[1.3,2.3],note:'攻守均衡，适合守厂与反击。'},
{name:'重型',short:'重型机',drive:'八足重载',c:0xf18451,price:[84,7],v:[2.3,3.2],d:[25,39],h:[192,300],cap:[11,18],mine:[2.8,4.8],note:'破阵与载重最强，跨线改派较慢。'}];
function model(t,enemy=false){
let root=group(nullObj),body=group(root),legs=[],wheels=[],m=models[t],c=enemy?0xc84736:m.c,signal=enemy?0xff6135:mint;
let top=t===0?.65:t===1?.99:1.27,w=t===2?1.8:1.3,d=t===2?2.6:1.7;
box(body,coal,0,top,0,w,.52,d);box(body,c,0,top+.22,0,w*1.06,.38,d*.93);
box(body,enemy?iron:white,0,top+.47,.35,w*.92,.49,d*.52);
box(body,iron,0,top+.51,.37+d*.27,w*.88,.39,.1);
for(let q of [-1,1]){
 box(body,signal,q*w*.195,top+.51,.43+d*.27,w*.18,.135,.035,0,true);
 box(body,steel,q*w*.46,top+.21,-d*.38,.18,.36,d*.42);
 box(body,c,q*w*.39,top+.25,d*.48,.22,.31,.25);
}
box(body,coal,0,top+.41,-.56,w*.78,.25,d*.42);
box(body,iron,0,top+.81,.24,w*.7,.13,.59);
box(body,c,0,top+.93,.24,w*.65,.17,.57);
cyl(body,signal,0,top+1.075,.24,.13,.11,8,0,true);
if(t===0){
 for(let q of [-1,1])for(let f of [-1,1]){
 let hub=group(root,q*.73,.39,f*.58);
 cyl(hub,coal,0,0,0,.405,.36,12,[0,0,pi/2]);
 cyl(hub,slate,q*.2,0,0,.28,.08,8,[0,0,pi/2]);cyl(hub,c,q*.245,0,0,.17,.03,6,[0,0,pi/2]);
 box(hub,white,q*.269,.065,0,.018,.13,.045);wheels.push(hub)
 }
}else{
 let thick=t===2?.34:.18, pairs=t+2;
 for(let side of [-1,1])for(let j=0;j<pairs;j++){
 let f=(j/(pairs-1)-.5),joint=group(root,side*w*.48,top,f*d*.82);
 let end=V(side*(t===2?.66:.56),.13,f*.7);
 beam(joint,c,V(),end,thick,thick*1.21);
 cyl(joint,iron,end.x,end.y,end.z,thick*.7,thick*1.15,8,[pi/2,0,0]);
 let lower=group(joint,...end.toArray());
 beam(lower,slate,V(),V(.14*side,-top-.02,0),thick*.79,thick);
 box(lower,coal,.14*side,-top-.05,0,thick*1.45,.17,thick*1.45);
 box(lower,c,.06*side,-top*.5,0,thick*1.04,.3,thick*1.04);
 legs.push({joint,lower,side,phase:pi*(j+(side===1?1:0))});
 }
}
if(t===2){for(let q of [-1,1]){box(body,slate,q*.77,top+.65,-.68,.39,.69,1.2);box(body,c,q*.77,top+1,-.68,.42,.13,1.2);for(let i=0;i<3;i++)box(body,iron,q*.99,top+.7,-.93+i*.28,.06,.36,.1)}}
let cargo=group(body,0,top+.78,-d*.29);freight(cargo,0,-.26,0,.6,0xbb7c46);cargo.visible=false;
// Fixed hardpoints are determined by the same item list used by the assembly table.
if(!enemy){
 const loadout=Flow.recipes['LMT'[t]].inputs.slice(3);
 loadout.forEach((k,i)=>{
  let x=t?(i?1:-1)*(w*.5+.027):0,y=top+(t?.77:1.23),z=t?.28:.06;
  let accent=k==='E'?0xff6572:k==='Z'?0x5cecff:0xffbb57;
  box(body,iron,x*.81,y-.2,z,.39,.22,.53);
  box(body,coal,x,y,z,.36,.28,.63);
  box(body,c,x,y+.16,z-.05,.29,.08,.36);
  if(k==='J'){
   for(let s of [-1,1])cyl(body,steel,x+.078*s,y,z+.55,.051,.76,8,[pi/2,0,0]);
   box(body,accent,x,y,z+.82,.28,.17,.07)
  }else if(k==='Z'){
   box(body,steel,x,y,z+.5,.25,.19,.63);
   box(body,accent,x,y+.107,z+.5,.085,.032,.63,0,true);
   box(body,accent,x,y,z+.83,.16,.12,.045,0,true)
  }else{
   cyl(body,steel,x,y,z+.57,.137,1.04,8,[pi/2,0,0]);
   for(let l=0;l<4;l++)cyl(body,accent,x,y,z+.35+.17*l,.18,.056,8,[pi/2,0,0],true)
  }
 })
}

let sensor=group(body,0,top,.74);box(sensor,iron,0,0,.23,.41,.42,.56);cyl(sensor,steel,0,0,.67,.23,.6,6,[pi/2,0,0],false,.15);
root.userData={body,legs,wheels,cargo,sensor,t};root.scale.setScalar(t===0?.78:t===1?.83:.95);root.removeFromParent();return root
}
let nullObj=new T.Group();
function gait(o,tm,running,dig=false){
let {body,legs,wheels,cargo,sensor,t}=o.userData;
body.position.y=Math.sin(tm*7)*.013+(running&&t?.045*Math.sin(tm*12):0);sensor.rotation.x=dig?.8+Math.sin(tm*28)*.13:0;
if(running)wheels.forEach(v=>v.rotation.x=tm*10);
for(let leg of legs){let a=tm*(t===1?8:5.3)+leg.phase;
leg.joint.rotation.y=running?Math.cos(a)*.31*leg.side:0;
leg.joint.rotation.z=running?leg.side*.29*Math.max(0,Math.sin(a)):0;leg.lower.rotation.z=-leg.joint.rotation.z}
}
let patterns=models.map((m,i)=>model(i)),bad=[model(0,true),model(1,true),model(2,true)];flush();
function copyBot(proto){let saved=proto.userData;proto.userData={};let o=proto.clone();proto.userData=saved;let map=new Map();function match(a,b){map.set(a,b);a.children.forEach((q,i)=>match(q,b.children[i]))}match(proto,o);let u=proto.userData;
o.userData={body:map.get(u.body),sensor:map.get(u.sensor),wheels:u.wheels.map(w=>map.get(w)),legs:u.legs.map(l=>({...l,joint:map.get(l.joint),lower:map.get(l.lower)})),cargo:map.get(u.cargo),t:u.t};return o}
function bakeBot(proto){
 let g=new T.Group(),m4=new T.Matrix4(),point=V(),normal=V(),normMatrix=new T.Matrix3(),col=new T.Color();proto.updateMatrixWorld(true);
 for(let flag of [false,true]){
 let ps=[],ns=[],cs=[];
 proto.traverseVisible(ch=>{
 if(!ch.isInstancedMesh||(ch.material===flat)!==flag)return;
 let geo=ch.geometry,idx=geo.index;
 for(let i=0;i<ch.count;i++){
 ch.getMatrixAt(i,m4);m4.premultiply(ch.matrixWorld);normMatrix.getNormalMatrix(m4);ch.getColorAt(i,col);
 for(let j=0;j<(idx?idx.count:geo.attributes.position.count);j++){
 let k=idx?idx.getX(j):j;point.fromBufferAttribute(geo.attributes.position,k).applyMatrix4(m4);normal.fromBufferAttribute(geo.attributes.normal,k).applyMatrix3(normMatrix).normalize();
 ps.push(point.x,point.y,point.z);ns.push(normal.x,normal.y,normal.z);cs.push(col.r,col.g,col.b)
 }
 }
 });
 let geo=new T.BufferGeometry();geo.setAttribute('position',new T.Float32BufferAttribute(ps,3));geo.setAttribute('normal',new T.Float32BufferAttribute(ns,3));geo.setAttribute('color',new T.Float32BufferAttribute(cs,3));
 let mesh=new T.Mesh(geo,flag?new T.MeshBasicMaterial({vertexColors:true}):new T.MeshStandardMaterial({vertexColors:true,roughness:.94}));mesh.receiveShadow=!flag;g.add(mesh)
 }
 return g
}
const enemies=bad.map(bakeBot);
const ico=['零件','物料','',''],btns=['驱动','装甲与战力','采运'],sum=a=>a.reduce((a,b)=>a+b,0),none=()=>[0,0,0,0];
let inventory,team=[],stageDone=false,speed=1,paused=false,clock=0,cameraMode='orbit',focus=-1,detail=null,selectedModel=0,job='战斗',solo=false,shots=[],following=null,scout=null,levels,qty=0;
let lineShapes=[];
for(let a of routes){
 let h=group(a.g);a.overlay=h;h.visible=false;
 for(let j=1;j<a.p.length;j++){
 let v=a.p[j-1],b=a.p[j],len=v.distanceTo(b),r=b.clone().sub(v).normalize(),q=V(r.z,0,-r.x).normalize();
 let pts=[a.lens[j-1],a.lens[j-1]+a.spans[j-1].start/Math.hypot(r.x,r.z),a.lens[j-1]+a.spans[j-1].end/Math.hypot(r.x,r.z),a.lens[j]];
 for(let i=0;i<3;i++)beam(h,a.color,surf(a,pts[i]).addScaledVector(Y,.28),surf(a,pts[i+1]).addScaledVector(Y,.28),.34,.18,true);
 for(let t=2;t<len;t+=4.1){let u=surf(a,t+a.lens[j-1]).addScaledVector(Y,.38);for(let k of [-1,1])beam(h,a.color,u,u.clone().addScaledVector(r,-1.1).addScaledVector(q,k*.82),.28,.19,true)}
 }
 a.dot=single(h,new T.SphereGeometry(.46,8,6),0xffffff,0,.5,0,1,1,1,true);
 for(let n of a.nodes){
 let pos=[[-1.6,1.33],[1.62,.7],[-1.2,-1.66],[1.35,-1.61],[-3.4,-.6],[3.6,1.95],[.22,3.6],[3.8,-1.67],[-3.73,2.84],[0,-4.64],[0,0],[0,0]].slice(0,n.initial);
 n.foes=pos.map(([x,z],j)=>{let m=enemies[guardType(n,j)].clone();a.g.add(m);if(n.major&&j>=2){
 let d=a.posts[(j-2)%a.posts.length];m.position.copy(aisle(a,d));m.position.y+=.23;
 if(j-2>=a.posts.length)m.position.z+=2.55
 }else m.position.copy(n.p).add(V(x,.07,z));m.rotation.y=.23*x;return m});
 n.drop=single(a.g,new T.OctahedronGeometry(.54),0xffc86d,n.p.x,n.p.y+.84,n.p.z+1,1,1,1,true);
 n.ring=new T.Mesh(new T.RingGeometry(n.major?8.55:5.2,n.major?8.81:5.43,40),new T.MeshBasicMaterial({color:a.color,side:T.DoubleSide}));n.ring.rotation.x=-pi/2;n.ring.position.copy(n.p).y+=.104;h.add(n.ring)
 }
}
for(let side of insideRoutes)for(let n of side.guards){
 for(let j=0;j<n.initial;j++){
 let o=enemies[guardType(n,j)].clone();player.add(o);n.foes.push(o);
 o.position.copy(offset(n.p,(side.i?1:-1)*((j%3)-1)*3,.09,Math.floor(j/3)*2.6-3.4));
 }
}
flush();

function guardType(n,j){return j===9&&n.i===0?2:j===3||j===5||j===6||j===7?1:0}
function guardName(n){
 let counts=[0,0,0];for(let j=0;j<n.initial;j++)counts[guardType(n,j)]++;
 return counts.map((u,k)=>u?u+['小','中','重'][k]:'').filter(Boolean).join(' + ')
}
const gate=a=>a.nodes[5],occupied=a=>gate(a).taken,active=a=>!stageDone&&!occupied(a)&&a.boot<=0;
const feed=[],patrol=[{i:0},{i:1}],reverse=p=>p.slice().reverse();
let squads=[],serial=0,watched=null,layer='mine',demoLine=-1,logShown=false,watchHook=null;
const cycle=5;
let split=2,cycleT=0,network=false,turns=0,goodsOut,enemyGoods,junctionSide=0,watchLine=null,smeltShare=2;
const totalHeld=()=>chain.filter(occupied).length;
const canRun=a=>network||active(a);
const stateOf=a=>a.boot?'复位':!canRun(a)?'截停':!a.running?(a===D&&network&&!split?'待机':a===A||a.stock?'仓满':'待料'):network?'我方':'生产';
function news(s){feed.unshift([Math.floor(clock),s]);if(feed.length>24)feed.pop()}
function resetAI(){
 squads.forEach(s=>disposeSquad(s));squads=[];feed.length=0;watched=watchHook=watchLine=null;demoLine=-1;serial=0;
 patrol.forEach(p=>{p.next=p.i?8:4.2;p.round=0});
 cycleT=0;split=smeltShare=2;network=false;turns=0;goodsOut=[0,0];enemyGoods=[0,6];
 for(let [i,a] of chain.entries()){
 Object.assign(a,{time:0,empty:0,alarm:false,received:0,boot:0,sendAt:Infinity,deepAt:Infinity,launch:-1,round:0,stock:[0,2,2,4][i],running:true,units:0,starved:false,
 next:chain[i+1]||C,prev:chain[i-1]||D,teamStock:0,cut:false,pass:true,lastLot:2});
 }
 shipments.forEach((e,j)=>{e.loads=Array.from({length:e.ticks},()=>({qty:[1,1,2,2,2][j],ours:false}));e.missed=0;e.total=0;e.last=[1,1,2,2,2][j];e.lastOK=true})
}
function ownership(){
 let now=stageDone||totalHeld()===4;
 if(now===network)return;
 network=now;
 if(now){
  news('四厂联产，分流闸已转交复垦中控');
  for(let a of chain){a.alarm=false;a.boot=0;a.empty=0;a.sendAt=Infinity}
 }else{
  news('联产中断，保留仓储与在途货物');
  for(let a of chain)if(occupied(a)){a.alarm=false;a.empty=0;a.sendAt=Infinity}
 }
}
function ship(e,qty){
 let dest=e.dest;
 if(qty>0&&!e.duct){
  let cap=dest===D?26:dest===B?8:7;
  qty=Math.min(qty,Math.max(0,cap-dest.stock-e.loads.reduce((k,x)=>k+x.qty,0)));
 }
 e.loads.unshift({qty,ours:network});return qty
}
function deliver(e){
 let cargo=e.loads.pop(),q=cargo.qty,a=e.src,b=e.dest;
 e.last=q;e.total+=q;
 if(q){
  a.received+=q;
  if(e.duct){
   let side=a===C?0:1;
   (cargo.ours?goodsOut:enemyGoods)[side]+=q;
  }else b.stock+=q
 }
 if(!e.duct)b.pass=q>0
}
function monitor(a){
 let m=a===C?shipments[3].last+shipments[2].last:shipments[a===A?0:a===B?1:4].last;
 let dest=a===A?'B 站':a===B?'C 厂':a===C?'分流接收端':'井底机件库';
 if(m){
  if(a.alarm)news(dest+' 收到 '+a.id+' 的来货，解除断供警报');
  a.alarm=false;a.empty=0;return
 }
 if(network||(!occupied(a)&&!a.boot&&!a.alarm)){a.empty=0;return}
 a.empty++;
 if(a.empty===1)news(dest+' 检出 '+a.id+' 首次缺货');
 if(a.empty>=2&&!a.alarm){a.alarm=true;news(dest+' 连续两批缺货，发出警报');if(occupied(a))a.sendAt=clock}
}
function cycleStep(){
 turns++;
 if(!stageDone)enemyGoods=enemyGoods.map(q=>Math.max(0,q-1));
 shipments.forEach(deliver);
 enemyGoods=enemyGoods.map(q=>Math.min(q,10));chain.forEach(monitor);
 // Determine each machine's output from real arrivals and the material buffer.
 let raw=canRun(A)?1:0,mix=canRun(B)&&B.stock>0?1:0,steel=canRun(C)&&C.stock>0?4:0;
 let kit=canRun(D)?Math.min(4,D.stock):0;
 D.stock-=kit;
 let part=steel&&canRun(D)?(network?split:2):0;
 part=ship(shipments[2],part);
 smeltShare=part;ship(shipments[3],steel-part);ship(shipments[4],kit);
 if(steel)C.stock--;
 mix=ship(shipments[1],mix);if(mix)B.stock--;
 raw=ship(shipments[0],raw);
 for(let [a,out] of [[A,raw],[B,mix],[C,steel],[D,kit]]){
 let starved=canRun(a)&&!out;
 if(starved!==a.starved&&canRun(a))news(a.id+' '+(starved?(a===D&&network&&!split?'转入待机':a.stock||a===A?'下游暂存区满，暂停送料':'缓冲仓用尽，等待来料'):'恢复生产'));
 a.starved=starved;a.running=!!out;a.units+=out;a.lastLot=out;
 }
}
function cargoStep(dt){
 ownership();
 for(let a of chain){
 if(a.boot>0){a.boot=Math.max(0,a.boot-dt);if(!a.boot)news(a.id+' 厂重装完成，等待下一批生产')}
 if(!canRun(a))a.running=false;
 if(a.running)a.time+=dt
 }
 cycleT+=dt;
 if(cycleT>=cycle){cycleT-=cycle;cycleStep()}
}
function runRail(t){
 for(let {hook,back,e,at} of returnTrains){
  let [point,d]=locate(back,back.total*(1-((clock/(cycle*e.ticks)+at)%1)));
  hook.position.copy(point);hook.rotation.y=Math.atan2(d.x,d.z)
 }
 for(let {e,icons,dots} of cargoMeters){
  let cnt=0;
  for(let car of e.cars)if(car.qty){
   let v=car.group.position;
   dots[cnt++]=v.x;dots[cnt++]=v.y+(e.duct?1.82:2.8);dots[cnt++]=v.z
  }
  icons.geometry.setDrawRange(0,cnt/3);icons.geometry.attributes.position.needsUpdate=true;
  icons.visible=!watchHook&&dist>165&&(layer==='cargo'||layer==='mine'||layer==='deep');
  icons.material.size=layer==='cargo'?10:8;
 }
}

function animatePlant(){
 for(let slot of patrol){
  let lift=launchPads[slot.i];lift.visible=!stageDone&&isFinite(slot.next)&&slot.next-clock<4;
  if(lift.visible)lift.position.copy(offset(ports[slot.i],0,-58*clamp((slot.next-clock)/4,0,1),0));
 }
 let t=cycleT/cycle;
 for(let e of shipments)for(let [i,car] of e.cars.entries()){
 let cell=e.loads[i],o=car.group,at=(i+t)/e.ticks;
 let [p,v]=locate(e.path,at*e.path.total);o.position.copy(p);
 let arc=at*e.path.total, reach=e.duct?3.6:2.4;
 let ahead=locate(e.path,arc+reach)[0],behind=locate(e.path,arc-reach)[0];
 let tangent=ahead.sub(behind).normalize();
 if(e.duct)o.quaternion.setFromUnitVectors(Z,tangent);else o.rotation.y=Math.atan2(tangent.x,tangent.z);
 if(!e.duct){
  if(Math.hypot(tangent.x,tangent.z)<.01)o.rotation.y=e.kind==='steel'?pi/2:0;
  car.signal.material.color.setHex(cell.qty?e.color:0x48556b);
 }
 o.visible=!e.duct||!!cell.qty;car.load.visible=!!cell.qty;
 car.qty=cell.qty;
 if(car.load.setCount)car.load.setCount(cell.qty,!e.duct);
 }
 runRail(t);
 if(watchLine){let segment=watchLine.e;watchLine.k+=turns-watchLine.last;watchLine.last=turns;
 if(watchLine.k>=segment.ticks){
  let options=segment.cars.filter(x=>x.qty);let c=options[0]||segment.cars[0];watchLine.k=c.index
 }
 watchHook=segment.cars[watchLine.k]}
 for(let a of chain){
 let on=canRun(a)&&a.running;
 for(let b of a.belts){
 b.o.visible=on&&(!b.branch||(b.branch==='kits'?smeltShare>0:smeltShare<4));
 if(!b.o.visible)continue;
 if(b.o.setCount)b.o.setCount(a===D?Math.max(1,Math.min(4,a.lastLot)):b.branch==='kits'?smeltShare:4-smeltShare);
 let [p,v]=locate(b.path,(a.time*2.2/b.path.total+b.start)%1*b.path.total);
 b.o.position.copy(p).y+=b.type==='steel'?.99:b.type==='kits'?1:1.39;
 b.o.rotation.y=Math.atan2(v.x,v.z)}
 for(let j of a.rotors)j.o.rotation[j.axis]=j.range?Math.sin(a.time*j.v+j.off)*j.range:a.time*j.v;
 if(a===C)a.diverter.rotation.y=on&&t<smeltShare/4?pi/2:0;
 a.buffers.forEach((o,i)=>o.visible=i<(a===D?Math.ceil(a.stock/2):a.stock));
 for(let d of a.docks){
 let v=d.entry?t:1-t;let moving=d.entry?a.pass:on&&(a!==C||smeltShare>0);
 d.lift.position.y=moving?1.57+9.45*Math.max(0,1-v*1.71):1.57;
 if(d.load.setCount)d.load.setCount(d.entry?shipments[2].last:smeltShare);
 d.load.visible=moving&&v<.63
 }
 a.lights.material.color.setHex(on?(network?mint:a.color):a.boot||a.starved?hot:red);
 a.pod.visible=a.launch>=0;
 if(a.pod.visible){let [p,v]=locate(a.pipe,clamp((clock-a.launch)*13,0,a.pipe.total));a.pod.position.copy(p);a.pod.quaternion.setFromUnitVectors(Y,v)}
 }
}

function spath(from,a){
 let side=from.i%2,other=a.i%2,mid=side===other?[]:side===0?constructNetwork.cross:reverse(constructNetwork.cross);
 return trail([...reverse(from.tail),...from.branch,...mid,...reverse(a.branch),...a.tail])
}
function patrolPath(i){
 let p=[ports[i]];
 for(let j of [i,i+2]){
 let a=routes[j],u=reverse(a.branch),n=a.nodes[2],legs=a.tail.slice(0,a.tail.indexOf(a.nodes[3].p)+1);
 p.push(...u,...legs,...reverse(legs),...a.branch)}
 return trail(p)
}
function dispatch(type,to,from=null,slot=null){
 let path=slot?patrolPath(slot.i):from?spath(from,to):trail([to.exit,...to.tail]);
 let name=slot?'巡逻 P'+(slot.i+1):from?'夺回 '+from.id+'→'+to.id:'井援 '+to.id+'3';
 let s={type,to,from,slot,name,path,id:++serial,hold:0,life:type==='巡逻'?38:type==='井援'?84:100,s:0,v:slot?4.4:from?6.1:4.2,locked:false,obj:group(),pos:path.p[0].clone(),dead:false};
 if(!slot&&type==='井援'){
 if(enemyGoods[1]>=2)enemyGoods[1]-=2;
 else s.life=58
 if(enemyGoods[0]>=2){enemyGoods[0]-=2;s.life+=18;s.armour=true}
}
updateBattle(s,to);s.visibleAt=clock;s.max=s.life;s.parts=[];
 for(let i=0;i<(slot?2:s.heavy?5:3);i++){let o=enemies[i===0&&!slot?s.heavy?2:1:0].clone();s.parts.push(o);s.obj.add(o)}
 s.tag=document.createElement('button');s.tag.className='tracker bogey';s.tag.onclick=()=>watchEnemy(s.id);$('marks').appendChild(s.tag);
 s.tag.style.color=slot?'#ffd786':from?'#ff9162':'#ff8fba';
 squads.push(s);if(!slot||slot.round++)news(name+(slot?' 从笼梯侧井重新出动':from?' 沿邻厂主路出发':' 已抵达分拨台'));
 return s
}
function disposeSquad(s){s.tag.remove();s.obj.removeFromParent();if(watched===s){watched=null;syncStatus()}}
function killSquad(s,credit=true){
 if(s.dead)return;s.dead=true;disposeSquad(s);
 if(s.slot)s.slot.next=clock+35;
 if(!credit)return;
 let nearby=routes.flatMap(a=>a.nodes).sort((a,b)=>a.p.distanceToSquared(s.pos)-b.p.distanceToSquared(s.pos))[0];
 if(salvageStrike(s)){news(s.name+' 已拦截，驻军回收零件');return}nearby.loot[0]+=s.slot?2:s.heavy?4:3;
 news(s.name+' 被拦截，掉件留在 '+routes[nearby.i].id+(nearby.k+1)+(s.slot?'，35 秒后补巡':''))
}
function manualKill(id){let s=squads.find(s=>s.id===id);if(!s||s.dead)return;killSquad(s);say(s.name+' 已被玩家拦截');updateInfo()}
function reclaim(a){
 let n=gate(a);n.taken=false;n.claim=0;n.seals=36;spawn(n,n.initial);a.boot=9;ownership();a.deepAt=a.sendAt=Infinity;a.launch=-1;
 for(let t of squads)if(t.to===a&&!t.dead){
 if(t.s>=t.path.total-4){killSquad(t,false);continue}
 let returnPath=trail([t.pos,...reverse(t.path.p.filter((p,j)=>t.path.lens[j]<t.s-.03))]);
 if(!returnPath.total){killSquad(t,false);continue}
 t.retreat=true;t.to=null;t.name='撤回 '+(t.from?t.from.id:a.id+'3');t.s=0;t.path=returnPath;t.hold=0
 }
 news(a.id+' 厂失守，敌方装回双锁，9 秒后复产');say(a.name+' 被夺回 · 产线准备复位');refresh()
}
function moveEnemies(dt){
 if(stageDone)return;
 for(let p of patrol)if(clock>=p.next&&!squads.some(s=>s.slot===p&&!s.dead)){dispatch('巡逻',null,null,p);p.next=Infinity}
 for(let a of routes)if(occupied(a)){
 if(a.launch<0&&clock>=a.deepAt){a.launch=clock;if(totalHeld()>=2&&shop.deep[a.i]%3===2){Forge.msg(shop,a.id+' 线下一批破甲 · 轻机近防');news(a.id+' 线破甲预报 · 派轻机掩护')}a.deepAt=clock+RULE4.front.interval[Math.max(0,totalHeld()-1)];news('井底 → '+a.id+'3　密封运兵舱发射')}
 if(a.launch>=0&&clock-a.launch>=a.pipe.total/13){dispatch('井援',a);a.launch=-1}
 if(a.alarm&&clock>=a.sendAt){
 let picker=[...new Set([a.next,a.prev,...chain])].filter(x=>x!==a).filter(x=>active(x)&&!squads.some(s=>!s.dead&&s.from===x));
 if(picker.length){dispatch('夺回',a,picker[a.round++%picker.length]);a.sendAt=clock+82}
 else a.sendAt=clock+5
 }}
 for(let s of squads){
 if(s.dead)continue;
 if((s.slot||!s.from)&&clock-s.visibleAt<1.25)continue;
 s.locked=team.some(u=>u.health>0&&!u.returning&&u.obj.position.distanceTo(s.pos)<7.6);
 if(!s.locked)s.s=Math.min(s.path.total,s.s+dt*s.v);
 if(s.slot&&s.s>=s.path.total)s.s=0;
 s.pos=locate(s.path,s.s)[0];
 if(s.retreat&&s.s>=s.path.total){killSquad(s,false);continue}
 if(!s.slot&&s.s>=s.path.total){
 if(!s.locked){if(!s.hold)news(s.name+' 开始重装，需守住 12 秒');s.hold+=dt;if(s.hold>=12)reclaim(s.to)}
 else s.hold=0
 }}
 squads=squads.filter(s=>!s.dead)
}
const warningFX=new T.InstancedMesh(new T.OctahedronGeometry(1),flat,600);
warningFX.frustumCulled=false;world.add(warningFX);
function showEnemies(){
 let count=0;warningFX.visible=layer==='mine'&&logShown&&!solo&&markMode!==0&&dist>75;
 for(let s of squads){
 if(s.dead)continue;
 s.obj.visible=layer!=='deep'&&(!solo||s.to?.i===focus||s.from?.i===focus);
 if(warningFX.visible&&!s.retreat&&!s.slot){
 let color=new T.Color(s.from?0xff612a:0xff70c4),step=5.1;
 for(let d=s.s+clock*6%step;d<s.path.total&&count<600;d+=step){
 let v=locate(s.path,d)[0];dum.position.copy(v).y+=.93;dum.scale.set(.77,.87,.77);dum.rotation.set(0,0,0);dum.updateMatrix();warningFX.setMatrixAt(count,dum.matrix);warningFX.setColorAt(count++,color)
 }}
 for(let [i,o] of s.parts.entries()){let [p,v]=locate(s.path,Math.max(0,s.s-i*2.38),i%2?-.69:.69);o.position.copy(p);o.position.y+=.12-(s.slot||!s.from?clamp(1.25-(clock-s.visibleAt)+i*.19,0,1.25)*2.1:0);o.rotation.y=Math.atan2(v.x,v.z);o.visible=s.life/s.max>i/s.parts.length}
 }
 warningFX.count=count;if(count){warningFX.instanceMatrix.needsUpdate=true;warningFX.instanceColor.needsUpdate=true}
}
function fightMobile(u,st,dt){
 let candidates=squads.filter(s=>!s.dead&&clock-s.visibleAt>1.25&&s.pos.distanceTo(u.obj.position)<7.6);
 let s=candidates.sort((a,b)=>a.pos.distanceTo(u.obj.position)-b.pos.distanceTo(u.obj.position))[0];
 if(!s)return false;

 if(!s.slot&&!s.engaged){news('#'+u.id+' 在 '+u.a.id+' 线迎击'+s.name);s.engaged=true}
 u.action='拦截'+s.name;link(u,offset(s.pos,0,1,0),hot);
 let helpers=team.filter(b=>b.health>0&&!b.returning&&b.obj.position.distanceTo(s.pos)<7.6);
 let screen=helpers.some(b=>b.t===0),charge=s.heavy&&u.t===2&&!screen?1.55:1;
 if(s.heavy&&!s.fired){
  s.fired=true;
  let target=helpers.filter(b=>b.t===2).sort((a,b)=>b.health-a.health||a.id-b.id)[0];
  if(screen)news(s.name+' · 轻机干扰破甲弹');
  else if(target){fieldDamage(target,RULE4.front.breaker,1);news(s.name+' · 命中重机 #'+target.id+'，−96 耐久');if(target===u&&!u.health)return true}
 }
 s.life-=dt*st.d*(u.t===1?1.35:1);
 fieldDamage(u,(s.slot?2.3:RULE4.front.gun[Math.max(0,totalHeld()-1)]*(s.heavy?1.25:1)*charge)*(screen?.77:1)/Math.pow(Math.max(1,helpers.length),.26),dt);
 if(u.health<=0&&!u.sync)u.returning=true;
 if(s.life<=0)killSquad(s);return true
}
function plantLoss(a){
 a.boot=0;a.deepAt=clock+RULE4.front.first;a.round=0;a.sendAt=a.alarm?clock:Infinity;
 a.running=false;news(a.id+' 主厂已接管，在途货物继续送达');ownership();
 for(let u of team)if(u.a===a&&!u.returning)u.action='进入厂区';
 say(a.name+' 已接管，编队就地驻防。');refresh()
}

function spawn(n,size){n.hp=n.foes.map((_,j)=>j<size?Math.ceil([14,42,104][guardType(n,j)]*(1+n.k*.017)):0);n.wave=true;n.cool=0}
const chosen=new Set(),hubID=-1;
let pass,delivered,runMode='normal';
function initRun(){
 zSave=newMineFlags();
 team.forEach(u=>{u.tag.remove();u.portrait?.remove();u.obj.removeFromParent();u.beam.removeFromParent()});
 team=[];inventory=[RULE4.initial.parts,RULE4.initial.money,0,0];resetShop();levels=models.map(()=>[0,0,0]);stageDone=false;qty=0;delivered=[0,0,0,0];focus=-1;clock=0;following=null;scout=null;paused=false;speed=1;selectedModel=0;solo=false;detail=null;
 chosen.clear();pass={at:'lift',key:false,ok:[false,false],journey:null,via:null};
 for(let a of routes)for(let n of a.nodes){
  spawn(n,n.initial);n.taken=false;n.loot=none();n.seals=n.major?36:0;n.claim=0;n.next=0;n.wave=false;n.dry=false
 }
 for(let side of insideRoutes)for(let n of side.guards){spawn(n,n.initial);n.loot=none();n.taken=false}
 resetAI()
}
initRun();
function specs(i,max=false,actual=null){
 let m=models[i],l=actual||(max?[2,2,2]:levels[i]),f=(s,k)=>lerp(m[s][0],m[s][1],l[k]/2);
 return {v:f('v',0),d:f('d',1),h:f('h',1),cap:Math.ceil(f('cap',2)),mine:f('mine',2)}
}
const stats=u=>{let d=specs(u.t,false,u.skills);return d},postCount=a=>team.filter(u=>u.a===a&&u.guard&&!u.returning&&u.health>0).length;
function pay(p){if(p.some((n,i)=>inventory[i]<n))return false;p.forEach((n,i)=>inventory[i]-=n);return true}
function coststr(p){return p.map((n,i)=>n?n+' '+ico[i]:'').filter(Boolean).join(' · ')}
function makeBot(t,free=false){
 if(team.length>=Flow.MAX){say('最多同时运行 36 台。');return null}
 if(!free)return null
 let o=copyBot(patterns[t]);o.visible=true;world.add(o);
 let beamFX=single(world,cube,mint,0,0,0,.07,.07,.1,true);beamFX.visible=false;
 let num=Array.from({length:Flow.MAX},(_,i)=>i).find(i=>!team.some(u=>u.slot===i));
 let u={id:++shop.uid,slot:num,t,a:null,target:null,obj:o,beam:beamFX,s:0,entry:0,lane:0,order:0,health:specs(t).h,bag:none(),action:'复垦棚待命',repair:0,work:0,returning:false,guard:false,post:-1,moving:false,idle:0,skills:levels[t].slice(),sync:null,side:((num%3)-1)*.81,job:'待命',atHome:true,berth:V(((num%4)-1.5)*3.1,.18,94.8+Math.floor((num%12)/4)*3.2)};
 u.tag=document.createElement('button');u.tag.className='tracker';u.tag.onclick=()=>track(u.id);$('marks').appendChild(u.tag);
 team.push(u);positionUnit(u);return u
}
function fabricate(){ShopUI.open('plant')}
function canSync(u){return u.health>0&&!u.repair&&(u.atHome||u.a&&occupied(u.a)&&!u.returning&&(u.guard||u.s>=u.a.total-.01))}
function needsSync(u){return u.skills.some((v,j)=>v<levels[u.t][j])}
function trySync(u){
 if(u.sync||!needsSync(u)||!canSync(u))return false;
 let duration=12+4*(sum(levels[u.t])-sum(u.skills)-1);
 u.sync={left:duration,duration,target:levels[u.t].slice()};
 chosen.delete(u.id);return true
}
function upgrade(k){
 let t=selectedModel,j=levels[t][k];if(j===2)return;
 let cost=[[36,2],[60,3]][j];if(!Forge.pay(shop,cost))return say('需要 '+cost[0]+' 物料与 '+cost[1]+' 零件');
 levels[t][k]++;let n=0;
 for(let u of team)if(u.t===t&&trySync(u))n++;
 say(models[t].name+' · '+btns[k]+' '+(j+1)+' 级，'+n+' 台开始同步，行进中的机体到站再同步。');refresh()
}
function advanceSync(u,dt){
 if(!u.sync)trySync(u);
 if(!u.sync)return;
 u.sync.left-=dt;
 if(u.sync.left>0)return;
 let before=stats(u).h;
 u.skills=u.sync.target;u.sync=null;if(u.health>0)u.health+=stats(u).h-before;
 news('#'+u.id+' 完成升级 · 等级 '+u.skills.join('/'));trySync(u)
}
function reassign(u,dest){
 if(u.sync||u.target===dest)return false;
 u.convoy=null;u.target=dest;u.work=0;
 if(!u.atHome){
  u.returning=true;u.guard=false;u.post=-1;u.action='原路返回复垦棚'
 }else u.action=dest?'等待出发':'复垦棚待命';
 return true
}
function dispatchSelected(i){
 let dest=routes[i]||null,count=0,back=0;if(!chosen.size)return;
 let batch={};
 for(let id of chosen){let u=team.find(v=>v.id===id);if(u&&reassign(u,dest)){if(u.atHome&&dest)u.convoy=batch;count++;if(u.returning&&dest)back++}}
 chosen.clear();focus=i;detail=null;
 say(count?count+' 台已分配至'+(dest?dest.name:'复垦棚')+(back?'，其中 '+back+' 台先返棚。':'。'):'目标未改变。');
 refresh();layoutFleet()
}

function opponent(n){return n.hp.findIndex(h=>h>0)}
function damage(n,j,d){if(j<0||n.hp[j]<=0)return;n.hp[j]=Math.max(0,n.hp[j]-d);
 if(!n.hp[j]){n.loot[0]+=1+guardType(n,j);if(opponent(n)<0&&n.taken){n.wave=false;n.next=clock+90+rd()*60}}
}
function capture(n){
 if(n.taken)return;n.taken=true;n.claim=4;n.seals=0;n.next=Infinity;
if(n.major)plantLoss(routes[n.i]);
 else say(n.title+' 已清场，机队继续推进。')
}
function salvage(n){for(let i=0;i<4;i++){inventory[i]+=n.loot[i];n.loot[i]=0}}
function assist(i,k,all=false){
 let a=routes[i],n=a.nodes[k],j=opponent(n);
 if(all){salvage(n);say('已拾取该点的掉落并送回复垦棚。');return}
 if(j>=0){damage(n,j,1e3);say('手动击破一台。可在现场拾取掉件。')}
 else if(n.seals>0){n.seals=Math.max(0,n.seals-18);say('已拆下一只敌方锁扣。')}
 else if(!n.taken){capture(n);refresh()}
 else salvage(n);
}
function finish(){
 if(!zSave.dead)return;
 if(!pass.ok.every(Boolean)||pass.at!=='lift'||pass.journey)return accessView();
 stageDone=true;Forge.defense(shop,0,0,false,true);
 squads.forEach(s=>killSquad(s,false));squads=[];
 for(let a of routes){
  a.boot=0;a.launch=-1;a.alarm=false;a.deepAt=a.sendAt=Infinity;
  for(let n of a.nodes){n.hp.fill(0);n.seals=0;n.next=Infinity;n.wave=false;n.taken=true;n.claim=4}
 }
 for(let side of insideRoutes)for(let n of side.guards)n.hp.fill(0);
 ownership();news("收到结算信号，巡逻与反攻终止");
 for(let u of team){u.job='运输';u.health=stats(u).h;u.repair=0;u.work=0}
 qty=0;refresh();say('母机已停机 · 机队转运各厂产品，运回复垦棚后提升至地表。')
}
function positionUnit(u){
 let a=u.a,h=u.obj;
 if(!a){h.position.copy(u.berth);h.rotation.y=pi;return}
 let [,dir]=locate(a,u.s,u.side),p=surf(a,u.s,u.side);
 p.y+=.18;
 if(u.entry>0){
  p=u.spurD>0?spurPoint(a,u.spurID,u.spurD):u.lane?aisle(a,u.lane):offset(a.p.at(-1),0,.11,-u.entry);
  p.y+=.19;
  if(u.spurD>0)dir=V(0,0,-1);else if(Math.abs(u.lane)>a.w/2-16)dir=V(0,0,-Math.sign(u.lane));else dir=u.lane?V(1,0,0):V(0,0,-1)
 }else if(u.linkHome>0){
  p.lerp(u.berth,u.linkHome);dir=p.clone().sub(u.berth)
 }
 h.position.copy(p);h.rotation.y=u.guard&&!u.walk?0:Math.atan2(dir.x,dir.z)+(u.back?pi:0);
 h.userData.cargo.visible=!!sum(u.bag)
}
function approach(u,key,to,dt,v){
 let d=to-u[key];if(Math.abs(d)<.001){u[key]=to;return true}
 u.back=d<0;u.walk=true;u[key]+=clamp(d,-dt*v,dt*v);return u[key]===to
}
function descend(u,dt,v){
 if(!(u.spurD>0))return true;
 let length=-spur(u.a,u.spurID).z-8;
 let done=approach(u,'spurD',0,dt,v/length);
 if(done)u.spurID=0;
 return done
}
function hall(u,to,dt,v){
 let elevated=Math.abs(to)>400;
 if(u.spurD>0&&u.spurID!==to&&!descend(u,dt,v))return false;
 if(u.entry<10&&!approach(u,'entry',10,dt,v))return false;
 if(elevated){
 let cfg=spur(u.a,to);
 if(!approach(u,'lane',cfg.x,dt,v))return false;
 u.spurID=to;u.spurD=u.spurD||0;
 return approach(u,'spurD',1,dt,v/(-cfg.z-8))
 }
 return approach(u,'lane',to,dt,v)
}
function toGate(u,dt,v){
 if(!descend(u,dt,v))return false;
 if(u.lane&&!approach(u,'lane',0,dt,v))return false;
 return approach(u,'entry',0,dt,v)
}
function goHome(u,dt,st){
 u.guard=false;u.post=-1;
 u.action=u.health<=0?'撤回返修':sum(u.bag)?'转运至地表':u.target?'回棚换线':'撤回复垦棚';
 if(!toGate(u,dt,st.v)||!approach(u,'s',0,dt,st.v))return;
 let len=u.berth.distanceTo(u.a.p[0]);u.back=true;u.walk=true;u.linkHome=clamp(u.linkHome+dt*st.v/len,0,1);
 if(u.linkHome<1)return;
 u.atHome=true;u.a=null;u.returning=false;u.work=0;u.moving=false;u.post=-1;
 if(!stageDone&&u.health<st.h)u.repair=RULE4.front.retreatHeal[u.t];else u.health=st.h;
 u.bag.forEach((x,i)=>{delivered[i]+=x;qty+=x});u.bag=none();u.obj.userData.cargo.visible=false;
 trySync(u)
}
function station(u,a,dt,st){
 if(!u.guard){
  u.convoy=null;u.guard=true;u.post=a.posts.findIndex((_,j)=>!team.some(b=>b!==u&&b.a===a&&b.post===j&&b.guard));
  u.moving=false;u.idle=0;trySync(u)
 }
 let alarm=squads.find(s=>s.to===a&&!s.dead&&!s.retreat&&s.path.total-s.s<Math.min(145,43+Math.abs(u.lane)*4.2/st.v));
 if(alarm){
  u.action='回防厂门';
  if(toGate(u,dt,st.v))approach(u,'s',a.total-3.3-(u.id%3)*2,dt,st.v);
  return
 }
 if(!approach(u,'s',a.total,dt,st.v)){u.action='返回厂内';return}
 if(u.post===-1)u.post=a.posts.findIndex((_,j)=>!team.some(b=>b!==u&&b.a===a&&b.post===j&&b.guard));
 if(u.health<st.h*RULE4.front.repairTo)u.health=Math.min(st.h*RULE4.front.repairTo,u.health+dt*RULE4.front.guardRepair);
 if(u.post>=0){
  let bearing=a.posts[u.post],title=Math.abs(bearing)>400?'产线哨 '+(bearing<0?'Ⅰ':'Ⅱ'):(u.post+1)+' 号位';
  u.action=hall(u,bearing,dt,st.v)?'驻守 '+title:'前往 '+title
 }else{
  if(!u.moving&&clock>=u.idle){u.roam=(rd()>.5?1:-1)*(3+rd()*(a.limit-6));u.moving=true}
  if(u.moving&&hall(u,u.roam,dt,.89)){u.idle=clock+rd()*5+1;u.moving=false}
  u.action=u.moving?'厂内巡游':'巡游观察'
 }
}
function unloadRun(u,a,dt,st){
 u.guard=false;u.post=-1;
 if(!hall(u,-10,dt,st.v)){u.action='前往装运台';return}
 let k=chain.indexOf(a);u.job='运输';u.action='装运'+['原矿','炉料','钢坯','机件'][k];
 u.work+=dt*st.mine;
 if(u.work>=1&&u.bag[k]<st.cap){
  if(k>=2){
   if(!goodsOut[k-2]){if(u.bag[k])u.returning=true;else u.action='等候仓库来料';return}
   goodsOut[k-2]--
  }
  u.bag[k]++;u.work--
 }
 if(u.bag[k]>=st.cap)u.returning=true
}

function link(u,p,c){
 let o=u.beam,b=u.obj.position.clone().addScaledVector(Y,.95);
 if(c===hot&&u.weapon){
  let i=Math.floor(clock*4)%u.weapon.length,k=u.weapon[i];
  c=({J:0xffb955,Z:0x5cecff,E:0xff6b86})[k]||hot;
  let r=({J:.046,Z:.074,E:.12})[k]||.07;
  o.scale.x=o.scale.y=r;
  let x=u.t?(i?1:-1)*(u.t===2?.93:.68):0;
  b=V(x,[1.88,1.76,2.04][u.t],1.05).multiplyScalar(u.obj.scale.x).applyQuaternion(u.obj.quaternion).add(u.obj.position)
 }else o.scale.x=o.scale.y=.07;
 o.visible=true;o.material.color.setHex(c);o.position.copy(b).lerp(p,.5);o.scale.z=p.distanceTo(b);o.lookAt(p)}
function move(u,d,dt,v){u.back=d<u.s;u.walk=true;u.s+=clamp(d-u.s,-dt*v,dt*v)}
function charge(u,n,st,dt){
 let alive=n.hp.map((hp,j)=>hp?j:-1).filter(j=>j>=0);
 let j=alive[0],a=u.a;
 if(n.major){
  let near=alive.filter(k=>k<2);
  if(!near.length&&alive.length){
   if(!approach(u,'s',a.total,dt,st.v))return;
   let pos=k=>a.posts[(k-2)%a.posts.length];
   j=alive.slice().sort((i,j)=>Math.abs(pos(i)-u.lane)-Math.abs(pos(j)-u.lane))[0];
   let d=pos(j),goal=Math.abs(d)>400?d:d-3.8*Math.sign(d);
   if(!hall(u,goal,dt,st.v)){if(!(Math.abs(d)>400&&u.spurID===d&&u.spurD>=.89)){u.action=Math.abs(d)>400?'突入产线哨位':'厂内推进';return}u.spurD=.89;u.walk=false}
  }else if(!near.length){
   if(!toGate(u,dt,st.v)){u.action='前往厂门中继';return}
  }else if(!toGate(u,dt,st.v)||!approach(u,'s',a.total-3.4,dt,st.v))return
 }else if(!approach(u,'s',n.d-2.9,dt,st.v))return;
 if(j!==undefined){
  u.action=n.major&&j>=2?'清理厂内驻守位':'清除守卫';
  let p=offset(n.foes[j].position,0,.79,0);link(u,p,hot);damage(n,j,st.d*dt);
  let engaged=n.major?alive.filter(k=>n.foes[k].position.distanceTo(p)<12).length:alive.length;
  let count=team.filter(b=>b.a===a&&b.health>0&&!b.returning&&b.obj.position.distanceTo(u.obj.position)<9).length;
  fieldDamage(u,(1.6+engaged*.85)/Math.pow(Math.max(count,1),.65),dt);
  if(u.health<=0&&!u.sync)u.returning=true
 }else if(n.seals>0){
  u.action='解除锁扣';n.seals=Math.max(0,n.seals-st.d*dt);link(u,n.plugs[n.seals>18?0:1].position,hot)
 }else{
  u.action='安装接管中继';link(u,n.heart,mint);n.claim+=dt;if(n.claim>=4){capture(n);salvage(n)}
 }
}
function simulateUnit(u,dt){
 u.beam.visible=false;u.walk=false;
 advanceSync(u,dt);let st=stats(u);
 if(u.repair>0){u.repair=Math.max(0,u.repair-dt);u.action='返修 '+Math.ceil(u.repair)+'s';if(!u.repair){u.health=st.h;trySync(u)}return}
 if(u.atHome){
  u.job='待命';u.action=u.sync?'棚内升级':'复垦棚待命';
  if(!u.target||u.sync)return;
  u.a=u.target;u.atHome=false;u.linkHome=1;u.returning=false;u.s=u.lane=u.entry=0
 }
 let a=u.a;
 if(u.health<=0)return
 if(u.returning){goHome(u,dt,st);return}
 if(u.convoy&&!u.guard&&!occupied(a)){
  let peers=team.filter(b=>b.convoy===u.convoy&&b.target===u.target&&b.health>0&&!b.returning);
  if(peers.length>1)st.v=Math.min(st.v,...peers.map(b=>stats(b).v))
 }
 if(u.linkHome>0){u.action='离开复垦棚';u.walk=true;u.back=false;u.linkHome=Math.max(0,u.linkHome-dt*st.v/u.berth.distanceTo(a.p[0]));return}
 if(!stageDone&&fightMobile(u,st,dt))return;
 if(u.guard&&occupied(a)&&!stageDone){station(u,a,dt,st);return}
 if(!occupied(a)&&u.guard){u.guard=false;u.post=-1}
 let n=a.nodes.find(t=>!t.taken||opponent(t)>=0);
 if(n){
  u.job='进攻';u.action='推进 '+a.id+(n.k+1);charge(u,n,st,dt);return
 }
 if(!approach(u,'s',a.total,dt,st.v)){u.action='前往厂区';return}
 if(stageDone){if(!u.sync&&needsSync(u)){u.guard=true;trySync(u)}if(!u.sync)unloadRun(u,a,dt,st);return}
 u.job='守备';station(u,a,dt,st)
}
function stepSim(dt){
 clock+=dt;cargoStep(dt);moveEnemies(dt);stepAccess(dt);
 for(let a of routes)for(let n of a.nodes)if(!n.taken&&!n.major&&opponent(n)<0){capture(n);salvage(n)}
 for(let u of team){simulateUnit(u,dt);positionUnit(u)}
 for(let u of [...team])if(u.health<=0)removeUnit(u);
 shopStep(dt)
}

function renderSim(){
animatePlant();showEnemies();
 renderAccess();
 for(let a of routes){
 for(let [k,o] of a.pads.entries())o.material.color.setHex(!occupied(a)?red:team.some(u=>u.a===a&&u.post===k&&!u.returning)?mint:0x65888b);
 a.overlay.visible=focus===a.i&&layer==='mine'&&cameraMode!=='cmd';if(a.overlay.visible){let p=surf(a,clock*6%a.total);a.dot.position.copy(p).y+=.54}
 for(let n of a.nodes){let tone=n.taken?opponent(n)<0?mint:hot:red;
 n.flag.material.color.setHex(tone);n.core.material.color.setHex(tone);n.drop.visible=!!sum(n.loot);
 if(n.drop.visible)n.drop.rotation.y=clock*1.8;
 if(n.major)n.relay.visible=n.taken;if(n.major)n.plugs.forEach((p,j)=>{p.material.color.setHex(n.taken?mint:n.seals>(1-j)*18?red:steel)});
 n.foes.forEach((o,k)=>{o.visible=n.hp[k]>0;if(o.visible)o.rotation.y=Math.sin(clock*.66+k)*.5})}}
 for(let u of team){u.obj.visible=!(u.atHome&&u.slot>=12)&&u.beam.parent.visible&&(!solo||focus===u.a?.i);if(!u.obj.visible)u.beam.visible=false;gait(u.obj,clock,u.walk,u.action==='开采原矿')}
}
flush();
