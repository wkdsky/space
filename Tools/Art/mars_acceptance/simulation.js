// SI units, Z up and X forward. Angles in degrees except for headings (radians).
import {Vector3 as V, Quaternion as Q, MathUtils} from 'three';
export const cfg=JSON.parse(document.getElementById('config').textContent);
export const P=cfg.profile,G=P.gaits,legs=['FL','FR','BL','BR'],dt=1/120;
export const {sin,cos,PI,abs,min,max,sqrt,atan2}=Math;
export const rad=PI/180,clamp=MathUtils.clamp,unit=x=>clamp(x,0,1);
export const ease=(a,b,x)=>MathUtils.smoothstep(x,a,b),Z=new V(0,0,1),Y=new V(0,1,0),X=new V(1,0,0);
export const vec=(x=0,y=0,z=0)=>new V(x,y,z), dir=a=>vec(cos(a),sin(a)),rot=(v,a)=>v.clone().applyAxisAngle(Z,a);
export const side=v=>vec(-v.y,v.x),xy=v=>vec(v.x,v.y),angle=v=>atan2(v.y,v.x);
export const run=P.TreadDepth/100,rise=P.MaxStep/100;
export function floor(x,terrain){
    return terrain*clamp(Math.floor((x+run/2)/run),-8,8)*rise;
}
// Plane of a finite barrier. Keep it fixed in the scene after deployment.
export function rearWall(b,terrain){
    const {x,y}=b.pos.clone().addScaledVector(dir(b.yaw),-1.42);
    return {x,y,z:floor(x,terrain)-.08,yaw:b.yaw};
}
function planeDist(w,p){return (p.x-w.x)*cos(w.yaw)+(p.y-w.y)*sin(w.yaw)}
function withinWall(w,p){return abs((p.y-w.y)*cos(w.yaw)-(p.x-w.x)*sin(w.yaw))<=6}
function slideAlongWall(w,p,next,radius){
    if(!w||!withinWall(w,next)||p.z>w.z+2.7)return;
    const sign=planeDist(w,p)<0?-1:1,d=sign*planeDist(w,next);
    if(d<radius)next.addScaledVector(dir(w.yaw),sign*(radius-d));
}
function clearSight(a,b,sim){
    const w=sim.wall;
    if(w){
        const d=planeDist(w,a),e=planeDist(w,b);
        if(d*e<=0&&d!==e){
            const pt=a.clone().lerp(b,d/(d-e));
            if(withinWall(w,pt)&&pt.z>=w.z&&pt.z<=w.z+2.7)return false;
        }
    }
    // Intersection with each stair nosing, also valid for a downhill ray.
    if(sim.terrain&&a.x!==b.x)for(let i=-8;i<8;i++){
        const u=((i+.5)*run-a.x)/(b.x-a.x);
        if(u<=0||u>1)continue;
        const high=rise*max(i*sim.terrain,(i+1)*sim.terrain);
        if(MathUtils.lerp(a.z,b.z,u)<high)return false;
    }
    return true;
}
export const names=['轻型 · 幽蓝','中型 · 琥珀橙','重型 · 深猩红','三阶同台'];
export const colors=['#4adfff','#ffb555','#ff5a60'];
export const actions={Idle:'待机',Gait:'步态',Gun:'远程射击',Poke:'惊恐戳刺',Sweep:'翻刃横扫',Combo:'反扫二连',Reverse:'反向横扫',Stow:'翻回远程',DrawHammer:'切持锤',HammerIdle:'持锤待机',Slam:'持锤砸地',HammerSwing:'持锤抡锤',StowHammer:'收锤切远程',Kick:'粗腿重踹',Free:'自由遇敌'};
export const steps=['对角小跑','稳健交替','单足重步'],guns=['幽蓝点射','机枪 + 激光','双轨炮 + 激光'];
export const moves={...P.moves,DrawHammer:[P.HammerFlipTime,0,0,0],StowHammer:[P.HammerFlipTime,0,0,0],Reverse:[0,...P.moves.Sweep.slice(1)],Stow:[P.moves.Sweep[0],0,0,0]};
export function duration(a){const m=moves[a];return m ? m[0]+m[1]+m[2] : 0}
const shotTime=.085;
function newBot(id,pos){
    let meta=cfg.manifest.models[cfg.tiers[id]],g=G[id],scale=g.scale;
    const joints=Object.fromEntries(Object.entries(meta.pivots_mm).map(([k,v])=>[k,new V(...v).multiplyScalar(.001)]));
    const feet=legs.map((key,i)=>{
        const info=meta.legs[key],n='J_Leg_'+key+'_';
        return {n,hip:joints[n+'Hip'],knee:joints[n+'Knee'],tip:joints[n+'Tip'],end:joints[info.ik_end],
          L1:info.L1_mm*.001,L2:info.L2_mm*.001,phase:(id===2?[0,.5,.75,.25]:[0,.5,.5,0])[i],
          swing:-1,planted:null,goal:null,from:null,lifted:false,touch:-5};
    });
    const rest=feet.reduce((v,f)=>v.add(vec(abs(f.tip.x),abs(f.tip.y))),vec()).multiplyScalar(scale/4);
    return {id,g,scale,meta,joints,feet,rest,grade:0,uphill:0,lastZ:pos.z,settle:P.SettleTime,stopGroup:0,pos,home:pos.clone(),yaw:0,cycle:0,travel:X.clone(),speed:0,lean:0,
        tilt:new Q(),pitch:0,roll:0,height:0,clear:null,heading:0,slope:0,lead:0,action:'Ranged',start:0,
        lock:0,leg:0,blade:false,hammer:false,lastHeavy:'',retreat:false,laser:false,escape:0,side:1,nextShot:0,shot:-10,
        laserClock:0,struck:false,impact:pos.clone(),hitCount:0,fireEnd:vec(),shock:0,shotCount:0,
        flip:0,sweep:0,slide:0,extension:0,crouch:0,raise:0,reach:0};
}
export const localToWorld=(b,v)=>rot(v.clone().multiplyScalar(b.scale),b.yaw).add(b.pos);
export const worldToLocal=(b,v)=>rot(v.clone().sub(b.pos),-b.yaw).multiplyScalar(1/b.scale);
export function phase(b,t){
    const m=moves[b.action],age=max(0,t-b.start);
    if(!m)return {key:'ready',name:b.retreat?'撤退':b.speed>.03?'移动':b.laser?'锁定':'就绪',u:1,age:0};
    if(age+1e-7<m[0])return {key:'warn',name:'前摇',u:unit(age/m[0]),age};
    if(age+1e-7<m[0]+m[1])return {key:'strike',name:'判定',u:unit((age-m[0])/m[1]),age};
    return {key:b.action==='Slam'?'weak':'recover',name:b.action==='Slam'?'核心暴露':'后摇',u:unit((age-m[0]-m[1])/(m[2]||1)),age};
}
export function sample(b,t){
    const m=moves[b.action]||[0,0,0,0],age=t-b.start;
    let w=unit(age/max(.0001,m[0])),a=unit((age-m[0])/max(.0001,m[1])),r=unit((age-m[0]-m[1])/max(.0001,m[2]));
    let prev=b.sweep;
    b.flip=b.blade||b.hammer?180:0;b.sweep=b.id===1?prev*(1-14*dt):0;b.slide=b.extension=b.crouch=b.raise=b.reach=b.shock=0;
    switch(b.action){
      case 'Sweep':case 'Reverse':{
        const back=b.action==='Reverse';
        b.flip=180*((b.blade||back)?1:w);
        b.sweep=(back?-1:1)*P.SweepDegrees*(a-.5*(back?1:w));
        b.slide=b.blade?0:G[1].SlideCm*.01*sin(PI*w);break;
      }
      case 'Stow':b.flip=180*(1-w);b.slide=G[1].SlideCm*.01*sin(PI*w);break;
      case 'DrawHammer':case 'StowHammer':{
        const u=b.action==='DrawHammer'?w:1-w;
        b.slide=G[2].SlideCm*.01*ease(0,.2,u)*(1-ease(.8,1,u));
        b.flip=180*ease(.2,.8,u);break;
      }
      case 'HammerSwing':{
        const ready=ease(0,1,w),hold=1-ease(0,1,r);
        b.slide=G[2].SlideCm*.01*ease(0,.35,w)*(1-ease(.6,1,r));
        b.extension=P.HammerStroke*.0066*ready*hold;
        b.flip=180+(-8*ready+12*a)*hold;
        // Center the outboard hammer head on the target, accounting for the extended handle.
        const offset=atan2(.326+b.slide,(.2755+b.extension)*cos((b.flip-180)*rad))/rad;
        b.sweep=(P.HammerDegrees*(a-.5*ready)-offset*ready)*hold;break;
      }
      case 'Slam':{
        const pull=ease(.15,.95,r),down=ease(0,.3,a),raise=ease(.25,1,w);
        b.sweep=-43*raise*(1-pull);
        b.flip=180+(-66*raise*(1-down)+77*down)*(1-pull);
        b.slide=G[2].SlideCm*.01*ease(0,.25,w)*(1-ease(.85,1,r));
        b.extension=P.HammerStroke*.01*(.35*raise+.65*down)*(1-pull);
        b.crouch=P.HammerDrop*.01*down*(1-ease(.7,1,r));
        b.shock=P.ShockRadius*.01*unit((a-.3)/.7);break;
      }
      case 'Poke':case 'Kick':b.raise=w*(1-r);b.reach=ease(0,.45,a)*(1-ease(0,.8,r));break;
    }
}
// Fixed-length, two-link solution in the calibrated component frame.
function solve(h,pole,goal,A,B){
    const axis=goal.clone().sub(h),d=clamp(axis.length(),abs(A-B)+1e-5,A+B-1e-5);
    if(axis.lengthSq()<1e-12)axis.set(0,0,-1);else axis.normalize();
    pole.addScaledVector(axis,-axis.dot(pole));
    if(pole.lengthSq()<1e-12)pole.crossVectors(axis,abs(axis.z)>.9?X:Z);
    const x=(A*A-B*B+d*d)/(2*d);
    const knee=h.clone().addScaledVector(axis,x).addScaledVector(pole.normalize(),sqrt(max(0,A*A-x*x)));
    return [knee,h.clone().addScaledVector(axis,d)];
}
function stance(b,i){
    const pt=vec(i<2?b.rest.x:-b.rest.x,i%2?b.rest.y:-b.rest.y).multiplyScalar(1-b.grade*[.12,.19,.23][b.id]);
    pt.y+=(i%2?1:-1)*[.04,.14,.30][b.id]*max(0,(i<2?1:-1)*b.uphill);
    return pt;
}
function updateFoot(b,f,i,walk,terrain,t){
    const center=stance(b,i);
    const span=b.id===2?.25:.5,groups=1/span;
    let delta=vec(),lift=0,swing=-1;
    if(walk){
        const local=(1+b.cycle-f.phase)%1,stance=(1-span)/b.hz,half=stance/2;
        if(local<span){
            swing=local/span;
            const elapsed=local/b.hz,remaining=(span-local)/b.hz;
            // Reconstruct the departure and predicted touchdown from THIS frame's rest point.
            // Round just the endpoints to soften ground contact without a long centroid excursion.
            const u=swing+.18*(ease(0,1,swing)-swing);
            const travel=MathUtils.lerp(-elapsed-half,remaining+half,u)*b.speed;
            delta.copy(b.travel).multiplyScalar(travel);
            const target=rot(center,b.yaw).add(b.pos).addScaledVector(b.travel,(remaining+half)*b.speed);
            target.z=floor(target.x,terrain);
            f.goal=target;
            if(f.swing<0||swing<f.swing)f.fromZ=f.planted?.z??b.pos.z;
            lift=sin(PI*swing)*b.g.Lift*.01;
        }else{
            // For constant velocity this is a world-locked support, even across a skipped boundary.
            delta.copy(b.travel).multiplyScalar((half-(local-span)/b.hz)*b.speed);
        }
        delta.applyAxisAngle(Z,-b.yaw);
    }else if(f.stop&&b.settle<P.SettleTime){
        const order=(f.phase*groups-b.stopGroup+groups)%groups;
        const u=unit(b.settle/P.SettleTime*groups-order);
        const weight=1-ease(0,1,u);
        delta.copy(f.stop).multiplyScalar(weight);
        lift=f.stopLift*weight;
        if(u>0&&u<1&&(f.stop.length()>P.SettleThreshold*.01||f.stopLift>.001)&&!b.raise){
            swing=u;lift+=sin(PI*u)*min(.055,f.stop.length()*.3);
        }
    }
    const local=center.clone().add(delta);
    for(const axis of ['x','y']){
        const r=center[axis];
        local[axis]=r*clamp(local[axis]/r,.48,1.52);
    }
    if(f.swing>=0&&swing<0)f.touch=t;
    f.swing=swing;
    f.lifted=swing>=0||b.raise>0&&b.leg===i;
    f.offset=rot(local,b.yaw);
    f.lift=lift;
    f.h=f.hip.clone().sub(b.joints.J_Chassis).applyQuaternion(b.tilt).add(b.joints.J_Chassis);
}
// Fit one common chassis height and footprint. Never drag just the downhill pair under the body.
function plant(b,terrain,safe,walk){
    let ceiling;
    for(let attempt=0;attempt<=6;attempt++){
        ceiling=Infinity;
        const width=1-.08*attempt;
        for(const f of b.feet){
            const p=b.pos.clone().addScaledVector(f.offset,width),ground=floor(p.x,terrain);
            p.z=ground+f.lift;
            if(walk&&f.swing>=0)p.z=max(ground+f.lift*.25,MathUtils.lerp(f.fromZ,f.goal.z,ease(0,1,f.swing))+f.lift);
            else f.goal=p.clone().setZ(ground);
            f.planted=p;
            const hip=localToWorld(b,f.h),pad=rot(f.end.clone().sub(f.tip),b.yaw).multiplyScalar(b.scale);
            const d=p.clone().add(pad).sub(hip),reach=(f.L1+f.L2-.0001)*b.scale;
            ceiling=min(ceiling,d.z+sqrt(max(0,reach*reach-d.x*d.x-d.y*d.y)));
        }
        if(ceiling>=safe)break;
    }
    b.height=max(safe,min(b.height,ceiling));
    const centroid=vec();
    b.feet.forEach((f,i)=>{
        f.h.z+=b.height/b.scale;
        const goal=worldToLocal(b,f.planted).add(f.end).sub(f.tip);
        if(b.raise>0&&b.leg===i)goal.addScaledVector(Z,b.raise*f.hip.z*.8).addScaledVector(dir(b.lock-b.yaw),b.reach*(f.L1+f.L2));
        // Intersect the link spheres with an outboard sagittal plane as the knee rises.
        const rest=f.knee.clone().sub(f.hip), sx=Math.sign(f.hip.x);
        const gap=[.255,.265,.282][b.id];
        if(f.lifted)goal.z=max((floor(f.planted.x,terrain)-b.pos.z+.006)/b.scale+f.end.z, min(goal.z,f.h.z-gap));
        const d=goal.clone().sub(f.h).applyQuaternion(b.tilt.clone().invert());
        const plane=max(.000001,d.x*d.x+d.z*d.z);
        const y=Math.sign(f.hip.y)*.065-f.hip.y;
        const along=(d.lengthSq()+f.L1*f.L1-f.L2*f.L2)*.5-y*d.y;
        const alongX=along/plane;
        const arc=sqrt(max(0,(f.L1**2-y*y-along*alongX)/plane));
        const bend=vec(d.x*alongX-sx*d.z*arc,y,d.z*alongX+sx*d.x*arc);
        const pole=rest.lerp(bend,ease(-.39,-.29,d.z)*(1-ease(.43,.56,d.length()))).applyQuaternion(b.tilt);
        [f.k,f.e]=solve(f.h,pole,goal,f.L1,f.L2);
        f.contact=localToWorld(b,f.e.clone().sub(f.end).add(f.tip));
        if(b.raise>0&&b.leg===i){
            for(let n=0;n<4&&f.contact.z<floor(f.contact.x,terrain)-.00001;n++){
                const safeTip=f.contact.clone().setZ(floor(f.contact.x,terrain)+.012);
                const target=worldToLocal(b,safeTip).add(f.end).sub(f.tip);
                [f.k,f.e]=solve(f.h,f.knee.clone().sub(f.hip).applyQuaternion(b.tilt),target,f.L1,f.L2);
                f.contact=localToWorld(b,f.e.clone().sub(f.end).add(f.tip));
            }
        }
        centroid.add(f.contact);
    });
    b.bias=xy(centroid.multiplyScalar(.25).sub(b.pos)).length()*100;
}
function stride(b,velocity,terrain,t){
    const probe=max(b.rest.x,b.rest.y);
    const rise=floor(b.pos.x+probe*cos(b.yaw),terrain)-floor(b.pos.x-probe*cos(b.yaw),terrain);
    const stair=abs(rise)>.04;
    if(!t){b.grade=+stair;b.uphill=clamp(rise/(P.MaxStep*.02),-1,1)}
    b.uphill+=clamp(clamp(rise/(P.MaxStep*.02),-1,1)-b.uphill,-dt*9,dt*9);
    b.grade=clamp(b.grade+(stair?1:-1)*dt*9,0,1);
    const speed=velocity.length(),g=b.g,walk=speed>.03,alpha=unit(speed/(g.Speed[0]+g.Speed[1])*200);
    const pace=unit((speed*100-g.Speed[0])/(g.Speed[1]-g.Speed[0]));
    const span=b.id===2?.25:.5;
    if(walk){
        const stride=min(MathUtils.lerp(...g.StrideCm,alpha)*.01,b.rest.x,b.rest.y)*(1-.55*b.grade);
        b.hz=max(MathUtils.lerp(...g.Cadence,pace),speed*(1-span)/stride);
        b.cycle=(b.cycle+dt*b.hz)%1;b.travel.copy(velocity).normalize();
        b.settle=0;
    }else{
        if(b.speed>.03){
            b.stopGroup=Math.floor(b.cycle/span);
            b.feet.forEach((f,i)=>{
                f.stop=rot(f.offset,-b.lastYaw).sub(stance(b,i));
                f.stopLift=max(0,f.planted.z-floor(f.planted.x,terrain));
            });
        }
        b.settle=min(P.SettleTime,b.settle+dt);
    }
    b.lean=walk?max(unit((speed-b.speed)/(dt*11)),b.lean-3*dt):0;
    b.speed=speed;
    b.lead=b.id===1?1:b.id===0?1+(alpha>.65):2+((walk&&b.slope>=0)||alpha>.65);
    const runAhead=b.lead*run,dh=floor(b.pos.x+b.travel.x*runAhead,terrain)-b.pos.z;
    b.slope=atan2(dh,runAhead)/rad;
    let pitch=b.slope*b.travel.dot(dir(b.yaw)),roll=0;
    if(b.id===1)pitch-=7*b.lean;
    if(b.id===2){pitch+=2*cos(4*PI*b.cycle)*alpha;roll=4*sin(2*PI*b.cycle)*alpha}
    const blend=!walk&&b.settle>=P.SettleTime?1:16*dt;
    b.pitch=MathUtils.lerp(b.pitch,clamp(pitch,-g.PitchLimit,g.PitchLimit),blend);
    b.roll=MathUtils.lerp(b.roll,roll,blend);
    b.tilt.setFromAxisAngle(Y,-rad*b.pitch).multiply(new Q().setFromAxisAngle(X,-rad*b.roll));
    let safe=-.14,bit;
    if(b.id===2){
        const pivot=b.joints.J_Chassis;
        bit=localToWorld(b,b.joints.J_BellyDrill.clone().addScaledVector(Z,-P.DrillBelowPivot*.01).sub(pivot).applyQuaternion(b.tilt).add(pivot));
        safe=.02-bit.z+max(b.pos.z,floor(bit.x,terrain));
    }
    const hop=b.id===0&&b.slope< -3?.08*alpha*abs(sin(2*PI*b.cycle)):0;
    const lift=max(safe,(b.slope>2?g.StairClearance*.01:0)-b.crouch*b.scale)+hop;
    // Remove deck-height discontinuities before easing the chassis in the gravity frame.
    const previous=b.height+b.lastZ-b.pos.z;
    b.lastZ=b.pos.z;b.lastYaw=b.yaw;
    b.height=max(safe,b.crouch&&!stair?lift:MathUtils.lerp(previous,lift,dt*(stair?8:22)));
    b.feet.forEach((f,i)=>updateFoot(b,f,i,walk,terrain,t));
    plant(b,terrain,safe,walk);
    if(bit)b.clear=(bit.z+b.height-floor(bit.x,terrain))*1000;
    b.support=b.feet.filter(f=>!f.lifted).length;
}

export class Simulation {
    constructor(opts){
        this.initial={...opts};this.opts={...opts};this.terrain=opts.terrain;
        this.frame=0;this.t=0;this.history=new Map();this.trace=[];this.bots=[];
        this.hero={pos:vec(),yaw:PI,walk:0,speed:0,lastHit:-10,launch:null,hits:0,byKind:{},kind:'',dest:null};
        const {focus,compare,mode,terrain}=opts;
        // Keep encounter targets visible over the lip. For gait tests, start
        // six treads before the midpoint to include the full traversal.
        const gait=mode==='Gait',start=!terrain?0:gait?-6*run:6*run;
        for(const id of compare?[0,1,2]:[focus]){
            const y=compare?(id-1)*2.65:0;
            const b=newBot(id,vec(start,y,floor(start,terrain)));
            this.bots.push(b);
            if(focus===id)this.focus=b;
        }
        const b=this.focus;
        let d=opts.distance??({Idle:2.6,Gun:5,Poke:1.8,Sweep:2,Reverse:2,Combo:1.9,Stow:5,DrawHammer:5.8,StowHammer:9,Slam:4,HammerSwing:3,Kick:1.6,Gait:4}[mode]||4);
        this.hero.pos.copy(b.pos).addScaledVector(dir(opts.belly?-1.24:0),d);
        this.hero.pos.z=floor(this.hero.pos.x,terrain);
        this.hero.yaw=PI+(opts.belly?-1.24:0);
        this.wall=opts.wall?rearWall(b,terrain):null;
        this.manual=mode!=='Free';
        this.duration=duration(mode)||({Combo:duration('Sweep')+duration('Reverse'),Gun:3,
            Gait:terrain?[.8,3.4,terrain>0?6.2:9.3][compare?2:focus]:(compare?1.6:3.2),Idle:6,Free:30}[mode]);
        if(gait)this.duration+=.55;
        if(['Slam','HammerSwing','Kick','StowHammer'].includes(mode))b.hammer=true;
        if(['Slam','HammerSwing','Kick','DrawHammer','StowHammer'].includes(mode))this.duration+=.48;
        if(mode==='Combo')this.begin(b,'Sweep');
        else if(moves[mode]){if(mode==='Stow'||mode==='Reverse')b.blade=true;this.begin(b,mode)}
        for(const bot of this.bots)this.tickBot(bot,0);
        this.hero.visible=mode!=='Gait'&&(!compare||mode!=='Idle');
    }
    log(b,what){this.trace.push([this.t,b.id,what]);if(this.trace.length>150)this.trace.shift()}
    begin(b,action){
        b.action=action;b.start=this.t;b.struck=false;
        if(!['Reverse','HammerIdle','Ranged'].includes(action)){
            const flat=xy(this.hero.pos).sub(xy(b.pos));
            b.lock=angle(flat);
            const local=rot(flat,-b.yaw);
            b.leg=(local.x<0&&b.id!==0?2:0)+(local.y>0?1:0);
            if(action!=='Kick'&&action!=='DrawHammer')b.yaw=b.lock;
            b.impact.copy(localToWorld(b,rot(vec(.1204,.466),-43*rad)));
            b.impact.z=floor(b.impact.x,this.terrain);
        }
        this.log(b,action);
    }
    hurt(b,kind,throwCm=0,origin=b.pos){
        const p=this.hero;p.hits++;b.hitCount++;
        p.byKind[kind]=(p.byKind[kind]||0)+1;
        if(kind!=='Laser'||this.t-p.lastHit>.28||p.kind==='Laser'){p.kind=kind;p.lastHit=this.t}
        if(kind!=='Laser')this.log(b,'Hit_'+kind);
        if(throwCm>0){
            let v=xy(p.pos).sub(xy(origin));
            if(kind==='HammerSwing')v=side(v);
            if(v.lengthSq()<1e-8)v.copy(X);
            const range=throwCm/100,flight=clamp(throwCm/900,.32,.68);
            p.launch={time:this.t,from:p.pos.clone(),velocity:v.normalize().multiplyScalar(range/flight),flight,range};
            p.dest=null;
        }
    }
    hit(b,t0){
        const m=moves[b.action],age=this.t-b.start;
        if(!m||b.struck||!m[1]||age+1e-7<m[0]||t0-b.start>=m[0]+m[1])return;
        const slam=b.action==='Slam',center=slam?b.impact:b.pos;
        const diff=this.hero.pos.clone().sub(center),d=xy(diff).length();
        if(abs(diff.z)>1.6)return;
        const yaw=angle(rot(diff,-b.lock))/rad;
        let hit=false;
        if(slam)hit=b.shock>0&&d<=b.shock+.00001;
        else if(['Sweep','Reverse','HammerSwing'].includes(b.action)){
            const hammer=b.action==='HammerSwing';
            const arc=t=>(unit((t-b.start-m[0])/m[1])-.5)*(hammer?P.HammerDegrees:P.SweepDegrees)*(b.action==='Reverse'?-1:1);
            const prior=arc(t0),now=arc(this.t);
            const inRange=hammer?d>=P.HammerSwingMin*.01&&d<=P.HammerSwingRange*.01:d<=P.SweepRange*.01;
            hit=inRange&&yaw>=min(prior,now)-12&&yaw<=max(prior,now)+12;
        }else hit=abs(yaw)<=32&&d<=(b.action==='Poke'?P.PokeRange:P.KickRange+70)*.01;
        if(hit&&clearSight(b.pos.clone().addScaledVector(Z,b.g.HitExtent[2]*.01),this.hero.pos.clone().addScaledVector(Z,.88),this)){
            if(slam)this.hero.shake=clamp(1-d/(P.ShockRadius*.01),.25,1);
            b.struck=true;this.hurt(b,b.action,m[3],center)
        }
    }
    tickBot(b,t0){
        const p=this.hero,mode=this.opts.mode,terrain=this.terrain,manual=this.manual;
        const flat=xy(p.pos).sub(xy(b.pos)),d=flat.length(),v=d?flat.normalize():dir(b.yaw);
        const eye=b.pos.clone().addScaledVector(Z,b.g.HitExtent[2]*.01),aim=p.pos.clone().addScaledVector(Z,.88);
        const range=eye.distanceTo(aim),limit=(P.Leash+b.g.Range)*.01;
        b.visibleTarget=manual||range<limit&&aim.distanceTo(b.home)<=limit&&clearSight(eye,aim,this);
        const distance=b.visibleTarget&&abs(p.pos.z-b.pos.z)<1.6?d:Infinity;
        const light=b.id===0,medium=b.id===1;
        const front=v.dot(dir(b.yaw)),blind=distance<(P.KickRange+70)*.01&&(front<.35||p.pos.z+.88-b.pos.z<b.g.HitExtent[2]*.0065);
        const blocked=light&&distance<P.PokeRange*.01&&!clearSight(eye,eye.clone().addScaledVector(v,-1.8),this);
        b.rear=blocked;
        if(!manual&&light)b.retreat=b.retreat?distance<=P.RetreatEnd*.01:distance<P.RetreatStart*.01;
        sample(b,this.t);
        this.hit(b,t0);
        const previous=b.action;
        let released=false;
        if(moves[previous]&&this.t-b.start+1e-7>=duration(previous)){
            if(previous==='Sweep'||previous==='Reverse')b.blade=true;
            if(previous==='Stow')b.blade=false;
            if(b.id===2){
                b.hammer=previous!=='StowHammer';
                if(['Slam','HammerSwing'].includes(previous))b.lastHeavy=previous;
                this.begin(b,b.hammer?'HammerIdle':'Ranged');
                released=previous!=='DrawHammer';
            }else if(previous==='Sweep'&&((manual&&mode==='Combo')||(!manual&&distance<P.ComboRange*.01)))this.begin(b,'Reverse');
            else if(!manual){
                if(previous==='Poke'){b.escape=this.t+.55;b.side*=-1}
                if(b.blade&&distance>P.StowRange*.01)this.begin(b,'Stow');
                else {b.action='Ranged';released=true}
            }
        }
        const follow=b.action==='HammerIdle'&&b.lastHeavy==='Slam'&&this.t-b.start<P.HammerChaseTime;
        const approach=(medium?P.SweepRange:follow?P.HammerSwingRange:P.SlamRange)*.01;
        if(!manual&&b.id===2&&(b.action==='Ranged'||b.action==='HammerIdle')){
            const strafe=abs(p.velocity?.dot(side(v))||0)*100;
            if(!b.hammer){
                if(!released&&distance<=P.DrawHammerRange*.01)this.begin(b,'DrawHammer');
            }else if(Number.isFinite(distance)&&distance>P.StowHammerRange*.01)this.begin(b,'StowHammer');
            else if(previous==='DrawHammer'||this.t-b.start+1e-7>=P.HammerPause){
                if(distance<P.KickRange*.01||blind)this.begin(b,'Kick');
                else if(distance>=P.HammerSwingMin*.01&&distance<=P.HammerSwingRange*.01&&
                    (b.lastHeavy==='Slam'||b.lastHeavy!=='HammerSwing'&&(distance<=3.2||strafe>=P.StrafeSpeed)))
                    this.begin(b,'HammerSwing');
                else if(distance<=approach)this.begin(b,'Slam');
            }
        }
        if(!manual&&b.action==='Ranged'&&!released){
            if(light&&distance<P.PokeRange*.01&&blocked&&this.t>=b.escape)this.begin(b,'Poke');
            if(medium){
                if(b.blade&&distance>P.StowRange*.01)this.begin(b,'Stow');
                else if(distance<P.SweepRange*.01)this.begin(b,'Sweep');
            }
        }
        if(b.action!==previous||b.start===this.t)sample(b,this.t);
        const free=b.action==='Ranged'||b.action==='HammerIdle', velocity=vec();
        if(free&&!b.visibleTarget){
            velocity.copy(xy(b.home)).sub(xy(b.pos));
            if(velocity.length()<.04)velocity.set(0,0,0);
            else b.yaw=angle(velocity);
        }else if(free&&!manual){
            if(!b.hammer||distance>approach)b.yaw=angle(v);
            if(light&&this.t<b.escape)velocity.copy(side(v)).multiplyScalar(b.side);
            else if(light&&b.retreat)velocity.copy(v).negate().addScaledVector(side(v),b.side*.55);
            else if(light&&distance>14)velocity.copy(v);
            else if(light&&distance>=P.RetreatEnd*.01)velocity.copy(side(v)).multiplyScalar(b.side*.45).addScaledVector(v,-clamp((12-distance)/2,-1,1));
            else if(!light&&distance>approach)velocity.copy(v);
        }else if(mode==='Gait'&&this.t<=this.duration-.55+1e-7&&!(this.opts.compare&&terrain&&b.pos.x>=2.38))velocity.copy(X);
        if(velocity.lengthSq()&&this.frame){
            velocity.normalize();
            let speed=(b.g.Speed[0]+b.g.Speed[1])*.005;
            speed=this.opts.speed??speed;
            const delta=floor(b.pos.x+velocity.x*run,terrain)-b.pos.z;
            if(!light&&abs(delta)>.04)speed=min(speed,(medium||delta<0?2:3)*run*b.g.Cadence[0]);
            if(!b.visibleTarget)speed=min(speed,b.home.distanceTo(b.pos)/dt);
            const next=b.pos.clone().addScaledVector(velocity,speed*dt);
            slideAlongWall(this.wall,b.pos,next,.57);
            next.z=floor(next.x,terrain);
            if(!manual&&b.visibleTarget&&next.distanceTo(b.home)>max(P.Leash*.01,b.pos.distanceTo(b.home)))next.copy(b.pos);
            velocity.subVectors(next,b.pos).setZ(0).multiplyScalar(1/dt);
            b.pos.copy(next);
        }else velocity.set(0,0,0);
        const can=!b.hammer&&b.visibleTarget&&range<=b.g.Range*.01&&(!manual||((mode==='Gun'||moves[mode]||mode==='Combo')&&b===this.focus));
        b.laser=can&&b.g.LaserDPS>0&&(medium||free);
        b.laserClock=b.laser?b.laserClock+this.t-t0:0;
        if(b.laserClock>=.1-1e-7){b.laserClock=0;this.hurt(b,'Laser')}
        if(can&&free&&!b.blade&&this.t>=b.nextShot){
            b.nextShot=this.t+b.g.ShotInterval;b.shot=this.t;b.fireEnd.copy(p.pos).z+=.94;b.shotCount++;
            for(let barrel=0;barrel<(b.id===2?2:1);barrel++)this.hurt(b,'Gun');
        }
        b.tracer=this.t-b.shot<shotTime;
        stride(b,velocity,terrain,this.t);
        b.distance=xy(p.pos).distanceTo(xy(b.pos));
    }
    step(){
        const last=this.t;
        this.t=++this.frame*dt;
        const p=this.hero,cmd=this.history.get(this.frame);
        if(cmd){
            if(cmd.live){this.manual=false;this.opts.mode='Free';p.visible=true}
            if(cmd.dest)p.dest=vec(...cmd.dest);
            if(cmd.key){this.key=vec(...cmd.key);p.dest=null}
            if('wall'in cmd)this.wall=cmd.wall;
        }
        const previous=p.pos.clone();
        let motion=vec();p.speed=0;
        if(p.launch){
            const a=p.launch,t=min(this.t-a.time,a.flight);
            p.pos.copy(a.from).addScaledVector(a.velocity,t);
            p.pos.z=MathUtils.lerp(a.from.z,floor(p.pos.x,this.terrain),t/a.flight)+.5*3.71*t*(a.flight-t);
            if(t>=a.flight-1e-6){p.pos.z=floor(p.pos.x,this.terrain);p.launch=null}
        }else{
            if(p.dest){
                motion.copy(p.dest).sub(p.pos);motion.z=0;
                if(motion.length()<.04)p.dest=null;
                motion.clampLength(0,4.6*dt);
            }else if(this.key)motion.copy(this.key).multiplyScalar(4.6*dt);
            p.pos.add(motion);
            p.speed=motion.length()/dt;p.walk+=motion.length()*5.5;
            if(p.speed>.05)p.yaw=angle(motion);
            p.pos.z=floor(p.pos.x,this.terrain);
        }
        if(this.wall){
            slideAlongWall(this.wall,previous,p.pos,.26);
            if(!p.launch)p.pos.z=floor(p.pos.x,this.terrain);
        }
        p.velocity=xy(p.pos).sub(xy(previous)).multiplyScalar(1/dt);
        for(const b of this.bots)this.tickBot(b,last);
    }
    command(c){this.history.set(this.frame+1,{...this.history.get(this.frame+1),...c})}
    seek(time){
        const tick=Math.round(time/dt);
        if(tick<this.frame){
            const past=this.history,limit=this.duration,focus=this.opts.focus;
            Object.assign(this,new Simulation(this.initial));this.history=past;this.key=null;this.duration=limit;
            this.opts.focus=focus;this.focus=this.bots.find(b=>b.id===focus);
        }
        while(this.frame<tick)this.step();
    }
}
