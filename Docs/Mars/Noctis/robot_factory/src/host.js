// Optional panel bridge. Emits player intents, never creates a robot or runs the local clock.
function bindNoctis(host){
 let shop={layout:'custom',line:Flow.state(),bag:[0,0],bin:0,linked:false};
 let view={count:0,clock:0,paused:false,speed:1},last=-1,rev=-1,serial=0,ui;
 function send(op,args={}){
  if(rev<0&&op!=='Ready'){ui.toast('等待主机同步');return}
  const event={version:7,serial:++serial,base:rev,op,args};
  if(typeof window.NoctisSend==='function')window.NoctisSend(JSON.stringify(event));
  else window.dispatchEvent(new CustomEvent('noctis-command',{detail:event}))
 }
 ui=createTerminal(host,{send,get:()=>shop,info:()=>view,modal:()=>{},pause:()=>{},speed:()=>{},deposit:()=>send('Deposit'),rear:()=>send('OpenHub'),map:()=>send('OpenMap')});
 // Only trusted game code supplies this data. Each revision includes the full UI state.
 function receive(msg){
  if(typeof msg==='string')msg=JSON.parse(msg);
  if(!Number.isSafeInteger(msg.seq)||msg.seq<=last||!Number.isSafeInteger(msg.revision)||msg.revision<rev)return false;
  let fresh=msg.shop;
  if(!fresh||fresh.line?.v!==7||!Array.isArray(fresh.bag)||!Array.isArray(fresh.line.nodes)||!Array.isArray(fresh.line.belts))return false;
  let initial=rev<0,changed=rev!==msg.revision;
  last=msg.seq;rev=msg.revision;
  view={...view,alarm:'',...msg.info};
  if(changed){
   ui.close();ui.cancel();shop=fresh;
   if(initial)ui.enter();else ui.render()
  }else{
   // Keep DOM identity and wire previews while progress snapshots arrive.
   let line=shop.line,nodes=line.nodes,belts=line.belts;
   for(let m of nodes)Object.assign(m,Flow.find(fresh.line,m.id));
   for(let e of belts)Object.assign(e,fresh.line.belts.find(b=>b.id===e.id));
   Object.assign(line,fresh.line,{nodes,belts});shop={...fresh,line};ui.render()
  }
  if(msg.notice)ui.toast(String(msg.notice));
  return true
 }
 window.NoctisPanel=Object.freeze({receive,ready:()=>send('Ready'),hide:()=>ui.leave(),show:()=>ui.enter()});
 ui.enter();ui.toast('等待主机同步');send('Ready')
}
