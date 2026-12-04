(() => {
'use strict';
const el = id => document.getElementById(id);
const rig = JSON.parse(el('rig').textContent);
const views = el('views'), reset = el('reset'), wire = el('wire');
const poster = el('poster'), guide = el('guide'), status = el('status');
const picker = el('picker'), fileInput = el('local'), retry = el('retry'), still = el('still');
let canvas = el('cv'), model = null, engine = null, current = null;
let eye, target, up, sun, scale, fov, wireVisible = false, drag = null, paused = false, serial = 0, frame = 0;
const add=(a,b)=>a.map((v,i)=>v+b[i]), sub=(a,b)=>a.map((v,i)=>v-b[i]), mul=(a,s)=>a.map(x=>x*s);
const dot=(a,b)=>a.reduce((s,x,i)=>s+x*b[i],0), unit=a=>mul(a,1/Math.hypot(...a));
const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
const yup=a=>[a[0],a[2],-a[1]];
const rot=(v,k,a)=>add(add(mul(v,Math.cos(a)),mul(cross(k,v),Math.sin(a))),mul(k,dot(k,v)*(1-Math.cos(a))));
function matmul(a,b) {
  const result=[];
  for(let j=0;j<4;j++) for(let i=0;i<4;i++) result.push(a[i]*b[j*4]+a[i+4]*b[j*4+1]+a[i+8]*b[j*4+2]+a[i+12]*b[j*4+3]);
  return new Float32Array(result);
}
function matrix(w,h) {
  const z=unit(sub(eye,target)), x=unit(cross(up,z)), y=cross(z,x);
  const view=[x[0],y[0],z[0],0,x[1],y[1],z[1],0,x[2],y[2],z[2],0,-dot(x,eye),-dot(y,eye),-dot(z,eye),1];
  const near=.05, far=4000, ratio=w/h;
  if(scale) {
    const span=scale*Math.max(1,ratio/(current.group==='orbit'?1:1.6));
    return matmul([2/span,0,0,0,0,2*ratio/span,0,0,0,0,-2/(far-near),0,0,0,-(far+near)/(far-near),1],view);
  }
  const k=1/Math.tan(fov*.5);
  return matmul([k,0,0,0,0,k*ratio,0,0,0,0,-(far+near)/(far-near),-1,0,0,-2*far*near/(far-near),0],view);
}
const groups={orbit:'轨道',terrain:'地貌',walk:'步行'};
for(const group of [...new Set(rig.cameras.map(c=>c.group))]) {
  const g=document.createElement('optgroup'); g.label=groups[group]||'补充视角';
  for(const c of rig.cameras.filter(c=>c.group===group)) {
    const op=document.createElement('option');op.value=c.id;op.textContent=c.title||c.id;g.append(op);
  }
  views.append(g);
}
function message(state,text) { status.textContent=text;document.body.dataset.state=state; }
function toggleTools(on) { for(const t of [views,reset,wire]) t.disabled=!on; }
function showPoster() { paused=true;canvas.hidden=true;poster.hidden=false; }
function fit(c,limit,dpr) {
  const w=Math.max(1,c.clientWidth),h=Math.max(1,c.clientHeight);
  const s=Math.min(dpr,limit/Math.max(w,h));const W=Math.max(1,Math.round(w*s)), H=Math.max(1,Math.round(h*s));
  if(c.width!==W||c.height!==H){c.width=W;c.height=H;}
  return [W,H];
}
function setPreset() {
  current=rig.cameras.find(c=>c.id===views.value)||rig.cameras[0];
  eye=yup(current.eye_m);target=yup(current.target_m);up=unit(yup(current.up));sun=unit(yup(current.sun_from));
  scale=current.ortho_width_m;fov=current.horizontal_fov_deg*Math.PI/180;
  guide.textContent=current.group==='walk'?'拖拽环顾 · 滚轮调整视场 · 双击复位':'拖拽旋转 · 滚轮缩放 · 双击复位';draw();
}
function draw() {
  if(!engine||paused||!current) return;
  try { engine.draw(); canvas.dataset.frame=String(++frame);canvas.dataset.preset=current.id; }
  catch(e) { failed('绘制失败：'+e.message); }
}
function failed(text) {
  if(engine&&engine.close) engine.close(); engine=null;showPoster();toggleTools(false);still.hidden=true;
  message('error',text+'。已显示静态渲染。可选择匹配的本地 SM_Europa.glb，或重载内嵌模型。');
}
function connectPointer(c) {
  c.addEventListener('pointerdown',e=>{
    if(e.button!==0)return;drag=[e.clientX,e.clientY];
    try{c.setPointerCapture(e.pointerId);} catch(_) {}
  });
  c.addEventListener('pointerup',()=>{drag=null});c.addEventListener('pointercancel',()=>{drag=null});
  c.addEventListener('pointermove',e=>{
    if(!drag||!current)return;
    const dx=e.clientX-drag[0],dy=e.clientY-drag[1];drag=[e.clientX,e.clientY];const walking=current.group==='walk';
    let v=walking?sub(target,eye):sub(eye,target);v=rot(v,up,-dx*.006);
    const pitch=rot(v,unit(cross(up,v)),-dy*.006);if(Math.abs(dot(unit(pitch),up))<.997)v=pitch;
    if(walking)target=add(eye,v);else eye=add(target,v);draw();
  });
  c.addEventListener('wheel',e=>{
    e.preventDefault();if(!current)return;const factor=Math.exp(Math.max(-500,Math.min(500,e.deltaY))*.0014);
    if(scale)scale=Math.max(2,Math.min(1700,scale*factor));else fov=Math.max(.3,Math.min(1.7,fov*factor));draw();
  },{passive:false});c.ondblclick=setPreset;
}
function newCanvas() {
  const c=document.createElement('canvas');c.id='cv';c.hidden=true;c.setAttribute('aria-label','木卫二三维模型');
  canvas.replaceWith(c);canvas=c;connectPointer(c);return c;
}
function parse(bytes) {
  if(bytes.length<36)throw Error('模型文件太短');
  const v=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength);
  if(v.getUint32(0,true)!==0x46546c67||v.getUint32(4,true)!==2)throw Error('所选文件缺少 GLB 2.0 文件头');
  if(v.getUint32(8,true)!==bytes.length)throw Error('GLB 长度不完整');
  const jslen=v.getUint32(12,true);if(28+jslen>bytes.length)throw Error('GLB 数据段被截断');
  const j=JSON.parse(new TextDecoder().decode(bytes.subarray(20,20+jslen))),base=28+jslen;
  const p=j.meshes[0].primitives[0],a=p.attributes;
  const ct={5121:Uint8Array,5123:Uint16Array,5125:Uint32Array,5126:Float32Array};
  function acc(i,n){
    const A=j.accessors[i],V=j.bufferViews[A.bufferView],T=ct[A.componentType],offset=base+(V.byteOffset||0)+(A.byteOffset||0);
    if(!T||V.byteStride&&V.byteStride!==n*T.BYTES_PER_ELEMENT)throw Error('当前模型的属性布局与 Europa V2 不匹配');
    return new T(bytes.buffer,bytes.byteOffset+offset,A.count*n);
  }
  const im=j.images[j.textures[j.materials[0].pbrMetallicRoughness.baseColorTexture.index].source],bv=j.bufferViews[im.bufferView];
  const ib=base+(bv.byteOffset||0);
  return {p:acc(a.POSITION,3),n:acc(a.NORMAL,3),uv:acc(a.TEXCOORD_0,2),ix:acc(p.indices,1),indexType:j.accessors[p.indices].componentType,blob:new Blob([bytes.subarray(ib,ib+bv.byteLength)],{type:im.mimeType})};
}
async function digest(bytes) {
  if(!globalThis.crypto||!crypto.subtle)throw Error('浏览器禁止本地 SHA-256 校验，请在支持安全摘要的桌面浏览器直接打开该 HTML');
  const d=await crypto.subtle.digest('SHA-256',bytes);
  return Array.from(new Uint8Array(d),v=>v.toString(16).padStart(2,'0')).join('');
}
async function decodePng(blob) {
  const img=new Image(),url=URL.createObjectURL(blob);
  try { await new Promise((ok,no)=>{img.onload=ok;img.onerror=()=>no(Error('浏览器无法解码内嵌 PNG，文件可能不完整，或本地策略禁止 blob 图像'));img.src=url;}); }
  finally {URL.revokeObjectURL(url);}
  return img;
}
function glEngine(c,gl,m,im) {
  const vertex=`#version 300 es
in vec3 position; in vec3 normal; in vec2 uv; uniform mat4 vp; uniform bool wire;
out vec3 N; out vec2 T; void main(){N=normal;T=uv;gl_Position=vp*vec4(position,1.);if(wire)gl_Position.z-=.00002*gl_Position.w;}`;
  const fragment=`#version 300 es
precision highp float; in vec3 N; in vec2 T; uniform sampler2D tex; uniform vec3 light; uniform bool wire; out vec4 color;
void main(){vec3 a=texture(tex,T).rgb;float f=.34+.69*max(dot(normalize(N),light),0.);color=wire?vec4(.22,.42,.48,1.):vec4(a*pow(f,1./2.2),1.);}`;
  const prog=gl.createProgram(),buffers=[],shaders=[];
  for(const [kind,source] of [[gl.VERTEX_SHADER,vertex],[gl.FRAGMENT_SHADER,fragment]]) {
    const s=gl.createShader(kind);shaders.push(s);gl.shaderSource(s,source);gl.compileShader(s);
    if(!gl.getShaderParameter(s,gl.COMPILE_STATUS))throw Error('WebGL 着色器编译失败：'+gl.getShaderInfoLog(s));gl.attachShader(prog,s);
  }
  gl.linkProgram(prog);if(!gl.getProgramParameter(prog,gl.LINK_STATUS))throw Error('WebGL 程序链接失败：'+gl.getProgramInfoLog(prog));gl.useProgram(prog);
  function put(type,data) { const b=gl.createBuffer();buffers.push(b);gl.bindBuffer(type,b);gl.bufferData(type,data,gl.STATIC_DRAW);return b; }
  for(const [name,src,size] of [['position',m.p,3],['normal',m.n,3],['uv',m.uv,2]]) {
    put(gl.ARRAY_BUFFER,src);const loc=gl.getAttribLocation(prog,name);gl.enableVertexAttribArray(loc);gl.vertexAttribPointer(loc,size,gl.FLOAT,false,0,0);
  }
  const eb=put(gl.ELEMENT_ARRAY_BUFFER,m.ix),edges=new Uint32Array(m.ix.length*2);
  for(let i=0;i<m.ix.length;i+=3) edges.set([m.ix[i],m.ix[i+1],m.ix[i+1],m.ix[i+2],m.ix[i+2],m.ix[i]],2*i);
  const lb=put(gl.ELEMENT_ARRAY_BUFFER,edges),tx=gl.createTexture();gl.bindTexture(gl.TEXTURE_2D,tx);
  gl.texImage2D(gl.TEXTURE_2D,0,gl.RGB,gl.RGB,gl.UNSIGNED_BYTE,im);gl.generateMipmap(gl.TEXTURE_2D);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR_MIPMAP_LINEAR);
  gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE);
  const an=gl.getExtension('EXT_texture_filter_anisotropic');if(an)gl.texParameterf(gl.TEXTURE_2D,an.TEXTURE_MAX_ANISOTROPY_EXT,Math.min(8,gl.getParameter(an.MAX_TEXTURE_MAX_ANISOTROPY_EXT)));
  const vp=gl.getUniformLocation(prog,'vp'),li=gl.getUniformLocation(prog,'light'),wi=gl.getUniformLocation(prog,'wire');
  return {mode:'webgl2',close(){for(const b of buffers)gl.deleteBuffer(b);for(const s of shaders)gl.deleteShader(s);gl.deleteProgram(prog);gl.deleteTexture(tx);},
    draw(){
      const [w,h]=fit(c,2600,Math.min(window.devicePixelRatio||1,1.6));gl.viewport(0,0,w,h);gl.enable(gl.DEPTH_TEST);gl.enable(gl.CULL_FACE);gl.clearColor(.072,.112,.148,1);gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
      gl.uniformMatrix4fv(vp,false,matrix(w,h));gl.uniform3fv(li,sun);gl.uniform1i(wi,0);gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER,eb);gl.drawElements(gl.TRIANGLES,m.ix.length,m.indexType,0);
      if(wireVisible){gl.uniform1i(wi,1);gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER,lb);gl.drawElements(gl.LINES,edges.length,gl.UNSIGNED_INT,0);}
    }
  };
}
function cpuEngine(c,m,im) {
  const ctx=c.getContext('2d',{alpha:false});if(!ctx)throw Error('浏览器也未提供 Canvas 2D 上下文');
  const texCanvas=document.createElement('canvas');texCanvas.width=im.width;texCanvas.height=im.height;
  const texCtx=texCanvas.getContext('2d',{willReadFrequently:true});texCtx.drawImage(im,0,0);
  let tex;try{tex=texCtx.getImageData(0,0,im.width,im.height).data;}catch(e){throw Error('本地纹理像素读取被浏览器策略阻止：'+e.message);}
  const tw=im.width,th=im.height,nd=m.p.length/3,count=m.ix.length;
  const clip=new Float32Array(nd*7);
  let cw=0,ch=0,img,zbuffer,rgba;
  // Clip triangles to the true near plane, including walking views that cross it.
  function cutNearPolygon(points) {
    const res=[];let a=points[points.length-1],ad=a[2]+a[3];
    for(const b of points) {const bd=b[2]+b[3];if((ad<0)!==(bd<0)){const t=ad/(ad-bd);res.push(a.map((v,i)=>v+(b[i]-v)*t));}if(bd>=0)res.push(b);a=b;ad=bd;}
    return res;
  }
  function screen(v) {
    const q=1/v[3];return [(v[0]*q*.5+.5)*cw,(.5-v[1]*q*.5)*ch,v[2]*q,q,v[4]*q,v[5]*q,v[6]*q];
  }
  function tri(a,b,d) {
    const ax=a[0],ay=a[1],bx=b[0],by=b[1],cx=d[0],cy=d[1];
    const signed=(bx-ax)*(cy-ay)-(cx-ax)*(by-ay);
    if(signed>=-.000001)return;
    const minX=Math.max(0,Math.ceil(Math.min(ax,bx,cx)-.5)),maxX=Math.min(cw-1,Math.floor(Math.max(ax,bx,cx)-.5));
    const minY=Math.max(0,Math.ceil(Math.min(ay,by,cy)-.5)),maxY=Math.min(ch-1,Math.floor(Math.max(ay,by,cy)-.5));if(minX>maxX||minY>maxY)return;
    const aX=(by-cy)/signed,aY=(cx-bx)/signed,bX=(cy-ay)/signed,bY=(ax-cx)/signed;
    const edgeA=wireVisible?.70*Math.hypot(bx-cx,by-cy)/-signed:0,edgeB=wireVisible?.70*Math.hypot(cx-ax,cy-ay)/-signed:0,edgeD=wireVisible?.70*Math.hypot(ax-bx,ay-by)/-signed:0;
    for(let y=minY;y<=maxY;y++) {
      const xx=minX+.5-cx,yy=y+.5-cy;let A=aX*xx+aY*yy,B=bX*xx+bY*yy;
      for(let x=minX;x<=maxX;x++,A+=aX,B+=bX) {
        const D=1-A-B;if(A<0||B<0||D<0)continue;
        const index=y*cw+x,z=A*a[2]+B*b[2]+D*d[2];if(z< -1.000001||z>1||z>=zbuffer[index])continue;
        zbuffer[index]=z;const o=index*4;
        if(wireVisible&&(A<edgeA||B<edgeB||D<edgeD)){rgba[o]=58;rgba[o+1]=105;rgba[o+2]=123;continue;}
        const q=1/(A*a[3]+B*b[3]+D*d[3]),br=(A*a[6]+B*b[6]+D*d[6])*q;
        const px=Math.max(0,Math.min(tw-1,(A*a[4]+B*b[4]+D*d[4])*q*tw-.5)),py=Math.max(0,Math.min(th-1,(A*a[5]+B*b[5]+D*d[5])*q*th-.5));
        const tx=px|0,ty=py|0,s=px-tx,t=py-ty,k=(ty*tw+tx)*4,kx=k+(tx+1<tw?4:0),ky=k+(ty+1<th?tw*4:0),kxy=ky+kx-k;
        for(let channel=0;channel<3;channel++) {
          const first=tex[k+channel]+s*(tex[kx+channel]-tex[k+channel]),second=tex[ky+channel]+s*(tex[kxy+channel]-tex[ky+channel]);rgba[o+channel]=(first+t*(second-first))*br;
        }
      }
    }
  }
  return {mode:'software',draw() {
    const [w,h]=fit(c,720,1);if(w!==cw||h!==ch){cw=w;ch=h;img=ctx.createImageData(w,h);rgba=img.data;zbuffer=new Float32Array(w*h);}
    zbuffer.fill(Infinity);
    for(let i=0;i<rgba.length;i+=4){rgba[i]=18;rgba[i+1]=29;rgba[i+2]=38;rgba[i+3]=255;}
    const M=matrix(w,h);
    for(let i=0;i<nd;i++) {
      const j=3*i,k=i*7,x=m.p[j],y=m.p[j+1],z=m.p[j+2];
      for(let r=0;r<4;r++)clip[k+r]=M[r]*x+M[4+r]*y+M[8+r]*z+M[12+r];
      clip[k+4]=m.uv[2*i];clip[k+5]=m.uv[2*i+1];clip[k+6]=Math.pow(.34+.69*Math.max(0,m.n[j]*sun[0]+m.n[j+1]*sun[1]+m.n[j+2]*sun[2]),1/2.2);
    }
    for(let i=0;i<count;i+=3) {
      const ids=[m.ix[i]*7,m.ix[i+1]*7,m.ix[i+2]*7];let outside=false;
      for(let dim=0;dim<3;dim++){if(ids.every(j=>clip[j+dim]< -clip[j+3])||ids.every(j=>clip[j+dim]>clip[j+3])){outside=true;break;}}
      if(outside)continue;
      let pts=ids.map(j=>clip.subarray(j,j+7));if(pts.some(v=>v[2]+v[3]<0))pts=cutNearPolygon(pts);
      const projected=pts.map(screen);for(let j=1;j+1<projected.length;j++)tri(projected[0],projected[j],projected[j+1]);
    }
    ctx.putImageData(img,0,0);
  }};
}
let cause='',origin='',image=null;
function liveLabel() {
  return engine.mode==='webgl2'?'WebGL 2 · '+origin+' SHA-256 已校验。':cause+'。已切换软件三维模式，使用同一 GLB、贴图和机位，可继续操作。';
}
function activate(forceCPU) {
  if(engine&&engine.close)engine.close();engine=null;
  let c=newCanvas(),gl=null;
  if(!forceCPU)try{gl=c.getContext('webgl2',{alpha:false,antialias:true});if(!gl)cause='浏览器未提供 WebGL 2 上下文';}catch(e){cause='WebGL 2 初始化失败：'+e.message;}
  if(gl)try{
    engine=glEngine(c,gl,model,image);
    c.addEventListener('webglcontextlost',e=>{e.preventDefault();if(c!==canvas)return;cause='WebGL 上下文已丢失';try{activate(true);}catch(err){failed(cause+'；软件三维初始化失败：'+err.message);}});
  } catch(e){cause=e.message;}
  if(!engine) {
    c=newCanvas();
    try{engine=cpuEngine(c,model,image);}catch(e){throw Error(cause+'；软件三维初始化失败：'+e.message);}
  }
  c.dataset.engine=engine.mode;c.dataset.hash='verified';c.dataset.source=origin;paused=false;c.hidden=false;poster.hidden=true;still.hidden=false;still.textContent='静态预览';
  toggleTools(true);message('ready',liveLabel());setPreset();
}
async function load(file) {
  const request=++serial;
  if(engine&&engine.close)engine.close();engine=null;showPoster();toggleTools(false);still.hidden=true;drag=null;wireVisible=false;wire.setAttribute('aria-pressed','false');
  origin=file?'本地文件':'内嵌模型';message('loading','正在读取'+origin+'并校验 SHA-256…');
  try{
    const bytes=file?new Uint8Array(await file.arrayBuffer()):Uint8Array.from(atob(el('asset').textContent.trim()),c=>c.charCodeAt(0));
    const parsed=parse(bytes),got=await digest(bytes);
    if(got!==rig.sha256)throw Error('GLB 哈希不匹配，实际为 '+got+'，当前查看器绑定的版本见下方');
    if(request!==serial)return;message('texture','正在解码 2048 × 2048 冰面贴图…');
    const im=await decodePng(parsed.blob);if(request!==serial)return;
    if(im.width!==2048||im.height!==2048)throw Error('GLB 内嵌贴图尺寸不匹配');
    model=parsed;image=im;views.value=rig.cameras.some(c=>c.id==='front')?'front':rig.cameras[0].id;activate(false);
  }catch(e){if(request===serial)failed(e.message||String(e));}
}
views.onchange=setPreset;reset.onclick=setPreset;wire.onclick=()=>{wireVisible=!wireVisible;wire.setAttribute('aria-pressed',String(wireVisible));draw();};
still.onclick=()=>{if(paused){paused=false;canvas.hidden=false;poster.hidden=true;still.textContent='静态预览';toggleTools(true);message('ready',liveLabel());draw();}else{showPoster();toggleTools(false);still.textContent='返回三维';message('static','当前显示同一 GLB 的正面 Cycles 渲染，可随时返回三维。');}};
retry.onclick=()=>load(null);fileInput.onchange=()=>{if(fileInput.files.length)load(fileInput.files[0]);fileInput.value='';};
window.addEventListener('resize',draw);picker.hidden=false;retry.hidden=false;load(null);
})();
