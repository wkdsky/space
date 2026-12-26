// Noctis factory 7. Price arrays = [material, parts]; the campaign wallet uses [parts, material].
const Flow=(()=>{
 const W=56,H=34,DT=.05,BELT=9,MAX=36,dirs=[[1,0],[0,1],[-1,0],[0,-1]];
 const targets={H:'待命',A:'深脉采矿场',B:'冷热调温站',C:'双炉精炼厂',D:'机件装配厂'};
 const items={B:'机身',K:'头部',P:'足部',W:'基础武器',F:'强化机身',N:'强化头部',V:'强化足部',J:'机枪',Z:'激光枪',E:'电磁炮',L:'轻型机',M:'中型机',T:'重型机',U:'强化台','*':'基础部件'};
 const colors={B:'#ffba61',K:'#67d7ee',P:'#a9b5ff',W:'#f68d66',F:'#ffcf7d',N:'#5af5e2',V:'#d3acff',J:'#ffad85',Z:'#63e5ff',E:'#ff8a95',L:'#fbc465',M:'#61e1cd',T:'#f58852',U:'#c2a2ff','*':'#b5c4cd'};
 const rates=[1,1.5,2.25],upgrade=[[28,1],[54,2]],raw=['B','K','P','W'],weapons=['J','Z','E'],strong={B:'F',K:'N',P:'V'};
 const D={},recipes={};
 const robot=k=>['L','M','T'].indexOf(k),table=m=>robot(m.k)>=0;
 function def(k,name,w,h,cost){D[k]={k,name,w,h,cost,out:robot(k)<0?2:4}}
 function recipe(out,sec,fee,inputs=[]){recipes[out]={out,sec,fee,inputs}}
 def('B','机身',3,3,[16,1]);recipe('B',8,[5,0]);
 def('K','头部',3,2,[14,1]);recipe('K',7,[4,1]);
 def('P','足部',3,2,[12,0]);recipe('P',6,[4,0]);
 def('W','基础武器',3,2,[16,1]);recipe('W',5,[3,0]);
 def('U','强化台',3,3,[22,1]);recipe('*',0,[0,0],['*']);
 recipe('F',12,[8,1],['B']);recipe('N',9,[7,1],['K']);recipe('V',12,[7,1],['P']);
 recipe('J',6,[3,0],['W']);recipe('Z',8,[5,0],['W']);recipe('E',12,[12,0],['W']);
 def('L','轻型机组装台',6,4,[34,2]);recipe('L',14,[5,1],['B','K','P','J']);
 def('M','中型机组装台',6,5,[48,3]);recipe('M',20,[14,2],['B','N','P','J','Z']);
 def('T','重型机组装台',6,5,[68,4]);recipe('T',28,[33,4],['F','K','V','Z','E']);
 const output=m=>m.k==='U'?(strong[m.source]||(m.source==='W'?m.weapon:'*')):m.k;
 const type=(s,m)=>output(m);
 function spec(m){
  let d=recipes[output(m)];
  return d
 }
 const plus=([x,y],[a,b])=>[x+a,y+b],minus=([x,y],[a,b])=>[x-a,y-b],same=(a,b)=>a[0]===b[0]&&a[1]===b[1],id=([x,y])=>y*W+x;
 const inside=([x,y])=>x>=0&&x<W&&y>=0&&y<H;
 const dims=m=>m.r%2?[D[m.k].h,D[m.k].w]:[D[m.k].w,D[m.k].h];
 const find=(s,i)=>s.nodes.find(a=>a.id===i),getIn=(s,m,i)=>s.belts.find(e=>e.b===m.id&&e.j===i),getOut=(s,m,i=0)=>s.belts.find(e=>e.a===m.id&&e.i===i);
 const cost=k=>{let d=typeof k==='string'?recipes[k]:spec(k);return d.inputs.reduce((t,c)=>c==='*'?t:plus(t,cost(c)),d.fee.slice())};
 const copy=x=>JSON.parse(JSON.stringify(x));
 function state(){return {v:7,nodes:[],belts:[],uid:0,bid:0,time:0,acc:0,ticks:0,spent:[0,0],total:[0,0,0],history:[],rev:0,lost:{},undoLabel:'',undoLoss:{}}}
 function ports(m,o){
  let d=D[m.k],n=o?d.out:spec(m).inputs.length;
  return Array.from({length:n},(_,i)=>{
   let x=o?d.w-1:0,y=n===1?Math.floor((d.h-1)/2):Math.round((d.h-1)*i/(n-1)),w=d.w,h=d.h;
   for(let j=0;j<m.r;j++) [x,y,w,h]=[h-1-y,x,h,w];
   let dir=(m.r+(o?0:2))%4,p=[x+m.x,y+m.y];
   return {m:m.id,o,i,p,dir,at:plus(p,dirs[dir]),type:o?output(m):spec(m).inputs[i],gate:o&&table(m)}
  })
 }
 function cells(m){let [w,h]=dims(m),a=[];for(let j=0;j<h;j++)for(let i=0;i<w;i++)a.push([i+m.x,j+m.y]);return a}
 function fit(s,m,skip=0){
  let taken=new Set(s.nodes.filter(a=>a.id!==skip).flatMap(a=>cells(a).map(id)));
  for(let e of s.belts)if(e.a!==skip&&e.b!==skip)for(let p of e.path)taken.add(id(p));
  return cells(m).every(p=>inside(p)&&!taken.has(id(p)))
 }
 function pay(b,c){if(b[1]<c[0]||b[0]<c[1])return false;b[1]-=c[0];b[0]-=c[1];return true}
 function node(s,k,x,y,r=0){
  return {id:s.uid+1,k,x,y,r,on:false,level:0,part:null,work:0,active:false,done:0,source:'*',weapon:'J',cursor:0,
   dest:robot(k)>=0?Array(4).fill('H'):[],sent:Array(D[k].out).fill(0),status:'off',why:'已关闭'}
 }
 function place(s,bag,k,x,y,r=0){
  if(!Object.hasOwn(D,k)||![x,y,r].every(Number.isInteger)||r<0||r>3)return '无效位置';
  let m=node(s,k,x,y,r);if(!fit(s,m))return '占地重叠或超出车间';
  if(!pay(bag,D[k].cost))return '建造物料或零件不足';
  s.uid++;s.nodes.push(m);return m
 }
 function allowed(s,b,j,k){
  if(k==='*'||robot(k)>=0)return false;
  if(b.k==='U')return j===0&&raw.includes(k)&&(b.source===k||(!b.active&&!b.part&&!s.belts.some(e=>e.a===b.id)));
  return spec(b).inputs[j]===k
 }
 function blocked(s,m){
  let used=new Set(s.nodes.filter(a=>a.id!==m.id).flatMap(o=>cells(o).map(id)));
  for(let e of s.belts)if(e.a!==m.id&&e.b!==m.id)for(let p of e.path)used.add(id(p));
  return cells(m).map(p=>({p,bad:!inside(p)||used.has(id(p))}))
 }
 // Straight segments only. The caller commits each corner. No graph search or obstacle detour.
 function trace(start,points,vertical=false){
  let a=[start],p=start.slice();
  for(let end of points){
   for(let j of vertical?[1,0]:[0,1]){
    while(p[j]!==end[j]){
     if(a.length>W*H||!Number.isInteger(end[j]))return [];
     p[j]+=Math.sign(end[j]-p[j]);a.push(p.slice())
    }
   }
  }
  return a
 }
 function corners(path){
  return path.filter((p,i)=>i&&i<path.length-1&&path[i-1][0]!==path[i+1][0]&&path[i-1][1]!==path[i+1][1])
 }
 function bridges(s){
  let at=new Map(),list=[];
  for(let e of s.belts.slice().sort((a,b)=>a.id-b.id))e.path.forEach((p,i)=>{
   if(at.has(id(p)))list.push({p,top:e.id,above:i,bottom:at.get(id(p)).e,below:at.get(id(p)).i});
   else at.set(id(p),{e:e.id,i})
  });
  return list
 }
 function route(s,u,v,pins=[]){
  if(!inside(u.at)||!inside(v.at))return null;
  return checkPath(s,u,v,trace(u.at,[...pins,v.at]))
 }
 function collisions(s,path){
  let busy=new Set(s.nodes.flatMap(m=>cells(m).map(id))),cross=new Map(),bad=[];
  const axis=(a,i)=>i&&i<a.length-1?(a[i-1][0]===a[i+1][0]?1:a[i-1][1]===a[i+1][1]?2:0):0;
  for(let e of s.belts)e.path.forEach((p,i)=>cross.set(id(p),cross.has(id(p))?0:axis(e.path,i)));
  for(let i=0;i<path.length;i++){
   let p=path[i],q=path[i-1],z=id(p);
   if(!inside(p)||busy.has(z)||i&&Math.abs(p[0]-q[0])+Math.abs(p[1]-q[1])!==1||
      cross.has(z)&&cross.get(z)+axis(path,i)!==3)bad.push(p);
   busy.add(z)
  }
  return bad
 }
 // Replay an exported route without recalculating a different shortest path.
 function checkPath(s,u,v,path){
  if(!path.length||!same(path[0],u.at)||!same(path.at(-1),v.at))return null;
  if(collisions(s,path).length)return null;
  return path.map(a=>a.slice())
 }
 function plan(s,a,i,b,j,pins=[],exact=null){
  let A=find(s,a),B=find(s,b),u=A&&ports(A,true)[i],v=B&&ports(B,false)[j];if(!u||!v||u.gate)return '需要一个输出和一个输入';
  if(getOut(s,A,i)||getIn(s,B,j))return '接口已占用，先断开原传送带';
  const loops=x=>x===a||s.belts.some(e=>e.a===x&&loops(e.b));
  if(loops(b))return '不允许回接到上游';
  let k=type(s,A);if(k==='*')return '先给强化台接入基础部件';
  if(!allowed(s,B,j,k))return B.k==="U"?"强化台只接基础部件。换料前先清空设备并断开出带": "这个入口需要"+items[v.type]+"，当前是"+items[k];
  let path=exact?checkPath(s,u,v,exact):route(s,u,v,pins);if(!path)return '路径被占用。换个拐点，只允许两条直段垂直交叉';
  return {a,i,b,j,path}
 }
 function connect(s,a,i,b,j,pins=[]){
  let e=plan(s,a,i,b,j,pins);if(typeof e==='string')return e;
  if(find(s,b).k==="U")find(s,b).source=output(find(s,a));e.q=e.path.map(()=>null);e.id=++s.bid;s.belts.push(e);s.rev++;return e
 }
 function relocate(s,m,x,y,r){
  if(![x,y,r].every(Number.isInteger)||r<0||r>3)return "无效坐标";let fresh={...m,x,y,r};if(!fit(s,fresh,m.id))return '位置被占用或超出边界';
  let affected=s.belts.filter(e=>e.a===m.id||e.b===m.id);
  let tmp={nodes:s.nodes.map(a=>a.id===m.id?fresh:a),belts:s.belts.filter(b=>!affected.includes(b))};
  let changes=[];
  for(let e of affected){
   let u=ports(find(tmp,e.a),true)[e.i],v=ports(find(tmp,e.b),false)[e.j],pins=corners(e.path).map(a=>a.slice());
   if(pins.length){
    let n=e.path.length;
    if(e.a===m.id){let j=e.path[0][0]===e.path[1][0]?0:1;pins[0][j]=u.at[j]}
    if(e.b===m.id){let j=e.path[n-1][0]===e.path[n-2][0]?0:1;pins.at(-1)[j]=v.at[j]}
   }
   let path=route(tmp,u,v,pins);
   if(!path)return '移动后无法接通，先断开相关传送带';
   let q=path.map(()=>null),t=path.length-1;
   for(let i=e.q.length-1;i>=0;i--)if(e.q[i]){
    if(t<0)return '新带太短，请先消化带上积货';
    let at=Math.max(e.q.slice(0,i).filter(Boolean).length,Math.min(t,path.length-e.q.length+i));
    q[at]=e.q[i];t=at-1
   }
   changes.push([e,path,q]);tmp.belts.push({...e,path})
  }
  Object.assign(m,fresh);changes.forEach(([e,path,q])=>Object.assign(e,{path,q}));s.rev++;return null
 }
 function refund(bag,c){bag[1]+=c[0];bag[0]+=c[1]}
 // Every edit is reversible at layout level. Paid parts on deleted belts are never in an undo record.
 const stack=new WeakMap(),title={Place:'放置',Move:'移动或旋转',Connect:'接带',Remove:'删除设备',Detach:'删除传送带',Boost:'升级',Power:'开关',PowerAll:'批量开关',Target:'设置去向',Recipe:'更改配方',ResetInput:'清空强化台'};
 const ledger=m=>upgrade.slice(0,m.level).reduce((n,v)=>plus(n,v),plus(D[m.k].cost,m.active||m.part?cost(m):[0,0]));
 const count=belts=>{let a={};for(let e of belts)for(let k of e.q)if(k)a[k]=(a[k]||0)+1;return a};
 const destroyed=(s,op,a={})=>{
  const m=find(s,a.id);
  if(op==='Undo'){let t=stack.get(s)?.at(-1);return t?s.belts.filter(e=>!t.belts.some(b=>b.id===e.id)):[]}
  return s.belts.filter(e=>op==='Remove'?(e.a===a.id||e.b===a.id):op==='Detach'?e.id===a.id:
    op==='Recipe'&&m&&m.weapon!==a.weapon?(m.k==='U'&&e.a===m.id):op==='ResetInput'&&m?.k==='U'&&(e.b===m.id||e.a===m.id))
 };
 function history(s){
  let hist=stack.get(s);if(!hist){hist=[];stack.set(s,hist)}
  return hist
 }
 function snapshot(s,op){
  return {op,nodes:copy(s.nodes),belts:s.belts.map(({q,...e})=>({...e,path:e.path.slice()}))}
 }
 function restoreEdit(s,bag,t){
  let nodes=[],belts=[],change=[0,0];
  for(let e of t.belts){
   let old=s.belts.find(a=>a.id===e.id),q=e.path.map(()=>null);
   if(old){
    let n=old.q.filter(Boolean).length;
    if(n>q.length)return '带上的货太多，先等它们送出再撤销';
    let end=q.length;
    for(let j=old.q.length-1;j>=0;j--)if(old.q[j]){
     end=Math.max(--n,Math.min(end-1,q.length-old.q.length+j));q[end]=old.q[j]
    }
   }
   belts.push({...e,q})
  }
  for(let m of s.nodes)change=minus(change,ledger(m));
  for(let n of t.nodes){
   let live=find(s,n.id),m=copy(n);
   if(live){
    m.done=live.done;m.sent=live.sent.slice();m.cursor=live.cursor;
    if(spec(live).inputs.join()===spec(m).inputs.join()&&output(m)===output(live)){
     m.active=live.active;m.part=live.part;m.work=live.work
    }else{m.active=false;m.part=null;m.work=0}
   }
   m.status=m.on?'wait':'off';m.why=m.on?'就绪':'已关闭';nodes.push(m);change=plus(change,ledger(m))
  }
  if(!pay(bag,change))return '余额不足，暂时无法恢复设备和机内物料';
  s.nodes=nodes;s.belts=belts
 }
 function change(s,bag,op,a={},consent=null){
  let hist=history(s),m=find(s,a.id),before=op==='Undo'?null:snapshot(s,op),sel=m?.id||0,wire=0;
  let lostBelts=destroyed(s,op,a),loss=count(lostBelts),hasLoss=Object.keys(loss).length>0;
  if(hasLoss&&JSON.stringify(consent)!==JSON.stringify(loss))return {needs:loss};
  if(!Object.hasOwn(title,op)&&op!=='Undo')return {error:'未知操作'};
  if(!m&&!['Place','Connect','Detach','Undo','PowerAll'].includes(op))return {error:'设备已不存在'};
  if(op==='Undo'){
   let t=hist.at(-1);if(!t)return {error:'没有可撤销的操作'};
   let err=restoreEdit(s,bag,t);if(err)return {error:err};
   hist.pop()
  }else if(op==='Place'){
   let n=place(s,bag,a.k,a.x,a.y,a.r);if(typeof n==='string')return {error:n};sel=n.id
  }else if(op==='Connect'){
   let pins=a.pins||[];
   if(![a.a,a.i,a.b,a.j].every(Number.isInteger)||!Array.isArray(pins)||pins.length>32||pins.some(p=>!Array.isArray(p)||p.length!==2||!p.every(Number.isInteger)||!inside(p)))return {error:'路径参数错误'};
   let b=connect(s,a.a,a.i,a.b,a.j,pins);if(typeof b==='string')return {error:b};wire=b.id
  }else if(op==='Move'){
   if(m.x===a.x&&m.y===a.y&&m.r===a.r)return {sel};
   let err=relocate(s,m,a.x,a.y,a.r);if(err)return {error:err}
  }else if(op==='Remove'){
   refund(bag,ledger(m));s.nodes=s.nodes.filter(n=>n!==m);sel=0
  }else if(op==='Detach'){
   if(!lostBelts.length)return {error:'传送带已不存在'};sel=0
  }else if(op==='Power'||op==='PowerAll'){
   if(typeof a.on!=='boolean')return {error:'开关参数错误'};
   for(let n of op==='PowerAll'?s.nodes:[m]){n.on=a.on;n.why=n.on?'就绪':'已关闭';n.status=n.on?'wait':'off'}
  }else if(op==='Target'){
   if(!table(m)||![-1,0,1,2,3].includes(a.i)||!['H','A','B','C','D','-'].includes(a.dest))return {error:'去向无效'};
   if(a.i<0)m.dest.fill(a.dest);else m.dest[a.i]=a.dest
  }else if(op==='Boost'){
   if(m.level>=2||!pay(bag,upgrade[m.level]))return {error:'余额不足或已满级'};
   m.level++
  }else if(op==='Recipe'||op==='ResetInput'){
   if(op==='ResetInput'&&m.k!=='U')return {error:'需要强化台'};
   if(op==='Recipe'){
    if(!(m.k==='U'&&m.source==='W'&&weapons.includes(a.weapon)))return {error:'无法使用这个配方'};
    if(m.weapon===a.weapon)return {sel}
   }
   if(m.active||m.part)refund(bag,cost(m));
   m.work=0;m.part=null;m.active=false;
   if(op==='ResetInput'){m.source='*';m.weapon='J'}else m.weapon=a.weapon;
   m.status=m.on?'wait':'off';m.why=m.on?'等待部件':'已关闭'
  }
  if(before){s.belts=s.belts.filter(e=>!lostBelts.includes(e));hist.push(before);if(hist.length>50)hist.shift()}
  for(let [k,v] of Object.entries(loss))s.lost[k]=(s.lost[k]||0)+v;
  s.rev++;s.undoLabel=title[hist.at(-1)?.op]||'';s.undoLoss=count(destroyed(s,'Undo'));
  return {sel,wire,loss}
 }
 function head(e){return e?.q.at(-1)}
 function reason(m,st,t){m.status=st;m.why=t}
 function beltStep(s,emit){
  for(let m of s.nodes)if(m.on&&m.part&&table(m)){
   m.block=true;
   for(let k=0;k<4;k++){
    let i=(m.cursor+k)%4,d=m.dest[i];if(d==='-')continue;
    let t=robot(m.k),no=m.id+'.'+(i+1),weapon=spec(m).inputs.slice(3).join('');
    if(emit(t,d,no,weapon)){
     s.history.unshift({at:s.time,k:m.k,dest:d,no,station:m.id,i,weapon});
     s.history.length=Math.min(16,s.history.length);m.part=null;m.block=false;m.cursor=(i+1)%4;m.sent[i]++;s.total[t]++
    }
    break
   }
  }
  for(let e of s.belts)for(let i=e.q.length-1;i>=1;i--)if(!e.q[i]&&e.q[i-1]){e.q[i]=e.q[i-1];e.q[i-1]=null}
  for(let m of s.nodes)if(m.on&&m.part&&!table(m)){
   for(let j=0;j<2;j++){
    let i=(m.cursor+j)%2,e=getOut(s,m,i);
    if(e&&!e.q[0]){e.q[0]=m.part;m.part=null;m.sent[i]++;m.cursor=1-i;break}
   }
  }
 }
 function step(s,bag,emit){
  s.time=++s.ticks*DT;
  if(s.ticks%BELT===0)beltStep(s,emit);
  for(let m of s.nodes){
   if(!m.on){reason(m,'off','已关闭');continue}
   if(m.part){
    if(table(m))reason(m,m.block?'jam':'run',m.dest.every(d=>d==='-')?'出口已停用':m.block?'在役名额已满':'准备出机');
    else {
     let out=[getOut(s,m,0),getOut(s,m,1)].filter(Boolean);
     if(out.some(e=>!e.q[0]))reason(m,'run','等待传送');else reason(m,'jam',out.length?'出口堵塞':'未接传送带')
    }
    continue
   }
   let d=spec(m);
   if(!m.active){
    if(!d.sec){reason(m,'wait','等待接入部件');continue}
    let belts=d.inputs.map((k,i)=>getIn(s,m,i)),miss=d.inputs.findIndex((k,i)=>head(belts[i])!==k);
    if(miss>=0){reason(m,'wait','缺'+items[d.inputs[miss]]);continue}
    if(!pay(bag,d.fee)){reason(m,'fund',bag[1]<d.fee[0]?'缺物料':'缺零件');continue}
    for(let e of belts)e.q[e.q.length-1]=null;
    s.spent=plus(s.spent,d.fee);m.active=true
   }
   reason(m,'run',table(m)?'组装中':m.k==='U'?'加工中':'生产中');
   m.work+=DT*rates[m.level];
   if(m.work+1e-7>=d.sec){
    m.work=0;m.done++;m.part=d.out;m.active=false;m.block=false;
    reason(m,'run',table(m)?'等待出机':'准备传送')
   }
  }
  if(history(s).at(-1)?.op==='Connect')s.undoLoss=count(destroyed(s,'Undo'))
 }
 function tick(s,bag,dt,emit){s.acc+=dt;while(s.acc+1e-9>=DT){s.acc-=DT;step(s,bag,emit)}}
 function progress(m){return m.part?1:m.work/(spec(m).sec||1)}
 function blue(which){
  let s=state(),b=[9999,9999];
  function lane(t,X,Y,n,cross=false){
   let R=n-7,q=R-1,a=t==='T'?7:6;
   function put(k,x,y,weapon){let m=place(s,b,k,X+x,Y+y);if(typeof m==='string')throw Error(k+m);m.on=true;if(weapon)m.weapon=weapon;return m}
   function link(f,g,j=0,i=0,pins=[]){
    let e=connect(s,f.id,i,g.id,j,pins.map(([x,y])=>[x+X,y+Y]));
    if(typeof e==='string')throw Error([t,f.k,g.k,j,i,e].join(' / '))
   }
   const rowK=cross?8:4,rowP=cross?4:7;
   let j=put(t,R,4),body=put('B',0,0),head=put('K',0,rowK),foot=put('P',0,rowP),base=put('W',0,12);
   if(t==='T'){
    let f=put('U',a,0),p=put('U',a,7);link(body,f);link(foot,p);body=f;foot=p
   }
   if(t==='M'){
    let h=put('U',a,rowK);link(head,h);head=h
   }
   let w1=put('U',a,11,t==='T'?'Z':'J');link(base,w1);
   let w2;
   if(t!=='L'){w2=put('U',a,14,t==='T'?'E':'Z');link(base,w2,0,1,[[4,13],[4,15]])}
   link(body,j,0,0,[[q,0]]);
   let turn=cross?Math.floor((q+a+3)/2):q-1;
   link(head,j,1,0,[[turn,rowK],[turn,5]]);
   link(foot,j,2,0,[[cross?7:q-2,rowP],[cross?7:q-2,6]]);
   link(w1,j,3,0,[[q-1,11],[q-1,7]]);
   if(w2)link(w2,j,4,0,[[q,14],[q,8]]);
   return j
  }
  if(which==='empty')return s;
  if(which==='five'){
   lane('L',1,0,18);lane('M',19,0,19);lane('L',38,0,18);
   lane('M',2,17,25,true);lane('T',29,17,26);return s
  }
  if(which==='mixed'){lane('M',3,8,24,true);lane('T',30,8,24);return s}
  if(which==='twins'){
   function add(k,x,y){let m=place(s,b,k,x,y);m.on=true;return m}
   let top=add('L',34,6),low=add('L',34,25),sources=raw.map((k,i)=>add(k,15,10+4*i)),gun=add('U',21,21);
   connect(s,sources[3].id,0,gun.id,0);sources[3]=gun;
   for(let i=0;i<4;i++)for(let j=0;j<2;j++){
    let f=sources[i],col=j?32-i:25+i,to=j?low:top;
    let e=connect(s,f.id,j,to.id,i,[[col,ports(f,true)[j].at[1]],[col,to.y+i]]);
    if(typeof e==='string')throw Error(e)
   }
   return s
  }
  let j=lane(which==='heavy'?'T':which==='medium'||which==='bridge'?'M':'L',16,8,24,which==='bridge');
  if(which==='jam')s.nodes.find(m=>m.k==='B').on=false;
  if(which==='duo')j.dest=['D','H','A','C'];return s
 }
 function blueprint(s){return {version:7,size:[W,H],nodes:s.nodes.map(({id,k,x,y,r,on,level,source,weapon,dest})=>({id,k,x,y,r,on,level,source,weapon,dest:dest.slice()})),belts:s.belts.map(({a,b,i,j,path})=>({a,b,i,j,path:path.map(p=>p.slice())}))}}
 function restore(bp){
  if(bp.version!==7||JSON.stringify(bp.size)!==JSON.stringify([W,H])||!Array.isArray(bp.nodes)||!Array.isArray(bp.belts)||bp.nodes.length>310||bp.belts.length>620)throw Error('蓝图版本或大小不符');
  let s=state(),b=[99999,99999];
  for(let v of bp.nodes){
   if(!Number.isSafeInteger(v.id)||v.id<=0||v.id>1e7||find(s,v.id)||!Object.hasOwn(D,v.k)||typeof v.k!=='string'||typeof v.on!=='boolean'||![0,1,2].includes(v.level))throw Error('设备参数错误');
   let m=place(s,b,v.k,v.x,v.y,v.r);if(typeof m==='string')throw Error(m);
   if(![...raw,'*'].includes(v.source)||!weapons.includes(v.weapon)||!Array.isArray(v.dest)||v.dest.length!==m.dest.length||v.dest.some(d=>!['-','H','A','B','C','D'].includes(d)))throw Error('配方参数错误');
   Object.assign(m,{id:v.id,level:v.level,on:v.on,source:v.source,weapon:v.weapon,dest:v.dest.slice()});s.uid=Math.max(s.uid,m.id)
  }
  for(let v of bp.belts){
   let path=v.path;
   if(!Array.isArray(path)||!path.length||path.length>W*H||![v.i,v.j].every(Number.isInteger)||path.some(p=>!Array.isArray(p)||p.length!==2||!p.every(Number.isInteger)||!inside(p)))throw Error('错误带格');
   let e=plan(s,v.a,v.i,v.b,v.j,[],path);
   if(typeof e==='string'||find(s,v.b).k==='U'&&find(s,v.b).source!==output(find(s,v.a)))throw Error('传送带连接无效');
   e.q=path.map(()=>null);e.id=++s.bid;s.belts.push(e)
  }
  return s
 }
 const warm=k=>({jam:151,heavy:46,medium:29,twins:38,mixed:55,bridge:53,five:72,empty:0,light:28,duo:39})[k]||0;
 return {D,W,H,DT,BELT,MAX,warm,blocked,collisions,trace,corners,bridges,checkPath,items,colors,targets,robot,raw,strong,weapons,recipes,spec,output,table,rates,upgrade,state,cells,fit,node,dims,ports,find,getIn,getOut,type,allowed,plan,cost,change,ledger,count,destroyed,tick,progress,blue,blueprint,restore,head,same,dirs}
})();
