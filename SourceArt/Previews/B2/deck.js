import * as T from 'three'
import {mergeGeometries} from 'three/addons/utils/BufferGeometryUtils.js'
import {RoundedBoxGeometry} from 'three/addons/geometries/RoundedBoxGeometry.js'

// A metric section makes the inside inspectable even if the exported shell is a closed mesh.
function builder(){
  const parts=new Map()
  function box(color,x,y,z,w,d,h,r=0){
    const geo=r?new RoundedBoxGeometry(w,h,d,1,r):new T.BoxGeometry(w,h,d).toNonIndexed()
    geo.translate(x,z,-y)
    if(!parts.has(color))parts.set(color,[])
    parts.get(color).push(geo)
  }
  function build(){
    const group=new T.Group()
    for(const [color,geos] of parts){
      const m=new T.Mesh(mergeGeometries(geos),new T.MeshStandardMaterial({color,metalness:.23,roughness:.59}))
      m.receiveShadow=true
      group.add(m)
      for(const g of geos)g.dispose()
    }
    return group
  }
  return {box,build}
}
const steel=0x657480, dark=0x28333e, trim=0x485765, light=0xbfc9cf, black=0x151d24
export function buildDeck(){
  const {box,build}=builder()
  box(dark,0,28,-.42,37.6,73.6,.74,.15)
  box(black,0,28,-.12,36.5,72.5,.11)
  for(let i=0;i<16;i++){
    const y=-8+4.5*(i+.5)
    for(let j=-2;j<=2;j++){
      const x=4*j
      box((i+j)%2?0xb7c1ca:0xb2bdc7,x,y,-.045,3.974,4.47,.09,.025)
      if(j===-2||j===2)for(const s of [-1,1]){
        box(steel,x+Math.sign(j)*1.69,y+s*1.92,.002,.23,.07,.005)
      }
    }
    for(let s of [-1,1]){
      for(const x of [12,16])box(0x36434f,s*x,y,-.045,3.972,4.47,.09,.025)
      box(0x222e38,16.94*s,y,.003,.46,4.46,.009)
      for(let t=-6;t<=6;t++)box(trim,16.94*s,y+t*.33,.01,.41,.07,.01)
    }
  }
  for(const y of [10,28,46])box(steel,0,y,-.01,35.99,.054,.022)
  const group=build()
  const walls=[]
  for(const side of [-1,1]){
    const {box,build}=builder()
    const x=n=>side*(18+n)
    box(black,x(.44),28,4.5,.48,72,9)
    for(let k=0;k<4;k++){
      const cy=1+k*18
      box(dark,x(.24),cy,4.05,.38,17.9,6.9,.14)
      box(trim,x(.09),cy,3.89,.17,16.65,5.58,.076)
      box(0x394756,x(.005),cy,3.9,.14,16.15,5.21,.06)
      box(black,x(.04),cy,8,.14,17.9,1)
      for(let i=0;i<5;i++)box(trim,x(-.04),cy,7.55+i*.21,.12,17.2,.044)
      for(let i=-1;i<=1;i++)box(dark,x(-.07),cy+4*i,3.9,.055,.075,5.12)
      for(const height of [.3,7.2,8.78])box(trim,x(.04),cy,height,.43,17.95,.44,.08)
    }
    for(const y of [-8,10,28,46,64]){
      box(steel,x(-.06),y,4.5,.81,.95,9,.16)
      box(light,x(-.45),y,4.5,.14,.64,7.84,.07)
      for(const height of [1,8])box(dark,x(-.54),y,height,.16,.69,.68,.04)
    }
    const wall=build()
    group.add(wall)
    walls.push({wall,side,alongX:true})
  }
  for(const side of [-1,1]){
    const {box,build}=builder()
    const y=28+side*36
    const cut=side<0?1.2:0
    for(let s of [-1,1]){
      box(dark,s*(18+cut)/2,y+.35*side,4.5,18-cut,.7,9,.11)
      for(let i=0;i<3;i++)box(i===2?trim:steel,s*(4+i*5.3),y+.02*side,4.55,4.94,.16,7.4,.07)
    }
    if(side<0){
      box(dark,0,y-.34,5.8,2.5,.69,6.4)
      for(const s of [-1,1]){
        box(light,s*1.38,y+.08,1.48,.35,.46,2.96,.08)
        box(steel,s*.599,y-.04,1.29,1.17,.19,2.58,.06)
        box(trim,s*.599,y+.06,1.29,.89,.035,1.91)
      }
      box(light,0,y+.08,2.85,3.08,.46,.39,.08)
      box(black,0,y+.33,2.85,1.4,.03,.11)
    }
    const wall=build()
    group.add(wall)
    walls.push({wall,side,alongX:false})
  }
  const roof=builder()
  for(let i=0;i<4;i++){
    const y=1+18*i
    roof.box(trim,0,y,9.32,36,17.98,.5)
    roof.box(black,0,y,9.02,12,17.6,.1)
    for(let j=-2;j<=2;j++)roof.box(steel,j*2.8,y,8.96,.11,17.6,.14)
    for(const s of [-1,1])roof.box(dark,s*12,y,9.01,11.92,17.94,.16)
  }
  const ceiling=roof.build()
  group.add(ceiling)
  group.userData.cutaway=(camera,top)=>{
    const p=camera.position
    ceiling.visible=p.y<8.84&&Math.abs(p.x)<18&&Math.abs(p.z+28)<36
    for(const {wall,side,alongX} of walls)wall.visible=!top&&(alongX?p.x*side<18:-(p.z+28)*side<36)
  }
  return group
}
