ShopUI=(()=>{
 const c=RULE4,loft=makeLoft(),p=$('rpanel'),matrix=$('rmatrix'),out=$('rlabels'),fmt=x=>String(Math.max(0,Math.floor(x))).padStart(2,'0'),time=x=>fmt(x/60)+':'+fmt(x%60),cost=q=>q[0]+' 料'+(q[1]?' · '+q[1]+' 件':''),pct=(x,max)=>Math.min(100,Math.round(100*x/max));
 let pointer=null,stall=false,needs=true,accum=0,oldwarn=false;
 const button=(t,f,cls='',off=false)=>btn(t,'ShopUI.'+f,cls,off);
 const bar=x=>`<div class="bar4"><i style="width:${x}%"></i></div>`;
 function seedLine(kind,line=null){
  initRun();shop.layout=kind;
  if(kind!=='empty'){shop.linked=true;inventory[0]=kind==='five'?380:100;inventory[1]=kind==='five'?4800:1250;shop.pump=1}
  shop.line=line||Flow.blue(kind);
  if(!line&&kind!=='empty'){
   let seconds=Flow.warm(kind);
   for(let i=0;i<seconds*10;i++)stepSim(.1)
  }
 }
 const terminal=createTerminal($('mill'),{
   get:()=>shop,info:()=>({clock:clock,count:team.length,paused,speed,alarm:shop.raiders.length?'土床遇袭':shop.warn?'土床 '+Math.ceil(shop.due)+' s':''}),
   deposit:()=>Forge.deposit(shop),modal:on=>{sheetOpen=on},
   rear:()=>open(shop.raiders.length||shop.warn?'beds':'view'),map:()=>leave(true),
   reset:seedLine,pause:togglePlay,speed:faster
 });
 function open(m){
  if(foundryLive)return;closeHelp();dropBox();view('orbit');workMode=m;
  if(m==='plant'){document.body.classList.remove('indoors');terminal.enter();return}
  terminal.leave();document.body.classList.add('indoors');$('rnview').classList.toggle('active',m!=='plant');$('rnplant').classList.toggle('active',m==='plant');
  for(let a of ['view','beds','exit'])$('v'+a).classList.toggle('active',a===m);
  $('rviews').hidden=$('rcap').hidden=m==='plant';matrix.hidden=m!=='plant';
  let h=m==='view'?['01   /   RECLAIM HUB','复垦区 · 双层前哨','上层指挥与养殖　 /　下层停靠与出击']:m==='beds'?['02   /   SOIL BEDS','土壤培育区','敌机破土后，点红色标记射击。机枪仅覆盖同侧。']:['03   /   HANGAR','下层出击口','前 12 个泊位露天停靠，其余在库内。按 E 框选头像下达指令。'];
  $('rcap').innerHTML=`<div class="en">${h[0]}</div><strong>${h[1]}</strong><span>${h[2]}</span>`;
  loft.set(m);needs=true;p.scrollTop=0;status();paint()
 }
 function leave(cmd){
  terminal.leave();workMode='';document.body.classList.remove('indoors');view(cmd?'cmd':'orbit');camSet=false;loft.sync();refresh()
 }
 let audio4,phase4=0;
 window.addEventListener('pointerdown',()=>{
   if(!audio4&&window.AudioContext)audio4=new AudioContext();
   if(audio4?.state==='suspended')audio4.resume().catch(()=>{})
 },true);
 function warnEar(n){
  if(phase4===n)return;phase4=n;
  if(!n||audio4?.state!=='running')return;
  let at=audio4.currentTime;
  for(let j=0;j<(n===1?2:3);j++){
   let o=audio4.createOscillator(),g=audio4.createGain(),t=at+j*(n===3?.13:.24);
   o.type=n===2?'triangle':'sine';let f=[0,320,126,510][n];
   o.frequency.setValueAtTime(f+j*32,t);o.frequency.exponentialRampToValueAtTime(f*.52,t+.13);
   g.gain.setValueAtTime(.001,t);g.gain.exponentialRampToValueAtTime(.105,t+.018);g.gain.exponentialRampToValueAtTime(.001,t+.16);
   o.connect(g);g.connect(audio4.destination);o.start(t);o.stop(t+.18)
  }
 }
 function status(){
  loft.sync();
  let s=shop,h=totalHeld(),a=s.raiders.length>0,hot=a||s.warn,r=stageDone?'已停机':a?'入侵中 · '+s.raiders.filter(v=>v.hp>0).length+' 台':s.warn?'钻探震动 · '+Math.ceil(s.due)+' s':h?'矿区红灯 · '+h+' 厂':'后场安全';
  if(hot&&!oldwarn){if(speed>1)speed=1;syncStatus();if(!workMode)say('后方出现震动 · G 查看土床')}
  warnEar(a?3:hot?s.due<=12?2:1:0);oldwarn=!!hot;
  for(let id of ['ralarm','rwarn']){$(id).classList.toggle('risk',!!hot);txt(id,id==='ralarm'?'土床 G　'+r:r)}
  if(!workMode)return;
  txt('rm',inventory[1]);txt('rp',inventory[0]);txt('rf',team.length);txt('rtime',time(clock));
  txt('rplay',paused?'继续':'暂停');txt('rspeed',speed+'×');
  txt('rticker',s.log.length?time(s.log[0][0])+'　'+s.log[0][1]:'蠕虫持续掘取物料，记得存入终端。')
 }
 function report(){
  let s=shop,h=totalHeld(),a=s.raiders.length;
  let detail=stageDone?'母机停机，旧厂转为联产。':a?'单轮最多损失 '+c.intrusion.maxLost[s.lock-1]+' 格。点红标射击，每台两发。':s.warn&&s.due<=12?'地面格栅闪烁，准备拦截 '+c.intrusion.size[h-1]+' 台。':s.warn?'土床后方有钻探声。最后 12 秒显示破土口。':h?'井援每 '+c.front.interval[h-1]+' 秒一组。后场预计 '+Math.ceil(s.due)+' 秒后受袭。':'占领首座主厂后，四厂同时亮红灯。';
  return `<div class="block"><div class="rw"><h3>主厂控制</h3><span class="flag ${h&&!stageDone?'signal':''}">${h} / 4　${stageDone?'转运':h?'全区警戒':'未警戒'}</span></div><div class="roster space">${chain.map(a=>`<div class="site4 ${occupied(a)?'mine':''} ${h&&!stageDone?'red':''}"><b>${a.id} <i></i></b>${occupied(a)?'驻 '+postCount(a):a.boot?'复位':'敌方'}</div>`).join('')}</div><p>${detail}</p>${h>=2&&!stageDone?'<p class="gold">每线第 3 次井援带破甲弹，轻机近防可拦截。下批破甲　'+(chain.filter(a=>occupied(a)&&s.deep[a.i]%3===2).map(a=>a.id).join(' / ')||'—')+'</p>':''}</div>`
 }
 function ledger(){
  return `<div class="block"><div class="rw"><h3>最近记录</h3><small>战损 ${sum(shop.lost)} · 出厂 ${sum(shop.made)}</small></div><div class="rlog space">${shop.log.slice(0,5).map(([t,str])=>`<div><b>${time(t)}</b>${str}</div>`).join('')||'<small>等待首张工单</small>'}</div></div>`
 }
 function hubPanel(){
  let s=shop,m=Forge.alive(s),r=Forge.rate(s),bin=Math.floor(s.bin),a=s.bed.filter(x=>x>0);
  let income=`<div class="block"><div class="rw"><h2>复垦终端</h2><span class="flag">${m} / 15 条活虫</span></div>
   <div class="rw space"><div><small>待存入物料</small><div><span class="big">${bin}</span><small> / 240</small></div></div><div style="text-align:right"><small>当前产量</small><div><span class="big teal">${r}</span><small> / 分</small></div></div></div>
   ${bar(pct(s.bin,240))}<div class="col2">${button(s.linked?'自动入账':bin?'存入 '+bin+' 物料':'存入终端','deposit()','main',s.linked||!bin)}${button(s.hand?'手采 · '+Math.ceil(s.hand)+'s':'手采 +20','hand()','',s.hand>0||s.bin>220)}</div>
   <div class="space">${button(s.linked?'自动输送管已接通':'装输送管　'+cost(c.link),"buy('link')",'wide mini',s.linked)}</div>
   <div style="margin-top:6px">${button(s.pump===2?'掘取效率 ×2':'升级掘取 ×'+(1.5+s.pump*.5)+'　'+cost(c.pump[s.pump]),"buy('pump')",'wide mini',s.pump===2)}</div>
   ${a.length?'<p class="gold">'+a.length+' 格正在育虫，最快 '+Math.ceil(Math.min(...a))+' 秒恢复</p>':''}
   </div>`;
  let guns=`<div class="block"><div class="rw"><h3>观景台固定机枪</h3><small>同侧自动拦截</small></div>
  <div class="col2 space">${['左','右'].map((v,i)=>button(v+'机枪 · '+(s.guns[i]===1?'已启用':s.guns[i]?'已关闭':'建造')+'<br><small>'+(s.guns[i]?(s.raiders.length?s.charge[i]>0?'余量 '+Math.ceil(s.charge[i]):'本轮无弹':'每波 2 物料'):cost(c.guns.build))+'</small>',"buy('"+(i?'D':'L')+"')",s.guns[i]===1?'active':'')).join('')}</div>
  <p>破土后各打一轮。友机无法上楼，剩余敌人由玩家处理。</p></div>`;
  let next=`<div class="block"><div class="rw"><h3>下层出击口</h3><small>待命 ${team.filter(u=>u.atHome).length} 台</small></div><div class="space">${button(s.line.nodes.length?'管理车间　·　'+s.line.nodes.length+' 台设备':'布置机器人车间　↗',"open('plant')",'main wide')}</div></div>`;
  return (workMode==='beds'?report()+guns+income:income+next+report()+guns)+ledger()
 }
 function exitPanel(){
  let rs=team.filter(u=>u.atHome);
  return `<div class="block"><div class="rw"><h2>停机坪</h2><small>在棚 ${rs.length} / 全队 ${team.length}</small></div><p>只回收待命且未安装升级的空闲机。拆解仅返还零件。在役上限 36 台。已出机的去向在中控手动修改。</p><div class="space col2">${button('前往工厂',"open('plant')") + button('编队指派','leave(true)','main')}</div></div>
  <div class="block"><div class="rw"><h3>解体工位</h3><small>物料不返还</small></div>
   ${rs.map(u=>`<div class="rw space"><span>#${u.id}　${models[u.t].short} <small>${u.sync?'升级':u.repair?'检修':'待命'}</small></span>${button('拆解 +'+c.scrap[u.t]+' 件','scrap('+u.id+')','mini',u.sync||u.target||u.repair)}</div>`).join('')||'<p>尚无机体停靠</p>'}</div>${report()+ledger()}`
 }
 function labels(){
  if(workMode==='plant'){out.innerHTML='';return}
  let s=shop,html='';
  if(workMode==='beds'){
   for(let r of s.raiders)if(r.hp>0&&s.raidTime>=r.ready){
    let [x,y]=loft.project(r.x,1.2,r.z);
    html+=`<button class="enemy4" data-foe="${r.j}" style="left:${x}px;top:${y-20}px">◎　${r.eating?'啃食 '+Math.ceil(7-r.eating)+'s':'拦截'}<i style="width:${r.hp/32*100}%"></i></button>`
   }
   if(!s.raiders.length)for(let [i,p] of s.bed.entries())if(p>0){let [x,z]=Forge.cell(i),[left,top]=loft.project(x,.87,z);html+=`<span class="tag4" style="left:${left}px;top:${top}px">育成 ${Math.ceil(p)}s</span>`}
  }else if(workMode==='view'){
   for(let [x,y,z,name] of [[0,6.9,-4,'上层　指挥 / 土床'],[0,-3,-17,'下层　出击坪']]){
    let [left,top]=loft.project(x,y,z);html+=`<span class="tag4" style="left:${left}px;top:${top}px">${name}</span>`
   }
  }
  if(out.dataset.render!==html){out.innerHTML=html;out.dataset.render=html}
 }
 function paint(){
  if(!workMode)return;if(workMode==='plant'){terminal.render();return}
  if(!stall){
   let h=workMode==='exit'?exitPanel():hubPanel();
   if(p.dataset.html!==h){let y=p.scrollTop;p.innerHTML=h;p.dataset.html=h;p.scrollTop=y}
   
  }
  labels();status();needs=false;accum=0
 }
 function draw(dt){if(workMode==='plant'){terminal.render();return}accum+=dt;if(workMode!=='plant')loft.render(dt);if(needs||accum>.13)paint();else if(workMode!=='plant')labels()}
 function buy(k){
  if(!Forge.make(shop,k))say('库存不足，先存入物料或回收零件');
  paint()
 }
 function scrap(i){let u=team.find(b=>b.id===i);if(u&&!u.repair)removeUnit(u,true);paint()}
 function deposit(){let n=Forge.deposit(shop);if(n)Forge.msg(shop,'存入 '+n+' 物料');paint()}
 function hand(){Forge.hand(shop);paint()}
 function help(){modal('复垦区操作','<p>上层土床旁共有六处破土口。收到预警后按 G，点红色敌标射击，每台两发。机枪可协助防守。拖空白处转动，滚轮缩放。</p><p>T 进入车间，拖放设备、接带、打开设备开关、设置出口。E 在中控框选机队、左键选厂区指派。战损只回收残件。</p>')}
 function presets(){modal('推演预设','<p>将重置本轮进度。袭击档直接进入最后 8 秒预警，主厂各一中一重，机枪初始未建。</p><div class="split">'+[1,2,3,4].map(n=>button(n+' 厂 · '+(n+1)+' 台偷袭','demo('+n+')','wide')).join('')+'</div><hr>'+button('车间 · 四个出口','demo(5)','wide')+button('空白车间 · 新战役','demo(0)','wide action'))}
 function demo(i){
  closeHelp();seedLine(i===5?'duo':'empty');
  if(i&&i<=4){
   inventory[0]=50;inventory[1]=640;shop.linked=true;shop.pump=1;
   for(let a of [D,C,B,A].slice(0,i)){presetPlant(a);plantLoss(a);putBot(a,2,0);putBot(a,1,1)}
   shop.h=i;shop.due=8;shop.warn=true;Forge.msg(shop,'演练 · 后方震动');open('beds')
  }else open('plant')
 }
 function shoot(id){if(!paused&&workMode==='beds'&&Forge.shoot(shop,id)){needs=true;paint()}}
 out.addEventListener('pointerdown',e=>{let v=e.target.closest('[data-foe]');if(v){e.preventDefault();shoot(+v.dataset.foe)}});
 let input=$('rinput');
 input.onpointerdown=e=>{pointer={x:e.clientX,y:e.clientY,d:0};input.setPointerCapture(e.pointerId)};
 input.onpointermove=e=>{if(pointer){let dx=e.clientX-pointer.x,dy=e.clientY-pointer.y;pointer.d+=Math.hypot(dx,dy);pointer.x=e.clientX;pointer.y=e.clientY;loft.drag(dx,dy)}};
 input.onpointerup=e=>{if(pointer&&pointer.d<6&&workMode==='beds'){
  let nearest=shop.raiders.map(r=>{let [x,y]=loft.project(r.x,1.2,r.z);return [Math.hypot(x-e.clientX,y-e.clientY),r]}).filter(p=>p[0]<47&&p[1].hp).sort((a,b)=>a[0]-b[0])[0];if(nearest)shoot(nearest[1].j)
 }pointer=null};
 input.onpointercancel=()=>pointer=null;input.onwheel=e=>loft.zoom(e.deltaY);
 p.onpointerdown=()=>stall=true;window.addEventListener('pointerup',()=>stall=false,true);window.addEventListener('blur',()=>{stall=false;pointer=null});
 window.addEventListener('keydown',e=>{
  if(!workMode||e.repeat)return;
  if(sheetOpen){if(e.code==='Escape')closeHelp();return}
  if(e.code==='KeyE')leave(true);if(e.code==='KeyG')open('beds');if(e.code==='KeyT')open('plant');if(e.code==='Escape')leave(false);
  if(e.code==='Space'){e.preventDefault();togglePlay();status()}
 });
 return {status,draw,loft,open,leave,terminal,seedLine,buy,scrap,deposit,hand,help,presets,demo,shoot,pause(){togglePlay();status()},fast(){faster();status()}}
})();
view('orbit');
if(location.hash==='#boss')ZUI.open(false);else if(location.hash==='#home')ShopUI.open('view');else if(location.hash!=='#mine'){ShopUI.seedLine(location.hash==='#new'?'empty':location.hash==='#demo'?'duo':location.hash==='#five'?'five':'bridge');ShopUI.open('plant')}
tick(last);$('load').style.display='none'
