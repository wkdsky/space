import * as T from 'three';
import {OrbitControls} from 'three/addons/controls/OrbitControls.js';
import {GLTFLoader} from 'three/addons/loaders/GLTFLoader.js';
import {MeshoptDecoder} from 'three/addons/libs/meshopt_decoder.module.js';
import {RoomEnvironment} from 'three/addons/environments/RoomEnvironment.js';
import {locations} from './layout.js';
import {BridgeDrive,cameras} from './bridge.js';
import {ValveControls} from './valves.js';
import {makeBasin} from './basin.js';

const vector=(...xyz)=>new T.Vector3(...xyz);
const rad=T.MathUtils.degToRad;
const bounds=o=>new T.Box3().setFromObject(o,true);
// Decode embedded Tripo JPEG maps in series, directly at the viewport resolution.
// The download always points to the untouched full-resolution GLB.
let decoding=Promise.resolve();
function previewLoader(small){
  return new GLTFLoader().setMeshoptDecoder(MeshoptDecoder).register(parser=>({
    name:'B3PreviewTextures',
    loadTexture(index){
      const def=parser.json.textures[index],image=parser.json.images[def.source];
      if(!globalThis.createImageBitmap||image.bufferView==null||image.mimeType!=='image/jpeg')return null;
      const side=['stone','steel','grate'].includes(image.name)?512:
        small?(innerWidth<760?384:640):(innerWidth<760?1024:1536);
      const ready=decoding.then(async()=>{
        const bytes=await parser.getDependency('bufferView',image.bufferView);
        const bitmap=await createImageBitmap(new Blob([bytes],{type:image.mimeType}),{
          resizeWidth:side,resizeHeight:side,resizeQuality:'high',colorSpaceConversion:'none',premultiplyAlpha:'none'
        });
        const texture=new T.Texture(bitmap);
        texture.flipY=false;texture.wrapS=texture.wrapT=T.RepeatWrapping;
        texture.needsUpdate=true;
        return texture;
      });
      decoding=ready.then(()=>{},()=>{});
      return ready;
    }
  }));
}
const roomLoader=previewLoader(true),itemLoader=previewLoader(false);
const surfaceNames=['map','normalMap','metalnessMap','roughnessMap','aoMap','emissiveMap'];

async function prepare(file,small){
  const raw=(await (small?roomLoader:itemLoader).loadAsync(file)).scene;
  const root=new T.Group();
  raw.rotation.y=-Math.PI/2;
  const b=bounds(raw),center=b.getCenter(vector());
  raw.position.set(-center.x,-b.min.y,-center.z);
  root.add(raw);
  raw.traverse(n=>{
    if(n.isMesh)n.castShadow=n.receiveShadow=!n.material.transparent;
  });
  return root;
}

function release(root){
  const maps=new Set();
  root.traverse(n=>{
    if(!n.isMesh)return;
    n.geometry.dispose();
    for(const key of surfaceNames)if(n.material[key])maps.add(n.material[key]);
    n.material.dispose();
  });
  for(const t of maps){t.image.close?.();t.dispose()}
}

// Only the assembled view is sectioned. The original mesh and model download are preserved.
function section(material,id,uniforms){
  const discard={
    East:'if(cut && lookDir.x>.13)discard;',
    West:'if(cut && lookDir.x<-.13)discard;',
    North:'if(cut && lookDir.y<-.13)discard;',
    South:'if(cut && lookDir.y>.13)discard;',
    '01':`if(cabin && p.y>0.911)discard;`,
  }[id];
  if(!discard)return;
  material.customProgramCacheKey=()=>id;
  material.onBeforeCompile=s=>{
    Object.assign(s.uniforms,uniforms);
    s.vertexShader='varying vec3 p;\n'+s.vertexShader.replace('#include <project_vertex>','#include <project_vertex>\np=(modelMatrix*vec4(transformed,1.)).xyz;');
    s.fragmentShader='varying vec3 p;uniform bool cabin;uniform bool cut;uniform vec2 lookDir;\n'+s.fragmentShader.replace('#include <clipping_planes_fragment>','#include <clipping_planes_fragment>\n'+discard);
  };
}
export class Studio {
  constructor(container,select){
    const renderer=this.renderer=new T.WebGLRenderer({antialias:true,alpha:true,powerPreference:'high-performance'});
    renderer.setPixelRatio(Math.min(2,devicePixelRatio));
    renderer.toneMapping=T.ACESFilmicToneMapping;
    renderer.toneMappingExposure=1.13;
    renderer.shadowMap.enabled=true;renderer.shadowMap.type=T.PCFSoftShadowMap;
    container.append(renderer.domElement);
    this.scene=new T.Scene();
    this.camera=new T.PerspectiveCamera(38,1,.013,360);
    this.controls=new OrbitControls(this.camera,renderer.domElement);
    this.controls.minDistance=.13;this.controls.maxDistance=155;this.controls.zoomSpeed=1.08;
    this.uniforms={cabin:{value:false},cut:{value:true},lookDir:{value:new T.Vector2()}};
    this.room=new T.Group();this.scene.add(this.room);
    this.table=new Map();
    this.surfaces=makeBasin(this.room);
    this.state={view:'总览',ice:true,cut:true,wire:false};
    this.drive=new BridgeDrive(this);
    this.valves=new ValveControls(this);
    this.token=0;
    this.scene.add(new T.HemisphereLight(0xe5f4ff,0x718fa9,1.35));
    const key=new T.DirectionalLight(0xffefe2,2.24);key.position.set(-19,32,16);key.castShadow=true;
    Object.assign(key.shadow.camera,{left:-32,right:32,top:32,bottom:-32,near:1,far:95});
    key.shadow.camera.updateProjectionMatrix();
    key.shadow.mapSize.set(2048,2048);key.shadow.bias=-.00025;key.shadow.normalBias=.024;
    this.key=key;this.scene.add(key);
    const fill=new T.DirectionalLight(0xb1ddff,1.6);fill.position.set(7,6,-12);this.scene.add(fill);
    const pmrem=new T.PMREMGenerator(renderer),env=new RoomEnvironment();
    this.scene.environment=pmrem.fromScene(env,.035).texture;env.dispose();pmrem.dispose();
    this.scene.environmentIntensity=.42;
    this.pedestal=new T.Mesh(new T.CircleGeometry(1,100),new T.ShadowMaterial({opacity:.31}));
    this.pedestal.rotation.x=-Math.PI/2;this.pedestal.receiveShadow=true;this.pedestal.visible=false;
    this.scene.add(this.pedestal);
    this.controls.addEventListener('change',()=>this.draw());
    this.controls.addEventListener('start',()=>{this.moved=true});
    new ResizeObserver(()=>{
      const w=container.clientWidth,h=container.clientHeight;
      if(w<4||h<4)return;
      renderer.setSize(w,h);this.updateAspect();
      if(!this.moved)this.frame();
      this.draw();
    }).observe(container);
    let down;
    renderer.domElement.addEventListener('pointerdown',e=>{down=[e.clientX,e.clientY]});
    renderer.domElement.addEventListener('pointerup',e=>{
      if(!down||this.state.id||e.button!==0||Math.hypot(e.clientX-down[0],e.clientY-down[1])>4)return;
      const rect=renderer.domElement.getBoundingClientRect();
      const ray=new T.Raycaster();
      ray.setFromCamera({x:(e.clientX-rect.left)*2/this.viewWidth-1,y:1-(e.clientY-rect.top)*2/this.viewHeight},this.camera);
      const hit=ray.intersectObjects([...this.table.values(),this.drive.root].flat().filter(o=>o?.visible)).find(({object,point:p})=>{
        const id=object.userData.id;
        if(!object.visible||id==='00'&&this.state.cut)return false;
        if(id==='01'&&this.uniforms.cabin.value&&p.y>.93)return false;
        return true;
      });
      if(hit){
          const selected=hit.object.userData.id;
          if(hit.object.userData.valve!=null)this.valves.turn(hit.object.userData.valve);
          else if(selected==='02A'&&this.state.view==='中控室'&&this.drive.root)this.activate?.();
          else if(selected)select(selected);
        }
    });
    this.frame();
  }
  updateAspect(){
    const {clientWidth:w,clientHeight:h}=this.renderer.domElement;
    const split=this.state.view==='阀门';
    this.viewWidth=split&&w>=h?Math.round(w*.56):w;
    this.viewHeight=split&&w<h?Math.round(h*.48):h;
    this.camera.aspect=this.viewWidth/this.viewHeight;
    this.camera.updateProjectionMatrix();
  }
  draw(){
    if(this.waiting)return;
    this.waiting=requestAnimationFrame(()=>{
      this.waiting=0;
      const dir=this.camera.position.clone().sub(this.controls.target).normalize();
      this.uniforms.lookDir.value.set(dir.x,dir.z);
      if(this.state.view==='阀门')this.valves.render();
      else this.renderer.render(this.scene,this.camera);
    });
  }
  async addBridge(file){
    this.drive.attach(await roomLoader.loadAsync(file));
    this.apply();
  }
  async add(asset){
    const id=asset.id;
    const template=await prepare(asset.file,true);
    const [w,d,h]=locations[id][2];
    template.scale.copy(vector(w,h,d).divide(bounds(template).getSize(vector())));
    template.updateMatrixWorld(true);
    template.traverse(n=>{
      if(!n.isMesh)return;
      if(id==='01'&&/^(Leaf_L|Leaf_R|Portal)_/.test(n.name)){
        n.visible=false;
        return;
      }
      n.userData.id=id;
      section(n.material,id==='00'?n.name.split('_')[0]:id,this.uniforms);
      // A clipped roof or foreground wall must not cast an opaque shadow.
      if(['00','01'].includes(id))n.castShadow=false;
      if(id==='00')n.material.color.multiplyScalar(.64);
    });
    const instances=locations[id][3].map(([x,z,y,yaw=0],index)=>{
      const item=template.clone();item.position.set(x,y,z);item.rotation.y=rad(yaw);
      const mount=['01B','06','07'].includes(id)?this.valves.attach(id,index,item):item;
      this.room.add(mount);return mount;
    });
    this.table.set(id,instances);
    if(['01B','06','07'].includes(id))this.valves.onchange?.();
    this.apply();
  }
  async display(id,file){
    const token=++this.token;
    const model=await prepare(file,false);
    if(token!==this.token){release(model);return}
    this.drive.pause();
    this.dropModel();
    this.state.id=id;this.state.view='透视';this.state.focus=null;
    model.scale.setScalar(1/Math.max(...bounds(model).getSize(vector()).toArray()));
    this.model=model;this.scene.add(model);
    this.valves.showDoor(model);
    this.pedestal.position.y=-.003;this.pedestal.scale.setScalar(1.25);
    this.apply();this.frame();
  }
  dropModel(){
    if(this.model){this.scene.remove(this.model);release(this.model);this.model=null}
  }
  roomView(view,focus){
    ++this.token;this.dropModel();
    Object.assign(this.state,{id:null,view,focus});
    this.apply();this.frame();
  }
  apply(){
    const {id,ice,cut,view,wire,focus}=this.state;
    const sub=view==='水下',cabin=view==='中控室';
    this.room.visible=!id;this.pedestal.visible=Boolean(id)&&!wire;
    this.surfaces.ice.visible=ice;
    this.surfaces.water.visible=!sub;
    this.updateAspect();
    this.drive.root?.traverse(n=>{
      if(!n.isMesh)return;
      n.material.wireframe=wire;
      n.material.emissive.setHex(n.userData.id===focus?0x116364:0x000000);
    });
    this.uniforms.cabin.value=cabin;
    this.uniforms.cut.value=cut&&!sub;
    this.scene.fog=sub?new T.FogExp2(0x105172,.061):null;
    this.scene.background=sub?new T.Color(0x105172):null;
    this.scene.environmentIntensity=sub?.28:id?.37:.44;
    const radius=id?1.6:32;
    Object.assign(this.key.shadow.camera,{left:-radius,right:radius,top:radius,bottom:-radius});
    this.key.shadow.camera.updateProjectionMatrix();this.key.shadow.normalBias=id?.001:.024;
    for(const [key,nodes] of this.table)nodes.forEach((o,i)=>{
      o.visible=!(key==='01B'&&cabin);
      o.traverse(n=>{
        if(!n.isMesh)return;
        n.material.wireframe=wire;
        if(!n.userData.lens)n.material.emissive.setHex(key===focus?0x116364:0x000000);
      });
    });
    this.model?.traverse(n=>{if(n.isMesh)n.material.wireframe=wire});
    this.draw();
  }
  frame(){
    const {id,view,focus}=this.state;
    const portrait=1/this.camera.aspect;
    const aim=(target,dir,distance)=>{
      this.controls.target.copy(target);
      this.camera.position.copy(target).addScaledVector(dir.normalize(),distance);
      this.controls.update();this.moved=false;this.draw();
    };
    if(id&&this.model){
      const b=bounds(this.model),size=b.getSize(vector());
      const directions={'正面':[0,0,1],'背面':[0,0,-1],'左侧':[-1,0,0],'右侧':[1,0,0],'俯视':[0,1,.001]};
      const dir=vector(...(directions[view]||(['10','11'].includes(id)?[1,.53,.69]:id==='00'?[.42,1.13,1]:id==='09'?[.55,.88,1]:id==='04B'?[-1,.4,.61]:id==='04A'?[1,.4,.61]:[.61,.43,1])));
      const side=view==='左侧'||view==='右侧';
      const span= Math.max((side?size.z:size.x)*portrait,view==='俯视'?size.z:size.y);
      const fit=view==='透视'?size.length()*.735*Math.max(1,portrait):span;
      aim(b.getCenter(vector()),dir,Math.max(.85,fit*2.08+.33));return;
    }
    if(view==='阀门'){
      aim(vector(0,2.71,2.92),vector(.035,-.075,1),Math.max(2.02,3.56*portrait));
      return;
    }
    if(view==='桥接'){
      const [target,dir,distance]=cameras[this.drive.shot];
      const width=this.drive.shot==='全桥'?Math.max(1,1.43*portrait):Math.max(1,portrait*.93);
      aim(vector(...target),vector(...dir),distance*width);
      return;
    }
    if(focus&&this.table.has(focus)){
      const all=this.table.get(focus);
      const item=all[({'03':3,'06':3,'07':3,'08':7})[focus]??0];
      const b=bounds(item),diag=b.getSize(vector()).length();
      const dir=vector(.43,.49,1).applyQuaternion(item.quaternion);
      if(focus==='00')dir.set(.3,1,-1);
      if(focus==='01'){aim(vector(0,1.55,0),vector(.41,.91,1),16.6*Math.max(1,portrait*.98));return}
      if(focus==='03')dir.set(-.79,.47,1);
      if(focus.startsWith('02'))dir.set(.12,1.12,1).applyQuaternion(item.quaternion);
      if(focus==='08')dir.set(-1,.045,-.53);
      if(focus==='10'||focus==='11')dir.set(1,.15,-.19);
      aim(b.getCenter(vector()),dir,diag*(focus==='00'?1.37:focus==='08'?1.49:1.86)*Math.max(1,portrait*.83));return;
    }
    const scale=Math.max(1,portrait*.96);
    const presets={
      '总览':[[0,.35,5.7],[.47,1,1],88],
      '俯视':[[0,0,4],[0,1,.0001],87],
      '平台':[[0,1.28,0],[.48,1.18,1],19.3],
      '中控室':[[0,1.03,.4],[.13,1,.77],13.5],
      '入口':[[0,.85,20.1],[.25,.68,-1],38],
      '水下':[[-12.55,-2.01,11.32],[1,.036,-.35],6.3]
    };
    const [target,dir,distance]=presets[view]||presets['总览'];
    aim(vector(...target),vector(...dir),distance*scale);
  }
}
