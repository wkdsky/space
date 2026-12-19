import * as T from 'three';
import {RoomEnvironment} from 'three/addons/environments/RoomEnvironment.js';
const {atan2}=Math;
import {GLTFLoader} from 'three/addons/loaders/GLTFLoader.js';
import {RoundedBoxGeometry} from 'three/addons/geometries/RoundedBoxGeometry.js';
import {cfg,legs,colors,vec,rot,dir,xy,side,angle,X,Y,Z,PI,sin,cos,max,min,abs,clamp,unit,ease,rad,P,run,rise,floor,phase,localToWorld,worldToLocal} from './simulation.js';

const cube=new T.BoxGeometry(),plane=new T.PlaneGeometry(),sphere=new T.SphereGeometry(.5,24,16);
const lit=(color,metalness=.4,roughness=.56)=>new T.MeshStandardMaterial({color,metalness,roughness});
const unlit=(color,opacity=1)=>new T.MeshBasicMaterial({color,transparent:opacity<1,opacity,depthWrite:opacity===1});
function mesh(parent,geo,mat,position,scale){
    const m=new T.Mesh(geo,mat);m.position.copy(position);if(scale)m.scale.copy(scale);parent.add(m);return m;
}
function texture(w,h,paint){
    let c=document.createElement('canvas');c.width=w;c.height=h;paint(c.getContext('2d'),w,h);
    let tex=new T.CanvasTexture(c);tex.colorSpace=T.SRGBColorSpace;tex.anisotropy=4;return tex;
}
const haze=texture(128,128,(c,w)=>{
    const a=c.createRadialGradient(64,64,0,64,64,64);a.addColorStop(0,'#fff');a.addColorStop(.3,'#ffffff90');a.addColorStop(1,'#ffffff00');c.fillStyle=a;c.fillRect(0,0,w,w)
});
const softShade=new T.MeshBasicMaterial({map:haze,color:0x000000,opacity:.8,transparent:true,depthWrite:false});
function shadow(root,diameter){const s=mesh(root,plane,softShade,vec(),vec(diameter,diameter,1));s.renderOrder=2;return s}
const deck=texture(1024,1024,(c,w)=>{
    c.fillStyle='#465464';c.fillRect(0,0,w,w);
    let seed=712874;
    for(let i=0;i<46000;i++){
        const rnd=()=>((seed=seed*16807%2147483647)/2147483647);
        c.fillStyle=rnd()>.5?'#ffffff0b':'#0000000f';c.fillRect(w*rnd(),w*rnd(),1+10*rnd(),1)
    }
    for(let q=0;q<4;q++){
        const x=q*256;
        c.fillStyle=q%2?'#818f9b60':'#28313e';c.fillRect(x,0,2,w);c.fillRect(0,x,w,2);
        c.fillStyle='#a8bccc70';c.fillRect(x+2,0,1,w);c.fillRect(0,x+2,w,1);
        for(let j=0;j<4;j++){
            let y=j*256;
            c.fillStyle='#97adbf';c.fillRect(x-9,y,20,2);c.fillRect(x,y-9,2,20);
            if(j%2||q%2)continue;
            for(const dx of [-12,12])for(const dy of [-12,12]){
                c.fillStyle='#293641';c.beginPath();c.arc((x+dx+w)%w,(y+dy+w)%w,2.3,0,PI*2);c.fill()
            }
        }
    }
});
function deckPlane(group,x0,x1,z){
    let tex=deck.clone();tex.wrapS=tex.wrapT=T.RepeatWrapping;
    tex.repeat.set((x1-x0)/4,30);tex.offset.x=x0/4;tex.needsUpdate=true;
    let mat=lit(0x8795a4,.32,.73);mat.map=tex;mat.envMapIntensity=.28;
    const m=mesh(group,plane,mat,vec((x0+x1)/2,0,z),vec(x1-x0,120,1));m.receiveShadow=true;
}
// One draw per material for the entire flight, including the open tread slats.
function batch(group){
    const mats=new Map();
    return {add(mat,pos,size,a=0){
        if(!mats.has(mat))mats.set(mat,[]);
        mats.get(mat).push(new T.Matrix4().compose(pos,new T.Quaternion().setFromAxisAngle(Z,a),size))
    },finish(){
        for(const [mat,list] of mats){
            const obj=new T.InstancedMesh(cube,mat,list.length);
            list.forEach((m,i)=>obj.setMatrixAt(i,m));obj.receiveShadow=true;group.add(obj)
        }
    }};
}
const steel=lit(0x526174,.63,.53),black=lit(0x1a232e,.6,.52),trim=lit(0x859aae,.68,.45),amber=lit(0xf7ac49,.38,.42),strip=unlit(0xb1e6fb);
steel.envMapIntensity=.42;trim.envMapIntensity=.48;
function steps(s){
    const group=new T.Group();
    if(!s)deckPlane(group,-60,60,0);
    else{
        deckPlane(group,-60,-8.5*run,-8*rise*s);deckPlane(group,8.5*run,60,8*rise*s);
        const box=batch(group);
        for(let i=-8;i<=8;i++){
            const x=i*run,z=i*s*rise;
            box.add(black,vec(x,0,z-.16),vec(run,120,.21));
            box.add(steel,vec(x-s*(run/2-.01),0,z-rise/2),vec(.02,120,rise));
            box.add(trim,vec(x-s*.106,0,z-.018),vec(.038,120,.036));
            for(let j=0;j<7;j++)box.add(steel,vec(x+s*(-.073+.031*j),0,z-.014),vec(.014,120,.026));
            for(let j=-108;j<=108;j++)box.add(steel,vec(x,j*.125,z-.015),vec(run,.012,.029));
            for(let j=-10;j<=10;j++){
                const y=j*1.5;
                box.add(black,vec(x,y,z-.01),vec(run,.068,.023));
                box.add(amber,vec(x-.107*s,y+.11,z+.002),vec(.022,.145,.005));
                box.add(amber,vec(x-.107*s,y-.11,z+.002),vec(.022,.145,.005));
                if(i%4===0)box.add(strip,vec(x-.125*s,y,z-.046),vec(.006,.045,.014));
            }
        }
        box.finish();
    }
    return group;
}
function barrier(){
    const g=new T.Group(),b=batch(g);
    b.add(black,vec(-.11,0,1.35),vec(.2,12,2.7));
    for(let j=-4;j<=3;j++){
        const y=1.5*j+.75;
        b.add(steel,vec(-.02,y,1.35),vec(.04,1.44,2.55));
        b.add(black,vec(0,y,.49),vec(.015,1.44,.22));
        b.add(amber,vec(.013,y,.545),vec(.01,1.44,.03));
        for(let n=0;n<9;n++)b.add(amber,vec(.012,y-.64+.16*n,.45),vec(.01,.08,.09));
        b.add(strip,vec(.01,y,2.46),vec(.012,.64,.027));
    }
    b.finish();return g;
}
export function studio(renderer){
    const scene=new T.Scene();
    scene.background=new T.Color(0x273849);scene.fog=new T.Fog(0x273849,8,36);
    const env=new RoomEnvironment(),pm=new T.PMREMGenerator(renderer);
    scene.environment=pm.fromScene(env,.035).texture;scene.environmentIntensity=.79;env.dispose();pm.dispose();
    const key=new T.DirectionalLight(0xfff5e6,2.25);
    key.castShadow=true;key.shadow.mapSize.set(1536,1536);
    key.shadow.bias=-.00034;key.shadow.normalBias=.009;
    Object.assign(key.shadow.camera,{left:-6,right:6,top:6,bottom:-6,near:.3,far:32});key.shadow.camera.updateProjectionMatrix();
    scene.add(key,key.target);
    const edge=new T.DirectionalLight(0x93cfff,3.1);edge.position.set(-3,4,2.9);scene.add(edge);
    const fill=new T.DirectionalLight(0xdaeeff,1.25);fill.position.set(3,-4,1.2);scene.add(fill);
    scene.add(new T.HemisphereLight(0xf1f8ff,0x475466,.64));
    const grounds=[steps(-1),steps(0),steps(1)],wall=barrier();scene.add(...grounds,wall);
    // Recessed lights and steel ribs in the distance give the staging floor a horizon.
    const back=new T.Group(),bb=batch(back);scene.add(back);
    for(let j=0;j<48;j++){
        const a=j/48*PI*2,h=dir(a).multiplyScalar(32);
        bb.add(black,h.clone().setZ(1.3),vec(.46,4.25,8),a);
        bb.add(steel,h.clone().multiplyScalar(.987).setZ(3),vec(.56,.48,13),a);
        bb.add(strip,h.clone().multiplyScalar(.972).setZ(2.8),vec(.04,.09,2.5),a);
        bb.add(strip,h.clone().multiplyScalar(.98).setZ(.59),vec(.04,3.35,.04),a);
    }
    bb.finish();
    function update(sim,target){
        key.position.copy(target).add(vec(4,-4,8));key.target.position.copy(target);
        grounds.forEach((g,i)=>g.visible=sim.terrain===i-1);
        wall.visible=sim.wall!==null;
        if(wall.visible){wall.position.copy(sim.wall);wall.rotation.z=sim.wall.yaw}
        back.position.x=target.x;back.position.y=target.y;
    }
    return {scene,update};
}

export function astronaut(scene){
    const root=new T.Group();scene.add(root);
    const white=lit(0xbac6cf,.26,.51),gray=lit(0x72818e,.38,.56),rubber=lit(0x263342,.22,.7),
      stripe=lit(0xee6929,.36,.44),visor=lit(0x472b0c,.92,.14),gold=lit(0xf1a43f,.82,.24),lamp=lit(0x45dbeb);
    lamp.emissive.set(0x31defd);lamp.emissiveIntensity=1.9;
    const materials=[white,gray,rubber,stripe,visor,gold,lamp];
    const oval=(p,m,x,y,z,l,w,h)=>mesh(p,sphere,m,vec(x,y,z),vec(l,w,h));
    function box(p,m,x,y,z,l,w,h,r=.025){return mesh(p,new RoundedBoxGeometry(l,w,h,2,r),m,vec(x,y,z))}
    function pivot(x,y,z){const gr=new T.Group();gr.position.set(x,y,z);root.add(gr);return gr}
    box(root,white,0,0,1.178,.345,.47,.55,.1);
    box(root,rubber,0,0,.933,.35,.46,.135,.034);
    box(root,gray,.19,0,1.16,.082,.325,.23,.035);
    box(root,rubber,.231,0,1.18,.026,.265,.105,.01);
    box(root,lamp,.249,-.038,1.18,.012,.142,.019,.004);
    box(root,stripe,.18,0,1.344,.018,.276,.033,.01);
    box(root,gray,-.233,0,1.26,.228,.437,.602,.07);
    box(root,white,-.316,0,1.255,.114,.383,.542,.03);
    box(root,stripe,-.376,0,1.32,.016,.37,.052,.01);
    box(root,rubber,-.386,0,1.16,.026,.25,.132,.01);
    for(let j=0;j<4;j++)box(root,gray,-.401,0,1.12+j*.027,.013,.223,.009,.003);
    oval(root,rubber,0,0,1.43,.43,.44,.16);oval(root,gray,0,0,1.471,.414,.44,.105);
    oval(root,white,.012,0,1.61,.423,.418,.38);
    oval(root,rubber,.09,0,1.61,.336,.412,.309);
    oval(root,gold,.102,0,1.607,.347,.394,.278);
    oval(root,visor,.12,0,1.607,.326,.389,.266);
    const limbs=[];
    for(let sign of [-1,1]){
        box(root,gray,0,.195*sign,1.59,.139,.061,.187,.026);
        box(root,lamp,.084,.195*sign,1.626,.028,.043,.045,.007);
        let arm=pivot(0,sign*.28,1.341),leg=pivot(0,sign*.122,.887);
        arm.rotation.x=sign*.09;leg.rotation.x=sign*.043;
        oval(arm,white,0,0,-.097,.19,.201,.396);
        box(arm,stripe,0,0,-.124,.204,.215,.057,.026);
        oval(arm,rubber,0,0,-.305,.164,.16,.183);
        oval(arm,white,.038,0,-.449,.17,.163,.299).rotation.y=-.22;
        box(arm,rubber,.065,0,-.564,.163,.158,.063);
        oval(arm,gray,.086,0,-.645,.161,.148,.184);
        oval(leg,white,0,0,-.187,.255,.223,.515);
        box(leg,gray,.03,0,-.253,.247,.209,.128,.04);
        oval(leg,rubber,0,0,-.439,.213,.203,.211);
        box(leg,white,.093,0,-.435,.113,.187,.165,.046);
        oval(leg,white,0,0,-.618,.223,.216,.378);
        box(leg,stripe,0,0,-.66,.227,.223,.047,.02);
        box(leg,rubber,.039,0,-.801,.331,.221,.158,.04);
        box(leg,gray,.052,0,-.855,.353,.231,.063,.016);
        limbs.push({sign,arm,leg});
    }
    root.traverse(o=>{if(o.isMesh)o.castShadow=true});
    const shade=shadow(scene,.9);
    function update(sim){
        const p=sim.hero,air=!!p.launch,step=sin(p.walk)*unit(p.speed/4);
        root.visible=shade.visible=p.visible;
        root.position.copy(p.pos).z+=.025*abs(step);
        root.rotation.set(0,air?-.27:0,p.yaw,'ZYX');
        shade.position.set(p.pos.x,p.pos.y,floor(p.pos.x,sim.terrain)+.009);
        for(let {sign,arm,leg} of limbs){
            leg.rotation.y=sign*step*.47+(air?-.3:0);
            arm.rotation.y=-.13-sign*step*.52+(air?-1:0);
        }
        const whiteFlash=unit(1-(sim.t-p.lastHit)/.1)*(p.kind==='Laser'?.055:1);
        for(const m of materials)if(m!==lamp)m.emissive.setRGB(whiteFlash*2,whiteFlash*2,whiteFlash*2);
    }
    return {root,update};
}

export async function loadRig(id,scene){
    const data=document.getElementById('binary'+id);
    let raw=atob(data.textContent),bytes=new Uint8Array(raw.length);
    for(let i=0;i<raw.length;i++)bytes[i]=raw.charCodeAt(i);
    raw=null;data.remove();
    const gltf=await new GLTFLoader().parseAsync(bytes.buffer,'');
    const root=new T.Group(),model=gltf.scene;
    model.rotation.x=PI/2;root.add(model);scene.add(root);
    const bones={},meshes=[],maps=new Set();
    let triangles=0;
    model.traverse(o=>{
        if(o.isBone)bones[o.name]=o;
        if(o.isSkinnedMesh){
            o.frustumCulled=false;o.castShadow=true;o.receiveShadow=false;
            triangles+=(o.geometry.index||o.geometry.attributes.position).count/3;
            meshes.push(o);
            for(const k of ['map','emissiveMap','normalMap','metalnessMap','roughnessMap']){
                const map=o.material[k];
                if(map){maps.add(map);map.anisotropy=4}
            }
        }
    });
    const meta=cfg.manifest.models[cfg.tiers[id]];
    for(const [name,parent] of Object.entries(meta.parents)){
        if(!bones[name]||(parent&&bones[name].parent!==bones[parent]))throw Error('骨骼层级不匹配 '+name);
    }
    const shadows=[shadow(scene,[1.35,1.8,2.36][id]),...legs.map(()=>shadow(scene,[.2,.25,.43][id]))];
    const info={triangles,meshes:meshes.length,bones:Object.keys(bones).length,textures:[...maps].map(m=>[m.image.width,m.image.height]),rendered:false};
    meshes[0].onAfterRender=()=>info.rendered=true;
    const wpos=name=>bones[name].getWorldPosition(vec());
    const head=meshes.find(m=>m.name==='Hammer_head');
    if(head)head.material=head.material.clone();
    const reset=Object.fromEntries(Object.entries(bones).map(([n,o])=>[n,o.position.clone()]));
    function update(b,sim){
        root.visible=!!b;
        for(const s of shadows)s.visible=!!b;
        if(!b)return;
        root.position.copy(b.pos);root.rotation.z=b.yaw;root.scale.setScalar(b.scale);
        for(const [name,o] of Object.entries(bones))if(name!=='J_Root'){o.position.copy(reset[name]);o.quaternion.identity()}
        const B=bones,ch=B.J_Chassis,inv=b.tilt.clone().invert();
        ch.quaternion.copy(b.tilt);ch.position.z+=b.height/b.scale;
        const core=B.J_HoverCore;core.position.applyQuaternion(inv);core.quaternion.copy(inv);
        if(B.J_HeadHalo)B.J_HeadHalo.rotation.z=-sim.t*PI*.5;
        if(B.J_BellyDrill)B.J_BellyDrill.rotation.z=sim.t*PI*2;
        for(const [i,f] of b.feet.entries()){
            const upper=new T.Quaternion().setFromUnitVectors(f.knee.clone().sub(f.hip).normalize(),f.k.clone().sub(f.h).normalize());
            const lower=new T.Quaternion().setFromUnitVectors(f.end.clone().sub(f.knee).normalize(),f.e.clone().sub(f.k).normalize());
            B[f.n+'Hip'].quaternion.copy(inv).multiply(upper);
            B[f.n+'Knee'].quaternion.copy(upper).invert().multiply(lower);
            if(B[f.n+'Ankle']){
                B[f.n+'Ankle'].quaternion.copy(lower).invert();
                B[f.n+'Tip'].position.copy(f.end).sub(b.joints[f.n+'Lower']).add(f.tip.clone().sub(f.end).applyQuaternion(lower.clone().invert()));
            }
            const s=shadows[i+1],c=f.contact;s.position.set(c.x,c.y,floor(c.x,sim.terrain)+.008);s.visible=!f.lifted;
        }
        shadows[0].position.copy(b.pos).z+=.009;
        const aim=worldToLocal(b,sim.hero.pos.clone().addScaledVector(Z,.88));
        const pivot=b.joints.J_Chassis;
        if(b.visibleTarget&&sim.hero.visible&&sim.opts.mode!=='Idle'){
            for(const n of ['J_Weapon_FrontGun','J_FixedLaser','J_CrystalCannon'])if(B[n]&&(id!==2||b.action==='Ranged')){
                const start=b.joints[n].clone().sub(pivot).applyQuaternion(b.tilt).add(pivot);
                start.z+=b.height/b.scale;
                const delta=aim.clone().sub(start);
                const pitch=clamp(atan2(delta.z,xy(delta).length()),-65*rad,65*rad);
                B[n].quaternion.copy(inv).multiply(new T.Quaternion().setFromAxisAngle(Z,angle(delta))).multiply(new T.Quaternion().setFromAxisAngle(Y,-pitch));
            }
        }
        if(B.J_RingCarriage)B.J_RingCarriage.rotation.z=b.sweep*rad;
        if(id===2)B.J_RingRail.rotation.z=b.sweep*rad;
        if(B.J_Pitch){
            for(const n of ['J_Outer_slide','J_Inner_slide','J_Axle'])B[n].position.y+=b.slide/3;
            B.J_Pitch.rotation.y=b.flip*rad;
            if(b.visibleTarget&&b.action==='Ranged'&&!b.blade&&!['Idle','Gait'].includes(sim.opts.mode)){
                const delta=aim.sub(pivot).addScaledVector(Z,-b.height/b.scale).applyQuaternion(inv).add(pivot)
                    .applyAxisAngle(Z,-b.sweep*rad).sub(b.joints.J_Pitch);
                B.J_Pitch.rotation.y=-clamp(atan2(delta.z,xy(delta).length()),-35*rad,35*rad);
            }
            if(B.J_HammerHead)for(const n of ['J_HammerSleeve1','J_HammerSleeve2','J_HammerHead'])B[n].position.x-=b.extension/3;
        }
        if(head)head.material.emissiveIntensity=b.hammer?2.5+1.3*sin(sim.t*9):1;
        root.updateMatrixWorld(true);
    }
    return {root,bones,info,update,wpos};
}

// Reusable dynamic buffers. Telemetry and geometry are both sampled from the same frame.
export function effects(scene,camera){
    function buffer(lines,xray,add){
        const geometry=new T.BufferGeometry(),pos=new T.BufferAttribute(new Float32Array(3*48000),3),
          col=new T.BufferAttribute(new Float32Array(4*48000),4);
        geometry.setAttribute('position',pos);geometry.setAttribute('color',col);
        const options={vertexColors:true,transparent:true,depthTest:!xray,depthWrite:false,toneMapped:false,
            blending:add?T.AdditiveBlending:T.NormalBlending};
        const obj=lines?new T.LineSegments(geometry,new T.LineBasicMaterial(options)):
            new T.Mesh(geometry,new T.MeshBasicMaterial({...options,side:T.DoubleSide,forceSinglePass:true}));
        obj.frustumCulled=false;obj.renderOrder=xray?10:5;scene.add(obj);
        let n=0;
        return {add(p,c,a){pos.setXYZ(n,p.x,p.y,p.z);col.setXYZW(n++,c.r,c.g,c.b,a)},
          flush(){geometry.setDrawRange(0,n);for(const b of [pos,col]){b.clearUpdateRanges();if(n)b.addUpdateRange(0,n*b.itemSize);b.needsUpdate=true}n=0}}
    }
    const lines=buffer(true,true,false),solid=buffer(false,false,false),guide=buffer(false,true,false);
    const rgb=s=>new T.Color(s),white=rgb('#fffcf1'),mint=rgb('#65fff1'),orange=rgb('#ffac59'),pink=rgb('#ff5469'),blue=rgb('#8bbdff');
    const line=(p,q,c,a=1)=>{lines.add(p,c,a);lines.add(q,c,a)};
    function tri(batch,p,q,r,c,a){batch.add(p,c,a);batch.add(q,c,a);batch.add(r,c,a)}
    function quad(batch,p,q,r,s,c,a){tri(batch,p,q,r,c,a);tri(batch,p,r,s,c,a)}
    function beam(p,q,c,width,opacity){
        const across=q.clone().sub(p).cross(camera.position.clone().sub(p)).normalize();
        for(const [size,k,color] of [[4,.085,c],[2,.22,c],[1,.96,c],[.2,.8,white]]){
            const dx=across.clone().multiplyScalar(width*size);
            quad(solid,p.clone().sub(dx),q.clone().sub(dx),q.clone().add(dx),p.clone().add(dx),color,opacity*k);
        }
    }
    function sparks(start,t,size,color){
        if(t<0||t>.25)return;
        for(let i=0;i<11;i++){
            const v=dir(i*2.4).multiplyScalar((1+.5*sin(i*4))*size);v.z=(1+.75*cos(1.43*i))*size;
            const p=start.clone().addScaledVector(v,t);p.z-=t*t*3;
            beam(p,p.clone().addScaledVector(v,.028),color,.005*size,1-t*4);
        }
    }
    function paint(sim,rigs,debug){
        function arc(center,r,c,opts={}){
            const {a=0,span=2*PI,fill=0,alpha=.7,glow=0,air=false,dash=false}=opts;
            const count=max(12,Math.ceil(r*abs(span)*6),Math.ceil(abs(span)*16));
            let prev,inner;
            for(let i=0;i<=count;i++){
                const d=dir(a+span*(i/count)),p=center.clone().addScaledVector(d,r);
                if(!air)p.z=floor(p.x,sim.terrain)+.025;
                const inside=p.clone().addScaledVector(d,-glow);
                if(prev&&(!dash||i%4<2)){
                    if(glow)quad(solid,prev,p,inside,inner,c,alpha);
                    else line(prev,p,c,alpha);
                    if(fill)tri(guide,center,prev,p,c,fill);
                }
                prev=p;inner=inside;
            }
        }
        const p=sim.hero,aim=p.pos.clone().addScaledVector(Z,.94);
        if(p.dest)arc(p.dest,.18,mint,{glow:.03});
        for(const b of sim.bots){
            const rig=rigs[b.id],c=rgb(colors[b.id]),o=b.pos.clone().addScaledVector(Z,.025);
            const ph=phase(b,sim.t),a=b.action,age=ph.age,active=ph.key==='strike',warning=ph.key==='warn';
            const blade=a==='Sweep'||a==='Reverse';
            if(!sim.terrain&&sim.opts.mode==='Idle'){
                const radius=[.74,.93,1.27][b.id];
                arc(o,radius,c,{alpha:.38,glow:.008});
                for(let j=0;j<4;j++)arc(o,radius+.026,c,{a:j*PI/2-.12,span:.24,alpha:.9,glow:.018});
            }
            const muzzle=(name,l=.25)=>{
                const bone=rig.bones[name];
                return bone.localToWorld(vec(l,0,0));
            };
            if(b.laser)beam(muzzle(b.id===1?'J_FixedLaser':'J_CrystalCannon',.21),aim,c,.008,.74);
            if(b.tracer){
                const q=b.fireEnd,alpha=1-(sim.t-b.shot)/.085;
                const start=b.id===0?muzzle('J_Weapon_FrontGun',.38):muzzle('J_Pitch',.51);
                beam(start,q,c,b.id===2?.031:.014,alpha);
                if(b.id===2)beam(start.clone().addScaledVector(side(dir(b.yaw)),-.16),q,c,.024,alpha);
                sparks(q,sim.t-b.shot,1,c);
            }
            const hammer=a==='HammerSwing';
            if(b.hammer||a==='DrawHammer'){
                const head=rig.bones.J_HammerHead;
                const crack=(y,z)=>head.localToWorld(vec(-.16,y*.01,z*.01));
                const pulse=.65+.32*sin(sim.t*9);
                for(const face of [-1,1]){
                    const pts=[crack(-3,face*8),crack(1,face*4),crack(-1,face*3),crack(2,0)];
                    for(let i=1;i<pts.length;i++)beam(pts[i-1],pts[i],pink,.009,pulse);
                }
            }
            if((blade||hammer)&&(active||ph.key==='recover'&&ph.u<.32)){
                const progress=active?ph.u:1,sense=a==='Reverse'?-1:1;
                const degrees=hammer?P.HammerDegrees:P.SweepDegrees;
                const start=b.yaw+(progress-.5)*degrees*rad*sense;
                const span=-sense*min(progress,.55)*degrees*rad;
                const radius=(hammer?P.HammerSwingRange:P.SweepRange)*.01;
                const opacity=active?1:1-ph.u/.32;
                // Measured distal edge in the actual animated bone frame, never a ray from the core.
                const tip=hammer?rig.bones.J_HammerHead.localToWorld(vec(-.155,0,0)):
                    rig.bones.J_Pitch.localToWorld(vec(-.482,-.07,0));
                const center=b.pos.clone().setZ(tip.z);
                const outer=center.clone().addScaledVector(dir(start),radius);
                b.trail={tip:tip.toArray(),outer:outer.toArray(),radius};
                const heat=hammer?rgb('#ff3019'):orange;
                let prev,inside,root;
                for(let i=0;i<=36;i++){
                    const t=i/36,d=dir(start+span*t),fade=opacity*(1-t);
                    const edge=center.clone().addScaledVector(d,radius-(hammer?.37:.16)*t*t);
                    const inner=edge.clone().addScaledVector(d,-(hammer?.4:.18)*(1-t));
                    const base=rot(tip.clone().sub(center),span*t).add(center).lerp(inner,t);
                    if(prev){
                        quad(solid,prev,edge,inner,inside,heat,fade*.67);
                        quad(solid,inside,inner,base,root,c,fade*.22);
                        beam(prev,edge,heat,hammer?.026:.012,fade);
                        beam(root,base,c,hammer?.014:.006,fade*.63);
                    }
                    prev=edge;inside=inner;root=base;
                }
                if(hammer)sparks(tip,(age-P.moves.HammerSwing[0])%.19,1.4,heat);
                if(b.struck)sparks(aim,sim.t-p.lastHit,1.25,c);
            }else b.trail=null;
            if(a==='Slam'){
                if(warning)arc(b.impact,P.ShockRadius*.01,c,{alpha:.5,glow:.035,dash:true});
                const elapsed=age-P.moves.Slam[0]-.3*P.moves.Slam[1];
                if(elapsed>=0&&elapsed<.5){
                    const fade=unit(1-(elapsed-.17)/.33);
                    for(const [k,w,alpha] of [[1,.085,1],[.97,.34,.24],[.86,.038,.78]])
                        arc(b.impact,max(.04,b.shock*k),c,{alpha:alpha*fade,glow:min(w,b.shock)});
                    sparks(b.impact,elapsed,5,c);
                }
                if(ph.key==='weak'){
                    const core=rig.wpos('J_HoverCore');
                    arc(core,.59+.04*sin(age*21),orange,{glow:.022,air:true});
                }
            }
            if((a==='Kick'||a==='Poke')&&active){
                const foot=b.feet[b.leg];beam(localToWorld(b,foot.k),foot.contact,c,.026,1-ph.u);
                sparks(foot.contact,age-P.moves[a][0],1,c);
                if(b.struck)sparks(aim,sim.t-p.lastHit,1.4,c);
            }
            if(b.id===0)for(const f of b.feet)sparks(f.contact,sim.t-f.touch,.62,c);
            if(debug.has('bones')){
                for(const [key,parent] of Object.entries(b.meta.parents))if(parent){
                    const pt=rig.wpos(key);
                    line(pt,rig.wpos(parent),mint,.98);
                    for(const axis of [X,Y,Z])line(pt.clone().addScaledVector(axis,-.024),pt.clone().addScaledVector(axis,.024),white);
                }
            }
            if(debug.has('ik'))for(const f of b.feet){
                const foot=f.goal;
                line(foot.clone().addScaledVector(Z,1.48),foot,f.lifted?orange:blue);
                line(f.contact,foot,white,.68);
                arc(foot,.074,f.lifted?orange:mint,{alpha:1,air:true});
            }
            if(debug.has('support')){
                const pts=b.feet.filter(f=>!f.lifted).map(f=>f.contact.clone().addScaledVector(Z,.025));
                pts.sort((a,d)=>angle(a.clone().sub(o))-angle(d.clone().sub(o)));
                pts.forEach((p,i)=>{
                    line(p,pts[(i+1)%pts.length],mint);
                    arc(p,.064,mint,{fill:.4,air:true});
                    if(i>0&&i<pts.length-1)tri(guide,pts[0],p,pts[i+1],mint,.2);
                });
            }
            if(debug.has('ranges')){
                const ranges=[[P.RetreatStart,P.RetreatEnd],[P.SweepRange,P.StowRange],[P.KickRange,P.HammerSwingRange,P.SlamRange,P.DrawHammerRange,P.StowHammerRange]][b.id];
                ranges.forEach((r,i)=>arc(o,r*.01,i?mint:orange,{dash:i,alpha:.84}));
            }
            if(debug.has('hit')){
                if(hammer){
                    const half=P.HammerDegrees*rad/2;
                    for(const radius of [P.HammerSwingMin,P.HammerSwingRange])
                        arc(o,radius*.01,c,{a:b.lock-half,span:half*2,alpha:1});
                    for(const sign of [-1,1]){
                        const d=dir(b.lock+sign*half);
                        line(o.clone().addScaledVector(d,P.HammerSwingMin*.01),o.clone().addScaledVector(d,P.HammerSwingRange*.01),c);
                    }
                }else if(b.id===2&&a!=='Kick'&&b.distance>=P.KickRange*.01){
                    const center=a==='Slam'?b.impact:localToWorld(b,rot(vec(.1204,.466),-43*rad));
                    arc(center,P.ShockRadius*.01,pink,{fill:active?.19:.07});
                }else{
                    const half=b.id===1?P.SweepDegrees/2:32,range=[P.PokeRange,P.SweepRange,P.KickRange+70][b.id]*.01;
                    const az=a==='Ranged'?b.yaw:b.lock;
                    arc(o,range,c,{a:az-half*rad,span:2*half*rad,fill:active?.24:.12,alpha:1});
                    for(const sign of [-1,1])line(o,o.clone().addScaledVector(dir(az+half*rad*sign),range),c);
                }
            }
        }
        for(const b of [lines,solid,guide])b.flush();
    }
    return paint;
}
