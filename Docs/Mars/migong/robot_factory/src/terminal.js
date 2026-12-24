// The same view is used in the offline control panel and in the 3D map.
function createTerminal(host,io){
 const F=Flow,{D,items,colors,targets,dirs}=F,{R,G,C,P,icon,use}=MachineArt;
 const root=host.attachShadow({mode:'open'}); root.innerHTML=document.getElementById('terminalTemplate').innerHTML;
 const $=id=>root.getElementById(id),each=(q,fn)=>root.querySelectorAll(q).forEach(fn);
 const paths=['B','K','P','W','U','L','M','T'],dc={A:'#ffc36a',B:'#72d6ff',C:'#fb957b',D:'#7ce7b8',H:'#bad1e5'};
 let sel=0,wire=0,mode='move',drag=null,build=null,start=null,ghost=null,preview=null,pins=[],zoom=1,cx=480,cy=320,stamp='',last=null,tm,update=-1,hoverMemo='',pool=[],modalCb=null;
 const get=()=>io.get().line,chosen=()=>F.find(get(),sel),line=()=>get().belts.find(e=>e.id===wire);
 const text=(i,v)=>{let e=$(i);if(e&&e.textContent!==String(v))e.textContent=v};
 const pct=x=>Math.round(x*100)+'%',pad=n=>('0'+n).slice(-2),time=n=>pad(Math.floor((n+1e-7)/60))+':'+pad(Math.floor((n+1e-7)%60)),label=c=>c[0]+' 料'+(c[1]?' · '+c[1]+' 件':'');
 const elem=(type,html)=>{let e=document.createElementNS('http://www.w3.org/2000/svg',type);e.innerHTML=html;return e};
 const sethtml=(id,v)=>{if($(id).dataset.str!==v){$(id).innerHTML=v;$(id).dataset.str=v}};
 const pt=p=>p.map(z=>(z+.5)*40),pathD=p=>'M'+p.map(v=>pt(v).join(' ')).join('L'),tally=x=>x.reduce((a,b)=>a+b,0);
 const presetNames={duo:'四个出口',light:'轻型机',medium:'中型机',heavy:'重型机',bridge:'交叉示例',five:'五条产线',twins:'双线共用',mixed:'中型和重型',jam:'缺机身演练',empty:'空白车间',custom:'自定义布局',import:'导入蓝图'};
 function toast(v){text('toast',v);$('toast').hidden=false;clearTimeout(tm);tm=setTimeout(()=>$('toast').hidden=true,2700)}
 function modal(title,html,cb,ok='确认'){
  cancel();modalCb=cb;$('shade').hidden=false;io.modal(true);
  $('dialog').innerHTML=`<div class="bar"><h2>${title}</h2><button data-close class="link">✕</button></div>${html}${cb?`<div class="actions"><button data-close>取消</button><button class="primary" id="okay">${ok}</button></div>`:''}`;
  $('dialog').scrollTop=0
 }
 function close(){io.modal(false);modalCb=null;$('shade').hidden=true}
 function catalog(){
  $('artbox').innerHTML=MachineArt.defs;
  $('catalog').innerHTML=paths.map(k=>{
   let d=D[k],category=({B:'基础部件',U:"部件加工",L:"组装台"})[k];
   return (category?'<h3>'+category+'</h3>':'')+`<button class="part" data-k="${k}" title="${d.name} · ${d.w}×${d.h} · 建造 ${label(d.cost)}"><span style="display:contents">${icon(k)}</span><div><b>${d.name}</b><small>${label(d.cost)}</small></div><em>${d.w}×${d.h}</em></button>`
  }).join('');
  if(!deck)$('paper').innerHTML=R(0,0,F.W*40,F.H*40,'#263745',4,'#b89758',3);
 }
 const deck=makeDeck($('deck'));
 let az=-.135,el=1.02,scale=1,bridgeNo=-1,vertical=false,guidePos=null,commands=[];
 function size(){
  let {width:w,height:h}=$('grid').getBoundingClientRect();if(!w||!h)return;
  scale=Math.min(w/60,h/36)*zoom;
  let a=scale*Math.cos(az)/40,b=scale*Math.sin(az)*Math.sin(el)/40,c=-scale*Math.sin(az)/40,d=scale*Math.cos(az)*Math.sin(el)/40;
  cx=Math.max(0,Math.min(F.W*40,cx));cy=Math.max(0,Math.min(F.H*40,cy));
  $('grid').setAttribute('viewBox','0 0 '+w+' '+h);
  $('plane').setAttribute('transform','matrix('+[a,b,c,d,w/2-cx*a-cy*c,h/2-cx*b-cy*d].join(' ')+')');
  $('grid').classList.toggle('far',scale<23);
  $('grid').classList.toggle('low',el<.6);
  for(let k of ['overview','angled','overpass'])$(k).classList.toggle('active',k===(el<.6?'overpass':el>1.5?'overview':'angled'));
  deck?.view(w,h,scale,cx/40,cy/40,az,el);
  if(deck&&last===get()&&stamp===get().rev)deck.draw(get(),true);
  text('fit',pct(zoom));floatPos()
 }
 function setZoom(v,e){
  let p=e&&xy(e);zoom=Math.max(.58,Math.min(13,v));size();
  if(e){let q=xy(e);cx+=p[0]-q[0];cy+=p[1]-q[1];size();if(build)placement(gridPos(e,build));if(start&&!preview)guide(cell(e))}
 }
 function frame(x,y,w,h){
  cx=x*40;cy=y*40;
  let box=$('grid').getBoundingClientRect(),a=Math.abs(Math.cos(az)),b=Math.abs(Math.sin(az));
  setZoom(Math.min(box.width/(w*a+h*b+2.8),box.height/((h*a+w*b)*Math.sin(el)+3.8))/Math.min(box.width/60,box.height/36))
 }
 function fullView(){az=0;el=1.28;frame(F.W/2,F.H/2+1.25,F.W,F.H+3)}
 function resetView(){
  let s=get();bridgeNo=-1;
  if(!s.nodes.length||s.nodes.length>22)return fullView();
  az=-.135;el=1.02;
  let pts=[...s.nodes.flatMap(F.cells),...s.belts.flatMap(e=>e.path)],xs=pts.map(p=>p[0]),ys=pts.map(p=>p[1]);
  let a=Math.min(...xs),b=Math.min(...ys),w=1+Math.max(...xs)-a,h=1+Math.max(...ys)-b;
  frame(a+w/2,b+h/2-.66,Math.max(10,w),Math.max(7,h))
 }
 function seeBridge(){
  let c=F.bridges(get());
  if(!c.length)return toast('还没有交叉。让两条带的直段垂直穿过，就会自动架桥。');
  let q=c[bridgeNo=(bridgeNo+1)%c.length],b=get().belts.find(b=>b.id===q.top);
  az=b.path[q.above-1][0]===q.p[0]?1.94:.37;el=.44;
  let dx=Math.sin(az),dy=Math.cos(az);
  frame(q.p[0]+.5-1.43*dx,q.p[1]+.5-1.43*dy,8,6);
  toast('拱桥 '+(bridgeNo+1)+' / '+c.length+'　上层 #'+q.top+'　下层 #'+q.bottom);
 }
 function xy(e){let a=$('plane').getScreenCTM();if(!a)return [-1,-1];let p=new DOMPoint(e.clientX,e.clientY).matrixTransform(a.inverse());return [p.x,p.y]}

 function cell(e){return xy(e).map(z=>Math.floor(z/40))}
 function portXY(z){let p=pt(z.p);return p.map((t,i)=>t+dirs[z.dir][i]*20)}
 function beltPath(s,e){
  let a=F.find(s,e.a),b=F.find(s,e.b),p=F.ports(a,true)[e.i],q=F.ports(b,false)[e.j];
  return [portXY(p),...e.path.map(pt),portXY(q)]
 }
 const nameD=d=>d==='-'?'停用':d==='H'?'待命':d,shade=d=>dc[d]||'#75808b';
 const labelSvg=(x,y,v,sz=14,c='#e5eff4',weight=550)=>`<text x="${x}" y="${y}" font-size="${sz}" font-weight="${weight}" text-anchor="middle" style="fill:${c}">${v}</text>`;
 function machine(m){
  let [w,h]=F.dims(m).map(n=>40*n),k=m.k,is=F.table(m),c=colors[k],out=F.output(m),label=items[out==='*'?k:out];
  let shape=`<g class="tile" data-m="${m.id}" id="tile${m.id}" transform="translate(${m.x*40} ${m.y*40})"><title>${D[k].name} #${m.id} · ${label}　双击查看</title>
   <rect class="back" x="1" y="1" width="${w-2}" height="${h-2}" rx="9" fill="${deck?'transparent':'#1c2f3f'}"/>
   ${deck?'':use(k,w/2-34,h/2-27,68,54)}
   <g class="tag7" pointer-events="none">${R(w/2-((label.length*16+14)/2),-23,label.length*16+14,22,'#091622ed',5,'#627489',1)}${labelSvg(w/2,-7,label,15,colors[out]||c)}</g>
   <g class="toggle" data-toggle="${m.id}"><title>开关设备</title>${C(w/2-13-8*label.length,-12,11,'#101a26','#506372',1)}<circle id="bulb${m.id}" cx="${w/2-13-8*label.length}" cy="-12" r="6.6" fill="#7e8fa0"/></g>
   <g class="pulse" id="pulse${m.id}" visibility="hidden" transform="translate(${w-33} -27)">${P('M6 29L18 6 30 29Z','#ffc24e','#37270e')}${P('M18 13v7m0 4v.6','none','#352912',3)}</g>
   <rect id="meter${m.id}" x="12" y="${h-4}" width="0" height="3" rx="2" fill="${c}"/>
   <g id="local${m.id}" visibility="hidden"></g></g>`;
  let ports='';
  for(let z of [...F.ports(m,false),...F.ports(m,true)]){
   let [x,y]=portXY(z),type=z.type,col=colors[type],rot=(z.dir+(z.o?0:2))*90;
   if(z.gate){
    let d=m.dest[z.i],j=z.i,tone=shade(d);
    ports+=`<g class="gate ${m.id===sel?'on7':''}" data-gate="${m.id},${j}" transform="translate(${x} ${y})"><title>出口 ${j+1} · ${targets[d]||'停用'}，点击更改</title>${R(-12,-12,24,24,'#101d28',5,tone,1.5)}${labelSvg(0,5,d==='H'?j+1:d,15,tone,650)}</g>`;continue
   }
   ports+=`<g class="port" transform="translate(${x} ${y})" data-port="${m.id},${+z.o},${z.i}"><title>${z.o?'输出':'输入'} ${z.i+1} · ${items[type]}</title><circle r="17" fill="transparent"/><rect class="plug" x="-9.6" y="-9.6" width="19.2" height="19.2" fill="#0e1b27" stroke="${col}" stroke-width="2.5" rx="${z.o?10:2}"/>${z.o?labelSvg(0,4.7,z.i+1,14,col,700):G('rotate('+rot+')',P('M-3 -4L3 0 -3 4','none',col,2.5))}</g>`
  }
  return [shape,ports]
 }
 function drawMap(){
  let s=get();stamp=s.rev;last=s;deck?.refresh(s);
  let s1='',s2='';
  for(let m of s.nodes){let [h,p]=machine(m);s1+=h;s2+=p}
  $('machines').innerHTML=s1+s2;
  $('conveyor').innerHTML=s.belts.map(e=>{
   let d='M'+beltPath(s,e).map(p=>p.join(' ')).join('L');
   return `<g class="wire" data-b="${e.id}"><title>传送带 #${e.id}　${e.q.length} 格</title><path d="${d}" fill="none" stroke="${deck?'transparent':'#0a1928'}" stroke-width="31" stroke-linejoin="round"/><path d="${d}" fill="none" stroke="${e.id===wire?'#ffca61':deck?'transparent':'#6b8290'}" class="shell" stroke-width="${deck?6:21}" stroke-dasharray="10 5" stroke-linejoin="round"/></g>`
  }).join('');
  $('usage').textContent=(deck?'':'平面兼容模式 · ')+F.W+' × '+F.H+'　/　'+s.nodes.filter(F.table).length+' 条线　/　'+F.bridges(s).length+' 跨桥';
  panel();syncMode();markPorts();floatPos()
 }
 function frames(s){
  if(deck)return deck.draw(s);
  let z='';
  for(let e of s.belts)e.q.forEach((k,i)=>{if(k){let [x,y]=pt(e.path[i]);z+=R(x-9,y-9,18,18,colors[k],4)}});
  for(let a of F.bridges(s)){let [x,y]=pt(a.p),up=s.belts.find(e=>e.id===a.top);z+=G('translate('+x+' '+y+') rotate('+(up.path[a.above-1][0]===a.p[0]?90:0)+')',P('M-29 0 Q0 -24 29 0','none','#122232',24)+P('M-29 0 Q0 -24 29 0','none','#ffb150',14))}
  sethtml('cargo',z)
 }

 const tones={off:'#8397a5',run:'#6ef3c2',jam:'#ffc14c',fund:'#ff9777',wait:'#7ac5f6'};
 function render(){
  if(host.hidden)return;
  let game=io.get(),s=game.line;
  if(last!==s||stamp!==s.rev)drawMap();
  frames(s);
  let st=io.info();
  if(update>=0&&performance.now()-update<80)return;update=performance.now();
  for(let m of s.nodes){
   let i=m.id,[w]=F.dims(m),status=m.on?m.status==='off'?'wait':m.status:'off';
   $('tile'+i).setAttribute('class','tile '+status+(i===sel?' sel':''));
   $('bulb'+i).setAttribute('fill',tones[status]);
   $('pulse'+i).setAttribute('visibility',status==='jam'?'visible':'hidden');
   $('meter'+i).setAttribute('width',Math.max(0,(40*w-24)*(F.progress(m))));
   $('local'+i).setAttribute('visibility',m.part?'visible':'hidden');
   let info=m.on?(m.why==='已关闭'?'启动中':m.why):'已关闭';
   text('sub'+i,info);if($('sub'+i))$('sub'+i).style.fill=tones[status]
  }
  text('preset',presetNames[game.layout||'custom']+'　⌄');text('parts',game.bag[0]);text('money',game.bag[1]);text('fleet',st.count);
  text('funds',game.linked?'自动入账':'存入 '+Math.floor(game.bin)+' 料');$('funds').disabled=game.linked||game.bin<1;
  text('timer',time(st.clock));text('speed',st.speed+'×');text('pause',st.paused?'▶ 继续':'Ⅱ 暂停');
  text('rear',st.alarm||'复垦区');$('rear').classList.toggle('warn',!!st.alarm);
  text('all',s.nodes.some(n=>n.on)?'全部关闭':'全部开启');
  text('made','累计 '+tally(s.total)+' 台');
  $('undo').disabled=!s.undoLabel;$('undo').title=(s.undoLabel?'撤销'+s.undoLabel:'没有可撤销的操作')+'　Ctrl+Z';
  sethtml('trail',s.history.slice(0,5).map(r=>`<div><span class="mono">${time(r.at)}</span><span>${items[r.k]}</span><span class="fill">#${pad(r.station)} · 出口 ${r.i+1}</span><b style="color:${shade(r.dest)}">→ ${nameD(r.dest)}</b></div>`).join('')||'<small>机器人离开组装台后显示记录</small>');
  details();hints()
 }
 function hints(){if(ghost||start&&!preview&&guidePos)return;
  text('tip',preview?'检查预览，确认后送货':start?(start.reverse?'选择亮起的圆形出料口。途中点空白格转弯':'选择亮起的方形入口。途中点空白格转弯'):build?'放置 '+D[build.k].name+'　·　空格顺时针旋转　·　右键取消':mode==='erase'?'点设备或传送带删除':mode==='belt'?'从圆口接到方口': '滚轮缩放　·　中键转动　·　双击设备放大　·　圆口接方口')
 }
 let pop=false,anchor=null;
 function floatPos(){
  let bar=$('float'),m=chosen(),e=line(),a=$('plane').getScreenCTM();
  if(!a||!pop||start||build||preview||mode==='erase'||!m&&!e||drag?.moved){bar.hidden=true;return}
  let bounds=$('space').getBoundingClientRect(),[x,y]=m?[(m.x+F.dims(m)[0]/2)*40,m.y*40]:anchor||pt(e.path[Math.floor(e.path.length/2)]);
  let X=x*a.a+y*a.c+a.e-bounds.x,Y=y*a.d+x*a.b+a.f-bounds.y;
  if(X<0||X>bounds.width||Y>bounds.height+10){bar.hidden=true;return}
  sethtml('float',(m?'<button id="ccw" title="逆时针旋转"><i>↶</i>左转</button><button id="cw" title="顺时针旋转（空格）"><i>↷</i>右转</button>':'')+'<button id="trash" class="warn" title="删除（Delete）">删除</button>');
  bar.hidden=false;
  bar.style.left=Math.max(3,Math.min(bounds.width-bar.offsetWidth-3,X-bar.offsetWidth/2))+'px';
  let top=Y-bar.offsetHeight-(m?5:19);if(top<3)top=Y+(m?F.dims(m)[1]*40*a.d+6:20);
  bar.style.top=Math.max(3,Math.min(top,bounds.height-bar.offsetHeight-3))+'px'
 }
 function targetBtns(m,i){
  return `<div class="targets">${['H','A','B','C','D','-'].map(d=>`<button class="${(i===-1?m.dest.every(x=>x===d):m.dest[i]===d)?'pick':''}" data-dest="${m.id},${i},${d}" title="${targets[d]||'暂停使用此出口'}" style="--co:${shade(d)}">${d==='-'?'停':nameD(d)}</button>`).join('')}</div>`
 }
 function panel(){
  let m=chosen(),e=line(),s=get(),a=$('inspect'),g=$('gates');g.innerHTML='';
  if(m){
   let k=m.k,d=F.spec(m),out=d.out,is=F.table(m),opts=k==='U'&&m.source==='W'?F.weapons:[];
   a.innerHTML=`<div class="bar"><span class="miniLabel">设备　#${pad(m.id)}</span><button id="switch" class="signal ${m.on?'':'off'}"><i></i>${m.on?'ON':'OFF'}</button></div>
    <div id="hero">${icon(k)}<div><h2>${D[k].name}</h2><span id="why"></span></div></div>
    ${d.sec?`<div class="bar"><small>Lv.${m.level+1}　${+(d.sec/F.rates[m.level]).toFixed(1)} 秒 / ${is?'台':'件'}</small><b id="pc" class="mono mint"></b></div><div class="meter"><div id="work"></div></div>
    <div class="bar charge"><small>本工序每次消耗</small><b class="gold">${label(d.fee)}</b></div>`:''}
    ${opts.length?`<div class="options">${opts.map(t=>`<button data-weapon="${t}" class="${m.weapon===t?'active':''}">${items[t]}</button>`).join('')}</div>`:''}
    ${is?`<div class="bar" style="margin-top:9px"><b>组装需要</b><small>整机共 ${label(F.cost(m))}</small></div>`:''}
    ${d.inputs.map((q,i)=>`<button class="recipe" id="need${i}" data-need="${i}" title="查看来料和上游设备"><small>${i+1}</small>${icon(q==='*'?'U':q)}<span>${items[q]} ×1</span><small id="amount${i}"></small></button>`).join('')}
    ${is?'<div class="bar"><small>各入口到齐后一起取料</small><small id="qty"></small></div>':k==='U'?out==='*'?'<p>接入机身、头部或足部会自动强化。接入基础武器后可选择武器种类。</p>':`<div class="bar"><span>产出</span><b style="color:${colors[out]}">${items[out]}</b></div><button id="resetInput" class="mini link">清空并换料</button>`:`<p>${k==='W'?'送进强化台加工成机枪、激光枪或电磁炮。':k==='P'?'轻型机装成轮组，中型机装成多足。重型机需要先强化足部。':'可直接组装，也可以先接强化台。'}</p>`}
    ${!is?'<div id="localQty" style="margin:9px 0;font-size:13px"></div>':''}
    <button id="upgrade" style="margin-top:6px" class="full" ${m.level===2?'disabled':''}>${m.level===2?'已满级':'提速 ×'+F.rates[m.level+1]+'　'+label(F.upgrade[m.level])}</button>
    <div class="row" style="margin-top:7px"><button id="leftTurn">↶ 左转</button><button id="turn">↷ 右转</button><button class="warn" id="remove">删除</button></div>`;
   if(is)g.innerHTML=`<div class="bar"><h3>出口去向</h3><small id="next"></small></div>${[0,1,2,3,-1].map(i=>`<div class="gateLine" id="gl${i}"><b title="${i<0?'全部出口':'出口 '+(i+1)}">${i<0?'全部':i+1}</b>${targetBtns(m,i)}</div>`).join('')}<p id="tips6">只影响新机。待命会送到复垦区，停用会跳过该口。最后一行同时设置四个出口。</p>`;
   else g.innerHTML=`<div class="bar"><h3>两个出料口</h3><small>自动轮流</small></div>${[0,1].map(i=>`<button class="full" style="margin:4px 0;text-align:left;font-size:12px" data-out="${i}" id="out${i}"></button>`).join('')}<p id="tips6">接一条带就用这一条。两条都接时轮流送货，一条堵满时先走另一条。</p>`
  }else if(e){
   let f=F.find(s,e.a),b=F.find(s,e.b),k=F.output(f);
   a.innerHTML=`<div class="bar"><h2>传送带 #${e.id}</h2><small>${e.q.length} 格</small></div><div id="hero">${icon(k)}<div><h2>${items[k]}</h2><b id="loadCount"></b></div></div><div class="meter"><div id="work"></div></div><p style="margin:12px 0">每 0.45 秒前进一格，带尾堵住后逐格排队。</p><button class="full" data-find="${f.id}">从　${D[f.k].name} #${f.id} · 出口 ${e.i+1}</button><button style="margin:7px 0" class="full" data-find="${b.id}">到　${D[b.k].name} #${b.id} · 入口 ${e.j+1}</button><button id="remove" class="full warn">删除传送带</button><p id="tips6">删除后货物损失。撤销只恢复空带。</p>`
  }else if(build){
   let d=D[build.k];
   a.innerHTML=`<h2>${d.name}</h2><div id="hero">${icon(d.k)}<p>${F.dims(build).join(' × ')} 格<br>${label(d.cost)}</p></div><p>点击地面放置，空格顺时针旋转，右键取消。新设备默认关闭。</p><div class="row" style="margin-top:10px"><button id="leftTurn">↶ 左转</button><button id="turn">↷ 右转</button><button id="clear">取消</button></div>`
  }else a.innerHTML=`<h2>布置车间</h2><p style="margin:12px 0">先放组装台，查看所需部件。每个方口接一条带，圆口负责出料。强化台接入基础武器后可选择武器种类。</p>${io.send?'':'<button data-start class="full">选择示例布局</button>'}`;
  details();floatPos()
 }
 function details(){
  let m=chosen(),s=get(),e=line();
  if(m&&$('why')){
   let d=F.spec(m),state=m.on?m.status:'off';
   sethtml('why',`<span class="state ${state}"><i class="dot"></i>${m.on?m.why==='已关闭'?'启动中':m.why:'已关闭'}</span>`);
   if(d.sec){let v=pct(F.progress(m));text('pc',v);$('work').style.width=v}
   text('qty','已装 '+m.done+' 台');text('localQty','已生产 '+m.done+' 件　·　机内暂存 '+(m.part?1:0)+' / 1');
   d.inputs.forEach((k,i)=>{
    let a=F.getIn(s,m,i),v=a?a.q.filter(Boolean).length:0,ready=!!F.head(a);
    let info=!a?'未连接':ready?'已到 '+v:v?'在途 '+v:'等料';
    let o=$('amount'+i);text('amount'+i,info);o.style.color=ready?'var(--mint)':!a?'var(--gold)':'var(--sub)';
    $('need'+i).classList.toggle('ready',ready)
   });
   if(F.table(m)){
    let next=-1;for(let j=0;j<4;j++)if(m.dest[(m.cursor+j)%4]!=='-'){next=(m.cursor+j)%4;break}
    for(let j=0;j<4;j++){$('gl'+j).classList.toggle('next',j===next);$('gl'+j).title='已出机 '+m.sent[j]+' 台'}
    text('next',next<0?'全部停用':'下一台 → '+(next+1)+' 号口')
   }else for(let i=0;i<2;i++){
    let edge=F.getOut(s,m,i),b=edge&&F.find(s,edge.b);
    text('out'+i,(i+1)+'　'+(edge?'→ '+D[b.k].name+' #'+b.id+'　'+edge.q.filter(Boolean).length+'/'+edge.q.length+' 格':'＋ 连接传送带')+'　·　'+m.sent[i]+' 件')
   }
  }else if(e&&$('work')){let n=e.q.filter(Boolean).length;text('loadCount',n+' / '+e.q.length+' 格');$('work').style.width=pct(n/e.q.length)}
 }
 function markPorts(){
  each('[data-port]',o=>{
   let [b,t,j]=o.dataset.port.split(',').map(Number),s=get(),m=F.find(s,b);
   let src=start&&F.find(s,start.a),fit=start&&src&&b!==start.a&&(start.reverse?t&&!F.getOut(s,m,j)&&F.allowed(s,src,start.i,F.output(m)):!t&&!F.getIn(s,m,j)&&F.allowed(s,m,j,F.output(src)));
   o.classList.toggle('hit',!!fit);o.style.opacity=start&&!fit&&Boolean(t)===start.reverse?.28:''
  })
  floatPos()
 }
 function syncMode(){$('grid').classList.toggle('linking',!!start||mode==='belt');each('[data-mode]',a=>a.classList.toggle('active',mode===a.dataset.mode&&!build));each('[data-k]',a=>a.classList.toggle('focus',a.dataset.k===build?.k));$('grid').style.cursor=start||build||mode==='belt'?'crosshair':mode==='erase'?'not-allowed':'grab';hints()}
 function cancel(){
  deck?.ghost(null);if(io.send&&last===get()&&stamp===get().rev)deck?.draw(get());commands=[];guidePos=null;vertical=false;start=build=preview=drag=ghost=null;pins=[];hoverMemo='';$('ghost').hidden=$('confirm').hidden=true;$('toolsLayer').innerHTML='';markPorts();syncMode()
 }
 function select(m,e,reset=true,show=true,pos=null){sel=m?.id||0;wire=e?.id||0;pop=show;anchor=pos;cancel();stamp='';update=-1;if(reset)$('right').scrollTop=0;render()}
 function setMode(m){mode=m;cancel();panel()}
 function edit(op,args={},confirm=null){
  let s=get(),belts=F.destroyed(s,op,args),loss=op==='Undo'&&io.send?s.undoLoss||{}:F.count(belts);
  let n=tally(Object.values(loss)),rewire=['ResetInput','Recipe'].includes(op)&&belts.length;
  if(!confirm&&(n||rewire)){
   let desc=Object.entries(loss).map(([k,v])=>items[k]+' × '+v).join('，');
   modal(n?'带上的 '+n+' 件货物会损失':'确认更换配方？',`<p>${rewire?'更换后会断开 '+belts.length+' 条相关传送带。':''}${n?'将删除 <b class="gold">'+desc+'</b>。这些货物不会返还。即使按 Ctrl+Z，也只能恢复空带。':'当前传送带上没有货物。'}</p>`,()=>edit(op,args,loss),op==='Undo'?'继续撤销':rewire?'继续更换':'确认删除');return false
  }
  if(io.send){io.send(op,{...args,consent:confirm});cancel();panel();return true}
  let old=sel,r=F.change(s,io.get().bag,op,args,confirm);
  if(r.error){toast(r.error);return false}
  if(r.needs){toast('货物已变化，请重新操作');return false}
  if(!['Power','PowerAll','Target','Boost'].includes(op))io.get().layout='custom';
  let focus=r.sel||(['Undo','PowerAll'].includes(op)?old:0);
  if(op==='Place')mode='move';
  select(F.find(s,focus),s.belts.find(b=>b.id===r.wire),focus!==old,!['Connect','Place','PowerAll'].includes(op));
  if(n)toast('已损失 '+n+' 件带上货物');else if(op==='Undo')toast('已撤销编辑');else if(op==='Place')toast('已放置，点右侧开关启动');else if(op==='Connect')toast('传送带已接通');
  return true
 }
 function power(m){edit('Power',{id:m.id,on:!m.on})}
 function startBuild(k){
  setMode('move');sel=wire=0;pop=false;stamp='';render();build=F.node(get(),k,0,0);panel();syncMode()
 }
 function gridPos(e,m){
  let [w,h]=F.dims(m),[x,y]=xy(e);return {...m,x:Math.round(x/40-w/2),y:Math.round(y/40-h/2)}
 }
 function placement(fresh){
  ghost=fresh;let [w,h]=F.dims(fresh),list=F.blocked(get(),fresh),n=list.filter(d=>d.bad).length,c=n?'#ff6e63':'#65e5b7';
  deck?.ghost(fresh,list);if(io.send)deck?.draw(get());
  let marks=[...F.ports(fresh,true),...F.ports(fresh,false)].map(p=>{let [x,y]=portXY(p);return p.o?C(x,y,9,'#fff'):R(x-8,y-8,16,16,'#fff')}).join('');
  let a=list.map(({p:[x,y],bad})=>R(x*40,y*40,40,40,bad?'#ff293e7a':'#29ff9340',0,'none')+(bad?P('M'+(x*40+11)+' '+(y*40+11)+'l18 18m0 -18l-18 18','none','#ffb5a3',2):'')).join('');
  let msg=w+' × '+h+(n?'   /   冲突 '+n:'');
  $('toolsLayer').innerHTML=a+R(fresh.x*40,fresh.y*40,40*w,40*h,'none',2,c,2.5)+marks+G('translate('+((fresh.x+w/2)*40)+' '+(fresh.y*40-35)+')',R(-76,-17,152,32,'#081421',7,c,1.5)+labelSvg(0,6,msg,17,c));
  text('tip',D[fresh.k].name+'　·　'+w+' × '+h+'　·　距左 '+fresh.x+'　距上 '+fresh.y+'　·　'+(n?'冲突 '+n+' 格':'可以放置'))
 }
 function drop(m){
  let s=get();
  if(!m||!F.fit(s,m,m.id)){toast('无法放置，检查边界和已占用的格子');return false}
  return edit('Place',{k:m.k,x:m.x,y:m.y,r:m.r})
 }
 function rotate(dir=1){
  if(build){build.r=(build.r+dir+4)%4;if(ghost)placement({...ghost,r:build.r});panel();return}
  let m=chosen();if(m)edit('Move',{id:m.id,x:m.x,y:m.y,r:(m.r+dir+4)%4})
 }
 function beginPort(sid){
  let [a,t,i]=sid.split(',').map(Number),s=get(),m=F.find(s,a);
  if(start&&Boolean(t)===start.reverse){aimPort(sid,true);return}
  if(!t){
   let e=F.getIn(s,m,i);if(e){select(null,e);return}
   cancel();start={a,i,reverse:true};markPorts();syncMode();guide(F.ports(m,false)[i].at);return
  }
  let old=F.getOut(s,m,i);if(old){select(null,old);return}
  if(F.type(s,m)==='*')return toast('先给强化台接入基础部件');
  cancel();start={a,i,reverse:false};markPorts();syncMode();guide(F.ports(m,true)[i].at)
 }
 function sketch(pos){
  let z=F.ports(F.find(get(),start.a),!start.reverse)[start.i],a=F.trace(z.at,pins),b=F.trace(a.at(-1),[pos],vertical);
  return [z,a.concat(b.slice(1))]
 }
 function bend(pos){
  if(pos[0]<0||pos[0]>=F.W||pos[1]<0||pos[1]>=F.H)return;
  let [z,p]=sketch(pos),next=F.corners(p).concat([pos]);
  if(next.length>32)return toast('拐点已满');
  if(F.collisions(get(),p).length)return toast('这里有阻挡。交叉处需要直行，拐点放在交叉口之外。');
  commands.push(pins);pins=next;guide(pos)
 }
 function guide(pos){
  if(!start||preview)return;
  guidePos=pos;let [z,path]=sketch(pos),bad=F.collisions(get(),path);
  let d='M'+[portXY(z),...path.map(pt)].map(a=>a.join(' ')).join('L');
  $('toolsLayer').innerHTML=P(d,'none','#0e2829',21)+P(d,'none','#63eabd',8)+F.corners(path).map(q=>C(...pt(q),6,'#ffc366')).join('')+bad.map(q=>C(...pt(q),12,'#ff5858','#ffe0cb',1)).join('');
  text('tip',path.length+' 格　·　点地面固定拐点　·　Tab 换方向　·　退格撤回　·　右键取消')
 }
 function aimPort(sid,commit){
  if(!start||preview)return;
  let [b,t,j]=sid.split(',').map(Number);if(Boolean(t)!==start.reverse)return;
  if(!commit&&hoverMemo===sid)return;
  hoverMemo=sid;
  let port=F.ports(F.find(get(),b),!!t)[j];guide(port.at);
  let [,p]=sketch(port.at);if(start.reverse)p.reverse();
  let pts=F.corners(p);
  let edge=start.reverse?F.plan(get(),b,j,start.a,start.i,pts):F.plan(get(),start.a,start.i,b,j,pts);
  if(typeof edge==='string'){if(commit)toast(edge);text('tip',edge);return}
  let path='M'+beltPath(get(),edge).map(p=>p.join(' ')).join('L');
  let arches=F.bridges({belts:[...get().belts,{...edge,id:get().bid+1}]}).filter(c=>c.top===get().bid+1);
  $('toolsLayer').innerHTML=P(path,'none','#10362f',20)+`<path d="${path}" fill="none" stroke="#7df2c6" stroke-width="9" stroke-dasharray="9 5" stroke-linejoin="round"/>`+arches.map(c=>C(...pt(c.p),18,'none','#ffc253',5)).join('');
  if(commit){
   $('toast').hidden=true;preview=edge;$('confirm').hidden=false;
   text('pending',items[F.type(get(),F.find(get(),edge.a))]+'　·　'+edge.path.length+' 格'+(arches.length?'　·　自动架桥 × '+arches.length:''))
  }
 }
 function apply(){
  if(!preview)return;
  let {a,i,b,j}=preview;edit('Connect',{a,i,b,j,pins:F.corners(preview.path)})
 }

 function dismantle(m,e){if(m||e)edit(m?'Remove':'Detach',{id:(m||e).id})}
 function popPresets(){
  if(io.send)return;
  let plans=[['bridge','M','交叉示例','足部从上方越过强化头部。点「看拱桥」切到侧视。'],['five','T','五条产线','两条轻型、两条中型、一条重型，各用自己的设备。'],['twins','B','双线共用','两台轻型机组装台共用上游。'],['mixed','M','中型和重型','并排看两种双武器配置。'],['duo','L','四个出口','同一台组装台依次发往 D、待命、A 和 C。'],['jam','K','缺机身演练','打开机身开关，观察积货恢复。'],['light','L','轻型机','机身、头部、足部、机枪。'],['medium','M','中型机','机身、强化头部、足部、机枪、激光枪。'],['heavy','T','重型机','强化机身、头部、强化足部、激光枪、电磁炮。'],['empty','U','空白车间','在 56 × 34 的场地上自由搭建。']];
  modal('选择布局','<p>切换会重置战场、库存和机队。要保留当前布置，请先导出蓝图。</p>'+plans.map(([key,k,n,d])=>`<button class="choice" data-demo="${key}">${icon(k)}<div><b>${n}</b><small>${d}</small></div><span>↗</span></button>`).join(''))
 }
 function help(){modal('车间操作',`<p><b class="gold">1　摆设备</b>　从左侧拖入，或先点设备再点地面。选中后点击左右箭头旋转，空格顺时针，Shift + 空格逆时针。滚轮缩放，拖地面平移，中键拖动调整视角。双击设备拉近。点开关生产。P 暂停演练。</p><p><b class="gold">2　接传送带</b>　圆口接方口，也能从入口反向接线。右栏点未连接的部件就能找上游。拖拽或依次点两个口都可以。点地面固定拐点，Tab 切换横竖顺序，退格撤回，回车确认。两条直段垂直交叉时，后铺的一条抬高，同一处最多两层。留出接口外一格。右键取消。双出口自动轮流，一路堵住就走另一路。</p><p><b class="gold">3　用强化台</b>　机身、头部、足部接进去会自动强化。接基础武器后选机枪、激光枪或电磁炮。组装台每个入口都需要一件，到齐才同时取走。点部件行可追查来料。</p><p><b class="gold">4　派新机</b>　组装台的四个出口轮流出机。选中组装台后点去向，或直接点图上的出口。待命会留在复垦区，停用会跳过该口。战损不会自动补位，离厂后用中控改派。</p><p><b class="gold">5　删除与撤销</b>　选中后点删除，Ctrl+Z 撤销编辑。带上有货才弹出损失警告。丢弃的货物无法找回。设备本身和机内投入可回收。${io.send?'主机确认后生效。':'演练结束前请导出布局。'}</p>`)}
 function quick(id,i){
  let m=F.find(get(),id);select(m,null,true,false);
  modal(D[m.k].name+' · 出口 '+(i+1),'<p>已送出 '+m.sent[i]+' 台。选择下一台机器人的去向。</p>'+targetBtns(m,i)+'<p>待命会留在复垦区下层，停用会跳过该出口。</p>')
 }
 function download(){
  let a=document.createElement('a'),url=URL.createObjectURL(new Blob([JSON.stringify(F.blueprint(get()),null,2)],{type:'application/json'}));
  a.href=url;a.download='Noctis_V7_Layout.json';a.click();setTimeout(()=>URL.revokeObjectURL(url),5000);
 }
 function imported(file){
  if(io.send)return;
  if(!file)return;if(file.size>500000)return toast('文件过大');
  file.text().then(raw=>{let b=F.restore(JSON.parse(raw));modal('导入布局到演练？','<p>蓝图含 '+b.nodes.length+' 台设备和 '+b.belts.length+' 条传送带。将重置本轮战场与经济，不载入兵力和库存。</p>',()=>{io.reset('import',b);enter()},'载入演练')}).catch(()=>toast('需要 V7 蓝图，请检查版本、位置和接口。'))
 }
 function enter(){
  if(io.send)for(let id of ['five','preset','pause','speed','save','load'])$(id).hidden=true;
  host.hidden=false;close();cancel();mode='move';resetView();let s=get();
  let who=io.get().layout==='jam'?'B':null;
  select(s.nodes.find(n=>who?n.k===who:F.robot(n.k)>=0)||s.nodes[0],null,true,false);syncMode();update=-1;render()
 }
 function leave(){close();cancel();host.hidden=true}
 function command(e){
  let b=e.target.closest('button');if(!b)return;
  let s=get(),m=chosen(),v=b.dataset;
  if('close'in v){close();return}
  if('demo'in v){io.reset(v.demo);enter();return}
  if('mode'in v){setMode(v.mode);return}
  if('k'in v){if(!e.detail)startBuild(v.k);return}
  if('dest'in v){
   let [id,i,dest]=v.dest.split(',');if(!$('shade').hidden)close();edit('Target',{id:+id,i:+i,dest});return
  }
  if('find'in v){select(F.find(s,+v.find));return}
  if('weapon'in v){edit('Recipe',{id:m.id,weapon:v.weapon});return}
  if('need'in v){
   let edge=F.getIn(s,m,+v.need);
   if(edge)select(null,edge);else beginPort([m.id,0,+v.need].join(','));return
  }
  if('out'in v){beginPort([m.id,1,v.out].join(','));return}
  if('start'in v){popPresets();return}
  switch(b.id){
   case 'preset':popPresets();break;
   case 'okay':{let cb=modalCb;close();cb?.();break}
   case 'apply':apply();break;
   case 'back':case 'clear':cancel();panel();break;
   case 'switch':power(m);break;
   case 'ccw':case 'leftTurn':rotate(-1);break;
   case 'turn':case 'cw':rotate();break;
   case 'upgrade':edit('Boost',{id:m.id});break;
   case 'resetInput':edit('ResetInput',{id:m.id});break;
   case 'trash':case 'remove':dismantle(m,line());break;
   case 'undo':edit('Undo');break;
   case 'funds':io.deposit();break;
   case 'help':help();break;
   case 'rear':io.rear();break;
   case 'map':io.map();break;
   case 'pause':io.pause();break;
   case 'speed':io.speed();break;
   case 'overview':az=0;el=1.5707;size();break;
   case 'angled':az=-.135;el=1.02;size();break;
   case 'overpass':seeBridge();break;
   case 'whole':fullView();break;
   case 'five':modal('载入五条独立产线？','<p>将重置战场和当前布局。要保留布置，请先导出蓝图。</p>',()=>{io.reset('five');enter()},'载入');break;
   case 'plus':setZoom(zoom*1.2);break;
   case 'minus':setZoom(zoom/1.2);break;
   case 'fit':resetView();break;
   case 'all':edit('PowerAll',{on:!s.nodes.some(n=>n.on)});break;
   case 'save':download();break;
   case 'load':$('file').value='';$('file').click();break
  }
  update=-1;render()
 }
 function down(e){
  if(e.button===1&&e.target.closest('#grid')){e.preventDefault();drag={x:e.clientX,y:e.clientY,kind:'orbit',az,el};return}
  if(e.button===2){e.preventDefault();if(!$('shade').hidden)close();else if(start||build||mode==='erase')setMode('move');else select();return}
  if(e.button!==0||!$('shade').hidden)return;
  let t=e.target,s=get(),lib=t.closest('[data-k]'),p=t.closest('[data-port]'),tog=t.closest('[data-toggle]');
  let x=e.clientX,y=e.clientY;
  if(lib){e.preventDefault();startBuild(lib.dataset.k);drag={x,y,kind:'library'};return}
  if(!t.closest('#grid'))return;e.preventDefault();
  if(preview)return;
  if(build){drop(gridPos(e,build));return}
  let m=F.find(s,+t.closest('[data-m]')?.dataset.m),edge=s.belts.find(b=>b.id===+t.closest('[data-b]')?.dataset.b);
  let gt=t.closest('[data-gate]'),ip=t.closest('[data-inlet]');
  if(deck&&!gt&&!p&&!start&&!tog){
   let hit=deck.pick(x,y);
   if(hit?.[0]==='Device'){m=F.find(s,+hit[1]);edge=null}
   else if(hit?.[0]==='Belt'){edge=s.belts.find(q=>q.id===+hit[1]);m=null}
  }
  if(gt&&!start&&mode!=='erase'){quick(...gt.dataset.gate.split(',').map(Number));return}
  if(ip){
   let [id,i]=ip.dataset.inlet.split(',').map(Number);m=F.find(s,id);
   if(start){beginPort([id,0,i].join(','));return}
   if(mode!=='erase'){select(m);toast('入口 '+(i+1)+' · '+items[F.spec(m).inputs[i]]+' ×1');return}
  }
  if(gt)m=F.find(s,+gt.dataset.gate.split(',')[0]);
  if(p&&mode!=='erase'){
   beginPort(p.dataset.port);
   if(start&&!preview)drag={x,y,kind:'port'};return
  }
  if(start){bend(cell(e));return}
  if(mode==='erase'){dismantle(m,edge);return}
  if(tog){power(F.find(s,+tog.dataset.toggle));return}
  if(edge){select(null,edge,true,true,xy(e));return}
  if(m){select(m);drag={x,y,kind:'machine',m,base:xy(e)};return}
  drag={x,y,kind:'pan',cx,cy}
 }
 function move(e){
  if(host.hidden||!$('shade').hidden||preview)return;
  let dx=drag?e.clientX-drag.x:0,dy=drag?e.clientY-drag.y:0;
  if(drag&&Math.hypot(dx,dy)>4)drag.moved=true;if(drag?.moved)floatPos();if(drag?.kind==='orbit'){az=drag.az-dx*.007;el=Math.max(.43,Math.min(1.5707,drag.el+dy*.005));size();return}
  if(start){
   let p=root.elementFromPoint(e.clientX,e.clientY)?.closest('[data-port]');
   if(p?.dataset.port.split(',')[1]===(start.reverse?'1':'0'))aimPort(p.dataset.port,false);else{hoverMemo='';guide(cell(e))}
   return
  }
  if(build){
   let rect=$('space').getBoundingClientRect(),inside=e.clientX>rect.left&&e.clientX<rect.right&&e.clientY>rect.top&&e.clientY<rect.bottom;
   if(inside){$('ghost').hidden=true;placement(gridPos(e,build))}
   else{
    deck?.ghost(null);ghost=null;$('toolsLayer').innerHTML='';if(drag?.moved){let g=$('ghost');g.hidden=false;g.style.left=e.clientX+'px';g.style.top=e.clientY+'px';sethtml('ghost',icon(build.k)+D[build.k].name)}
   }
  }else if(drag?.moved){
   let a=$('plane').getScreenCTM().inverse(),z=1;[dx,dy]=[dx*a.a+dy*a.c,dx*a.b+dy*a.d];
   if(drag.kind==='pan'){cx=drag.cx-dx/z;cy=drag.cy-dy/z;size()}
   if(drag.kind==='machine'){let m=drag.m;placement({...m,x:m.x+Math.round(dx/(z*40)),y:m.y+Math.round(dy/(z*40))})}
  }
 }
 function up(e){
  if(host.hidden||!drag)return;
  let d=drag;drag=null;$('ghost').hidden=true;
  if(!d.moved){if(d.kind==="pan")select();return}
  if(d.kind==='library'){if(!drop(gridPos(e,build))){cancel();panel()}}
  if(d.kind==='machine'&&ghost){
   let z={id:d.m.id,x:ghost.x,y:ghost.y,r:ghost.r};cancel();edit('Move',z)
  }
  if(d.kind==='pan')floatPos();
  if(d.kind==='port'&&start&&!preview){
   let h=root.elementFromPoint(e.clientX,e.clientY),p=h?.closest('[data-port]'),ip=h?.closest('[data-inlet]');
   if(p)aimPort(p.dataset.port,true);else if(!ip&&h?.closest('#grid'))bend(cell(e));else if(ip){let [id,i]=ip.dataset.inlet.split(',');aimPort([id,0,i].join(','),true)}
  }
 }
 $('grid').addEventListener('dblclick',e=>{let m=F.find(get(),+e.target.closest('[data-m]')?.dataset.m);if(!m||build||start)return;let [w,h]=F.dims(m);frame(m.x+w/2,m.y+h/2-.45,Math.max(9,w+3),h+2)});
 root.addEventListener('click',command);root.addEventListener('pointerdown',down);
 root.addEventListener('contextmenu',e=>e.preventDefault());
 window.addEventListener('pointermove',move);window.addEventListener('pointerup',up);
 window.addEventListener('pointercancel',()=>{if(!host.hidden)cancel()});
 $('file').onchange=e=>imported(e.target.files[0]);$('shade').onclick=e=>{if(e.target===$('shade'))close()};
 $('grid').addEventListener('wheel',e=>{e.preventDefault();setZoom(zoom*Math.exp(-e.deltaY*.0013),e)},{passive:false});
 window.addEventListener('keydown',e=>{
  if(host.hidden)return;e.stopImmediatePropagation();
  if(e.code==='Space'||e.code==='Delete'||(e.ctrlKey||e.metaKey)&&e.code==='KeyZ')e.preventDefault();
  if(e.repeat)return;
  if(e.key==='Escape'){if(!$('shade').hidden)close();else setMode('move');return}
  if(!$('shade').hidden)return;
  if(start&&!preview&&e.code==='Tab'){e.preventDefault();vertical=!vertical;hoverMemo='';if(guidePos)guide(guidePos);return}
  if(start&&(e.code==='Backspace'||(e.ctrlKey||e.metaKey)&&e.code==='KeyZ')){
   e.preventDefault();
   if(preview){preview=null;$('confirm').hidden=true;hoverMemo=''}
   else if(commands.length)pins=commands.pop();else {cancel();return}
   guide(pins.at(-1)||F.ports(F.find(get(),start.a),!start.reverse)[start.i].at);hints();return
  }
  if((e.ctrlKey||e.metaKey)&&e.code==='KeyZ'){cancel();edit('Undo');return}
  if(e.code==='Space'||e.code==='KeyR'){if(!start)rotate(e.shiftKey?-1:1);return}
  if(e.code==='KeyP'&&!io.send)io.pause();
  if(e.key==='Enter'&&preview)apply();if(e.code==='Delete'&&!build&&!start)dismantle(chosen(),line());
  if(e.code==='KeyE')io.map();if(e.code==='KeyG')io.rear()
 },true);
 $('guidance').innerHTML='<span><b>●</b> 圆口出料</span><span><b>□</b> 方口进料</span><span><b>↶</b> Ctrl + Z 撤销</span>';
 new ResizeObserver(size).observe($('space'));catalog();
 return {enter,leave,render,root,select,apply,toast,modal,close,cancel}
}
