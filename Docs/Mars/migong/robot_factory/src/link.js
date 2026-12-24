// Mine session emulates four local owners. Pickups are ordinary world entities.
let zSave,foundryLive=false,localCrew,visitor=0;
function newMineFlags(){
 visitor=0;localCrew=Array.from({length:4},()=>({items:[]}));
 if(fieldKit)for(let item of fieldKit.balls)item.visible=true;
 return {dry:false,bits:0,dead:false,chip:false}
}
function ownerBag(){return localCrew[visitor].items}
function selectVisitor(i){if(i>=0&&i<4){visitor=i;refresh()}}
function pickOne(j){
 if(foundryLive||layer!=='plant'||focus!==A.i||localView!=='mod')return false;
 let item=fieldKit.balls[j];if(!item?.visible)return false;
 item.visible=false;ownerBag().push(item.name);
 say('P'+(visitor+1)+' 拾取 1 枚 · 个人背包 '+ownerBag().length);updateInfo();return true
}
function tryPick(e){
 if(layer!=='plant'||focus!==A.i||localView!=='mod')return false;
 mapRay.setFromCamera({x:2*e.clientX/W-1,y:1-2*e.clientY/H},camera);
 let hits=mapRay.intersectObjects(fieldKit.balls.filter(o=>o.visible),true);
 if(!hits.length)return false;
 let root=hits[0].object;while(root&&root.parent!==fieldKit.ports.A)root=root.parent;
 return root?pickOne(fieldKit.balls.indexOf(root)):false
}
function pickupCard(){
 const row=localCrew.map((x,i)=>btn('P'+(i+1),'selectVisitor('+i+')',visitor===i?'sel':'')).join('');
 if(localView!=='mod')return '<div class="sub">西南角 · 到地面物品旁逐枚拾取</div>';
 return '<div class="row">'+row+'</div><div class="sub">P'+(visitor+1)+' 背包 · '+ownerBag().length+' 枚。点击场景物品或下方格子拾取。</div><div style="display:grid;grid-template-columns:repeat(5,1fr);gap:4px">'+fieldKit.balls.map((o,i)=>btn(o.visible?String(i+1).padStart(2,'0'):'—','pickOne('+i+')','',!o.visible)).join('')+'</div>'
}
function feedCut(){return occupied(D)||D.boot>0}
function mineLoad(){return {dry:zSave.dry,furnace:zSave.bits===3,sealed:feedCut()}}
function fieldMounts(){
 const ports={};
 for(let a of chain){
  let p=ZRules.mineInserts[a.id],g=group(a.hall,...p);
  ports[a.id]=g
 }
 let {A:crate,B:cool,C:kiln,D:fault}=ports;
 // Ten freestanding consumables in the south-west corner. No crate or relay.
 let balls=ZRules.looseItems.map(({id,offset})=>{
  let item=group(crate,...offset);item.name=id;
  cyl(item,iron,0,.37,0,.46,.74,8);cyl(item,amber,0,.78,0,.47,.19,8);
  cyl(item,frost,0,1,0,.36,.26,8,0,true);cyl(item,steel,0,1.16,0,.4,.1,8);
  return item
 });
 for(let i of [-1,1])box(crate,amber,0,.02,i*2,7.4,.03,.09);
 bevel(cool,iron,0,1.94,0,4.14,3.88,2.11);
 for(let s of [-1,1]){sleeve(cool,steel,V(s*1.86,2,0),V(s*5.4,2,0),.66);sleeve(cool,steel,V(s*5.4,2,0),V(s*5.4,.12,0),.66)}
 let wheel=group(cool,0,2.26,1.39);
 let ring=new T.Mesh(new T.TorusGeometry(1.51,.21,6,16),new T.MeshStandardMaterial({color:amber}));wheel.add(ring);
 for(let i=0;i<3;i++)box(wheel,amber,0,0,0,3.02,.17,.21,[0,0,i*pi/3]);
 box(wheel,frost,0,1.49,0,.48,.68,.49,0,true);
 table(cool,'B  /  排水',0,4.56,1.1,4.41,1.26);
 let pot=group(kiln,0,2.6,0);makePot(pot);
 let locks=[];
 for(let x of [-6.3,6.3]){
  box(kiln,iron,x,9,-1.8,1.1,18,1.3);box(kiln,amber,x,17.3,.4,1.1,1,6.68);
  let chain=group(kiln,x*.75,0,2.44);
  for(let j=0;j<10;j++){
   let g=group(chain,0,16.33-j*.92,0);
   g.rotation.y=j%2?1.3:0;
   for(let s of [-1,1]){box(g,steel,.28*s,0,0,.18,1.12,.22);box(g,amber,0,.64*s,0,.72,.22,.22)}
  }
  box(chain,fireZero(),0,13.15,0,.87,1.06,.81,0,true);locks.push(chain)
 }
 function fireZero(){return 0xff7747}
 box(kiln,iron,0,17.56,2.47,14,1.28,1.33);table(kiln,'C    /    02',0,17.53,3.16,6.44,1.18);cyl(kiln,iron,0,.86,0,5.54,1.73,12);
 box(fault,iron,0,7.77,0,9,.91,.85);
 for(let s of [-1,1])box(fault,amber,s*4.32,3.87,0,.58,7.74,.83);
 let warning=single(fault,cube,mint,0,7.8,.5,8,.48,.2,true);
 table(fault,'D   /   01   FEED',0,8.96,0,8.8,1.46);
 flush();return {ports,balls,wheel,locks,pot,warning}
}
function showField(){
 if(!fieldKit)return;let f=fieldKit;

 f.wheel.rotation.z=lerp(f.wheel.rotation.z,zSave.dry?-3.14:0,.11);
 f.locks.forEach((q,i)=>q.visible=!(zSave.bits&(1<<i)));
 f.pot.visible=zSave.bits!==3;f.warning.material.color.setHex(feedCut()?(clock%1<.62?red:0x511926):mint)
}
function fieldInspect(id){
 let a=chain.find(x=>x.id===id);production(a.i);localView='mod';
 let p=fieldKit.ports[id].getWorldPosition(V());p.y+=a===C?8:a===D?6:a===A?.52:2;
 setOrbit(p,a===C?34:a===A?12.8:19,a===A?0:.28,a===C?.38:a===A?1.04:.45);refresh()
}
function handleField(id,j=0){
 let a=chain.find(x=>x.id===id);if(!occupied(a)||stageDone||foundryLive)return;
 if(id==='B'&&!zSave.dry){zSave.dry=true;news('井底完成排水，二阶段改为近身落砸')}
 if(id==='C'&&(j===0||j===1)){zSave.bits|=1<<j;news(zSave.bits===3?'双链已断 · 炉斗送往顶窗':'已击断一条安全链')}
 showField();updateInfo()
}
function useEarly(i,k){
 if(foundryLive||stageDone||!ownerBag().length)return;
 let n=routes[i].nodes[k],target=opponent(n);if(target<0)return;
 ownerBag().pop();damage(n,target,1000);say('P'+(visitor+1)+' 消耗 1 枚 · 背包剩 '+ownerBag().length+' 枚');refresh()
}
function siteCard(a){
 let id=a.id,disabled=!occupied(a),md=localView==='mod',b=(t,j=0,l=false)=>btn(t,"handleField('"+id+"',"+j+")",'wide',disabled||l);
 let info=a===A?pickupCard():
 a===B?b(zSave.dry?'井底已排水':'转动排水阀',0,zSave.dry):
 a===C?'<div class="split">'+[0,1].map(i=>b((i?'右':'左')+(zSave.bits&(1<<i)?'链已断':'链 · 击断'),i,zSave.bits&(1<<i))).join('')+'</div>':
 '<p class="sub">'+(feedCut()?'故障灯闪烁 · 唯一地面闸已封':'敌方供机回路正常')+'</p>';
 return '<hr><div class="row"><b>井底联动</b>'+btn(a===A?'查看角落':'定位装置',"fieldInspect('"+id+"')",md?'sel':'')+'</div><div class="sub">'+a.benefit+(disabled&&a!==A?' · 须先接管':'')+'</div>'+info+'<hr>'
}
function fieldMenu(){
 let m=mineLoad(),go=ready()&&pass.at==='lift'&&!pass.journey;
 let out='<p>密钥与双端授权可直接下井。A 厂散落物按人拾取，B 阀与 C 断链保留，D 按开战时的供机回路判定。</p>';
 out+=chain.map((a,i)=>'<div class="row" style="margin:8px 0">'+btn(a.id+'　'+a.name,"closeHelp();fieldInspect('"+a.id+"')")+'<span>'+['P'+(visitor+1)+' 背包 '+ownerBag().length,m.dry?'已排水':'有水',m.furnace?'已就位':zSave.bits?'断一链':'未断链',m.sealed?'地面断供':'地面供机'][i]+'</span></div>').join('');
 if(!stageDone)out+=btn(go?'乘梯下井':'前往电梯授权',go?'handoff()':'closeHelp();accessView()','wide action');
 else out+='<p>母机已停机 · '+(zSave.chip?'已取得物流芯片':'芯片待领')+'</p>'+btn('返回签收台','closeHelp();ZUI.open(true)','wide');
 out+='<hr>'+btn('独立试战 · 不影响矿区进度','closeHelp();ZUI.open(false)','wide')+'<p class="sub">下方预设重置矿区进度，可直接试拾取与装置操作。</p>'+btn('载入四厂已占、双端已刷的试档','linkedDemo()','wide');
 modal('井底总装厅　/　下井整备',out)
}
function linkedDemo(){
 closeHelp();allDemo();speed=1;paused=true;pass.key=true;pass.ok=[true,true];pass.at='lift';fieldInspect('A');
 say('已暂停上层推演 · 在各厂定位装置，点「井底」下井。')
}
let fieldKit=null;
