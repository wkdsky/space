let W,H,look=V(),eye=V(),orbitTarget=V(),dist=100,az=.04,el=.86,mouse=null,moveKeys={},rockMode=0,markMode=1,hover=null,notimer,previous='orbit',sheetOpen=false,activeTab=0,viewBefore=null,previewMax=false,sideTimer=0,desiredFov=44,camSet=false;
function say(s){$('notice').textContent=s;$('notice').style.opacity=1;clearTimeout(notimer);notimer=setTimeout(()=>$('notice').style.opacity=0,2750)}
function dims(){
 let c=cameraMode==='cmd',mob=innerWidth<=660;
 W=c&&!mob?innerWidth-(innerWidth>1100?343:innerWidth>820?312:278):innerWidth;
 H=c&&mob?Math.round(innerHeight*.55):innerHeight;R.setSize(W,H);camera.aspect=W/H;camera.updateProjectionMatrix();
 $('stage').style.width=W+'px';$('stage').style.height=H+'px';$('bottom').style.maxWidth=(mob?innerWidth-12:W-22)+'px'
}
function setOrbit(target,d,ang,angle){orbitTarget.copy(target);dist=d;az=ang;el=angle;recalc()}
function recalc(){look.copy(orbitTarget);eye.set(Math.sin(az)*Math.cos(el),Math.sin(el),Math.cos(az)*Math.cos(el)).multiplyScalar(dist).add(look)}
function cancelFollow(){watched=watchHook=watchLine=null;following=null;scout=null}
function home(){localView='';roomFocus=-1;chosen.clear();dropBox();layer="mine";shortcuts.visible=false;cancelFollow();detail=null;solo=false;rockMode=0;
 if(cameraMode==='cmd'){setOrbit(V(0,0,-16),Math.max(506,639/(W/H)),0,1.03);desiredFov=44}
 else if(cameraMode==='base'){eye.set(0,2.32,108.7);look.set(0,4.6,0);desiredFov=76}
 else if(cameraMode==='fly'){eye.set(0,10,95);look.set(0,4,0);desiredFov=68}
 else{setOrbit(V(0,1,-26),Math.max(466,610/(W/H)),0,.84);desiredFov=44}
 refresh()
}
function view(m){logShown=false;if(m==='cmd'&&cameraMode!=='cmd'){previous=cameraMode;activeTab=0;}
 cameraMode=m;document.body.classList.toggle('cmd',m==='cmd');$('side').style.display=m==='cmd'?'block':'none';$('commandFrame').style.display=m==='cmd'?'block':'none';
 document.querySelectorAll('[data-view]').forEach(b=>b.classList.toggle('sel',b.dataset.view===m));moveKeys={};dims();home()
}
function control(){if(sheetOpen)return;view(cameraMode==='cmd'?previous:'cmd')}
document.querySelectorAll('[data-view]').forEach(b=>b.onclick=()=>b.dataset.view==='cmd'?control():view(b.dataset.view));
function labels(){markMode=(markMode+1)%3;syncStatus()}
function shell(){rockMode=(rockMode+1)%3;syncStatus()}
function showPaths(){if(following||scout)home();if(solo)solo=false;shortcuts.visible=!shortcuts.visible;syncStatus();if(shortcuts.visible)say('薄荷绿线是玩家捷径，工机只能走原定主路。')}
function isolate(){shortcuts.visible=false;if(focus<0)return say('点选一个主据点后，可单独查看该路线。');solo=!solo;syncStatus()}
function togglePlay(){paused=!paused;syncStatus()}
function faster(){speed=({1:2,2:5,5:10,10:1})[speed];syncStatus()}
function syncStatus(){
 $('rock').textContent=['自动剖切','完整岩壁','隐去岩壁'][rockMode];$('lbl').textContent=['无标注','主地标','全标注'][markMode];$('only').classList.toggle('sel',solo);$('playerPaths').classList.toggle('sel',shortcuts.visible);
 $('speed').textContent=speed+'×';$('play').textContent=paused?'继续':'暂停';
 $('hint').innerHTML=following?'拖动旋转 · 滚轮缩放 · R 退出跟随':scout?'沿主路巡览 · R 结束':cameraMode==='fly'||cameraMode==='base'?'拖动环视　WASD 移动　Q / F 升降　Shift 加速':cameraMode==='cmd'?'选择据点　·　制造派遣　·　E 返回':'左键旋转　右键平移　滚轮缩放　E 中控'
 $('badge').textContent=following?'正在跟随　#'+following.id+'　'+models[following.t].name:scout?'巡览　/　'+scout.a.name:cameraMode==='cmd'?'　复垦棚　/　指挥大屏':cameraMode==='base'?'地下中层　/　出口 ±0 m':cameraMode==='fly'?'自由镜头　/　按 R 复位':focus>=0?'选中　/　'+routes[focus].id+'　'+routes[focus].name:'矿区剖视　/　四条主路　·　暂未选线';
}
function choose(i,k=5){
 let same=i===focus;focus=i;cancelFollow();detail=routes[i].nodes[k];if(cameraMode==='cmd'){if(activeTab!==1)activeTab=k===5?0:2;$('side').scrollTop=0}
 else if(cameraMode==='base'||cameraMode==='fly'){view('orbit');detail=routes[i].nodes[k]}
 refresh()
}
function unselect(){focus=-1;solo=false;detail=null;cancelFollow();refresh()}
function closeDetail(){detail=null;refresh()}
function see(i,k){if(k===5)return production(i);let n=routes[i].nodes[k];view('orbit');focus=i;detail=n;setOrbit(n.p.clone().addScaledVector(Y,n.major?4:1.4),n.major?36:43,i%2?-.55:.55,.56);refresh()}
function visit(v){if(v==='hub')view('base');else accessView()}
function tour(i){view('orbit');focus=i;scout={a:routes[i],s:0};dist=18;el=.74;az=.26;refresh()}
function track(id){let u=team[id-1];if(!u)return;view('orbit');following=u;focus=u.a?.i??-1;el=.72;az=.38;dist=10;refresh()}
function updateCam(dt){
 if(watched||watchHook){orbitTarget.copy(watched?watched.pos:watchHook.group.position);orbitTarget.y+=watched?1:watchLine.e.duct?0:-3.1;recalc()}else if(following){orbitTarget.copy(following.obj.position);orbitTarget.y+=1;focus=following.a?.i??-1;recalc()}
 else if(scout){
  let a=scout.a;scout.s+=paused||sheetOpen?0:dt*6*speed;
  let p=surf(a,Math.min(a.total,scout.s)),next=surf(a,Math.min(a.total,scout.s+4));orbitTarget.copy(p).lerp(next,.5);orbitTarget.y+=1;recalc();
  if(scout.s>a.total+4){scout=null;production(a.i)}
 }
 else if(cameraMode==='fly'||cameraMode==='base'){
 let f=look.clone().sub(eye).normalize(),r=f.clone().cross(Y).normalize(),s=dt*(moveKeys.ShiftLeft?31:10);
 let v=f.multiplyScalar((moveKeys.KeyW?1:0)-(moveKeys.KeyS?1:0)).addScaledVector(r,(moveKeys.KeyD?1:0)-(moveKeys.KeyA?1:0));v.y+=(moveKeys.KeyQ?1:0)-(moveKeys.KeyF?1:0);v.multiplyScalar(s);eye.add(v);look.add(v)
 }
 let v=camSet?1-Math.exp(-dt*8):1;
 if(!camSet){camera.position.copy(eye);currentLook.copy(look);camSet=true}
 camera.position.lerp(eye,v);currentLook.lerp(look,v);camera.lookAt(currentLook);camera.fov=lerp(camera.fov,desiredFov,v);camera.updateProjectionMatrix();camera.updateMatrixWorld();
 const c=camera.position,inside=Math.hypot(c.x/204,c.z/158)<1&&c.y<73;
 for(let w of walls)w.g.visible=rockMode===1||(rockMode===0&&(inside||w.rx*c.x+w.rz*c.z<94));
 roof.visible=rockMode!==2&&inside;env.visible=rockMode!==2;lightcloud.visible=!solo;areas.forEach((a,i)=>a.visible=!solo||i===focus);player.visible=!solo&&!following&&!scout

 hangers.visible=layer!=='plant'&&!watched&&!watchHook&&dist>65;
 let panel=(logShown||layer==="access")&&cameraMode!=='cmd'&&W>660;
 if(panel){
 let space=W>900?285:241,ratio=(layer==='mine'&&dist>=300||layer==='cargo'||layer==='deep'||layer==='access')?Math.max(1,W/(W-space+36)):1.06;
 if(W>1450&&W/H>1.68&&layer!=='cargo')ratio=Math.min(ratio,1.08);
 camera.setViewOffset(W/ratio,H/ratio,(W/ratio-W+space)/2,(H/ratio-H)/2,W,H)
 }else if(camera.view?.enabled)camera.clearViewOffset();
 let underground=layer==='deep';
 deep.visible=underground||(!solo&&layer!=='cargo');main.visible=!underground;transit.visible=!solo&&!underground;transport.visible=!solo&&!underground;
 let supply=layer==='cargo';stockroom.visible=bulk.visible=underground||supply||!solo;
 if(layer==='access'){transport.visible=stockroom.visible=deep.visible=bulk.visible=false;}if(!supply&&layer==='fork'){transport.visible=bulk.visible=stockroom.visible=false;}
 if(layer==='plant'&&localView==='apron'){hangers.visible=false}
 if(layer==='access'&&roomFocus>=0)roof.visible=false;
 for(let a of chain)for(let o of a.g.children){
  if(o===a.hall||o===a.local||o===a.overlay||o===a.pod||a.nodes.some(n=>n.foes.includes(o)||n.drop===o||n.relay===o))continue;
  if(supply){if(!('restoreVis' in o.userData))o.userData.restoreVis=o.visible;o.visible=false}
  else if('restoreVis' in o.userData){o.visible=o.userData.restoreVis;delete o.userData.restoreVis}
 }
 if(supply){
  for(let a of chain){a.overlay.visible=false;a.pod.visible=false;for(let n of a.nodes){n.drop.visible=false;if(n.relay)n.relay.visible=false;n.foes.forEach(o=>o.visible=false)}}
  env.visible=roof.visible=lightcloud.visible=main.visible=transit.visible=player.visible=deep.visible=false;
  walls.forEach(w=>w.g.visible=false);team.forEach(u=>{u.obj.visible=u.beam.visible=false});squads.forEach(t=>t.obj.visible=false)
 }
 jointMarks.visible=layer==='joint';
 if(layer==='joint'){transport.visible=bulk.visible=hangers.visible=roof.visible=false}
 if(underground){env.visible=roof.visible=player.visible=lightcloud.visible=false;walls.forEach(w=>w.g.visible=false);areas.forEach(a=>a.visible=false);team.forEach(u=>{u.obj.visible=u.beam.visible=false})}
}
const currentLook=V();
function zoom(s){
 if(cameraMode==='fly'||cameraMode==='base'){let v=look.clone().sub(eye).normalize().multiplyScalar(-s*14);eye.add(v);look.add(v);return}
 dist=clamp(dist*Math.exp(s),4,1400);recalc()
}
canvas.onwheel=e=>{e.preventDefault();zoom(clamp(e.deltaY*.0013,-.32,.32))};canvas.oncontextmenu=e=>e.preventDefault();
let touches=new Map(),pinch=0;
canvas.onpointerdown=e=>{canvas.setPointerCapture(e.pointerId);touches.set(e.pointerId,[e.clientX,e.clientY]);mouse={x:e.clientX,y:e.clientY,btn:e.button,dist:0};pinch=0};
canvas.onpointermove=e=>{
 if(!mouse||!touches.has(e.pointerId))return;touches.set(e.pointerId,[e.clientX,e.clientY]);if(touches.size===2){let [p,q]=[...touches.values()],d=Math.hypot(p[0]-q[0],p[1]-q[1]);if(pinch>0)zoom(Math.log(pinch/d));pinch=d;mouse.dist=100;return}
 let dx=e.clientX-mouse.x,dy=e.clientY-mouse.y;mouse.x=e.clientX;mouse.y=e.clientY;mouse.dist+=Math.abs(dx)+Math.abs(dy);
 if(cameraMode==='fly'||cameraMode==='base'){
 let v=look.clone().sub(eye).normalize(),yaw=Math.atan2(v.x,-v.z)+dx*.004,pitch=clamp(Math.asin(v.y)-dy*.004,-1.52,1.52);
 look.copy(eye).add(V(Math.sin(yaw)*Math.cos(pitch),Math.sin(pitch),-Math.cos(yaw)*Math.cos(pitch)).multiplyScalar(14));
 }else{
 if(mouse.btn||e.shiftKey){cancelFollow();let r=V().setFromMatrixColumn(camera.matrixWorld,0),u=V().setFromMatrixColumn(camera.matrixWorld,1);orbitTarget.addScaledVector(r,-dx*dist*.81/H).addScaledVector(u,dy*dist*.81/H)}
 else{az-=dx*.006;el=clamp(el+dy*.005,-.16,1.554)}
 recalc()}
};
canvas.onpointerup=e=>{
 if(mouse&&mouse.btn===0&&mouse.dist<5&&tryPick(e)){touches.delete(e.pointerId);mouse=null;return}
 if(layer==='access'&&roomFocus>=0&&mouse&&mouse.btn===0&&mouse.dist<5){
  let s=insideRoutes[roomFocus];mapRay.setFromCamera({x:2*e.clientX/W-1,y:1-2*e.clientY/H},camera);
  if(mapRay.intersectObjects([s.display,s.reader],false).length){
   if(pass.at!=='pc'+s.i)say('请先进入这间电脑房。');else if(!pass.key)say('尚未取得密钥。');else keyAction(s.i)
  }
 }
 if(cameraMode!=='cmd'&&layer!=='joint'&&layer!=='access'&&layer!=="deep"&&layer!=="fork"&&mouse&&mouse.dist<5){let best=46,obj=null;
 for(let a of routes)for(let n of a.nodes){if(solo&&focus!==a.i||layer==='cargo'&&!n.major)continue;let [x,y,z]=screenXY(n.major&&(layer==='cargo'||routes[n.i].center.distanceTo(camera.position)>125)?routes[n.i].center:n.p);let d=Math.hypot(x-e.clientX,y-e.clientY);if(d<best&&z<1&&z>0){best=d;obj=n}}
 if(obj&&cameraMode!=='base'&&cameraMode!=='fly'){if(layer==='cargo')production(obj.i);else choose(obj.i,obj.k)}
 else if(cameraMode==='base'){let [x,y]=screenXY(V(-3.8,1.7,105.6));if(Math.hypot(x-e.clientX,y-e.clientY)<210)control()}
 }
 touches.delete(e.pointerId);mouse=null
};canvas.onpointercancel=()=>{mouse=null;touches.clear()};
window.onkeydown=e=>{if(e.key==='Escape'){if(chosen.size){chosen.clear();return}if(sheetOpen)closeHelp();else if(cameraMode==='cmd')control();else view('orbit');return}
 if(sheetOpen||e.repeat)return;
 moveKeys[e.code]=true;if(e.code==='KeyE')control();if(e.code==='KeyR')home();if(e.code==='Space'&&e.target===document.body){e.preventDefault();togglePlay()}
};window.onkeyup=e=>{moveKeys[e.code]=false};window.onblur=()=>{moveKeys={};touches.clear();mouse=null};
window.onresize=()=>{dims();if(!following&&!scout&&(cameraMode==='cmd'||cameraMode==='orbit'))home()};
const marks=[];
function marker(p,txt,fn,col,cls='',n=null){
 let e=document.createElement('div');e.className='mark '+cls;e.style.setProperty('--t',col);e.innerHTML='<button>'+txt+'</button><i></i><em></em>';e.firstChild.onclick=fn;$('marks').append(e);marks.push({p,e,n,cls})
}
for(let a of routes)for(let n of a.nodes)marker(n.p.clone().addScaledVector(Y,n.major?[13,12,9,17][a.i]:3),'<b>'+a.id+(n.major?'':n.k+1)+'</b>'+n.title,()=>layer==='cargo'?production(a.i):choose(a.i,n.k),hex(a.color),n.major?'':'minor',n);
marker(hub.clone().add(V(0,3.5,1)),'<b>00</b>复垦棚',()=>visit('hub'),'#94f4cf','small');
marker(lift.clone().add(V(0,14,0)),'<b>↓</b>中央笼梯',()=>visit('lift'),'#d1e4e7','small');
marker(keyP.clone().add(V(0,5,0)),'<b>K</b>密钥室',()=>visit('key'),'#ffcd6b','small');
marker(V(-3.8,2.9,105.6),'<b>E</b>接入中控',control,'#99ffdc','console');
marker(V(-95,7,-8),'<b>AD</b>冰裂洞',()=>{view('orbit');setOrbit(V(-95,4,-10),14,.02,.15);shortcuts.visible=true;syncStatus()},'#94f4cf','cave');
marker(V(95,7,-8),'<b>BC</b>回空洞',()=>{view('orbit');setOrbit(V(95,4,-10),14,.01,.15);shortcuts.visible=true;syncStatus()},'#94f4cf','cave');

for(let a of routes)marker(a.exit, '<b>'+a.id+'3</b>直达管',()=>see(a.i,2),'#ff87b7','shaft')
ports.forEach((p,i)=>marker(p,'<b>P'+(i+1)+'</b>巡逻井',()=>stairs(i),'#ffc06f','shaft'));

marker(offset(steelStore,0,9,1),'<b>S</b>钢材库',()=>ride(3),hex(C.color),'store');
marker(offset(kitStore,0,9,1),'<b>M</b>机件库',()=>ride(4),hex(D.color),'store');
for(let [i,p] of ports.entries()){
 let q=i?1:-1;
 marker(offset(p,q*16,5,0),'<b>↑</b>'+(i?'B 调温':'A 采矿'),()=>production(i),hex(hot),'junction'+i);
 marker(offset(p,0,0,17),'<b>↓</b>'+(i?'C 精炼':'D 装配'),()=>production(i+2),hex(frost),'junction'+i);
 marker(offset(p,0,3,0),'<b>P'+(i+1)+'</b>巡逻井',()=>stairs(1-i),'#ffdf9e','junction'+i)
}

for(let j=0;j<3;j++){
 let e=shipments[j];
 let p=locate(e.path,e.path.total*(j===2?.48:.51))[0];
 marker(offset(p,0,2,0),'<b>'+e.src.id+' → '+e.name+'</b>'+e.src.goods,()=>ride(j),hex(e.color),'line')
}
marker(offset(bore,0,6,0),'<b>−64 m</b>井底装配室',()=>setOrbit(bore,88,.31,.6),'#ff94c6','shaft');
marker(offset(lift,0,5,0),'中央电梯',accessOverview,'#ffcd6e','pass');
marker(offset(keyP,0,5,0),'密钥室',accessOverview,'#ffcd6e','pass');
for(let r of insideRoutes)marker(offset(r.roomPt,0,7,0),r.i?'右电脑房':'左电脑房',()=>inspectRoom(r.i),hex(r.tint),'pass');
function screenXY(p){let v=p.clone().project(camera);return [W*(v.x+1)*.5,H*(1-v.y)*.5,v.z]}
function place(){placeEnemies();layoutFleet();
 let tags=[];
 for(let u of team){
 let [x,y,z]=screenXY(u.obj.position.clone().addScaledVector(Y,2.2));
 if(fleetActive()||layer==='access'||z>1||z<0||markMode===0||!u.obj.visible||u===following||y<80||y>H){u.tag.style.display='none';continue}
 let n=tags.filter(q=>Math.abs(q.x-x)<39&&Math.abs(q.y-y)<36).length;tags.push({x,y});
 u.tag.style.cssText='display:block;top:'+Math.round(y-15-n*21)+'px;left:'+Math.round(x+22)+'px;color:'+(u.sync?'#dcb0ff':u.returning?'#ffce85':'#a9ffdf');
 let label='#'+u.id+(u.sync?' 升':u.returning?' 返':u.atHome?' 待':stageDone?' 运':u.guard?u.post>=0?' 守':' 巡':' 战');if(u.tag.textContent!==label)u.tag.textContent=label;
 }
 
 let isCmd=cameraMode==='cmd',used=[];
 for(let m of marks){let {p,e,n,cls}=m,active=n&&focus===n.i;
 let show=markMode!==0&&(n?(n.major||markMode===2||active)&&(!solo||active):!solo);
 if(cameraMode==='base'||cameraMode==='fly'||following||scout)show=markMode===2;
 if(isCmd&&cls==='small'&&W<810)show=false;if(isCmd&&cls==='small'&&p.z>20)show=false;
 if(cls==='console')show=cameraMode==='base';if(cls==='cave')show=shortcuts.visible&&markMode!==0;
 if(n&&markMode===1&&detail&&dist<54&&!active)show=false;
 if(layer==='cargo')show=!!n&&n.major&&markMode!==0;
 if(layer==='plant'&&markMode===1||watched||watchHook)show=false;
 if(cls==='shaft'||layer==='deep')show=cls==='shaft'&&layer==='deep'&&markMode!==0;
 if((n&&!n.major||cls==='small')&&logShown&&dist>230&&markMode!==2)show=false;
 if(cls==="line")show=layer==='cargo'&&!watchHook&&markMode!==0;
 if(cls==="store")show=["cargo","deep"].includes(layer)&&!watchHook&&markMode!==0;
 if(cls.startsWith('junction')||layer==='fork')show=layer==='fork'&&cls==='junction'+junctionSide&&markMode!==0;
 let [x,y,z]=screenXY(layer==='cargo'&&n&&n.major?offset(routes[n.i].center,0,7,0):p);if(z>1||z<0||x<6||x>W-6||y<82||y>H-16)show=false;
 if(layer==='joint')show=false;
 if(fleetActive()&&(n?.major||cls==='small'&&p.z>20)||isCmd&&markMode!==2)show=false;
 if(layer==='access'||cls==='pass')show=layer==='access'&&roomFocus<0&&cls==='pass'&&markMode!==0&&z<1&&z>0&&y>85&&y<H-5;
 if(!show){e.style.display='none';continue}
 let w=n&&n.major?111:97;if(innerWidth<730)w=74;
 x=clamp(x,w*.5+2,W-w*.5-2);let d=0;
 for(let j=0;j<3;j++){if(used.some(([u,v])=>Math.abs(u-x)<w&&Math.abs(v-y+d)<31))d+=34}
 if(y-d<134&&n&&n.major){y=137;d=0}
 used.push([x,y-d]);e.style.display='flex';e.style.left=x+'px';e.style.top=y+'px';e.children[1].style.height=((cls==='minor'?10:16)+d)+'px';
 e.classList.toggle('on',!!active);
 if(n){let a=routes[n.i],v=n.taken?(opponent(n)>=0?' !':' ✓'):'',txt='<b>'+a.id+(n.major?'':n.k+1)+'</b>'+n.title+v;if(e.firstChild.innerHTML!==txt)e.firstChild.innerHTML=txt}
 }
}
let prevWorld=new T.Scene(),prevCam=new T.PerspectiveCamera(32,2,.1,30),mini=new T.WebGLRenderer({antialias:true,alpha:false});mini.setPixelRatio(1.4);mini.setSize(300,136,false);prevWorld.background=new T.Color(0x14232a);
prevWorld.add(new T.HemisphereLight(0xfff6e8,0xcaddff,2.15));let sun2=new T.DirectionalLight(0xfff0db,2.34);sun2.position.set(-5,8,4);prevWorld.add(sun2);
let base2=single(prevWorld,new T.CylinderGeometry(1,1,1,32),0x283b42,0,-.14,0,2.85,.25,2.85);patterns.forEach(p=>prevWorld.add(p));
let turn=.45;
function preview(dt){
 if(cameraMode!=='cmd'||!mini.domElement.isConnected||!mini.domElement.offsetWidth)return;
 if(preview.time&&performance.now()-preview.time<70)return;preview.time=performance.now();let idx=selectedModel;let m=patterns[idx];patterns.forEach(p=>p.visible=p===m);
 turn+=dt*.42;m.rotation.y=turn;gait(m,turn*1.7,true);let d=[4.2,5.1,6.8][idx],h=[.64,.9,1.19][idx];prevCam.position.set(d*.48,h+d*.34,d*.84);prevCam.lookAt(0,h,0);prevCam.aspect=mini.domElement.offsetWidth/mini.domElement.offsetHeight;prevCam.updateProjectionMatrix();mini.render(prevWorld,prevCam)
}
// Ground footprints are interactive only during a dispatch order.
const floors=new Map(),mapRay=new T.Raycaster(),outlineRoot=group();
for(let a of [...chain,null]){
 let pos=a?a.p.at(-1):hub;
 let dims=a?[a.w,a.d+1]:[24,23];
 let center=offset(pos,0,.6,a?-(a.d/2+1):0);
 let pad=group(outlineRoot,...center.toArray());
 let mat=new T.MeshBasicMaterial({color:0x69efc1,transparent:true,opacity:.17,depthWrite:false,side:T.DoubleSide});
 let plane=new T.Mesh(new T.PlaneGeometry(...dims),mat);plane.rotation.x=-pi/2;pad.add(plane);
 for(let q of [-1,1]){
  box(pad,mint,q*dims[0]*.5,.1,0,.85,.56,dims[1],0,true);
  box(pad,mint,0,.1,q*dims[1]*.5,dims[0],.56,.85,0,true)
 }
 floors.set(plane,a?.i??-1)
}
flush();
function screenTarget(x,y){
 outlineRoot.updateMatrixWorld(true);
 mapRay.setFromCamera({x:2*x/W-1,y:1-2*y/H},camera);
 let hit=mapRay.intersectObjects([...floors.keys()],false)[0];
 if(hit)return floors.get(hit.object)
}

const fleetBox=$('fleet'),selectBox=$('lasso'),sites=new Map(),portraitArt=[];
function pilotArt(){
 let old=patterns.map(o=>o.visible);mini.setSize(112,100,false);
 patterns.forEach((p,i)=>{
  patterns.forEach((o,j)=>o.visible=i===j);
  let d=[3.45,4.62,6.3][i],h=[.71,.92,1.22][i];
  p.rotation.y=.68;prevCam.position.set(.15,h+d*.32,d);prevCam.lookAt(0,h,0);prevCam.aspect=1.12;prevCam.updateProjectionMatrix();
  mini.render(prevWorld,prevCam);portraitArt[i]=mini.domElement.toDataURL()
 });
 patterns.forEach((o,i)=>o.visible=old[i]);mini.setSize(300,136,false)
}
pilotArt();
for(let a of [...chain,null]){
 let id=a?.i??-1,el=document.createElement('div');
 el.className='dock';el.id='dock'+(a?.id||'H');el.style.setProperty('--tone',hex(a?.color||mint));
 el.innerHTML='<div class="avatars"></div><button class="assign"><b>'+(a?.id||'00')+'</b>'+(a?.name||'复垦棚')+'<i></i></button><div class="stem"></div>';
 el.querySelector('button').onclick=()=>chosen.size?dispatchSelected(id):a?choose(id):cameraMode==='cmd'?unselect():control();
 fleetBox.appendChild(el);sites.set(a,{el,strip:el.firstChild,button:el.children[1],label:el.querySelector('i')})
}
function fleetActive(){if(foundryLive)return false;return cameraMode==='cmd'||(team.length&&cameraMode==='orbit'&&layer==='mine'&&!scout&&!following&&!watched&&!solo&&dist>250&&!logShown&&markMode!==0)}
function face(u){
 let item=document.createElement('button');item.className='face';item.dataset.bot=u.id;item.style.setProperty('--unit',hex(models[u.t].c));
 item.innerHTML='<img draggable="false" src="'+portraitArt[u.t]+'"><b>'+u.id+'</b><em></em><span><i></i></span>';
 item.onclick=e=>{if(!e.detail)pick(u.id,e.shiftKey)};
 return item
}
let boxDrag=null;
function pick(id,add){
 let u=team[id-1];if(!u||u.sync)return;
 if(!add)chosen.clear();
 if(add&&chosen.has(id))chosen.delete(id);else chosen.add(id);
 layoutFleet()
}
function layoutFleet(){
 let cmd=cameraMode==='cmd';
 fleetBox.hidden=!fleetActive();outlineRoot.visible=chosen.size>0&&!fleetBox.hidden;if(fleetBox.hidden)return;
 let wid=W<600?28:W<860?32:39;
 fleetBox.style.setProperty('--face',wid+'px');
 for(let [site,{el,strip,label}] of sites){
  let pt=site?offset(site.p.at(-1),0,3,-7):offset(hub,0,4,0);
  let [x,y,z]=screenXY(pt);let row=team.filter(u=>u.target===site);
  let cols=Math.min(W<600?4:6,Math.max(1,row.length));
  strip.style.maxWidth=((wid+4)*cols)+'px';
  for(let u of row){
   let b=u.portrait??=face(u);
   if(b.parentNode!==strip)strip.appendChild(b);
   b.classList.toggle('picked',chosen.has(u.id));b.classList.toggle('sync',!!u.sync);b.classList.toggle('previewing',!!boxDrag?.ids?.has(u.id)&&!u.sync);
   b.title='#'+u.id+' '+models[u.t].short+' · '+u.action+(u.sync?' · 升级剩 '+Math.ceil(u.sync.left)+' 秒':needsSync(u)?' · 到站升级':'');
   b.setAttribute('aria-label',b.title);b.setAttribute('aria-disabled',String(!!u.sync));
   b.querySelector('span>i').style.width=(u.sync?100*(1-u.sync.left/u.sync.duration):Math.min(100,100*u.health/stats(u).h))+'%';
   b.querySelector('em').textContent=u.sync?'↑':u.repair>0?'修':u.returning?'↶':u.guard?u.post<0?'巡':'守':u.atHome?'':needsSync(u)?'候':'›';
  }
  let status=site?(occupied(site)?'✓':site.nodes.some(n=>n.taken)?site.nodes.filter(n=>n.taken).length+'/5':''):'';
  if(label.textContent!==status)label.textContent=status;
  el.classList.toggle('hot',!!chosen.size);el.classList.toggle('held',!!site&&occupied(site));
  let sw=Math.max(69,cols*(wid+4)*.5),sh=row.length?Math.ceil(row.length/cols)*(wid+5):0;
  let minY=(W<600?74:81)+sh+53;
  el.style.display=cmd||z>0&&z<=1?'flex':'none';
  el.style.left=Math.round(clamp(x,sw+12,W-sw-12))+'px';
  el.style.top=Math.round(clamp(y,minY,H-(W<600?10:78)))+'px'
 }
 let text=chosen.size?'已选 '+chosen.size+' 台　·　左键点击亮起的厂区或复垦棚　·　右键取消':'单击或拖框选头像　·　Shift 加选　·　右键取消';
 txt('pickInfo',text);txt('selectedCount',chosen.size?'已选 '+chosen.size+' 台':'编队 '+team.length+' / 12');
}
function dropBox(){boxDrag=null;selectBox.hidden=true}
window.addEventListener('pointerdown',e=>{
 if(sheetOpen||!fleetActive())return;
 if(e.button===2){chosen.clear();dropBox();layoutFleet();if(cameraMode==='cmd'){e.stopPropagation();e.preventDefault()}return}
 if(e.button!==0)return;
 let face=e.target.closest('.face'),floor=e.target===canvas||e.target.classList.contains('avatars');
 if(!(face||floor&&(cameraMode==='cmd'||e.shiftKey)))return;
 boxDrag={x:e.clientX,y:e.clientY,bot:face?+face.dataset.bot:0,add:e.shiftKey,ids:null,id:e.pointerId};e.stopPropagation();e.preventDefault()
},true);
window.addEventListener('pointermove',e=>{
 let b=boxDrag;if(!b||e.pointerId!==b.id)return;
 if(Math.hypot(e.clientX-b.x,e.clientY-b.y)<4&&!b.ids)return;
 let x=Math.min(b.x,e.clientX),y=Math.min(b.y,e.clientY),r=Math.max(b.x,e.clientX),t=Math.max(b.y,e.clientY);
 selectBox.hidden=false;selectBox.style.cssText='left:'+x+'px;top:'+y+'px;width:'+(r-x)+'px;height:'+(t-y)+'px';
 b.ids=new Set();
 for(let u of team){
  if(!u.portrait||u.sync||u.portrait.offsetWidth===0)continue;
  let a=u.portrait.getBoundingClientRect();
  if(a.left<=r&&a.right>=x&&a.top<=t&&a.bottom>=y)b.ids.add(u.id)
 }
 layoutFleet();e.stopPropagation()
},true);
window.addEventListener('pointerup',e=>{
 let b=boxDrag;if(!b||e.pointerId!==b.id)return;
 e.stopPropagation();dropBox();
 if(!b.ids&&b.bot)return pick(b.bot,b.add);
 if(!b.ids&&chosen.size){let hit=screenTarget(e.clientX,e.clientY);if(hit!==undefined)return dispatchSelected(hit)}
 if(!b.add)chosen.clear();
 for(let id of b.ids||[])if(!team[id-1]?.sync)chosen.add(id);
 layoutFleet()
},true);
window.addEventListener('pointercancel',dropBox);window.addEventListener('blur',dropBox);
window.addEventListener('contextmenu',e=>{if(fleetActive()){e.preventDefault();chosen.clear();dropBox();layoutFleet()}});

// Separate walking graph. A key is reached from one of two terminals, never from the lift.
const accessRig=group(player),traveler=group(accessRig);
let suit=0x79f4df;
cyl(traveler,white,0,1.23,0,.42,1.05,8);
cyl(traveler,amber,0,1.84,0,.39,.49,8);box(traveler,coal,0,1.89,.29,.57,.25,.3);
for(let q of [-1,1]){box(traveler,iron,q*.22,.47,0,.33,.91,.38);box(traveler,amber,q*.49,1.27,0,.21,.83,.35)}
// A long-distance locator retracts in the interior cutaway.
const travelerPointer=group(traveler);cyl(travelerPointer,suit,0,2.8,0,.62,.73,4,0,true,.03);
cyl(traveler,gun,0,1.65,0,.438,.165,10);
cyl(traveler,ivory,0,2.12,0,.363,.117,10);
cyl(traveler,ink,0,.92,0,.436,.155,8);
bevel(traveler,gun,0,1.3,-.42,.65,.8,.27,.08);
bevel(traveler,platinum,0,1.29,-.568,.52,.64,.12,.06);
box(traveler,ink,0,1.35,-.626,.45,.42,.05);
box(traveler,suit,0,1.45,-.659,.33,.079,.029,0,true);
for(let i of [-1,1]){
 cyl(traveler,gun,.39*i,1.87,0,.126,.097,10,[0,0,pi/2]);
 cyl(traveler,steel,.46*i,1.87,0,.086,.046,10,[0,0,pi/2]);
 bevel(traveler,ivory,.529*i,1.54,0,.323,.28,.473,.071);
 box(traveler,gun,.51*i,1.04,0,.28,.132,.41);
 box(traveler,ink,.511*i,.881,0,.263,.24,.33);
 box(traveler,platinum,.224*i,.407,0,.348,.33,.413);
 box(traveler,gun,.224*i,.126,.052,.393,.171,.587);
}
const walkerPath=new T.Line(new T.BufferGeometry(),new T.LineBasicMaterial({color:suit}));accessRig.add(walkerPath);flush();
const getFoot=(i)=>{
 let side=insideRoutes[i],a=routes[i];
 let first=[V(0,-5,-4),V(0,-5,5),ports[i],...reverse(a.branch)];
 let [x,b]=[a.p[4],a.p[5]];
 return [...first,x,...side.old.slice(0,4)]
};
let roomFocus=-1,localView='';
const accessNode={lift:V(0,-5,-4),left:insideRoutes[0].t,right:insideRoutes[1].t,key:keyP,pc0:insideRoutes[0].seat,pc1:insideRoutes[1].seat};
const siteNames={lift:'中央电梯',left:'左侧平台',right:'右侧平台',key:'密钥室',pc0:'左电脑房',pc1:'右电脑房'};
function ready(){return pass.key&&pass.ok.every(Boolean)}
function roomLabel(i){return i?'右':'左'}
function drawPC(side){
 let i=side.i,ok=pass.ok[i],t=ok?'已授权':pass.key?'等待刷卡':'未读取密钥';
 if(side.last===t)return;side.last=t;
 let color=ok?'#66ffbb':pass.key?'#ffc868':hex(side.tint),tx=side.texture,c=tx.image.getContext('2d');
 c.fillStyle='#081827';c.fillRect(0,0,704,320);
 c.fillStyle='#173342';for(let x=0;x<704;x+=24)for(let y=0;y<320;y+=24)c.fillRect(x,y,2,2);
 c.fillStyle=color;c.fillRect(0,0,11,320);c.fillRect(34,63,640,2);c.fillRect(34,259,640,2);
 c.font='bold 25px monospace';c.fillText('NOCTIS    //    LIFT  ACCESS     '+(i?'R-02':'L-01'),36,42);
 c.font='bold 46px sans-serif';c.fillText(roomLabel(i)+'侧控制室',213,142);
 c.font='bold 39px sans-serif';c.fillText(t,216,213);
 c.strokeStyle=color;c.lineWidth=6;c.beginPath();c.arc(111,160,65,0,2*pi);c.stroke();
 if(ok){c.beginPath();c.moveTo(75,158);c.lineTo(102,186);c.lineTo(145,130);c.stroke()}
 else {c.strokeRect(82,150,59,38);c.beginPath();c.arc(111,150,20,pi,2*pi);c.stroke()}
 c.font='21px monospace';c.fillText(ok?'CHANNEL OPEN     /    ONLINE':'MAINTENANCE    /    INSERT KEY',38,296);
 for(let j=0;j<11;j++)c.fillRect(542+12*j,278,6,19);
 tx.needsUpdate=true
}
function accessView(){
 view('orbit');layer='access';focus=-1;logShown=false;accessOverview()
}
function accessOverview(){
 roomFocus=-1;
 setOrbit(V(0,6,-19),Math.max(153,231*H/Math.max(360,W-251)),0,.91);refresh()
}
function inspectRoom(i){
 if(layer!=='access')accessView();
 roomFocus=i;let s=insideRoutes[i];setOrbit(offset(s.roomPt,0,1.94,-.39),Math.max(14.8,18.2*H/Math.max(360,W-242)),s.ang+.14,.53);refresh()
}
function takeStep(to){
 if(pass.journey||paused)return say('请等待移动结束，暂停时请先继续。');
 let from=pass.at,road=null;
 for(let i=0;i<2;i++){
  let outer=i?'right':'left',pc='pc'+i,side=insideRoutes[i];
  if(from===outer&&opponent(side.guards[0])>=0)return say('先清除平台守军。');
  if(from==='lift'&&to===outer)road=getFoot(i);
  if(from===outer&&to==='lift')road=reverse(getFoot(i));
  if(from==='key'&&to===outer)road=reverse(side.key);
  if(from===outer&&to==='key')road=side.key;
  if(from===outer&&to===pc)road=side.bridge;
  if(from===pc&&to===outer)road=reverse(side.bridge)
 }
 if(!road)return;
 if(!to.startsWith('pc')&&roomFocus!==-1)accessOverview();
 let path=trail(road);pass.journey={path,s:0,to};walkerPath.geometry.dispose();walkerPath.geometry=new T.BufferGeometry().setFromPoints(path.p.map(p=>offset(p,0,.45,0)));updateAccess()
}
function stepAccess(dt){
 let j=pass.journey;if(!j)return;
 j.s+=dt*(j.to.startsWith('pc')?8:15);
 if(j.s>=j.path.total){
  pass.at=j.to;pass.journey=null;news('已到达'+siteNames[pass.at]);
  if(j.to.startsWith('pc')&&layer==='access')inspectRoom(+j.to.slice(-1))
 }
}
function renderAccess(){
 for(let s of insideRoutes){
  let on=pass.ok[s.i],lookIn=layer==='access'&&roomFocus===s.i;
  let c=on?mint:pass.key?hot:red;
  s.roof.visible=!lookIn;s.glass.visible=!lookIn;
  s.wmat.color.setHex(on?mint:0xffa03f);s.lamp.material.color.setHex(c);s.reader.material.color.setHex(c);s.light.material.color.setHex(c);
  drawPC(s);s.signal.visible=on;if(on)s.signal.position.copy(s.cord.getPoint(1-clock*.35%1));
  for(let n of s.guards)for(let [j,o] of n.foes.entries())o.visible=n.hp[j]>0
 }
 for(let [i,o] of liftDoors.entries())o.position.x=(i?1:-1)*(ready()?3.26:1.115);
 accessRig.visible=layer==='access';if(!accessRig.visible)return;travelerPointer.visible=roomFocus===-1;
 let j=pass.journey;walkerPath.visible=!!j;
 if(j){let [p,d]=locate(j.path,j.s);traveler.position.copy(p);traveler.rotation.y=Math.atan2(d.x,d.z)}
 else{traveler.position.copy(accessNode[pass.at]);if(pass.at.startsWith('pc'))traveler.rotation.y=pi+insideRoutes[+pass.at.slice(-1)].ang}
}
function clearInside(i,k){
 let n=insideRoutes[i].guards[k],j=opponent(n);if(j<0)return;
 damage(n,j,999);if(opponent(n)<0){salvage(n);news((i?'右':'左')+'侧旧路守军已清除')}
 updateAccess()
}
function keyAction(which){
 if(pass.journey)return;
 if(which==='key'&&pass.at==='key'&&!pass.key){pass.key=true;news('已取得共享密钥');say('两侧电脑房均可刷卡，先去任意一间。')}
 for(let i of [0,1])if(which===i&&pass.key&&pass.at==='pc'+i&&!pass.ok[i]&&opponent(insideRoutes[i].guards[0])<0){
  pass.ok[i]=true;news(roomLabel(i)+'侧电脑已授权');say(ready()?'两路授权已接通，中央电梯恢复运转。':roomLabel(i)+'侧已接通，请前往'+roomLabel(1-i)+'电脑房。')
 }
 updateAccess()
}
function updateAccess(){
 let el=$('walk');el.hidden=layer!=='access';$('accessBtn').classList.toggle('sel',!el.hidden);if(el.hidden)return;
 txt('badge',roomFocus<0?'中央通道　 /　 双端授权':roomLabel(roomFocus)+'电脑房　 /　 剖开屋顶');
 let j=pass.journey,pos=pass.at,t=pos==='left'?0:pos==='right'?1:-1;
 let checks=[pass.key,...pass.ok,ready()];
 let card='<div class="row"><b>电梯权限　'+pass.ok.filter(Boolean).length+' / 2</b>'+btn('×',"view('orbit')",'close')+'</div><div class="steps">'+['密钥','左控','右控','电梯'].map((s,i)=>'<span class="'+(checks[i]?'yes':i===0||pass.key&&i!==3?'now':'')+'">'+(checks[i]?'✓ ':'')+s+'</span>').join('')+'</div>';
 card+='<div class="sub">'+(j?'正在前往 '+siteNames[j.to]:'当前位置　'+siteNames[pos])+'</div>';
 const go=(v,label,hi)=>btn(label||('前往'+siteNames[v]),"takeStep('"+v+"')",hi?'wide action':'wide');
 if(j)card+='<div class="bar"><i style="width:'+Math.round(100*j.s/j.path.total)+'%"></i></div>';
 else if(pos==='lift'){
  if(ready())card+=btn(stageDone?'已交接':'电梯就绪 · 交接','endModal()','action wide',stageDone);
  else card+='<p>绕行任一侧平台进入密钥室。取卡后，在两间电脑房各刷一次，顺序不限。</p>';
  card+='<div class="split">'+go('left','绕行左侧',!pass.ok[0])+go('right','绕行右侧',!pass.ok[1])+'</div>'
 }else if(pos==='key'){
  if(!pass.key)card+=btn('领取共享密钥',"keyAction('key')",'action wide');
  card+='<div class="split">'+go('left','去左平台',pass.key&&!pass.ok[0])+go('right','去右平台',pass.key&&!pass.ok[1])+'</div>'
 }else if(pos.startsWith('pc')){
  let k=+pos.slice(-1);
  if(!pass.key)card+='<p>请先到密钥室取卡。</p>';
  else card+=btn(pass.ok[k]?'此端已授权':'在电脑上刷卡','keyAction('+k+')','wide action',pass.ok[k]);
  card+=go(k?'right':'left','走出电脑房',pass.ok[k]||!pass.key)
 }else{
  let n=insideRoutes[t].guards[0],num=n.hp.filter(h=>h>0).length;
  if(num)card+=btn('击破平台守军　剩 '+num+' 台','clearInside('+t+',0)','wide action');
  else{
   card+=go('pc'+t,'进入'+roomLabel(t)+'电脑房',pass.key&&!pass.ok[t]);
   card+=go('key',pass.key?'经密钥室去另一侧':'进入密钥室',!pass.key||pass.ok[t]&&!ready());
   card+=go('lift','沿原路返回电梯',ready())
  }
 }
 card+='<hr><div class="sub">镜头查看　·　不改变玩家位置</div><div class="tri">'+btn('左机房','inspectRoom(0)',roomFocus===0?'sel':'')+btn('全景','accessOverview()',roomFocus<0?'sel':'')+btn('右机房','inspectRoom(1)',roomFocus===1?'sel':'')+'</div>';
 if(roomFocus>=0&&pos!=='pc'+roomFocus)card+='<p>这里只能查看设备。请让玩家走进房间再刷卡。</p>';
 card+='<hr><div class="sub">旧路守军　·　可选清理</div><div class="split">'+insideRoutes.map(s=>{
  let n=s.guards[1],num=n.hp.filter(h=>h>0).length;
  return btn((s.i?'右':'左')+'旧路 · '+(num?'击破 '+num:'已清'),'clearInside('+s.i+',1)','',!num)
 }).join('')+'</div><p>橙色为待授权电缆，绿色为已接通。刷卡不要求占厂。</p>';
 if(el.orig!==card){panelTemplate.innerHTML=card;patchPanel(el,panelTemplate.content);el.orig=card}
}

function btn(text,cmd,c='',disabled=false){return '<button class="'+c+'" onclick="'+cmd+'" '+(disabled?'disabled':'')+'>'+text+'</button>'}
function refresh(){
 syncStatus();let a=routes[focus],n=detail,m=models[selectedModel],l=levels[selectedModel],s=specs(selectedModel,previewMax);
 if(cameraMode==='cmd'){
 let side=$('side'),scroll=side.scrollTop;
 side.innerHTML='<div class="row"><div><span class="tiny">COMMAND　/　00</span><h2>复垦指挥中心</h2></div>'+btn('退出 E','control()','close')+'</div><div class="routeRow">'+chain.map(q=>'<button style="--tone:'+hex(q.color)+'" class="'+(q===a?'pick':'')+'" onclick="if(chosen.size)dispatchSelected('+q.i+');else choose('+q.i+')"><b style="color:'+hex(q.color)+'">'+q.id+'</b>'+q.name+'<small id="rs'+q.i+'"></small></button>').join('')+'</div>'+
 (a?'<div class="routeinfo"><div class="row"><b>'+a.level+' · '+Math.round(a.total)+' m · '+a.posts.length+' 个守位</b>'+btn('沿线','tour('+focus+')','close')+btn('厂内','see('+focus+',5)','close')+'</div></div>':'<div class="routeinfo">新机在复垦棚待命。选头像后点击高亮目标，改派的机器人会先返回复垦棚。</div>')+
 '<hr><div class="tri">'+['制造升级','机队 '+team.length,'据点'].map((str,i)=>btn(str,'tab('+i+')',activeTab===i?'sel':'')).join('')+'</div><div id="section" style="margin-top:9px"></div>';
 let sub=$('section');
 if(activeTab===0){
 sub.innerHTML='<div class="tri">'+models.map((q,i)=>btn(q.name,'selectModel('+i+')',selectedModel===i?'sel':'')).join('')+'</div><div class="mech" id="mech"><div class="sub">'+m.short+'　/　'+m.drive+'</div><div class="mechmeta">'+(previewMax?'MAX':'LV '+sum(l))+'</div><div class="specs">'+['速度','战力','耐久','载量'].map((q,i)=>'<span>'+q+'<b>'+Number([s.v,s.d,s.h,s.cap][i].toFixed(2))+'</b></span>').join('')+'</div></div><div class="row" style="margin:4px 0"><span class="sub">'+m.note+'</span>'+btn(previewMax?'看当前':'看满级','previewMax=!previewMax;refresh()','close')+'</div>'+
 (network?'<div class="sub">用钢坯抵零件，机件抵轴和板。<span id="ourStock"></span></div>':'')+btn('制造　'+coststr(m.price),'fabricate()','wide action make',team.length>=12)+
 '<div class="row" style="margin:10px 0 4px"><b>同型升级</b><span class="sub">到站安装</span></div><div class="tri upgrades">'+['驱动','战斗','装运'].map((b,j)=>btn(b+' '+l[j]+'<br><small>'+(l[j]===2?'已满':l[j]===0?'2 零件':'3 零件')+'</small>','upgrade('+j+')','',l[j]===2)).join('')+'</div><div class="sub" style="margin-top:7px">复垦棚或已占工厂内自动同步。紫色头像可防卫，升级期间不可改派。</div>';
 $('mech').prepend(mini.domElement)
 }else if(activeTab===1){
 sub.innerHTML=team.length?team.map(u=>'<div class="unit"><div class="row"><b>#'+u.id+' '+models[u.t].short+' <span id="un'+u.id+'"></span></b>'+btn('跟随','track('+u.id+')')+'</div><div class="bar"><i id="hp'+u.id+'"></i></div><div class="sub" id="us'+u.id+'"></div></div>').join(''):'<p class="sub">请先制造机器人。</p>';
 }else{
 sub.innerHTML=a?'<div class="routeinfo">'+a.story+'<br>小据点清完即占，掉件自动回收。主厂还要清空厂内守军、拆下两把锁并安装中继。</div>'+a.nodes.map(x=>'<div class="unit"><b>'+a.id+(x.k+1)+'　'+x.title+'</b><div id="sn'+x.k+'" class="sub"></div><div class="jobbtn">'+btn('协助','assist('+focus+','+x.k+')','sel').replace('<button','<button id="ab'+x.k+'"')+btn('收料','assist('+focus+','+x.k+',true)')+(ownerBag().length&&opponent(x)>=0?btn('P'+(visitor+1)+' 爆弹 '+ownerBag().length,'useEarly('+focus+','+x.k+')','gold'):'')+btn('近看','see('+focus+','+x.k+')')+'</div></div>').join(''):'<p>请先选择一条路线。</p>';
 }
 side.insertAdjacentHTML('beforeend','<hr><div class="row">'+btn(stageDone?'已交接':'电梯权限','accessView()','gold',stageDone)+btn('货运',"overview('cargo')")+btn('预设','demoMenu()')+btn('重置','resetModal()')+'</div>');side.scrollTop=scroll;
 }
 let ins=$('inspect');ins.style.display=n&&a&&cameraMode!=='cmd'?'block':'none';
 if(n&&a&&cameraMode!=='cmd'){
 ins.innerHTML='<div class="row"><b style="color:'+hex(a.color)+'">'+a.id+(n.k+1)+'　'+n.title+'　'+(n.p.y>0?'+':'')+n.p.y+' m</b>'+btn('×','closeDetail()','close')+'</div><div id="now" class="sub"></div><div class="routeinfo">'+(n.major?a.w+' × '+a.d+' m　·　主路 '+Math.round(a.total)+' m　·　'+guardName(n)+'<br>'+a.story+'<br><strong>接管后　'+a.benefit+'</strong>':nodeStory(n))+'</div><div class="tri" style="margin-top:10px">'+btn('拉近','see('+focus+','+n.k+')')+btn('沿线巡览','tour('+focus+')')+btn('中控调兵','view(\'cmd\')','action')+'</div>'
 }
 updateInfo()
}

function nodeStory(n){
 return guardName(n)+'。'+['起始防线，清场后继续推进。','坡道外侧有检修便桥。','主厂被占后，井底运兵舱直达这里，出舱前无法拦截。','巡逻队折返点，外厂夺回队会逆行通过。','扼守最后一段上厂通道。'][n.k]
}
function setMode(k){job=k;refresh()}
function selectModel(t){selectedModel=t;turn=.3;refresh()}
function tab(i){activeTab=i;refresh()}
function nodeState(n){let alive=n.hp.filter(v=>v>0).length;
 return (alive?(n.taken?'增援 ':'守卫 ')+alive+' 台':n.taken?'已占领':n.seals?'剩余 '+Math.ceil(n.seals/18)+' 个锁扣':'接管 '+Math.floor(n.claim/4*100)+'%')+'　·　待拾 '+sum(n.loot)+' 件'}
function txt(id,v){let e=$(id);if(e&&e.textContent!==v)e.textContent=v}
function updateInfo(){updatePanel();updateAccess();
 let st=inventory.slice(0,3).map((v,i)=>'<span>'+ico[i]+'<b>'+v+'</b></span>').join('')+(stageDone?'<span>地表<b>'+qty+'</b></span>':'');
 if($('stock').innerHTML!==st)$('stock').innerHTML=st;
 txt('ourStock','可用 '+goodsOut[0]+' 钢坯、'+goodsOut[1]+' 机件。');if(detail)txt('now',nodeState(detail));
 for(let a of routes){
 let n=a.nodes.find(n=>opponent(n)>=0),k=a.nodes.filter(n=>n.taken).length;
 txt('rs'+a.i,(gate(a).taken?'已接管':k+' / 6')+' · '+team.filter(u=>u.target===a).length+' 台'+(n&&n.taken?' !':''));
 if(a.i===focus)for(let x of a.nodes){txt('sn'+x.k,nodeState(x));txt('ab'+x.k,opponent(x)>=0?'打掉一台':x.seals?'拆锁扣':x.taken?'已占领':'接管')}
 }
 for(let u of team){
 txt('un'+u.id,(u.target?.id||'棚')+' · '+(u.sync?'升级 '+Math.ceil(u.sync.left)+'s':u.returning?'返程':u.guard?u.post>=0?'驻守':'巡游':u.job));txt('us'+u.id,u.action+'　等级 '+u.skills.join('/')+'　耐久 '+Math.ceil(u.health)+(needsSync(u)&&!u.sync?'　到站升级':''));
 if($('hp'+u.id))$('hp'+u.id).style.width=clamp(100*u.health/stats(u).h,0,100)+'%'
 }
}
function modal(t,body){sheetOpen=true;moveKeys={};$('sheet').innerHTML='<div class="row"><h2>'+t+'</h2>'+btn('×','closeHelp()','close')+'</div>'+body;$('guide').style.display='flex'}
function closeHelp(){sheetOpen=false;$('guide').style.display='none'}
$('guide').onclick=e=>{if(e.target===$('guide'))closeHelp()};
function handoff(){
 if(!ready()||pass.at!=='lift'||pass.journey)return;
 let payload={key:pass.key,readers:[...pass.ok],held:chain.filter(occupied).map(a=>a.id),seconds:clock};
 window.dispatchEvent(new CustomEvent('noctis:lift-ready',{detail:payload}));
 closeHelp();ZUI.open(true)
}
function endModal(){
 if(!ready()||pass.at!=='lift'||pass.journey)return accessView();
 modal('中央电梯已恢复','<p>密钥已通过双侧验证。接管 '+totalHeld()+' / 4 座工厂。下井整备不消耗物资，开战时锁定本轮状态。</p>'+btn('下井 · 交接至总装厅','handoff()','wide action')+btn('核对工厂状态','fieldMenu()','wide'))
}
function resetModal(){modal('重置本次推演？','<p>会清空本页的派遣、升级和占领记录，恢复初始试装库存。</p>'+btn('确认重置','closeHelp();initRun();activeTab=0;home()','wide action'))}
function apronCamera(i){
 let a=routes[i];if(!a.apron)return;
 production(i);localView='apron';
 let [p,q,r]=a.apron;
 let center=p.clone().lerp(q,.48);center.z-=7;
 setOrbit(center,Math.max(94,(a===C?135:124)*H/Math.max(310,W-245)),a===D?.18:-.18,1.07);refresh()
}
function postCamera(i){
 let a=routes[i];production(i);localView='posts';
 let p=spurPoint(a,-501,1).lerp(spurPoint(a,501,1),.5);p.z+=7;p.y-=2;
 setOrbit(p,Math.max(a===A?60:51,73*H/Math.max(W-238,350)),a===C?-.34:.31,.605);refresh()
}
function production(i=focus>=0?focus:0){
 view('orbit');focus=i;detail=null;layer='plant';logShown=true;
 let a=routes[i],r=Math.max(a.d*1.94,a.w*1.87*H/Math.max(380,W-(W>900?285:W>660?241:0)));setOrbit(a.center,r,-.21,.775);refresh()
}
function overview(kind){
 let back=layer===kind&&!watchLine;view('orbit');
 if(back){logShown=false;refresh();return}
 layer=kind;
 if(kind==='deep')setOrbit(V(0,-31,9),Math.max(357,615*H/W),.15,.93);
 if(kind==='cargo')setOrbit(V(0,-4,-59),Math.max(416,614*H/Math.max(310,W-(W>900?249:W>660?205:0))),.019,.678);
 logShown=true;refresh()
}
function stairs(i=layer==='fork'?1-junctionSide:0){
 view('orbit');logShown=false;layer='fork';junctionSide=i;focus=-1;
 let q=i?1:-1;setOrbit(offset(ports[i],q*5,1,4),Math.max(51,71*H/W),-q*.66,1.04);refresh()
}
function watchEnemy(id){
 let s=squads.find(x=>x.id===id&&!x.dead);if(!s)return;
 view('orbit');watched=s;dist=24;az=.47;el=.73;logShown=true;refresh()
}
function ride(j){
 view('orbit');let e=shipments[j],k=e.loads[1]?.qty?1:Math.max(0,e.loads.findIndex(x=>x.qty>0));watchLine={e,k,last:turns};watchHook=e.cars[k];focus=e.src.i;
 layer='cargo';dist=e.duct?29:26;az=e.duct?.33:j===2?.61:-.48;el=e.duct?.39:.18;speed=1;logShown=true;refresh()
}
function selectSplit(n){if(!network)return;split=n;news('分流闸调整，下一批钢坯 '+(4-n)+' 入库、'+n+' 加工');updateInfo()}
function allDemo(){
 closeHelp();initRun();
 for(let a of chain){
  presetPlant(a);putBot(a,2,0)
 }
 ownership();speed=5;overview('cargo');say('全控联产，可调整钢坯分流。')
}
function presetPlant(a){
 for(let n of a.nodes){n.hp.fill(0);n.taken=true;n.seals=0;n.claim=4}
 a.deepAt=clock+24
}
function putBot(a,t,k){
 let u=makeBot(t,true);u.a=u.target=a;u.s=a.total;u.guard=true;u.atHome=false;u.entry=10;u.linkHome=0;u.post=k<a.posts.length?k:-1;u.lane=u.post<0?18+k:a.posts[k];if(Math.abs(u.lane)>400){u.spurID=u.lane;u.lane=spur(a,u.spurID).x;u.spurD=1}u.action=u.post<0?'巡游观察':'驻守 '+(k+1)+' 号位';u.job='守备';positionUnit(u);return u
}
function commandDemo(){
 closeHelp();initRun();presetPlant(D);plantLoss(D);
 [2,1,0,1,1,2,0,0].forEach((t,j)=>putBot(D,t,j));makeBot(1,true);makeBot(0,true);
 speed=1;focus=D.i;selectedModel=0;activeTab=0;view('cmd');say('D 厂六台驻守、两台巡游，另有两台在复垦棚。')
}
function demoMenu(){
 let line=focus>=0?focus:0;
 modal('矿区推演','<div class="sub">选择预设会重置本次推演。</div><p><b>机队改派</b>　D 厂有六个驻守位和两台巡游机。棚内另有两台待命。可混选两地头像、跨线调兵或测试升级。</p>'+btn('D 厂驻防 · 进入编队','commandDemo()','wide action')+'<hr>'+btn('接管四厂，调整钢坯分流','allDemo()','wide')+'<hr><p>单厂断供　·　观察货流、缺料和反攻</p><div class="demoChoices">'+chain.map(a=>'<label><input type="radio" name="simLine" value="'+a.i+'" '+(a.i===line?'checked':'')+'> '+a.id+'　'+a.name+'</label>').join('')+'</div><div class="split">'+btn('无人留守','startDemo(false)','gold')+btn('重机驻守','startDemo(true)')+'</div><div style="height:8px"></div>'+btn('跨线遭遇 · 驻防同时进攻邻厂','startDemo(2)','wide'))
}
function statusBar(){
 let user=network?'我方可用':'敌方备料',g=network?goodsOut:enemyGoods;
 let text='<div class="row stor"><span>'+user+'</span><b>钢坯 '+g[0]+'</b><b>机件 '+g[1]+'</b></div>';
 if(network)text+='<div class="sub">下一批钢坯　·　直存 / 加工</div><div class="ratio">'+[0,1,2,3,4].map(n=>btn((4-n)+' / '+n,'selectSplit('+n+')',n===split?'sel':'')).join('')+'</div>';
 else text+='<div class="sub">已接管 '+totalHeld()+' / 4　·　全控后可调分流</div>';
 return text
}
function lineCards(){
 return '<div class="routesOne">'+shipments.map((e,j)=>{
 let loads=e.loads.filter(x=>x.qty).length,qty=e.loads.reduce((n,s)=>n+s.qty,0),u=['斗','罐','根','根','匣'][j];
 return '<button onclick="ride('+j+')" class="shipment '+(watchLine?.e===e?'sel':'')+'" style="--lc:'+hex(e.color)+'"><b>'+e.src.id+' → '+e.name+'</b><span>'+e.src.goods+'</span><strong>'+qty+u+' · '+loads+'/'+e.ticks+'</strong></button>'
 }).join('')+'</div>'
}
// Inspection mode. Both boundaries come directly from the built geometry.
let jointIndex=59,jointEnd=0,jointOnly=true;
const jointMarks=group();jointMarks.visible=false;
const jointTitles={main:'机器人主路',post_stairs:'产线哨楼梯',post_bridge:'产线哨廊桥',apron:'厂外侧桥',key:'密钥室',lift:'电梯前厅',inner:'玩家旧路',control:'电脑房',service:'支援通路',cross:'巡逻联桥',shortcut:'矿洞捷径'};
function jointView(n=jointIndex,end=0){
 if(!sockets[n]?.steps)jointOnly=false;
 view('orbit');layer='joint';logShown=true;focus=-1;detail=null;
 jointIndex=((n%sockets.length)+sockets.length)%sockets.length;jointEnd=end;
 let e=sockets[jointIndex],p=end===1?e.lo:end===2?e.hi:e.lo.clone().lerp(e.hi,.5);
 let angle=Math.atan2(e.axis.x,e.axis.z)+(e.rise>0?pi:0)+.51;
 if(!end)angle+=.79;
 let aspect=Math.max(1,H/(W>660?W-246:W));
 setOrbit(p,end?14.9*aspect:Math.max(21,(e.lo.distanceTo(e.hi)+12)*1.45)*aspect,angle,end?1.04:.91);
 for(let o of [...jointMarks.children]){jointMarks.remove(o);o.geometry.dispose();o.material.dispose()}
 for(let edge of [e.edgeA,e.edgeB]){
  let mat=new T.LineBasicMaterial({color:0x46ffd9,depthTest:false,transparent:true});
  let line=new T.Line(new T.BufferGeometry().setFromPoints(edge.map(x=>offset(x,0,.056,0))),mat);
  line.renderOrder=8;jointMarks.add(line)
 }
 refresh()
}
function nextJoint(d){
 let n=jointIndex;do{n=(n+d+sockets.length)%sockets.length}while(jointOnly&&!sockets[n].steps);
 jointView(n,jointEnd)
}
function jointPanel(){
 let e=sockets[jointIndex];
 txt('badge',e.id+'　/　'+jointTitles[e.role]);
 let s='<div class="row"><b>接缝检查　'+e.id+'</b>'+btn('×',"view(\'orbit\')",'close')+'</div>';
 s+='<p>'+jointTitles[e.role]+'　'+(e.steps?e.steps+' 级':'平桥')+'</p><div class="sub">'+e.from+'　→　'+e.to+'</div>';
 s+='<div class="sub">宽 '+e.width+' m　·　坡度 '+e.angle.toFixed(1)+'°<br>水平长 '+e.run.toFixed(2)+' m　·　高差 '+Math.abs(e.rise).toFixed(1)+' m</div>';
 s+='<div class="tri">'+['起点','整段','终点'].map((x,i)=>btn(x,'jointView(jointIndex,'+[1,0,2][i]+')',jointEnd===[1,0,2][i]?'sel':'')).join('')+'</div>';
 s+='<hr><div class="split">'+btn('上一段','nextJoint(-1)')+btn('下一段','nextJoint(1)')+'</div>'+btn(jointOnly?'仅楼梯 · 58 段':'全部通道 · 102 段','jointOnly=!jointOnly;if(jointOnly&&!sockets[jointIndex].steps)nextJoint(1);updatePanel()','wide sel');
 s+='<select aria-label="选择通道" style="width:100%;margin:8px 0;padding:7px;background:#142931;color:#daf6f3;border:1px solid #41515c" onchange="jointView(+this.value,jointEnd)">'+sockets.map((x,i)=>jointOnly&&!x.steps?'':'<option value="'+i+'" '+(jointIndex===i?'selected':'')+'>'+x.id+' · '+x.from+' → '+x.to+'</option>').join('')+'</select>';
 s+='<div class="sub">青线沿平台外沿绘制。哨位楼梯与平桥连续相接，转折处共用一条横缝。</div><div class="split">'+btn('左控','jointView(59,1)')+btn('右控','jointView(67,1)')+'</div><div class="split">'+btn('C 侧桥','jointView(83,1)')+btn('D 侧桥','jointView(74,1)')+'</div>';
 return s
}

function panelHead(a,deepView,freightView,plantView){
 let e=watchLine?.e;
 let top=watched?watched.name:watchHook?(e.src.id+' → '+e.name+'　'+(watchHook.qty?e.kind==='steel'?'钢坯 '+watchHook.qty+' 根':e.kind==='kits'?'机件 '+watchHook.qty+' 匣':e.src.goods+' × '+watchHook.qty:e.duct?'本批无货':'空钩')):deepView?'地下剖面　/　四条增援管 · 两条货管':freightView?'生产物流　/　原矿 → 调温 → 精炼 → 分流':plantView?a.id+' 厂　/　'+a.w+' × '+a.d+' m':layer==='fork'?'巡逻井 P'+(junctionSide+1)+'　/　橙色上行　蓝色下行':null;
 if(top)txt('badge',top);
 let alts=chain.map(b=>'<button onclick="production('+b.i+')" style="color:'+hex(b.color)+'" class="'+(a===b?'sel':'')+'">'+b.id+' '+['采矿','调温','装配','精炼'][b.i]+'<small>'+stateOf(b)+'</small></button>').join('');
 let card='<div class="row"><b>'+(freightView?'生产调度':deepView?'地下管网':'矿区调度')+'　<span class="tiny">'+Math.floor(clock)+' s</span></b>'+btn('×','toggleLog()','close')+'</div><div class="linepick">'+alts+'</div>';
 if(deepView){
 card+='<div class="sub"><b style="color:#ff94c6">粉色 · 直达运兵管</b>　出舱前无法拦截</div>';
 card+=chain.map(b=>'<div class="row tube">'+b.id+'3　'+b.nodes[2].title+'<b>'+(b.launch>=0?'运送 '+countdown(b.launch+b.pipe.total/13):occupied(b)&&!stageDone?'发射 '+countdown(b.deepAt):'待机')+'</b></div>').join('');
 card+='<hr><div class="sub">橙色货管送钢坯，绿色货管送机件。</div>'+statusBar()
 }else if(freightView){
 card+='<div class="sub">点击跟货　·　在途量　·　载货批次 / 总数</div>'+lineCards()+'<hr><div class="row"><b>精炼分流闸</b><span class="tiny">'+(C.running?4-smeltShare:0)+' 直存　'+(C.running?smeltShare:0)+' 加工</span></div>'+statusBar()+
 '<div class="sub">来料余量　B '+B.stock+' 斗　C '+C.stock+' 罐　D '+D.stock+' 根</div>';
 if(!network&&totalHeld())card+='<div class="sub" style="color:#ffcd89">占厂后停止向敌方出货，在途货物照常送达。接管四厂后恢复联产。</div>';
 if(!network)card+=btn('试运行四厂联产','demoMenu()','wide');
 if(watchLine)card+=btn('返回产线全景','overview("cargo")'.replace(/"/g,"'"),'wide')
 }else{
 let units=team.filter(u=>u.a===a&&u.guard&&!u.pending);
 card+='<div class="row"><b style="color:'+hex(a.color)+'">'+a.id+'　'+a.name+'</b>'+stateOf(a)+'</div><div class="sub">'+a.w+' × '+a.d+' m　·　主路 '+Math.round(a.total)+' m<br>防守 '+['轻','中','强','最强'][a.grade-1]+'　·　'+guardName(gate(a))+'　·　'+a.posts.length+' 岗'+'</div>';
 if(plantView){
 if(!stageDone||a===A)card+=siteCard(a);card+='<div class="brief">'+a.story+'</div>';
 let links=[btn('全厂','production('+a.i+')',!localView?'sel':''),btn('产线哨位','postCamera('+a.i+')',localView==='posts'?'sel':'')];
 if(a.apron)links.push(btn('侧桥接口','apronCamera('+a.i+')',localView==='apron'?'sel':''));
 card+='<div class="'+(links.length===3?'tri':'split')+'">'+links.join('')+'</div>';
 if(localView==='posts'){
  let v=a.posts.slice(-2).map((p,i)=>{
   let idx=a.posts.indexOf(p),bot=team.find(u=>u.a===a&&u.post===idx&&!u.returning);
   return '<div class="row"><b>产线哨 '+(i?'Ⅱ':'Ⅰ')+'</b><span>'+(occupied(a)?bot?'#'+bot.id+' '+bot.action:'空岗':gate(a).hp[idx+2]>0?'敌方驻守':'已清理')+'</span></div>'
  });card+='<div class="sub">'+v.join('')+'</div>'
 }
 if(localView==='apron')card+='<div class="sub">侧桥在八角台外沿对接，沿厂外转向矿洞。</div>'
}
 card+='<div class="sub">'+(a===A?'矿井直采':('缓冲仓 '+a.stock+(['',' 斗',' 根',' 罐'][a.i])))+'　·　'+(a.boot?'重启 '+Math.ceil(a.boot)+'s':a.alarm?'缺货警报':a.empty?'缺货 '+a.empty+' / 2':'累计产出 '+a.units)+'<br>'+ (occupied(a)&&!stageDone?'直达管 '+(a.launch>=0?'出舱 '+countdown(a.launch+a.pipe.total/13):'发射 '+countdown(a.deepAt))+'　·　驻守 '+Math.min(units.length,a.posts.length)+' / '+a.posts.length+'　巡游 '+Math.max(0,units.length-a.posts.length):'')+'</div>';
 card+='<div class="split">'+btn('查看物流',"overview('cargo')")+btn('中控调兵','openDispatch('+a.i+')')+'</div>';
 if(network)card+=statusBar();
 }
 return card
}
function help(){modal('矿区操作','<p><b>编队</b>　E 进入复垦中控。先造机，单击或框选头像，按住 Shift 可跨厂多选。左键点亮起的工厂或复垦棚，右键取消。头像显示当前指派，机体改派时先回棚再出发。</p><p><b>驻守</b>　沿五个小点推进，进厂清除驻军，拆锁接管。机队自动占用厂内守位，其余机体低速巡游。敌方连续两批未收到货会报警，每 82 秒尝试跨线夺回。另有四条独立运兵管，24 秒后首发，随后每 65 秒一舱。巡逻队从 P1、P2 补充。</p><p><b>升级</b>　同型共享科技，各机独立安装。只在复垦棚或已占工厂内触发，紫色进度条走完后生效。安装时仍可防卫，无法改派。战前三种机型都以推进和驻防为主，结算后转运。</p><p><b>电梯权限</b>　两侧旧路供玩家通行。经任一侧平台进入密钥室，取卡后进入两间独立电脑房刷卡，顺序不限。电缆全部亮绿后沿侧路返回电梯，无需占厂。</p><p><b>生产</b>　A 原矿 → B 调温 → C 精炼，每批四根钢坯可直存或送 D 加工。四厂联产可改分流。钢材、机件分仓，结算后由机队运至地表。</p>')}
function startDemo(defend,i=Number(document.querySelector('[name=simLine]:checked').value)){
 closeHelp();initRun();demoLine=focus=i;view('orbit');let a=routes[i];
 presetPlant(a);plantLoss(a);if(defend)putBot(a,2,0);
 if(defend===2)reassign(makeBot(1,true),a.next);
 speed=5;logShown=true;setOrbit(V(0,0,-17),Math.max(462,590*H/W),.02,1.08);refresh()
}
const countdown=t=>Math.ceil(Math.max(0,t-clock))+'s';
function openDispatch(i){focus=i;view('cmd')}
function toggleLog(){if(layer==='access'||layer==='joint')view('orbit');logShown=!logShown;updatePanel()}
// Preserve active pointer targets and focus when the clock, stocks and moving squads change.
const panelTemplate=document.createElement('template');
function patchPanel(el,src){
 const n=src.childNodes.length;
 for(let i=0;i<n;i++){
  let x=el.childNodes[i],y=src.childNodes[i];
  if(!x){el.appendChild(y.cloneNode(true));continue}
  if(x.isEqualNode(y))continue;
  if(x.nodeName!==y.nodeName||x.nodeType!==y.nodeType){
   el.replaceChild(y.cloneNode(true),x);continue
  }
  if(x.nodeType===3){x.nodeValue=y.nodeValue;continue}
  if(!y.attributes)continue;
  for(let at of [...x.attributes])if(!y.hasAttribute(at.name))x.removeAttribute(at.name);
  for(let at of [...y.attributes])if(x.getAttribute(at.name)!==at.value)x.setAttribute(at.name,at.value);
  patchPanel(x,y)
 }
 while(el.childNodes.length>n)el.removeChild(el.lastChild)
}
function updatePanel(){
 let deepView=layer==='deep',freightView=layer==='cargo',plantView=layer==='plant';
 let watch=watched&&!watched.dead,show=logShown&&cameraMode!=='cmd',a=routes[focus]||routes[demoLine]||routes[0];
 document.body.classList.toggle('haslog',show);
 $('ops').style.display=cameraMode==='cmd'?'none':'flex';
 $('floater').style.display=show?'block':'none';
 for(let key of ['deep','cargo','plant'])$('btn'+key).classList.toggle('sel',layer===key);
 $('btnlog').classList.toggle('sel',show);

 $('forkbtn').textContent=layer==='fork'?'P'+(junctionSide+1)+' ⇄':'岔口';
 $('forkbtn').classList.toggle('sel',layer==='fork');
 $('inspectJoints').classList.toggle('sel',layer==='joint');
 if(layer==='joint'){
  let s=jointPanel(),box=$('floater');
  if(s!==box.dataset.joint){box.innerHTML=s;box.dataset.joint=s;box.orig='';updatePanel.prev=null;box.scrollTop=0;}
  return
 }
 delete $('floater').dataset.joint;
 let card=panelHead(a,deepView,freightView,plantView);
 if(stageDone)card+='<hr><div class="tiny">地表收货</div><div class="sub">'+['原矿','炉料','钢坯','机件'].map((t,i)=>t+' '+delivered[i]).join('　')+'</div>';
 if(!show)return;
 let waves=squads.filter(s=>!s.dead).map(s=>'<div class="row convoy"><button onclick="watchEnemy('+s.id+')" style="color:'+(s.slot?'#ffd486':s.from?'#ff9664':'#ff8bbb')+'">◎ '+s.name+'</button><span>'+ (s.locked?'交战':s.hold?'重装 '+Math.ceil(12-s.hold)+'s':s.slot?'巡查':Math.ceil((s.path.total-s.s)/s.v)+'s')+'</span>'+btn('拦截','manualKill('+s.id+')','close')+'</div>').join('');
 if(!freightView)card+='<hr><div class="tiny">机动队　/　点击队名跟随</div>'+waves;
 if(!stageDone&&!freightView)card+=patrol.filter(p=>isFinite(p.next)).map(p=>'<div class="sub">P'+(p.i+1)+'　独立巡逻井　'+countdown(p.next)+' 后出动</div>').join('');
 if(!deepView&&!freightView&&team.length)card+='<div class="sub">'+team.filter(u=>plantView?u.a===a:u.guard||u.action.includes('拦截')||demoLine>=0).slice(0,plantView?12:3).map(u=>'#'+u.id+' '+models[u.t].short+'　'+u.action+'　'+Math.ceil(u.health)+' HP').join('<br>')+'</div>';
 if(feed.length)card+='<hr><div class="journal">'+feed.slice(0,4).map(([t,m])=>'<div><time>'+t+'s</time>'+m+'</div>').join('')+'</div>';
 if(updatePanel.prev!==card){
 let list=$('floater'),v=list.scrollTop;
 if(!list.matches(':active')){updatePanel.prev=card;panelTemplate.innerHTML=card;patchPanel(list,panelTemplate.content);list.scrollTop=v}
 }
}
function placeEnemies(){
 let used=[];
 for(let s of squads){let tag=s.tag,[x,y,z]=screenXY(offset(s.pos,0,2.7,0));
 if(s.dead||cameraMode==='cmd'||layer==='access'||layer==='cargo'||layer==='fork'||markMode===0||layer==='deep'||!s.obj.visible||watched===s||cameraMode==='base'||cameraMode==='fly'||z>1||z<0||x<5||x>W-5||y<90||y>H-30||s.slot&&!(logShown||markMode===2||dist<140||demoLine>=0)){tag.style.display='none';continue}
 for(let j=0;j<4&&used.some(p=>Math.abs(p[0]-x)<92&&Math.abs(p[1]-y)<25);j++)y+=23;
 used.push([x,y]);tag.style.display='block';tag.style.left=x+'px';tag.style.top=(y+14)+'px';tag.textContent=s.name+(s.locked?' ⚡':s.hold?' '+Math.ceil(12-s.hold)+'s':'')
 }
}

let last=performance.now();
function tick(t){
 let dt=clamp((t-last)/1000,0,.35);last=t;
 if(foundryLive){ZUI.frame(dt);requestAnimationFrame(tick);return}
 if(!paused&&!sheetOpen&&!document.hidden){
 let remaining=dt*speed;while(remaining>0){let sub=Math.min(remaining,.09);stepSim(sub);remaining-=sub}
 }
 showField();renderSim();updateCam(dt);place();if(t-sideTimer>180){updateInfo();sideTimer=t}
 R.render(world,camera);preview(dt);requestAnimationFrame(tick)
}
view('orbit');tick(last);$('load').style.display='none'
