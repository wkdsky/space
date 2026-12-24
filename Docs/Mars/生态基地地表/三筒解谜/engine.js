'use strict';
// ARES-07 / M2. No DOM or canvas. A base seed and a round number reconstruct a puzzle.
const PI=Math.PI,T=PI*2,D=PI/180,lim=(v,l,h)=>Math.min(h,Math.max(l,v)),diff=a=>((a+540)%360)-180;
const P=1054,Z=[0,350,589,825],MaxA=270,lowS=90,highS=180;
const pos=(i,v)=>P-(P-Z[i])*cam(v-135),mag=(i,v,s)=>(P-s)/(pos(i,v)-s);
const spot=s=>.36+.94*(s-lowS)/(highS-lowS),pixelSoft=(i,v,s)=>spot(s)*(mag(i,v,s)-1);
const pitch=i=>i?MaxA:highS-lowS,lower=i=>i?0:lowS,fpos=(i,v)=>(v-lower(i))/pitch(i);
const A_TOL=1.7,M_TOL=.019;
const seq=n=>Array.from({length:n},(_,i)=>i);
function random32(seed){
 let x=seed>>>0;
 return function(){
  x=(Math.imul(x,1664525)+1013904223)>>>0;
  let y=x;y=Math.imul(y^(y>>>16),0x7feb352d);y=Math.imul(y^(y>>>15),0x846ca68b);
  return ((y^(y>>>16))>>>0)/4294967296
 }
}
function shuffled(a,r){
 a=a.slice();for(let i=a.length-1;i>0;i--){let j=Math.floor(r()*(i+1));[a[i],a[j]]=[a[j],a[i]]}return a
}
const motifs=[
 ['grid', '井格', '井字网', '数一数宽缝两边的格子，四个方向都平行也可能差一格。'],
 ['brick', '砖格', '错列砖格', '相邻砖缝错开半格。看完整的两列，再比较哪一处横缝先错开。'],
 ['hex', '蜂巢', '六角蜂巢', '让内圈交点对齐，再朝三个方向查看外面两排蜂房。'],
 ['tri', '三角', '三角网', '沿三组平行边分别往外看，留意末端是否出现重影。'],
 ['rosette', '弧窗', '四弧窗', '看相邻两窗围出来的细叶形，比较它们在两侧的宽度。'],
 ['oct', '八角', '八角窗格', '先比对相邻两窗之间的小菱形，再看另一侧的窗距。'],
 ['rhomb', '菱网', '斜菱网', '两组斜线都平行时，再看较宽的菱格落在哪一行。'],
 ['tooth', '齿格', '咬合齿格', '检查相邻齿尖和凹口的间隔，尤其注意靠边的两组。'],
 ['step', '榫格', '榫卯格', '先看凸台如何嵌进凹口，再对照远端榫缝的宽窄。'],
 ['cut', '切角', '对角折线', '找到成对折角后，再数它们之间隔了几组短折线。'],
 ['petal', '四瓣', '四瓣叶', '沿对角线对照叶尖，确认相邻的两列都保持相同间距。'],
 ['lace', '弧扣', '四向弧扣', '内侧弧扣对齐后，观察较远的一排弧口有没有变宽。'],
 ['lozenge', '菱扣', '菱形扣', '比较相邻两组菱扣围出的空白，尤其留意边缘的间距。'],
 ['pin', '旋臂', '四折旋臂', '从一个折点向四周看，检查最远一排短臂末端的位置。'],
 ['gate', '门框', '四向门框', '检查相邻门框之间的细缝，比较两边露出的虚线。'],
 ['delta', '三弦', '三弦星', '找到交替排列的星尖后，检查远处相邻凹角的间距。'],
 ['hook', '回钩', '双回钩', '同时观察一对开口，再比较远侧钩尾与下一组的间距。'],
 ['fork', '分叉', '双向分叉', '先对照成对的分叉点，再看两边的枝尖是否接到同一条格边。'],
 ['ring', '圆环', '圆环阵', '顺着一排圆心向外看，比较最外侧相邻两环的空隙。'],
 ['eight', '双环', '双环结', '不要只盯着一对环。比较两侧整排的交叉点间距。'],
 ['star', '星芒', '四芒星', '先比长短星角，再观察视野两侧的星尖是否都压住虚线。'],
 ['sun', '轮齿', '八齿轮', '轮齿在多个方向上相似。沿整排比较轮心的间距。'],
 ['plus', '十字', '短臂十字', '比较连续三个十字的中心距，检查短臂之间露出的空白。'],
 ['hour', '沙漏', '交叉沙漏', '核对两排交叉点，看看哪一端的底边与虚线错开。'],
 ['clover', '四叶', '四叶草', '四个叶瓣容易对上。沿一排凹口检查远处的间距。'],
 ['shuttle', '梭格', '双尖梭', '看成对的尖角之间留了多少空白，再比较相邻两列。'],
 ['crest', '十框', '空心十字', '检查相邻凹角之间的留白，再看远端的短边能否全部对齐。']
].map(([key,short,name,hint],id)=>({id,key,short,name,hint}));
const range9=seq(9), bankId=i=>Math.floor(i/9);
let memoSeed=-1,memoPlan;
// Every offset pair occurs once in a 9x9 toroidal traversal. Consecutive blocks
// change one offset, leaving at least 3 legal rows for the next round.
function schedule(seed){
 seed=seed>>>0;
 if(seed===memoSeed)return memoPlan;
 const r=random32(seed^0x71c39d2b);
 const maps=seq(3).map(b=>shuffled(range9,r).map(i=>9*b+i));
 const free=(a,b)=>a.every(x=>!b.includes(x));
 for(let attempt=0;attempt<=8;attempt++){
  const rounds=[];let last=[],first=[];
  for(let b=0;b<81;b++){
   const u=Math.floor(b/9),v=(b%9-u+9)%9;
   const table=range9.map(k=>[maps[0][k],maps[1][(k+u)%9],maps[2][(k+v)%9]]);
   let order=range9;
   if(attempt<8){
    const choices=shuffled(range9,r);
    let head=choices.filter(k=>free(table[k],last)).slice(0,3);
    let rest=choices.filter(k=>!head.includes(k));
    if(b===80){
     let tail=rest.filter(k=>free(table[k],first)).slice(0,3);
     if(tail.length!==3)break;
     rest=[...rest.filter(k=>!tail.includes(k)),...tail]
    }
    order=[...head,...rest]
   }
   for(let j=0;j<9;j+=3){
    const row=order.slice(j,j+3).map(k=>table[k]);
    rounds.push(row);last=row.flat();if(rounds.length===1)first=last
   }
  }
  if(rounds.length===243){memoSeed=seed;memoPlan=rounds;return rounds}
 }
 throw Error('Schedule')
}
const periods=[90,180,120,60,90,90,180,90,90];
const cam=(angle)=>Math.pow(1.075,angle/180);
const tenth=v=>Math.round(v*10)/10;
// The two postures give the same geometrical magnification to rounding.
// The nonuniform row/column spacings distinguish the exact solution.
function alternate(tube){
 const g=tube.goal,h=tube.turn;
 return [tenth(P-(P-g[0])*cam(h)),...g.slice(1).map(a=>tenth(a+h))]
}
function puzzle(seed,round=1){
 seed=seed>>>0;
 if(!Number.isSafeInteger(round)||round<1||round>0xffffffff)throw RangeError('round');
 const r=random32(seed^Math.imul(round,0x9e3779b9)),ri=(a,b)=>a+Math.floor(r()*(b-a+1));
 const sets=shuffled(schedule(seed)[(round-1)%243],r);
 const tubes=sets.map(ids=>{
  const order=shuffled(ids,r),period=periods[ids[0]];
  const turn=(r()<.5?-1:1)*period;
  const high=ri(({60:1220,90:1330,120:1440,180:1630})[period],1740)/10;
  const goal=[turn>0?high:tenth(P-(P-high)*cam(period))];
  for(let j=1;j<4;j++)goal.push((ri(100,(260-period)*10)+(turn<0?period*10:0))/10);
  const other=alternate({goal,turn});
  // Start near either candidate, so the starting position does not identify it.
  const bias=ri(-70,70),lead=bias>0?goal:other;
  const start=[tenth(lead[0]+(lead[0]>135?-1:1)*(6.8+Math.abs(bias)/10))];
  const close=ri(1,3);
  for(let j=1;j<=3;j++){
   const a=goal[j],sign=a<100?1:a>170?-1:(r()<.5?-1:1);
   let v=j===close?lead[j]+ri(40,120)/10*(lead[j]>135?-1:1):a+sign*ri(315,960)/10;
   start.push(tenth(v))
  }
  return {ids:ids.slice(),order,goal,start,turn,tilt:ri(-380,380)/10,name:motifs[ids[0]].short+motifs[ids[2]].short}
 });
 return {version:'M2',seed,round,tubes}
}
function evaluateTube(t,p,goal){
 const a=[0],f=[0],ok=[false],aim=[false];
 for(let i=1;i<=3;i++){
  a[i]=goal[i]-p[i];f[i]=mag(i,p[i],p[0])/mag(i,goal[i],goal[0])-1;
  aim[i]=p[i]>=0&&p[i]<=MaxA&&Math.abs(a[i])<=A_TOL+1e-9;
  ok[i]=aim[i]&&Math.abs(f[i])<=M_TOL+1e-9
 }
 f[0]=mag(1,goal[1],p[0])/mag(1,goal[1],goal[0])-1;
 ok[0]=p[0]>=lowS&&p[0]<=highS&&Math.abs(f[0])<=M_TOL+1e-9;
 return {a,f,ok,aim,done:ok.every(Boolean),oriented:aim.slice(1).filter(Boolean).length}
}
function projection(tube,i,p,physical=false){
 let g=tube.goal;
 return {deg:tube.tilt+p[i]-g[i],scale:(physical?1:mag(i,p[i],p[0]))/mag(i,g[i],g[0])}
}
// Paths are polylines in the calibrated, unrotated receiver plane. One plate is
// a list of cells {x,y,paths}, each path a flat list x0,y0,x1,y1,... in screen units.
// M2 basis: each lattice has an exact discrete rotation before the unequal
// spacing map. The rotation permutes tiles and rotates all their inserts.
const tau=(n,m)=>(n%m+m)%m;
const polarPt=(a,r=1)=>[Math.cos(a)*r,Math.sin(a)*r];
const point=(p,q,t)=>[p[0]+(q[0]-p[0])*t,p[1]+(q[1]-p[1])*t];
const add=(p,q)=>[p[0]+q[0],p[1]+q[1]];
const loop=a=>[...a,a[0]];
function sample(n,fn){return Array.from({length:n+1},(_,j)=>fn(j/n))}
function quadratic(a,b,c){return sample(9,t=>point(point(a,b,t),point(b,c,t),t))}
const rotate=([x,y],a)=>[x*Math.cos(a)-y*Math.sin(a),y*Math.cos(a)+x*Math.sin(a)];
const triClass=(()=>{
 let m=new Map;
 const key=(k,j,z)=>tau(k,3)+3*tau(j,3)+9*z;
 for(let start=0;start<9;start++){
  let k=start%3,j=Math.floor(start/3),z=0;
  if(m.has(key(k,j,z)))continue;
  for(let r=0;r<6;r++){
   m.set(key(k,j,z),r);
   [k,j,z]=[-1-j,k+j+z,1-z]
  }
 }
 return (k,j,z)=>m.get(key(k,j,z))
})();
function cells(frame,limit){
 const out=[];
 function cell(x,y,edge,rot){
  if(x*x+y*y>(limit+10)**2)return;
  let R=1e5;
  for(let m=0;m<edge.length;m++){
   let a=edge[m],b=edge[(m+1)%edge.length],dx=b[0]-a[0],dy=b[1]-a[1];
   let s=lim(-(dx*a[0]+dy*a[1])/(dx*dx+dy*dy||1),0,1);
   R=Math.min(R,Math.hypot(a[0]+dx*s,a[1]+dy*s))
  }
  out.push({x,y,edge,R,rot})
 }
 const h=Math.sqrt(3)/2,n=Math.ceil((limit+55)/23)+1;
 const quad=(a,b)=>[[-a,-b],[a,-b],[a,b],[-a,b]];
 const W=[36,34,24,51,43,40,24,41,42][frame];
 const side=(shape)=>{
  let pts=[];
  for(let q=0;q<4;q++)for(const p of shape(q))pts.push(rotate(p,q*PI/2));
  return pts
 };
 const R=W/2;
 let square=quad(R,R);
 if(frame===4)square=side(q=>sample(10,t=>[(2*t-1)*R,-R+5.4*Math.sin(PI*t)]).slice(0,-1));
 if(frame===5)square=side(q=>[[-R+8,-R],[R-8,-R]]);
 if(frame===7)square=side(q=>[[-R,-R],[-.43*R,-R],[0,-R+(q%2?-6:6)],[.43*R,-R]]);
 if(frame===8)square=side(q=>[[-R,-R],[-.36*R,-R],[-.36*R,-R+(q%2?-4.8:4.8)],[.36*R,-R+(q%2?-4.8:4.8)],[.36*R,-R]]);
 const copies=seq(4).map(m=>square.map(p=>rotate(p,m*PI/2)));
 for(let j=-n;j<=n;j++)for(let k=-n;k<=n;k++){
  const a=tau(k,2),b=tau(j,2);
  if(frame===1){
   cell((k+.5)*34,(j+.25+.5*a)*44,quad(17,22),PI*a+PI/2*tau(k+j,2))
  }else if(frame===2){
   cell(W*(1+1.5*k),W*h*(k+2*j),seq(6).map(q=>polarPt(q*PI/3,W)),tau(k-j,3)*T/3)
  }else if(frame===3){
   for(let z=0;z<=1;z++){
    const d=(z+1)/3,sgn=z?-1:1;
    cell(W*(k+d+(j+d)/2),W*h*(j+d),[[-W/2,-sgn*h*W/3],[W/2,-sgn*h*W/3],[0,sgn*h*W*2/3]],triClass(k,j,z)*PI/3)
   }
  }else if(frame===6){
   cell((k+j+1)*24,(k-j)*17,[[24,0],[0,17],[-24,0],[0,-17]],a*PI+tau(k+j,2)*PI/2)
  }else{
   const m=b?3-a:a;
   cell((k+.5)*W,(j+.5)*W,copies[m],m*PI/2)
  }
 }
 return out
}
// Unequal spacings repeat across the entire mask; there is no central symbol.
function warp(u,axis,frame){
 const span=axis?115:109;
 let q=Math.abs(tau(u+span,2*span)-span);
 let t=lim((q-(axis?26:32))/(axis?66:60),0,1);
 return u+(axis?-.136:.187)+(axis?-3.95:4.6)*[1,.53,.73,1,1.20,1,.50,1,1][frame]*t*t*(3-2*t)
}
function ray(edge,a){
 const [dx,dy]=polarPt(a);let r=1e6;
 for(let i=0;i<edge.length;i++){
  const [x,y]=edge[i],[u,v]=edge[(i+1)%edge.length],ex=u-x,ey=v-y,den=dx*ey-dy*ex;
  if(Math.abs(den)<1e-9)continue;
  let t=(x*dy-y*dx)/den,s=(x*ey-y*ex)/den;
  if(t>=-1e-8&&t<=1+1e-8&&s>0)r=Math.min(r,s)
 }
 return r
}
function bridges(id,{R,rot,edge}){
 const list=[],spin=rot+PI/4;
 const at=(a,v)=>polarPt(a,v*R),rim=a=>polarPt(a,ray(edge,a)),put=(...p)=>list.push(p);
 if(id===9){
  for(let a of [spin,spin+PI])put(rim(a-.51),at(a,.68),rim(a+.51))
 }else if(id===10){
  for(let n=0;n<4;n++){
   let a=rot+(n*2/4-.5)*PI,b=at(a,.55),e=rim(a),m=point(b,e,.5),v=at(a+PI/2,.25);
   put(...quadratic(b,add(m,v),e),...quadratic(e,add(m,[-v[0],-v[1]]),b).slice(1))
  }
 }else if(id===11){
  for(let n=0;n<4;n++){
   const a=spin+n*PI/2;
   put(...quadratic(rim(a-.32),at(a,.24),rim(a+.32)))
  }
 }else if(id===12){
  for(let a of [spin,spin+PI])put(...loop([rim(a),at(a+.29,.82),at(a,.52),at(a-.29,.82)]))
 }else if(id===13){
  for(let n=0;n<4;n++){
   const a=rot+n*T/4;
   put(at(a,.64),at(a+.54,.81),rim(a+.54))
  }
 }else if(id===14){
  for(let n=0;n<4;n++){
   const a=rot+n*PI/2;
   put(rim(a-.38),at(a-.34,.76),at(a+.34,.76),rim(a+.38))
  }
 }else if(id===15){
  const a=rot-PI/2;
  const v=seq(3).map(n=>rim(a+T*n/3));
  put(...loop(v.flatMap((p,n)=>[p,at(a+T*(n+.5)/3,.65)])))
 }else if(id===16){
  for(let a of [rot,rot+PI])put(rim(a+.57),at(a+.57,.8),at(a-.28,.83),at(a-.28,.55))
 }else{
  for(let a of [rot+PI/4,rot+5*PI/4]){
   const m=at(a,.8);put(at(a,.602),m);put(rim(a-.43),m,rim(a+.43))
  }
 }
 return list
}
function insert(id,{R,rot}){
 let p=[];
 switch(id){
  case 18:p=seq(32).map(i=>polarPt(i*T/32,.52));break;
  case 19:p=seq(40).map(i=>{let a=i*T/40;return [.45*Math.sin(2*a),.59*Math.sin(a)]});break;
  case 20:
    p=seq(8).map(i=>polarPt(i*PI/4,i%2?.21:i%4?.64:.51));break;
  case 21:p=seq(8).flatMap(i=>[polarPt(i*PI/4,.56),polarPt(i*PI/4+.16,.38)]);break;
  case 22:p=[[-.51,0],[.51,0],[0,0],[0,-.62],[0,.62]];break;
  case 23:p=[[-.43,-.45],[.43,-.45],[-.43,.45],[.43,.45]];break;
  case 24:p=seq(48).map(i=>polarPt(i*T/48,.455+.149*Math.cos(i*4*T/48)));break;
  case 25:p=[[-.61,0],[-.22,-.32],[.22,-.32],[.61,0],[.22,.32],[-.22,.32]];break;
  case 26:p=seq(4).flatMap(i=>[[.17,.17],[.17,.57],[-.17,.57]].map(a=>rotate(a,i*PI/2)));break;
 }
 const a=rot+(id===25?PI/4:0),ca=Math.cos(a)*R*.96,sa=Math.sin(a)*R*.96;
 const transform=([x,y])=>[x*ca-y*sa,x*sa+y*ca];
 if(id===22)return [p.slice(0,2).map(transform),p.slice(-2).map(transform)];
 return [loop(p.map(transform))]
}
// Inverse projection constructs each plate so all chosen motifs fit the same cells.
// Radius includes the entire mechanical travel, movable light and the glass bezel.
function buildPlates(tube,preview=false){
 const radii=tube.order.map((id,n)=>{
  if(preview)return 161;
  let i=n+1,m=mag(i,tube.goal[i],tube.goal[0]);
  return Math.max(88*m,112*m/mag(i,0,lowS))+55
 });
 const all=cells(tube.ids[0],Math.max(...radii)),plates=[null];
 for(let n=0;n<3;n++){
  const id=tube.order[n],type=bankId(id),paths=[];
  for(const cell of all){
   const {x,y,R,edge}=cell;if(x*x+y*y>radii[n]*radii[n])continue;
   const group=type===0?[loop(edge)]:type===1?bridges(id,cell):insert(id,cell);
   paths.push({x,y,paths:group.map(p=>p.flatMap(([u,v])=>[warp(x+u,0,tube.ids[0]),warp(y+v,1,tube.ids[0])]))})
  }
  plates.push(paths)
 }
 return plates
}
const MarsMix={motifs,schedule,puzzle,periods,alternate,projection,evaluateTube,buildPlates,mag,pos,constants:{P,Z,A_TOL,M_TOL,MaxA,lowS,highS}};
if(typeof module!=='undefined'&&module.exports)module.exports=MarsMix;
