'use strict';
const m=require('./engine'),assert=require('node:assert/strict');
let rows=[];
function score(layer,turn){
 const c=Math.cos(turn*Math.PI/180),s=Math.sin(turn*Math.PI/180);
 const grid=new Map(),G=8;
 const tick=(x,y)=>Math.floor(x/G)*200+Math.floor(y/G);
 const all=[];
 for(const cell of layer)for(const line of cell.paths)for(let j=0;j<line.length-2;j+=2){
  const x=line[j],y=line[j+1],u=line[j+2],v=line[j+3];
  const dx=u-x,dy=v-y,L=Math.hypot(dx,dy);
  if(L<1e-6)continue;
  all.push([x,y,dx,dy,L]);
  for(let a=Math.floor((Math.min(x,u)-5)/G);a<=Math.floor((Math.max(x,u)+5)/G);a++){
   for(let b=Math.floor((Math.min(y,v)-5)/G);b<=Math.floor((Math.max(y,v)+5)/G);b++){
    const key=a*200+b;if(!grid.has(key))grid.set(key,[]);grid.get(key).push([x,y,dx,dy,1/(L*L)])
   }
  }
 }
 let total=0,close=0,miss=0,central=0,aligned=0,outer=0,wrong=0,norm=0;
 for(const [x,y,dx,dy,L] of all){
  let n=Math.ceil(L/.5),w=L/n;
  for(let k=0;k<n;k++){
   const f=(k+.5)/n,px=x+dx*f,py=y+dy*f,r2=px*px+py*py;
   if(r2>106.5**2)continue;
   let p=px*c-py*s,q=px*s+py*c,d=25;
   for(const [a,b,u,v,h] of grid.get(tick(p,q))||[]){
    const z=Math.max(0,Math.min(1,((p-a)*u+(q-b)*v)*h));
    d=Math.min(d,(p-a-z*u)**2+(q-b-z*v)**2)
   }
   total+=w;norm+=Math.sqrt(d)*w;if(d<1.5**2)close+=w;if(d>3**2)miss+=w;
   if(r2<42**2){central+=w;if(d<1.5**2)aligned+=w}
   if(r2>68**2){outer+=w;if(d>3**2)wrong+=w}
  }
 }
 return [aligned/central,close/total,miss/total,wrong/outer,norm/total]
}
for(let f=0;f<9;f++){
 let data=[];
 for(let j=0;j<9;j++){
  let ids=[f,j+9,j+18],p=m.buildPlates({order:ids,ids},true);
  for(let i=j?2:1;i<=3;i++){
   for(let sign of [-1,1]){
    const h=sign*m.periods[f];let v=score(p[i],h);
    data.push({id:ids[i-1],f,h,v});rows.push({id:ids[i-1],f,h,v})
   }
  }
 }
 console.log(f,Array.from({length:5},(_,j)=>[Math.min(...data.map(x=>x.v[j])).toFixed(2),Math.max(...data.map(x=>x.v[j])).toFixed(2)].join('-')).join('  '))
}
console.log('min for each metric:');for(let j=0;j<5;j++){let r=rows.sort((a,b)=>a.v[j]-b.v[j])[0];console.log([r.f,r.id,r.h,r.v[j]])}
console.log('max for each metric:');for(let j=0;j<5;j++){let r=rows.sort((a,b)=>b.v[j]-a.v[j])[0];console.log([r.f,r.id,r.h,r.v[j]])}
assert.equal(rows.length,342);
for(const {id,f,h,v} of rows){
  assert(v[0]>.99&&v[1]>.40&&v[1]<.87&&v[2]>.07&&v[3]>.11&&v[4]>.9,
    'Inspect alternative: '+[id,f,h,v].join(' '))
}
console.log('All 171 templates, both rotation directions passed.')
