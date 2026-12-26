const go=t=>{for(let i=0;i<t*12;i++)stepSim(1/12);renderSim();updateInfo();layoutFleet()},ck=(v,e)=>{if(!v)throw Error(e)};
commandDemo();go(.1);
let w=team[0],home=team[8],idle=team[6];
ck(team.length===10&&team.filter(u=>u.post>=0).length===6&&idle.post===-1,'post overflow');
pick(w.id,false);pick(home.id,true);dispatchSelected(C.i);go(.1);
ck(w.target===C&&w.a===D&&w.returning,'physical dispatch');
ck(home.target===C&&home.a===C,'home dispatch');
ck(w.portrait.closest('.dock').id==='dockC','portrait immediate');
let via=false;for(let j=0;j<2000;j++){stepSim(1/12);if(w.atHome)via=true;if(w.a===C)break}
ck(via&&w.a===C,'must pass home');
initRun();selectedModel=2;let u=makeBot(2);ck(inventory.join(',')==='23,4,2,0','price');
pick(1,false);upgrade(0);ck(!chosen.size&&u.sync,'lock');ck(!reassign(u,A),'retask while installing');
go(13);ck(!u.sync&&u.skills[0]===1,'sync home');
reassign(u,A);go(5);upgrade(1);ck(needsSync(u)&&!u.sync&&u.a===A,'tech deferred');
reassign(u,null);go(50);ck(u.skills[1]===1&&u.atHome,'apply at return');
commandDemo();selectedModel=2;let b=team[0];upgrade(2);
let wave=dispatch('夺回',D,C);wave.path=trail([b.obj.position.clone(),D.p.at(-1)]);wave.s=0;wave.pos=b.obj.position.clone();wave.visibleAt=-2;
let hp=wave.life;go(.5);
ck(b.sync&&b.target===D&&wave.life<hp&&b.action.includes('拦截'),'defend while installing');
initRun();go(10);let p=squads.find(x=>x.slot?.i===0);ck(!!p,'patrol spawn');killSquad(p);go(33);ck(!squads.some(x=>x.slot?.i===0&&!x.dead),'early respawn');go(3);ck(squads.some(x=>x.slot?.i===0&&!x.dead),'missing patrol');
return {overflow:true,shiftDispatch:true,homeDetour:via,techLock:true,arrivalSync:true,defendDuringSync:true,patrolRespawn:true}
