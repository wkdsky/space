import * as T from 'three';
import {OrbitControls} from 'three/addons/controls/OrbitControls.js';
import {cfg,Simulation,P,G,names,colors,legs,actions,steps,guns,phase,moves,dt,vec,side,xy,Z,max,min,clamp,abs,sin,cos,PI,rad,floor,run,rise,rearWall} from './simulation.js';
import {studio,astronaut,loadRig,effects} from './world.js';
const $=id=>document.getElementById(id),txt=(id,value)=>$(id).textContent=value;
const icons={
  full:'M3 9V3h6 M15 3h6v6 M21 15v6h-6 M9 21H3v-6',image:'M3 4h18v16H3z M3 16l6-6 6 6 3-3 3 3 M16 8h1v1h-1z',
  focus:'M3 9V4h5 M16 4h5v5 M21 15v5h-5 M8 20H3v-5 M12 7a5 5 0 1 0 .01 0z M12 10v4 M10 12h4',
  camera:'M2 7h5l2-3h6l2 3h5v13H2z M12 9a4 4 0 1 1-.01 0z',
  pulse:'M2 13h5l3-9 4 16 3-7h5',gyro:'M4 12a8 8 0 1 0 16 0 8 8 0 1 0-16 0 M1 12h22 M12 1v5 M12 18v5 M5 15l14-6',
  layers:'M2 7l10-5 10 5-10 5z M2 12l10 5 10-5 M2 17l10 5 10-5',again:'M4 10a8.5 8.5 0 1 1 2 8 M4 4v6h6',x:'M5 5l14 14 M19 5L5 19',
  bones:'M4 17l6-6 3 3 6-7 M2 17h3v3H2z M18 4h3v3h-3z M9 9h3v3H9z',
  ik:'M5 3v11m-3-3 3 3 3-3 M18 3v11m-3-3 3 3 3-3 M2 19h20',
  support:'M3 18l9-14 9 14z M12 5v8l8 4 M12 13l-8 4',
  ranges:'M2 12a10 8 0 1 0 20 0 10 8 0 1 0-20 0 M7 12a5 3.5 0 1 0 10 0 5 3.5 0 1 0-10 0',
  hit:'M4 6a13 13 0 0 1 16 0L12 20z M7 11q5-3 10 0',
  flat:'M2 16h20 M4 12h16 M6 8h12',up:'M2 19h6v-5h6V9h6V4 M3 10l6-6 M4 4h5v5',down:'M2 4v5h6v5h6v5h7 M14 4l6 6 M15 10h5V5',
  compare:'M2 6h5v12H2z M10 4h4v16h-4z M17 6h5v12h-5z',
  play:'M7 4l12 8-12 8z',pause:'M6 4h4v16H6z M14 4h4v16h-4z',free:'M3 10l9-7 9 7v9H3z M9 19v-6h6v6',
};
function icon(key){return '<svg aria-hidden="true" viewBox="0 0 24 24" fill="'+(['play','pause'].includes(key)?'currentColor':'none')+'" stroke="currentColor" stroke-width="1.65" stroke-linecap="round" stroke-linejoin="round"><path d="'+icons[key]+'"/></svg>'}
document.querySelectorAll('[data-ico]').forEach(el=>el.insertAdjacentHTML('afterbegin',icon(el.dataset.ico)));
const active=(el,on)=>{el.classList.toggle('active',on);el.setAttribute('aria-pressed',!!on)};
function btn(where,id,label,callback,col){
    const b=document.createElement('button');b.id=id;b.innerHTML=label;b.onclick=callback;
    if(col)b.style.setProperty('--c',col);$(where).append(b);return b;
}
let opts={focus:2,compare:false,mode:'Idle',terrain:0,wall:false},sim,playing=true,rate=1,ready=false,follow=true;
let scene,renderer,camera,controls,world,hero,fx,rigs=[],currentRef=2,selectedQuick='',lastMove='',baseDist=1,zoom=1;
const debug=new Set(),held=new Set(),stage=$('stage');
const clips=[['Idle','Gait','Gun','Poke'],['Idle','Gait','Gun','Sweep','Reverse','Combo','Stow'],['Idle','Gait','Gun','DrawHammer','Slam','HammerSwing','Kick','StowHammer']];
const quick=[['kite','12','风筝'],['approach','4','逼近'],['corner','1.8','墙角逼停'],['belly','1.6','钻腹下']];
const debugNames={bones:'骨骼线框',ik:'IK 落点射线',support:'支撑多边形',ranges:'距离滞回环',hit:'判定扇区'};
const resetKeys=()=>{held.clear();lastMove=''};
function setPlay(flag){
    playing=flag; $('play').innerHTML=icon(flag?'pause':'play');$('play').setAttribute('aria-label',flag?'暂停':'播放');
    $('live').innerHTML=flag?'<i class="dot"></i> LIVE':'Ⅱ &nbsp; PAUSED';lastTime=performance.now();accum=0;
}
function switchModel(i){
    opts.compare=i===3;
    if(!opts.compare)opts.focus=i;
    if(!clips[opts.focus].includes(opts.mode)&&opts.mode!=='Free')opts.mode='Idle';
    if(opts.compare)opts.mode='Idle';
    if(!$('drawer').hidden)selectRef(opts.focus);
    selectedQuick='';opts.distance=undefined;opts.belly=opts.mode==='Kick';
    reset(true);
}
function chooseMode(mode){
    opts.mode=mode;opts.belly=mode==='Kick';opts.distance=undefined;selectedQuick='';
    if(mode==='Poke')opts.wall=true;
    reset(true);
}
function widgets(){
    const f=opts.focus;
    document.body.style.setProperty('--bot',colors[f]);
    names.forEach((_,i)=>active($('model'+i),i===(opts.compare?3:f)));
    for(let t of [0,1,-1])active($('ground'+t),opts.terrain===t);
    active($('wall'),opts.wall);active($('frame'),follow);
    $('approach').querySelector('b').textContent=f===1?'2 m':'4 m';
    for(const [id] of quick)active($(id),id===selectedQuick);
    $('compare').hidden=!opts.compare;
    colors.forEach((_,i)=>active($('focus'+i),f===i));
    $('clips').replaceChildren();
    const free=btn('clips','clipFree',icon('free')+'自由遇敌',()=>chooseMode('Free'));
    active(free,opts.mode==='Free');
    const label=document.createElement('span');label.textContent='单招';$('clips').append(label);
    for(const key of clips[f]){
        let name=key==='Gun'?guns[f]:key==='Gait'?steps[f]:actions[key];
        active(btn('clips','clip'+key,name,()=>chooseMode(key)),opts.mode===key);
    }
    $('slopeInfo').hidden=!opts.terrain;
    txt('slopeInfo','踏高 21 cm　踏深 25 cm　坡角 '+(Math.atan2(rise,run)/rad).toFixed(1)+'°');
    txt('limit','俯仰上限 ±'+G[f].PitchLimit+'°');
    $('seek').max=sim.duration;
    for(const r of [.25,.5,1])active($('rate'+r),r===rate);
}
function reset(reframe=true){
    resetKeys();sim=new Simulation(opts);setPlay(true);widgets();
    if(ready){if(reframe)resetCam();draw()}
}
function preset(id){
    const q=quick.find(item=>item[0]===id);selectedQuick=id;
    opts.mode='Free';opts.distance=opts.focus===1&&id==='approach'?2:+q[1];opts.wall=id==='corner';opts.belly=id==='belly';
    reset(true);
}
function setWall(flag){
    opts.wall=flag;
    sim.wall=flag?rearWall(sim.focus,sim.terrain):null;
    sim.command({wall:sim.wall});active($('wall'),opts.wall);
}
function selectRef(id){
    currentRef=id;$('concept').src=cfg.refs[id];$('concept').className='';
    colors.forEach((_,i)=>active($('page'+i),id===i));
}
function drawer(open){
    $('drawer').hidden=$('shade').hidden=!open;
    document.body.classList.toggle('compareArt',open);
    active($('ref'),open);
    if(open)selectRef(opts.focus);
    size();dirty=true;
}
function wire(){
    names.forEach((n,i)=>{
        btn('models','model'+i,(i===3?icon('compare'):'<i class="dot"></i>')+n,()=>switchModel(i),colors[i]);
        if(i===3)return;
        btn('compare','focus'+i,n.split(' · ')[0],()=>{opts.focus=i;sim.focus=sim.bots[i];sim.opts.focus=i;
            if(opts.mode!=='Free'&&opts.mode!=='Idle'&&opts.mode!=='Gait')chooseMode('Idle');else {widgets();draw()}},colors[i]);
        btn('pages','page'+i,n,()=>selectRef(i));
    });
    for(let [s,key,n] of [[0,'flat','平地'],[1,'up','上楼梯'],[-1,'down','下楼梯']]){
        btn('terrain','ground'+s,icon(key)+n,()=>{
            opts.terrain=s;
            if(s&&opts.mode==='Idle')opts.mode='Gait';
            reset(true);
        });
    }
    for(const [id,d,n] of quick)btn('quick',id,'<b>'+d+' m</b>'+n,()=>preset(id)).className='glass';
    for(const [key,n] of Object.entries(debugNames)){
        btn('debug','debug_'+key,icon(key)+n+'<i class="toggle"></i>',e=>{
            debug.has(key)?debug.delete(key):debug.add(key);
            active(e.currentTarget,debug.has(key));if(key==='ranges'&&follow)resetCam();draw()
        })
    }
    $('clearDebug').onclick=()=>{const wide=debug.has('ranges');debug.clear();for(const b of $('debug').children)active(b,false);if(wide&&follow)resetCam();draw()};
    for(const r of [.25,.5,1])btn('timeRate','rate'+r,r+'×',()=>{rate=r;widgets()});
    $('ref').onclick=()=>drawer($('drawer').hidden);
    $('close').onclick=$('shade').onclick=()=>drawer(false);
    $('concept').onclick=()=>{$('concept').classList.toggle('zoom')};
    $('full').onclick=()=>document.fullscreenElement?document.exitFullscreen():document.documentElement.requestFullscreen().catch(()=>{});
    $('frame').onclick=()=>{follow=!follow;active($('frame'),follow);if(follow)resetCam()};
    $('resetCam').onclick=resetCam;
    $('wall').onclick=()=>{setWall(!opts.wall);draw()};
    $('play').onclick=()=>{if(sim.t>=sim.duration-.0001)sim.seek(0);setPlay(!playing)};
    $('restart').onclick=()=>{sim.seek(0);setPlay(true);resetCam()};
    $('seek').onpointerdown=()=>setPlay(false);
    $('seek').oninput=e=>{setPlay(false);sim.seek(+e.target.value);syncCamera(true);draw()};
    legs.forEach(key=>{const el=document.createElement('span');el.textContent=key;$('contacts').append(el)});
    window.addEventListener('keydown',e=>{
        if(e.code==='Escape'){drawer(false);return}
        if(!ready||(!$('drawer').hidden&&innerWidth<1100))return;
        if(e.code==='Space'){e.preventDefault();if(!e.repeat)$('play').click();return}
        if(/^(Key[WASD]|Arrow(Left|Right|Up|Down))$/.test(e.code)){
            e.preventDefault();if(!e.repeat){goLive();held.add(e.code);updateKeys()}
        }
    });
    window.addEventListener('keyup',e=>{if(held.delete(e.code))updateKeys()});
    window.addEventListener('blur',()=>{if(held.size){held.clear();updateKeys()}});
}
function goLive(){
    if(opts.mode!=='Free'){
        opts.mode='Free';opts.distance=undefined;
        sim.command({live:true});sim.duration=30;
        sim.hero.visible=true;selectedQuick='';widgets()
    }
    if(!playing)setPlay(true);
}
function updateKeys(){
    const press=(k,a)=>Number(held.has('Key'+k)||held.has('Arrow'+a));
    const forward=xy(camera.getWorldDirection(vec())).normalize();
    const v=forward.clone().multiplyScalar(press('W','Up')-press('S','Down')).addScaledVector(side(forward),press('A','Left')-press('D','Right')).normalize();
    const sig=v.toArray().join(',');
    if(sig!==lastMove){sim.command({key:v.toArray()});lastMove=sig}
}
function picking(canvas){
    const ray=new T.Raycaster(),ndc=new T.Vector2();let drag=false,start=null;
    function pick(e){
        const r=canvas.getBoundingClientRect();
        ndc.set((e.clientX-r.left)/r.width*2-1,1-(e.clientY-r.top)/r.height*2);
        ray.setFromCamera(ndc,camera);
        let nearest=null;
        const terrain=sim.terrain;
        for(let i=terrain?-8:0;i<=(terrain?8:0);i++){
            const hit=ray.ray.intersectPlane(new T.Plane(Z,-i*rise*terrain),vec());
            if(!hit||abs(hit.x)>59||abs(hit.y)>59||abs(hit.z-floor(hit.x,terrain))>.001)continue;
            if(!nearest||hit.distanceTo(camera.position)<nearest.distanceTo(camera.position))nearest=hit;
        }
        return nearest;
    }
    function destination(e){
        const p=pick(e);if(!p)return;goLive();sim.command({dest:p.toArray()});
    }
    canvas.addEventListener('pointerdown',e=>{
        if(e.button!==0||!ready)return;
        start=[e.clientX,e.clientY];pick(e);
        drag=e.shiftKey||(sim.hero.visible&&!!ray.intersectObject(hero.root,true).length);
        if(drag){controls.enabled=false;canvas.setPointerCapture(e.pointerId);destination(e)}
    },true);
    canvas.addEventListener('pointermove',e=>{if(drag)destination(e)});
    canvas.addEventListener('pointerup',e=>{
        if(drag){drag=false;controls.enabled=true}
        else if(start&&Math.hypot(start[0]-e.clientX,start[1]-e.clientY)<4&&e.button===0)destination(e);
        start=null;
    });
    canvas.addEventListener('pointercancel',()=>{drag=false;controls.enabled=true;start=null});
    canvas.addEventListener('dblclick',resetCam);
}
function frame(){
    const b=sim.focus,p=sim.hero;
    let center=b.pos.clone(),h=[1.05,1.46,2.26][b.id],distance=max(h*(opts.terrain?3.6:3.18),3.7);
    if(p.visible)distance=h*2.53;
    center.z+=h*.485;
    if(p.visible){
        const midpoint=p.pos.clone().addScaledVector(Z,.88);
        const range=center.distanceTo(midpoint);
        center.lerp(midpoint,opts.compare?.26:.43);
        const view=xy(camera.position.clone().sub(controls.target)).normalize();
        const horizontal=abs(xy(p.pos).sub(xy(b.pos)).dot(side(view)));
        distance=max(distance,(horizontal+2.12)/(.457*camera.aspect),(range*.52+2.2)/.86,4.8,(range*.33+1.7)/.45);
        if(opts.terrain)distance=max(distance,6.3+range*.68);
    }
    if(b.action==='HammerSwing')distance=max(distance,9.4);
    if(opts.compare){
        center.set(0,0,0);sim.bots.forEach(r=>center.add(r.pos));center.multiplyScalar(1/3);center.z+=.96;
        if(p.visible)center.lerp(p.pos.clone().addScaledVector(Z,.91),.28);
        distance=max(distance,8.32,8.1/(.48*camera.aspect));
        for(const r of sim.bots)distance=max(distance,center.distanceTo(r.pos)*2.12);
    }
    if(debug.has('ranges')){
        center.copy(b.pos);distance=max(distance,[P.RetreatEnd,P.StowRange,P.StowHammerRange][b.id]*.043);
    }
    return {center,distance};
}
function resetCam(){
    if(!ready)return;
    follow=true;active($('frame'),true);zoom=1;
    controls.target.set(0,0,0);
    camera.position.copy(debug.has('ranges')?vec(.08,-.32,1):opts.compare?vec(.97,-.29,.36):
        opts.belly?vec(.97,.23,.43):opts.terrain?vec(.33,-1,.39):vec(.45,-1,.335));
    syncCamera(true);controls.update();
}
function syncCamera(snap=false){
    if(!follow)return;
    const {center,distance}=frame(),v=camera.position.clone().sub(controls.target).normalize();
    controls.target.lerp(center,snap?1:.17);
    baseDist=T.MathUtils.lerp(baseDist,distance,snap?1:.13);
    camera.position.copy(controls.target).addScaledVector(v,baseDist*zoom);
    camera.lookAt(controls.target);camera.updateMatrixWorld();
}
function size(){
    const w=stage.clientWidth,h=stage.clientHeight;
    renderer.setSize(w,h,false);camera.aspect=w/h;camera.updateProjectionMatrix();
    if(ready)syncCamera(true);
}
function label(b){
    if(b.action==='HammerIdle'&&b.speed>.03)return '持锤逼近';
    if(b.action!=='Ranged')return actions[b.action];
    if(sim.opts.mode==='Idle')return '悬浮待机';
    if(!b.visibleTarget)return b.speed>.03?'返回守卫点':'目标脱离视线';
    if(b.retreat)return sim.t<b.escape?'切线逃窜':'侧后急退';
    if(b.blade)return '横刃待命';
    if(sim.opts.mode==='Gait')return b.speed>.03?steps[b.id]:b.settle<P.SettleTime?'停步回正':'悬浮待机';
    if(b.laser||b.tracer||sim.opts.mode==='Gun')return guns[b.id];
    return b.speed>.1?'追踪接敌':'锁定目标';
}
function hud(){
    if(opts.wall!==(sim.wall!==null)){opts.wall=sim.wall!==null;active($('wall'),opts.wall)}
    const b=sim.focus,ph=phase(b,sim.t),g=b.g,m=moves[b.action];
    txt('act',label(b));txt('phase',ph.name);$('phase').className=ph.key;
    $('phaseFill').style.width=ph.u*100+'%';
    $('phaseFill').style.background=ph.key==='strike'?'#ff7570':ph.key==='warn'?'#f0b766':'var(--a)';
    txt('details',m?'前摇 '+m[0].toFixed(2)+'　判定 '+m[1].toFixed(2)+'　后摇 '+m[2].toFixed(2)+' s':
        (b.hammer?'持锤警戒　超过 8.5 m 收锤':b.blade?'横刃已展开　超过 4.2 m 翻回':b.retreat?'拉开距离　超过 10 m 解除':names[b.id]+'　/　'+steps[b.id]));
    function value(id,num,units){$(id).innerHTML=num+'<em>'+units+'</em>'}
    value('distance',sim.hero.visible?b.distance.toFixed(2):'—','m');
    value('speed',b.speed.toFixed(2),'m/s');value('support',b.support,'/ 4');
    txt('stance',b.id===2?(b.action==='DrawHammer'?'翻锤中':b.action==='StowHammer'?'收锤中':b.hammer?'持锤近战':'双轨炮'):
        b.id===1&&(b.blade||b.flip>=179)?'匕首':'远程');
    value('bias',b.bias.toFixed(2),'cm');
    txt('clearTitle',b.id===2?'钻头净空':'底盘升降');
    value('clear',Math.round(b.clear??b.height*1000),'mm');
    b.feet.forEach((f,i)=>$('contacts').children[i].classList.toggle('on',!f.lifted));
    for(const k of ['pitch','roll']){
        txt(k,b[k].toFixed(1)+'°');const n=clamp(b[k]/(k==='pitch'?g.PitchLimit:10),-1,1)*50;
        Object.assign($(k+'bar').style,{left:(50+min(0,n))+'%',width:abs(n)+'%'});
    }
    txt('flip',b.id?b.flip.toFixed(1)+'°':'—');txt('rail',b.id?b.sweep.toFixed(1)+'°':'—');
    const p=sim.hero,tag=({Laser:'激光',Gun:'远程',Sweep:'横扫 · 打断交互',Reverse:'反扫 · 打断交互',Slam:'冲击波',HammerSwing:'抡锤横扫',Kick:'重踹',Poke:'戳刺'})[p.kind];
    txt('lastHit',p.hits?tag+'　× '+p.byKind[p.kind]:'暂无命中');
    $('notice').hidden=!debug.has('ranges')&&!debug.has('ik')&&ph.key!=='weak';
    txt('notice',ph.key==='weak'?'核心暴露　反击窗口 0.85 s':debug.has('ranges')?['撤退 6 m　解除 10 m','横扫 2.25 m　收刃 4.2 m','重踹 2.5 m　抡锤 4.2 m　砸地 5.5 m　拔锤 6 m　收锤 8.5 m'][b.id]:
       'FL 原模　L1 '+b.meta.legs.FL.L1_mm.toFixed(1)+' / L2 '+b.meta.legs.FL.L2_mm.toFixed(1)+' mm　× '+b.scale);
    const mark=$('mark');
    if(sim.t-p.lastHit<.3){
        const point=p.pos.clone().addScaledVector(Z,1.98).project(camera);
        Object.assign(mark.style,{left:((1+point.x)*50)+'%',top:((1-point.y)*50)+'%',opacity:1});mark.textContent=p.launch?'击退 '+p.launch.range.toFixed(2)+' m':tag+'命中';
    }else mark.style.opacity=0;
    $('seek').value=sim.t;$('fill').style.width=sim.t/sim.duration*100+'%';
    $('time').innerHTML=sim.t.toFixed(2)+' <span>/ '+sim.duration.toFixed(2)+' s</span>';
}
let lastTime=0,accum=0;
function draw(){
    if(!ready)return;
    scene.fog.near=max(8,baseDist*zoom*.85);scene.fog.far=scene.fog.near+28;
    world.update(sim,controls.target);hero.update(sim);
    rigs.forEach((r,i)=>r.update(sim.bots.find(b=>b.id===i),sim));
    fx(sim,rigs,debug);
    const age=sim.t-sim.hero.lastHit;
    const shake=sim.hero.kind==='Slam'?clamp(1-age/.36,0,1)*sim.hero.shake:0;
    const q=camera.quaternion.clone();
    if(shake){camera.rotateX(rad*1.8*shake*sin(82*age));camera.rotateZ(rad*shake*sin(65*age))}
    renderer.render(scene,camera);camera.quaternion.copy(q);camera.updateMatrixWorld();
    hud();
}
function animate(now){
    const delta=min(.15,max(0,(now-lastTime)*.001));lastTime=now;
    if(playing){
        accum+=delta*rate;
        while(accum>=dt){
            if(sim.t+dt*.5>=sim.duration){
                if(opts.mode!=='Free'){sim.seek(0);syncCamera(true)}
                else {sim.duration+=30;$('seek').max=sim.duration}
            }
            sim.step();accum-=dt;
        }
        if(held.size)updateKeys();
        syncCamera();
    }
    const changed=controls.update();
    if(playing||changed||dirty)draw();
    dirty=false;requestAnimationFrame(animate);
}
let dirty=true;
function state(){
    const screen=sim.hero.pos.clone().addScaledVector(Z,.9).project(camera),bounds=stage.getBoundingClientRect();
    function drillGap(b){
        if(b.id!==2)return null;
        const bit=rigs[2].bones.J_BellyDrill.localToWorld(vec(0,0,-P.DrillBelowPivot*.01));
        return (bit.z-floor(bit.x,sim.terrain))*1000;
    }
    return {ready,time:sim.t,mode:sim.opts.mode,terrain:sim.terrain,wall:sim.wall,playing,rate,compare:opts.compare,focus:opts.focus,
      debug:[...debug],rendered:renderer.info.render.triangles,models:rigs.map(r=>r.info),trace:sim.trace,
      hero:{pos:sim.hero.pos.toArray(),hits:sim.hero.hits,kind:sim.hero.kind,flight:sim.hero.launch?.range||0,
        screen:[bounds.left+(1+screen.x)*bounds.width/2,bounds.top+(1-screen.y)*bounds.height/2]},
      bots:sim.bots.map(b=>({id:b.id,pos:b.pos.toArray(),action:b.action,stage:phase(b,sim.t).key,
        speed:b.speed,distance:b.distance,retreat:b.retreat,visibleTarget:b.visibleTarget,laser:b.laser,shots:b.shotCount,leg:b.leg,
        hammer:b.hammer,blade:b.blade,bias:b.bias,trail:b.trail,extension:b.extension,slide:b.slide,
        core:rigs[b.id].wpos('J_HoverCore').toArray(),support:b.support,pitch:b.pitch,roll:b.roll,clear:b.clear,drill:drillGap(b),flip:b.flip,sweep:b.sweep,height:b.height,lead:b.lead,
        valid:Object.values(rigs[b.id].bones).every(bone=>bone.matrixWorld.elements.every(Number.isFinite)),
        feet:b.feet.map(f=>({lifted:f.lifted,p:f.contact.toArray(),error:f.contact.distanceTo(rigs[b.id].wpos(f.n+'Tip'))}))
      }))};
}
async function main(){
    try{
        renderer=new T.WebGLRenderer({antialias:true,alpha:false,powerPreference:'high-performance'});
        renderer.setPixelRatio(min(devicePixelRatio,1.7));renderer.toneMapping=T.ACESFilmicToneMapping;
        renderer.toneMappingExposure=1.12;renderer.shadowMap.enabled=true;renderer.shadowMap.type=T.PCFSoftShadowMap;
        const canvas=renderer.domElement;canvas.setAttribute('aria-label','机器人三维场景');stage.prepend(canvas);
        camera=new T.PerspectiveCamera(33,1,.025,160);camera.up.copy(Z);camera.position.set(5,-6,3);
        controls=new OrbitControls(camera,canvas);controls.minDistance=.7;controls.maxDistance=65;
        controls.maxPolarAngle=PI*.49;controls.enableDamping=true;controls.dampingFactor=.18;controls.zoomToCursor=false;
        controls.addEventListener('change',()=>{dirty=true});
        canvas.addEventListener('wheel',()=>{zoom=clamp(camera.position.distanceTo(controls.target)/baseDist,.13,6)},{passive:true});
        canvas.addEventListener('pointerdown',e=>{if(e.button===2){follow=false;active($('frame'),false)}});
        size();new ResizeObserver(()=>{size();dirty=true}).observe(stage);
        world=studio(renderer);scene=world.scene;hero=astronaut(scene);fx=effects(scene,camera);
        for(let i=0;i<3;i++){
            txt('loading','正在装载 '+names[i]+'　'+(i+1)+' / 3');
            await new Promise(r=>requestAnimationFrame(r));
            const rig=await loadRig(i,scene);rigs.push(rig);$('progress').value=i+1;
        }
        wire();picking(canvas);ready=true;reset(true);$('load').hidden=true;
        window.robotLab={state,floor,rig:id=>rigs[id],trial:options=>new Simulation({...sim.opts,...options}),seek(t){setPlay(false);sim.seek(t);syncCamera(true);draw();return state()},
            target(x,y){goLive();sim.command({dest:[x,y,0]})},step(n){setPlay(false);for(let i=0;i<n;i++)sim.step();syncCamera(true);draw();return state()}};
        lastTime=performance.now();requestAnimationFrame(animate);
    }catch(e){txt('loading','装载失败 · '+e.message);console.error(e)}
}
main();
