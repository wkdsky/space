// Run through the builder's --test switch, or pass the standalone HTML file.
const {chromium}=require('playwright-core');
const {existsSync}=require('node:fs');
const {pathToFileURL}=require('node:url');
const assert=require('node:assert/strict');

// Compare the rigid GLB triangle meshes in their actual animated world matrices.
// The slide, axle bearing and nested sleeves are intentional mechanical fits.
// Compare the rigid GLB triangle meshes in their actual animated world matrices.
// The slide, axle bearing and nested sleeves are intentional mechanical fits.
async function verifyHammer(page) {
    const T=require('three'),{MeshBVH}=require('three-mesh-bvh');
    const {parts,samples}=await page.evaluate(()=>{
        const rig=robotLab.rig(2),parts=[],joints=new Map(),samples=[];
        rig.root.traverse(o=>{
            if(!o.isSkinnedMesh)return;
            const a=o.geometry.attributes,s=o.skeleton,j=a.skinIndex.getX(0),bone=s.bones[j];
            const bind=s.boneInverses[j].clone().multiply(o.bindMatrix);
            const vertices=a.position.clone().applyMatrix4(bind);
            parts.push({name:o.name,bone:bone.name,v:Array.from(vertices.array),i:o.geometry.index?Array.from(o.geometry.index.array):null});
            joints.set(bone.name,bone);
        });
        for(const terrain of [1,-1,0])for(const mode of ['DrawHammer','HammerSwing','Slam','StowHammer','Kick','Gait']){
            const sim=robotLab.trial({focus:2,terrain,mode,compare:false,wall:false,belly:false,distance:3});
            for(let i=0;i<=Math.round((sim.duration-.4)*120);i++){
                rig.update(sim.focus,sim);
                samples.push({mode,terrain,i,bones:Object.fromEntries([...joints].map(([k,v])=>[k,v.matrixWorld.toArray()]))});
                sim.step();
            }
        }
        return {parts,samples};
    });
    for(const part of parts){
        const g=new T.BufferGeometry();
        g.setAttribute('position',new T.Float32BufferAttribute(part.v,3));
        if(part.i)g.setIndex(part.i);
        part.tree=new MeshBVH(g);g.boundsTree=part.tree;
        part.matrix=new T.Matrix4();
    }
    const moving=p=>/^J_(Pitch|Hammer|Outer|Inner|Axle|CrystalCannon|RingRail)/.test(p.bone);
    const pairs=[];
    for(const a of parts.filter(moving))for(const b of parts){
        if(a.bone==='J_RingRail'||a.bone==='J_CrystalCannon'){
            if(!b.bone.startsWith('J_Leg_'))continue;
        }else if(moving(b)&&b.bone!=='J_CrystalCannon'&&b.bone!=='J_RingRail')continue;
        if(/^(J_Outer_slide|J_Inner_slide|J_Axle)$/.test(a.bone)&&b.bone==='J_RingRail')continue;
        pairs.push([a,b]);
    }
    assert.ok(pairs.length>200,'missing articulated part pairs');
    const hits=new Map(),transform=new T.Matrix4();
    let minimum=Infinity;
    for(const {mode,terrain,i,bones} of samples){
        for(const p of parts)p.matrix.fromArray(bones[p.bone]);
        for(const [a,b] of pairs){
            transform.copy(a.matrix).invert().multiply(b.matrix);
            if(a.tree.intersectsGeometry(b.tree.geometry,transform)){
                const id=mode+' '+terrain+' '+a.name+' / '+b.name;
                if(!hits.has(id))hits.set(id,i);
            }
        }
        if(mode==='HammerSwing')for(const p of parts)if(moving(p)||p.bone==='J_BellyDrill'){
            const e=p.matrix.elements;
            for(let k=0;k<p.v.length;k+=3){
                const x=e[0]*p.v[k]+e[4]*p.v[k+1]+e[8]*p.v[k+2]+e[12];
                const z=e[2]*p.v[k]+e[6]*p.v[k+1]+e[10]*p.v[k+2]+e[14];
                const floor=terrain*.21*Math.min(8,Math.max(-8,Math.floor((x+.125)/.25)));
                minimum=Math.min(minimum,z-floor);
            }
        }
    }
    console.log('Hammer GLB',samples.length,'frames',pairs.length,'pairs, sweep min clearance (m)',minimum,[...hits]);
    assert.ok(minimum>.02,'swing ground penetration');
    assert.equal(hits.size,0,'weapon intersects chassis, legs or other equipment');
}
async function captures(page,file){
    const path=require('node:path'),dir=path.join(path.dirname(file),'AcceptanceCheck');
    require('node:fs').mkdirSync(dir,{recursive:true});
    for(const [id,mode,t,name,ground=0] of [[0,'Gait',3.66,'Light_Stop'],[1,'Gait',3.66,'Medium_Stop'],[2,'Gait',3.66,'Heavy_Stop'],
        [0,'Gait',.244,'Light_Climb',1],[1,'Gait',1.35,'Medium_Climb',1],[2,'Gait',2.06,'Heavy_Climb',1],[2,'Gait',2.04,'Heavy_Descend',-1],[2,'Gait',.78,'Heavy_Run'],
        [1,'Sweep',.575,'Blade'],[1,'Reverse',.17,'Blade_Reverse'],[2,'DrawHammer',.81,'Hammer_Hold'],[2,'Slam',.865,'Hammer_Raise'],[2,'Slam',1.06,'Hammer_Impact'],
        [2,'HammerSwing',.54,'Swing_Windup'],[2,'HammerSwing',.675,'Swing_Contact'],[2,'HammerSwing',.79,'Swing_Follow']]){
        await page.evaluate(([id,mode,t,ground])=>{
            for(const key of ['model'+id,'ground'+ground,'clip'+mode])document.getElementById(key).click();
            robotLab.seek(t);
        },[id,mode,t,ground]);
        await page.waitForTimeout(210);await page.screenshot({path:path.join(dir,name+'.png')});
    }
}
async function check(page,file) {
    const problems=[],requests=[];
    page.on('pageerror',e=>problems.push(e.stack));
    page.on('console',m=>{if(m.type()==='error')problems.push(m.text().slice(0,300))});
    page.on('request',r=>{if(!/^(file:|data:|blob:)/.test(r.url()))requests.push(r.url().slice(0,160))});
    await page.goto(pathToFileURL(file).href,{waitUntil:'domcontentloaded',timeout:100000});
    await page.waitForFunction(()=>window.robotLab||document.getElementById('loading').textContent.includes('失败'),null,{timeout:90000});
    assert.deepEqual(problems,[]);
    const render=await page.evaluate(()=>{
        const $=id=>document.getElementById(id),click=id=>$(id).click(),lab=window.robotLab;
        function ok(value,why){if(!value)throw Error(why)}
        function near(a,b,e=.0001){ok(Math.abs(a-b)<=e,a+' should equal '+b)}
        const bot=s=>s.bots.find(b=>b.id===s.focus);
        function frame(t,action,phase){
            const s=lab.seek(t),b=bot(s);
            if(action)ok(b.action===action,t+'s '+b.action+' expected '+action);
            if(phase)ok(b.stage===phase,t+'s '+b.stage+' expected '+phase);
            for(const u of s.bots){
                ok(u.valid&&u.feet.length===4&&u.support>=2,'invalid pose '+u.id);
                for(const f of u.feet)near(f.error,0,.00002);
                if(u.id===2){ok(u.clear>0&&u.support>=3,'heavy clearance/support');near(u.clear,u.drill,.02)}
            }
            near(parseFloat($('bias').textContent),b.bias,.0051);
            const avg=i=>b.feet.reduce((v,f)=>v+f.p[i],0)/4;
            near(Math.hypot(avg(0)-b.core[0],avg(1)-b.core[1])*100,b.bias,.003);
            ok($('stance').textContent.length>0,'stance missing');
            near(parseFloat($('pitch').textContent),b.pitch,.051);
            near(parseFloat($('roll').textContent),b.roll,.051);
            near(parseFloat($('support').textContent),b.support);
            if(b.id===2)near(parseFloat($('clear').textContent),b.clear,.51);
            if(b.id)near(parseFloat($('flip').textContent),b.flip,.051);
            if(b.id)near(parseFloat($('rail').textContent),b.sweep,.051);
            if(s.mode!=='Gait'&&!(s.compare&&s.mode==='Idle'))near(parseFloat($('distance').textContent),b.distance,.006);
            return s;
        }
        window.qa={$,lab,click,ok,near,frame,bot};
        const ids=[...document.querySelectorAll('[id]')].map(e=>e.id);
        ok(ids.length===new Set(ids).size,'duplicate DOM id');
        const pixels=[];
        for(let i=0;i<4;i++){
            click('model'+i);click('clipIdle');const s=frame(.1);
            const canvas=document.querySelector('canvas'),gl=canvas.getContext('webgl2');
            const w=gl.drawingBufferWidth,h=gl.drawingBufferHeight,buf=new Uint8Array(w*h*4),colors=new Set();
            gl.readPixels(0,0,w,h,gl.RGBA,gl.UNSIGNED_BYTE,buf);
            for(let n=0;n<buf.length;n+=44)colors.add(buf[n]*65536+buf[n+1]*256+buf[n+2]);
            ok(gl.getError()===gl.NO_ERROR&&colors.size>700,'blank WebGL frame '+i);
            pixels.push(colors.size);
            for(let b of s.bots){
                let m=s.models[b.id];
                near(m.bones,[26,31,43][b.id]);
                ok(m.meshes>0&&m.rendered&&s.rendered>=m.triangles,'missing skinned draw');
                ok(m.textures.filter(d=>d[0]===2048&&d[1]===2048).length>=4,'PBR maps');
            }
            near(s.bots.length,i===3?3:1);
        }
        for(let i=0;i<3;i++){click('focus'+i);near(lab.state().focus,i)}
        return {pixels,models:lab.state().models.map(m=>[m.triangles,m.meshes,m.bones,m.textures.length])};
    });
    console.log('WebGL',JSON.stringify(render));

    // Scan every simulation sample. In addition, draw representative frames for
    // each tier on each ground and compare GLB world matrices to the solver.
    const walks=await page.evaluate(()=>{
        const {lab,near,ok,click,frame}=qa,out=[];
        for(let i=0;i<3;i++)for(let ground of [0,1,-1]){
            click('model'+i);click('ground'+ground);click('clipGait');
            const sim=lab.trial(),b=sim.focus;
            let maxBias=0,maxPitch=0,maxRoll=0,lift=0,speed=0,err=0,clear=Infinity,steps=0;
            const phases=new Set();
            const frames=Math.round(sim.duration*120);
            for(let n=0;n<frames;n++){
                sim.step();
                ok(b.support>=(i===2?3:2),'support lost during stop');
                if(b.speed>.03){
                    near(b.support,i===2?3:2);
                    phases.add(b.feet.map(f=>+f.lifted).join(''));
                    maxBias=Math.max(maxBias,b.bias);
                }
                for(const [leg,f] of b.feet.entries()){
                    ok((f.contact.x-b.pos.x)*(leg<2?1:-1)>.2*b.rest.x&&
                        (f.contact.y-b.pos.y)*(leg%2?1:-1)>.2*b.rest.y,'crossed legs '+[i,ground,n]);
                }
                maxPitch=Math.max(maxPitch,Math.abs(b.pitch));maxRoll=Math.max(maxRoll,Math.abs(b.roll));
                speed=Math.max(speed,b.speed);lift=Math.max(lift,b.height);steps=Math.max(steps,b.lead);
                if(i===2)clear=Math.min(clear,b.clear);
                for(let f of b.feet){
                    near(f.h.distanceTo(f.k),f.L1);near(f.e.distanceTo(f.k),f.L2);
                    let z=f.contact.z-lab.floor(f.contact.x,ground);
                    ok(z>=-.00002,'toe penetration '+[i,ground,n,z]);
                    if(!f.lifted)err=Math.max(err,Math.abs(z));
                }
            }
            near(err,0,.00002);
            ok(maxBias<1.5,'running bias '+maxBias);
            near(b.bias,0);near(b.support,4);
            if(!ground){near(b.pitch,0);near(b.roll,0)}
            for(const [leg,f] of b.feet.entries()){
                near(f.contact.x-b.pos.x,b.rest.x*(leg<2?1:-1));
                near(f.contact.y-b.pos.y,b.rest.y*(leg%2?1:-1));
            }
            frame(sim.duration-.12);
            if(!ground)for(const speed of [.4,b.g.Speed[0]/100,b.g.Speed[1]/100]){
                const trial=lab.trial({speed}),u=trial.focus;
                for(let j=0;j<163;j++){
                    trial.step();
                    ok(u.bias<1.5,'variable speed drift');
                    const span=i===2?.25:.5,half=(1-span)/u.hz*.5;
                    for(const f of u.feet){
                        if(f.swing>=0){
                            near(f.goal.x-u.pos.x-(u.feet.indexOf(f)<2?1:-1)*u.rest.x,
                                ((1-f.swing)*span/u.hz+half)*u.speed);
                        }
                    }
                }
                trial.duration=trial.t+.55;
                const order=new Set();
                for(let j=0;j<48;j++){
                    trial.step();
                    ok(u.support>=(i===2?3:2),'stop changed support');
                    if(u.support<4)order.add(u.feet.map(f=>+f.lifted).join(''));
                }
                near(u.bias,0);near(u.support,4);near(u.pitch,0);near(u.roll,0);
                ok(order.size>=1&&order.size<=(i===2?4:2),'settle order');
            }
            ok(maxPitch<=[25,10,5][i]+1e-5&&maxRoll<=4&&clear>0,'pitch/roll or drill '+i);
            ok(phases.size===(i===2?4:2)&&(i===2||phases.has('1001')&&phases.has('0110')),'gait phases');
            if(!ground)near(speed,[6.3,3.9,2.05][i]);
            else {
                ok(maxPitch>[25,10,5][i]-.05&&b.pos.x>2,'stair traversal '+i+' '+ground+' '+b.pos.x);
                if(i===2&&ground===1){ok(lift>0&&lift<=.35,'height must respect rigid reach');near(steps,3)}
            }
            for(let t of [.12,.41,.79])near(frame(t*sim.duration).terrain,ground);
            out.push({i,ground,frames,maxBiasCm:+maxBias.toFixed(3),pitch:+maxPitch.toFixed(3),roll:+maxRoll.toFixed(3),clear:i===2?+clear.toFixed(2):null});
        }
        click('model3');
        for(const t of [1,-1,0]){click('ground'+t);click('clipGait');near(frame(.4).bots.length,3)}
        return out;
    });
    console.log('Gaits',JSON.stringify(walks));

    const combat=await page.evaluate(()=>{
        const {$,lab,near,ok,click,frame,bot}=qa,out={};
        function hit(s,kind){ok(s.trace.some(e=>e[2]==='Hit_'+kind),'miss '+kind);return s}
        const at=(focus,distance,wall=false,belly=false)=>lab.trial({mode:'Free',focus,distance,wall,belly,compare:false,terrain:0});
        ok(!at(0,6).focus.retreat&&at(0,5.99).focus.retreat,'6 m retreat boundary');
        ok(at(0,2.2,true).focus.action==='Ranged'&&at(0,2.19,true).focus.action==='Poke','wall gate');
        ok(at(1,2.25).focus.action==='Ranged'&&at(1,2.24).focus.action==='Sweep','blade threshold');
        const boundary=at(1,1.95);boundary.seek(1.25);ok(boundary.focus.action==='Ranged','exclusive combo');
        ok(at(2,6).focus.action==='DrawHammer'&&at(2,6.01).focus.action==='Ranged','hammer threshold');
        for(const [d,a] of [[2.49,'Kick'],[2.5,'HammerSwing'],[4,'Slam'],[5.5,'Slam'],[5.51,'HammerIdle']]){
            const s=at(2,d);s.seek(.575);ok(s.focus.action===a&&s.focus.hammer&&!s.focus.laser,'hammer '+d);
        }
        const blind=at(2,2.8,false,true);blind.seek(.58);ok(blind.focus.action==='Kick','blind spot');
        const slam=at(2,4);slam.seek(1.725);near(slam.focus.shock,5.5);
        const rear=at(2,4);rear.seek(.61);rear.command({dest:[-1.6,0,0]});rear.seek(2.82);
        ok(rear.focus.action==='Kick'&&rear.focus.leg>=2,'kick behind hammer');
        const lateral=at(2,4);lateral.seek(.42);lateral.command({dest:[4,3,0]});lateral.seek(.58);
        ok(lateral.focus.action==='HammerSwing','strafe preference');
        const chase=at(2,5.9);chase.seek(.3);chase.command({dest:[12,0,0]});chase.seek(.9);
        ok(chase.focus.speed>0&&chase.focus.hammer&&!chase.focus.shotCount&&!chase.focus.laser,'pursue with hammer');
        chase.seek(1.2);ok(chase.focus.action==='StowHammer'&&chase.focus.distance>8.5,'8.5 m hysteresis');
        chase.seek(1.8);ok(!chase.focus.hammer&&chase.focus.shotCount===1,'rails resume');
        const rotate=at(2,3);rotate.seek(2.15);
        ok(rotate.focus.action==='Slam'&&rotate.hero.byKind.HammerSwing===1,'swing then slam');
        const alternate=at(2,4);alternate.seek(3);
        ok(alternate.focus.action==='HammerIdle'&&alternate.focus.speed>0,'close after knockback');
        alternate.seek(4.25);
        ok(alternate.hero.byKind.Slam===1&&alternate.hero.byKind.HammerSwing===1&&!alternate.focus.shotCount,
            'natural slam, pursuit and swing without target reset');
        for(let i=0;i<3;i++){
            click('model'+i);click('clipGun');
            const s=frame(.21,'Ranged');
            ok(bot(s).shots>0&&bot(s).laser===(i>0)&&s.hero.hits>0,'gun/laser '+i);
            click('kite');near(bot(frame(0)).distance,12);
            ok(bot(frame(.2)).shots>0,'kite gun '+i);
            click('clipFree');ok(frame(0).mode==='Free','free');
        }
        click('model0');click('approach');
        let b=bot(frame(.6,'Ranged'));ok(b.retreat&&b.distance>6&&b.distance<10&&b.shots>0,'retreat hysteresis');
        b=bot(frame(1.2));ok(!b.retreat&&b.distance>10,'retreat release');
        click('belly');ok(bot(frame(.1,'Ranged')).retreat,'no poke without wall');
        click('wall');ok(frame(.1).wall!==null,'wall on');click('wall');ok(frame(.1).wall===null,'wall off');
        click('clipPoke');near(bot(frame(.2,'Poke','warn')).support,3);
        near(hit(frame(.25,'Poke','strike'),'Poke').hero.flight,1.05);
        frame(.4,'Poke','recover');
        click('corner');near(bot(frame(0,'Poke')).distance,1.8);
        const e=hit(frame(.82,'Ranged'),'Poke');
        ok(Math.abs(bot(e).pos[1])>.35&&bot(e).retreat,'tangent escape');
        out.poke=e.trace;
        click('model1');click('approach');
        near(bot(frame(0)).distance,2);
        near(bot(frame(.225,'Sweep','warn')).flip,90);
        const blade=bot(frame(.6,'Sweep','strike'));
        near(blade.trail.radius,2.25);
        near(Math.hypot(...blade.trail.outer.slice(0,2)),2.25);
        ok(Math.hypot(...blade.trail.tip.slice(0,2))<.85&&Math.hypot(...blade.trail.tip.slice(0,2))>.78,'trail must start on blade');
        b=bot(frame(.45,'Sweep','strike'));near(b.flip,180);near(b.sweep,-75);
        ok(b.laser,'laser while swinging');
        near(bot(hit(frame(.7,'Sweep','recover'),'Sweep')).sweep,75);
        frame(1.25,'Ranged');
        click('corner');frame(1.25,'Reverse','strike');
        let combo=frame(1.51,'Reverse','recover');hit(hit(combo,'Sweep'),'Reverse');
        out.combo=combo.trace;
        click('approach');lab.target(10,0);frame(1.24,'Sweep','recover');
        b=bot(frame(1.35,'Stow','warn'));ok(b.distance>4.2&&b.flip<180&&b.flip>0,'stow beyond 4.2m');
        const ranged=frame(1.8,'Ranged');near(bot(ranged).flip,0);ok(bot(ranged).shots>0,'return to ranged');
        out.stow=ranged.trace;
        for(let mode of ['Sweep','Reverse','Combo','Stow']){
            click('clip'+mode);
            if(mode==='Stow')near(bot(frame(.3,'Stow')).flip,60);
            else if(mode==='Combo')hit(hit(frame(1.49,'Reverse'),'Reverse'),'Sweep');
            else hit(frame(mode==='Sweep'?.6:.19,mode,'strike'),mode);
        }
        click('model2');
        click('clipDrawHammer');near(bot(frame(.575,'HammerIdle')).flip,180);
        click('clipStowHammer');near(bot(frame(.575,'Ranged')).flip,0);
        click('clipHammerSwing');
        const back=bot(frame(.55,'HammerSwing','strike'));
        ok(back.sweep<-90&&back.slide>.13&&back.extension>.15,'windup and extensions');
        const contact=hit(frame(.675,'HammerSwing','strike'),'HammerSwing');
        near(contact.hero.flight,3.9);near(bot(contact).trail.radius,4.2);
        near(bot(frame(.8,'HammerSwing','recover')).sweep-back.sweep,135,.5);
        const done=frame(1.36,'HammerIdle');near(done.hero.pos[0],3);near(done.hero.pos[1],3.9);
        near(done.hero.hits,1);near(bot(done).flip,180);near(bot(done).sweep,0);
        out.swing=done.trace;
        for(const d of [2.19,2.2,4.2,4.21]){
            const arc=lab.trial({mode:'HammerSwing',distance:d});arc.seek(1.36);
            near(arc.hero.hits,d>=2.2&&d<=4.2?1:0);
        }
        for(let button of ['clipSlam','approach']){
            click(button);const start=button==='approach'?.575:0;
            if(start)frame(.3,'DrawHammer','warn');
            frame(start+.88,'Slam','warn');
            near(bot(frame(start+.9,'Slam','strike')).flip,114);
            const s=hit(frame(start+1.1,'Slam','strike'),'Slam');near(s.hero.flight,1.8);near(bot(s).flip,257);
            b=bot(frame(start+1.15,'Slam','weak'));ok(b.height<-.15&&b.clear>0,'crouch');
            frame(start+1.99,'Slam','weak');out.slam=s.trace;
            near(bot(frame(start+2,'HammerIdle')).flip,180);
        }
        for(let button of ['clipKick','belly']){
            click(button);const start=button==='belly'?.575:0;
            near(bot(frame(start,'Kick')).distance,1.6);
            near(bot(frame(start+.48,'Kick','warn')).support,3);
            const s=hit(frame(start+.58,'Kick','strike'),'Kick');near(s.hero.flight,5.5);
            ok(s.hero.pos[2]>0,'launch arc');frame(start+.7,'Kick','recover');
            b=bot(frame(start+1.15,'Kick','recover'));near(b.distance,7.1);out.kick=s.trace;
            near(bot(frame(start+1.21,'HammerIdle')).flip,180);
        }
        click('approach');frame(.6);lab.target(13,0);
        near(frame(1.81,'Slam','weak').hero.hits,0);
        click('kite');lab.target(2,0);
        const before=frame(1.3);frame(.1);const replay=frame(1.3);
        ok(JSON.stringify(before.trace)===JSON.stringify(replay.trace),'replay trace');
        near(before.hero.pos[0],replay.hero.pos[0]);
        return out;
    });
    console.log('Combat',JSON.stringify(combat));
    const cases=await page.evaluate(()=>{
        const {click,frame,bot,lab,near,ok}=qa;
        let cases=0;
        const actions=[['Ranged','Ranged','Poke','Ranged'],['Ranged','Sweep','Sweep','Sweep'],['Ranged','DrawHammer','DrawHammer','DrawHammer']];
        for(let i=0;i<3;i++){
            click('model'+i);
            for(let ground of [1,-1,0]){
                click('ground'+ground);
                for(const [k,id] of ['kite','approach','corner','belly'].entries()){
                    click(id);
                    const s=frame(.025,actions[i][k]),test=lab.trial();
                    ok(bot(s).visibleTarget,'target occluded '+[i,ground,id]);
                    for(let tick=0;tick<480;tick++){
                        test.step();
                        const b=test.focus;
                        ok(i!==2||b.clear>0&&b.support>=3,'heavy support or clearance '+[ground,id]);
                        for(let f of b.feet){
                            const z=f.contact.z-lab.floor(f.contact.x,ground);
                            ok(z>=-.00002,'foot under tread '+[i,ground,id,tick]);
                            if(!f.lifted)near(z,0,.00002);
                        }
                    }
                    ok(test.hero.hits>0,'no hits '+[ground,i,id]);cases++;
                }
            }
        }
        click('model0');click('kite');frame(.75);click('wall');
        const w=lab.state().wall;
        ok(Math.abs(w.yaw)>.02,'wall deployed in facing frame');
        click('wall');click('model2');return cases;
    });
    console.log('Terrain / tier / encounter combinations',cases);
    const refs=await page.evaluate(async()=>{
        const {$,lab,near,ok,click,frame}=qa,refs=[];
        click('clipSlam');
        for(let name of ['bones','ik','support','ranges','hit'])click('debug_'+name);
        near(frame(1.07).debug.length,5);
        click('clearDebug');near(frame(.75).debug.length,0);
        for(let r of [.25,.5,1]){click('rate'+r);near(lab.state().rate,r)}
        click('play');ok(lab.state().playing,'play');click('play');ok(!lab.state().playing,'pause');
        click('restart');near(lab.state().time,0);
        const slider=$('seek');slider.value='1.5';slider.dispatchEvent(new Event('input'));
        near(lab.state().time,1.5);ok(!lab.state().playing,'pause while scrubbing');
        click('ref');
        ok($('stage').getBoundingClientRect().right<=$('drawer').getBoundingClientRect().left+1,'side by side view');
        for(let i=0;i<3;i++){
            click('page'+i);const img=$('concept');await img.decode();
            ok(img.naturalWidth>500&&!$('drawer').hidden,'concept '+i);
            refs.push([img.naturalWidth,img.naturalHeight]);
        }
        click('close');ok($('drawer').hidden,'close drawer');
        click('frame');click('resetCam');click('clipIdle');frame(.1);
        return refs;
    });
    console.log('Controls, debug and concepts',JSON.stringify(refs));
    for(const key of ['w','ArrowLeft']){
        const start=await page.evaluate(()=>robotLab.state().hero.pos);
        await page.keyboard.down(key);
        const s=await page.evaluate(()=>robotLab.step(14));
        await page.keyboard.up(key);
        assert.equal(s.mode,'Free');
        assert(Math.hypot(s.hero.pos[0]-start[0],s.hero.pos[1]-start[1])>.2,'key '+key);
    }
    const stage=await page.locator('#stage').boundingBox();
    for(const drag of [false,true]){
        const s=await page.evaluate(()=>{qa.click('clipIdle');return qa.frame(.2)});
        const x=stage.x+stage.width*.5,y=stage.y+stage.height*.73;
        if(drag){
            await page.mouse.move(...s.hero.screen);await page.mouse.down();
            await page.mouse.move(x,y,{steps:3});await page.mouse.up();
        }else await page.mouse.click(x,y);
        const result=await page.evaluate(()=>robotLab.step(16));
        assert.equal(result.mode,'Free');
        assert(Math.hypot(result.hero.pos[0]-s.hero.pos[0],result.hero.pos[1]-s.hero.pos[1])>.15,'pointer '+drag);
    }
    await verifyHammer(page);
    await captures(page,file);
    assert.deepEqual(requests,[]);assert.deepEqual(problems,[]);
    console.log('PASS offline file://, zero external requests, zero console errors and page exceptions');
}

(async()=>{
    const exe=[process.env.CHROME_PATH,'C:/Program Files (x86)/Google/Chrome/Application/chrome.exe',
        'C:/Program Files/Google/Chrome/Application/chrome.exe','C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe',
        '/usr/bin/chromium','/usr/bin/google-chrome'].find(p=>p&&existsSync(p));
    const browser=await chromium.launch({executablePath:exe,headless:true,args:['--enable-unsafe-swiftshader']});
    try{
        console.log('Chrome',browser.version());
        const page=await browser.newPage({viewport:{width:1440,height:900},offline:true});
        await check(page,process.argv[2]);
    }finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
