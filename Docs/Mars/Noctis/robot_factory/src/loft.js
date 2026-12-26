// H extension. Local +Z is the soil end. Origin is the centre of the upper floor.
function makeLoft(){
 const root=group(),upper=group(root),lid=group(upper),trim=group(upper),floor=group(upper),outer=group(root),base=group(root),deckPlants=[],bugs=[],lines=[],gunNodes=[],warns=[],ports=[];
 const cyan=0x55ebee,iv=0xd8dbd3,shade=0x1c2931,dk=0x111c22,sl=0x586773,orange=0xff8837,leaf=0x81cb84;
 const rand=seed;seed=71231;
 function line(g,x,y,z,w,h,d,c=cyan){box(g,c,x,y,z,w,h,d,0,true)}
 function beamset(g,x1,y1,z1,x2,y2,z2){
  let a=V(x1,y1,z1),b=V(x2,y2,z2),n=Math.ceil(a.distanceTo(b)/2.4);
  for(let k=0;k<=n;k++){let p=a.clone().lerp(b,k/n);box(g,sl,p.x,p.y+.6,p.z,.14,1.2,.14)}
  for(let h of [.44,1.14])beam(g,h<1?steel:amber,a.clone().addScaledVector(Y,h),b.clone().addScaledVector(Y,h),.13,.11)
 }
 bevel(floor,dk,0,-.73,0,22.8,1.38,25.6,2.1);bevel(floor,iv,0,-.88,0,23,.77,25.76,2.1);
 bevel(floor,sl,0,-.16,0,22.4,.31,25.3,2);
 for(let x=-9;x<10;x+=2)for(let z=-11;z<12;z+=2)box(floor,(z+x)%6?0x42535b:0x475962,x,.008,z,1.976,.034,1.968);
 for(let d of [-1,1]){
  for(let k=0;k<6;k++){
   let x=d*10.85,z=k===0?-10.1:-9+k*3.64;
   bevel(floor,steel,x,.32,z,1,.7,k<=1?2.1:3.4,.2);
   box(trim,iv,x,2.46,z,1,4.85,.39);box(trim,dk,x,2.64,z,.76,3.9,.52);
   line(trim,x-d*.4,2.6,z,.08,2.06,.22);
   if(k>1)box(trim,0x334553,x,2.45,z-1.77,.38,3.5,3.28)
  }
  box(floor,orange,d*7.52,.06,2,.13,.05,17.2);
  box(floor,dk,d*9.8,.1,2,.8,.16,17.6);
  for(let k=0;k<31;k++)box(floor,sl,d*9.8,.2,-6.3+k*.55,.67,.05,.25);
  for(let k=0;k<5;k++)line(floor,d*2.54,.06,-3.55+k*3.12,.07,.04,2.32,0x7caba4);
  for(let l of [1,2,3])line(floor,d*(6.3+.45*l),.075,-10.36,.2,.06,2,0xffaf49);
  // Guarded player-only stairs overfly the C/D dispatch roads.
  let s=group(base,15*d,0,-8.1);
  box(s,sl,-1.06*d,-.27,0,5.5,.53,3.6);beamset(s,-3.8*d,0,1.72,1.61*d,0,1.72);
  for(let i=0;i<38;i++){box(s,steel,0,-.27-i*.2,-2-i*.34,3.38,.4,.34);line(s,0,-.057-i*.2,-2.13-i*.34,3.36,.032,.069,i%4?0x869899:amber)}
  for(let q of [-1,1]){
   beam(s,dk,V(1.63*q,-.47,-1.7),V(1.63*q,-8.05,-14.9),.34,.5);
   beamset(s,1.63*q,0,-1.7,1.63*q,-7.6,-14.92)
  }
  box(s,sl,0,-7.82,-16.5,3.4,.44,3.4);
  let lower=V(-6.32*d,-7.83,-11.6),bend=V(0,-7.83,-16.5);
  beam(s,sl,bend,lower,3.02,.46);
  for(let q of [-1,1])beamset(s,q*d,-7.6,-16.5+q,-6.32*d+q*d,-7.6,-11.6+q);
  let mount=group(base,6.7*d,-7.6,-6.3);
  for(let i=0;i<3;i++){
   box(mount,i===1?sl:gun,d*i,2.9,0,1.12,5.85,10);
   box(mount,steel,d*i,2.42,-5,1.04,4.8,.36)
  }
  line(mount,0,3,-5.25,.23,3,.15,mint);
  for(let z=-10;z<6;z+=6)beam(base,sl,V(4*d,-7.6,z+3),V(10*d,-1,z),1,1);
  for(let z of [-10.4,10.4]){
   box(lid,sl,8.69*d,5.59,z,2.8,.5,1.68);
   for(let k=0;k<6;k++)box(lid,ink,8.69*d-.95+.38*k,5.88,z,.23,.13,1.24)
  }
 }
 // Recessed lower assembly gate, parked fleet on the H apron.
 bevel(base,sl,0,-7.92,-8.2,18,.6,11.4,1.5);frame(base,0,-7.6,-10.8,10.5,5.12,sl);
 box(base,dk,0,-5,-7.2,11.5,5.4,4);
 for(let k=0;k<16;k++)box(base,gun,0,-7.55+.29*k,-9.3,9.42,.25,.2);
 line(base,0,-3.1,-11.48,7,.23,.06,mint);
 table(base,'H    /    DEPLOY',0,-2.45,-11.48,7,.8,'#1a303c','#d2f8ea',pi);
 for(let i=-2;i<=2;i++)box(base,steel,i*2,-7.58,-11.8,.18,.05,4.42);
 // Panoramic visor and light baffles.
 for(let k of [-1,1]){
  beam(trim,iv,V(k*9.1,.1,-12.34),V(k*10.1,4.8,-11.1),.94,.84);
  beam(trim,sl,V(k*7.1,0,-12.5),V(k*7.9,4.8,-12.5),.28,.34);
  beam(trim,sl,V(k*3.56,0,-12.5),V(k*3.75,4.8,-12.5),.22,.24);
  line(trim,k*7.15,4.2,-12.56,2.22,.1,.1,0xffc86f)
 }
 let glass=new T.Mesh(new T.BoxGeometry(17.96,3.95,.08),new T.MeshStandardMaterial({color:0x71cfd7,metalness:.19,roughness:.28,transparent:true,opacity:.19,depthWrite:false}));
 glass.position.set(0,2.4,-12.36);trim.add(glass);
 for(let i=0;i<3;i++)bevel(lid,[shade,iv,0xa8b5b6][i],0,4.54+i*.38,0,23.5-i*.34,.53,25.98-i*.32,2);
 box(lid,sl,0,5.51,.4,12.8,.3,20);
 for(let i=0;i<5;i++)bevel(lid,iv,0,5.77,-8+i*4,12.4,.3,3.84,.7);
 for(let k of [-1,1]){
  box(lid,sl,k*8.5,5.58,0,3.7,.34,17);
  for(let z=-7;z<=7;z++)box(lid,gun,k*8.5,5.8,z,2.7,.25,.45);
  for(let j=0;j<3;j++)cyl(lid,sl,k*7.5,7.61-j*.3,8+j*.64,.06,4-j*.6,7);
  for(let x of [2.3,6.4])line(trim,k*x,4.45,-12.77,3.6,.12,.18,0xf2ffff)
 }
 table(lid,'RECLAIM   /   01',0,5.15,-12.94,7.99,.76,'#d9deda','#2b4049',pi);
 for(let x of [-8,0,8]){box(floor,sl,x,.3,-12.11,4.4,.6,.55);line(floor,x,.65,-12.12,4.09,.09,.16)}
 // Command table. The overview screen uses the actual mine thumbnail from world.js.
 bevel(floor,gun,0,.57,-9.16,9.1,1.09,2,.45);bevel(floor,iv,0,1.14,-9.16,9.24,.14,2.3,.5);
 for(let s of [-1,1])for(let k=0;k<4;k++)box(floor,sl,s*(2.6+.47*k),1.25,-9.14,.36,.09,1.4);
 let scr=new T.Mesh(new T.PlaneGeometry(4.83,2.62),globalThis.panelMonitor.material);scr.rotation.x=-.65;scr.position.set(0,2.39,-9.95);floor.add(scr);
 for(let i of [-1,1]){line(floor,i*3.3,1.35,-9.56,1.3,.11,.16);bevel(floor,sl,i*2.85,.49,-7.56,1.14,.87,1.03,.23);box(floor,dk,i*2.85,1.19,-7.06,1.13,1.22,.29)}
 for(let j=0;j<15;j++){
  let [x,z]=Forge.cell(j),g=group(floor,x,0,z);
  bevel(g,shade,0,.24,0,4.05,.44,2.57,.29);bevel(g,0xacbcb8,0,.48,0,4.02,.28,2.48,.31);
  bevel(g,0x513028,0,.62,0,3.68,.16,2.14,.22);
  let a=group(g);
  for(let k=0;k<23;k++){let px=(rd()-.5)*3.32,pz=(rd()-.5)*1.76;
   rock(g,k%2?0x764636:0x996343,px,.71,pz,.2,.06+rd()*.13,.14);
   if(k%2===0&&Math.abs(pz)>.39)for(let i of [1,-1])box(a,i<0?0x7fbb58:0xa8d67d,px+i*.08,.89,pz,.13,.41,.11,[rd()*.52,0,i*.65])
  }
  let worm=group(a);
  for(let i=-5;i<=5;i++)cyl(worm,i%2?0xe89b58:0xffc481,i*.213,.92+Math.sin(i*.64+j)*.102,Math.sin(i*.88+j)*.28,.16,.237,8,[0,0,pi/2]);
  for(let d of [-1,1])line(g,d*1.88,.62,0,.11,.03,1.38,0x97abaa);
  let lamp=single(g,cube,mint,0,.36,-1.304,1.45,.11,.053,true);
  deckPlants.push({a,lamp,worm})
 }
 for(let i=0;i<2;i++){
  let side=i?-1:1;
  let b=group(floor,side*8.7,0,-6.2);
  cyl(b,sl,0,.45,0,.97,.87,8);cyl(b,amber,0,.86,0,.92,.22,8);
  let g=group(b,0,1.38,0);bevel(g,iv,0,.06,0,1.67,1.04,1.43,.2);box(g,gun,0,.32,.62,1.38,.93,.88);
  for(let x of [-.31,.31]){cyl(g,dk,x,.38,1.44,.15,1.74,8,[pi/2,0,0]);cyl(g,steel,x,.38,2.26,.182,.26,8,[pi/2,0,0])}
  let lamp=single(g,cube,amber,0,.825,.45,1,.13,.28,true);gunNodes.push({g,lamp});
  for(let j of [9.4,3.55,-2.25]){
   let g=group(floor,side*8.65,.1,j);cyl(g,dk,0,0,0,.88,.14,8);
   let b=single(g,new T.CylinderGeometry(.76,.76,.11,8),red,0,.09,0,1,1,1,true);
   for(let k=0;k<4;k++)box(g,sl,0,.18,k*.31-.46,1.34,.12,.18);
   ports.push({b,x:side*8.65,z:j})
  }
 }
 for(let j=0;j<5;j++){
  let m=enemies[0].clone(),halo=new T.Mesh(new T.RingGeometry(.96,1.09,32),new T.MeshBasicMaterial({color:0xff663e,side:T.DoubleSide}));
  halo.rotation.x=-pi/2;halo.position.y=.87;m.add(halo);upper.add(m);bugs.push(m)
 }
 for(let k=0;k<8;k++)lines.push(single(upper,cube,hot,0,0,0,.09,.09,1,true));
 for(let a of chain){
  let g=group(world,...a.p.at(-1).toArray());
  for(let q of [-1,1]){
   let p=group(g,q*7,0,-3.1);cyl(p,steel,0,3.25,0,.19,6.5);
   let lamp=single(p,new T.CylinderGeometry(.71,.7,1.23,8),red,0,6.9,0,1,1,1,true);
   cyl(p,iron,0,7.61,0,.8,.22);warns.push(lamp)
  }
 }
 for(let q of [-1,1]){
  for(let k=0;k<12;k++)rock(outer,k%3?0x683932:0x8d5240,q*(13+rd()*6),-8+rd()*5,rd()*14+1,4+rd()*5,6+rd()*9,6);
  for(let k=0;k<6;k++)rock(outer,k%2?0x834836:0x724339,q*(12+k*2),1+rd()*3,13+rd()*5,5,7+rd()*6,7)
 }
 flush();seed=rand;
 const mine=root.clone();mine.position.set(0,7.6,116);world.add(mine);mine.children[1].visible=false;mine.children[0].children.slice(3).forEach(o=>o.visible=false);
 const scene=new T.Scene(),cam=new T.PerspectiveCamera(38,1,.15,320);
 scene.background=new T.Color(0x18242a);scene.fog=new T.FogExp2(0x362c29,.009);scene.add(root);
 scene.add(new T.HemisphereLight(0xfff7e5,0x82909d,1.84));
 let sun=new T.DirectionalLight(0xffead6,2.5);sun.position.set(-23,44,-21);scene.add(sun);
 let back=new T.DirectionalLight(0xff854e,1.5);back.position.set(9,7,20);scene.add(back);
 let stage=group(scene),ridge=[],nubs=[],parked=[];
 seed=814;
 for(let j=0;j<30;j++){
  let a=j*pi/15,g=group(stage);ridge.push([a,g]);rock(g,[0x59382f,0x674135,0x815046,0x743e2b][j%4],32*Math.cos(a),-12+rd()*8,31*Math.sin(a),7+rd()*8,14+rd()*13,8+rd()*6)
 }
 for(let j=0;j<34;j++)rock(stage,[0x422d29,0x532f2c,0x753e31][j%3],rd()*80-40,-27+rd()*4,rd()*70-35,10,8,10);
 for(let x of [-1,1]){
  let g=group(stage,x*20,0,0);box(g,dk,0,10,0,.63,.58,52);box(g,amber,0,9.67,0,.21,.17,51);
  for(let z of [-20,-10,3,12,23]){box(g,sl,0,-5,z,.43,30,.42);beam(g,steel,V(0,5,z),V(0,10,z+4),.19,.19)}
  let crane=group(g,0,9,1);box(crane,amber,0,0,0,1.61,.79,1.95);line(crane,0,-.4,0,1,.05,1);
  for(let q of [-.54,.54])box(crane,dk,q,-3.1,0,.065,6,.065);
  freight(crane,0,-7.9,0,2.24);nubs.push(crane)
 }
 for(let i=0;i<9;i++)rock(stage,i%2?0x583626:0x6f4033,(rd()-.5)*9,-19.5,-15+(rd()-.5)*9,7.25,11.1,7.5);
 cyl(stage,0x48342b,0,-18.3,-16,10.9,19.3,8,pi/8,false,1.18);cyl(stage,sl,0,-8.05,-16,12,.88,8,pi/8);
 cyl(stage,0x2d414b,0,-7.62,-16,11.6,.15,8,pi/8);
 for(let j=0;j<12;j++){
  let x=(j%4-1.5)*3.1,z=-20.9+Math.floor(j/4)*2.93;
  bevel(stage,steel,x,-7.52,z,2.86,.075,2.66,.27);
  bevel(stage,gun,x,-7.46,z,2.64,.08,2.44,.24);
  line(stage,x,-7.4,z-1,1,.05,.09,amber)
 }
 for(let a of routes){
  let v=a.p[1].clone().sub(hub);v.y=0;v.normalize();let b=group(stage,0,-7.65,-16);b.rotation.y=Math.atan2(v.x,v.z);
  box(b,sl,0,-.23,22,4.45,.5,22);
  for(let i=0;i<48;i++)box(b,steel,0,.07,11.36+i*.45,4.12,.08,.3);
  for(let q of [-2,2])beamset(b,q,0,11,q,0,31)
 }
 for(let i=0;i<12;i++)parked.push([0,1,2].map(t=>{let b=copyBot(patterns[t]);b.visible=false;b.position.set((i%4-1.5)*3.1,-7.24,-21.2+Math.floor((i%12)/4)*3.2);b.rotation.y=pi;scene.add(b);return b}));
 seed=rand;flush();
 let ang=0,alt=.62,d=67,mode='view',t=0;
 function set(m){mode=m;ang=m==='view'?-.35:m==='beds'?-.11:0;alt=m==='view'?.34:m==='beds'?1.115:.19;d=m==='view'?69:m==='beds'?49:41}
 function sync(){
  let pulse=shop.h&&!stageDone&&(Math.floor(clock*2)%4!==0);
  for(let l of warns)l.material.color.setHex(pulse?0xff3926:shop.h?0x9d1c11:0x5a7e7c);
  mine.children[0].children[0].visible=cameraMode!=='base';
  // The floor and markers in the map copy reuse the meshes' materials.
  for(let [i,o] of deckPlants.entries()){
   let attacked=shop.raiders.some(r=>r.id===i&&r.hp>0);
   o.a.visible=shop.bed[i]<=0;o.worm.position.y=Math.sin(clock*1.8+i*.7)*.078;
   o.lamp.material.color.setHex(attacked?0xff4416:o.a.visible?mint:0xc68b43)
  }
 }
 function render(dt){
  t+=dt;sync();
  let cut=mode==='beds',lobby=mode==='view';
  trim.visible=lid.visible=!cut;outer.visible=!cut;stage.visible=!cut||alt<.85;
  let w=innerWidth,h=innerHeight,available=w-(w>1040?348:306),ch=h-140;
  cam.aspect=w/h;
  let centre=V(0,lobby?-1.5:cut?0:-4.6,lobby?-6:cut?0:-11),dd=d*Math.max(1,1.07*h/Math.max(330,available),.88*h/ch);
  for(let [a,g] of ridge)g.visible=Math.sin(ang-a)<.18;
  cam.position.set(dd*Math.sin(ang)*Math.cos(alt),dd*Math.sin(alt),-dd*Math.cos(ang)*Math.cos(alt)).add(centre);
  cam.lookAt(centre);cam.setViewOffset(w,h,(w-available)/2,0,w,h);cam.updateProjectionMatrix();cam.updateMatrixWorld();
  nubs.forEach((o,i)=>o.position.z=10*Math.sin(clock*.11+i*3.1));
  for(let [j,o] of ports.entries()){let live=shop.raiders.length?shop.raiders.map(r=>[r.sx,r.sz]):shop.warn&&shop.due<=12?Array.from({length:RULE4.intrusion.size[shop.h-1]},(_,i)=>Forge.port(shop,i)):[];
   o.b.material.color.setHex(live.some(([x,z])=>x===o.x&&z===o.z)?(Math.sin(t*12)>0?0xff4241:0xffa039):0x192c38)}
  for(let [i,b] of bugs.entries()){
   let r=shop.raiders.find(r=>r.j===i);b.visible=!!r&&r.hp>0&&shop.raidTime>r.ready-.75;if(!b.visible)continue;
   b.position.set(r.x,Math.min(1,(shop.raidTime-r.ready+.75)/.75)*1.65-1.07,r.z);b.rotation.y=Math.atan2(r.tx-r.sx,r.tz-r.sz)
  }
  for(let [i,g] of gunNodes.entries()){
   let line=shop.tracers.find(a=>a.x===(i?-8.7:8.7));
   if(line)g.g.rotation.y=Math.atan2(line.tx-line.x,line.tz-line.z);
   g.lamp.material.color.setHex(shop.guns[i]===1?mint:shop.guns[i]?amber:0x394047)
  }
  for(let [i,m] of lines.entries()){
   let q=shop.tracers[i];m.visible=!!q;if(!q)continue;
   let x=V(q.x,1.76,q.z),y=V(q.tx,1.18,q.tz);m.position.copy(x.clone().lerp(y,.5));m.lookAt(y);m.scale.z=x.distanceTo(y);m.material.color.setHex(q.manual?frost:amber)
  }
  for(let [i,b] of parked.entries())for(let [j,m] of b.entries())m.visible=team.some(u=>u.atHome&&u.slot===i&&u.t===j);
  R.render(scene,cam)
 }
 function project(x,y,z){let p=V(x,y,z).project(cam);return [(1+p.x)*innerWidth/2,(1-p.y)*innerHeight/2]}
 function drag(x,y){ang-=x*.006;alt=clamp(alt+y*.006,.08,1.54)}
 return {set,render,project,sync,drag,root,mine,parts:{lid,trim,floor,base,deckPlants,ports,gunNodes},zoom:q=>d=clamp(d*Math.exp(q*.001),18,112)}
}
