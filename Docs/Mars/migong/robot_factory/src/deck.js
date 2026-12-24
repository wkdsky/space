// Right handed floor coordinates, Y up. Geometry assembled once per layout and batched by shape.
function makeDeck(canvas){
 const T=THREE,F=Flow,pi=Math.PI,scene=new T.Scene(),cam=new T.OrthographicCamera(-1,1,1,-1,.1,240);
 let renderer;
 if(canvas){try{
  let gl=canvas.getContext('webgl2',{alpha:false,antialias:true});
  if(!gl)return null;
  renderer=new T.WebGLRenderer({canvas,context:gl,antialias:true})
 }catch(_){return null}
 renderer.setPixelRatio(Math.min(1.6,devicePixelRatio||1));
 renderer.shadowMap.enabled=true;renderer.shadowMap.type=T.PCFShadowMap;renderer.shadowMap.autoUpdate=false;
 }else renderer={shadowMap:{}};
 scene.background=new T.Color(0x101822);
 const light=new T.DirectionalLight(0xfff1d7,1.95);
 light.position.set(12,29,5);light.target.position.set(28,0,17);light.castShadow=true;
 Object.assign(light.shadow.camera,{left:-33,right:33,top:29,bottom:-29,near:.2,far:88});
 light.shadow.mapSize.set(2048,2048);light.shadow.bias=-.00023;light.shadow.normalBias=.024;
 const rim=new T.DirectionalLight(0xaad6ff,.85);rim.position.set(6,4,-7);
 scene.add(light,light.target,rim,new T.HemisphereLight(0xe2f4ff,0x7e8399,1.56));
 const metal=new T.MeshStandardMaterial({roughness:.74,metalness:.16}),flat=new T.MeshBasicMaterial();
 const geo={b:new T.BoxGeometry(),c:new T.CylinderGeometry(.5,.5,1,12),o:new T.CylinderGeometry(.5,.5,1,8).rotateY(pi/8),r:new T.TorusGeometry(.43,.064,6,20).rotateX(pi/2)};
 const iron=0x354458,black=0x172432,rubber=0x0b1420,edge=0x6d8597,white=0xc8d4d7,gold=0xf39929,mint=0x76ffdf,blue=0x4edcff;
 let tag='Hall.Outer',bin={},base=new T.Matrix4(),d=new T.Object3D(),id=new T.Matrix4();
 const col=new Map(),color=c=>{if(!col.has(c))col.set(c,new T.Color(c));return col.get(c)};
 function add(key,x,y,z,w,h,l,c,ry=0,rz=0,rx=0){
  d.position.set(x,y,z);d.scale.set(w,h,l);d.rotation.set(rx,ry,rz,'YXZ');d.updateMatrix();
  (bin[key]??=[]).push([new T.Matrix4().multiplyMatrices(base,d.matrix),color(c),tag])
 }
 const box=(...a)=>add('b',...a),glow=(...a)=>add('b+',...a),cyl=(x,y,z,w,h,c)=>add('c',x,y,z,w,h,w,c),
 ring=(x,y,z,w,c)=>add('r+',x,y,z,w,w,w,c);
 function slab(x,y,z,w,h,l,c,cut=.15){
  box(x,y,z,w-cut*2,h,l,c);box(x,y,z,w,h*.998,l-cut*2,c);
  for(let i of [-1,1])for(let j of [-1,1])box(x+i*(w/2-cut),y,z+j*(l/2-cut),cut*1.41,h*.999,cut*1.41,c,pi/4)
 }
 function flush(group,custom=null,reuse=false){
  for(let [key,records] of Object.entries(bin)){
   let mesh=reuse&&group.children.find(x=>x.name===key);
   if(mesh&&mesh.instanceMatrix.count<records.length){mesh.dispose();group.remove(mesh);mesh=null}
   if(!mesh){mesh=new T.InstancedMesh(geo[key[0]],custom||(key.endsWith('+')?flat:metal),reuse?Math.max(100,records.length*2):records.length);
    mesh.name=key;mesh.castShadow=mesh.receiveShadow=!custom&&!reuse&&!key.endsWith('+');mesh.frustumCulled=false;group.add(mesh)}
   mesh.count=records.length;if(!custom&&!reuse)mesh.userData.tags=records.map(r=>r[2]);
   for(let i=0;i<records.length;i++){mesh.setMatrixAt(i,records[i][0]);mesh.setColorAt(i,records[i][1])}
   mesh.instanceMatrix.needsUpdate=true;mesh.instanceColor.needsUpdate=true
  }
  bin={};base=id
 }
 const layer=()=>{let g=new T.Group();scene.add(g);return g},fixed=layer(),moving=layer(),ghostLayer=layer(),hall=layer();
 function clear(g){g.children.forEach(o=>o.dispose());g.clear()}
 function floor(){
  let m=document.createElement('canvas'),u=48;m.width=F.W*u;m.height=F.H*u;
  let c=m.getContext('2d');c.scale(u,u);c.fillStyle='#283744';c.fillRect(0,0,F.W,F.H);
  let seed=1,rnd=()=>((seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296);
  for(let y=0;y<F.H;y+=3.4)for(let x=-((Math.floor(y/3.4)%2)*2.8);x<F.W;x+=5.6){
   let g=Math.floor(rnd()*6);c.fillStyle='rgb('+(48+g)+','+(64+g)+','+(77+g)+')';c.fillRect(x+.017,y+.017,5.566,3.366);
   c.fillStyle='#68798877';c.fillRect(x+.05,y+.042,5.5,.016);
   for(let p of [.16,5.44])for(let q of [.16,3.24]){c.fillStyle='#1b2933a6';c.fillRect(x+p,y+q,.058,.058)}
   c.fillStyle='#202f3e66';c.fillRect(x+2.6,y+.12,.4,.045)
  }
  for(let i=0;i<52000;i++){c.fillStyle=i%2?'#aec1c609':'#05071212';c.fillRect(rnd()*56,rnd()*34,rnd()*.1,.025)}
  c.strokeStyle='#bb9856';c.lineWidth=.08;c.strokeRect(.11,.11,F.W-.22,F.H-.22);
  for(let i=1;i<F.W;i++)for(let z of [.14,33.86]){c.fillStyle='#f4d38a';c.fillRect(i,z,.033,(i%5?.14:.32)*(z>1?-1:1))}
  for(let i=1;i<F.H;i++)for(let x of [.14,55.86]){c.fillStyle='#f4d38a';c.fillRect(x,i,(i%5?.14:.32)*(x>1?-1:1),.033)}
  c.fillStyle='#a1b8c526';c.font='bold 1.25px sans-serif';c.fillText('H  0 2    /    N O C T I S',2,32.7);
  let tex=new T.CanvasTexture(m);tex.colorSpace=T.SRGBColorSpace;tex.anisotropy=4;
  let fl=new T.Mesh(new T.PlaneGeometry(F.W,F.H),new T.MeshStandardMaterial({map:tex,roughness:.95}));
  fl.rotation.x=-pi/2;fl.position.set(28,0,17);fl.receiveShadow=true;scene.add(fl);
  box(28,-.63,17,57,1.2,35,black);
  for(let i=0;i<4;i++){
   base=new T.Matrix4().makeRotationY(-i*pi/2).setPosition(...[[0,0,0],[56,0,0],[56,0,34],[0,0,34]][i]);
   let w=i%2?34:56;
   box(w/2,.04,-.32,w+.65,.26,.64,iron);box(w/2,.24,-.64,w+1,.45,.14,edge);
   for(let j=0;j<w;j+=2){
    box(j+1,.22,-.32,1.9,.1,.51,black);
    if(j%6===0){box(j,.56,-.64,.58,1.17,.64,iron);glow(j,1.16,-.63,.39,.05,.36,mint)}
    for(let l=-.65;l<.81;l+=.34)box(j+1+l,.29,-.32,.13,.05,.43,gold,-.36)
   }
  }flush(hall)
 }
 if(canvas)floor();
 function buildMachine(m){
  tag='Device.'+m.id+'.'+m.k;
  let [cw,ch]=F.dims(m),w=F.D[m.k].w,h=F.D[m.k].h,k=m.k,out=F.output(m),c=F.colors[k],is=F.table(m);
  base=new T.Matrix4().makeRotationY(-m.r*pi/2).setPosition(m.x+cw/2,0,m.y+ch/2);
  slab(0,.14,0,w-.1,.26,h-.12,black,.22);
  slab(0,.33,0,w-.22,.14,h-.28,edge,.19);
  slab(0,.43,0,w-.34,.1,h-.36,iron,.16);
  for(let s of [-1,1]){
   box(0,.46,s*(h/2-.14),w-.84,.1,.08,c);
   for(let t of [-1,1]){box(s*(w/2-.31),.45,t*(h/2-.32),.31,.17,.3,black);cyl(s*(w/2-.31),.56,t*(h/2-.32),.12,.07,edge)}
  }
  for(let o of [false,true]){
   let n=o?F.D[k].out:F.spec(m).inputs.length;
   for(let j=0;j<n;j++){
    let z=(n===1?Math.floor((h-1)/2):Math.round((h-1)*j/(n-1)))-(h-1)/2,x=(o?1:-1)*(w/2-.12);
    box(x,.33,z,.31,.52,.79,black);box(x,.62,z,.32,.09,.76,edge);glow(x,.68,z,.15,.04,.48,o?c:blue)
   }
  }
  if(k==='B'){
   slab(0,.65,0,1.93,.28,1.81,black);slab(0,.9,.15,1.2,.42,1.02,gold);
   for(let a of [-.86,.86])for(let b of [-.8,.8]){cyl(a,.94,b,.31,.97,white);cyl(a,.7,b,.42,.43,iron);cyl(a,1.46,b,.38,.24,gold)}
   for(let a of [-.8,.8])box(a,1.59,0,.47,.28,2.16,gold);
   slab(0,1.57,-.48,2.26,.39,.76,c);box(0,1.79,-.47,1.19,.06,.46,black);
   for(let i=-3;i<4;i++)box(i*.15,1.85,-.47,.062,.07,.38,edge);
   glow(0,1.56,-.085,.98,.08,.04,mint)
  }else if(k==='K'){
   for(let a of [-1,1]){
    slab(a*.91,.8,0,.51,.68,1.24,white,.09);box(a*.91,1.15,-.19,.34,.05,.58,iron);glow(a*.91,1.17,.37,.26,.07,.11,blue)
   }
   cyl(0,.67,0,1.4,.33,black);cyl(0,.92,0,1.12,.23,c);cyl(0,1.13,0,.9,.26,black);ring(0,1.28,0,.83,blue);cyl(0,1.29,0,.35,.07,0xb7fbff);
   glow(0,.82,.63,.5,.08,.09,blue)
  }else if(k==='P'){
   for(let a of [-.42,.42]){
    box(0,.69,a,2.13,.28,.54,black);
    for(let i=-1;i<=1;i++){let x=i*.72;box(x,.94,a,.57,.33,.53,c,.16);cyl(x,1.14,a,.38,.16,black);cyl(x,1.24,a,.2,.08,white)}
    box(0,.86,a*1.72,1.87,.08,.08,white)
   }
  }else if(k==='W'){
   for(let a of [-.48,.48])box(0,.74,a,2.21,.29,.22,black);
   for(let i=-1;i<2;i++){
    let x=i*.79;slab(x,.91,0,.53,.69,1.2,i?0xeb7040:iron,.1);
    add('c',x,1.24,0,.63,.43,.63,black,0,pi/2)
   }
   add('c',0,1.24,0,.36,2.53,.36,white,0,pi/2);box(0,1.48,0,.56,.13,.35,gold);
   for(let a of [-.78,.78])glow(a,1.57,0,.17,.054,.22,0xffae68)
  }else if(k==='U'){
   let tint=F.colors[out]||mint;
   add('o',0,.63,0,2.5,.34,2.48,black);cyl(0,.86,0,1.85,.25,edge);cyl(0,1.08,0,1.6,.26,black);
   ring(0,1.2,0,1.52,c);ring(0,1.21,0,.87,tint);
   for(let i=0;i<6;i++){
    let a=i*pi/3;
    box(Math.sin(a)*1.02,1.17,Math.cos(a)*1.02,.62,.88,.44,iron,a);
    box(Math.sin(a)*1.02,1.65,Math.cos(a)*1.02,.56,.17,.44,0xae8ce0,a);
    glow(Math.sin(a)*1.26,1.33,Math.cos(a)*1.26,.3,.085,.046,c,a)
   }
   if(['J','Z','E'].includes(out))weapon(0,1.54,0,out,.8);
   else{add('o',0,1.44,0,.77,.4,.77,tint);glow(0,1.68,0,.38,.07,.38,mint)}
  }else{
   let t=F.robot(k);
   add('o',0,.54,0,h-.68,.17,h-.68,black);cyl(0,.67,0,h-1,.12,iron);ring(0,.76,0,h-1.15,c);
   for(let a of [-1,1]){
    box(0,.6,a*(h/2-.37),4.55,.27,.35,black);
    for(let j=0;j<5;j++)box(a*(.88+j*.25),.75,a*(h/2-.37),.13,.08,.3,gold,.42);
    box(-a*1.48,.76,a*(h/2-.37),1.26,.09,.31,white);
    let x=a*2.18,z=-a*.85;
    cyl(x,.76,z,.89,.53,black);cyl(x,1.02,z,.68,.26,gold);
    box(x,1.53,z,.39,1.01,.43,gold,0,-a*.21);add('c',x+.11*a,2.04,z,.49,.55,.49,iron,0,0,pi/2);
    box(x-a*.46,2.27,z,1.34,.33,.39,gold,0,-a*.33);box(x-a*1.1,2.25,z,.26,.66,.29,black);glow(x-a*1.1,1.9,z,.19,.09,.2,blue)
   }
   for(let s of [-1,1])for(let j of (t===2?[-1.3,-.45,.45,1.3]:t?[-1,0,1]:[-1,1])){
    let x=j*(t?.83:.57),z=s*(.75+t*.15);
    if(t){box(x,1.07,z*.81,.3+.08*t,.32,.84,edge,-j*s*.28);box(x+j*.1,.98,z,.36+.05*t,.45,.36,black);box(x+j*.1,1.23,z,.3,.1,.3,c)}
    else add('c',x,1.02,z,.6,.4,.6,rubber,0,0,pi/2)
   }
   slab(0,1.24,0,1.62+t*.28,.73,1.18+t*.16,c);slab(.17,1.75,0,1.03,.4,.95,white);
   box(.65,1.75,0,.14,.23,.79,black);glow(.73,1.75,0,.05,.13,.54,mint);
   for(let j=0;j<4;j++)box(-.58-j*.11,1.64,0,.06,.06,.49,black);
   if(t===0)weapon(.48,2.07,0,'J',.83);
   else {weapon(.44,1.74,-.72,t===1?'J':'Z',1);weapon(.44,1.74,.72,t===1?'Z':'E',1)}
  }
  base=id
 }
 function weapon(x,y,z,k,f){
  let c=F.colors[k];
  box(x-.24*f,y,z,.72*f,.38*f,.45*f,iron);box(x-.27*f,y+.22*f,z,.54*f,.12*f,.42*f,c);
  for(let i of (k==='J'?[-1,1]:[0]))add('c',x+.4*f,y,z+i*.09*f,(k==='J'?.14:.29)*f,1.13*f,(k==='J'?.14:.29)*f,edge,0,pi/2);
  for(let i=0;i<(k==='E'?4:1);i++)box(x+(.84-i*.23)*f,y,z,.1*f,.34*f,.33*f,c);
  glow(x+.98*f,y,z,.064*f,.17*f,.18*f,c)
 }
 let profiles={},signature='',dirty=true,then=-1,clock=-1;
 function profile(s,e,cs){
  let points=e.path.map(([x,z])=>[x+.5,z+.5]),n=points.length;
  function port(m,o,i){let p=F.ports(F.find(s,m),o)[i];return p.p.map((a,j)=>a+.5+F.dirs[p.dir][j]*.5)}
  let a=port(e.a,true,e.i),b=port(e.b,false,e.j);
  const corners=F.corners(e.path).map(p=>e.path.indexOf(p));
  let lows=[0,n-1,...corners,...cs.filter(c=>c.bottom===e.id).map(c=>c.below)];
  let peaks=cs.filter(c=>c.top===e.id).map(c=>[c.above,Math.min(1.87,...lows.filter(i=>i<c.above).map(i=>c.above-i)),Math.min(1.87,...lows.filter(i=>i>c.above).map(i=>i-c.above))]);
  function at(t){
   let i=Math.max(0,Math.min(n-1,Math.floor(t))),p=points[i],q=t<0?a:t>=n-1?b:points[i+1],f=t<0?-2*t:t>=n-1?(t-i)*2:t-i,y=.29;
   for(let [mid,l,r] of peaks){
    let x=Math.abs(t-mid),len=t<mid?l:r;
    if(x<=len)y=Math.max(y,.29+1.12*(.5+.5*Math.cos(Math.max(0,x-.38)/(len-.38)*pi)))
   }
   return [p[0]+(q[0]-p[0])*f,y,p[1]+(q[1]-p[1])*f]
  }
  return {at,peaks}
 }
 function belt(s,e){
  tag='Belt.'+e.id;
  let {at,peaks}=profiles[e.id],n=e.path.length;
  for(let i=-1;i<n;i++){
   let t=i<0?-.5:i,u=i===n-1?i+.5:i+1,[x,y,z]=at(t),[X,Y,Z]=at(u),a=Math.atan2(z-Z,X-x),sideX=Math.sin(a),sideZ=Math.cos(a);
   let count=peaks.some(([v,l,r])=>v-l<u&&v+r>t)?9:1;
   for(let j=0;j<count;j++){
    let l=at(t+(u-t)*j/count),r=at(t+(u-t)*(j+1)/count);
    let x=(l[0]+r[0])/2,y=(l[1]+r[1])/2,z=(l[2]+r[2])/2,L=Math.hypot(...r.map((p,k)=>p-l[k])),pitch=Math.asin((r[1]-l[1])/L);
    box(x,y-.083,z,L+.025,.18,.77,black,a,pitch);
    box(x,y+.023,z,L+.014,.043,.59,iron,a,pitch);
    for(let k of [-1,1]){
     box(x+sideX*k*.353,y+.002,z+sideZ*k*.353,L+.026,.17,.086,y>.3?gold:edge,a,pitch);
     if(y>.3)glow(x+sideX*k*.354,y+.096,z+sideZ*k*.354,L+.01,.024,.036,0xffda78,a,pitch)
    }
   }
   for(let j=0;j<Math.round((u-t)*4);j++){
    let [x,y,z]=at(t+j*.25+.125);box(x,y+.049,z,.058,.036,.56,y>.31?white:edge,a)
   }
   if(i>=0&&i<n-1&&i%2===0){
    let [x,y,z]=at(i+.48);
    for(let k of [-1,1])glow(x+sideX*k*.10,y+.084,z+sideZ*k*.1,.265,.02,.047,y>.3?0xffea9d:0x98ceda,a+k*.5)
   }
  }
  for(let p of e.path.filter((v,i)=>{
   let prev=at(i?i-1:-.5),next=at(i<n-1?i+1:n-.5);
   return prev[0]!==next[0]&&prev[2]!==next[2]
  })){
   let x=p[0]+.5,z=p[1]+.5;add('o',x,.248,z,.93,.27,.93,black);cyl(x,.39,z,.65,.04,edge);cyl(x,.426,z,.49,.05,iron)
  }
  for(let i=0;i<n;i++){
   let [x,y,z]=at(i);if(i%2===0&&y<.3)box(x,.092,z,.52,.18,.52,iron)
  }
  for(let [v,l,r] of peaks)for(let s of [-1,1]){
   let [x,y,z]=at(v+s*.68),[X,,Z]=at(v);
   for(let k of [-1,1]){
    let a=x+(X===x?.34:0)*k,b=z+(Z===z?.34:0)*k;
    box(a,(y-.067)/2,b,.115,y-.067,.115,iron);box(a,.11,b,.169,.2,.17,gold);glow(a,y-.29,b,.124,.09,.124,0xffb348)
   }
  }
 }
 function refresh(s){
  let key=s.nodes.map(m=>[m.id,m.x,m.y,m.k,m.r,F.output(m)].join()).join('|')+':'+s.belts.map(e=>[e.id,e.a,e.i,e.b,e.j,...F.corners(e.path)].join()).join('|');
  if(key===signature)return;
  clear(fixed);signature=key;profiles={};let cs=F.bridges(s);
  for(let e of s.belts){profiles[e.id]=profile(s,e,cs);belt(s,e)}
  for(let m of s.nodes)buildMachine(m);
  flush(fixed);renderer.shadowMap.needsUpdate=true;dirty=true
 }
 const mask=new T.DataTexture(new Uint8Array(64*4),8,8,T.RGBAFormat);
 const holo=new T.ShaderMaterial({transparent:true,depthTest:false,depthWrite:false,uniforms:{map0:{value:mask},origin:{value:new T.Vector2()}},
 vertexShader:'varying vec3 pos; varying float shade;void main(){vec4 p=modelMatrix*instanceMatrix*vec4(position,1.);pos=p.xyz;shade=.50+.5*max(0.,dot(normalize(mat3(instanceMatrix)*normal),normalize(vec3(-.5,1.,.24))));gl_Position=projectionMatrix*viewMatrix*p;}',
 fragmentShader:'varying vec3 pos; varying float shade;uniform vec2 origin; uniform sampler2D map0;void main(){vec2 uv=(floor(pos.xz-origin)+.5)/8.;float v=texture2D(map0,uv).r;gl_FragColor=vec4(mix(vec3(.15,1.,.56),vec3(1.,.18,.2),v)*shade,.62);}'});
 let ghostKey='';
 function ghost(m,cells){
  let k=m?[m.x,m.y,m.r,m.k,F.output(m),cells.map(p=>+p.bad).join('')].join('/'):'';
  if(k===ghostKey)return;ghostKey=k;dirty=true;clear(ghostLayer);
  if(!m)return;
  holo.uniforms.origin.value.set(m.x,m.y);
  for(let {p,bad} of cells)mask.image.data[(p[0]-m.x+8*(p[1]-m.y))*4]=bad?255:0;
  mask.needsUpdate=true;buildMachine(m);flush(ghostLayer,holo)
 }
 function draw(s,force=false){
  if(!renderer.domElement.width)return;
  let now=performance.now(),time=s.time+(s.acc||0);
  if(!dirty&&!force&&(clock===time||now-then<33))return;
  then=now;dirty=false;clock=time;moving.children.forEach(q=>q.count=0);
  let f=Math.min(1,(s.ticks%F.BELT+(s.acc||0)/F.DT)/F.BELT);
  for(let e of s.belts){
   let path=profiles[e.id];if(!path)continue;
   for(let i=0;i<e.q.length;i++)if(e.q[i]){
    let k=e.q[i],t=i+(i<e.q.length-1&&!e.q[i+1]?f:0),[x,y,z]=path.at(t),c=F.colors[k];
    box(x,y+.122,z,.48,.086,.46,black);
    if('KN'.includes(k)){cyl(x,y+.256,z,.405,.21,c);cyl(x,y+.381,z,.27,.062,black);glow(x,y+.417,z,.18,.04,.11,c)}
    else if('WJZE'.includes(k)){
     box(x,y+.26,z,.38,.2,.4,c);for(let j of [-1,1])box(x+.052,y+.37,z+.079*j,.39,.084,.07,black);
     glow(x-.13,y+.417,z,.08,.04,.28,c)
    }else if('PV'.includes(k)){for(let j of [-1,1]){box(x+j*.115,y+.26,z,.175,.215,.39,c);box(x+j*.115,y+.396,z,.14,.076,.2,iron)}}
    else{box(x,y+.275,z,.414,.245,.415,c);box(x,y+.406,z,.14,.045,.423,iron)}
   }
  }
  for(let m of s.nodes){
   let [w,h]=F.dims(m),x=m.x+w/2,z=m.y+h/2,k=m.k;
   if(m.on&&m.active){
    if(k==='U'||k==='K')for(let a of [0,pi])glow(x+.57*Math.cos(a+time*3),1.34,z+.57*Math.sin(a+time*3),.105,.12,.11,mint);
    if(k==='B')box(x,1.18+.23*Math.sin(time*3.5),z,.97,.18,.85,white);
    if(F.table(m))for(let j of [-1,1]){
     let a=-m.r*pi/2,p=1.08*j,q=-j*.85;
     glow(x+p*Math.cos(a)+q*Math.sin(a),1.76,z+q*Math.cos(a)-p*Math.sin(a),.13,.18+.15*Math.sin(time*17),.13,mint)
    }
   }
  }
  flush(moving,null,true);renderer.render(scene,cam)
 }
 let viewport='';
 function view(w,h,k,x,z,a,b){
  if(viewport!==w+','+h){renderer.setSize(w,h,false);viewport=w+','+h}
  Object.assign(cam,{left:-w/(2*k),right:w/(2*k),top:h/(2*k),bottom:-h/(2*k)});
  cam.position.set(x+90*Math.sin(a)*Math.cos(b),90*Math.sin(b),z+90*Math.cos(a)*Math.cos(b));
  cam.lookAt(x,0,z);cam.updateProjectionMatrix();dirty=true
 }
 const ray=new T.Raycaster(),pos=new T.Vector2();
 function pick(x,y){
  let r=canvas.getBoundingClientRect();
  ray.setFromCamera(pos.set(2*(x-r.x)/r.width-1,1-2*(y-r.y)/r.height),cam);
  let hit=ray.intersectObjects(fixed.children,false)[0];
  return hit?hit.object.userData.tags[hit.instanceId].split('.'):null
 }
 // Headless export shares the geometry generator and the bridge profile with the playable panel.
 if(!canvas)return s=>{
  refresh(s);
  let parts={},geometries={},mat=new T.Matrix4(),cc=new T.Color(),raw=a=>Array.from(a.array);
  for(let o of fixed.children){
   let g=o.geometry,a=g.attributes;
   geometries[g.id]={position:raw(a.position),normal:raw(a.normal),tri:g.index?raw(g.index):null,tex:null,rgb:null};
   for(let j=0;j<o.count;j++){
    o.getMatrixAt(j,mat);o.getColorAt(j,cc);
    let k=['Workshop',o.userData.tags[j],o.material===flat?'lit':'mat',-1,1].join('|');
    (parts[k]??=[]).push([g.id,...cc.toArray(),...mat.toArray()])
   }
  }
  return {parts,geometries,textures:{}}
 };
 return {refresh,view,draw,ghost,pick}
}
