let step=t=>{for(let i=0;i<t*12;i++)stepSim(1/12)},out=[];
for(let i=0;i<5;i++){
 allDemo();selectSplit(i);step(120);let last=goodsOut.slice();step(30);animatePlant();
 let pair=goodsOut.map((x,j)=>x-last[j]);if(pair[1]!==6*i||pair[0]!==6*(4-i))throw Error([i,pair]);
 for(let k=2;k<5;k++)for(let car of shipments[k].cars){
 let count=car.load.children.slice(1).filter(c=>c.visible).length;
 if(count!==car.qty||count!==[0,0,i,4-i,i][k])throw Error([k,count,car.qty]);
 }
 out.push([i,pair])
}
return out
