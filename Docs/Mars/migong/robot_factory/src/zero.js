// Chamber coordinates: horizontal X,Z. Height Y is derived from the annular deck.
// Deterministic combat model. No DOM, renderer or timer dependency.
const ZRules={
 version:3, radius:42, boundary:40.9, turntable:8, exclusion:8.8, bank:[27,34,2.8],water:.16,
 jump:{duration:.96,peak:1.65,rearm:1.06},
 field:{tell:3.1,live:.66,height:.45,damage:26},
 ring:{tell:1.35,origin:8,speed:14,halfWidth:.8,height:.55,damage:23,end:42,gap:1.65},
 phases:[
  {id:1,form:'Phase01',press:3,track:1.6,recovery:3,trap:6,swap:0,groundSpeed:1},
  {id:2,form:'Phase02',press:2.48,track:1.28,recovery:2.1,trap:4.5,swap:1.6,groundSpeed:1.13},
  {id:3,form:'Phase03',press:2.05,track:1.02,recovery:1.35,trap:3.2,swap:1.2,groundSpeed:1.23}],
 anvils:[[-20,8.3],[20,8.3]], catchR:3.2, entrance:[0,37], door:[0,-40], vents:[[-28,-28],[28,-28],[39,6],[-39,6]],
 ground:{cap:30,first:17,interval:[13,12,11,10],batch:[5,5,6,7],cue:3},
 air:{cap:5,first:12,interval:[17,15,13,11],batch:1,lock:1.55,dive:.68,radius:2.55},
 hp:12000, extra:.55, threshold:[.70,.35],meltdown:.25,emp:.025,looseItems:Array.from({length:10},(_,j)=>({id:'EMP_'+String(j+1).padStart(2,'0'),offset:[(j%5-2)*1.32,.06,j<5?-1.06:1.06]})),armour:.35,
 speeds:{walk:7,auto:6.3,dash:20},cooldown:3,comboGap:1.48,
 moves:{press:[3,22,4.5],low:[3.65,14,29],high:[2.95,14,27],aim:[2.6,22,6],second:[1.48,22,4.5]},
 origin:[0,-146,-46],spawnHP:100,sequence:[['press','low','open'],['flood','open','press','high','open','press','low','open'],['wave','press','second','open','double','press','second','open']],
 mineInserts:{A:[-67,0,-8.5],B:[0,0,-23],C:[-32,0,-21],D:[3.5,0,-25]},
 anchorsUE:'cm: (-100*z,100*x,100*y) after adding origin'
};
const Zero=(()=>{
 const K=ZRules,dist=(a,b)=>Math.hypot(a.x-b.x,a.z-b.z),rad=p=>Math.hypot(p.x,p.z),cap=(x,a,b)=>Math.min(b,Math.max(a,x));
 function near(list,p){return list.reduce((a,b)=>dist(p,a)<dist(p,b)?a:b)}
 const traps=K.anvils.map(([x,z])=>({x,z}));
 const deck=p=>cap((rad(p)-27)/7,0,1)*2.8;
 function elevation(age){
  let u=cap(age/K.jump.duration,0,1);
  return 4*K.jump.peak*u*(1-u)
 }
 function height(p,t){return elevation(t-p.jumpAt)}
 function jump(s,i=s.focus){
  let p=s.team[i];
  if(!p||!p.hp||s.finished||['drop','wake'].includes(s.action.kind)||s.t-p.jumpAt<K.jump.rearm)return false;
  p.jumpAt=s.t;return true
 }
 const waveR=(a,t,j=0)=>K.ring.origin+(t-a.start-j*K.ring.gap)*K.ring.speed;
 function crossing(s,p){
  let a=s.action,w=K.ring;
  if(a.kind==='wave'||a.kind==='double')return a.end-s.t+(rad(p)-w.origin)/w.speed;
  if(a.kind==='front'){
   for(let j=0;j<a.count;j++){
    let v=(rad(p)-waveR(a,s.t,j))/w.speed;
    if(v>=-w.halfWidth/w.speed)return v
   }
  }
  return Infinity
 }
 const polar=(a,r)=>({x:Math.sin(a)*r,z:Math.cos(a)*r}),theta=p=>Math.atan2(p.x,p.z);
 const alive=s=>s.team.filter(p=>p.hp>0);
 function move(p,x,z,d){
  let l=Math.hypot(x,z)||1;p.x+=x/l*d;p.z+=z/l*d;
  let r=rad(p)||.001,k=cap(r,K.exclusion,K.boundary)/r;p.x*=k;p.z*=k;
 }
 function towards(p,q,d){
  let x=q.x-p.x,z=q.z-p.z;
  if(rad(p)<10&&x*p.x+z*p.z<0){let u=(x*p.z-z*p.x>=0?1:-1);x=p.z*u;z=-p.x*u}
  move(p,x,z,Math.min(dist(p,q),d));
 }
 const nextPhase=s=>s.hp<=s.max*K.threshold[1]?3:s.hp<=s.max*K.threshold[0]?2:1;
 function tell(s,str){s.events.unshift({t:s.t,str});s.events.length=Math.min(s.events.length,14)}
 function cue(s,type,len,p){
  s.action={kind:type,start:s.t,end:s.t+len,time:len,id:++s.id,who:p?.id??0,x:p?.x??0,z:p?.z??0,hit:[],angle:theta(p||{x:0,z:1})};
  return s.action
 }
 function fresh(n,opt={},packs=[]){
  let max=Math.round(K.hp*(1+K.extra*(n-1)));
  let s={n,max,hp:max,opt:{dry:!!opt.dry,furnace:!!opt.furnace,sealed:!!opt.sealed},focus:0,t:0,id:0,phase:1,seq:0,turn:0,finished:'',team:Array.from({length:n},(_,i)=>({id:i,pack:packs[i]||{items:[]},empCD:0,jumpAt:-10,reviveUntil:-1,x:(i-(n-1)/2)*3,z:37,hp:100,cd:0,inv:0,hurt:-10,shot:0,heal:2,auto:true,last:[0,-1],dash:0,rev:0})),
   ground:[],air:[],rays:[],splash:[],events:[],used:0,phaseLog:[{at:0,form:'Phase01'}],impacts:[],normal:0,bonus:0,finisher:0,ko:0,
   groundAt:opt.sealed?Infinity:K.ground.first,airAt:K.air.first,diveAt:0,door:false,choice:'smart',cast:0,skips:0};
  cue(s,'wake',5);tell(s,'黄线已越过 · 供给状态锁定');return s
 }
 function end(s,why){
  if(s.finished)return;s.finished=why;s.ground.length=s.air.length=s.rays.length=0;s.door=false;
  cue(s,why,0);tell(s,why==='won'?'母机停机 · 物流芯片可领取':'本轮结束 · 消耗不回滚')
 }
 function damage(s,value,emp=false){
  if(s.finished||s.action.kind==='drop'||value<=0)return;
  let floor=s.opt.furnace?s.max*K.meltdown:0,loss=Math.min(value,s.hp-floor);
  s[emp?'bonus':'normal']+=loss;s.hp-=loss;
  if(s.hp<=floor+.00001){
   s.hp=floor;
   if(!floor)return end(s,'won');
   s.splash.length=0;s.cast++;cue(s,'drop',3.2);s.ground=[];s.air=[];s.door=false;s.rays=[];tell(s,'双链已断 · 放开制动，熔炉坠落');
  }
 }
 // Owner inventory is not a property of the encounter or its snapshot.
 function emp(s,i=s.focus,point={x:0,z:0}){
  let p=s.team[i];
  if(!p||!p.pack.items.length||s.finished||p.empCD>0||p.hp<=0||['drop','wake'].includes(s.action.kind)||!Number.isFinite(point.x+point.z))return false;
  p.pack.items.pop();p.empCD=.88;s.used++;
  s.rays.push({x:p.x,z:p.z,tx:point.x,tz:point.z,emp:true,ty:point.y||0,life:.45});
  if(rad(point)<=K.turntable){
   tell(s,'母机命中 · 最大生命的 2.5%');damage(s,s.max*K.emp,true)
  }else{
   let hits=0;
   for(let v of [s.ground,s.air])for(let m of [...v]){
    if(Math.hypot(m.x-point.x,m.z-point.z,(m.air?m.y:deck(m))-(point.y??deck(point)))<=6){
     v.splice(v.indexOf(m),1);hits++;s.ko++
    }
   }
   tell(s,hits?'清除附近目标 × '+hits:'落空 · 已消耗')
  }
  return true
 }
 function hurt(s,p,n,ground=false){
  if(p.hp<=0||p.reviveUntil>s.t||(!ground&&p.inv>0))return;
  p.hp=Math.max(0,p.hp-n);p.inv=.46;p.hurt=s.t;
  if(!p.hp){p.rev=0;tell(s,'P'+(p.id+1)+' 失去行动能力')}
 }
 function phase(s){
  let k=nextPhase(s);
  if(k<=s.phase||s.finished||s.action.kind==='drop')return false;
  const prev=s.phase,cutAction=s.action.id;s.phase=k;s.seq=0;s.splash.length=0;
  let form=K.phases[k-1],q=cue(s,'shift',form.swap);q.from=prev;q.to=k;
  s.phaseLog.push({at:s.t,form:form.form,from:prev,to:k,swap:form.swap,action:q.id,cutAction});
  tell(s,k===3?'形态 Ⅲ · 注意冲击波':'形态 Ⅱ · '+(s.opt.dry?'最近目标重砸':'全场导电'));return true
 }
 function next(s){
  if(phase(s))return;
  let c=K.phases[s.phase-1],cycle=K.sequence[s.phase-1],k=cycle[s.seq++%cycle.length],live=alive(s);
  if(!live.length)return end(s,'lost');
  if(k==='open')return cue(s,k,c.recovery);
  if(k==='wave'||k==='double')return cue(s,k,K.ring.tell);
  if(k==='flood'){if(!s.opt.dry)return cue(s,k,K.field.tell);k='aim'}
  let p=k==='aim'?live.slice().sort((a,b)=>rad(a)-rad(b)||a.id-b.id)[0]:live[s.turn++%live.length];
  if(k==='second')p=live.find(b=>b.id!==s.action.who)||p;
  let a=cue(s,k,k==='press'?c.press:K.moves[k][0],p);a.side=(s.turn%2?1:-1);a.tracking=k==='press'?c.track:k==='aim'?1.44:0;
  if(k==='low'||k==='high')a.angle=theta(p)-Math.PI/2;
 }
 // Sweep the whole contact interval, not only the current frame. The jump
 // parabola is concave: its minimum on an interval is at one of its ends.
 function contact(s,a,p,start,stop,h,d,j){
  let key=p.id+':'+j;
  if(start>stop+1e-8||a.hit.includes(key))return;
  if(Math.min(height(p,start),height(p,stop))<=h+1e-8){
   if(p.reviveUntil>s.t)return;
   a.hit.push(key);hurt(s,p,d,true);
   s.impacts.push({t:s.t,kind:a.kind,player:p.id,ring:j});
   tell(s,'P'+(p.id+1)+(a.kind==='current'?' 触电':' 被冲击波扫中')+' · −'+d)
  }
 }
 function advance(s,dtStep=0){
  let a=s.action,k=a.kind,dt=s.t-a.start;
  if(dt<a.tracking){let p=s.team[a.who];if(p.hp>0){a.x=p.x;a.z=p.z}}
  if(k==='sweep'){
   let az=a.angle+Math.PI*dt/2.6;
   for(let p of alive(s)){
    let ang=Math.atan2(Math.sin(theta(p)-az),Math.cos(theta(p)-az));
    if(!a.hit.includes(p.id)&&Math.abs(ang)<.14&&(a.high?rad(p)>=27:rad(p)<=29)){
     a.hit.push(p.id);hurt(s,p,14)
    }
   }
  }
  if(k==='current'){
   for(let p of alive(s))contact(s,a,p,Math.max(a.start,s.t-dtStep),Math.min(a.end,s.t),K.field.height,K.field.damage,0)
  }
  if(k==='front'){
   let w=K.ring;
   for(let j=0;j<a.count;j++)for(let p of alive(s)){
    let from=Math.max(a.start+j*w.gap,s.t-dtStep),to=Math.min(a.end,s.t);
    if(to<from)continue;
    let r1=rad(p),r0=r1+((p.lastRadius??r1)-r1)*(to-from)/(dtStep||1);
    let f0=r0-waveR(a,from,j),f1=r1-waveR(a,to,j),v=f1-f0;
    if(Math.min(f0,f1)>w.halfWidth||Math.max(f0,f1)<-w.halfWidth)continue;
    let l=0,b=1;
    if(Math.abs(v)>1e-8){
     let x=(-w.halfWidth-f0)/v,y=(w.halfWidth-f0)/v;
     l=cap(Math.min(x,y),0,1);b=cap(Math.max(x,y),0,1)
    }
    contact(s,a,p,from+l*(to-from),from+b*(to-from),w.height,w.damage,j)
   }
  }
  if(s.t<a.end-1e-7)return;
  if(k==='drop'){s.finisher=s.hp;s.hp=0;end(s,'won');return}
  if(k==='low'||k==='high'){let q=cue(s,'sweep',2.6);q.angle=a.angle;q.high=k==='high';return}
  if(k==='flood'){cue(s,'current',K.field.live);return}
  if(k==='wave'||k==='double'){
   let w=K.ring,num=k==='double'?2:1;
   cue(s,'front',(w.end-w.origin)/w.speed+(num-1)*w.gap).count=num;return
  }
  if(K.moves[k]){
   let [,d,r]=K.moves[k];
   s.splash.push({x:a.x,z:a.z,life:.55,r});
   for(let p of alive(s))if(dist(p,a)<=r)hurt(s,p,d);
   if((k==='press'||k==='second')&&dist(near(traps,a),a)<=K.catchR){
    let len=K.phases[s.phase-1].trap,q=cue(s,'clamp',len,a);q.side=a.side;
    let list=K.sequence[s.phase-1];while(list[s.seq%list.length]!=='open')s.seq++;s.seq++;
    tell(s,'检修砧夹持 · '+len+' 秒窗口');return
   }
  }
  if(alive(s).length)next(s)
 }
 function add(s,air,j=0){
  let list=air?s.air:s.ground;if(list.length>=(air?5:30)||(!air&&s.opt.sealed))return;
  let id=++s.id,[x,z]=air?K.vents[id%4]:[(j%6-2.5)*1.4,-39+Math.floor(j/6)*1.9];
  let m={id,x,z,air,hp:air?68:50,y:air?13:0,mode:'hunt',cd:s.t+1.8,target:id%s.n};
  list.push(m);return m
 }
 function spawns(s){
  let g=K.ground,a=K.air;
  s.door=!s.opt.sealed&&s.t>=s.groundAt-g.cue&&s.ground.length<30;
  if(!s.opt.sealed&&s.t>=s.groundAt){
   let size=Math.min(30-s.ground.length,g.batch[s.n-1]);
   for(let i=0;i<size;i++)add(s,false,i);
   if(size)tell(s,'北闸 · 追兵 +'+size);else s.skips++;
   s.groundAt+=g.interval[s.n-1];s.door=false
  }
  if(s.t>=s.airAt){
   if(add(s,true))tell(s,'顶隙 · 影螳入场');
   s.airAt+=a.interval[s.n-1]
  }
 }
 function chase(s,dt){
  let live=alive(s);if(!live.length)return;
  for(let m of s.ground){
   let p=near(live,m);
   let l=dist(p,m);
   if(l>1.75)towards(m,p,(3.35+.26*(m.id%4))*K.phases[s.phase-1].groundSpeed*dt);
   else if(s.t>m.cd){hurt(s,p,5);m.cd=s.t+1.9}
   for(let b of s.ground)if(b.id<m.id&&dist(m,b)<1.72){
    let dx=m.x-b.x||.03,dz=m.z-b.z;move(m,dx,dz,dt*1.65);move(b,-dx,-dz,dt*1.65)
   }
  }
  for(let m of s.air){
   let p=live.find(p=>p.id===m.target)||live[0];
   if(m.mode==='hunt'){
    let q=polar(s.t*.28+m.id,14+(m.id%4)*6);
    towards(m,q,dt*7);m.y=10+Math.sin(m.id+s.t)*1.75;
    let restricted=(s.action.kind==='flood'&&s.action.end-s.t<2.8)||['current','second','wave','double','front'].includes(s.action.kind);
    let locks=s.air.filter(b=>b.mode!=='hunt'&&b.mode!=='return');
    if(!restricted&&s.t>=m.cd&&s.t>=s.diveAt&&locks.length<(s.n<3?1:2)){
     p=live.find(p=>!locks.some(b=>b.target===p.id)&&p.id===m.target)||live.find(p=>!locks.some(b=>b.target===p.id));
     if(!p)continue;
     Object.assign(m,{target:p.id,mode:'lock',t:s.t,tx:p.x,tz:p.z});s.diveAt=s.t+(s.n<3?2.6:1.26);
    }
   }else if(m.mode==='lock'){
    let u=s.t-m.t;if(u<.62){m.tx=p.x;m.tz=p.z}
    if(u>=1.55)Object.assign(m,{mode:'dive',t:s.t,from:{x:m.x,z:m.z,y:m.y}});
   }else if(m.mode==='dive'){
    let u=Math.min(1,(s.t-m.t)/.68);
    m.x=m.from.x+(m.tx-m.from.x)*u;m.z=m.from.z+(m.tz-m.from.z)*u;
    m.y=m.from.y+(deck({x:m.tx,z:m.tz})+.9-m.from.y)*u*u;
    if(u===1){for(let p of live)if(dist(p,m)<K.air.radius)hurt(s,p,12);
     m.mode='return';m.t=s.t;m.y0=m.y}
   }else{
    let u=Math.min(1,(s.t-m.t)/1.42);m.y=m.y0+(10-m.y0)*u;
    if(u===1){m.mode='hunt';m.cd=s.t+4.8}
   }
  }
 }
 function auto(s,p,dt){
  let a=s.action,k=a.kind,l=rad(p),az=theta(p),dir=p.id%2===0?1:-1,d=dt*6.3;
  let q=polar(az+dir*.53,22+5*Math.sin(.3*s.t+p.id));
  if(k==='press'&&a.who===p.id&&s.t-a.start<a.tracking&&dist(near(traps,p),p)<9)q=near(traps,p);
  if(k==='low'||k==='high'||k==='sweep')q=polar(az+(k==='sweep'?.24:0)*dir,(k==='high'||a.high)?19:34);
  if(k==='front'||k==='wave'||k==='double'){
   let eta=crossing(s,p);
   if(eta<.45&&eta>.3)jump(s,p.id);
   q=polar(az+dir*.44,l)
  }else if(['press','aim','second'].includes(k)&&s.t-a.start>=a.tracking&&dist(p,a)<7){
   q=polar(az+dir*.85,l)
  }
  let down=s.team.find(b=>!b.hp);
  if(down&&['open','clamp','shift'].includes(k)&&dist(p,down)<18)q=down;
  towards(p,q,d)
 }
 function shoot(s,p){
  let all=s.ground.concat(s.air),close=all.length?near(all,p):null,
   target=s.choice==='boss'&&p.id===s.focus?null:s.choice==='adds'&&p.id===s.focus?close:
   (s.air.find(m=>m.mode==='lock')||(close&&dist(p,close)<12?close:all.length>5?close:null));
  if(p.id===s.focus&&s.choice==='hold')return;
  let open=s.phase===3||['clamp','open','shift'].includes(s.action.kind);
  s.rays.push({x:p.x,z:p.z,tx:target?.x??0,tz:target?.z??0,ty:target?(target.y||deck(target))+1:6,life:.115});
  if(target){
   target.hp-=31;
   if(target.hp<=0){let ls=target.air?s.air:s.ground;ls.splice(ls.indexOf(target),1);s.ko++}
  }else damage(s,46*(open?1:K.armour));
 }
 function step(s,dt,input={}){
  if(s.finished)return;
  s.t+=dt;for(let p of s.team)p.empCD=Math.max(0,p.empCD-dt);
  for(let f of ['rays','splash'])s[f]=s[f].filter(x=>(x.life-=dt)>0);
  if(s.action.kind==='drop'){advance(s);return}
  if(!alive(s).length)return end(s,'lost');
  phase(s);
  if(s.action.kind==='wake'){advance(s,dt);return}
  spawns(s);
  for(let p of alive(s)){
   p.lastRadius=rad(p);p.cd=Math.max(0,p.cd-dt);p.inv=Math.max(0,p.inv-dt);
   if(p.dash>0){move(p,...p.last,20*dt);p.dash-=dt}
   else if(p.auto||p.id!==s.focus)auto(s,p,dt);
   else {
    if(input.x||input.z){move(p,input.x,input.z,dt*7);p.last=[input.x,input.z]}
    else if(p.goal){towards(p,p.goal,dt*7);if(dist(p,p.goal)<.4)p.goal=null}
   }
  }
  advance(s,dt);if(!alive(s).length)return end(s,'lost');
  for(let p of alive(s)){
   if(p.hp<41&&p.heal&&s.t-p.hurt>=2.6){p.hp=Math.min(100,p.hp+38);p.heal--;tell(s,'P'+(p.id+1)+' 使用修复包')}
   for(let b of s.team)if(!b.hp&&dist(p,b)<4){b.rev+=dt;if(b.rev>=2){b.hp=48;b.inv=2;b.reviveUntil=s.t+2;b.rev=0}}
   p.shot-=dt;
   if(p.shot<=0){p.shot=.25;shoot(s,p)}
   if(s.finished||s.action.kind==='drop')return
  }
  for(let b of s.team)if(!b.hp&&!alive(s).some(p=>dist(p,b)<4))b.rev=0;
  chase(s,dt);if(!alive(s).length)end(s,'lost')
 }
 function dash(s){
  let p=s.team[s.focus];if(!p.hp||p.cd>0||s.finished||['drop','wake'].includes(s.action.kind))return;
  p.dash=.27;p.inv=.31;p.cd=3
 }
 return {move,fresh,damage,emp,step,dash,jump,height,elevation,waveR,crossing,phase,next,deck,add,spawns,near,traps,dist,rad,theta,polar,cue,advance,alive}
})();
