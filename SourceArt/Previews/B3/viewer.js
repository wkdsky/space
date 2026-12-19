import {cameras} from './bridge.js';
const motionFile='models/B3_BridgeDeploy.glb';
import {valveNames} from './valves.js';
import {Studio} from './scene.js';
import {locations,order,labels} from './layout.js';

const $=id=>document.getElementById(id);
const icons={
  menu:'M3 5h18M3 12h18M3 19h18',close:'m5 5 14 14M5 19 19 5',
  cube:'m3 7 9-5 9 5v10l-9 5-9-5z M3 7l9 5 9-5M12 12v10',
  scene:'m2 8 10-5 10 5-10 5zM2 12l10 5 10-5M2 16l10 5 10-5',
  wire:'M12 2 2 8l3 12h14l3-12zM2 8l10 5 10-5M12 2v11l-7 7m7-7 7 7',
  reset:'M8 4H4v4m12-4h4v4M4 16v4h4m12-4v4h-4M12 8a4 4 0 1 0 .01 0',
  full:'M3 8V3h5M3 16v5h5M21 8V3h-5m5 13v5h-5',
  pic:'M3 3h18v18H3zM3 17l6-6 4 4 3-3 5 5M16 7a1.4 1.4 0 1 0 .01 0',
  target:'M12 2v5m0 10v5M2 12h5m10 0h5M12 5a7 7 0 1 0 .01 0',
  bridge:'M2 17h20M5 5v15m14-15v15M5 7q7 10 14 0M9 11v6m6-6v6',
  ice:'M12 2v20M3 7l18 10M3 17 21 7M9 4l3 3 3-3M9 20l3-3 3 3M3 11l4-2-1-4m12 14-1-4 4-2',
  cut:'M4 4h6v16H4zM14 4h6v16h-6M14 7l3-3m-3 8 6-6m-6 11 6-6m-4 9 4-4',
  save:'M12 2v13m-5-5 5 5 5-5M4 15v6h16v-6'
};
document.querySelectorAll('[data-icon]').forEach(b=>b.insertAdjacentHTML('afterbegin','<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.65" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="'+icons[b.dataset.icon]+'"/></svg>'));
const rail=document.querySelector('aside');
let chosen='01',compare=false,source='front',request=0,studio,assets;
const buttons=new Map();
function announce(message=''){
  $('notice').hidden=!message;
  $('notice').textContent=message;
}
function toggle(id,flag){$(id).setAttribute('aria-pressed',flag)}
function options(area,items,active,handle){
  $(area).replaceChildren(...items.map(([k,label])=>{
    const b=document.createElement('button');
    b.textContent=label;b.classList.toggle('active',active===k);b.onclick=()=>handle(k);
    return b;
  }));
}
function setSource(k){
  source=k;
  $('refImage').src='ref/'+chosen+'_'+k+'.png';
  $('refImage').alt=locations[chosen][0]+' · '+labels[k];
  options('angles',assets[chosen].sources.map(s=>[s,labels[s]]),k,setSource);
}
function sync(){
  const {id,view,focus,cut,ice,wire}=studio.state;
  const drive=studio.drive,motion=!id&&view==='桥接';
  const valves=!id&&view==='阀门';
  $('valvePanel').hidden=$('valveLens').hidden=!valves;
  document.querySelector('.bottomFloat').hidden=valves;
  $('motion').hidden=$('bridgeViews').hidden=!motion;
  $('view').classList.toggle('show-drive',motion);
  if(motion)options('bridgeViews',Object.keys(cameras).map(k=>[k,k]),drive.shot,k=>{
    drive.shot=k;studio.frame();sync();
  });
  const one=Boolean(id);
  $('roomTab').classList.toggle('active',!one);$('oneTab').classList.toggle('active',one);
  $('layers').hidden=one;$('assetTools').hidden=!one;
  $('reference').hidden=!one||!compare;
  toggle('compare',compare);toggle('wire',wire);toggle('ice',ice);syncDrive();toggle('walls',cut);
  $('walls').disabled=view==='水下';
  for(const [key,b] of buttons)b.classList.toggle('active',key===(id||focus));
  const cams=one?['透视','正面','背面','左侧','右侧','俯视']:['总览','俯视','中控室','入口','水下','平台','阀门','桥接'];
  options('cams',cams.map(k=>[k,k]),focus?'':view,k=>{
    if(!one){if(k==='桥接')drive.shot='全桥';room(k);return}
    studio.state.view=k;studio.frame();
    const name=Object.keys(labels).find(s=>labels[s]===k);
    if(assets[id].sources.includes(name))setSource(name);
    sync();
  });
  $('hint').textContent=matchMedia('(pointer:coarse)').matches?'单指旋转　·　双指平移和缩放':one?'拖动旋转　·　滚轮缩放　·　左右键切换模型':'拖动旋转　·　滚轮缩放　·　右键平移　·　点选模型';
  if(one){
    const [name,,size,pos,note]=locations[id];
    $('current').textContent=name;
    $('stats').textContent=assets[id].faces.toLocaleString()+' 三角面　·　'+pos.length+' 处实例';
    $('note').textContent='装配尺寸 '+size.join(' × ')+' m（宽、深、高）。'+note;
    $('source').textContent=({P1:'Tripo P1',P1_refined:'Tripo P1 · 精修',P2:'Tripo P2',P2_refined:'Tripo P2 · 精修',manual:'手工重建'})[assets[id].source]+'　/　GLB';
    $('download').href=assets[id].file;
    $('download').download=assets[id].name+'.glb';
    if(compare)setSource(source);
  }else{
    const total=order.reduce((sum,k)=>sum+locations[k][3].length,0);
    $('current').textContent=focus?locations[focus][0]:({'总览':'鱼菜共生池','俯视':'分区俯视','中控室':'中央终端室','入口':'南侧入口站台','水下':'冰鳃栖息区','平台':'中央平台','阀门':'阀门联动','桥接':'双向伸缩桥'})[view];
    $('stats').textContent=focus?locations[focus][3].length+' 处实例　·　'+locations[focus][2].join(' × ')+' m':({
      '总览':'36 × 44 m　·　'+order.length+' 件模型　·　'+total+' 处实例',
      '俯视':'北向上　·　水池 36 × 36 m',
      '中控室':'平台 9 × 9 m　·　室内剖视',
      '入口':'两座爬梯井　·　双侧导轨',
      '水下':'8 座水下冷凝器　·　2 只成体　·　10 只幼体',
      '平台':'对边 9 m　·　直边步道约 1.8 m','阀门':'北　西　东　南','桥接':'两端各 6.75 m　·　总跨 13.5 m'
    })[view];
    $('source').textContent='B3　/　第四版装配';
    if(valves)$('hint').textContent='点击阀门或手轮，转到位后两处灯同步变绿';
    if(view==='中控室')$('hint').textContent='点击房间中央的主控台可启动伸缩桥';
  }
}
async function single(id){
  if(!assets?.[id]?.faces)return;
  const token=++request;
  rail.classList.remove('open');announce('正在载入 '+locations[id][0]+'…');
  try{
    await studio.display(id,assets[id].file);
    if(token!==request)return;
    chosen=id;source='front';announce();sync();
    buttons.get(id).scrollIntoView({block:'nearest'});
  }catch(err){if(token===request)announce('模型载入失败，请重新选择');console.error(err)}
}
function room(view='总览',focus=null){
  request++;announce();rail.classList.remove('open');
  if(['04A','04B','05'].includes(focus)){
    view='桥接';studio.drive.shot=focus==='05'?'全桥':focus==='04A'?'中央岛':'入口槽';
  }
  studio.roomView(view,focus);sync();
}
function chooseStep(n){
  const i=order.indexOf(chosen);
  single(order[(i+n+order.length)%order.length]);
}
function syncDrive(){
  const d=studio.drive,open=d.time>=4,playing=!!d.direction;
  $('scrub').value=Math.round(d.time*1000);
  $('seconds').textContent=d.time.toFixed(2)+' s';
  $('phase').textContent=d.phase;
  $('play').textContent=playing?'暂停':open?'收回':d.time>0?'继续展开':'展开';
  $('reverse').textContent=d.direction<0?'展开':d.direction>0||d.time>0?'收回':'展开';
  $('reverse').hidden=!playing&&(open||!d.time);
  $('bridge').disabled=$('play').disabled=$('scrub').disabled=!d.root;
  toggle('bridge',playing||open);
  $('bridge').querySelector('span').textContent=playing?'暂停':open?'收回桥面':d.time>0?'继续展开':'激活终端';
}
function install(){
  const d=studio.drive;
  d.onchange=syncDrive;
  const v=studio.valves;
  const switches=valveNames.map((name,i)=>{
    const b=document.createElement('button');
    b.textContent=name;
    b.onclick=()=>v.turn(i);
    $('valveSwitches').append(b);
    return b;
  });
  $('valveLens').onclick=()=>v.turn(v.selected);
  $('clearValves').onclick=()=>v.reset();
  v.onchange=()=>{
    v.slots.forEach(({lamps,progress,start,axis},i)=>{
      const b=switches[i];
      b.disabled=!axis||lamps.length<2;
      b.classList.toggle('active',i===v.selected);
      b.setAttribute('aria-pressed',progress===1);
      b.setAttribute('aria-busy',start!=null);
    });
    const {progress,start}=v.slots[v.selected];
    const label=valveNames[v.selected]+(progress===1?' · 已到位':start!=null?' · 转动中':' · 待转动');
    $('valveLens').querySelector('span').textContent=label;
    $('valveLens').disabled=switches[v.selected].disabled;
    $('valveLens').setAttribute('aria-label',label);
    $('clearValves').disabled=!v.slots.some(s=>s.progress||s.start!=null);
  };
  v.onchange();
  $('animatedGlb').href=motionFile;
  function activate(){
    if(!d.root)return;
    if(d.direction){d.pause();return}
    if(studio.state.view!=='桥接'){d.shot='全桥';room('桥接')}
    d.play(d.time>=4?-1:1);
  }
  studio.activate=activate;
  $('bridge').onclick=$('play').onclick=activate;
  $('reverse').onclick=()=>d.play(d.direction<0?1:-1);
  $('scrub').oninput=e=>{
    const time=Number(e.target.value)*.001;
    d.pause();d.seek(time);
  };
  $('menu').onclick=()=>rail.classList.add('open');
  $('close').onclick=()=>rail.classList.remove('open');
  document.querySelector('main').addEventListener('pointerdown',()=>rail.classList.remove('open'));
  $('roomTab').onclick=()=>room();$('oneTab').onclick=()=>single(chosen);
  $('locate').onclick=()=>room(chosen.startsWith('02')?'中控室':['08','10','11'].includes(chosen)?'水下':'总览',chosen);
  $('compare').onclick=()=>{compare=!compare;sync()};
  $('hideRef').onclick=()=>{compare=false;sync()};
  $('enlarge').onclick=()=>{$('zoom').querySelector('img').src=$('refImage').src;$('zoom').showModal()};
  $('zoom').onclick=()=>$('zoom').close();
  for(const [id,key] of Object.entries({wire:'wire',ice:'ice',walls:'cut'})){
    $(id).onclick=()=>{
      const s=studio.state;s[key]=!s[key];
      studio.apply();sync();
    };
  }
  $('reset').onclick=()=>studio.frame();
  if(!document.fullscreenEnabled)$('full').hidden=true;
  $('full').onclick=()=>document.fullscreenElement?document.exitFullscreen():document.documentElement.requestFullscreen();
  document.addEventListener('keydown',e=>{
    if($('zoom').open||e.altKey||e.ctrlKey||e.metaKey)return;
    if(e.key==='Escape'){rail.classList.remove('open');if(studio.state.id||studio.state.focus)room()}
    if(studio.state.id&&['ArrowRight','ArrowLeft'].includes(e.key))chooseStep(e.key==='ArrowRight'?1:-1);
    const shortcut={f:'full',r:'reset',w:'wire'}[e.key.toLowerCase()];
    if(shortcut)$(shortcut).click();
  });
}
async function start(){
  const catalog=await (await fetch('catalog.json')).json();
  assets=Object.fromEntries(catalog.map(a=>[a.id,{...a,file:'models/'+a.name+'.glb'}]));
  let group;
  $('count').textContent=order.length;
  for(const id of order){
    const [name,category,,instances]=locations[id];
    if(category!==group){
      group=category;const h=document.createElement('h2');h.textContent=group;$('list').append(h);
    }
    const b=document.createElement('button');
    b.disabled=!assets[id].faces;
    b.innerHTML='<img alt="" loading="lazy" src="ref/'+id+'_front.png"><span>'+name+'<small>'+id+'　× '+instances.length+'</small></span>';
    b.onclick=()=>single(id);b.dataset.id=id;buttons.set(id,b);$('list').append(b);
  }
  studio=new Studio($('viewport'),single);install();
  if(location.hash==='#valves')room('阀门');
  else if(location.hash==='#island')room('平台');
  else sync();
  const queue=['00','01','05','08','06','07','03','09','01B','10','11','02A','02B','02C','02D','02E'];
  let finished=0;
  const failed=[];
  async function load(){
    while(queue.length){
      const id=queue.shift();
      if(assets[id].faces)try{if(id==='05')await studio.addBridge(motionFile);else await studio.add(assets[id])}catch(e){failed.push(id);console.error(id,e)}
      $('progress').firstElementChild.style.width=(++finished*100/(order.length-2))+'%';
    }
  }
  await Promise.all([load(),load()]);
  $('progress').hidden=true;
  if(failed.length)announce('装配未载入 '+failed.join('、')+'，请刷新重试');
  if(studio.state.focus)studio.frame();
}
start().catch(err=>{announce('无法启动 3D 视图，请检查浏览器是否启用 WebGL 2。');console.error(err)});

