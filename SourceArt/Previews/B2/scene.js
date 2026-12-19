import * as T from 'three'
import {OrbitControls} from 'three/addons/controls/OrbitControls.js'
import {GLTFLoader} from 'three/addons/loaders/GLTFLoader.js'
import {MeshoptDecoder} from 'three/addons/libs/meshopt_decoder.module.js'
import {RoomEnvironment} from 'three/addons/environments/RoomEnvironment.js'
import {buildDeck} from './deck.js'
import {glaze} from './glass.js'
import {fixture} from './fixtures.js'

const vec=(...v)=>new T.Vector3(...v)
const deg=T.MathUtils.degToRad
const bounds=node=>new T.Box3().setFromObject(node,true)
const compact=matchMedia('(max-width: 700px)').matches
const roomLoader=new GLTFLoader().setMeshoptDecoder(MeshoptDecoder).register(parser=>({
  name:'B2RoomTextures',
  loadTexture(index){
    const def=parser.json.textures[index],im=parser.json.images[def.source]
    if(!globalThis.createImageBitmap||im.bufferView==null||im.mimeType!=='image/jpeg')return null
    return (async()=>{
      const data=await parser.getDependency('bufferView',im.bufferView)
      const side=compact?384:768
      const bitmap=await createImageBitmap(new Blob([data],{type:im.mimeType}),{
        resizeWidth:side,resizeHeight:side,resizeQuality:'high',colorSpaceConversion:'none',premultiplyAlpha:'none'
      })
      const tex=new T.Texture(bitmap)
      tex.flipY=false
      tex.wrapS=tex.wrapT=T.RepeatWrapping
      tex.needsUpdate=true
      return tex
    })()
  }
}))
const fullLoader=new GLTFLoader().setMeshoptDecoder(MeshoptDecoder)
function release(root){
  const seen=new Set()
  root.traverse(o=>{
    if(!o.isMesh)return
    o.geometry.dispose()
    for(const t of Object.values(o.material))if(t?.isTexture&&!seen.has(t)){
      seen.add(t);t.image?.close?.();t.dispose()
    }
    o.material.dispose()
  })
}
async function getModel(a,solo){
  const gltf=await (solo?fullLoader:roomLoader).loadAsync(a.file)
  const model=gltf.scene
  const oriented=new T.Group()
  oriented.add(model)
  oriented.rotation.y=deg(a.rotation??-90)
  const b=bounds(oriented)
  const center=b.getCenter(vec())
  oriented.position.set(-center.x,-b.min.y,-center.z)
  const root=new T.Group()
  root.add(oriented)
  root.userData.extent=b.getSize(vec()).toArray()
  model.traverse(o=>{
    if(!o.isMesh)return
    o.castShadow=o.receiveShadow=true
    if(o.material.map)o.material.map.anisotropy=4
  })
  if(!solo&&['13','17'].includes(a.id))glaze(root,a.id)
  if(!solo)fixture(root,a)
  return root
}
function sized(root,size){
  const [x,y,z]=root.userData.extent
  const [w,d,h]=size
  const scale=w?w/x:d/z
  root.scale.set(w?w/x:scale,h?h/y:scale,d?d/z:scale)
}
function place(raw,m,a){
  const root=raw.clone()
  sized(root,m.size||a.size)
  root.position.set(m.at[0],m.at[2],-m.at[1])
  if(m.wall)root.rotation.z=m.wall*Math.PI/2
  else root.rotation.y=deg(m.yaw)
  root.userData.id=m.id
  root.userData.key=m.key
  return root
}
export function makeViewer(canvas,plan,callbacks){
  const renderer=new T.WebGLRenderer({canvas,alpha:true,antialias:true,powerPreference:'high-performance'})
  renderer.setPixelRatio(Math.min(devicePixelRatio,compact?1.4:1.75))
  renderer.shadowMap.enabled=true
  renderer.shadowMap.type=T.PCFSoftShadowMap
  renderer.shadowMap.autoUpdate=false
  renderer.toneMapping=T.ACESFilmicToneMapping
  renderer.toneMappingExposure=.91
  const scene=new T.Scene(), room=new T.Group(), stage=new T.Group()
  const env=new RoomEnvironment(),pmrem=new T.PMREMGenerator(renderer)
  scene.environment=pmrem.fromScene(env,.04).texture
  pmrem.dispose();env.dispose()
  scene.environmentIntensity=.68
  const ambient=new T.HemisphereLight(0xe2f0ff,0x8796a4,.86)
  const light=new T.DirectionalLight(0xfff2dc,2.1)
  light.castShadow=true
  light.shadow.mapSize.setScalar(compact?1024:2048)
  light.shadow.bias=-.00016
  const edge=new T.DirectionalLight(0xc2e0ff,1.15)
  edge.position.set(2,4,-6)
  scene.add(ambient,light,light.target,edge,room,stage)
  const deck=buildDeck()
  room.add(deck)
  const shadow=new T.Mesh(new T.PlaneGeometry(300,300),new T.ShadowMaterial({opacity:.26}))
  shadow.rotation.x=-Math.PI/2
  shadow.position.y=-.002
  shadow.receiveShadow=true
  stage.add(shadow)
  const camera=new T.PerspectiveCamera(37,1,.025,650)
  const controls=new OrbitControls(camera,canvas)
  controls.maxPolarAngle=Math.PI*.493
  controls.minDistance=.15
  controls.maxDistance=270
  controls.zoomToCursor=true
  controls.screenSpacePanning=true
  const modelMap=new Map(),placed=new Map()
  const marks=plan.modules.filter(m=>m.key.startsWith('RACK_')||m.id==='06').map(m=>{
    const el=document.createElement('button')
    el.className=m.id==='06'?'mark lamp':'mark'
    el.textContent=m.key.split('_').at(-1)
    el.title=m.key
    el.hidden=true
    el.onclick=()=>callbacks.locate(m.id,m.key)
    canvas.parentElement.append(el)
    return {el,p:vec(m.at[0],m.size[2]+.05,-m.at[1])}
  })
  let wireframe=false,focus=null,current=null,solo=null,original=null,assembled=null,soloRun=0,view='overview',frame=0
  const highlight=new T.Box3Helper(new T.Box3(),0xff894d)
  highlight.material.depthTest=false
  highlight.material.transparent=true
  highlight.renderOrder=10
  highlight.visible=false
  scene.add(highlight)
  function draw(){
    if(frame)return
    frame=requestAnimationFrame(()=>{
      frame=0
      if(room.visible)deck.userData.cutaway(camera,view==='plan')
      callbacks.north(controls.getAzimuthalAngle())
      renderer.render(scene,camera)
      for(const {el,p} of marks){
        el.hidden=!room.visible||view!=='plan'
        if(!el.hidden){
          const q=p.clone().project(camera)
          el.style.left=50*(1+q.x)+'%'
          el.style.top=50*(1-q.y)+'%'
          el.hidden=Math.abs(q.x)>.98||Math.abs(q.y)>.96||Math.abs(q.z)>1
        }
      }
    })
  }
  function lights(target,radius){
    light.target.position.copy(target)
    light.position.copy(target).addScaledVector(vec(-.77,1.65,.83),radius*1.8)
    Object.assign(light.shadow.camera,{left:-radius,right:radius,bottom:-radius,top:radius,near:radius*.1,far:radius*7})
    light.shadow.normalBias=radius*.00075
    light.shadow.camera.updateProjectionMatrix()
    renderer.shadowMap.needsUpdate=true
  }
  function setWire(val){
    wireframe=val
    for(const root of [...modelMap.values(),solo].filter(Boolean))root.traverse(n=>{
      if(n.isMesh)n.material.wireframe=val
    })
    draw()
  }
  function jump(eye,target){
    controls.target.copy(target)
    camera.position.copy(eye)
    camera.lookAt(target)
    controls.update()
    draw()
  }
  function fit(box,direction,fill){
    const center=box.getCenter(vec()),d=direction.normalize()
    const right=vec().crossVectors(camera.up,d).normalize(),up=vec().crossVectors(d,right)
    const tan=Math.tan(deg(camera.fov)/2)*fill
    let dist=0
    for(const x of [box.min.x,box.max.x])for(const y of [box.min.y,box.max.y])for(const z of [box.min.z,box.max.z]){
      const v=vec(x,y,z).sub(center)
      dist=Math.max(dist,v.dot(d)+Math.max(Math.abs(v.dot(right))/camera.aspect,Math.abs(v.dot(up)))/tan)
    }
    jump(center.clone().addScaledVector(d,dist),center)
  }
  function pose(key){
    view=key
    const flat=room.visible&&view!=='overview'&&view!=='shell'&&view!=='focus'
    camera.fov=flat?({inside:72,maze:52,entry:56,plan:7}[view]||37):37
    controls.maxDistance=view==='plan'?1600:270
    camera.near=view==='plan'?3:.025
    camera.far=view==='plan'?2600:650
    camera.updateProjectionMatrix()
    const exterior=room.visible&&key==='shell'
    deck.visible=!exterior
    for(const [id,objects] of placed)for(const obj of objects)obj.visible=exterior===(id==='16')
    if(!room.visible){
      if(!solo)return
      const b=bounds(solo),c=b.getCenter(vec()),r=b.getSize(vec()).length()
      lights(c,r*.75)
      const sideTop=['07','08','16'].includes(current.id)
      const dirs={front:[0,.003,1],back:[0,.003,-1],left:[-1,.003,0],right:[1,.003,0],top:sideTop?[.0001,1,0]:[0,1,.0001],iso:[.77,.43,1]}
      const dir=dirs[key]||dirs.iso
      fit(b,vec(...dir),canvas.clientHeight<470?.55:.68)
      return
    }
    const top=key==='plan'
    const portrait=camera.aspect<.85
    const target=vec(0,1.6,-28)
    lights(target,41)
    if(key==='focus'&&focus){
      const b=bounds(focus)
      const wall=focus.rotation.z
      const dir=wall?vec(-Math.sign(wall),.22,.32):vec(.6,.64,1)
      fit(b,dir,.56)
      lights(b.getCenter(vec()),Math.max(6,b.getSize(vec()).length()))
    }else if(key==='entry')jump(vec(0,1.68,5.8),vec(0,1.5,-10))
    else if(key==='maze')jump(vec(4,5.8,-12.6),vec(-1,1.25,-23.5))
    else if(key==='terminal')jump(vec(1,7.9,-31),vec(0,2,-58))
    else if(key==='inside')jump(vec(-2.4,2.42,-56.82),vec(.7,1.34,-60.6))
    else{
      const box=new T.Box3(vec(-18.6,0,-64.6),vec(18.6,top?0:9,8.6))
      const dir=top?(camera.aspect>1.15?vec(.0001,1,0):vec(0,1,.0001)):portrait?vec(.18,1.72,1):vec(1.25,1.65,.76)
      fit(box,dir,top?(portrait?.78:.88):portrait?.78:.89)
      if(!top){
        controls.target.y-=2.95
        camera.position.y-=2.95
        controls.update()
      }
    }
  }
  function resize(){
    const w=canvas.clientWidth,h=canvas.clientHeight
    if(!w||!h)return
    renderer.setSize(w,h,false)
    camera.aspect=w/h
    camera.updateProjectionMatrix()
    pose(view)
  }
  new ResizeObserver(resize).observe(canvas.parentElement)
  controls.addEventListener('change',draw)
  resize()
  function select(obj){
    focus=obj
    highlight.visible=!!obj&&room.visible
    if(obj)highlight.box.copy(bounds(obj)).expandByScalar(.035)
    draw()
  }
  function showRoom(key,id,where){
    soloRun++
    stage.visible=false
    room.visible=true
    controls.maxPolarAngle=Math.PI*.495
    const obj=placed.get(id)?.find(o=>!where||o.userData.key===where)
    select(obj)
    pose(key)
  }
  async function single(a,orientation='iso'){
    const run=++soloRun
    current=a
    room.visible=false;stage.visible=true
    controls.maxPolarAngle=Math.PI
    highlight.visible=false
    if(solo){
      stage.remove(solo)
      if(assembled!==original)release(assembled)
      release(original)
      solo=original=assembled=null
    }
    draw()
    if(!a.file)return
    const raw=await getModel(a,true)
    if(run!==soloRun){release(raw);return}
    original=assembled=raw
    if(['06','13','17'].includes(a.id)){
      assembled=raw.clone()
      assembled.traverse(o=>{if(o.isMesh)o.material=o.material.clone()})
      if(a.id==='06')fixture(assembled,a)
      else glaze(assembled,a.id)
    }
    solo=assembled
    sized(solo,a.size)
    stage.add(solo)
    setWire(wireframe)
    pose(orientation)
  }
  function proportional(metric){
    if(!solo)return
    stage.remove(solo)
    solo=metric?assembled:original
    stage.add(solo)
    setWire(wireframe)
    if(metric)sized(solo,current.size)
    else solo.scale.setScalar((current.size[1]||1)/solo.userData.extent[2])
    pose(view)
  }
  async function assemble(){
    let queue=[...plan.assets,...plan.reuse].filter(a=>a.file&&plan.modules.some(m=>m.id===a.id))
    const total=queue.length
    let done=0
    async function run(){
      while(queue.length){
        const a=queue.shift()
        try{
          const raw=await getModel(a,false)
          modelMap.set(a.id,raw)
          const objects=plan.modules.filter(m=>m.id===a.id).map(m=>place(raw,m,a))
          placed.set(a.id,objects)
          for(const o of objects)o.visible=(view==='shell')===(a.id==='16')
          room.add(...objects)
          if(wireframe)setWire(true)
          renderer.shadowMap.needsUpdate=true
          draw()
        }catch(e){callbacks.error(a.id,e)}
        callbacks.progress(++done,total)
      }
    }
    await Promise.all([run(),run(),run()])
  }
  let point
  canvas.addEventListener('pointerdown',e=>point=[e.clientX,e.clientY])
  canvas.addEventListener('pointerup',e=>{
    if(!room.visible||!point||e.button||Math.hypot(point[0]-e.clientX,point[1]-e.clientY)>5)return
    const b=canvas.getBoundingClientRect(),ray=new T.Raycaster()
    ray.setFromCamera(new T.Vector2(2*(e.clientX-b.x)/b.width-1,1-2*(e.clientY-b.y)/b.height),camera)
    let obj=ray.intersectObjects([...placed.values()].flat().filter(o=>o.visible),true)[0]?.object
    while(obj&&!obj.userData.id)obj=obj.parent
    if(obj&&!obj.userData.id.startsWith('B3_')){select(obj);callbacks.pick(obj.userData)}
  })
  return {showRoom,single,setWire,proportional,assemble,pose,draw}
}
