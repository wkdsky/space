const A=require("node:assert/strict"),fs=require("node:fs"),path=require("node:path");
process.chdir(path.join(__dirname,'..'));
const F=Function(fs.readFileSync('src/flow.js','utf8')+';return Flow')();
const stock=()=>[100000,100000],take=(s,b,dt,emit=()=>true)=>F.tick(s,b,dt,emit),node=(s,k)=>s.nodes.find(n=>n.k===k);
const presets=['light','duo','medium','heavy','bridge','five','twins','mixed','jam','empty'];
const sum=(a,b)=>a.map((x,i)=>x+b[i]),minus=(a,b)=>a.map((x,i)=>x-b[i]);
let passed=0;
function test(name,fn){fn();console.log('PASS',name);passed++}
test('10 blueprints, interfaces and price decomposition',()=>{
 for(let k of presets){
  let j=JSON.parse(fs.readFileSync('layouts/'+k+'.json','utf8')),s=F.restore(j);
  A.deepEqual(F.blueprint(s),F.blueprint(F.blue(k)));
  for(let m of s.nodes)A.equal(F.ports(m,true).length,F.table(m)?4:2)
 }
 A.deepEqual(['L','M','T'].map(F.cost),[[24,2],[48,4],[84,7]]);
 A.deepEqual(F.cost({k:'M',weapon:'Z'}),[48,4]);
 let fake=F.blueprint(F.blue('light'));fake.belts[0].path[1]=[1,1];A.throws(()=>F.restore(fake))
});
test('one connected port, automatic alternating pair, overflow bypass',()=>{
 let s=F.blue('twins'),b=stock(),m=node(s,'B'),order=[];
 for(let i=0;i<500;i++){
  let sent=m.sent.slice();take(s,b,.2);if(m.sent[0]!==sent[0])order.push(0);if(m.sent[1]!==sent[1])order.push(1)
 }
 A.deepEqual(order.slice(0,10),[0,1,0,1,0,1,0,1,0,1]);
 s.nodes[0].on=false;take(s,b,460);let stop=m.sent.slice();take(s,b,150);A.equal(m.sent[0],stop[0]);A.ok(m.sent[1]>stop[1]);
 let one=F.blue('medium');take(one,stock(),70);let u=node(one,'B');A.ok(u.sent[0]>0&&u.sent[1]===0);
});
test('all inputs ready together, no advance or billing for a missing second gun',()=>{
 let s=F.blue('heavy'),b=stock(),m=node(s,'T');for(let n of s.nodes)n.on=n===m;
 let ports=F.spec(m).inputs;
 A.deepEqual(ports,['F','K','V','Z','E']);
 let tail=ports.map((k,j)=>F.getIn(s,m,j).q);
 for(let i=0;i<4;i++)tail[i][tail[i].length-1]=ports[i];
 take(s,b,2);A.deepEqual(b,stock());A.deepEqual(tail.map(q=>q.at(-1)),['F','K','V','Z',null]);A.equal(m.work,0);
 tail[4][tail[4].length-1]='E';b[1]=0;take(s,b,.1);A.deepEqual(tail.map(q=>q.at(-1)),ports);
 b[1]=33;take(s,b,.05);A.ok(m.active&&tail.every(q=>!q.at(-1)));A.deepEqual(b,[99996,0])
});
test('built-in four gates, changed order only on dispatch, disabled gates, full fleet',()=>{
 let s=F.blue('light'),b=stock(),m=node(s,'L'),out=[],emit=(t,d,no,w)=>{out.push([d,no,w]);return true};
 A.equal(m.dest.join(''),'HHHH');take(s,b,200,()=>false);A.ok(m.part&&m.status==='jam'&&!s.total[0]);
 let backup=b.slice();take(s,b,100,()=>false);A.deepEqual(b,backup);
 for(let [i,dest] of Object.entries(['A','B','C','D']))F.change(s,b,'Target',{id:m.id,i:+i,dest});
 take(s,b,100,emit);A.equal(out.slice(0,6).map(x=>x[0]).join(''),'ABCDAB');
 A.ok(out.every(o=>o[2]==='J'));F.change(s,b,'Target',{id:m.id,i:-1,dest:'-'});
 let q=out.length;take(s,b,45,emit);A.equal(q,out.length);F.change(s,b,'Target',{id:m.id,i:2,dest:'C'});take(s,b,25,emit);
 A.ok(out.length>q&&out.slice(q).every(a=>a[0]==='C'));A.equal(out[0][0],'A')
});
test('missing body causes complete back pressure and no extra bills',()=>{
 let s=F.blue('jam'),b=stock();take(s,b,151);let wallet=b.slice();take(s,b,32);A.deepEqual(b,wallet);
 A.equal(s.nodes.filter(m=>m.status==='jam').length,4);A.equal(node(s,'L').why,'缺机身');
 node(s,'B').on=true;take(s,b,33);A.equal(s.total[0],1)
});
test('detached machine makes one, pauses safely, level and money checks',()=>{
 let s=F.state(),b=[9,100],r=F.change(s,b,'Place',{k:'B',x:0,y:0}),m=F.find(s,r.sel);
 A.ok(!m.on);A.ok(F.change(s,b,'Place',{k:'B',x:0,y:0}).error);
 m.on=true;take(s,b,3);m.on=false;take(s,b,10);A.equal(Math.round(m.work),3);
 m.on=true;take(s,b,40);A.equal(m.status,'jam');A.equal(m.done,1);A.deepEqual(b,[8,79]);
 F.change(s,b,'Remove',{id:m.id});A.deepEqual(b,[9,100]);F.change(s,b,'Undo');A.deepEqual(b,[8,79]);A.equal(s.nodes[0].part,'B');
 A.ok(F.change(s,b,'Boost',{id:m.id}).sel);F.change(s,b,'Undo');A.deepEqual(b,[8,79]);
});
test('lost cargo stays lost, loss consent checked again, no time reversal',()=>{
 let s=F.blue('jam'),b=stock();take(s,b,151);
 let e=F.getOut(s,node(s,'K')),money=b.slice();
 let a={id:e.id};A.deepEqual(F.change(s,b,'Detach',a).needs,{K:15});
 A.ok(F.change(s,b,'Detach',a,{K:13}).needs);A.ok(s.belts.includes(e));
 F.change(s,b,'Detach',a,{K:15});A.deepEqual(money,b);
 take(s,b,3);F.change(s,b,'Undo');A.ok(s.belts.find(z=>z.id===e.id).q.every(v=>!v));A.deepEqual(b,money);A.equal(s.time,154);A.equal(s.lost.K,15)
});
test('recipe checks, wrong port and invalid destinations',()=>{
 let s=F.blue('medium'),b=stock(),m=node(s,'M'),w=node(s,'W');
 A.ok(F.change(s,b,'Target',{id:m.id,i:4,dest:'A'}).error);
 A.ok(F.change(s,b,'Recipe',{id:m.id,weapon:'E'}).error);
 let v=F.change(s,b,'Recipe',{id:m.id,weapon:'Z'});A.ok(v.error);
 A.equal(F.spec(m).inputs[4],'Z');A.equal(typeof F.plan(s,w.id,0,m.id,3),'string');
 A.deepEqual(F.spec(m).inputs,['B','N','P','J','Z']);A.equal(F.output(F.find(s,F.getIn(s,m,3).a)),'J')
});
test('continuous simulation, undo/edit conservation over 900 deterministic operations',()=>{
 let seed=731,random=n=>((seed=Math.imul(seed,1664525)+1013904223>>>0)%n);
 for(let layout of ['mixed','bridge','heavy']){
  let s=F.blue(layout),b=stock(),released=[0,0],initial=stock().slice().reverse();
  function assets(){
   let sum0=s.nodes.reduce((a,m)=>sum(a,F.ledger(m)),[0,0]);
   for(let e of s.belts)for(let k of e.q)if(k)sum0=sum(sum0,F.cost(k));
   for(let [k,n] of Object.entries(s.lost))sum0=sum(sum0,F.cost(k).map(v=>n*v));
   return sum(sum(sum0,released),b.slice().reverse())
  }
  const start=assets();
  for(let j=0;j<300;j++){
   take(s,b,random(90)/10,(t,d,n,weapon)=>{released=sum(released,F.cost({k:'LMT'[t],weapon}));return true});
   let m=s.nodes[random(s.nodes.length||1)],e=s.belts[random(s.belts.length||1)];
   const op=['Undo','Power','Boost','Target','Undo','Move','Undo','Remove','Undo','Detach','Undo','PowerAll'][random(12)];
   let a={id:op==='Detach'?e?.id:m?.id,i:random(4),dest:'D',x:m?.x,y:m?.y,r:random(4),on:!!random(3)};
   let r=F.change(s,b,op,a);
   if(r.needs)r=F.change(s,b,op,a,r.needs);
   A.deepEqual(assets(),start,layout+' '+j+' '+op);F.restore(F.blueprint(s))
  }
 }
});
test('frame slicing invariance and retained inventory on failed rotation',()=>{
 let a=F.blue('mixed'),b=F.blue('mixed'),p=stock(),q=stock();take(a,p,60);for(let i=0;i<3600;i++)take(b,q,1/60);
 A.deepEqual(a.total,b.total);A.deepEqual(a.belts,b.belts);A.deepEqual(p,q);
 let before=JSON.stringify(a);A.ok(F.change(a,p,'Move',{id:1,x:23,y:15,r:1}).error);A.equal(before,JSON.stringify(a))
});
test('five truly disjoint lines, each makes its own bot with the correct weapons',()=>{
 let s=F.blue('five'),seen=new Set(),feed=m=>{
  if(seen.has(m.id))return;seen.add(m.id);
  for(let e of s.belts.filter(e=>e.b===m.id))feed(F.find(s,e.a))
 };
 let group=new Set(),out={};
 for(let m of s.nodes.filter(F.table)){
  seen.clear();feed(m);for(let key of seen){A.ok(!group.has(key));group.add(key)}
 }
 A.equal(group.size,37);A.equal(s.belts.length,35);
 take(s,stock(),600,(t,d,id,w)=>{A.equal(w,['J','JZ','ZE'][t]);let i=id.split('.')[0];out[i]=(out[i]||0)+1;return true});
 A.deepEqual(Object.values(out),[40,28,40,28,20]);console.log('five output per independent line',out)
});
test('two levels only, straight crossings, reverse order and removal',()=>{
 let s=F.blue('bridge'),[c]=F.bridges(s),p=c.p;
 let hi=s.belts.find(e=>e.id===c.top),lo=s.belts.find(e=>e.id===c.bottom);
 A.ok(hi.id>lo.id);A.equal(hi.path[c.above-1][1],p[1]);A.equal(lo.path[c.below-1][0],p[0]);
 let cross=[[-1,0],[0,0],[1,0]].map(d=>sum(d,p));
 A.ok(F.collisions(s,cross).some(v=>F.same(v,p)));
 F.change(s,stock(),'Detach',{id:hi.id});A.equal(F.bridges(s).length,0);
 A.equal(F.collisions(s,cross).length,0);
 for(let path of [[cross[0],p,minus(p,[0,1])],[p,cross[2]],[cross[0],p,cross[0]],lo.path])A.ok(F.collisions(s,path).length);
 F.change(s,stock(),'Undo');A.deepEqual(F.bridges(s),[c]);
 let bp=F.blueprint(s),a=bp.belts.findIndex(b=>F.same(b.path[c.below]||[],p)),b=bp.belts.findIndex(b=>F.same(b.path[c.above]||[],p)&&b!==bp.belts[a]);
 [bp.belts[a],bp.belts[b]]=[bp.belts[b],bp.belts[a]];A.equal(F.bridges(F.restore(bp))[0].above,c.below);
});
test('manual bends and mixed occupancy preview',()=>{
 let s=F.state(),b=stock();F.change(s,b,'Place',{k:'B',x:5,y:4});
 let q=F.node(s,'P',4,4),mask=F.blocked(s,q);
 A.deepEqual(mask.map(c=>Number(c.bad)),[0,1,1,0,1,1]);q.x=-1;A.equal(F.blocked(s,q).filter(p=>p.bad).length,2);
 let a=F.trace([1,5],[[10,2]]),z=F.trace([1,5],[[10,2]],true);
 A.deepEqual(F.corners(a),[[10,5]]);A.deepEqual(F.corners(z),[[1,2]]);
 A.equal(F.collisions(s,a).length,3);A.equal(F.collisions(s,z).length,0);
 A.deepEqual(F.trace(z[0],[...F.corners(z),z.at(-1)]),z);
});
console.log('600 seconds, empty belts, level one, abundant resources, no fleet limit');
for(let k of presets.filter(k=>!['jam','empty'].includes(k))){
 let s=F.blue(k),b=stock(),out={},first;
 let build=s.nodes.reduce((a,m)=>sum(a,F.ledger(m)),[0,0]);
 take(s,b,600,(t,d,no)=>{first??=s.time;out[no]=(out[no]||0)+1;return true});
 console.log(k,build,first.toFixed(2)+' s',s.total,out);A.ok(first>0)
}
console.log('All '+passed+' groups passed.')
