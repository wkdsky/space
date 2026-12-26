// Modular 3D assembly of the zero-level press. Batches share the mine's meshes.
function buildZero(){
 const hall=new T.Scene(),cam=new T.PerspectiveCamera(46,1,.15,340),K=ZRules;
 const co=0x0c1926,wall=0x304458,bone=0xe5e4d5,orange=0xe66b25,lime=0x96ffca,sky=0x61eeff,fire=0xff4b26,
 brass=0xffbb42,redOx=0xa54426,dam=0x788c99,pink=0xf792fd;
 hall.background=new T.Color(0x091723);hall.fog=new T.FogExp2(0x1a3246,.007);
 let lamp=new T.DirectionalLight(0xffe1c0,2.84);lamp.position.set(-37,82,26);hall.add(lamp);
 lamp.castShadow=true;Object.assign(lamp.shadow.camera,{left:-50,right:50,top:52,bottom:-54,near:2,far:180});lamp.shadow.mapSize.set(2048,2048);lamp.shadow.bias=-.00013;lamp.shadow.normalBias=.035;
 hall.add(new T.HemisphereLight(0xfff2df,0x809ac7,1.64));
 let edge=new T.DirectionalLight(0x91dcff,1.65);edge.position.set(9,35,-31);hall.add(edge);
 const deck=group(hall),rim=group(hall),roof=group(hall),machine=group(hall),turn=group(machine),fx=group(hall),motion=group(hall),gate=group(hall,0,2.8,-42),tags=new Map();
 function tag(o,n){tags.set(o,n);return o}
 tag(deck,'Hall.Deck');tag(roof,'Hall.Ceiling');tag(machine,'Press.Base');tag(turn,'Press.Carriage');tag(gate,'Hall.DoorD');
 function at(p,a,r=0,y=0){let g=group(p,Math.sin(a)*r,y,Math.cos(a)*r);g.rotation.y=a;return g}
 function band(g,c,r1,r2,h,y=h,angle=2*pi,a=0,lit=false,n=96){
  let k='arc'+[r1,r2,y-h,angle,n].join('/');
  if(!geos[k]){
   let v=[];function pt(a,r,y){return [r*Math.sin(a),y,r*Math.cos(a)]}
   for(let i=0;i<n;i++){
    let l=angle*i/n,r=angle*(i+1)/n;
    let A=pt(l,r1,0),B=pt(r,r1,0),C=pt(r,r2,y-h),D=pt(l,r2,y-h);
    v.push(...A,...D,...C,...A,...C,...B)
   }
   let geo=geos[k]=new T.BufferGeometry();geo.setAttribute('position',new T.Float32BufferAttribute(v,3));geo.computeVertexNormals()
  }
  inst(g,geos[k],c,0,h,0,1,1,1,a,lit)
 }
 function circle(g,c,r,w,y,on=true){band(g,c,r-w/2,r+w/2,y,y,pi*2,0,on)}
 function sleeve0(g,x,y,z,c,r,h){
  cyl(g,co,x,y,z,r,h,12);
  cyl(g,c,x,y,z,r*1.07,h*.62,12);
  for(let k of [-1,1])cyl(g,sky,x,y+k*h*.37,z,r*1.01,.105,12,0,true)
 }
 function disk(g,rad,col,op){
  let m=new T.Mesh(new T.CircleGeometry(rad,64),new T.MeshBasicMaterial({color:col,transparent:true,opacity:op,depthWrite:false}));
  g.add(m);m.rotation.x=-pi/2;return m
 }
 // Deck is continuous even between marked ramps.
 cyl(deck,co,0,-1.65,0,42,2.96,128);

 const sectors=[];
 for(let i=0;i<64;i++){
  let t=i*pi/32,a=t-pi/64,sw=pi/32-.0016,g=at(deck,t);
  for(let j=0;j<4;j++)band(deck,[0x496274,0x3a5365,0x476072][(j+i%3)%3],8+4.75*j,12.71+4.75*j,0,0,sw,a,false,2);
  band(deck,i%8==0||i%8==1||i%8===7?0x8599a2:0x435769,27,34,0,2.8,sw,a,false,3);
  band(deck,i%2?0x465a67:0x4d6475,34,42,2.8,2.8,sw,a,false,3);
  box(g,co,0,2.824,37.1,.12,.036,5.8);
  box(g,bone,0,2.86,35.3,.19,.044,i%4?1.1:2.1,0,true);
  box(g,amber,0,2.86,40.35,2.98,.07,.15,0,true);
  if(i%8===0){
   for(let s of [-1,1]){
    beam(g,sky,V(s*2.92,.07,27),V(s*3.64,2.88,34),.17,.06,true);
    for(let j=0;j<3;j++)beam(g,bone,V(0,.82+j*.64,28.82+j*1.6),V(s*1.48,.57+j*.64,28.19+j*1.6),.29,.08,true)
   }
  }else{
   for(let j=0;j<6;j++)box(g,co,0,.24+j*.419,27.5+j*1.048,2.1,.05,.21,[-.381,0,0]);
  }
  if(i%4===2)for(let j=0;j<9;j++)box(g,dam,(j-4)*.28,2.865,38,.13,.04,2.96);
 }
 for(let r of [9,12.78,22.27,26.92,34.15,41.62])circle(deck,r>26?sky:0x95b1bb,r,.12,r<34?.045:2.85,r>26);
 // Flush floor, no islands. Conductive bands reach the outer catwalk.
 for(let rr of [15,20.8,25.6])circle(deck,0x263b48,rr,.12,.025,false);
 for(let j=0;j<16;j++){
  let g=at(deck,j*pi/8);
  for(let r of [11.5,16.3,21,25.4])box(g,dam,0,.03,r,.14,.04,1.7)
 }
 const jaws=[];
 for(let p of Zero.traps){
  let g=group(deck,p.x,.06,p.z);g.rotation.y=Zero.theta(p);
  cyl(g,co,0,.16,0,3.56,.45,8);cyl(g,0x815126,0,.39,0,3.28,.08,8);
  circle(g,brass,3.22,.2,.45);
  for(let s of [-1,1]){
   let jaw=tag(group(g,s*2.3,0,0),'Hall.Anvil'+p.x+'.'+s);jaws.push({jaw,s,p});
   bevel(jaw,co,0,.7,0,1.27,1.05,3.9,.34);bevel(jaw,brass,0,1.26,0,1.07,.24,3.76,.22);
   for(let j=0;j<4;j++)box(jaw,co,0,1.41,(j-1.5)*.79,1.04,.07,.37,-.32);
   for(let j of [-1,1])box(g,brass,s*.93,.49,j*1.26,.28,.06,.94,0,true);
  }
 }
 // Removable outer wall sectors, a single entrance for ground units.
 let seed0=seed;seed=9517;
 for(let i=0;i<24;i++){
  let a=i*pi/12,g=tag(at(rim,a,42),'Wall.'+i);sectors.push(g);
  let c=i%3?0x3c4a56:0x506576;
  if(i!==12&&i!==0){
   bevel(g,c,0,6.9,1.87,11.38,14.1,3.3,.66);
   bevel(g,co,0,10,.04,8.4,5.95,.38,.15);
   for(let k=0;k<7;k++)box(g,wall,0,7.52+k*.78,-.19,7.91,.43,.39,[.32,0,0]);
   box(g,i%3?sky:brass,0,13.24,-.17,8.37,.21,.31,0,true);
   box(g,co,0,4.5,.04,7.8,.34,.37);
   for(let x of [-3.6,-2.9,2.9,3.6])box(g,ivory,x,5.08,0,.34,.44,.4);
  }
  for(let j=0;j<4;j++)rock(g,[0x663932,0x844938,0x603932,0x513439][j],(rd()-.5)*8,6+j*7,12+rd()*4,7+rd()*5,12,8);
  bevel(g,co,-5.2,11.8,.8,1.88,24,2.28,.28);
  box(g,dam,-5.2,13.3,-.52,1.16,18,.59);
  for(let y of [4.5,12,17.4,20.6]){
   box(g,orange,-5.2,y,-.53,2.14,1.06,1.4);
   box(g,y===12?brass:ivory,-5.2,y,-1.24,1.48,.35,.13,0,true)
  }
  for(let k of [-1,1])cyl(g,k>0?redOx:steel,k*4.32,15,1.3,.52,29,8);
  for(let y of [15.1,18.1,22.8]){
   box(g,co,0,y,1.27,12.2,1.26,2.46);box(g,y===18.1?amber:dam,0,y,-.08,11.7,.22,.48,0,y===18.1)
  }
  for(let x of [-3,0,3])box(g,sky,x,16,0,1.86,.18,.47,0,true);
  if(i%3===0&&i!==12){
   let g1=group(g,0,9.85,-.59);g1.rotation.y=pi;
   table(g1,i===0?'L  /  LIFT':'0'+i/3+'   /   N L',0,0,.02,6.72,2.85,'#122532','#d1f5ec')
  }
 }
 seed=seed0;
 // Recessed floor drains outside the pad ring. A dry circuit goes dark.
 const drains=tag(group(deck),'Hall.Drains');
 let drainsLit=group(drains);
 for(let s of [-1,1]){
  let g=at(drains,s*3*pi/4,25.28),j=at(drainsLit,s*3*pi/4,25.28);
  bevel(g,co,0,.049,0,5.35,.085,1.93,.35);
  for(let i=-5;i<=5;i++)box(g,dam,i*.43,.108,0,.21,.07,1.62);
  box(j,sky,0,.15,-.86,4.77,.07,.12,0,true)
 }
 const shutter=tag(group(gate),'Hall.GateSlider');
 for(let x of [-5,5]){bevel(gate,orange,x,4.2,0,1.03,8.4,2.1);box(gate,fire,x,4,1.1,.25,6.41,.19,0,true)}
 box(gate,co,0,9,.23,10.9,2,2.4);table(gate,'D    /    FEED   01',0,9,1.5,9.68,1.65,'#431d12','#ffcd72');
 box(gate,0x06111d,0,4,-2.4,9.9,9,.45);
 for(let i=0;i<8;i++){box(shutter,0x48515b,0,i+.5,0,9,.97,.76);for(let j of [-1,1])box(shutter,orange,j*(1+i*.24),i+.5,.43,.84,.95,.1)}
 const bar=single(gate,cube,fire,0,8,1.12,8.6,.28,.21,true);
 const lobby=tag(group(hall,0,2.8,42),'Hall.Lift');box(lobby,wall,0,-.35,3.7,10,.64,8.3);
 for(let x of [-4,4]){box(lobby,co,x,4,0,1.25,8,2);box(lobby,lime,x,4,-1.06,.37,6,.13,0,true)}
 box(lobby,ivory,0,7.83,0,8.9,1.1,2);box(lobby,co,0,3.65,6,9.7,7.6,1);
 for(let k=-5;k<=5;k++)box(lobby,brass,k*.76,.06,-2.1,.52,.08,1,-.34,true);
 table(lobby,'L    /    146',0,7.8,-1.1,6.2,1.09,'#0d252d','#b1fff4',pi);
 // Skylight staged in black above the centre. The cutaway is camera dependent.
 for(let i=0;i<16;i++){
  let g=at(roof,i*pi/8);
  beam(g,wall,V(0,29,10),V(0,23,43),1.6,1.33);
  beam(g,dam,V(0,27.4,10),V(0,21.4,43),.61,.58);
  for(let k=0;k<8;k++)beam(g,orange,V(0,27.4-k*.75,10+k*4),V(0,28.24-k*.75,14+k*4),.26,.26)
 }
 for(let r of [11,32,41]){let g=group(roof,0,30-r*.18,0);g.rotation.x=pi;band(g,co,r-.98,r+.98,0);circle(g,amber,r,.42,.08)}
 cyl(roof,0x03070a,0,32,0,42,1.56,64,0,true);
 for(let j=0;j<24;j++){
   let g=at(roof,j*pi/12,10.6,28);
   box(g,wall,0,0,0,2.42,2.84,1.69);box(g,brass,0,-1.48,0,.84,.18,1.31,0,true);
   box(g,co,0,.73,4.6,1.87,1.44,8.1)
 }
 for(let j=0;j<4;j++){
  let [x,z]=K.vents[j],h=at(roof,Math.atan2(x,z),38,22);
  box(h,co,0,0,0,6.62,.5,4.4);
  for(let s of [-1,1])box(h,pink,0,-.38,s*2,6.5,.16,.23,0,true)
 }
 // Technological water. Displacement is visual only.
 let water=tag(new T.Mesh(new T.CircleGeometry(27.43,128),new T.ShaderMaterial({
  transparent:true,depthWrite:false,uniforms:{clock:{value:0},flash:{value:0}},
  vertexShader:'varying vec2 v;void main(){v=position.xy;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}',
  fragmentShader:`varying vec2 v;uniform float clock; uniform float flash;
   void main(){float t=clock*1.6;float d=length(v);vec2 p=v+vec2(.69*sin(v.y*.83+t)+.63*cos(d*.84-t*.55),.58*sin(v.x*.75-t)*cos(v.y*.6+t));
   float n=sin(p.y*4.7+sin(p.x*1.6+t)+t)+sin(p.y*4.32-p.x*.6+sin(p.y*1.1-t*.8))+sin(p.x*1.98+t);
   n*=.55+.32*sin(d*2.17-t);
   float a=smoothstep(1.47,2.62,n);float w=pow(max(0.,cos(d*2.-t*2.+n*.41)),15.);
   vec3 c=mix(vec3(.035,.29,.37),vec3(.24,.69,.78),.53+.15*n)+a*vec3(.45,.6,.68);
   c+=flash*vec3(.13,.58,.91)*(.53+w);
   gl_FragColor=vec4(c,.43+a*.22+flash*.22);}`
 })),'Hall.Water');
 water.rotation.x=-pi/2;water.position.y=.16;hall.add(water);
 // Mother machine. Twin counterbalanced presses, segmented abdominal carapace.
 cyl(machine,co,0,.56,0,8,1.3,32);
 for(let [y,r,h,c] of [[1.3,7.8,.37,dam],[1.7,7.48,.41,brass],[2.1,7,.44,co],[2.6,6.75,.45,orange],[3.05,6.55,.59,co],[3.6,5.7,.39,dam],[4,5.45,.41,fire]]){
  cyl(machine,c,0,y,0,r,h,32,0,c===fire||c===brass)
 }
 for(let i=0;i<32;i++){
  let g=at(machine,i*pi/16,7.46);
  bevel(g,co,0,1.34,0,.85,1.88,1.22,.18);box(g,i%2?amber:bone,0,2.3,.14,.58,.09,.7,0,true)
 }
 cyl(turn,co,0,7.6,0,4.88,9.7,16);
 let heart=tag(group(turn),'Press.Core'),shields=[];
 for(let i=0;i<12;i++){
  let g=at(heart,i*pi/6,4.35);bevel(g,orange,0,6.35,0,1.99,4.84,1.72,.28);
  box(g,0xffe787,0,6.39,.95,1.37,4.06,.28,0,true);
  let b=tag(at(turn,i*pi/6,5.67),'Press.Shell'+i);shields.push(b);
  bevel(b,co,0,6.34,0,2.86,3.83,1.13,.26);
  bevel(b,i%3===0?orange:dam,0,6.37,.18,2.63,3.41,.96,.29);
  for(let y of [5.41,5.94,6.47])box(b,co,0,y,.69,1.75,.22,.14);
  box(b,brass,0,7.38,.69,1.98,.2,.15,0,true)
 }
 // Neutral form mount: sockets are independent of the player's three art assets.
 for(let [y,r,h,c] of [[8.93,6.72,1.1,co],[9.72,6.41,.44,dam],[11.85,5.98,3.85,wall],[14.12,6.12,.72,co],[14.76,5.7,.38,dam],[15.25,4.83,.69,co]]){
  cyl(turn,c,0,y,0,r,h,12)
 }
 for(let i=0;i<12;i++){
  let g=at(turn,i*pi/6,5.84);
  bevel(g,co,0,11.81,0,2.35,4.35,1.35,.29);
  box(g,dam,0,11.78,.73,1.78,3.6,.28);
  box(g,iron,0,11.8,.9,1.46,3.14,.11);
  for(let l of [-1,1])box(g,orange,l*.48,11.84,1,.32,2.86,.13)
 }
 let status=tag(group(turn),'Press.PhaseCue'), lamps=[];
 for(let i=0;i<3;i++){
  let g=group(status,0,0,0);lamps.push(g);
  cyl(g,[brass,sky,fire][i],0,9.41,0,6.84,.31,24,0,true);
  circle(g,[brass,sky,fire][i],4.2,.31,15.62);
  for(let j=0;j<=i;j++)box(g,[brass,sky,fire][i],(j-i*.5)*1.34,15.66,0,.91,.08,4.54,0,true)
 }
 table(turn,'UNIT  /  000',0,12,7.01,5.85,1.42,'#111e27','#e6e4ca');
 const arms=[];
 for(let s of [-1,1]){
  let root=tag(group(turn,s*5,11,0),'Arm'+s+'.Shoulder'),up=tag(group(root),'Arm'+s+'.Jib'),fore=tag(group(root),'Arm'+s+'.Ram'),hammer=tag(group(root),'Arm'+s+'.Stamp');
  arms.push({root,up,fore,hammer,s});
  function hinge(g,x,y,z,r){
   for(let [i,c] of [co,dam,co,orange,brass].entries())cyl(g,c,x,y,z+i*.21,r*(1-.16*i),4.12+i*.17,12,[pi/2,0,0],i===4);
  }
  hinge(root,0,0,0,2.79);
  for(let part of [up,fore]){
   let h=part===up?3.75:2.6;
   box(part,co,.5,0,0,.98,h,2.87);box(part,part===up?orange:dam,.48,.12,0,.75,h+.22,3.13);
   for(let k of [-1,1]){
    box(part,co,.5,.15,1.62*k,.68,h*.63,.29);
    box(part,part===up?bone:orange,.5,.39,1.83*k,.55,.57,.2);
    box(part,brass,.45,-.32,1.8*k,.33,.22,.21,0,true)
   }
   box(part,steel,.5,-h*.61,0,.89,.6,1.5);
   for(let j=0;j<4;j++)box(part,co,.32+j*.1,h*.56,.05,.046,.16,2.54)
  }
  let pivot=tag(group(root),'Arm'+s+'.Elbow');hinge(pivot,0,0,0,2.53);arms.at(-1).pivot=pivot;
  for(let [y,r,h,c] of [[.42,2.54,.78,co],[.94,2.63,.28,fire],[1.53,2.31,.97,dam],[2.6,2.67,1.25,orange],[3.44,2.52,.37,co],[3.91,1.72,.63,bone],[4.7,1.18,1.52,iron]]){
   cyl(hammer,c,0,y,0,r,h,10,0,c===fire)
  }
  for(let j=0;j<10;j++){let g=at(hammer,j*pi/5,2.44);box(g,co,0,2.4,0,.74,2.11,.5);box(g,brass,0,2.4,.28,.35,1.33,.19,0,true)}
 }
 // Thermal pot and pouring metal, paired by the same geometry in Plant C.
 const furnace=tag(group(hall,0,36,0),'Crucible.Load');makePot(furnace);const melt=tag(group(hall),'Crucible.Melt');
 for(let i=0;i<36;i++){
  let g=at(melt,2*pi*i/36,5.5);cyl(g,i%3?0xff601b:0xffbe36,0,8,0,.43+.27*(i%4),14+(i%5),7,0,true,.6);
  rock(g,0xff632b,0,1.83,0,2.4,.95,3)
 }
 const flare=new T.PointLight(0xff6222,0,45);hall.add(flare);flare.position.set(0,16,0); 
 // Dynamic floor indicators follow the actual hit test.
 function markerCol(g,c,rad){
  let b=group(g);circle(b,c,rad,.24,.08);circle(b,c,rad-.43,.06,.08);
  let base=disk(b,rad,c,.18);base.position.y=.07;
  for(let k=0;k<4;k++){let h=at(b,k*pi/2,rad);box(h,c,0,.09,0,.21,.09,1.54,0,true)}
  return b
 }
 const target=markerCol(fx,fire,4.5),reticle=markerCol(fx,brass,4.5);
 const sweep=group(fx),hiWarn=group(fx),loWarn=group(fx);
 for(let [obj,h,r1,r2] of [[hiWarn,2.95,27,41],[loWarn,.33,8,29]]){
  for(let j=0;j<36;j++){
   let a=j*pi/36,g=at(obj,a);
   box(g,fire,0,h,(r1+r2)*.5,.15,.08,r2-r1,0,true)
  }
  band(obj,brass,r2-.46,r2,h+.06,h+.06,pi,0,true,60)
 }
 const lane=group(sweep);bevel(lane,co,0,0,0,1.85,1.25,1);box(lane,fire,0,.8,0,1.07,.29,.99,0,true);
 const shock=group(fx);
 for(let i=0;i<32;i++){
  let g=at(shock,i*pi/16);
  for(let k=0;k<10;k++){
   let r=8+3.36*k,r2=r+3.36;
   beam(g,sky,V(.73*Math.sin(i+k),.26+Zero.deck({x:0,z:r}),r),V(.73*Math.sin(i+k+1),.26+Zero.deck({x:0,z:r2}),r2),.17,.1,true)
  }
 }
 for(let r of [9,15,21,27,31,36,40])circle(shock,sky,r,.14,.28+Zero.deck({x:0,z:r}));
 function ripple(){
  let g=group(fx),verts=new Float32Array(129*6),idx=[];
  for(let j=0;j<128;j++){let n=j*2;idx.push(n,n+1,n+2,n+1,n+3,n+2)}
  let gg=new T.BufferGeometry(),xyz=new T.BufferAttribute(verts,3);gg.setAttribute('position',xyz);gg.setIndex(idx);
  let m=new T.Mesh(gg,new T.MeshBasicMaterial({color:0xff7b28,side:T.DoubleSide,transparent:true,opacity:.85}));
  m.frustumCulled=false;g.add(m);
  let crest=group(g);circle(crest,0xffec9a,1,.026,0);
  function update(r){
   g.visible=r>=K.ring.origin&&r<=K.ring.end;if(!g.visible)return;
   for(let j=0;j<=128;j++)for(let i=0;i<2;i++){
    let a=j*pi/64,l=r+(i?1:-1)*K.ring.halfWidth;
    xyz.setXYZ(j*2+i,Math.sin(a)*l,Zero.deck({x:l,z:0})+(i?.21:.48),Math.cos(a)*l)
   }
   xyz.needsUpdate=true;crest.scale.set(r,1,r);crest.position.y=Zero.deck({x:r,z:0})+.56
  }
  return update
 }
 const rings=[ripple(),ripple()];
 const wind=group(fx);circle(wind,brass,8.6,.4,.25);circle(wind,fire,9.35,.21,.26);
 const impact=group(fx);circle(impact,fire,1,.11,.06);
 const suits=[],bugs=[],bots=[],traces=[];
 for(let i=0;i<4;i++){
  let g=group(motion),color=[0x56ffdf,0xffd467,0xb6a0ff,0x87dfff][i];
  circle(g,color,1.46,.19,.13);bevel(g,ivory,0,1.41,0,.94,1,.69,.17);bevel(g,co,0,1.54,-.52,.78,1.14,.43,.11);
  bevel(g,color,0,1.59,-.77,.58,.48,.11,.03,0,true);cyl(g,white,0,2.34,0,.5,.85,8);bevel(g,ink,0,2.31,.35,.85,.42,.38,.12);
  let legs=[];
  for(let s of [-1,1]){
   let b=group(g,s*.24,1,0);legs.push(b);box(b,steel,0,-.43,0,.37,.91,.38);box(b,co,0,-.87,.06,.4,.31,.61);
   box(g,color,s*.58,1.66,0,.31,.56,.54);box(g,steel,s*.58,1.34,.34,.31,.31,.86)
  }
  suits.push({g,legs})
 }
 for(let j=0;j<30;j++){
  let o=enemies[j%2].clone();o.scale.setScalar(1.07);motion.add(o);o.visible=false;bots.push(o)
 }
 for(let j=0;j<5;j++){
  let g=group(motion),mark=markerCol(fx,pink,2.55);
  box(g,0xbd79f5,0,0,0,1.8,1.8,1.8,0,true);
  bugs.push({g,mark})
 }
 for(let i=0;i<10;i++){let o=single(motion,cube,lime,0,0,0,.08,.08,1,true);traces.push(o)}
 flush();
 function pose(s,t,overview=false){
  let a=s.action,k=a.kind,clock=s.t-a.start,u=clamp(clock/(a.time||1),0,1),
    dropping=k==='drop',won=s.finished==='won',held=k==='clamp',wet=!s.opt.dry;
  water.visible=wet;drainsLit.visible=wet;water.material.uniforms.clock.value=t;
  lamps.forEach((o,i)=>o.visible=i===s.phase-1);
  water.material.uniforms.flash.value=k==='flood'?.19+.49*u+.12*Math.sin(t*10):k==='current'?1:0;
  shock.visible=k==='current'||(k==='flood'&&u>.68&&Math.sin(t*14)>0);shock.rotation.y=t*.21;
  wind.visible=k==='wave'||k==='double';wind.rotation.y=t;
  rings.forEach((fn,j)=>fn(k==='front'&&j<a.count?Zero.waveR(a,s.t,j):-1));
  shutter.position.y=s.opt.sealed||won?0:s.door?8:2.7;bar.material.color.setHex(s.opt.sealed?lime:s.door&&Math.sin(t*20)>0?ivory:fire);
  for(let {p,s:q,jaw} of jaws){jaw.position.y=held&&Zero.dist(p,a)<3.4?1.35:0;jaw.position.x=q*(jaw.position.y?1.76:2.3)}
  let open=held||s.phase===3||['open','shift'].includes(k)||won||dropping;
  for(let b of shields){b.position.y=open?1.22:0;b.scale.y=open?.32:1}
  heart.rotation.y=t*.35;let crush=won?1:dropping?clamp((u-.63)/.22,0,1):0;
  if(won&&!s.cast)crush=.37;turn.scale.y=1-.79*crush;turn.position.y=1.84*crush;
  furnace.visible=dropping||won&&s.cast>0;furnace.position.y=won?5.5:Math.max(5.5,35-45*u*u);melt.visible=crush>.1&&s.cast>0;melt.scale.y=1-.55*crush;
  flare.intensity=(s.cast?crush:0)*(1500+300*Math.sin(t*13));
  let press=['press','second','aim'].includes(k),moving=press||held;
  let aim=Zero.theta(a),side=a.side||1,angle=moving?aim-side*.49*Math.max(.44,Math.min(1,18/Zero.rad(a))):k==='sweep'?a.angle+pi*u:Math.sin(t*.39)*.095;
  let targetAngle=angle;
  if(!overview&&s.t>0){
   let err=Math.atan2(Math.sin(targetAngle-turn.rotation.y),Math.cos(targetAngle-turn.rotation.y));
   let w=clamp(1-Math.exp(-14*Math.max(0,s.t-(turn.userData.t||0))),0,1);
   if(k==='sweep'||k==='clamp'||(press&&u>.74))w=1;
   angle=turn.rotation.y+err*w
  }
  turn.userData.t=s.t;turn.rotation.y=angle;
  for(let {root,up,fore,pivot,hammer,s:q} of arms){
   let x=q*10.2,y=4.3+Math.sin(t*1.27+q)*.6,z=4.3+q*1.91;
   if((moving&&q===side)||['wave','double','front','flood','current'].includes(k)){
    let flood=!moving,stay=k==='front'||k==='current',phase=held||stay?1:clamp(u*1.8,0,1),drop=held||stay?1:Math.pow(clamp((u-.76)/.24,0,1),2);
    let tx=flood?q*8:a.x*Math.cos(angle)-a.z*Math.sin(angle),tz=flood?7:a.x*Math.sin(angle)+a.z*Math.cos(angle);
    x=lerp(x,tx-q*5,phase);z=lerp(z,tz,phase);y=lerp(y,lerp(11,held?.85:flood?.2:Zero.deck(a)+.04,drop),phase);
   }
   if(!overview&&s.t>0&&clock<.34&&!held&&k!=='second'&&k!=='front'&&k!=='current'&&hammer.userData.rest){
    let l=clamp(clock/.34,0,1),r=hammer.userData.rest;
    x=lerp(r[0],x,l);y=lerp(r[1],y,l);z=lerp(r[2],z,l)
   }else hammer.userData.rest=[x,y,z];
   let A=V(0,0,0),B=V(x*.47,6.26+.18*y,z*.52),C=V(x,y-6.9,z);pivot.position.copy(B);
   function connect(o,v,w){let d=w.clone().sub(v);o.position.copy(v);o.scale.x=d.length();o.quaternion.setFromUnitVectors(X,d.normalize())}
   connect(up,A,B);connect(fore,B,C);hammer.position.set(x,y-11,z);hammer.rotation.y=t*.37;
  }
  target.visible=press&&clock>=a.tracking;reticle.visible=press&&!target.visible;
  for(let g of [target,reticle]){g.position.set(a.x,Math.max(.26,Zero.deck(a)+.05),a.z);g.scale.setScalar(k==='aim'?6/4.5:1);g.rotation.y=t*.67}
  hiWarn.visible=k==='high';loWarn.visible=k==='low';hiWarn.rotation.y=loWarn.rotation.y=a.angle;
  sweep.visible=k==='sweep';sweep.rotation.y=a.angle+pi*u;lane.position.set(0,a.high?3.94:1.1,a.high?34:18.5);lane.scale.z=a.high?14:21;
  let f=s.splash[0];impact.visible=!!f&&!f.flood;
  if(f){impact.position.set(f.x,Math.max(.27,Zero.deck(f)+.11),f.z);impact.scale.setScalar(f.r*(1.1-f.life))}
  suits.forEach(({g,legs},i)=>{let p=s.team[i];g.visible=!!p&&!s.finished;if(!g.visible)return;
   g.position.set(p.x,Zero.deck(p)+.13+Zero.height(p,s.t),p.z);g.rotation.y=Zero.theta(p)+pi;g.rotation.z=p.hp?0:1.43;
   legs.forEach((b,j)=>b.rotation.x=p.hp&&s.t>5?.58*Math.sin(t*12+j*pi):0)
  });
  bots.forEach((g,i)=>{let p=s.ground[i];g.visible=!!p;if(!p)return;g.position.set(p.x,Zero.deck(p)+.11,p.z);
   let q=Zero.near(s.team,p);g.rotation.y=Math.atan2(q.x-p.x,q.z-p.z)
  });
  bugs.forEach(({g,mark},i)=>{let p=s.air[i];g.visible=!!p;mark.visible=false;if(!p)return;
   g.position.set(p.x,p.y,p.z);g.rotation.y=t;
   mark.visible=p.mode==='lock'||p.mode==='dive';if(mark.visible)mark.position.set(p.tx,.34+Zero.deck({x:p.tx,z:p.tz}),p.tz)
  });
  traces.forEach((g,i)=>{let f=s.rays[i];g.visible=!!f;if(!f)return;
   let st=V(f.x,Zero.deck(f)+1.6,f.z),ed=V(f.tx,f.ty??5,f.tz);
   if(f.emp){let u=1-f.life/.45;g.position.copy(st.lerp(ed,u));g.position.y+=Math.sin(u*pi)*10;g.scale.setScalar(.86);g.material.color.setHex(sky)}
   else {g.position.copy(st.clone().lerp(ed,.5));g.lookAt(ed);g.scale.set(.082,.09,st.distanceTo(ed));g.material.color.setHex(lime)}
  })
  if(overview)return;
  let r=cam.position.length();
  sectors.forEach((g,i)=>{g.visible=r<42||g.position.dot(cam.position)<430});
  lobby.visible=r<42||cam.position.z<25;gate.visible=r<42||cam.position.z>-25;roof.visible=cam.position.y<23&&r<45;
 }
 return {hall,cam,pose,tags,sectors,water,machine,deck,gate,roof,motion,fx,bugs,suits,furnace,shutter,bar}
}
function makePot(g){
 cyl(g,iron,0,4.2,0,4,8,12,0,false,1.27);
 for(let y of [.75,3.3,6.37,8.06])cyl(g,y===3.3?orangeZero():steel,0,y,0,4.47+.13*y,.66,12);
 for(let i=0;i<12;i++){let h=group(g);h.rotation.y=i*pi/6;box(h,ink,0,4.27,4.63,1.42,6.52,.72,[.14,0,0]);box(h,hot,0,4.28,5.05,.58,5.21,.18,[.14,0,0],true)}
 cyl(g,0xff7624,0,8.45,0,4.89,.35,24,0,true);
 cyl(g,0xffde63,0,8.69,0,4.24,.16,24,0,true);
 function orangeZero(){return 0xe76a24}
}
