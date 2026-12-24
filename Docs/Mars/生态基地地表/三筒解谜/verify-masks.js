'use strict';
const m=require('./engine'), assert=require('node:assert/strict'), fs=require('node:fs');
const file=fs.readFileSync('Masks.m2');
assert.equal(file.readUInt32LE(4),171);
let count=0,total=0,minRotGap=1,weak;
for(let f=0;f<9;f++){
 for(let ix=0;ix<19;ix++){
  let id=ix===0?f:ix+8;
  let t={ids:[f,9,18],order:[id,id<9?9:f,id<18?18:9]};
  const js=m.buildPlates(t,true)[1],atlas=[];
  let at=file.readUInt32LE(8+count*4);const n=file.readUInt32LE(at);at+=4;
  for(let j=0;j<n;j++){
   let x=file.readFloatLE(at),y=file.readFloatLE(at+4),paths=file.readUInt32LE(at+8);at+=12;
   let cell={x,y,paths:[]};
   for(let z=0;z<paths;z++){
    let np=file.readUInt32LE(at);at+=4;
    let path=[];
    for(let k=0;k<np*2;k++){path.push(file.readFloatLE(at));at+=4;total++}
    cell.paths.push(path)
   }
   if(x*x+y*y<=161*161)atlas.push(cell)
  }
  assert.equal(at,file.readUInt32LE(12+count*4));
  const rounded=JSON.parse(JSON.stringify(js,(_,v)=>typeof v==='number'?Math.fround(v)+0:v));
  assert.deepEqual(JSON.parse(JSON.stringify(atlas)),rounded)
  count++;
 }
}
console.log('Atlas 171 templates match JS in target field.',total,'coordinates decoded.')
