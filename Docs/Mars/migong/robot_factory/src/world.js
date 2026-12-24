const $=x=>document.getElementById(x),T=THREE,V=(...v)=>new T.Vector3(...v),pi=Math.PI, Y=V(0,1,0),X=V(1,0,0),Z=V(0,0,1),clamp=T.MathUtils.clamp,lerp=T.MathUtils.lerp;
let seed=2375;function rd(){seed=seed*16807%2147483647;return seed/2147483647}
const world=new T.Scene(),camera=new T.PerspectiveCamera(44,1,.14,1500),canvas=$('world');
let R;
try{R=new T.WebGLRenderer({canvas,antialias:true,powerPreference:'high-performance'})}catch(e){$('load').textContent="请在支持 WebGL 的桌面浏览器中打开，并启用硬件加速。";throw e}
R.setPixelRatio(Math.min(devicePixelRatio,1.7));R.shadowMap.enabled=true;R.shadowMap.type=T.PCFSoftShadowMap;R.shadowMap.autoUpdate=false;
world.background=new T.Color(0x16232c);world.fog=new T.FogExp2(0x233846,.00115)
const hemi=new T.HemisphereLight(0xffeee2,0x91afcf,1.57);world.add(hemi);
let sun=new T.DirectionalLight(0xffebca,2.54);sun.position.set(-175,310,132);sun.castShadow=true;
Object.assign(sun.shadow.camera,{left:-266,right:266,top:241,bottom:-245,near:4,far:800});sun.shadow.mapSize.set(2048,2048);sun.shadow.normalBias=.09;sun.shadow.bias=-.00015;world.add(sun);R.shadowMap.needsUpdate=true;
let rim=new T.DirectionalLight(0x88d6ff,1.27);rim.position.set(43,28,-80);world.add(rim);
function group(parent=world,x=0,y=0,z=0){let g=new T.Group();parent.add(g);g.position.set(x,y,z);return g}
let env=group(),main=group(),player=group(),areas=[group(),group(),group(),group()],walls=[],roof=group(),chunks=new Map(),cube=new T.BoxGeometry(),geos={},mt=new T.MeshStandardMaterial({roughness:.9,metalness:.1}),flat=new T.MeshBasicMaterial(),frost=0x67e7ff,hot=0xffb547,white=0xe0e1cf,red=0xf95d3b,iron=0x243645,slate=0x485865,coal=0x14202b,steel=0x889999,amber=0xe89635,mint=0x60fbd7;
const colors=[0xffb447,0x58e2ff,0x7bf6bf,0xff8051],hex=c=>'#'+c.toString(16).padStart(6,'0');
let dum=new T.Object3D();
function inst(g,geo,c,px,py,pz,w,h,d,rot,on=false){
let name=g.id+'_'+geo.id+'_'+Number(on);
if(!chunks.has(name))chunks.set(name,{g,geo,on,list:[]});
dum.position.set(px,py,pz);dum.scale.set(w,h,d);dum.rotation.set(0,0,0);
if(rot){if(rot.isQuaternion)dum.quaternion.copy(rot);else if(Array.isArray(rot))dum.rotation.set(...rot);else dum.rotation.y=rot}
dum.updateMatrix();chunks.get(name).list.push([dum.matrix.clone(),c]);
}
function box(g,c,x,y,z,w,h,d,r,l){inst(g,cube,c,x,y,z,w,h,d,r,l)}
function cyl(g,c,x,y,z,rad,h,n=10,r,lit=false,k=1){let key=n+'_'+k;if(!geos[key])geos[key]=new T.CylinderGeometry(k,1,1,n);inst(g,geos[key],c,x,y,z,rad,h,rad,r,lit)}
function beam(g,c,a,b,r=.15,h=r,on=false,pipe=false){
let p=a.clone().lerp(b,.5),dir=b.clone().sub(a),len=dir.length(),q=new T.Quaternion().setFromUnitVectors(pipe?Y:Z,dir.normalize());
if(pipe)cyl(g,c,p.x,p.y,p.z,r,len,8,q,on);else box(g,c,p.x,p.y,p.z,r,h,len,q,on)}
function flush(){chunks.forEach(({g,geo,on,list})=>{let m=new T.InstancedMesh(geo,on?flat:mt,list.length);list.forEach(([mx,c],i)=>{m.setMatrixAt(i,mx);m.setColorAt(i,new T.Color(c))});m.castShadow=!on;m.receiveShadow=!on;m.computeBoundingSphere();g.add(m)});chunks.clear()}
let rockG=new T.DodecahedronGeometry(1,0);rockG.computeVertexNormals();
function rock(g,c,x,y,z,w,h,d,r=[rd()*.24,rd()*pi,rd()*.24]){inst(g,rockG,c,x,y,z,w,h,d,r)}
function single(p,geo,c,x,y,z,sx,sy,sz,on=false){let m=new T.Mesh(geo,on?new T.MeshBasicMaterial({color:c}):new T.MeshStandardMaterial({color:c,roughness:.8}));p.add(m);m.position.set(x,y,z);m.scale.set(sx,sy,sz);return m}
let halos=[];function glow(g,x,y,z,c,size=3){halos.push([g,V(x,y,z),new T.Color(c),size])}
function glows(){
let ps=[],cs=[],ss=[];for(let [g,p,c,s] of halos){ps.push(...g.localToWorld(p).toArray());cs.push(c.r,c.g,c.b);ss.push(s)}
let geo=new T.BufferGeometry();geo.setAttribute('position',new T.Float32BufferAttribute(ps,3));geo.setAttribute('col',new T.Float32BufferAttribute(cs,3));geo.setAttribute('psize',new T.Float32BufferAttribute(ss,1))
let mat=new T.ShaderMaterial({vertexShader:'attribute vec3 col;attribute float psize; varying vec3 colr; void main(){vec4 vp=modelViewMatrix*vec4(position,1.);colr=col;gl_Position=projectionMatrix*vp;gl_PointSize=clamp(1050.*psize/-vp.z,1.,220.);}',fragmentShader:'varying vec3 colr;void main(){float d=max(0.,1.-length(gl_PointCoord-.5)*2.);gl_FragColor=vec4(colr, pow(d,3.)*.46);}',transparent:true,blending:T.AdditiveBlending,depthWrite:false});
let obj=new T.Points(geo,mat);obj.renderOrder=3;world.add(obj);return obj}
function table(g,txt,x,y,z,w,h,bg='#192930',fg='#ddecdf',ang=0){
let cv=document.createElement('canvas');cv.width=768;cv.height=Math.round(768*h/w);let c=cv.getContext('2d');c.fillStyle=bg;c.fillRect(0,0,768,cv.height);c.font='bold '+Math.round(Math.min(cv.height*.74,740/txt.length*1.1))+'px sans-serif';c.textAlign='center';c.textBaseline='middle';c.fillStyle=fg;c.fillText(txt,384,cv.height*.54);let tx=new T.CanvasTexture(cv);tx.colorSpace=T.SRGBColorSpace;let m=new T.Mesh(new T.PlaneGeometry(w,h),new T.MeshBasicMaterial({map:tx}));m.position.set(x,y,z);m.rotation.y=ang;g.add(m);return m}


const data=[
['A','深脉采矿场','上层','西南角地面散放 10 枚电磁爆弹','零件','原矿斗','绞盘梯脚 天车引桥 西侧分拨台 破碎机引桥 矿井门岗',[[0,0,100],[-24,0,78],[-35,2.5,65],[-43,7,45],[-75,13,5],[-75,13,-26],[-106,22,-30],[-137,24,-36],[-156,32,-60],[-124,40,-75],[-124,40,-100]],[1,3,4,6,8,10]],
['B','冷热调温站','上层','手动转阀，排空总装厅积水','零件','调温罐','岔轨哨 进水阶梯 东侧分拨台 冷媒检修台 导热门岗',[[0,0,100],[24,0,78],[35,2.5,65],[43,7,45],[75,13,5],[75,13,-26],[103,20,-30],[121,21,-36],[129,24,-59],[105,26,-75],[105,26,-100]],[1,3,4,6,8,10]],
['D','机件装配厂','下层','检测灯报错，自动封住地面供机闸','零件','零件匣','下行梯台 轴承仓 机件分拨台 转运闸 总装门岗',[[0,0,100],[-36,-5,110],[-62,-5,100],[-85,-12,77],[-108,-13,68],[-136,-19,77],[-167,-19,56],[-167,-19,24]],[1,2,4,5,6,7]],
['C','双炉精炼厂','下层','分别击断两条链，母机余血 25% 时落炉','零件','钢坯束','回空弯桥 配重路口 铸钢分拨台 除尘塔基 炉前门岗',[[0,0,100],[36,-5,110],[62,-5,100],[85,-11,81],[110,-16,66],[136,-16,74],[175,-22,55],[175,-22,19]],[1,2,4,5,6,7]]
];
const design=[
 {w:150,d:99,grade:4,army:[2,3,4,6,8,10],in:null,out:[42,-17],story:'双井取矿，破碎筛分后装入敞口矿斗，送往 B。矿场停产后，调温站只能消耗在途矿和库存。'},
 {w:112,d:73,grade:2,army:[2,3,4,5,6,7],in:[-28,-13],out:[27,-13],story:'冷热两路夹套调节碎矿温度。均温后的炉料密封装罐，再送往 C。断料时精炼厂先消耗缓冲仓。'},
 {w:102,d:69,grade:1,army:[2,2,4,5,5,6],in:[23,-13],out:[-23,-13],story:'把分来的钢坯切削成传动件，装入小匣，经独立货管下送井底机件库。这里停产后，C 把余量转入钢材库。'},
 {w:128,d:85,grade:3,army:[2,3,4,5,7,8],in:[34,-41],out:[-33,-16],story:'每罐炉料轧成 4 根钢坯。分流闸将一部分送往 D，余下经独立货管直送钢材库。'}
];
const routes=data.map(([id,name,level,benefit,drop,goods,titles,ps,idx],i)=>{
 let p=ps.map(x=>V(...x)),lens=[0];for(let j=1;j<p.length;j++)lens.push(lens[j-1]+p[j-1].distanceTo(p[j]));
 return {...design[i],i,id,name,level,benefit,drop,goods,p,idx,lens,total:lens.at(-1),g:areas[i],color:colors[i],nodes:idx.map((j,k)=>({i,k,j,p:p[j],d:lens[j],title:k===5?name:titles.split(' ')[k],major:k===5,initial:design[i].army[k]}))}
});
const hub=V(0,0,100),lift=V(0,-5,-9),keyP=V(0,10,-23);
const ports=[V(-25,-5,5),V(25,-5,5)],deep=group(),transport=group(),transit=group(),bore=V(0,-64,-4),relayHue=0xf65e9b;
const chain=[routes[0],routes[1],routes[3],routes[2]], [A,B,C,D]=chain;
const steelStore=V(52,-61,-48),kitStore=V(-52,-61,-48);
const junction=group(),bulk=group(),stockroom=group(),hangers=group(transport),launchPads=[],shipments=[];
function locate(a,d,offset=0){
let j=1;while(j<a.p.length-1&&a.lens[j]<d)j++;let u=a.p[j-1],b=a.p[j],p=u.clone().lerp(b,clamp((d-a.lens[j-1])/(a.lens[j]-a.lens[j-1]),0,1)),v=b.clone().sub(u).normalize();p.x+=offset*v.z;p.z-=offset*v.x;return [p,v]}
function surf(a,d,off=0){
 let [p]=locate(a,d,off),j=1;while(j<a.p.length-1&&a.lens[j]<d)j++;
 let x=a.p[j-1],z=a.p[j],h=Math.hypot(x.x-z.x,x.z-z.z),t=h*(d-a.lens[j-1])/(a.lens[j]-a.lens[j-1]),span=a.spans[j-1];
 p.y=lerp(x.y,z.y,clamp((t-span.start)/span.run,0,1));return p
}
// Recessed light strips, chamfered ceramic shells and dark expansion joints.
const ivory=0xcbd9d4,gun=0x203141,ink=0x0d202c,blueGrey=0x364d5d,platinum=0x90a4ab;
const plates={};
function bevel(g,c,x,y,z,w,h,d,k=.5,rot=0,lit=false){
 let key=[w,d,k].join(',');
 if(!plates[key]){
  let l=w/2,r=d/2,t=Math.min(k,l*.9,r*.9);
  let contour=new T.Shape();
  let points=[[-l+t,-r],[l-t,-r],[l,-r+t],[l,r-t],[l-t,r],[-l+t,r],[-l,r-t],[-l,-r+t]];
  for(let [i,p] of points.entries())i?contour.lineTo(...p):contour.moveTo(...p);
  contour.closePath();
  let geo=new T.ExtrudeGeometry(contour,{depth:1,bevelEnabled:false,steps:1});
  geo.rotateX(-pi/2);geo.translate(0,-.5,0);plates[key]=geo
 }
 inst(g,plates[key],c,x,y,z,1,h,1,rot,lit)
}
function strip(g,c,p,q,w=.15){
 beam(g,ink,p,q,w*2.6,w*2.1);
 beam(g,c,offset(p,0,w*1.16,0),offset(q,0,w*1.16,0),w,w*.52,true)
}
function sleeve(g,c,p,q,r){
 let d=q.clone().sub(p),l=d.length();d.normalize();beam(g,c,p,q,r,r,false,true);
 for(let j=0;j<=Math.ceil(l/7);j++){
  let v=p.clone().lerp(q,j/Math.ceil(l/7));
  beam(g,ink,v.clone().addScaledVector(d,-.19),v.clone().addScaledVector(d,.19),r*1.18,r*1.18,false,true)
 }
}
function spurPlan(a){
 let pts=a===A?[[-24,-47,7.5],[8.5,-45,7.5]]:a===B?[[-14,-36,7.5],[14,-36,7.5]]:a===C?[[-20,-41,8.2],[8.2,-41,10]]:[[-6,-39,8.3],[14.8,-38,8.3]];
 return pts.map(([x,z,h])=>({x,z,h}))
}
function spur(a,id){return a.spurs[id<0?0:1]}
function spurPoint(a,id,f){
 let {x,z,h}=spur(a,id),zz=lerp(-10,z,f);
 return offset(a.p.at(-1),x,.1+h*clamp((-zz-14)/12,0,1),zz)
}
function buildPost(a,g,id){
 let {x,z,h}=spur(a,id),c=a.color;
 let p=V(x,0,-14),q=V(x,h,-26),r=V(x,h,z),pad=r.clone().add(a.p.at(-1));
 let post=register(pad,3.82,a.id+'_G'+(id<0?1:2),'guard',mkRect(pad,3.82,3.82,1.55));
 road(g,p,q,3.48,c,false,null,'post_stairs',a);
 road(g,q,r,3.48,c,false,null,'post_bridge',a,null,post);
 let f=group(g,x,h,z);
 for(let i of [-1,1]){
  let s=x+i*1.8;
  beam(g,iron,V(s,-.2,-14),V(s,h-.61,-26),.36,.83);
  beam(g,iron,V(s,h-.56,-26),V(s,h-.56,z),.42,.79);
  beam(g,c,V(s,h-.36,-26),V(s,h-.36,z),.49,.1,true);
  box(f,gun,i*3.28,.58,0,.53,1.47,3.13);
  box(f,ivory,i*3.29,1.28,0,.68,.32,3.29);
  box(f,c,i*3.56,.89,0,.08,.18,2.63,0,true);
  box(f,ink,i*2.82,1.08,-2,.43,2.34,.53);
  box(f,frost,i*2.82,2.46,-2,.33,.6,.37,0,true);
 }
 for(let xx of [-2.67,2.67])for(let zz of [-2.16,2.16]){
  box(f,gun,xx,-h*.5,zz,.46,h,.52);
  box(f,ivory,xx,-h+.89,zz,.82,1.78,.84);
 }
 bevel(f,gun,0,-.62,0,7.74,1.18,7.74,1.55);
 bevel(f,c,0,-.2,0,7.81,.16,7.81,1.55,0,true);
 bevel(f,plateTint(),0,-.055,0,7.64,.14,7.64,1.55);
 box(f,iron,0,.71,-3.35,4.5,1.45,.42);box(f,ivory,0,1.43,-3.35,4.73,.19,.54);
 function plateTint(){return 0x3e5762}
}
function finishFactory(a,g){
 let w=a.w*.5,c=a.color,d=a.d;
 let rear=-d+1.4;
 // Segmented load-bearing hull. A dark gap separates each cassette.
 for(let side of [-1,1]){
  let n=Math.ceil((w-10)/8.2),ld=(w-10)/n;
  for(let j=0;j<n;j++){
   let x=side*(10+(j+.5)*ld);
   bevel(g,j%4?0x839298:ivory,x,-1.55,-.72,ld-.28,2.28,1.56,.42);
   box(g,ink,x,-1.32,.07,ld*.72,.71,.13);
   if(j%3===0)box(g,c,x,-1.32,.16,ld*.58,.2,.13,0,true);
   else for(let k=-2;k<=2;k++)box(g,steel,x+k*.7,-1.36,.17,.22,.53,.14,[0,0,.39]);
   box(g,gun,x,-3,-.23,ld-.46,.32,1.32);
   if(j%2===0)box(g,c,x,.08,-2.35,ld*.72,.078,.16,0,true)
  }
  for(let k=0;k<Math.floor(d/9);k++){
   let z=-6-9*k;
   box(g,blueGrey,side*w,-1.31,z,.86,2.48,8.47);
   box(g,k%3?platinum:ivory,side*(w+.45),-1.27,z,.16,1.62,7.77);
   box(g,c,side*(w+.55),-1.31,z,.19,.22,4.91,0,true);
   if(k%2===0){box(g,gun,side*(w-1.16),1.59,z,.67,3.25,.95);box(g,ivory,side*(w-1.16),3.42,z,.88,.65,1.12);box(g,c,side*(w-1.16),3.83,z,.89,.25,1.14,0,true)}
  }
  for(let x=4.8;x<w-4;x+=6.4){
   box(g,0x2f444e,x*side,.01,-4.1,.075,.036,5.35);
   for(let zz of [-4,-14])box(g,platinum,x*side,.069,zz,.41,.062,.15)
  }
  // Twin shoulder frames and status fins give the airlock a consistent silhouette.
  let x=7.3*side;
  bevel(g,ink,x,3.36,-3.1,2.39,6.72,3.45,.64);
  bevel(g,ivory,x,3.77,-3.1,2.47,4.56,3.53,.66);
  box(g,gun,x,3.84,-1.31,1.28,4.39,.23);
  box(g,c,x,3.71,-1.15,.28,3.73,.18,0,true);
  beam(g,gun,V(x,5.98,-3),V(x*1.37,0,-3),.89,1.83);
  beam(g,ivory,V(x,6.7,-3),V(x*1.35,1.1,-3),.81,1.88);
  for(let xx of [-1,1])box(g,frost,x+.88*xx,6.66,-1.38,.36,.46,.35,0,true);
  let s=side*(w-9);
  for(let k=0;k<2;k++){
   let y=4.9+k*1.36;
   sleeve(g,side===1&&k?c:steel,V(s,y,rear),V(side*12,y,rear),.48)
  }
  for(let j=0;j<4;j++){
   let xx=side*lerp(10,w-11,j/3);
   bevel(g,blueGrey,xx,3.63,rear,2.47,7.3,2.51,.49);
   box(g,c,xx,7.46,rear,2.14,.4,2.24,0,true)
  }
 }
 bevel(g,gun,0,7.57,-3,18.23,2.97,4.22,.85);
 bevel(g,ivory,0,9.15,-3,18.59,.59,4.61,.85);
 bevel(g,c,0,9.54,-3,15.4,.22,3.89,.77,0,true);
 table(g,a.id+'   /   '+a.name,0,7.57,-.84,13.93,2.33,'#11232f',hex(c));
 for(let x of [-7.65,7.65])for(let k=0;k<3;k++)box(g,ivory,x,7.07+.41*k,-.79,1.04,.2,.17,0,true);
 // Armour, cooling collars and optical gates vary by process.
 let h=a.local;
 for(let [x,z] of [a.out,a.in].filter(Boolean)){
  for(let k of [-1,1]){
   let zz=z+3.9;
   box(h,ivory,x+k*4.06,6,zz,1.12,9.44,1.3);
   box(h,ink,x+k*4.06,6,zz+.7,.63,8.1,.12);
   box(h,c,x+k*4.06,7,zz+.81,.21,4.9,.11,0,true)
  }
 }
 if(a===A){
  for(let [x,z] of [[-32,-49],[2,-41]]){
   for(let k of [-1,1])for(let j of [-1,1]){
    beam(h,gun,V(x+7.9*k,.4,z+8*j),V(x+3.93*k,28.5,z+4.2*j),1.06,1.02);
    beam(h,ivory,V(x+7.6*k,2,z+8.35*j),V(x+4.3*k,26,z+4.84*j),.78,.54)
   }
   for(let [y,r] of [[1.62,10.9],[7.7,8.6],[28.9,5.23]]){cyl(h,ink,x,y,z,r,.86,12);cyl(h,c,x,y+.46,z,r+.07,.19,12,0,true)}
   for(let k of [-1,1]){box(h,ivory,x+k*3.71,31,z,1.31,6,6.3);box(h,c,x+k*3.71,34.26,z,1.33,.27,4.3,0,true)}
  }
 }else if(a===B){
  for(let k=0;k<12;k++){
   let ang=k*pi/6;
   box(h,k%3?ivory:gun,8.08*Math.sin(ang),7.3,-19+8.08*Math.cos(ang),1.1,10.9,1.2,ang);
   box(h,k%2?frost:0xff704a,8.73*Math.sin(ang),7.3,-19+8.73*Math.cos(ang),.31,7.9,.18,ang,true)
  }
 }else if(a===C){
  for(let x of [0,17]){
   for(let j=0;j<10;j++){
    let ang=j*pi/5;
    box(h,j%2?ivory:platinum,x+Math.sin(ang)*6.5,12.85,-38+6.5*Math.cos(ang),3.75,3.1,.87,ang);
    box(h,gun,x+Math.sin(ang)*6.97,12.85,-38+6.97*Math.cos(ang),2.6,.61,.12,ang)
   }
   for(let y of [17.8,21.6,25.7])cyl(h,c,x,y,-38,3.78,.28,12,0,true)
  }
 }else{
  for(let [i,r] of a.rotors.entries()){
   if(!r.range)continue;
   let m=r.o;
   for(let k of [-1,1]){
    cyl(m,ivory,k*1.36,6,2,1.18,.29,12,[0,0,pi/2]);
    cyl(m,mint,k*1.58,6,2,.64,.2,12,[0,0,pi/2],true);
    beam(m,ivory,V(k*.98,.64,0),V(k*.98,5.8,2),.42,1.27);
    beam(m,ivory,V(k*.79,6,2.6),V(k*.79,4.3,6.88),.49,.94)
   }
  }
 }
}

function terrain(){
cyl(env,0x14232b,0,-82,0,315,5,36);
for(let i=0;i<490;i++){
let x=rd()*444-222,z=rd()*376-188,H=rd()*5;rock(env,[0x303540,0x243744,0x44373b,0x33393d][i%4],x,-79+rd()*2,z,6+rd()*19,5+H,6+rd()*18)}
const palette=[0x854231,0x995237,0x72392e,0xbb6842,0x633733,0x874538,0x643c34];
for(let i=0;i<50;i++){
let a=2*pi*i/50,rx=Math.sin(a),rz=Math.cos(a),x=rx*(312+rd()*11),z=rz*(270+rd()*13),h=65+rd()*27;
let g=group();walls.push({g,rx,rz});for(let j=0;j<5;j++){
let u=j*.25,hh=lerp(-72,h,u),f=1+rd()*.08;rock(g,palette[(i+j*2)%7],x*f,hh,z*f,33+rd()*13,37+rd()*22,33+rd()*11,[rd()*.15,a+rd()*.5,rd()*.1]);
}
for(let j=0;j<3;j++){let f=.91+rd()*.08;rock(g,palette[(i+j)%7],x*f,h*(.2+rd()*.7),z*f,27,5+rd()*6,23,[.06,a,0])}
rock(env,0x5a3933,x*1.01,-64,z*.96,46,34,40);
rock(roof,0x633d35,x*.73,97,z*.75,83,19+rd()*9,82)
}
rock(roof,0x352a2c,0,117,0,327,33,300);
for(let i=0;i<95;i++){let x=rd()*422-211,z=rd()*380-190;cyl(roof,0x57352c,x,92,z,rd()*1.2+1,rd()*12+6,5,undefined,false,.06)}
for(let i=0;i<5;i++)for(let j=-1;j<=1;j++){
let x=(i-2)*73,z=j*72;beam(roof,iron,V(-207,75,z),V(207,75,z),1,.9);box(roof,hot,x,74.4,z,5,.4,1,0,true)}
}
function mesa(g,p,r,ice=false){
let [x,y,z]=p.toArray(),top=y-1.35;
for(let j=0;j<3;j++){let pct=j/3,Y=lerp(top,-78,pct),h=(top+78)/3;
cyl(g,ice?[0x435260,0x3b454e,0x303847][j]:[0x9d563d,0x784534,0x513539][j],x,Y-h*.49,z,r*(1.1+pct*.5),h+1,9,.21*j,false,.89)
}
for(let i=0;i<13;i++){let a=rd()*pi*2;rock(g,ice?0x637b86:[0x874932,0xc27247,0xa75636][i%3],x+Math.cos(a)*r,top-rd()*4-6,z+Math.sin(a)*r,r*.36,3+rd()*2.4,r*.39)}
}
// Separate rock seed prevents scenery changes from changing the command simulation.
let landSeed=4069;
function grit(){landSeed=landSeed*16807%2147483647;return landSeed/2147483647}
const outcrops=group(env);
const ochre=[0x753e31,0x854735,0x96563f,0x643832],clay=[0x713b2c,0x9d5339,0x89462e,0xac684b],shale=[0x3b4753,0x35414c,0x53616a,0x414a57];
function seam(g,p,rx,rz,drop,dx=0,dz=0,pal=ochre){
 let last=p.clone(),prev=1;
 for(let i=0;i<4;i++){
  let t=[.16,.37,.73,1][i],r=[1.12,1.42,1.57,1.98][i]*(.94+.1*grit());
  let now=offset(p,dx*t,-drop*t,dz*t);
  let va=Array.from({length:10},(_,j)=>{
   let ang=(j+.28)*pi/5,k=.95+grit()*.11;
   return [rx*Math.sin(ang)*k,rz*Math.cos(ang)*k]
  }),points=[];
  let mk=(x,z,y,r,center)=>V(x*r+center.x,y+center.y,z*r+center.z);
  function face(a,b,c){points.push(...a.toArray(),...b.toArray(),...c.toArray())}
  for(let j=0;j<10;j++){
   let a=va[j],b=va[(j+1)%10],u=mk(...a,.19,prev,last),v=mk(...b,.19,prev,last),
   w=mk(...b,-.2,r,now),x=mk(...a,-.2,r,now);
   face(u,x,w);face(u,w,v);face(u,v,offset(last,0,.19,0));face(w,x,offset(now,0,-.2,0))
  }
  // Orient the two faces per flank using a cross product against the outward normal.
  let mesh=new T.BufferGeometry();mesh.setAttribute('position',new T.Float32BufferAttribute(points,3));mesh.computeVertexNormals();
  let m=new T.Mesh(mesh,new T.MeshStandardMaterial({color:pal[i],side:T.DoubleSide,roughness:1,flatShading:true}));
  m.castShadow=m.receiveShadow=true;g.add(m);
  last=now;prev=r*.96
 }
}
function ledge(g,p,r,ox=0,oz=0,style=0){
 let pal=style===1?shale:style===2?clay:ochre;
 let top=offset(p,0,-1.68,0),dx=ox*r,dz=oz*r;
 let depth=p.y+78;
 seam(g,top,r*.94,r*.91,depth,dx,dz,pal);
 for(let j=0;j<7;j++){
  let ang=j*pi*.286,k=.77+.22*grit(),h=1.6+grit()*2.9;
  rock(g,pal[j%4],p.x+Math.sin(ang)*r*k+(p.y===13?Math.sign(p.x)*1.9:0),p.y-2.55-h,p.z+Math.cos(ang)*r*k,r*(.28+grit()*.42),h,r*.51,[.16*grit(),ang,.09])
 }
 terraces.push({p,r,drift:[dx,dz],style:['hematite','shale','ochre'][style],base:-78});
}
// Lower canyon shelves form stepped skirts along the outer walls.
function bedrock(){
 for(let q of [-1,1]){
  for(let [x,y,z,w,d,style] of [[46,-16,128,35,24,0],[96,-23,111,38,25,1],[155,-31,89,38,24,2],[186,-34,43,49,27,1],[207,-38,-18,38,47,0],[148,-26,-125,72,54,0],[189,-18,-174,57,49,2],[76,-5,-191,60,30,0]]){
   seam(outcrops,V(x*q,y,z),w,d,y+79,8*q,6,[ochre,shale,clay][style])
  }
  for(let j=0;j<26;j++){
   let t=j/25,x=q*(26+186*t),h=8+grit()*8;
   rock(outcrops,t<.5?0x7d4636:0x64443e,x,-21-t*18-h,130-t*38+grit()*18,10+7*grit(),h,21,[0,grit()*pi,.1])
  }
 }
}
function footing(g,p,r,a,j){
 let k=a.idx.indexOf(j),q=Math.sign(p.x);
 if(a.i<2&&(j===2||j>=6&&j<=7)){
  // Upper routes overhang the lower halls. Suspend these from the roof instead of blocking C/D.
  let upperRig=group(g,...p.toArray());upperRig.name='Hanger_'+a.id+'_'+j;
  for(let sign of [-1,1]){
   let off=V(sign*r*.57,-1.33,sign*r*.63),edge=off.clone().multiplyScalar(1.4);edge.y=-1.85;
   beam(upperRig,gun,V(0,-1.68,0),edge,.69,.69);
   beam(upperRig,platinum,edge,V(edge.x*1.31,90-p.y,edge.z*1.26),.115,.115,false,true);
   box(upperRig,amber,edge.x,-1.74,edge.z,.95,.75,.94)
  }
  return
 }
 let size=r*(k<0?1.2:k===5?.88:1.21);
 ledge(g,p,k===2&&a.i<2?9.7:k===1&&a.i<2?8.4:size,q*.22,k===5?-1:a.i<2&&j>=8?-7:.5,a===D||a===A&&j===3?1:(j%2?2:0))
}
// Only low peripheral runs and the final ridge at the mine touch a continuous slope.
const embankments=[];
function abut(e,a){
 let g=a.g,pal=a.i===2?shale:clay;
 let count=Math.ceil(e.run/6.4);
 for(let i=0;i<count;i++){
  let t=(i+.5)/count,p=e.lo.clone().lerp(e.hi,t),r=4.6+grit()*1.6;
  let top=offset(p,0,-1.83-5.5*Math.abs(e.rise/e.run),0);
  embankments.push({span:e.id,top,r});
  let h=top.y+76;
  let base=offset(top,0,-h,0);
  if(a.i<2)base.z-=h*.79;
  else base.z+=7;
  let mid=top.clone().lerp(base,.45);
  for(let [u,v,rx,rz,k] of [[base,mid,r*1.73,r*1.81,0],[mid,top,r*1.22,r*1.09,1]]){
   let drop=u.distanceTo(v),rot=new T.Quaternion().setFromUnitVectors(Y,v.clone().sub(u).normalize());
   let center=u.clone().lerp(v,.5);
   cyl(g,pal[(i+k)%4],...center.toArray(),rx,drop+.42,8,rot,false,.79)
  }
  for(let sign of [-1,1]){
   let at=top.clone().addScaledVector(e.normal,sign*3.25);
   rock(g,pal[(i+2)%4],at.x,at.y-2.17,at.z,2.37,2.03,3.57,[0,grit()*pi,.13]);
  }
 }
}
function pier(g,p,w=1.2){let [x,y,z]=p.toArray(),h=y+78;
 if(y>0&&Math.abs(x)>=109&&z<18&&z>-65){
  for(let sign of [-1,1]){
   let anchor=offset(p,w*sign,-1.27,4.91*sign);
   beam(g,iron,offset(p,0,-1.5,0),anchor,.64,.64);
   beam(g,steel,anchor,V(x+sign*(w+2.3),89,z+sign*9),.23,.23,false,true);
   box(g,amber,anchor.x,y-.8,anchor.z,.88,1.1,.88)
  }
  return
 }
 for(let dx of [-w,w]){box(g,iron,x+dx,y-1-h/2,z,.58,h,1.2);for(let j=0;j<h-4;j+=7)beam(g,slate,V(x+dx,y-1-j,z),V(x-dx,y-8-j,z),.32,.38)}
box(g,amber,x,y-2,z,2*w+1,.7,1.5)}
function deck(g,p,r,plate=slate,trim=amber){
let {x,y,z}=p;cyl(g,iron,x,y-.88,z,r,1.45,8,pi/8);cyl(g,plate,x,y-.1,z,r,.2,8,pi/8);cyl(g,trim,x,y-.48,z,r+.04,.22,8,pi/8);
for(let j=0;j<8;j++){let a=j*pi/4;box(g,steel,x+Math.sin(a)*r*.83,y+.014,z+Math.cos(a)*r*.83,r*.5,.04,.17,a);box(g,iron,x+Math.sin(a)*r*.72,y+.02,z+Math.cos(a)*r*.72,r*.25,.045,.15,a)}
}
// Footprints use clockwise coordinates in the horizontal XZ plane.
// All finished platform surfaces and all road mouths are generated from this registry.
const surfaces=new Map(),sockets=[],terraces=[],traces=[],footId=p=>p.toArray().map(x=>x.toFixed(4)).join(',');
function register(p,r,id,kind='deck',rect=null){
 const key=footId(p);
 let existing=surfaces.get(key);if(existing)return existing;
 let polygon=rect||Array.from({length:8},(_,j)=>{let a=pi/8+j*pi/4;return p.clone().add(V(Math.cos(a)*r,0,Math.sin(a)*r))});
 let obj={id:id||'J'+String(surfaces.size+1).padStart(3,'0'),kind,center:p.clone(),radius:r,polygon};
 surfaces.set(key,obj);return obj
}
function rDeck(a,j){
 let i=a.idx.indexOf(j);return j===0?12:i===5?12:i===2?10.5:i>=0?8.4:j===5&&a.i<2?5.25:3.9
}
for(let a of routes){
 a.spans=[];a.p.forEach((p,j)=>{let k=a.idx.indexOf(j);register(p,rDeck(a,j),j===0?'H':k<0?a.id+'_J'+j:k===5?a.id:a.id+(k+1),j===0?'base':k<0?'turn':k===5?'gate':'outpost')})
}
const crossroads=V(0,-5,5);
register(lift,9,'LIFT');register(keyP,6,'KEY');register(crossroads,4,'CROSS');
ports.forEach((p,i)=>register(p,9,'P'+(i+1),'patrol'));
function mkRect(p,rx,rz,cut,yaw=0){
 let s=rx,t=rz,k=cut;
 return [[-s+k,-t],[s-k,-t],[s,-t+k],[s,t-k],[s-k,t],[-s+k,t],[-s,t-k],[-s,-t+k]].map(([x,z])=>V(x,0,z).applyAxisAngle(Y,yaw).add(p));
}
// Intersection of a finite-width exit strip with the actual polygon, including corner hits.
function mouth(surface,origin,d,side,half){
 if(!surface)return {run:0,edge:[-half,half].map(x=>origin.clone().addScaledVector(side,x))};
 let poly=surface.polygon.map(p=>{let v=p.clone().sub(origin);return [v.dot(side),v.dot(d)]});
 let xs=[-half,half,...poly.map(v=>v[0]).filter(x=>x>-half&&x<half)].sort((a,b)=>a-b).filter((t,j,a)=>!j||t-a[j-1]>1e-6);
 let hits=xs.map(x=>{
  let best=-Infinity;
  poly.forEach(([a,b],j)=>{let [m,n]=poly[(j+1)%poly.length];
    if(x<Math.min(a,m)-1e-6||x>Math.max(a,m)+1e-6)return;
    best=Math.max(best,Math.abs(a-m)<1e-7?Math.max(b,n):lerp(b,n,(x-a)/(m-a)))
  });
  if(!isFinite(best)||best<-.0001)throw Error('Invalid socket '+surface.id);
  return Math.max(0,best)
 });
 let run=Math.max(...hits)+.22;
 let edge=xs.map((x,j)=>origin.clone().addScaledVector(side,x).addScaledVector(d,hits[j]));
 return {edge,run}
}
function fillet(g,edge,q,side,col){
 let shoulder=edge.map(p=>q.clone().addScaledVector(side,p.clone().sub(q).dot(side))),pos=[];
 for(let j=1;j<edge.length;j++){
  let A=edge[j-1],B=edge[j],C=shoulder[j],D=shoulder[j-1];
  for(let [a,b,c] of [[A,B,C],[A,C,D]]){
   let f=b.clone().sub(a).cross(c.clone().sub(a)).y;
   for(let p of f<0?[a,c,b]:[a,b,c])pos.push(...p.toArray())
  }
 }
 let geo=new T.BufferGeometry();geo.setAttribute('position',new T.Float32BufferAttribute(pos,3));geo.computeVertexNormals();
 let panel=new T.Mesh(geo,new T.MeshStandardMaterial({color:0x73838a,side:T.DoubleSide,roughness:.86}));panel.receiveShadow=true;g.add(panel);
 for(let j of [0,edge.length-1]){
  let offsetIn=side.clone().multiplyScalar(j?-.085:.085);
  let a=edge[j].clone().add(offsetIn),b=shoulder[j].clone().add(offsetIn);
  for(let y of [.48,1.02])beam(g,y===.48?steel:col,offset(a,0,y,0),offset(b,0,y,0),.084,.086);
  beam(g,gun,offset(a,0,-.18,0),offset(b,0,-.18,0),.13,.34)
 }
}
function road(g,p,b,width,col,small=false,pipe=null,role='path',site=null,first=null,last=null){
 let vx=b.x-p.x,vz=b.z-p.z,yr=b.y-p.y,len=Math.hypot(vx,vz),a=Math.atan2(vx,vz),s=V(vz/len,0,-vx/len),f=V(vx/len,0,vz/len);
 let base=site?site.p.at(-1):V(),worldify=v=>v.clone().add(base);
 let left=first||surfaces.get(footId(worldify(p))),right=last||surfaces.get(footId(worldify(b)));
 if(!site&&(!left||!right))throw Error('Unregistered mouth '+[footId(p),footId(b)]);
 let startPoint=worldify(p),endPoint=worldify(b);
 let leftCut=mouth(left,startPoint,f,s,width/2),rightCut=mouth(right,endPoint,f.clone().negate(),s,width/2);
 let start=leftCut.run,end=len-rightCut.run;
 if(end-start<.24)throw Error('Short bridge '+[left?.id,right?.id,end-start]);
 let n=Math.max(2,Math.floor((end-start)/3.2)),step=Math.abs(yr)>.001;
 function at(t,u=0,h=0){return p.clone().addScaledVector(f,t).addScaledVector(s,u).addScaledVector(Y,h+yr*clamp((t-start)/(end-start),0,1))}
 let near=at(start),far=at(end);
 if(left)fillet(g,leftCut.edge.map(v=>v.clone().sub(base)),near,s,col);
 if(right)fillet(g,rightCut.edge.map(v=>v.clone().sub(base)),far,s,col);
 let span={id:'R'+String(sockets.length+1).padStart(3,'0'),role,from:left?.id||site.id+(p.z===-14?'_floor_':'_bend_')+p.x,to:right?.id||site.id+'_bend_'+b.x,
 width,start,end,run:end-start,rise:yr,angle:Math.atan2(Math.abs(yr),end-start)*180/pi,
 a:startPoint,b:endPoint,lo:worldify(near),hi:worldify(far),edgeA:leftCut.edge,edgeB:rightCut.edge,
 color:hex(col),axis:f,normal:s,outline:[at(start,-width/2),at(start,width/2),at(end,width/2),at(end,-width/2)].map(worldify)};
 sockets.push(span);
for(let q of [-1,1]){
let off=q*(width*.5-.09);
beam(g,iron,at(start,off,-.58),at(end,off,-.58),.35,.76);
beam(g,steel,at(start,off,.5),at(end,off,.5),.07,.07);
beam(g,col,at(start,off,1.03),at(end,off,1.03),.13,.12);
if(pipe&&q===1)beam(g,pipe,at(start,off+.56,-.32),at(end,off+.56,-.32),.48,.48,false,true);
for(let j=0;j<=n;j++){let t=lerp(start+.14,end-.14,j/n),v=at(t,off,.32);box(g,iron,v.x,v.y,v.z,.18,1.54,.17,a);
if(j%3===0&&!small){
 let u=at(t,off,-.54);box(g,iron,u.x,u.y,u.z,.51,.89,.92,a);
 box(g,col,u.x,u.y+.15,u.z,.63,.12,.68,a,true);
}
if(j%3===0){let s=at(t,off,1.11);box(g,small?mint:hot,s.x,s.y,s.z,.21,.15,.25,a,true);glow(g,s.x,s.y,s.z,small?mint:hot,1.5)}
if(pipe&&q===1){let v=at(t,off+.58,-.32);box(g,iron,v.x,v.y,v.z,1.16,1.15,.25,a)}
}}
let tcount=Math.ceil(step?Math.max(Math.abs(yr)/.21,(end-start)/.42):(end-start)/.56);
for(let k=0;k<tcount;k++){
let t=lerp(start,end,(k+.5)/tcount),v=at(t),length=(end-start)/tcount;
box(g,step?(k%4===0?0x9aa9a6:0x62737b):k%3===0?0x61737c:slate,v.x,v.y-.12,v.z,width,.23,length-.012,a);
if(step||k%5===0){let tt=at(t+length*.37);box(g,k%5===0?col:steel,tt.x,v.y+.006,tt.z,width-.24,.028,.065,a)}
}
beam(g,iron,at(start,0,-.45),at(end,0,-.45),.7,.6);
if(step){for(let u of [-.73,.73])beam(g,steel,at(start,u,.045),at(end,u,.045),.31,.075)}
span.steps=step?tcount:0;span.tiles=tcount;span.riser=yr/tcount;span.tread=(end-start)/tcount;
return span
}
function freight(g,x,y,z,w=1.6,c=amber){box(g,c,x,y+w*.47,z,w,w*.93,w);for(let k of [-1,1]){box(g,iron,x+k*w*.32,y+w*.47,z,w*.09,w*.96,w*1.04)}box(g,white,x,y+w*.6,z+w*.505,w*.35,w*.17,.03)}
function lamp(g,x,y,z,c=hot,h=4){box(g,coal,x,y+h*.5,z,.17,h,.18);box(g,iron,x,y+h,z,1.2,.6,.6);box(g,c,x,y+h+.02,z+.32,.99,.35,.06,0,true);glow(g,x,y+h,z+.5,c,5)}
function tank(g,x,y,z,r,h,c,light=hot){
cyl(g,c,x,y+h/2,z,r,h,12);for(let ih of [.1,.72,.93])cyl(g,ih===.72?light:iron,x,y+h*ih,z,r*1.05,.23,12,0,ih===.72);cyl(g,slate,x,y+h+.32,z,r,.65,12,0,false,.65);cyl(g,iron,x,y+h+.78,z,r*.4,.5,10)}
function frame(g,x,y,z,w,h,col=white){
for(let q of [-1,1]){box(g,col,x+q*w/2,y+h*.5,z,1,h,1.2);box(g,iron,x+q*w/2,y+1,z,1.5,2,1.6)}box(g,col,x,y+h,z,w+2,1.35,1.4);box(g,hot,x,y+h-.68,z,w*.5,.2,.38,0,true)}
function sled(g,x,y,z){for(let i=-2;i<=2;i++){let a=i*.62;beam(g,i%2===0?slate:iron,V(x+a*1.9,y,z),V(x+a*1.9,y+2.6,z),.1,.1)}
for(let j of [0,2.6])box(g,amber,x,y+j,z,5.5,.24,3.6)}
function cave(g,a,b,ice){
let p=a.clone().lerp(b,.5),ang=Math.atan2(b.x-a.x,b.z-a.z),s=group(g,p.x,p.y,p.z);s.rotation.y=ang;
for(let q of [-1,1]){rock(s,ice?0x394e5b:0x7e4b37,q*8,-3,0,5.1,10,6.8);rock(s,ice?0x526677:0x965134,q*6,4,0,3.6,5,5.7)}
rock(s,ice?0x546874:0x9d5639,0,9,0,7.8,3.3,5.7);
for(let z of [-4,4]){frame(s,0,0,z,6.5,5.2,slate);for(let q of [-1,1])box(s,ice?frost:hot,q*2.7,2.8,z,.16,2,.3,0,true)}
}
function servicePos(n,idx,r){
 let a=routes[n.i],p=n.p,dirs=a.p.filter((v,j)=>Math.abs(j-n.j)===1).map(v=>v.clone().sub(p).setY(0).normalize());
 if(n.k===2){dirs.push(V(n.i%2?-1:1,0,-.24).normalize());dirs.push(V(n.i%2?1:-1,0,0))}if(n.major)dirs.push(V(0,0,-1));if(n.major&&n.i<2)dirs.push(V(n.i?-.92:.92,0,.38).normalize());if(n.major&&n.i===3)dirs.push(V(-1,0,.3).normalize());if(n.i>=2&&n.k===0)dirs.push(V(0,0,-1));
 let best=-1e4,pos;
 n.slots??=[];
 for(let j=0;j<48;j++){
 let theta=j*pi/24,dir=V(Math.sin(theta),0,Math.cos(theta)),point=p.clone().addScaledVector(dir,r);
 let score=Math.min(...dirs.map(d=>r*Math.sqrt(1-Math.max(0,d.dot(dir))**2)),...n.slots.map(d=>point.distanceTo(d)),n.major?point.z-p.z+3:10);
 if(score>best){best=score;pos=point}}
 n.slots.push(pos);return pos
}
let checkPoints=[],anchors=[],spin=[],hostile=[],flags=[],shortcuts=group(player);
function outpost(a,n){
let g=a.g,p=n.p,{x,y,z}=p,t=n.major,r=t?12:n.k===2?10.5:8.4,side=a.i%2?-1:1;
footing(g,p,r,a,n.j);
deck(g,p,r,0x51616a,a.color);
if(t)plant(a,n);else depot(a,n);
let f=servicePos(n,1,t?8.6:6.4),fx=f.x,fz=f.z;
box(g,coal,fx,y+1,fz,1.75,2,1.65);box(g,steel,fx,y+2,fz,1.9,.26,1.8);box(g,white,fx,y+3.2,fz,.19,3,.19);
let pole=group(g,fx,y+4.2,fz),flag=single(pole,cube,red,.82,0,0,1.8,1,.2,true);flags.push(flag);n.flag=flag;
n.core=single(g,cube,red,fx,y+1.2,fz+.86,1.45,.32,.1,true);
let b=servicePos(n,2,t?9:6.4),l=servicePos(n,3,t?9:6.3);freight(g,b.x,y,b.z,1.26,amber);lamp(g,l.x,y,l.z,hot);
if(t){for(let q of [-1,1]){let pos=t&&a.i<2?offset(p,(a.i?1:-1)*5.7,0,q*2.3):servicePos(n,4,4.8);box(g,coal,pos.x,y+1,pos.z,1.1,2,1.1);let o=single(g,cube,red,pos.x,y+2.12,pos.z,1.02,.42,1.02,true);(n.plugs??=[]).push(o)}}
n.heart=V(fx,y+1,fz);
if(t){
 let relay=group(g,fx,y+4.6,fz);n.relay=relay;relay.visible=false;
 cyl(relay,white,0,1.1,0,.15,2.25,7);cyl(relay,mint,0,2.5,0,1.3,.19,9,0,true);cyl(relay,white,0,2.8,0,.65,.45,9,0,false,1.54);box(relay,mint,0,3.25,0,.24,.86,.24,0,true);
}
}
function depot(a,n){
 let p=n.p,q=a.i%2?1:-1,dir=(a.i<2?[[q,0],[-q,0],[q,0],[0,-1],[q,0]]:[[0,1],[0,1],[0,1],[0,1],[q,0]])[n.k];
 let {x,y,z}=p,f=group(a.g,x,y,z);f.rotation.y=Math.atan2(-dir[0],-dir[1]);
 const c=a.color,k=n.k,r=k===2?9.4:7.43,b=-r-4.5,w=k===2||k===4?15:12;
 n.bay=V(...[dir[0],0,dir[1]]);
 box(f,iron,0,-.87,b,w,1.55,10);
 box(f,0x5a6b73,0,-.1,b,w,.2,9.94);
 for(let side of [-1,1]){
 let dx=side*(w/2-.3);box(f,c,dx,-.39,b,.72,.44,10.1);
 beam(f,slate,V(dx,-1,b-4),V(side*1.4,-8,-1),.59,.59);
 box(f,steel,dx,.92,b,.12,.11,9.6);for(let zz of [-4,0,4])box(f,iron,dx,.5,b+zz,.18,1,.2)
 }
 if(k===0){
 box(f,0x405966,0,1.95,b-1.7,8,3.9,4.6);box(f,c,0,4,b-1.7,8.8,.51,5);
 for(let u of [-2,.2,2.4])box(f,0x60c4cf,u,2.32,b+.631,1.9,1.31,.06,0,true);
 box(f,iron,-2,4.6,b-1.8,2,.7,2.5);lamp(f,3,4.1,b-1.8,c,2.72)
 }else if(k===1){
 for(let u of [-2.55,2.55]){tank(f,u,0,b-1,2.02,u<0?7:5.5,steel,c);beam(f,c,V(u,4,b),V(u,4,b+3),.52,.52,false,true);cyl(f,iron,u,2,b+3,.62,4.5,10)}
 beam(f,iron,V(-2.55,4,b+3),V(2.55,4,b+3),.32,.32,false,true)
 }else if(k===2){
 for(let x of [-4.6,4.6]){box(f,iron,x,1,b,2.1,2,6.3);box(f,relayHue,x,2.1,b,1.86,.18,6.3,0,true)}
 for(let j=0;j<5;j++)box(f,steel,0,.07,b+j*.84,4,.14,.59);
 for(let j=0;j<3;j++)freight(f,(j-1)*2.5,0,b-3.5,2.1,steel)
 }else if(k===3){
 for(let x of [-3,0,3]){box(f,iron,x,1.9,b-1,2.7,3.8,5.4);for(let j=0;j<5;j++)box(f,steel,x,1+j*.55,b+1.72,2.37,.14,.24);box(f,c,x,3.91,b-1,2.8,.3,5.5)}
 frame(f,0,0,b-3,9.7,7.4,amber);cyl(f,iron,0,6.34,b-3,1.35,5.6,12,[0,0,pi/2]);
 for(let dx of [-3,3])box(f,c,dx,6.34,b-3,.36,3.6,3.6);
 }else{
 frame(f,0,0,b-4,12,6,c);frame(f,0,0,b+1.7,12,6,c);
 box(f,iron,0,6.6,b-1.28,14,.6,7.5);
 for(let x of [-4,0,4]){
 box(f,slate,x,.45,b-1.5,3.5,.9,5.3);box(f,c,x,1,b-1.6,3.3,.18,5.1);
 for(let j=0;j<2;j++)freight(f,x,1.14,b-3+j*2.2,2.1,steel)}

 }
 for(let i=0;i<6;i++)box(f,hot,-2.6+i*1.05,.025,b+4.3,.39,.063,.71,.52);
}
const offset=(p,x,y,z)=>p.clone().add(V(x,y,z));
function trail(p){p=p.filter((v,j)=>!j||p[j-1].distanceTo(v)>.001);let lens=[0];for(let j=1;j<p.length;j++)lens.push(lens[j-1]+p[j-1].distanceTo(p[j]));return {p,lens,total:lens.at(-1)}}
function girder(g,a,b,w=1,c=amber){
 let len=a.distanceTo(b),count=Math.ceil(len/5),at=(t,y)=>a.clone().lerp(b,t).addScaledVector(Y,y);
 beam(g,iron,a,b,w,w);
 for(let k=0;k<count;k++)beam(g,c,at(k/count,k%2?1.65:.16),at((k+1)/count,k%2?.16:1.65),.29,.32);
 beam(g,c,at(0,1.65),at(1,1.65),.32,.36)
}
function landing(i,p){
 let q=i?1:-1;
 for(let [dx,dz,col,word] of [[q,0,amber,i?'B':'A'],[0,1,0x58e2ff,i?'C':'D'],[-q,0,white,'P']]){
 let l=group(transit,...p.toArray());l.rotation.y=Math.atan2(dx,dz);
 for(let sign of [-1,1]){
 box(l,iron,sign*2.22,.76,7.86,.38,1.5,.38);box(l,col,sign*2.22,1.64,7.86,.43,.46,.45,0,true);
 for(let j of [5.8,6.8])box(l,col,sign*.62,.068,j,1.65,.071,.28,sign*.41,true)}
 if(word!=='P')table(l,word+(dz?'  ↓':'  ↑'),2.74,2.4,7.9,2,1.1,'#132026',hex(col),pi)
 }
 for(let t of [0,1,2,3]){
 let l=group(transit,...p.toArray());l.rotation.y=(.25+t*.5)*pi;
 box(l,amber,0,1.08,8.17,5.8,.13,.13);for(let side of [-2.8,2.8])box(l,iron,side,.52,8.17,.17,1.08,.2)}
}
// Individual members of a batch keep their dimensions through the splitter.
function batchShape(parent,type,scale=1){
 let f=group(parent),units=[],straps=group(f);
 f.scale.setScalar(scale);
 for(let k=0;k<4;k++){
  let g=type==='steel'?group(f):cargoShape(f,'kits');
  if(type==='steel'){
   box(g,0xb8c5c2,0,0,0,1.06,.68,6);
   for(let q of [-1,1])box(g,0xff935e,0,0,q*3.015,.9,.46,.08,0,true)
  }
  units.push(g)
 }
 if(type==='steel')for(let z of [-1.83,1.83])box(straps,iron,0,0,z,2.36,1.61,.34);
 f.setCount=(n,supported=true)=>{
  if(f.n===n&&f.base===supported)return;
  f.n=n;f.base=supported;
  units.forEach((g,j)=>{
    g.visible=j<n;
    if(type==='kits'){g.position.z=(j-(n-1)/2)*2.42;return}
    let xx=n===1||n===3&&j===2?0:j%2?.55:-.55;
    g.position.set(xx,(n<3&&!supported?0:j<2?-.37:.37),0)
  });
  straps.visible=!!n;straps.scale.set(n===1?.53:1,n<3?.53:1,1);
  straps.position.y=n<3&&supported?-.37:0
 };
 f.setCount(2);return f
}
function cargoShape(parent,type,scale=1){
 let f=group(parent);f.scale.setScalar(scale);
 if(type==='ore'){
 cyl(f,0xaa5930,0,0,0,1.58,2.34,8,pi/8,false,1.38);
 for(let y of [-1,1])cyl(f,y>0?hot:iron,0,y,0,y>0?2.26:1.77,.28,8,pi/8,y>0);
 for(let j=0;j<10;j++){let o=j*2.4;rock(f,[0x60372c,0xcc8254,0xdd9951,0x8e4833][j%4],Math.sin(o)*(j%3)*.57,1.19+.13*(j%2),Math.cos(o)*(j%3)*.54,.76,.58,.69,[j*.1,j*.3,.22])}
 for(let s of [-1,1])box(f,iron,2*s,.07,0,.32,2.45,.54,[0,0,-s*.24])
 }else if(type==='mix'){
 cyl(f,0x5697aa,0,0,0,1.32,3.75,12,[pi/2,0,0]);
 for(let j of [-1.64,-.87,.87,1.64])cyl(f,Math.abs(j)>1?iron:frost,0,0,j,1.39,.25,12,[pi/2,0,0],Math.abs(j)<1);
 for(let j of [-1,1]){cyl(f,steel,0,0,2.04*j,.88,.56,10,[pi/2,0,0]);box(f,frost,j*1.31,0,0,.08,.24,2.9,0,true)}
 }else if(type==='steel'){
 for(let j of [-1,1])for(let k of [-1,1]){box(f,0xadb9b8,.55*j,.37*k,0,1.06,.68,6);for(let s of [-1,1])box(f,0xff9162,.55*j,.37*k,3.015*s,.9,.46,.08,0,true)}
 for(let z of [-1.83,1.83])box(f,iron,0,0,z,2.36,1.61,.34)
 }else{
 box(f,iron,0,0,0,1.68,1.15,2.14);box(f,0x55bb96,0,.57,0,1.82,.19,2.22);
 for(let x of [-.69,.69])box(f,mint,x,0,0,.16,1.24,2.21,0,true);
 for(let z of [-.51,.51]){cyl(f,coal,0,.7,z,.43,.16,10);cyl(f,white,0,.8,z,.21,.1,8)}
 }
 return f
}
function belt(a,arr,type,step=6,w=3.9,branch=''){
 let g=a.local,path=trail(arr.map(([x,z])=>V(x,1.7,z)));
 for(let i=1;i<path.p.length;i++){
 let u=path.p[i-1],v=path.p[i],dir=v.clone().sub(u).normalize(),right=V(dir.z,0,-dir.x);
 beam(g,coal,u,v,w,.55);
 for(let q of [-1,1])beam(g,a.color,u.clone().addScaledVector(right,w*.49*q),v.clone().addScaledVector(right,w*.49*q),.17,.87);
 for(let t=.45;t<u.distanceTo(v);t+=1.15){
 let p=u.clone().addScaledVector(dir,t);p.y+=.34;
 beam(g,steel,p.clone().addScaledVector(right,-w*.45),p.clone().addScaledVector(right,w*.45),.135,.135,false,true)
 }
 for(let t=1;t<u.distanceTo(v);t+=4){let p=u.clone().addScaledVector(dir,t);box(g,iron,p.x,.8,p.z,1.7,1.6,1.7)}
 }
 let num=Math.max(1,Math.round(path.total/step));
 for(let i=0;i<num;i++){
 let o=type==='steel'&&(branch||a===D)?batchShape(g,type,.8):cargoShape(g,type,type==='ore'?.68:type==='steel'?.8:.86);
 a.belts.push({o,path,start:i/num,branch,type})
 }
}
function serviceHall(f,x,z,n,c){
 for(let j=0;j<n;j++){
 let px=x+8*j;
 box(f,slate,px,3.8,z,7.96,7.6,8);box(f,steel,px,7.97,z,8.18,.8,8.8);
 box(f,iron,px,3.4,z+4,6,6.6,.21);
 box(f,c,px,6.72,z+4.2,7.95,.55,.23);
 for(let k=0;k<5;k++)box(f,0x47616c,px,.78+k*1.15,z+4.15,5.49,.97,.26);
 box(f,hot,px,6.1,z+4.33,3.7,.16,.21,0,true);
 box(f,coal,px,8.6,z,4.5,.45,5.67);
 for(let s of [-1,1]){cyl(f,steel,px,8.95,z+s*1.3,1.18,.4,10);for(let k=0;k<4;k++)box(f,iron,px,9.2,z+s*1.3,.26,.21,2.22,k*pi/4)}
 }
}
function connect(f,pts,c,r=.43){
 for(let j=1;j<pts.length;j++){beam(f,c,V(...pts[j-1]),V(...pts[j]),r,r,false,true);cyl(f,iron,...pts[j],r*1.21,r*1.97,8)}
}
function gantry(a,pt,entry=false,duct=false){
 let [x,z]=pt,g=a.local;
 if(duct){
 cyl(g,iron,x,1.1,z,3.36,2.2,12);cyl(g,a.color,x,2.24,z,3,.22,12,0,true);cyl(g,coal,x,2.36,z,2.64,.12,12);
 frame(g,x,0,z-2.46,7,6.4,steel);table(g,a===C?'S  /  钢材下送':'M  /  机件下送',x,5.95,z-1.71,8.9,1.88,'#172831',hex(a.color));
 return
 }
 for(let dz of [-3.9,3.9]){
 frame(g,x,0,z+dz,8,10.3,slate);box(g,iron,x,6,z+dz,9.1,1.75,1);
 box(g,a.color,x,8.57,z+dz,8.7,.77,1);
 for(let q of [-1,1])box(g,steel,x+q*3.9,11.8,z+dz,.68,6.85,.67)}
 table(g,entry?'IN  /  接料':'OUT  /  装货',x,6.23,z+4.67,8.8,1.64,'#172832',hex(a.color));
 let lift=group(g,x,0,z);box(lift,iron,0,0,0,6,.55,6.5);box(lift,a.color,0,-.34,0,6.12,.21,6.63);
 let kind=entry?a===B?'ore':a===C?'mix':'steel':a===A?'ore':a===B?'mix':'steel';
 let load=kind==='steel'?batchShape(lift,kind,.89):cargoShape(lift,kind,.89);load.position.y=1.5;a.docks.push({lift,entry,load})
}
// Signed aisle coordinate. Both forks are reached via the same entrance.
function aisle(a,d){
 if(Math.abs(d)>400)return spurPoint(a,d,1);
 let width=a.w/2-16,x=Math.min(Math.abs(d),width)*Math.sign(d),z=-10-Math.max(0,Math.abs(d)-width);
 return offset(a.p.at(-1),x,.1,z)
}
function buildWings(a,f){
 const c=a.color,w=a.w/2-16,len=w+a.d-21;
 a.limit=len;a.posts=[-10,10,-w-15,w+15,...(a===A?[-w-48,w+48]:a===C?[w+43]:[])];
 a.pads=[];let contact=a.p.at(-1);
 a.spurs=spurPlan(a);a.posts[0]=a===D?-14:-7;
 a.posts[1]=(a===C||a===A)?15:6;
 a.posts.push(-501,501);
 let gateNode=a.nodes[5];gateNode.initial+=2; a.army[5]=gateNode.initial;

 box(f,0x394950,0,.025,-10,2*w+7,.05,7.9);
 for(let q of [-1,1]){
  box(f,0x394950,w*q,.03,-(a.d+2)/2,7.9,.05,a.d-14);
  for(let t=5;t<len;t+=4.2){
   let p=aisle(a,q*t).sub(contact);
   for(let h of [-1,1])box(f,0xa0b7b7,p.x+(t>w?h*3.37:0),.082,p.z+(t>w?0:h*3.37),t>w?.15:2.15,.034,t>w?2.15:.15)
  }
  let x=(w+9)*q,z=-a.d+10,mid=(z-20)/2;
  let name=a===A?(q<0?'筛选':'分级'):a===B?(q<0?'冷却':'回热'):a===C?(q<0?'连铸':'热轧'):(q<0?'机匣':'传动');
  let type=a===A?'ore':a===B?'mix':a===C?'steel':'kits';
  belt(a,q<0?[[x,z],[x,-21]]:[[x,-21],[x,z]],type,8,4);
  for(let zz of [z,-21]){
   box(f,iron,x,3,zz,7.9,6,5);box(f,c,x,5.6,zz,8.4,.5,5.5);
   for(let k=-2;k<=2;k++)box(f,steel,x+k*1.16,6.26,zz,.48,.32,4.1);
   for(let b of [-1,1])box(f,coal,x,2.6,zz+b*2.56,4.47,3.8,.2);
  }
  table(f,name,x,5,-18.3,5,1.67,'#12242c',hex(c));
  for(let zz of [mid-6,mid+6]){
   frame(f,x,0,zz,6.55,7,steel);
   if(a===C||a===A){
    let rotor=group(f,x,5,zz);a.rotors.push({o:rotor,axis:'x',v:q*1.6});cyl(rotor,iron,0,0,0,1.46,6.5,12,[0,0,pi/2]);
    for(let j=0;j<4;j++)box(rotor,c,0,0,0,6.67,.23,3.1,[j*pi/4,0,0]);
   }else{
    cyl(f,slate,x,7.2,zz,2.87,4.46,10);cyl(f,a===B&&q<0?frost:c,x,6,zz,3,.35,10,0,true);
    cyl(f,iron,x,4.47,zz,1.03,1.43,10)
   }
  }
  let bus=V(x,7.66,z);
  beam(f,steel,bus,V(x,7.66,mid-6),.56,.56,false,true);
  beam(f,c,bus,V(q*(w-7),7.66,z),.45,.45,false,true);beam(f,steel,V(q*(w-7),7.66,z),V(q*(w-7),.18,z),.58,.58,false,true);
  for(let j=-1;j<=1;j++)freight(f,x+j*2.74,0,a===A&&q<0?-15.4:-10,2.58,j?iron:c)
 }
 for(let [j,t] of a.posts.entries()){
  let p=aisle(a,t).sub(contact),g=group(f,p.x,p.y-.1,p.z);
  if(Math.abs(t)>400) buildPost(a,f,t);
  cyl(g,iron,0,.09,0,3.24,.13,8,pi/8);
  let glow=single(g,new T.CylinderGeometry(1,1,1,8),red,0,.185,0,3.08,.07,3.08,true);glow.rotation.y=pi/8;
  cyl(g,slate,0,.238,0,2.81,.095,8,pi/8);
  for(let k of [-1,1])box(g,white,0,.312,k*1.89,1.92,.04,.17);
  a.pads.push(glow);
 }
}

function plant(a,n){
 let f=group(a.g,...n.p.toArray()),c=a.color,w=a.w,d=a.d,r=w/2;
 a.hall=f;a.local=f;a.belts=[];a.docks=[];a.rotors=[];a.buffers=[];a.center=offset(n.p,0,5.6,-d/2);a.outlet=offset(n.p,a.out[0],a===D?2:16,a.out[1]-16);if(a.in)a.inlet=offset(n.p,a.in[0],16,a.in[1]-16);
 box(f,iron,0,-1.45,-d/2-1,w,2.62,d);
 let sheets=Math.round(d/5);
 for(let j=0;j<sheets;j++)box(f,j%2?0x425766:0x4d626f,0,-.127,-1-(j+.5)*d/sheets,w-.3,.25,d/sheets-.035);
 for(let x of [-r+2,0,r-2]){
 for(let z of [-5,-d+4])pier(a.g,offset(n.p,x,0,z),2.54);
 girder(f,V(x,-4.41,-d),V(x,-4.41,-1),1.5,steel)}
 for(let z of [-2,-d*.5,-d])girder(f,V(-r,-4.4,z),V(r,-4.4,z),1.5,c);
 let hill=group(env,...offset(n.p,0,-2,-d*.72).toArray());mesa(hill,V(0,-2,0),d*.4,a===B);
 for(let j=0;j<6;j++)rock(hill,a===B?0x654f4b:0x754436,(j-2.5)*w/6,-4-rd()*6,-d*.44,w*.17,12+rd()*9,11);
 for(let q of [-1,1]){
 box(f,c,q*(r-.6),.045,-d/2-1,.33,.064,d);
 for(let z=-2;z>-d;z-=4)box(f,iron,q*(r-.45),.57,z,.18,1.13,.25);
 box(f,amber,q*(r-.45),1.12,-d/2-1,.12,.13,d);
 for(let z of [-2,-d/2,-d+2])lamp(f,q*(r-2),0,z,c,7);
 for(let x=10;x<r-4;x+=3){box(f,white,q*x,.04,-6,1.77,.04,.26);box(f,amber,q*x,.039,-1.62,1.8,.04,.27)}
 for(let k=0;k<5;k++)box(f,white,q*(1.5+k*.72),.05,-8.5,.34,.055,2.3)
 }
 frame(f,0,0,-3,14,7.7,c);table(f,a.id+'   /   '+a.name,0,7.34,-2.18,13.85,2.5,'#15212a',hex(c));a.lights=single(f,cube,mint,0,5.85,-2,9,.42,.36,true);
 buildWings(a,f);f=group(f,0,0,-16);a.local=f;
 if(a.in)gantry(a,a.in,true);gantry(a,a.out,false,a===D);
 if(a===A)buildQuarry(a,f);
 if(a===B)buildMixer(a,f);
 if(a===C)buildFoundry(a,f);
 if(a===D)buildAssembly(a,f);
 if(a.in)for(let j=0;j<3;j++){
 let type=a===B?'ore':a===C?'mix':'steel',bin=cargoShape(f,type,.66);
 let cx=a===B?-27+4*j:a===C?33:12+4*j,cz=a===C?-32+j*4:-5;
 let tray=group(f,cx,0,cz),depth=a===D?4.66:3.62;
 bevel(tray,ink,0,.18,0,3.77,.36,depth,.41);
 bevel(tray,steel,0,.38,0,3.5,.08,depth-.3,.34);
 for(let k of [-1,1]){
   box(tray,iron,1.56*k,.52,0,.26,.32,depth-.85);
   box(tray,a.color,1.56*k,.7,0,.12,.05,depth-1.12,0,true)
 }
 box(tray,gun,0,.27,depth*.5,1.95,.27,.18);
 box(tray,a.color,0,.28,depth*.5+.1,1.34,.095,.06,0,true);
 bin.position.set(cx,a===B?1.18:a===C?1.34:.95,cz);
 a.buffers.push(bin)}
 finishFactory(a,a.hall);
}
function buildQuarry(a,f){
 serviceHall(f,5,-67,6,a.color);
 for(let q of [-1,1]){
 let x=q<0?-32:2,z=q<0?-49:-41;
 cyl(f,iron,x,.17,z,12,.55,12);cyl(f,amber,x,.51,z,10.3,.34,16);cyl(f,coal,x,.77,z,9.5,.22,16);
 for(let k=0;k<3;k++)cyl(f,k===2?0x0c171f:0x814734,x,.92+k*.1,z,8.1-1.69*k,.14,12);
 for(let i of [-1,1])for(let j of [-1,1]){
 let l=V(x+i*7.6,.7,z+j*7.6),r=V(x+i*3.71,29,z+j*3.71);
 beam(f,amber,l,r,1.46,1.46);
 for(let h=0;h<4;h++){
 let u=l.clone().lerp(r,h/4),v=l.clone().lerp(r,(h+1)/4);v.x=2*x-v.x;
 beam(f,steel,u,v,.65,.65);beam(f,iron,u,V(u.x,u.y,2*z-u.z),.77,.77)}
 }
 for(let k of [8,15,22,29]){let s=19-k*.31;box(f,iron,x,k,z,s,.67,s);box(f,amber,x,k+.57,z,s,.3,s)}
 for(let k of [-2,2])cyl(f,amber,x+k,31,z,3.66,1.76,14,[0,0,pi/2]);
 let head=group(f,x,0,z);cyl(head,steel,0,10,0,1.8,23,10);for(let i=0;i<5;i++)box(head,amber,0,2+i*2.3,0,5.8,1.05,.87,i*.63);
 a.rotors.push({o:head,axis:'y',v:1.54});lamp(f,x,30,z,red,5);
 table(f,q===-1?'A  /  01':'A  /  02',x,21,z+7.1,11,2.7,'#2a201d','#ffce6f');
 belt(a,[[x,z+8],[x,-18]],'ore',5)
 }
 belt(a,[[-32,-18],[42,-17]],'ore',5.3);
 for(let x of [-14,19]){
 for(let z of [-21,-14])frame(f,x,0,z,10,8,amber);
 cyl(f,iron,x,8,-17.5,3.1,8.4,8,0,false,1.75);
 cyl(f,amber,x,12,-17.5,5.61,.81,8);cyl(f,coal,x,12.43,-17.5,4.9,.2,8);
 for(let k=0;k<12;k++)rock(f,0x985239,x+2.8*Math.cos(k*2.39),12.7+.6*(k%3),-17.5+2.67*Math.sin(k*2.39),1.7,1.46,1.2)
 }
 for(let k=0;k<3;k++)tank(f,22+8*k,0,-44,3.66,9+k*2,slate,hot);
 for(let x of [-49,-44,-39])for(let j=0;j<6;j++)rock(f,0x94533f,x,1,-10-j*4,3,2.5+rd()*3,3.9);
 for(let j=0;j<6;j++){let x=14+4*j;freight(f,x,0,-6.8,3,slate)}
}
function buildMixer(a,f){
 serviceHall(f,0,-43,3,0x67d7ed);
 for(let q of [-1,1]){
 let col=q===1?red:frost;
 for(let k=0;k<2;k++){
 let x=q*(19+k*8),z=-31-k*5;
 tank(f,x,0,z,3.62,14.5,k?iron:slate,col);
 for(let j=0;j<4;j++)cyl(f,col,x,4+j*1.85,z,3.74,.28,12,0,true);
 connect(f,[[x,14.2,z],[x,17.8-k*2,z],[x,17.8-k*2,-23+k*3],[q*4,12.9-k*1.7,-23+k*3]],col,.84)
 }
 table(f,q<0?'COLD   /   冷媒':'HOT   /   回热',q*22.8,9,-26,13,2.47,'#102129',hex(col))
 }
 belt(a,[[-28,-13],[-10,-13],[-5,-19]],'ore',5.5);
 belt(a,[[5,-19],[10,-13],[27,-13]],'mix',6.2);
 cyl(f,slate,0,6.75,-19,7.9,12.7,16);cyl(f,iron,0,13,-19,8.65,1.5,16);
 for(let j=0;j<6;j++)cyl(f,j%2?0xd17648:0x76c4d3,0,4+j*1.33,-19,8.07,.68,16);
 let drum=group(f,0,14,-19);a.rotors.push({o:drum,axis:'y',v:.64});cyl(drum,steel,0,0,0,6.9,1.51,16);for(let k=0;k<6;k++)box(drum,k%2?frost:0xff7750,0,.88,0,.96,.33,13,k*pi/6,true);
 cyl(f,slate,0,15.9,-19,2.78,3,12);
 box(f,ink,0,8.52,-10.02,9.53,2.53,.59);table(f,'B  /  均温',0,8.52,-9.707,9.1,2.17)
}
function buildFoundry(a,f){
 serviceHall(f,-34,-54,3,a.color);
 for(let x of [0,17]){
 tank(f,x,0,-38,6.45,16,0x994431,hot);
 cyl(f,iron,x,21,-38,3.4,11.6,12,0,false,.66);
 for(let y of [19,24,26])cyl(f,y===26?red:steel,x,y,-38,3.6-(y-19)*.14,.7,12,0,y===26);
 for(let j=-2;j<=2;j++){box(f,iron,x+j*1.78,7,-32,1.53,8,2.12);box(f,0xff6b24,x+j*1.78,7,-30.83,.8,7,.25,0,true);glow(f,x+j*1.78,7,-30.7,red,11)}
 connect(f,[[x,12,-43],[x,13.5,-50],[x+8,13.5,-50],[x+8,1,-50]],steel,1.3);
 }
 belt(a,[[34,-41],[20,-41],[1,-41]],'mix',7);
 belt(a,[[17,-31],[17,-16],[-10,-16]],'steel',7.4);
 for(let x of [4,12]){
 for(let z of [-19,-13])frame(f,x,0,z,5.8,6.25,steel);
 cyl(f,0x914534,x,5,-16,1.45,6.7,12,[pi/2,0,0]);for(let k of [-1,1])cyl(f,hot,x,5,-16+3.3*k,1.53,.38,12,[pi/2,0,0],true)
 }
 belt(a,[[-10,-16],[-33,-16]],'steel',7.2,4.2,'kits');
 belt(a,[[-10,-16],[-10,-43]],'steel',7.2,4.2,'stock');
 gantry(a,[-10,-43],false,true);
 a.dropoff=offset(a.nodes[5].p,-10,1.2,-59);
 cyl(f,coal,-10,1,-16,4.28,2,12);cyl(f,hot,-10,2.1,-16,4.47,.29,12,0,true);
 a.diverter=group(f,-10,2.68,-16);for(let i of [-1,1])box(a.diverter,steel,i*1.72,0,0,.39,.97,7.5);
 frame(f,-10,0,-20,10,8,amber);table(f,'C  /  分流闸',-10,7.77,-19.21,9.8,2.24);
 for(let k=0;k<3;k++)for(let j=0;j<3;j++){let u=cargoShape(f,'steel');u.position.set(-19-k*4,1.15,-26-7*j);for(let s of [-1,1]){box(f,gun,u.position.x,.17,u.position.z+s*1.82,2.8,.35,.76);box(f,a.color,u.position.x,.25,u.position.z+s*1.82,2.85,.09,.48,0,true)}}
 for(let j=0;j<4;j++)tank(f,18+j*5,0,-7.9,2,5.5,iron,hot)
}
function buildAssembly(a,f){
 serviceHall(f,-23,-39,6,a.color);
 belt(a,[[23,-13],[6,-13]],'steel',6.9);belt(a,[[6,-13],[-23,-13]],'kits',3.7,2.69);
 for(let [i,x] of [9,-1,-11].entries()){
 let j=group(f,x,3,-20);
 cyl(f,iron,x,1.7,-20,2.6,3.32,10);cyl(f,mint,x,3.57,-20,2.67,.29,10,0,true);
 beam(j,amber,V(0,.2,0),V(0,6,2),1.96,1.97);
 beam(j,steel,V(0,6,2),V(0,4.35,7),1.26,1.42);
 for(let q of [-1,1])cyl(j,iron,q,6,2,1.47,.52,10,[0,0,pi/2]);
 cyl(j,iron,0,3.5,7,.79,2.7,10);cyl(j,mint,0,2.2,7,.57,.4,10,0,true);
 a.rotors.push({o:j,axis:'y',v:1.83,range:.32,off:i*2.13});
 box(f,slate,x,2,-28,7.5,4,4.4);for(let k=-1;k<=1;k++)box(f,mint,x+2*k,2.42,-25.7,1.61,1.23,.18,0,true)
 }
 for(let q of [-1,1])for(let k=0;k<2;k++)for(let j=0;j<3;j++)freight(f,q*23,0,-24-j*3.21-k*1.41,1.43,k?steel:0x53b571)
}

// Overhead freight rail. The illuminated spine carries loaded hoists, the narrow
// outside rail returns empty clamps. Vertical tower sections share the same cycle.
const runningLamps=[],returnTrains=[],cargoMeters=[];
function railPiece(e,j,a,b,v,l){
 let c=e.color,vertical=Math.abs(v.y)>.98,side=vertical?X.clone():V(-v.z,0,v.x).normalize();
 let at=(s,t=0,h=0)=>a.clone().lerp(b,s).addScaledVector(side,t).addScaledVector(Y,h);
 if(vertical){
  let p=a.y>b.y?b:a,U=a.y>b.y?a:b,h=U.y-p.y;
  let f=group(transport,p.x,p.y,p.z);if(e.kind==="mix")f.rotation.y=pi/2;
  for(let s of [-1,1]){
   for(let q of [-1,1]){
    let x=q*4.27,z=s*4.42;
    box(f,gun,x,h/2,z,.85,h+1.5,.94);
    box(f,q===1?platinum:ivory,x+q*.48,h/2,z,.38,h,1.01);
    box(f,c,x,h/2,z+s*.53,.32,h,.17,0,true);
    for(let y=2;y<h;y+=8){
     box(f,ink,x,y,z,1.55,1.9,1.26);box(f,c,x,y+.36,z,1.58,.31,1.35,0,true);
    }
   }
   // Leave both loading faces open at the top.
   for(let k=0;k<5;k++){
    let y=l/5;
    beam(f,platinum,V(-4.27,y*k-1.3,s*4.42),V(4.27,y*(k+1)-1.3,s*4.42),.37,.38);
    box(f,gun,0,y*k-1.22,s*4.42,9.35,.65,.72)
   }
  }
  for(let x of [-4.28,4.28])box(f,steel,x,(h-7)*.5,0,.33,h-7,.36);
  bevel(f,ink,0,h+2,0,11.95,2.08,11.69,1.48);
  bevel(f,ivory,0,h+3.12,0,12.26,.55,11.9,1.49);
  bevel(f,c,0,h+3.48,0,10.63,.2,10.24,1.35,0,true);
  bevel(f,gun,0,h+3.67,0,9.57,.31,9.18,1.17);
  for(let x of [-2.18,2.18])cyl(f,platinum,x,h+3.99,0,1.84,.46,12);
  table(f,e.src.id+'  /  '+(v.y>0?'UP':'DN'),0,h+2,5.91,7.1,1.63,'#112330',hex(c));
  return
 }
 girder(transport,a,b,1.47,platinum);
 for(let k of [-1,1]){
  beam(transport,ink,at(0,k*.94,.24),at(1,k*.94,.24),.58,1.04);
  beam(transport,c,at(0,k*1.21,.48),at(1,k*1.21,.48),.22,.29,true);
 }
 beam(transport,c,at(0,0,1.75),at(1,0,1.75),1.09,.29,true);
 let n=Math.ceil(l/11);
 for(let k=0;k<n;k++){
  let t=(k+.5)/n,p=at(t,0,1.91);
  for(let q of [-1,1])beam(transport,ivory,p.clone().addScaledVector(v,1.45),p.clone().addScaledVector(v,-1.33).addScaledVector(side,q*1.56),.55,.21,true);
  beam(transport,gun,at(k/n,-1.54,.57),at(k/n,1.54,.57),.82,.82);
 }
 if(j<e.path.p.length-1){
  cyl(transport,ink,b.x,b.y+.99,b.z,2.13,2.07,8);
  cyl(transport,c,b.x,b.y+2.05,b.z,2.18,.3,8,0,true)
 }
 let cnt=Math.ceil(l/32);
 for(let k=0;k<cnt;k++){
  let p=at((k+.5)/cnt,0,1.66);
  for(let s of [-1,1])beam(hangers,platinum,offset(p,s*1.36,0,0),V(p.x+s*3.1,87,p.z),.17,.17);
  box(hangers,gun,p.x,p.y+.62,p.z,4.08,1.1,1.98);
  box(hangers,c,p.x,p.y+1.19,p.z,4.19,.18,2.03,0,true)
 }
}
function trimCarrier(car){
 let e=car.seg,g=car.group,c=e.color;
 if(!e.duct){
  let width=e.kind==='ore'?5.91:4.42;
  bevel(g,gun,0,-1.22,0,width,1.31,3.5,.52);
  bevel(g,ivory,0,-1.77,0,width+.14,.49,3.66,.57);
  for(let q of [-1,1]){
   box(g,c,0,-1.19,q*1.76,width-.71,.36,.1,0,true);
   box(g,ivory,q*(width*.5-.39),-3.46,0,.33,3.57,.6);
   box(g,c,q*(width*.5-.14),-3.46,0,.18,2.23,.26,0,true)
  }
  car.signal=single(g,cube,c,0,-5.28,0,width-.7,.36,2.1,true);
 }
}
function finishLine(e){
 let g=e.duct?bulk:transport,c=e.color;
 if(!e.duct){
  // Offset both rails along a common miter even at the ninety-degree turn.
  let pts=e.path.p,normal=i=>{
   if(i<0||i>=pts.length-1)return null;
   let a=pts[i],b=pts[i+1],v=V(b.z-a.z,0,a.x-b.x);
   return v.length()<.01?null:v.normalize().multiplyScalar(e.kind==='steel'?-1:1);
  };
  let alt=pts.map((p,i)=>{
   let l=normal(i-1),r=normal(i),v=l&&r?l.clone().add(r).normalize():l||r||V(0,0,-1);
   return p.clone().addScaledVector(v,3.66/Math.max(.7,v.dot(l||r||v)));
  });
  let segs=[];
  for(let j=1;j<alt.length;j++){
   let a=alt[j-1],b=alt[j];if(Math.abs(a.y-b.y)>a.distanceTo(b)*.97)continue;
   beam(g,gun,a,b,.59,.64);beam(g,platinum,offset(a,0,.36,0),offset(b,0,.36,0),.42,.15);
   let n=Math.ceil(a.distanceTo(b)/13);
   for(let k=0;k<n;k++){let p=a.clone().lerp(b,k/n);beam(g,steel,p,pts[j-1].clone().lerp(pts[j],k/n),.48,.35)}
   segs.push(a,b)
  }
  let back=trail(segs);
  for(let i=0;i<Math.max(2,Math.floor(e.ticks*.66));i++){
   let hook=group(g);bevel(hook,platinum,0,-.48,0,1.57,.79,1.95,.23);
   box(hook,gun,0,-1.07,0,1.21,1.29,1.38);
   for(let q of [-1,1]){box(hook,c,q*.74,-1.89,0,.23,1.31,.62);box(hook,iron,q*.48,-2.58,0,.77,.27,.62)}
   returnTrains.push({hook,e,back,at:i/Math.max(2,Math.floor(e.ticks*.66))});
  }
 }
 let points=new T.BufferGeometry(),dots=new Float32Array(3*e.ticks);
 points.setAttribute('position',new T.BufferAttribute(dots,3));
 let mat=new T.PointsMaterial({color:c,size:6,sizeAttenuation:false,map:lightDisc(),depthWrite:false,transparent:true});
 let icons=new T.Points(points,mat);icons.frustumCulled=false;g.add(icons);cargoMeters.push({e,icons,dots});
}
function lightDisc(){
 if(lightDisc.map)return lightDisc.map;
 let cv=document.createElement('canvas');cv.width=cv.height=48;let ctx=cv.getContext('2d');ctx.fillStyle='#fff';ctx.beginPath();ctx.arc(24,24,22,0,pi*2);ctx.fill();ctx.fillStyle='#111c29';ctx.beginPath();ctx.arc(24,24,10,0,pi*2);ctx.fill();
 return lightDisc.map=new T.CanvasTexture(cv)
}

function createSupply(){
 function warehouse(p,c,type,name){
 let f=group(stockroom,...p.toArray());
 box(f,iron,0,-1,0,39,2,30);box(f,c,0,.04,0,38.4,.1,29.6);
 box(f,slate,0,.18,0,37.8,.19,29.2);
 for(let x of [-13,-5,5,13]){
 for(let z of [-8,1])for(let j=0;j<2;j++){
 let shape=cargoShape(f,type);shape.position.set(x,1.29+j*2.16,z)
 }
 for(let z of [-12,5])box(f,iron,x,4,z,.54,8,.65);
 girder(f,V(x,7.85,-12),V(x,7.85,5),.72,c)}
 frame(f,0,0,11,28,8,steel);table(f,name,0,8,11.8,21,3.75,'#11252b',hex(c));
 let dir=Math.sign(p.x);let a=offset(p,-dir*12,0,12),b=V(dir*11,-63.55,-15);
 beam(stockroom,iron,a,b,6,1);for(let i of [-1,1])beam(stockroom,c,offset(a,i*1.75,.6,0),offset(b,i*1.75,.6,0),.24,.25,true)
 }
 warehouse(steelStore,C.color,'steel','S   /   地下钢材库');warehouse(kitStore,D.color,'kits','M   /   地下机件库');
 function line(src,dest,kind,pts,ticks,duct=false){
 let color=src.color,home=duct?bulk:transport;
 let path=trail(pts),seg={src,dest,kind,path,ticks,color,duct,loads:[],cars:[],name:dest.id||dest};
 shipments.push(seg);
 for(let j=1;j<pts.length;j++){
 let a=pts[j-1],b=pts[j],l=a.distanceTo(b),dir=b.clone().sub(a).normalize();
 if(duct){
 let radius=kind==='steel'?2.18:1.52;
 // An enlarged transfer joint lets the long batch rotate before entering the next straight section.
 if(j<pts.length-1){
  let r=kind==='steel'?4.6:5.15, hub=group(bulk,...b.toArray());
  let pivot=new T.Mesh(new T.SphereGeometry(r,12,8),new T.MeshBasicMaterial({color,transparent:true,opacity:.16,depthWrite:false,side:T.DoubleSide}));
  hub.add(pivot);
  for(let side of [-1,1]){
    let yy=side*r*.77;
    cyl(hub,iron,0,yy,0,r*.7,.64,12);
    cyl(hub,color,0,yy+side*.39,0,r*.58,.19,12,0,true);
    cyl(hub,slate,0,yy+side*.67,0,r*.51,.52,12);
  }
  for(let j=0;j<4;j++){
   let a=j*pi*.5+pi*.25;
   cyl(hub,iron,Math.cos(a)*r*.71,0,Math.sin(a)*r*.71,.16,r*1.5,8)
  }
 }
 let shell=new T.Mesh(new T.CylinderGeometry(radius,radius,l,12,1,true),new T.MeshBasicMaterial({color:color,transparent:true,opacity:.19,depthWrite:false,side:T.DoubleSide}));
 shell.position.copy(a).lerp(b,.5);shell.quaternion.setFromUnitVectors(Y,dir);bulk.add(shell);
 let side=V(dir.z,0,-dir.x);if(side.length()<.1)side=X.clone();side.normalize();
 for(let q of [-1,1])beam(bulk,color,a.clone().addScaledVector(side,q*radius),b.clone().addScaledVector(side,q*radius),.24,.24,true);
 for(let k=0;k<=Math.ceil(l/12);k++){
 if((j<pts.length-1&&k===Math.ceil(l/12))||(j>1&&k===0))continue;
 let p=a.clone().lerp(b,k/Math.ceil(l/12));let ring=new T.Mesh(new T.TorusGeometry(radius+.05,.31,5,12),mt);ring.position.copy(p);ring.quaternion.setFromUnitVectors(Z,dir);bulk.add(ring)
 }
 }else{
 railPiece(seg,j,a,b,dir,l);
 }
 }
 for(let k=0;k<ticks;k++){
 let f=group(home);
 if(!duct){
 let w=kind==='ore'?2.45:kind==='mix'?1.67:1.47;
 box(f,iron,0,-.62,0,2.1,1.12,2.37);for(let q of [-1,1]){box(f,steel,q*w,-2.84,0,.23,4.35,.28);box(f,amber,q*w*.5,-5,0,w,.25,1.82)}
 box(f,color,0,-1,0,w*2,.36,.59,0,true);
 }
 let load=(kind==='steel'||kind==='kits')?batchShape(f,kind):cargoShape(f,kind);
 load.position.y=duct?0:kind==='ore'?-3.62:kind==='steel'?-4.07:-3.49;
 let carriage={group:f,load,seg,index:k};trimCarrier(carriage);
 seg.cars.push(carriage);
 }
 }
 line(A,B,'ore',[A.outlet,V(-52,56,-128),V(-12,56,-123),V(38,44,-123),B.inlet],5);
 line(B,C,'mix',[B.outlet,V(171,42,-125),V(209,42,-92),V(209,42,C.inlet.z),C.inlet],4);
 line(C,D,'steel',[C.outlet,offset(C.outlet,0,51,0),V(114,45,-14),V(82,45,-32),V(-82,45,-32),V(-115,45,-5),V(D.inlet.x,45,D.inlet.z),D.inlet],6);
 line(C,'钢材库','steel',[C.dropoff,V(165,-57,-40),offset(steelStore,19,4,0)],3,true);
 line(D,'机件库','kits',[offset(D.outlet,0,-1.2,0),V(-190,-56,-5),offset(kitStore,-19,5,0)],4,true);
 for(let e of shipments) finishLine(e)
}

function constructNetwork(){createSupply();
 // Lower chamber, four sealed delivery trunks, two patrol-only shafts
 cyl(stockroom,iron,0,-66,-4,23,4,12);cyl(stockroom,relayHue,0,-64,-4,22,.48,12,0,true);cyl(stockroom,slate,0,-63.6,-4,21.8,.6,12);
 for(let i=0;i<2;i++){
 let x=i?1:-1;
 for(let j=0;j<3;j++){
 let z=j*3-6;beam(stockroom,steel,V(x*14,-62,z),V(x*20,-62,z),.26,.26,false,true)
 }
 box(stockroom,iron,x*9,-61,10,10,1,5);
 for(let j=-1;j<=1;j++){let u=x*9+j*3;box(stockroom,slate,u,-59.84,10,2.3,1.4,2.5);
 for(let side of [-1,1]){box(stockroom,iron,u+side*1.13,-60.3,10,.42,.8,3.2);box(stockroom,relayHue,u+side*.53,-59.6,11.27,.61,.28,.14,0,true)}
 }
 frame(stockroom,x*9,-63,12,11,7,slate)
}
for(let dx of [-10,10]){tank(stockroom,dx,-63,-6,5,12,slate,relayHue);frame(stockroom,dx,-63,4,7,9,steel)}
 table(stockroom,'CORE   /   04',0,-57,9,15,3);
 function shaft(g,a,b,c,w){
 beam(g,0x405568,a,b,w,w,false,true);let d=b.clone().sub(a).normalize(),off=Math.abs(d.y)>.9?Z:Y;
 beam(g,c,a.clone().addScaledVector(off,w),b.clone().addScaledVector(off,w),.27,.27,true,true);
 let cnt=Math.ceil(a.distanceTo(b)/9);for(let j=0;j<=cnt;j++){let p=a.clone().lerp(b,j/cnt);beam(g,j%3?iron:c,p.clone().addScaledVector(d,-.51),p.clone().addScaledVector(d,.51),w*1.14,w*1.14,j%3===0,true)}
 }
 function hatch(g,p,c){
 cyl(g,iron,p.x,p.y+.16,p.z,2.82,.41,10);cyl(g,c,p.x,p.y+.38,p.z,2.51,.12,10,0,true);cyl(g,coal,p.x,p.y+.46,p.z,2.14,.13,10);
 for(let q of [-1,1])lamp(g,p.x+q*2.4,p.y,p.z-2.6,c,2.6)}
 function service(pts,branch=false,paint=0xbd795a){let result=[pts[0]];
 for(let j=1;j<pts.length;j++){let p=pts[j];let last=pts[j-1];
 if(j<pts.length-1)register(p,4,null,'service');
 let span=road(transit,last,p,4,paint,false,null,branch?'service':'cross');
 result.push(span.lo,span.hi,p);
 if(j<pts.length-1){deck(transit,p,4,slate,0xba7652);pier(transit,p)}}return result;
 }
 for(let i=0;i<2;i++){
 let p=ports[i];deck(transit,p,9,slate,hot);hatch(transit,p,hot);landing(i,p);shaft(deep,offset(p,0,-58,0),p,hot,1.86);
 table(transit,'P 0'+(i+1),p.x,-1.3,p.z-3.6,4.6,1.23);let cage=group(deep);cyl(cage,hot,0,0,0,2.23,3.9,10,0,true);cyl(cage,white,0,0,0,2.38,1.16,10,0,true);
 launchPads.push(cage);cage.visible=false}
 constructNetwork.cross=service([ports[0],V(0,-5,5),ports[1]],false,white);
 for(let a of routes){
 let q=a.i%2?1:-1,n=a.nodes[2],p=n.p;
 a.branch=a.i<2?[p,V(q*47,3,5),ports[a.i%2]]:[p,V(q*83,-13,41),V(q*58,-11,35),V(q*25,-11,35),ports[a.i%2]];
 a.branch=service(a.branch,true,a.i<2?amber:0x58c9d3);
 let h=offset(p,q*6.6,0,0);a.exit=h;hatch(a.g,h,relayHue);
 let mid=V(h.x,-64,h.z);a.pipe=trail([offset(bore,q*8,0,a.i<2?-7:7),mid,h]);
 shaft(deep,a.pipe.p[0],mid,relayHue,2.09);shaft(deep,mid,h,relayHue,2.09);
 let pod=group(deep);cyl(pod,0xfff4ac,0,0,0,2.63,4.3,12,0,true);cyl(pod,relayHue,0,0,0,2.73,2,12,0,true);a.pod=pod;pod.visible=false;
 a.tail=[];for(let j=n.j;j<a.p.length-1;j++){
 let d=a.lens[j],l=a.lens[j+1],v=locate(a,d+.02)[1],s=Math.hypot(v.x,v.z);
 a.tail.push(a.p[j],a.spans[j].lo,a.spans[j].hi)}
 a.tail.push(a.p.at(-1))
 }
}

// A freestanding instrumentation cabin sits behind each guarded junction.
function createControlRoom(side,q){
 let t=side.t,forward=V(q,0,-1).normalize(),center=t.clone().addScaledVector(forward,20.6);
 let tint=q<0?0x68ddff:0xffba63;
 side.tint=tint;side.roomPt=center;side.ang=-q*pi/4;
 let cabin=group(player,...center.toArray());side.cabin=cabin;cabin.rotation.y=side.ang;
 let pos=(x,y,z)=>V(x,y,z).applyAxisAngle(Y,side.ang).add(center);
 side.seat=pos(0,.13,.29);
 register(center,6.4,(q<0?'L':'R')+'_PC','room',mkRect(center,7.085,6.4,1.43,side.ang));
 let span=road(player,t,center,3.6,tint,true,null,'control');
 side.bridge=[t,span.lo,span.hi,pos(0,.12,5.8),side.seat];
 let roofG=group(cabin),glassG=group(cabin);side.roof=roofG;side.glass=glassG;
 bevel(cabin,ink,0,-1.02,0,14.3,2.03,12.8,1.6);
 bevel(cabin,tint,0,-.41,0,14.45,.17,12.89,1.61,0,true);
 bevel(cabin,platinum,0,-.14,0,14.17,.38,12.8,1.43);
 bevel(cabin,blueGrey,0,.079,0,13.3,.1,12.15,1.37);
 for(let k=-2;k<=2;k++)for(let l=-2;l<=2;l++)
  bevel(cabin,(k+l)%2?0x435463:0x4b5e6a,2.19*k,.14,l*2.16,2.14,.036,2.11,.11);
 for(let k of [-1,1]){
  // Independent suspension trusses, service racks and a strip window.
  beam(cabin,steel,V(k*5.13,-1.62,3),V(k*2.89,-5.18,-2.53),.48,.63);
  beam(cabin,steel,V(k*5.13,-1.62,-3.8),V(k*2.89,-5.18,-2.53),.48,.63);
  box(cabin,gun,6.35*k,1.09,0,.59,2.12,9.87);
  box(cabin,tint,6.71*k,1.43,0,.28,.18,9.83,0,true);
  box(cabin,ivory,6.35*k,5.39,0,.86,1.34,9.88);
  let glass=new T.Mesh(new T.BoxGeometry(.1,2.62,9.7),new T.MeshBasicMaterial({color:0x7ee9f9,opacity:.14,transparent:true,depthWrite:false}));
  glass.position.set(k*6.35,3.38,0);glassG.add(glass);
  for(let j of [-4.74,-.46,4.75]){box(cabin,ink,k*6.35,3,j,.8,6.14,.51);box(cabin,ivory,k*6.8,3,j,.22,5.45,.56)}
  for(let j of [-1,1]){
   let f=group(cabin,k*5.69,0,j*5.18);f.rotation.y=-k*j*pi/4;
   box(f,gun,0,3.14,0,2.54,6.03,.64);box(f,platinum,0,3.14,j*.45,2.11,5.46,.48);
   box(f,tint,0,3.14,j*.75,.28,4.23,.19,0,true)
  }
  // Door jambs and two wall panels. The front cuts away during inspection.
  box(roofG,gun,k*3.47,2.92,5.54,3.05,5.83,.73);
  box(roofG,ivory,k*3.47,3.24,5.97,2.81,4.6,.23);
  box(roofG,ink,k*3.32,3.17,6.18,1.82,1.11,.22);
  box(roofG,tint,k*3.39,3.2,6.32,1.16,.17,.14,0,true);
  box(roofG,frost,k*1.86,2.45,5.78,.13,4.81,.41,0,true);
  let r=group(cabin,k*4.46,.17,-3.65);
  bevel(r,ink,0,1.9,0,1.65,3.8,1.71,.23);
  for(let j=0;j<9;j++){
   box(r,slate,0,.37+j*.37,.87,1.44,.28,.14);
   for(let b=0;b<=2;b++)box(r,(b+j)%4?frost:hot,-.5+b*.2,.39+j*.37,.96,.087,.088,.05,0,true)
  }
  for(let j of [0,1,2])box(cabin,tint,k*1.67,.186,2.14+1.28*j,.085,.04,1.1,0,true);
  box(cabin,ivory,k*2.37,.65,-1.65,.57,1.23,2.21);
  box(cabin,gun,k*2.37,1.28,-1.65,.61,.17,2.26);
  box(cabin,ivory,k*2.91,3.11,-5.61,.5,5.39,.47);
  bevel(cabin,gun,k*4.52,1.78,1.61,1.93,3.24,.93,.16);
  bevel(cabin,platinum,k*4.52,3.44,1.61,1.99,.16,.99,.15);
  for(let j of [1.86,2.22,2.58,2.94,3.3])box(cabin,steel,k*4.52,j,2.09,1.54,.087,.36);
  box(cabin,tint,k*4.52,1.36,2.088,1.47,.09,.058,0,true);
  box(cabin,ink,k*4.52,.79,2.08,1.52,.78,.15);
 }
 box(cabin,gun,0,2.97,-5.72,10.23,5.82,.61);
 box(cabin,ink,0,3.01,-5.33,5.42,4.92,.34);
 box(cabin,tint,0,5.08,-5.11,4.45,.12,.15,0,true);
 table(cabin,q<0?'L   /   CONTROL   01':'R   /   CONTROL   02',0,4.44,-5.115,4.51,.78,'#112130',hex(tint));
 bevel(roofG,ink,0,6.12,0,14.04,.58,12.62,1.55);
 bevel(roofG,ivory,0,6.6,0,14.32,.51,12.81,1.73);
 bevel(roofG,gun,0,6.92,0,11.62,.22,10.33,1.51);
 for(let x of [-4.58,4.58])for(let z=-3.7;z<4;z+=.72)box(roofG,steel,x,7.14,z,1.61,.24,.48);
 for(let x of [-2.94,2.94])box(roofG,tint,x,7.09,0,.18,.15,8.81,0,true);
 let letter=table(roofG,q<0?'L':'R',0,7.055,0,4.89,6,'#1b303a',hex(tint));letter.rotation.x=-pi/2;
 box(roofG,ink,0,5.46,5.99,5.38,1.25,.49);
 table(roofG,q<0?'L   /   左控制室':'R   /   右控制室',0,5.48,6.27,5.24,1.12,'#10212c',hex(tint));
 // One workstation, one reader and a live screen.
 bevel(cabin,iron,0,.73,-1.67,4.85,1.27,1.78,.31);
 bevel(cabin,ivory,0,1.41,-1.67,5.43,.21,2.36,.36);
 box(cabin,ink,0,.93,-.75,3.88,.83,.19);
 side.lamp=single(cabin,cube,red,0,.92,-.63,3.54,.11,.07,true);
 box(cabin,iron,0,2.07,-2.14,.34,1.41,.33);
 bevel(cabin,ink,0,2.84,-2.09,4.47,2.19,.3,.11);
 let keyboard=group(cabin,-.37,1.61,-1.12);
 box(keyboard,ink,0,0,0,2.7,.14,.83);
 for(let i=0;i<4;i++)for(let j=0;j<13;j++)box(keyboard,i===3?tint:platinum,(j-6)*.19,.102,(i-1.5)*.18,.151,.048,.135,0,i===3);
 box(cabin,ink,1.76,1.63,-1.18,.94,.17,.91);
 side.reader=single(cabin,cube,tint,1.76,1.75,-1.18,.69,.08,.62,true);
 let cv=document.createElement('canvas');cv.width=704;cv.height=320;
 let tx=new T.CanvasTexture(cv);tx.colorSpace=T.SRGBColorSpace;
 let screen=new T.Mesh(new T.PlaneGeometry(4.25,1.97),new T.MeshBasicMaterial({map:tx}));
 screen.position.set(0,2.85,-1.924);cabin.add(screen);side.display=screen;side.texture=tx;
 side.light=single(roofG,cube,hot,0,6.18,6.42,8.92,.21,.22,true);
}

const insideRoutes=[],liftDoors=[],accessMarks=[],wireLamps=[],playerWalk=group(player),coreGroup=group(player);
function accessNetwork(){
 for(let i=0;i<2;i++){
  let a=routes[i],q=i?1:-1,t=V(q*42,20,-26);
  let points=[a.p[5],t,V(q*42,20,-53),V(q*65,26,-65),i?V(83,26,-84):V(-91,34,-89),a.p.at(-1)];
  let label=i?'R':'L';
  points.slice(1,5).forEach((v,k)=>register(v,[10.4,8.5,5.65,4.35][k],label+['_CTRL','_BACK','_FORK','_RIDGE'][k],'inner'));
  let side={i,t,points,sections:[],guards:[],wire:[]};insideRoutes.push(side);
  function run(points,role){
   let roadPts=[points[0]];
   for(let j=1;j<points.length;j++){
    let v=points[j-1],w=points[j],d=w.clone().sub(v).setY(0).normalize();
    let span=road(player,v,w,3.56,0x86969a,false,null,role),l=span.lo,r=span.hi;
    roadPts.push(l,r,w);
    for(let k=0;k<=20;k++)checkPoints.push(l.clone().lerp(r,k/20).addScaledVector(Y,1.43))
   }return roadPts
  }
  for(let j=1;j<5;j++){
   let v=points[j];deck(player,v,[0,10.4,8.5,5.65,4.35][j],slate,steel);pier(player,v,2);
   if(j<=2)side.guards.push({p:v,i,k:j+2,initial:j===1?6:a.army[j+2],foes:[]})
  }
  side.old=run(points,'inner');
  let into=[t,V(q*14,10,-23),keyP];register(into[1],3.8,label+"_KEY","inner");
  deck(player,into[1],3.8,slate,steel);side.key=run(into,'key');
  createControlRoom(side,q);
  let cord=new T.CatmullRomCurve3([V(q*4.36,4.8,-11.4),V(q*9,2,-13),V(q*17,1.9,-15),V(t.x-q*6,t.y-5,t.z+6.4),V(t.x,t.y-3,t.z),offset(side.roomPt,0,-3.45,0),offset(side.roomPt,0,.03,0)]);
  let tube=new T.Mesh(new T.TubeGeometry(cord,48,.56,8,false),new T.MeshStandardMaterial({color:0x273744}));coreGroup.add(tube);
  side.wmat=new T.MeshBasicMaterial({color:hot});
  let stripe=new T.Mesh(new T.TubeGeometry(new T.CatmullRomCurve3(cord.getPoints(30).map(v=>v.add(V(0,.36,.29)))),50,.21,6,false),side.wmat);coreGroup.add(stripe);
  for(let k=0;k<=15;k++){
   let p=cord.getPoint(k/15),d=cord.getTangent(k/15);
   beam(coreGroup,steel,p.clone().addScaledVector(d,.18),p.clone().addScaledVector(d,-.18),.76,.76,false,true)
  }
  side.signal=single(coreGroup,new T.SphereGeometry(1,10,8),mint,0,0,0,.84,.84,.84,true);side.cord=cord;
 }
}

function build(){
terrain();bedrock();
for(let a of routes){
let g=a.g;for(let j=0;j<a.p.length;j++){
let p=a.p[j],n=a.nodes.find(n=>n.j===j);
if(n)outpost(a,n);else if(j){deck(g,p,rDeck(a,j),slate,steel);footing(g,p,rDeck(a,j),a,j)}
if(j){
 let e=road(g,a.p[j-1],p,4.45,a.i===2?0x77baca:amber,false,null,'main');
 a.spans.push(e);
 if(a.i>1&&j>=2&&j<=6||a.i<2&&j===9)abut(e,a)
}
}
}
mesa(main,hub,10);deck(main,hub,12,0x53666a,0x83cdb2);
let pad=group(main,0,0,57);pad.visible=false;
box(pad,iron,0,-.5,55,18,1,9);for(let d of [-1,1]){box(pad,0x3f585e,d*8,2.7,54,1,5.5,9);box(pad,mint,d*7.38,3.2,52,.27,.35,3,0,true);for(let j=0;j<3;j++){let z=48+j*2.6;box(pad,steel,d*5.7,.52,z,2,1,2.35);for(let k=0;k<9;k++)rock(pad,k%2?0x83ad46:0x469655,d*5.7+rd()-.5,1.3,z+rd()*1.7-.9,.54,.45+rd()*.7,.31)}}
frame(pad,0,0,52,14.6,6.2,white);box(pad,iron,0,6.5,55,18,.7,6.5);table(pad,'00   /   RECLAIM',0,6.25,52.78,9,1.3);
let control=group(pad,-3.9,0,48.6);control.rotation.y=.53;box(control,coal,0,1.75,0,3.6,2.3,.42);box(control,iron,0,.4,0,2,.9,.48);
let screen=document.createElement('canvas');screen.width=768;screen.height=450;let ctx=screen.getContext('2d');ctx.fillStyle='#102a32';ctx.fillRect(0,0,768,450);ctx.lineWidth=5;
for(let a of routes){ctx.strokeStyle='#779498';ctx.beginPath();a.p.forEach(p=>ctx.lineTo(384+p.x*2.01,221+p.z*1.72));ctx.stroke();for(let n of a.nodes){ctx.fillStyle=n.major?hex(a.color):'#d1ebe7';let r=n.major?14:7;ctx.fillRect(384+n.p.x*2.01-r,221+n.p.z*1.72-r,2*r,2*r)}}
ctx.font='bold 28px sans-serif';ctx.fillStyle='#a1efd6';ctx.fillText('N O C T I S    /    04',248,32);let tx=new T.CanvasTexture(screen);tx.colorSpace=T.SRGBColorSpace;let mon=new T.Mesh(new T.PlaneGeometry(3.41,2.1),new T.MeshBasicMaterial({map:tx}));globalThis.panelMonitor=mon;control.add(mon);mon.position.set(0,1.75,.224);
for(let dx of [-1,1]){rock(pad,0x7c4236,dx*17,-3,60,8,15,8);rock(pad,0x6e3c30,dx*15,8,63,6,9,8)}
let liftFrame=group(main,0,0,-5);
cyl(liftFrame,iron,0,-34,-4,6,57,12);for(let j=-56;j<-7;j+=7)cyl(liftFrame,amber,0,j,-4,6.2,.6,12);deck(main,lift,9,slate,amber);
for(let zz of [-6,-2])frame(liftFrame,0,-5,zz,9,14,white);
cyl(liftFrame,amber,0,8.2,-4,2.7,7,16,[0,0,pi/2]);for(let i=-3;i<=3;i++)cyl(liftFrame,iron,i,8.2,-4,2.76,.17,16,[0,0,pi/2]);
box(liftFrame,iron,0,-2.1,-4,6,5.8,5);for(let q of [-1,1]){let door=single(liftFrame,cube,amber,q*1.115,-2.2,-1.32,2.2,5.62,.28);liftDoors.push(door)}table(liftFrame,'↓   01   /   CORE',0,1.7,-1.25,6,1.35);
for(let k of [-1,1]){box(liftFrame,hot,k*2.4,-2.8,-1.26,.19,4.3,.13,0,true);glow(liftFrame,k*2.4,-2,-1,hot,5)}
road(main,crossroads,lift,3.64,hot,false,null,'lift');
deck(player,keyP,6,slate);pier(player,keyP,2.3);box(player,iron,0,12.4,-28,7,4.8,5);box(player,0x53aab4,0,13,-25.4,6.4,2,.18,0,true);box(player,amber,0,15,-28,8,.6,6);table(player,'K   /   KEY',0,14.5,-25,4.7,1.1);
function walk(arr){
 let points=arr.map(v=>Array.isArray(v)?V(...v):v);
 for(let i=1;i<points.length-1;i++){let p=points[i];register(p,3.35,null,'shortcut');deck(player,p,3.35,slate,0x59a08d)}
 for(let i=1;i<points.length;i++){
  let u=points[i-1],p=points[i],span=road(player,u,p,2.85,0x6fa795,true,null,'shortcut');
  for(let [x,z] of [[u,span.lo],[span.lo,span.hi],[span.hi,p]]){
   for(let j=0;j<=Math.ceil(x.distanceTo(z));j++)checkPoints.push(x.clone().lerp(z,j/Math.ceil(x.distanceTo(z))).addScaledVector(Y,1.16));
   beam(shortcuts,mint,offset(x,0,.24,0),offset(z,0,.24,0),.24,.17,true)
  }
 }
}
walk([hub,[0,0,61],[0,-5,27],crossroads]);
accessNetwork();
for(let i of [0,1]){
 let q=i?1:-1;
 walk([routes[i+2].p[2],[q*60,-5,80],[q*48,-5,69],[q*23,-5,61],[0,0,61]]);
 let plant=routes[i+2],hubPoint=plant.p.at(-1);
 let flank=offset(hubPoint,-q*(12*Math.cos(pi/8)),0,2.8);
 let elbow=V(q*(i?102:106),-8,flank.z);
 let ext=V(q*95,1,-1);
 let line=[flank,elbow,ext];register(elbow,3.6,plant.id+"_APRON","shortcut");register(ext,3.35,plant.id+"_PORTAL","shortcut");
 plant.apron=line;
 deck(player,elbow,3.6,slate,mint);
 deck(player,ext,3.35,slate,0x59a08d);
 for(let [from,to] of [[flank,elbow],[elbow,ext]]){
  let span=road(player,from,to,2.84,0x72d1c6,true,null,'apron',null,from===flank?surfaces.get(footId(hubPoint)):null);
  let st=span.lo,end=span.hi;
  for(let [u,v] of [[from,st],[st,end],[end,to]])if(u.distanceTo(v)>.01){
   beam(shortcuts,mint,offset(u,0,.24,0),offset(v,0,.24,0),.23,.15,true);
   for(let k=0;k<=36;k++)checkPoints.push(offset(u.clone().lerp(v,k/36),0,1.16,0))
  }
 }
 for(let side of [-1,1]){
  let end=offset(flank,-q*.45,0,side*1.48);
  box(player,iron,end.x,end.y+.7,end.z,.72,1.43,.37);
  box(player,mint,end.x,end.y+1.47,end.z,.72,.18,.39,0,true);
 }
 walk([ext,[q*95,1,-18],[q*81,9.5,-40],insideRoutes[i].points[3]]);
 mesa(player,V(q*95,.3,-9),8,!i);mesa(player,V(q*54,-6,74.5),6.9,!i);
 cave(player,V(q*95,1,-1),V(q*95,1,-18),!i);
 cave(player,V(q*60,-5,80),V(q*48,-5,69),!i);
 ledge(player,elbow,4.56,1,0);
 for(let k=0;k<3;k++){
 let col=i?0x9a5739:0x466275;
 let pipePts=[V(q*(256+k*2),-66,108),V(q*(256+k*2),-29,108),V(q*(256+k*2),-29,-45),V(q*(216+k*2),17,-127),V(q*(205+k*2),19,-194)];
 for(let j=1;j<pipePts.length;j++)beam(env,col,pipePts[j-1],pipePts[j],1,1,false,true)
 }
}
constructNetwork();

for(let a of routes)for(let n of a.nodes){
 let v=n.p,r=n.major?10.91:n.k===2?9.53:7.61;
 let used=[...a.p.filter((u,j)=>Math.abs(j-n.j)===1).map(u=>u.clone().sub(v).setY(0).normalize())];
 if(n.bay)used.push(n.bay);
 if(n.k===2)used.push(a.branch[1].clone().sub(v).setY(0).normalize());
 if(n.major)used.push(V(0,0,-1));
 if(n.major&&n.i<2)used.push(insideRoutes[n.i].points.at(-2).clone().sub(v).setY(0).normalize());
 if(n.k===1&&n.i>1)used.push(V(0,0,-1));
 if(n.major&&n.i>=2)used.push(V(n.i===2?1:-1,0,0));
 for(let j=0;j<8;j++){
 let t=j*pi/4,dir=V(Math.sin(t),0,Math.cos(t)),side=V(dir.z,0,-dir.x);
 if(used.some(b=>dir.dot(b)>.675))continue;
 let center=v.clone().addScaledVector(dir,r);
 for(let q of [-1,1]){let p=center.clone().addScaledVector(side,q*r*.404);box(a.g,iron,p.x,p.y+.55,p.z,.17,1.12,.17,t)}
 for(let dy of [.46,1.12])box(a.g,dy===.46?steel:amber,center.x,v.y+dy,center.z,r*.83,.12,.13,t)
 }
}
for(let q of [-1,1]){
 for(let j=0;j<5;j++){let x=q*(1.2+j*1.1);box(pad,white,x,.026,39,.57,.04,.25,0);box(pad,mint,x,.025,41,.16,.04,1.4,0,true)}
 lamp(pad,8*q,0,40,mint,4.5);box(pad,slate,q*6,1,42,2.25,2,2.4);box(pad,amber,q*6,2.1,42,2.25,.27,2.4);freight(pad,q*7.2,.1,45,1.23)
}
for(let r of routes){
 for(let n of r.nodes){
 let p=n.p;
 for(let t of [-1,1]){
 let mid=p.clone().add(V(t*2,0,0));
 for(let j=0;j<5;j++)box(r.g,0xdeae52,mid.x+t*.22*j,p.y+.04,mid.z+2.87,.14,.025,.53,-.53);
 }
 if(!n.major)continue;let sign=group(r.g,n.heart.x,p.y+1.61,n.heart.z+.86);
 table(sign,r.id+'–0'+(n.k+1),0,0,0,1.47,.48,'#152329','#f2e7c3')
 }
}
world.updateMatrixWorld(true);
for(let {g,geo,list} of chunks.values()){
if(geo!==rockG)continue;
for(let [matrix,c] of list){
 let m=matrix.clone().premultiply(g.matrixWorld),inv=m.clone().invert(),p=V().setFromMatrixPosition(m),size=V().setFromMatrixScale(m);if(size.length()<2)continue;
 for(let cp of checkPoints)if(cp.distanceTo(p)<size.length()+1&&cp.clone().applyMatrix4(inv).length()<1+1.25/Math.max(2,Math.min(size.x,size.y,size.z))){matrix.elements[13]-=80;break}
}}
flush()
}
build();shortcuts.visible=false;let lightcloud=glows();
