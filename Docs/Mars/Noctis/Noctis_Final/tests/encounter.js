// Run from the browser harness or paste after src/zero.js in a JS runtime.
function checkChamber(){
 let out={runs:[],timelines:[]},ok=(b,m)=>{if(!b)throw Error(m)};
 for(let n=1;n<=4;n++)for(let mask=0;mask<16;mask++){
  let opt={dry:!!(mask&2),furnace:!!(mask&4),sealed:!!(mask&8)};
  let s=Zero.fresh(n,opt,[{items:mask&1?ZRules.looseItems.map(x=>x.id):[]}]),seen=new Set(),g=0,a=0,trace=[];
  let example=(n===1||n===4)&&(mask===0||mask===15)?[]:null,actionId=-1;
  for(let ticks=0;!s.finished&&ticks<18000;ticks++){
   Zero.step(s,1/60);if(s.team[0].pack.items.length)Zero.emp(s);
   if(example&&actionId!==s.action.id){
    let a=s.action;actionId=a.id;
    example.push({tick:ticks+1,t:+s.t.toFixed(5),hp:+s.hp.toFixed(3),phase:s.phase,actionId,kind:a.kind,plannedEnd:+a.end.toFixed(5),
     ground:s.ground.length,air:s.air.length,...(ZRules.moves[a.kind]&&['press','second','aim'].includes(a.kind)?{target:a.who+1,tracking:a.tracking}:{}),...(a.count?{rings:a.count}:{})})
   }
   if(trace.at(-1)!==s.action.kind)trace.push(s.action.kind);
   g=Math.max(g,s.ground.length);a=Math.max(a,s.air.length);
   ok(s.hp>=0&&s.team[0].pack.items.length>=0&&s.cast<=1&&g<=30&&a<=5,'bounds');
   if(opt.sealed)ok(!g,'D spawned');
   seen.add(s.action.kind);
  }
  ok(s.finished==='won'&&a>0&&s.cast===Number(opt.furnace),'terminal');
  ok(!!g!==opt.sealed,'spawn mismatch');
  ok(!seen.has(opt.dry?'flood':'aim')&&seen.has(opt.dry?'aim':'flood'),'B mismatch '+mask);
  ok(s.used===(mask&1?10:0)&&Math.abs(s.bonus/s.max-.025*s.used)<1e-6,'EMP share');
  ok(Math.abs(s.finisher/s.max-(opt.furnace?.25:0))<1e-6,'C share');
  ok(Math.abs(s.bonus+s.finisher+s.normal-s.max)<1e-5,'damage ledger');
  ok(s.phaseLog.map(h=>h.form).join()==='Phase01,Phase02,Phase03'&&seen.has('front'),'phase order');
  if(example)out.timelines.push({n,mask,forms:s.phaseLog,frames:example});
  out.runs.push({n,mask,seconds:+s.t.toFixed(3),groundPeak:g,airPeak:a,max:s.max,ordinary:+s.normal.toFixed(3),emp:s.bonus,crucible:s.finisher,trace})
 }
 let s=Zero.fresh(1);s.choice='hold';
 for(let k=0;k<120*60;k++)Zero.step(s,1/60);
 ok(s.ground.length===30&&s.air.length===5&&!s.finished,'unattended pressure');
 out.noFire120=[s.ground.length,s.air.length];s.ground.pop();s.air.shift();
 for(let k=0;k<18*60;k++)Zero.step(s,1/60);
 ok(s.ground.length===30&&s.air.length===5,'replacement');
 let m=Zero.fresh(1,{sealed:true});m.choice='hold';
 for(let i=0;i<96*60;i++)Zero.step(m,1/60);
 out.closed96=[m.ground.length,m.air.length];ok(!m.ground.length&&m.air.length===5,'closed');
 const go=(q,n)=>{for(let t=0;t<n;t++)Zero.step(q,1/60)};
 for(let n=1;n<=4;n++){
  let r=Zero.fresh(n,{furnace:true},[{items:['EMP_01','EMP_02']}]);Zero.cue(r,'open',2);
  ok(Zero.emp(r,0,{x:19,z:0})&&r.team[0].pack.items.length===1&&r.hp===r.max&&!Zero.emp(r),'miss and rate');
  Zero.damage(r,r.max*2);Zero.damage(r,1);ok(r.hp===r.max/4&&r.cast===1&&!Zero.emp(r),'overkill');
  go(r,220);ok(r.finished==='won'&&r.finisher===r.max/4&&r.cast===1,'commit once')
 }
 let bag=[{items:['A']},{items:['B','C']}],b=Zero.fresh(2,{},bag);
 Zero.cue(b,'open',4);let mob=Zero.add(b,true);
 ok(Zero.emp(b,0,mob)&&!b.air.length&&b.hp===b.max&&bag[1].items.length===2,'clear');
 b.team[0].empCD=0;
 ok(!Zero.emp(b,0)&&Zero.emp(b,1)&&b.bonus===b.max*.025&&bag[1].items.join()==='B','owner');
 ok(!('ammo'in b)&&!('ammo'in b.opt)&&!('taken'in b.opt),'no party inventory');
 let dry=Zero.fresh(3,{dry:true});dry.hp=dry.max*.66;dry.phase=2;dry.team[2].z=11;
 Zero.cue(dry,'open',0);Zero.advance(dry);ok(dry.action.kind==='aim'&&dry.action.who===2,'nearest');
 let trap=Zero.fresh(1);trap.phase=3;trap.hp=1800;trap.seq=1;
 let arm=Zero.cue(trap,'press',0,Zero.traps[0]);arm.side=1;Zero.advance(trap);
 ok(trap.action.kind==='clamp'&&trap.seq===4,'clamp');
 go(trap,193);ok(trap.action.kind==='double','double after clamp');
 trap.team[0].hp=0;Zero.step(trap,1/60);ok(trap.finished==='lost','wipe');
 let cut=Zero.fresh(1);let old=Zero.cue(cut,'press',1).id;
 Zero.add(cut,true);Zero.add(cut,false);Zero.damage(cut,3600);Zero.step(cut,1/60);
 ok(cut.phase===2&&cut.action.kind==='shift'&&cut.phaseLog.at(-1).cutAction===old&&cut.ground.length===1&&cut.air.length===1,'cut p1');
 Zero.cue(cut,'current',.66);Zero.damage(cut,4200);Zero.step(cut,1/60);
 ok(cut.phase===3&&cut.action.kind==='shift'&&cut.team[0].hp===100,'cut current');
 let test=(stage,r,age=-10)=>{
   let a=Zero.fresh(1),p=a.team[0];a.choice='hold';a.hp=a.max*(stage===2?.6:.3);a.phase=stage;
   Object.assign(p,{auto:false,x:0,z:r,jumpAt:age});return a
 };
 function electric(age,r=18,boost=false){
  let a=test(2,r,age);if(!r)Object.assign(a.team[0],Zero.traps[0]);Zero.cue(a,'current',.66);if(boost)Zero.dash(a);
  go(a,40);return a.team[0].hp
 }
 out.current={pool:electric(-10),slope:electric(-10,31),rim:electric(-10,40),anvil:electric(-10,0),jumpOnTime:electric(-.15),late:electric(-.02),early:electric(-.32),dash:electric(-10,38,true)};
 ok(Object.values(out.current).join()==='74,74,74,74,100,74,74,74','electrical field '+JSON.stringify(out.current));
 function wave(jumps,boost=false){
  let a=test(3,22);Zero.cue(a,'front',34/14+1.65).count=2;
  for(let i=0;i<245;i++){
   if(i===33&&jumps||i===132&&jumps>1)ok(Zero.jump(a),'jump available');
   if(i===54&&boost)Zero.dash(a);
   Zero.step(a,1/60)
  }
  return a.team[0].hp
 }
 out.waves={feet:wave(0),oneJump:wave(1),twoJumps:wave(2),dash:wave(0,true)};
 ok(Object.values(out.waves).join()==='54,77,100,54','wave '+JSON.stringify(out.waves));
 let j=ZRules.jump,f=ZRules.field,w=ZRules.ring;
 out.jumpSeconds={current:j.duration*Math.sqrt(1-f.height/j.peak)-f.live,oneRing:j.duration*Math.sqrt(1-w.height/j.peak)-2*w.halfWidth/w.speed};
 out.status='passed';return out
}
