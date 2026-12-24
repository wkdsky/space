// Offline geometry baker. Each template is independent of lens order and mechanical readings.
'use strict';
const fs=require('node:fs'),m=require('./engine');
const dir=__dirname+'/';
const head=Buffer.alloc(8+172*4);
head.write('ARM2');head.writeUInt32LE(171,4);
const buffers=[head];
let total=head.length,index=0;
function emit(rows){
 head.writeUInt32LE(total,8+4*index++);
 const size=rows.reduce((n,row)=>n+12+row.paths.reduce((v,p)=>v+4+p.length*4,0),4);
 const b=Buffer.alloc(size);let at=0;
 function u(v){b.writeUInt32LE(v,at);at+=4}
 function f(v){if(!Number.isFinite(v))throw Error('bad geometry');b.writeFloatLE(v,at);at+=4}
 u(rows.length);
 for(let row of rows){
  f(row.x);f(row.y);u(row.paths.length);
  for(let p of row.paths){u(p.length/2);p.forEach(f)}
 }
 if(size!==at)throw Error('size');
 buffers.push(b);total+=size
}
for(let frame=0;frame<9;frame++){
 for(let n=0;n<19;n++){
  const id=n===0?frame:n+8;
  // Worst case is the closest slot at 260 degrees with the lamp at 174 mm.
  const q=[id,id<9?9:frame,id<18?18:9];
  const p=m.buildPlates({ids:[frame,9,18],order:q,goal:[174,260,260,260]});
  emit(p[1])
 }
}
head.writeUInt32LE(total,8+4*index);
fs.writeFileSync(dir+'Masks.m2',Buffer.concat(buffers));
fs.writeFileSync(dir+'Motifs.json',JSON.stringify(m.motifs,null,2));
fs.writeFileSync(dir+'Example.json',JSON.stringify(m.puzzle(0xA707,1),null,2));
console.log('Baked',index,'layers',total,'bytes')
