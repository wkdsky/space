'use strict';
const {schedule,puzzle,motifs,projection,buildPlates,mag,evaluateTube}=require('./engine');
const assert=require('node:assert/strict');
let maxF=0,seenPos=new Set();const {alternate}=require('./engine');
for(let s=0;s<128;s++){
 const seed=Math.imul(s,2654435761)>>>0, plan=schedule(seed);
 let keys=new Set(),last=plan[242].flat();
 for(let i=0;i<243;i++){
  const ids=plan[i].flat();
  assert(new Set(ids.concat(last)).size===18);last=ids;
  if(i%3===0)assert(new Set(plan.slice(i,i+3).flat(2)).size===27)
  for(let triple of plan[i])keys.add(triple.join())
  for(let tube of puzzle(seed,i+1).tubes){
   let {start,goal,order}=tube;assert.equal(new Set(order).size,3);
   order.forEach((x,j)=>seenPos.add(x+'-'+j));
   assert.deepEqual(order.slice().sort((a,b)=>a-b),tube.ids)
   assert(evaluateTube(0,goal,goal).done);assert(!evaluateTube(0,start,goal).done);
   const other=alternate(tube);
   assert(!evaluateTube(0,other,goal).done);
   for(let i=1;i<=3;i++){
    const d=projection(tube,i,other);
    assert(Math.abs(d.deg-tube.tilt-tube.turn)<1e-8);
    maxF=Math.max(maxF,Math.abs(d.scale-1));
    assert(Math.abs(d.scale-1)<.001);
    assert(Math.abs(other[i]-goal[i])>59.99);
    for(let a=0;a<270;a+=10)assert(mag(i,a+10,goal[0])>mag(i,a,goal[0]));
   }
   for(let p of [goal,start,other])assert(p.every((v,i)=>i?v>=0&&v<=270:v>=90&&v<=180));
   const offset=goal.slice();offset[0]+=8;assert(!evaluateTube(0,offset,goal).done);
   const gains=[1,2,3].map(i=>projection(tube,i,offset).scale);assert(gains[0]>gains[1]&&gains[1]>gains[2]&&gains[2]>1)
   for(let i=1;i<=3;i++){
    const sol=projection(tube,i,goal);assert(Math.abs(sol.scale-1)<1e-9&&Math.abs(sol.deg-tube.tilt)<1e-9);
    const p=goal.slice();p[i]+=1.70;assert(evaluateTube(0,p,goal).done);
    p[i]+=.001;assert(!evaluateTube(0,p,goal).done);
    assert(mag(i,goal[i]+1,goal[0])>mag(i,goal[i],goal[0]));
   }
  }
 }
 assert.equal(keys.size,729);
}
assert.equal(seenPos.size,81)
console.log('128 seeds x 243 rounds. 93312 tubes, 27 motifs in all slots. Checks OK.');
// Test the exact centreline, then measure visible ink on a 2 px / unit disk.
const N=430,H=N/2,radius=106.5,disk=Math.PI*(radius*2)**2;
console.log("Maximum scale error on alternate:",maxF);
let lo=1,hi=0,minInk=1,minContrib=1,minRad=Infinity,templates=0,checked=0;
const keyset=new Set();
function analyse(layer,label){
 let closest=[],mask=new Uint8Array(N*N);
 for(const c of layer)for(const p of c.paths){
  for(let i=0;i+3<p.length;i+=2){
   let [x,y,u,v]=p.slice(i,i+4);assert([x,y,u,v].every(a=>Number.isFinite(a)&&Math.abs(a)<235));
   let dx=u-x,dy=v-y,den=dx*dx+dy*dy;
   if(den<1e-14)continue;
   const l=Math.max(0,Math.min(1,-(x*dx+y*dy)/den)),px=x+dx*l,py=y+dy*l;
   closest.push([Math.hypot(px,py),px,py]);
   const lft=Math.max(0,Math.floor(Math.min(x,u)*2+H-2)),rt=Math.min(N-1,Math.ceil(Math.max(x,u)*2+H+2));
   const top=Math.max(0,Math.floor(Math.min(y,v)*2+H-2)),end=Math.min(N-1,Math.ceil(Math.max(y,v)*2+H+2));
   for(let b=top;b<=end;b++)for(let a=lft;a<=rt;a++){
    const cx=(a-H)/2,cy=(b-H)/2;if(cx*cx+cy*cy>radius*radius)continue;
    const f=Math.max(0,Math.min(1,((cx-x)*dx+(cy-y)*dy)/den));
    if((cx-x-f*dx)**2+(cy-y-f*dy)**2<=.75**2)mask[b*N+a]=1
   }
  }
 }
 closest.sort((a,b)=>a[0]-b[0]);
 const [r,x,y]=closest[0];minRad=Math.min(r,minRad);
 const b=closest.find(v=>Math.hypot(v[1]-x,v[2]-y)>.000001);
 assert(r>.000001&&r<30&&b[0]-r>1e-8,label+' nearest point ambiguous');
 templates++;
 return mask
}
let worst=[];
for(let f=0;f<9;f++){
 const A=[],B=[],C=[];
 for(let j=0;j<9;j++){
  const q=[f,j+9,j+18],p=buildPlates({order:q,ids:q},true);
  if(j===0)A.push(analyse(p[1],q[0]));
  B.push(analyse(p[2],q[0]+'-'+q[1]));C.push(analyse(p[3],q[0]+'-'+q[2]));
 }
 for(let j=0;j<9;j++)for(let k=0;k<9;k++){
  let a=A[0],b=B[j],c=C[k],n=0,all=[0,0,0],unique=[0,0,0];
  let bits=new Uint8Array(Math.ceil(N*N/8));
  for(let i=0;i<N*N;i++){
   let v=a[i]+b[i]+c[i];if(v===0)continue;
   bits[i>>3]|=1<<(i&7);
   n++;all[0]+=a[i];all[1]+=b[i];all[2]+=c[i];
   if(v===1){unique[0]+=a[i];unique[1]+=b[i];unique[2]+=c[i]}
  }
  keyset.add(Buffer.from(bits).toString('base64'));
  lo=Math.min(lo,n/disk);hi=Math.max(hi,n/disk);
  for(let h=0;h<3;h++){
   minContrib=Math.min(minContrib,unique[h]/disk);
   if(unique[h]/all[h]<minInk){minInk=unique[h]/all[h];worst=[f,j+9,k+18,h]}
  }
  checked++
 }
}
console.log({templates,checked,distinct:keyset.size,lo,hi,minInk,minContrib,minRad,worst})
assert(checked===729&&keyset.size===729&&templates===171);
assert(lo>.09&&hi<.45&&minInk>.65&&minContrib>.008);
