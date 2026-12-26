;(()=>{
 let s,units=[],n,modal=false,paused=false,speed=1;
 const reset=(layout,seed=null)=>{
  units=[];n=0;speed=1;paused=false;modal=false;
  s={line:seed||Flow.blue(layout),layout,bag:layout==='empty'?[18,220]:layout==='five'?[380,4800]:[100,1250],linked:layout!=='empty',bin:0};
  if(!seed)step(Flow.warm(layout))
 };
 function deposit(){let amount=Math.floor(s.bin+1e-8);s.bag[1]+=amount;s.bin=Math.max(0,s.bin-amount)}
 function step(dt){
  s.bin=Math.min(240,s.bin+dt*(s.linked?2.25:1.5));if(s.linked)deposit();
  Flow.tick(s.line,s.bag,dt,(t,d,no)=>{if(units.length>=Flow.MAX)return false;units.push({t,d,no,i:++n});return true})
 }
 const el=document.getElementById('mill');
 // A no-GPU roster for testing order changes without running battlefield actors.
 function roster(home){
  let selected=new Set(),z,drag;
  ui.modal(home?'复垦区 · 停机坪':'战场中控 · 调度演练',`<p>独立屏演练只记录去向。单击、Shift 多选或拖框，再点站名改派。右键取消。拆解仅返还待命机的部分零件。</p><div id="fleet2" style="position:relative;touch-action:none"></div><div class="bar" style="margin-top:14px"><small id="picked2"></small><button id="recycle">拆解待命机</button></div>`);
  const $=k=>ui.root.getElementById(k),fleet=$('fleet2'),byId=i=>units.find(x=>x.i===i);
  function paint(){
   fleet.innerHTML=Object.entries(Flow.targets).map(([d,name])=>`<div style="display:flex;gap:12px;align-items:center;border-bottom:1px solid #33404c;padding:10px 0"><button style="min-width:125px" data-rally="${d}">${d}　${name}</button><div style="flex:1;display:flex;flex-wrap:wrap;gap:5px">${units.filter(x=>x.d===d).map(x=>`<button style="padding:3px 5px;font-size:12px" data-unit="${x.i}" title="出口 ${x.no} · ${Flow.items['LMT'[x.t]]}"><span style="display:inline-block;width:34px">${MachineArt.icon('LMT'[x.t])}</span> #${x.i}</button>`).join('')||'<small>空闲</small>'}</div></div>`).join('');
   z=document.createElement('div');z.style.cssText='pointer-events:none;position:absolute;border:1px solid #7dfbdc;background:#66ffc524';z.hidden=true;fleet.append(z);style()
  }
  function style(){
   for(let a of fleet.querySelectorAll('[data-unit]'))a.classList.toggle('active',selected.has(+a.dataset.unit));
   for(let a of fleet.querySelectorAll('[data-rally]'))a.classList.toggle('primary',!!selected.size);
   $('picked2').textContent='已选 '+selected.size+' 台　·　在役 '+units.length+' / 36';
   $('recycle').disabled=!selected.size||Array.from(selected).some(i=>byId(i).d!=='H')
  }
  fleet.onpointerdown=e=>{
   if(e.button===2){selected.clear();style();return}
   let a=e.target.closest('[data-rally]');
   if(a){for(let id of selected)byId(id).d=a.dataset.rally;selected.clear();paint();return}
   if(e.button!==0)return;
   let id=+(e.target.closest('[data-unit]')?.dataset.unit||0);
   drag={id,x:e.clientX,y:e.clientY,base:e.shiftKey?new Set(selected):new Set()};fleet.setPointerCapture(e.pointerId)
  };
  fleet.onpointermove=e=>{
   if(!drag||Math.hypot(e.clientX-drag.x,e.clientY-drag.y)<4)return;
   let a=fleet.getBoundingClientRect(),x=Math.min(e.clientX,drag.x),y=Math.min(e.clientY,drag.y),r=Math.max(e.clientX,drag.x),b=Math.max(e.clientY,drag.y);
   drag.box=true;selected=new Set(drag.base);
   for(let u of fleet.querySelectorAll('[data-unit]')){
    let f=u.getBoundingClientRect();if(f.left<=r&&f.top<=b&&f.right>=x&&f.bottom>=y)selected.add(+u.dataset.unit)
   }
   z.hidden=false;Object.assign(z.style,{left:x-a.left+'px',top:y-a.top+'px',width:r-x+'px',height:b-y+'px'});style()
  };
  fleet.onpointerup=()=>{
   if(!drag)return;
   if(!drag.box){let i=drag.id;selected=drag.base;if(i){if(selected.has(i))selected.delete(i);else selected.add(i)}}
   drag=null;z.hidden=true;style()
  };
  $('recycle').onclick=()=>{
   units=units.filter(u=>{if(!selected.has(u.i)||u.d!=='H')return true;s.bag[0]+=[1,2,4][u.t];return false});
   selected.clear();paint()
  };paint()
 }
 let ui=createTerminal(el,{reset,get:()=>s,info:()=>({clock:s.line.time,count:units.length,paused,speed}),modal:v=>modal=v,deposit,rear:()=>roster(true),map:()=>roster(false),pause:()=>paused=!paused,speed:()=>speed=({1:2,2:5,5:10,10:1})[speed]});
 reset(location.hash==='#new'?'empty':location.hash==='#demo'?'duo':location.hash==='#five'?'five':'bridge');ui.enter();
 let t=performance.now();function go(at){let d=Math.min(.35,(at-t)/1000);t=at;if(!modal&&!paused&&!document.hidden)step(d*speed);ui.render();requestAnimationFrame(go)}requestAnimationFrame(go)
})();
