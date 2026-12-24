let step=t=>{for(let i=0;i<t*12;i++)stepSim(1/12);renderSim();updateInfo()},out=[];
for(let a of chain){
 startDemo(false,a.i);
 let streams=shipments.filter(e=>e.src===a),before=streams.map(e=>e.loads.reduce((n,x)=>n+x.qty,0)),empty=0,alarm=0,enemy=false,deep=false,reclaim=0;
 for(let t=1;t<210;t++){
 step(1);
 if(!empty&&streams.every(e=>e.cars.every(c=>!c.qty&&(!c.load.visible||!c.group.visible))))empty=t;
 if(!alarm&&a.alarm)alarm=t;
 if(squads.some(s=>s.to===a&&s.from))enemy=true;
 if(squads.some(s=>s.to===a&&!s.from))deep=true;
 if(!reclaim&&!occupied(a))reclaim=t
 }
 let alive=streams.every(e=>e.cars.some(c=>c.qty&&c.load.visible&&c.group.visible));
 out.push([a.id,before,empty,alarm,enemy,deep,reclaim,alive,active(a),a.alarm]);
 startDemo(true,a.i);step(300);out.push(['guard',occupied(a),team[0].health]);
}
return out
