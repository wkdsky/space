const fs=require('node:fs'),m=require('./engine'),assert=require('node:assert/strict');
const actual=fs.readFileSync(process.argv[2]||'test-output.txt','utf8').trim().split(/\s+/).map(Number);
let n=0;const emit=v=>assert.equal(Math.round(v)+0,actual[n++]);
for(let s=0;s<32;s++){
 const seed=s?(Math.imul(s,2654435761)>>>0):0xa707;
 for(let i=1;i<=244;i++)
  for(const t of m.puzzle(seed,i).tubes){
    m.alternate(t).forEach(v=>emit(v*10));[...t.ids,...t.order].forEach(emit);
    [...t.goal,...t.start,t.tilt].forEach(v=>emit(v*10))
    for(let j=1;j<=3;j++){
      const p=m.projection(t,j,t.start);emit(p.deg*10);emit(p.scale*1e6)
    }
  }
}
assert.equal(actual.length,n);console.log('C++ vs JS OK. Fields checked:',n)
