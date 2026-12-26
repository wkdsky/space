// Economic and raid simulation. Independent of Three.js. Units: seconds, metres.
const RULE4={
 version:7, initial:{money:220,parts:18},link:[48,1],pump:[[100,3],[170,5]],
 price:[[24,2],[48,4],[84,7]],scrap:[1,2,4],wreck:[1,2,3],
 bin:240,bedPeriod:10,hand:20,handPeriod:40,
 guns:{build:[38,2],burstM:2,hits:48,dps:16},
 intrusion:{first:90,interval:[180,155,140,125],warn:60,exact:12,size:[2,3,4,5],maxLost:[2,2,3,3],hp:32,channel:7,exit:23,recover:90,shot:18,shotGap:.38},
 front:{breaker:96,first:24,interval:[65,59,53,48],reinforced:1.8,gun:[4.8,5.3,5.8,6.3],guardRepair:.55,repairTo:.35,retreatHeal:[5,10,18]}
};
const Forge=(()=>{
 const C=RULE4, I=C.intrusion;
 function init(bag){
  return {bag,line:Flow.state(),layout:"empty",linked:false,bin:0,pump:0,hand:0,
   bed:Array(15).fill(0),guns:[0,0],charge:[0,0],tracers:[],raiders:[],round:0,due:I.first,h:0,warn:false,raidTime:0,shot:0,lock:null,hit:0,
   log:[],made:[0,0,0],lost:[0,0,0],t:0,dug:0,spentM:0,spentP:0,kill:0,lostBeds:0,siege:0,deep:[0,0,0,0],uid:0};
 }
 function msg(s,m){s.log.unshift([Math.floor(s.t),m]);s.log.length=Math.min(38,s.log.length)}
 function afford(s,c){return s.bag[1]>=c[0]&&s.bag[0]>=c[1]}
 function pay(s,c){
  if(!afford(s,c))return false;
  s.bag[1]-=c[0];s.bag[0]-=c[1];s.spentM+=c[0];s.spentP+=c[1];return true
 }
 function make(s,k){
  if(k==='link'){if(s.linked||!pay(s,C.link))return false;s.linked=true;deposit(s);return true}
  if(k==='pump'){if(s.pump>=2||!pay(s,C.pump[s.pump]))return false;s.pump++;return true}
  if(k==='L'||k==='D'){
   let i=k==='L'?0:1;if(!s.guns[i]){if(!pay(s,C.guns.build))return false;s.guns[i]=1}
   else s.guns[i]=3-s.guns[i];
   if(s.guns[i]===1&&s.raiders.length)load(s,i);return true
  }
  return false
 }
 function deposit(s){let v=Math.floor(s.bin+1e-8);s.bin=Math.max(0,s.bin-v);s.bag[1]+=v;return v}
 function hand(s){if(s.hand>0)return false;s.hand=C.handPeriod;s.bin=Math.min(C.bin,s.bin+C.hand);if(s.linked)deposit(s);return true}
 const alive=s=>s.bed.filter(v=>v<=0).length;
 const rate=s=>alive(s)*6*(1+s.pump*.5);
 // Deck-local axes. +x is left when looking from the pit into the hub.
 function cell(i){return [5*(1-i%3),-3.55+Math.floor(i/3)*3.12]}
 function port(s,j){let side=(s.round+j)%2;return [(side?-1:1)*8.65,[9.4,3.55,-2.25][(Math.floor(j/2)+s.round)%3]]}
 function load(s,i){if(s.guns[i]===1&&s.charge[i]===0&&pay(s,[C.guns.burstM,0]))s.charge[i]=C.guns.hits}
 function raid(s){
  if(!s.h||s.raiders.length)return;
  let n=I.size[s.h-1];s.raidTime=0;s.hit=0;s.lock=s.h;s.charge=[0,0];
  let free=s.bed.map((v,i)=>v>0?-1:i).filter(i=>i>=0);
  for(let j=0;j<n&&free.length;j++){
   let [x,z]=port(s,j),d=i=>Math.hypot(x-cell(i)[0],z-cell(i)[1]);
   let depth=z>6?4:z>1?2:0,offset=Math.floor(s.round/3);
   let row=Math.max(0,depth-offset%2),col=j===0&&offset%4>=2?1:x>0?0:2;
   let score=i=>d(i)-(i===row*3+col?20:0);
   free.sort((a,b)=>score(a)-score(b));let id=free.shift(),[tx,tz]=cell(id);
   s.raiders.push({j,id,x,z,sx:x,sz:z,tx,tz,hp:I.hp,ready:2+j*.62,travel:Math.max(3,d(id)/1.45),eating:0})
  }
  for(let i=0;i<2;i++)load(s,i);
  s.round++;msg(s,'破土 · '+n+' 台，优先保护蠕虫')
 }
 function fire(s,r,damage,x,z,manual){
  if(r.hp<=0||s.raidTime<r.ready)return;
  r.hp-=damage;
  if(manual||!s.tracers.some(t=>t.x===x))s.tracers.push({x,z,tx:r.x,tz:r.z,left:.14,manual});
  if(r.hp<.00001){r.hp=0;s.bag[0]++;s.kill++;msg(s,'拦截成功 · +1 零件')}
 }
 function shoot(s,id){
  let r=s.raiders.find(r=>r.j===id&&r.hp>0&&s.raidTime>=r.ready);
  if(!r||s.shot>0)return false;s.shot=I.shotGap;fire(s,r,I.shot,0,-9.3,true);return true
 }
 function defense(s,dt,h,boss,win){
  s.tracers=s.tracers.filter(z=>(z.left-=dt)>0);s.shot=Math.max(0,s.shot-dt);
  if(win){s.h=0;s.raiders=[];s.warn=false;s.lock=null;s.due=I.first;return}
  if(boss)return;
  if(s.h!==h){
   if(h&&!s.h){msg(s,'主厂警戒 · 全矿红灯');if(!s.raiders.length)s.due=Math.max(s.due,I.exact)}
   if(h&&s.h>0&&!s.raiders.length&&!s.warn)s.due=Math.min(s.due,I.interval[h-1]);
   s.h=h
  }
  if(!s.raiders.length){
   if(!h){s.warn=false;return}
   s.due-=dt;
   if(!s.warn&&s.due<=I.warn){s.warn=true;msg(s,'后场侦测到钻探震动')}
   if(s.due<=0)raid(s);
   return
  }
  s.raidTime+=dt;
  for(let r of s.raiders){
   if(!r.hp)continue;
   let p=Math.min(1,Math.max(0,(s.raidTime-r.ready)/r.travel));
   r.x=r.sx+(r.tx-r.sx)*p;r.z=r.sz+(r.tz-r.sz)*p;
   if(p>=1)r.eating+=dt
  }
  for(let i=0;i<2;i++){
   let x=i?-8.7:8.7;
   let r=s.raiders.filter(r=>r.hp>0&&s.raidTime>=r.ready&&r.x*x>=0).sort((a,b)=>b.eating-a.eating||a.j-b.j)[0];
   if(s.guns[i]===1&&s.charge[i]>0&&r){
    let q=Math.min(dt*C.guns.dps,s.charge[i],r.hp);s.charge[i]=s.charge[i]-q<1e-6?-1:s.charge[i]-q;
    fire(s,r,q,x,-6.2,false)
   }
  }
  for(let r of s.raiders)if(r.hp&&r.eating>=I.channel&&s.hit<I.maxLost[s.lock-1]){
   s.bed[r.id]=I.recover;s.hit++;s.lostBeds++;r.hp=0;msg(s,'土床 '+(r.id+1)+' 受损 · 90 秒重新育成')
  }
  if(s.raidTime>=I.exit||s.raiders.every(r=>r.hp<=0)||s.hit>=I.maxLost[s.lock-1]){
   s.raiders=[];s.lock=null;s.warn=false;s.charge=[0,0];s.due=I.interval[Math.max(0,h-1)];msg(s,'后场解除 · 本轮损失 '+s.hit+' 格')
  }
 }
 function tick(s,dt,env){
  s.t+=dt;s.hand=Math.max(0,s.hand-dt);
  for(let i=0;i<s.bed.length;i++)s.bed[i]=Math.max(0,s.bed[i]-dt);
  s.bin=Math.min(C.bin,s.bin+dt*rate(s)/60);if(s.linked)deposit(s);
  Flow.tick(s.line,s.bag,dt,env.emit);defense(s,dt,env.held,env.boss,env.win)
 }
 return {make,init,deposit,hand,rate,alive,tick,pay,afford,raid,defense,shoot,cell,port,msg}
})();
let shop,workMode='',ShopUI=null;
function resetShop(){shop=Forge.init(inventory)}
function shopStep(dt){
 Forge.tick(shop,dt,{held:totalHeld(),boss:foundryLive,win:stageDone,
  emit:(t,d,no,weapon)=>{
   if(team.length>=Flow.MAX)return false;
   let u=makeBot(t,true);if(!u)return false;
   u.sourceGate=no;u.weapon=weapon;
   u.target=d==='H'?null:routes.find(a=>a.id===d)||null;
   shop.made[t]++;Forge.msg(shop,'#'+u.id+' 出口 '+no+' → '+(u.target?.name||'棚内待命'));refresh();return true
  }
 })
}
function removeUnit(u,scrap=false){
 if(!team.includes(u)||scrap&&(!u.atHome||u.sync||u.target||u.health<=0))return false;
 let n=(scrap?RULE4.scrap:RULE4.wreck)[u.t];
 if(!scrap)shop.lost[u.t]++;
 inventory[0]+=n;chosen.delete(u.id);u.tag.remove();u.portrait?.remove();u.obj.removeFromParent();u.beam.removeFromParent();
 if(following===u)cancelFollow();
 team.splice(team.indexOf(u),1);let note='#'+u.id+' '+(scrap?'拆解':'战损')+' · 回收 '+n+' 零件';news(note);Forge.msg(shop,note);refresh();return true
}
function fieldDamage(u,a,dt){
 if(u.health>0)u.health=Math.max(0,u.health-a*dt)
}
function updateBattle(s,to){
 if(!to||s.slot||s.from)return;
 let h=totalHeld(),idx=to.i;
 let strong=h>=2&&++shop.deep[idx]%3===0;
 if(strong){s.life*=RULE4.front.reinforced;s.heavy=true;s.name='破甲 '+to.id+'3';shop.siege++;news(to.id+'3 · 装甲井援抵达')}
 s.life*=1+.08*Math.max(0,h-1)
}
function salvageStrike(s){
 if(!s.slot&&s.to&&occupied(s.to)&&team.some(u=>u.a===s.to&&u.health>0&&u.obj.position.distanceTo(s.pos)<8)){
  inventory[0]+=s.heavy?4:3;return true
 }
 return false
}
