const ZUI=(()=>{
 let gfx,s,linked=false,live=false,playing=false,n=1,loadP1=0,demo={sealed:false,furnace:false,dry:false},keys={},speed=1,
 t=0,az=0,el=.56,distance=77,centre=V(0,6,0),viewId=0,pointer,watch,stamp=-1,painted='',cut=0;
 let ac,audible=false,lastTone=0,lastGate=false,lastWing=0;
 function audio(){
  audible=!audible;
  if(audible){try{ac=ac||new (window.AudioContext||window.webkitAudioContext)();ac.resume();tone(440,.09)}catch{audible=false}}
  txt('zsound',audible?'音效开':'音效关')
 }
 function tone(f,len=.13,delay=0,v=.052,form='sine'){
  if(!ac||!audible)return;
  let o=ac.createOscillator(),g=ac.createGain(),t=ac.currentTime+delay;
  o.type=form;o.frequency.setValueAtTime(f,t);o.frequency.exponentialRampToValueAtTime(f*.66,t+len);
  g.gain.setValueAtTime(.0001,t);g.gain.linearRampToValueAtTime(v,t+.01);g.gain.exponentialRampToValueAtTime(.0001,t+len);
  o.connect(g);g.connect(ac.destination);o.start(t);o.stop(t+len+.03)
 }
 function ear(){
  if(lastTone!==s.action.id){
   lastTone=s.action.id;let k=s.action.kind;
   if(k==='wave'||k==='double'){tone(105,.57,0,.14,'triangle');if(k==='double')tone(105,.42,.32,.12,'triangle')}
   if(k==='front'||k==='current')tone(k==='front'?74:845,.56,0,.13,'triangle');
   if(k==='flood'){for(let i=0;i<3;i++)tone(150+i*48,.47,i*.38,.11,'triangle')}
   if(['press','aim','second'].includes(k)){tone(190,.16);tone(155,.29,.25)}
   if(k==='low'||k==='high')tone(k==='low'?135:600,.64);
   if(k==='drop'){tone(240,.55);tone(109,1,.41,.14,'triangle')}
   if(k==='clamp'||k==='sweep'||k==='won')tone(86,.86,0,.18,'triangle')
  }
  if(s.door&&!lastGate)tone(390,.48,0,.05,'triangle');lastGate=s.door;
  let m=s.air.find(x=>x.mode==='lock'&&x.id!==lastWing&&s.t-x.t<.24);
  if(m){tone(1350,.35);lastWing=m.id}
 }
 const menu=$('zp'),camNames=['全厅','母机','北闸','顶窗','俯视'],names={wake:'母机自检',press:'压装',second:'反手压装',low:'低扫预警',high:'高扫预警',sweep:'扫臂',open:'回正开腹',clamp:'砧口夹持',shift:'机械换挡',flood:'全场蓄电',current:'持续放电',wave:'单波蓄力',double:'双波蓄力',front:'冲击波',aim:'就近重砸',drop:'双炉坠落',lost:'已撤退',won:'已停机'};
 const note={wake:'黄线内集结，观察黄黑检修砧',press:'引到黄黑砧，红圈定住后横移',second:'第二臂落下，继续移动',low:'去外圈高台',high:'回内圈低地',open:'核心暴露，全力输出',clamp:'压臂已锁，后续招式取消',shift:'收臂转阶段',flood:'外环也导电 · 起跳过早会在放电中落地',current:'保持离地 · 判定持续 0.66 秒',wave:'看橙环靠近再跳',double:'准备连续跳两次',front:'跨过橙环',aim:'最近玩家被锁定，等红圈再躲',drop:'已切断供机，等待炉斗落下'};
 function button(text,call,cls='',dis=false){return btn(text,'ZUI.'+call,cls,dis)}
 function cam(i){
  viewId=i;
  let [a,b,d,x,y,z]=[[.13,.61,78,0,6,0],[-.41,.29,41,0,9,0],[.15,.48,36,0,5,-35],[0,-1.12,23,0,30,6],[0,1.553,115,0,0,0],[0,1.19,110,0,1,0],[.32,.72,39,0,0,0]][i];
  az=a;el=b;distance=d;centre.set(x,y,z);
  $('zcam').innerHTML=camNames.concat(live?['战术','跟随']:[]).map((v,j)=>button(v,'cam('+j+')',i===j?'active':'')).join('')
 }
 function projection(){
  let c=gfx.cam,small=W<=720;
  let a=centre.clone();
  if(viewId===6&&s){let p=s.team[s.focus];a.set(p.x,Zero.deck(p),p.z)}
  let sc=small?(live?Math.max(1,1.08*H/W):Math.max(1.25,.75*H/W)):Math.max(1,1.19*H/(W-(live?0:270)));
  if([1,2,3,6].includes(viewId))sc=small?1.33:1;
  c.position.set(Math.sin(az)*Math.cos(el),Math.sin(el),Math.cos(az)*Math.cos(el)).multiplyScalar(distance*sc).add(a);
  c.lookAt(a);c.aspect=W/H;c.clearViewOffset();
  c.setViewOffset(W,H,!live&&!small?132:0,!live&&small?H*.18:0,W,H);c.updateProjectionMatrix();c.updateMatrixWorld();
 }
 function layout(){
  $('zero').classList.toggle('fighting',live);$('zp').hidden=$('ztitle').hidden=live;
  for(let id of ['zread','zstats','zcbtns'])$(id).hidden=!live;
  $('zveil').hidden=true;$('zmap').textContent=live?'↑ 撤回矿区':linked?'↑ 返回矿区':'↑ 进入矿区';
  $('ztag').innerHTML='';painted='';stamp=-1;keys={};pointer=null;
 }
 function options(){return linked?mineLoad():{...demo}}
 function packs(){return linked?localCrew:[{items:ZRules.looseItems.slice(0,loadP1).map(o=>o.id)}]}
 function actor(){return s.team[s.focus]}
 function pilot(i){if(!live||i>=s.n||s.finished)return;s.focus=i;keys={};stamp=-1}
 function jump(){if(playing&&Zero.jump(s)){actor().auto=false;stamp=-1;tone(350,.12)}}
 function setLoad(d){if(linked)return;loadP1=clamp(loadP1+d,0,10);lobby()}
 function lobby(){
  if(linked&&zSave.dead){result();return}
  live=false;playing=false;layout();
  let opt=options();s=Zero.fresh(n,opt,packs());let count=actor().pack.items.length;
  if(!linked){for(let i=0;i<4;i++)Zero.add(s,false,i);
  for(let i=0;i<2;i++){let b=Zero.add(s,true);b.x=i?23:-23;b.y=i?10:11;b.z=i?-7:3}}
  let rows=[
    ['A',linked?'西南角散落物':'P1 个人背包',linked?'回厂逐枚拾取':'模拟拾取 · '+count+' 枚',!!count,'#ffc06a'],
    ['B','冷热调温站',opt.dry?'已排水 · 就近重砸':'有积水 · 全场导电',opt.dry,'#7ae0ff'],
    ['C','双炉精炼厂',opt.furnace?'双链已断 · 25% 坠炉':linked&&zSave.bits?'尚余一链':'炉斗锁定',opt.furnace,'#ff996a'],
    ['D','机件装配厂',opt.sealed?'地面封闸 · 影螳仍入场':'供机正常 · 地面上限 30',opt.sealed,'#8cf6cc']];
  menu.innerHTML='<h2>'+(linked?'矿区联动':'试战整备')+'</h2><p>'+(linked?'取用上层进度，开战后锁定本轮。':'试战可调 P1 物品与三处设施。')+'</p><div class="zsub"><span>行动人数</span><span>'+(n>1?'含 '+(n-1)+' 名模拟队友':'单人')+'</span></div><div id="zcount">'+[1,2,3,4].map(i=>button(i+' 人','party('+i+')',i===n?'active':'')).join('')+'</div><div class="zsub"><span>工厂联动</span><span>'+(linked?'实况':rows.slice(1).filter(x=>x[3]).length+' / 3 处设施')+'</span></div><div id="zsites">'+rows.map(([id,title,txt,on,c],i)=>'<button class="zsite '+(on?'selected':'')+'" onclick="ZUI.change('+i+')"><b style="color:'+c+'">'+id+'</b><span>'+title+'<small>'+txt+'</small></span>'+(linked?'↗':i?'<i></i>':'<strong style="margin-left:auto">＋</strong>')+'</button>').join('')+'</div>'+
  (linked?'<div class="zsub">个人物品由各角色保管 · 数字键切换</div>':
  '<div class="zrow" style="margin-top:8px">'+button('− 1','setLoad(-1)','',!count)+button('+ 1','setLoad(1)','',count===10)+button('清空','preset(false)')+button('全准备','preset(true)')+'</div>')+
  button('开始战斗　↗','start()','gold wide')+'<p style="margin-top:7px">默认自动走位和攻击。WASD 接管，空格起跳。</p>'+
  (linked?button('返回井口 · 查看四厂','leave(true)','wide'):'<div class="ztest">片段试演　/　可随时接管<div class="zgrid">'+['Ⅱ　带水电击','Ⅱ　排水重砸','30 ＋ 5 满场','双炉终结','Ⅲ　跳跃单波','Ⅲ　跳跃双波'].map((x,i)=>button(x,'start('+(i+1)+')')).join('')+'</div></div>');
 }
 function open(useMine=false){
  if(useMine&&!zSave.dead&&(!ready()||pass.at!=='lift'||pass.journey))return fieldMenu();
  closeHelp();view('orbit');foundryLive=true;linked=useMine;moveKeys={};
  document.body.classList.add('zlive');$('stage').style.width='100%';$('stage').style.height='100%';
  if(!gfx)gfx=buildZero();
  R.shadowMap.needsUpdate=true;
  cam(0);if(useMine&&zSave.dead){live=false;layout();s=Zero.fresh(n,mineLoad(),localCrew);s.hp=0;s.cast=zSave.cast||0;s.finished='won';s.action.kind='won';result(true)}else lobby();
  frame(0)
 }
 function back(){
  foundryLive=false;live=false;playing=false;keys={};document.body.classList.remove('zlive');
  $('zveil').hidden=true;R.shadowMap.needsUpdate=true;view('orbit');showField();renderSim();updateInfo()
 }
 function leave(menu=true){if(live&&!s.finished)return abort(true);back();if(menu)fieldMenu()}
 function change(i){
  if(linked){back();fieldInspect('ABCD'[i]);return}
  if(!i)return setLoad(loadP1===10?-10:1);
  let k=['','dry','furnace','sealed'][i];demo[k]=!demo[k];lobby()
 }
 function preset(v){if(linked)return;loadP1=v?10:0;demo={dry:v,furnace:v,sealed:v};lobby()}
 function party(i){n=i;lobby()}
 function start(clip=0){
  if(linked&&(!ready()||pass.at!=='lift'||pass.journey||zSave.dead||clip))return;
  let o=options();
  if(clip===1||clip===2)o.dry=clip===2;
  if(clip===3)o.sealed=false;if(clip===4)o.furnace=true;
  s=Zero.fresh(n,o,packs());cut=clip;lastTone=0;speed=1;live=true;playing=true;layout();
  if(clip){
   s.team.forEach((p,i)=>{p.x=i*3;p.z=22});
   s.t=6;s.hp=s.max*.64;s.phase=2;s.seq=1;
   if(clip===1||clip===2){
    s.seq=0;Zero.next(s);actor().auto=false;
   }else if(clip===3){
    for(let j=0;j<30;j++){let b=Zero.add(s,false,j);Object.assign(b,Zero.polar((j%15)*.15-1.07,32+Math.floor(j/15)*4))}
    for(let i=0;i<5;i++)Zero.add(s,true);s.choice='hold';s.seq=1;let a=Zero.cue(s,'press',3,s.team[0]);a.tracking=1.6;a.side=-1;
   }else if(clip>=5){
    s.hp=s.max*.343;s.phase=3;s.seq=clip===6?4:0;
    s.team.forEach(p=>p.z=26);actor().auto=false;
    Zero.next(s)
   }else{
    s.hp=s.max*.268;s.phase=3;Zero.cue(s,'open',3)
   }
   s.normal=s.max-s.hp;
  }
  if(clip)s.phaseLog=[{at:s.t,form:ZRules.phases[s.phase-1].form}];
  s.formCursor=0;sendForm();
  cam(clip===4?0:5);if(clip>=5||clip===1){distance=99;el=1.03;centre.z=4}frame(0)
 }
 function aim(){let q=['smart','boss','adds','hold'];s.choice=q[(q.indexOf(s.choice)+1)%4];stamp=-1}
 function pause(){if(live&&!s.finished){playing=!playing;stamp=-1}}
 function fast(){speed=({1:2,2:4,4:.5,.5:1})[speed];stamp=-1}
 function auto(){actor().auto=!actor().auto;actor().goal=null;stamp=-1}
 function emp(point){if(playing&&Zero.emp(s,s.focus,point))stamp=-1}
 function dash(){if(playing)Zero.dash(s)}
 function pop(body){playing=false;keys={};$('zveil').hidden=false;$('zres').innerHTML=body}
 function resume(){$('zveil').hidden=true;playing=watch&&live&&!s.finished;stamp=-1}
 function abort(exit=false){
  if(s.action.kind==='drop')return;
  watch=playing;pop('<h2>撤回候梯间？</h2><p>本轮母机生命与场内敌人重置。'+(linked?'已用爆弹不会补充，排水阀和断链状态保留。':'独立试战不消耗矿区物资。')+'</p><div class="zrow">'+button('继续战斗','resume()','gold')+button('确认撤离','quit('+exit+')')+'</div>')
 }
 function quit(exit){
  live=false;if(exit){back();fieldMenu()}else {lobby();cam(0)}
 }
 function help(){
  if(!$('zveil').hidden)return;
  watch=playing;pop('<h2>零号母机 · 机制试验</h2><p><strong>Ⅰ　压装　100 → 70%</strong><br>黄黑砧上等落点变红后撤步，可夹住压臂 6 秒。低扫去外圈，高扫回内圈。</p><p><strong>Ⅱ　赶产　70 → 35%</strong><br>全场持续导电 0.66 秒，砧与外环都带电。要躲开必须让双脚在整段放电期间离地超过 0.45 米。B 厂转阀排水后，同一次起手改砸最近玩家。</p><p><strong>Ⅲ　紧急返工　35 → 0%</strong><br>先单波后双波，每组后接双砸。看橙色波前接近再按空格，双波间隔 1.65 秒。冲刺不能免疫电击或冲击波。C 双链均断后，余血 25% 自动坠炉。</p><p>紫色立方体是影螳，落点紫圈。上限 5 只，与北闸 30 台追兵分开。D 封闸只停地面。</p><p>数字键切换模拟角色。WASD 移动，空格跳，Shift 冲刺。Q 向母机投 1 枚，右键指向落点投掷，可清杂或落空。物品从当前角色背包扣。F 切目标，P 暂停。电击与波次试演默认手动跳跃。</p>'+button('明白了','resume()','gold wide'))
 }
 function claim(){
  if(linked&&!zSave.chip&&zSave.dead){zSave.chip=true;window.dispatchEvent(new CustomEvent('noctis:chip',{detail:{route:'Titan'}}))}
  txt('zclaim','已签收 · 土卫六航点点亮');$('zclaim').disabled=true
 }
 function exitWin(){
  let yes=linked;back();if(yes){paused=false;speed=1;overview('cargo');say('母机停机 · 机队转为地表运输，签收台可从井底入口返回。')}else fieldMenu()
 }
 function result(returning=false){
  let win=s.finished==='won',pct=k=>(s[k]/s.max*100).toFixed(1)+'%';
  if(win&&linked&&!zSave.dead){
   zSave.dead=true;zSave.cast=s.cast;finish();window.dispatchEvent(new CustomEvent('noctis:press-offline',{detail:{...s.opt}}))
  }
  let stats='<div class="zgrid">'+[['本轮用时',s.t.toFixed(1)+' s'],['清除追兵与影螳',s.ko],['常规伤害'+(cut?'（含预置）':''),pct('normal')],['爆弹 / 坠炉',pct('bonus')+' / '+pct('finisher')]].map(([k,v])=>'<div>'+k+'<b>'+v+'</b></div>').join('')+'</div>';
  pop('<div class="mono">'+(linked?'EXPEDITION':'SIMULATION')+'　 /　 UNIT 000</div><h2>'+(win?(s.cast?'双炉坠落 · 母机停机':'零号母机已停机'):'小队失去行动能力')+'</h2>'+(returning?'':stats)+
   (linked&&win?'<p>供机、巡逻和反攻已停止。地表转运已开启，物流芯片可在这里补领。</p><button id="zclaim" class="wide" onclick="ZUI.claim()" '+(zSave.chip?'disabled':'')+'>'+(zSave.chip?'已签收 · 土卫六航点点亮':'签收物流芯片')+'</button>':'<p>'+(linked?'消耗已计入各自背包。重开时重新读取 D 厂状态。':'本次为独立推演，矿区进度不变。')+'</p>')+
   '<div class="zrow">'+((linked&&win)?'':button('返回整备','quit(false)','gold'))+button(linked&&win?'查看地表转运':'返回矿区','exitWin()',linked&&win?'gold':'')+'</div>')
 }
 function ui(){
  let a=s.action,t=Math.max(0,a.end-s.t),k=a.kind,pc=s.hp/s.max*100,p=actor();
  txt('zphase','零号母机　'+['','Ⅰ 压装','Ⅱ 赶产','Ⅲ 紧急返工'][s.phase]);txt('zlife',pc.toFixed(1)+'%');
  $('zfill').style.width=pc+'%';$('zfmark').classList.toggle('cut',s.opt.furnace);$('zfmark').hidden=!s.opt.furnace;
  let tip=note[k]||(k==='sweep'?(a.high?'进内圈':'上外环'):'');
  if(['press','aim','second'].includes(k))tip=(s.t-a.start<a.tracking?'跟踪 P':'锁定 P')+(a.who+1)+' · '+(s.t-a.start<a.tracking?'等红圈再撤':'横移离开红圈');
  let eta=Zero.crossing(s,p);
  if(k==='front')tip=Number.isFinite(eta)?('P'+(p.id+1)+' · '+(eta>.58?'波前约 '+eta.toFixed(2)+' s 抵达':eta>.13?'现在跳！':'波前经过')):'波前已过';
  if(k==='flood')tip=t>.25?'全场导电 · 留到最后一刻再跳':'立即起跳';
  if(k==='shift')tip='形态 '+a.to+' · '+(a.to===2?(s.opt.dry?'就近重砸':'全场蓄电'):'先躲冲击波');
  txt('zcue',names[k]+'　'+t.toFixed(1)+' s　'+tip);
  let ui='<div class="zrow"><b>'+(cut?'片段试演':linked?'矿区联动':'独立试战')+'</b><span>'+s.t.toFixed(1)+' s</span></div>'+
  '<div class="zrow">地面追兵<span style="color:#ff9768">'+s.ground.length+' / 30</span></div><div class="zrow">影螳<span style="color:#e7acff">'+s.air.length+' / 5</span></div><p>'+
  (s.opt.sealed?'D 闸封闭':s.door?'北闸鸣笛 · 追兵入场':'北闸 '+Math.ceil(s.groundAt-s.t)+' s')+'　顶隙 '+Math.ceil(s.airAt-s.t)+' s<br>'+
  (s.opt.dry?'B 已排水':'B 水路连通')+'　'+(s.opt.furnace?'C 炉待投':'C 炉锁定')+'</p><p>'+s.events[0].str+'</p>';
  $('zstats').innerHTML=ui;
  let units=s.team.map(p=>'<button onclick="ZUI.pilot('+p.id+')" class="'+(p.id===s.focus?'active':'')+'">P'+(p.id+1)+' · '+(p.hp?p.hp+' HP':'倒地')+'</button>').join('');
  if($('zplayer').dataset.html!==units){$('zplayer').innerHTML=units;$('zplayer').dataset.html=units}
  let height=Zero.height(p,s.t),remain=ZRules.jump.rearm-(s.t-p.jumpAt);
  txt('zjump',height>0?'离地 '+height.toFixed(1)+' m':remain>0?'落地':'跳跃');
  $('zjump').disabled=remain>0||p.hp<=0||k==='wake'||k==='drop';
  txt('zauto',p.auto?'自动走位':'手动走位');$('zauto').classList.toggle('active',p.auto);
  txt('zfire',({smart:'智能攻击',boss:'母机优先',adds:'清群优先',hold:'停止攻击'})[s.choice]);
  txt('zemp','P'+(s.focus+1)+' 爆弹 × '+p.pack.items.length);$('zemp').disabled=!p.pack.items.length||p.empCD>0||k==='wake'||k==='drop'||p.hp<=0;
  txt('zdash',p.cd>.01?p.cd.toFixed(1)+' s':'冲刺');txt('zpause',playing?'暂停':'继续');txt('zspeed',speed+'×')
 }
 function tags(){
  let out='',c=gfx.cam;
  function pos(v,label,color){
   let p=v.project(c),x=(p.x+1)*W*.5,y=(1-p.y)*H*.5-13;
   if(p.z>1||p.z<0||x<22||x>W-22||y<62||y>H-51)return;
   out+='<span style="left:'+x+'px;top:'+y+'px;color:'+color+'">'+label+'</span>'
  }
  if(live){
   s.team.forEach(p=>pos(V(p.x,Zero.deck(p)+3+Zero.height(p,s.t),p.z),'P'+(p.id+1)+(p.hp?'':' · 倒地'),p.id!==s.focus?'#fff':'#8effdc'));
   for(let b of s.air)if(b.mode==='lock'||b.mode==='dive')pos(V(b.x,b.y+1,b.z),'影螳 → P'+(b.target+1),'#fdbaff');
   if(s.door)pos(V(0,10,-39),'追兵即将入场','#ff9464')
  }else if(viewId===4||viewId===2){
   pos(V(0,10,-39),'D　唯一供机闸','#ffbe7b');pos(V(0,5,37),'候梯间','#fff');
   for(let p of Zero.traps)pos(V(p.x,1,p.z),'检修砧','#ffc86d')
  }
  if(painted!==out){$('ztag').innerHTML=out;painted=out}
 }
 function sendForm(){
  while(s.formCursor<s.phaseLog.length){
   let h=s.phaseLog[s.formCursor++];
   window.dispatchEvent(new CustomEvent('noctis:phase',{detail:{from:0,to:s.phase,swap:0,cutAction:null,...h,linked,clip:cut}}))
  }
 }
 function frame(dt){
  if(!foundryLive)return;
  if(!document.hidden&&(!live||playing))t+=dt;
  if(live&&playing&&!document.hidden){
   let dx=(keys.KeyD?1:0)-(keys.KeyA?1:0),dz=(keys.KeyS?1:0)-(keys.KeyW?1:0);
   let input={x:Math.cos(az)*dx+Math.sin(az)*dz,z:-Math.sin(az)*dx+Math.cos(az)*dz};
   for(let todo=dt*speed;todo>1e-7&&!s.finished;){
    let d=Math.min(1/60,todo);Zero.step(s,d,input);sendForm();if(linked)stepSim(d);todo-=d
   }
   if(s.action.kind==='drop'&&!s.cameraCut){s.cameraCut=true;speed=1;cam(0);centre.set(0,14,0);distance=64;az=-.26;el=.28}
   ear();if(s.finished){ui();result()}
  }
  projection();gfx.pose(s,t);tags();
  if(live&&(stamp<0||t-stamp>.09)){ui();stamp=t}
  R.shadowMap.needsUpdate=true;R.render(gfx.hall,gfx.cam)
 }
 function controls(e){
  if(!foundryLive)return;
  e.stopImmediatePropagation();let k=e.code;
  if(e.type==='keyup'){keys[k]=false;return}
  if(k==='Space')e.preventDefault();
  if(e.repeat)return;
  if(!$('zveil').hidden){if(k==='Escape'&&!s.finished)resume();return}
  if(k==='Escape')return live?abort():leave();
  if(!live)return;
  keys[k]=true;if(['KeyA','KeyW','KeyS','KeyD'].includes(k)){actor().auto=false;actor().goal=null}
  if(k==='Space')jump();if(k==='ShiftLeft'||k==='ShiftRight')dash();if(/^Digit[1-4]$/.test(k))pilot(Number(k.at(-1))-1);if(k==='KeyP')pause();if(k==='KeyQ')emp();if(k==='KeyF')aim()
 }
 window.addEventListener('keydown',controls,true);window.addEventListener('keyup',controls,true);
 window.addEventListener('blur',()=>{keys={};pointer=null});
 function ptr(e){
  if(!foundryLive||e.target!==canvas)return;e.preventDefault();e.stopImmediatePropagation();
  if(e.type==='pointerdown'){pointer={x:e.clientX,y:e.clientY,w:0};canvas.setPointerCapture(e.pointerId);return}
  if(e.type==='wheel'){distance=clamp(distance*Math.exp(e.deltaY*.001),13,176);return}
  if(!pointer)return;
  let dx=e.clientX-pointer.x,dy=e.clientY-pointer.y;
  if(e.type==='pointermove'){
   pointer.x=e.clientX;pointer.y=e.clientY;pointer.w+=Math.hypot(dx,dy);
   az-=dx*.006;el=clamp(el+dy*.006,viewId===3?-.69:.14,1.565)
  }else{
   if(e.type==='pointerup'&&pointer.w<5&&playing&&live){
    let r=new T.Raycaster();r.setFromCamera({x:e.clientX/W*2-1,y:1-e.clientY/H*2},gfx.cam);
    let p=r.ray.intersectPlane(new T.Plane(Y,0),V());
    if(e.button===2){
     let mob=s.air.find(b=>r.ray.distanceToPoint(V(b.x,b.y,b.z))<1.56);
     if(mob)emp(mob);
     else if(r.ray.intersectsBox(new T.Box3(V(-5.9,0,-5.9),V(5.9,16,5.9))))emp();
     else if(p){for(let i=0;i<4;i++)r.ray.intersectPlane(new T.Plane(Y,-Zero.deck(p)),p);emp(p)}
    }else if(p){let b=actor();b.auto=false;b.goal=p;Zero.move(p,0,0,0)}
   }
   pointer=null
  }
 }
 for(let ev of ['wheel','pointerdown','pointermove','pointerup','pointercancel'])window.addEventListener(ev,ptr,{capture:true,passive:false});
 return {open,leave,cam,frame,audio,setLoad,pilot,jump,change,preset,party,start,auto,aim,dash,emp,pause,speed:fast,abort,quit,resume,help,claim,exitWin,get gfx(){return gfx},get state(){return s}}
})();
fieldKit=fieldMounts();showField();
if(location.hash!=='#mine')ZUI.open(false);
