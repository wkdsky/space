import * as T from 'three'
import {mergeGeometries} from 'three/addons/utils/BufferGeometryUtils.js'
import {RoundedBoxGeometry} from 'three/addons/geometries/RoundedBoxGeometry.js'

// Inset details derived from the top drawings, kept separate from the P2 exports.
function kit(){
  const group=new T.Group()
  const pieces=new Map()
  function add(color,g){
    if(!pieces.has(color))pieces.set(color,[])
    pieces.get(color).push(g.index?g.toNonIndexed():g)
  }
  function bar(c,x,z,y,w,d,h,ang=0){
    const geometry=new T.BoxGeometry(w,h,d)
    geometry.rotateY(ang)
    geometry.translate(x,y,z)
    add(c,geometry)
  }
  function finish(){
    for(const [c,p] of pieces){
      const material=new T.MeshStandardMaterial({color:c,metalness:.42,roughness:.38})
      const mesh=new T.Mesh(mergeGeometries(p),material)
      mesh.castShadow=mesh.receiveShadow=true
      group.add(mesh)
      for(const geo of p)geo.dispose()
    }
    return group
  }
  return {add,bar,finish}
}
function emitter(){
  const {add,bar,finish}=kit()
  const border=0x444e5a,metal=0x343c44
  const plate=new RoundedBoxGeometry(1.052,.132,1.052,2,.065)
  plate.scale(1,.075,1)
  plate.translate(0,.234,0)
  add(0x10151c,plate)
  for(let i=-3;i<=3;i++){
    bar(metal,i*.116,0,.245,.019,.945,.01)
    bar(metal,0,i*.116,.245,.945,.019,.01)
  }
  for(const s of [-1,1]){
    bar(border,s*.48,0,.244,.032,.884,.012)
    bar(border,0,s*.48,.244,.884,.032,.012)
    bar(metal,0,0,.242,1.282,.016,.008,s*Math.PI/4)
    for(const t of [-1,1])bar(border,.457*s,.457*t,.244,.078,.032,.012,s*t*Math.PI/4)
  }
  return finish()
}
export function fixture(root,a){
  if(a.id!=='06')return
  const top=emitter()
  const [x,y,z]=root.userData.extent
  top.scale.set(x/1.5,y/.25,z/1.5)
  root.children[0].scale.y*=.934
  root.children[0].position.y*=.934
  root.add(top)
}
