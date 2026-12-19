// Local design space in metres. X east, Y north, Z above the deck.
const fs = require('node:fs')
const assert = require('node:assert/strict')
const assets = [
  ['01','Rack_XL68','超长育苗母排架','移动排架',[1.2,6.8,2.4],'XL68'],
  ['02','Rack_V45','菌株移栽排架','移动排架',[1.2,4.5,2.4],'V45'],
  ['03','Rack_T32','三联全光谱样本排架','移动排架',[1.6,3.2,2.4],'T32'],
  ['04','Rack_R26','双联气雾育苗架','移动排架',[1.6,2.6,2.4],'R26'],
  ['05','Rack_S16','无菌种质转运推车','移动排架',[1.6,1.6,2.4],'S16'],
  ['06','Lamp_UVC254','上照式 UVC 灯座','培养设施',[1.5,1.5,.25]],
  ['07','Planter_Wide','宽款双槽培养台','培养设施',[2.4,4,1.2]],
  ['08','Planter_Narrow','窄款单槽培养台','培养设施',[1.2,4,1.2]],
  ['09','Autoclave','高压灭菌柜','固定设备',[1.6,2.2,2.4]],
  ['10','AeroponicPump','营养液泵站','固定设备',[1.6,2.2,2.4]],
  ['11','HepaCabinet','风淋净化机组','固定设备',[1.8,1.6,2.4]],
  ['12','BusbarWall','配电母线挡墙','固定设备',[2,.35,2.4]],
  ['13','GlassScreen','透明隔离屏','固定设备',[2,.15,2.4]],
  ['14A','Mantis_Adult','成体 · 常态','影螳',[2.5,2.1,null]],
  ['14B','Mantis_Adult_Attack','成体 · 攻击','影螳',[2.5,2.1,null]],
  ['15A','Mantis_Nymph','若虫 · 常态','影螳',[null,.85,null]],
  ['15B','Mantis_Nymph_Attack','若虫 · 攻击','影螳',[null,.85,null]],
  ['16','RoomShell','光培舱建筑外壳','建筑',[36,72,9]],
  ['17','GlassTerminal','北端玻璃机房','建筑',[20,8,4.5]]
].map(([id,stem,label,group,size,sku])=>({id,name:'SM_B2_'+stem,label,group,size,sku}))
const fixed = {
  '09':'Q01 Q03 Q04 Q05 Q07 Q08 P2_EAST_ARM',
  '10':'Q02 CENTRAL_STEP_SOUTH CENTRAL_STEP_MIDDLE Q06 P1_WEST_ARM P2_SOUTH_ARM',
  '11':'G_west_shoulder north_left_cabinet main_cap right_cap upper_cab',
  '12':'M_west_stop_panel H_west_shoulder H_east_shoulder N_west_stop_foot K_base north_cab short_cab',
  '13':'F_east_service_screen right_glass west_glass east_glass north_glass O_isolation_glass'
}
const skuForKey = Object.fromEntries(Object.entries(fixed).flatMap(([id,list])=>list.split(' ').map(k=>[k,id])))
const repeat = {
  Q04:[1,2],P2_EAST_ARM:[1,2],Q06:[2,1],P1_WEST_ARM:[1,3],P2_SOUTH_ARM:[4,1],
  main_cap:[5,1],upper_cab:[1,2]
}
const round = n=>Math.round(n*100000)/100000
// Fit the instances to the 56 cm player capsule. Keep the source drawings
// and GLBs intact. Grow only the specified edges (west, east, south, north).
const rackGrowth = {
  RACK_A:[.67,.13,0,0], RACK_B:[.12,.12,0,0], RACK_C:[.12,.12,0,0],
  // Align the west faces with A. Leave 1.19 m for the handle between Z and E.
  RACK_D:[.47,-.07,.08,.08], RACK_Z:[.47,-.07,.08,.08],
  RACK_N:[0,0,.14,0], RACK_M:[0,.28,0,0],
  RACK_G:[.29,0,0,0], RACK_H:[0,.29,0,0], RACK_J:[.30,0,0,0]
}
function buildPlan(file){
  const lines=fs.readFileSync(file,'utf8').trim().split(/\r?\n/).slice(1)
  assert.equal(lines.length,63)
  const rows=lines.map(line=>{
    const [category,key,,a,b,c,d,w,l,h,axis]=line.split(',')
    assert.equal(round(b-a),+w,key)
    assert.equal(round(d-c),+l,key)
    const id = key.startsWith('RACK_')?assets.find(o=>o.sku && category.includes(o.sku)).id
      :key.startsWith('UV_LAMP_')?'06':key.startsWith('PLANTER_WIDE_')?'07':key.startsWith('PLANTER_NARROW_')?'08'
      :key==='B2_ROOM_SHELL'?'16':key==='B2_NORTH_COMPUTER_ROOM'?'17':skuForKey[key]
    if(!id)assert(['B2_SOUTH_AIRLOCK','B2_CENTRAL_LIT_ZONE'].includes(key))
    let turn=key.startsWith('RACK_')?axis.includes('±X'):key==='upper_cab'||(id==='13' && +l>+w)
    const [west,east,south,north]=rackGrowth[key]||[0,0,0,0]
    const rect=[a-west,+b+east,c-south,+d+north].map(round)
    return {id,key,rect,h:+h,yaw:turn?90:0}
  })
  const byKey=Object.fromEntries(rows.map(r=>[r.key,r]))
  assert.equal(Object.keys(byKey).length,63)
  // Check the true corner-to-corner distance as well as parallel-sided slots.
  for(const [key,others] of Object.entries({
    A:'PLANTER_WIDE_WEST Q05 Q06', B:'Q02 Q03 Q04', C:'Q01 Q02',
    D:'PLANTER_WIDE_WEST Q01 RACK_Z', Z:'PLANTER_WIDE_WEST',
    N:'Q06 N_west_stop_foot', M:'RACK_L', G:'G_west_shoulder',
    H:'H_east_shoulder', J:'RACK_K'
  })){
    const [x,X,y,Y]=byKey['RACK_'+key].rect
    for(const other of others.split(' ')){
      const [a,b,c,d]=byKey[other].rect
      const gap=Math.hypot(Math.max(0,x-b,a-X),Math.max(0,y-d,c-Y))
      assert(round(gap)<=.52,key+' bypass at '+other)
    }
  }
  const modules=[]
  for(const {id,key,rect,h,yaw} of rows){
    if(!id)continue
    let [x0,x1,y0,y1]=rect
    // Seat the two intersecting junctions against the continuous northern strip.
    if(key==='upper_cab')y1=byKey.north_cab.rect[2]
    if(key==='west_glass')y1=byKey.north_glass.rect[2]
    const nxAuto=['12','13'].includes(id)
    const [nx,ny]=repeat[key]||[nxAuto?Math.max(1,Math.round((x1-x0)/2)):1,
      id==='07'?7:id==='08'?5:id==='13'?Math.max(1,Math.round((y1-y0)/2)):1]
    const w=(x1-x0)/nx,l=(y1-y0)/ny
    for(let i=0;i<nx;i++)for(let j=0;j<ny;j++){
      const x=x0+(i+.5)*w,y=y0+(j+.5)*l
      modules.push({id,key,at:[round(x),round(y),0],yaw,size:(yaw?[l,w,h]:[w,l,h]).map(round)})
    }
  }
  assert.equal(modules.filter(m=>m.key.startsWith('RACK_')).length,16)
  assert.equal(modules.filter(m=>m.id==='06' && Math.abs(m.at[0])===15).length,8)
  assert.equal(new Set(modules.map(m=>m.key)).size,61)
  const boxes=[]
  for(const m of modules){
    const [x,y]=m.at, [w,l]=m.yaw?[m.size[1],m.size[0]]:m.size
    assert(Math.abs(x)+w/2<=18.0001 && Math.abs(y-28)+l/2<=36.0001)
    if(m.id==='16')continue
    for(const b of boxes)assert(Math.abs(b.x-x)>=(b.w+w)/2-.0001 || Math.abs(b.y-y)>=(b.l+l)/2-.0001,m.key+' intersects '+b.key)
    boxes.push({x,y,w,l,key:m.key})
  }
  // The brief specifies four individuals on each wall but no patrol phases.
  for(const side of [-1,1])for(let i=0;i<4;i++){
    const id=i%2?'15A':'14A'
    modules.push({id,key:(side<0?'W':'E')+'-'+(i+1),at:[18*side,5+i*18,5.45],yaw:0,wall:side})
  }
  // Mirror the B3 devices about the central aisle, facing the south entrance.
  for(const [id,size,x,y,yaw] of [
    ['02A',[2,.85,1.55],0,60.6,0],['02B',[1.35,.78,1.48],2.9,60.5,-25],
    ['02C',[.88,.65,1.52],5.2,59,-60],['02D',[.9,.8,2.15],1.45,62.8,0],['02E',[1,.85,1.85],0,62.8,0]
  ])for(const sign of x?[-1,1]:[1]){
    // The terminal's measured inner floor sits 0.26 m above the hall floor.
    modules.push({id:'B3_'+id,key:'B3_'+id+(x?sign>0?'_E':'_W':''),at:[sign*x,y,.26],yaw:sign*yaw,size})
  }
  return {rows,modules}
}
module.exports={assets,buildPlan}
