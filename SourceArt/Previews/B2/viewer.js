import {makeViewer} from './scene.js'

const $=q=>document.querySelector(q)
const icons={
  menu:'M4 5h16M4 12h16M4 19h16',
  room:'M3 3h18v18H3z M9 3v8H3m12 10v-8h6M9 16v5',
  cube:'M12 2l9 5v10l-9 5-9-5V7zM3 7l9 5 9-5M12 12v10',
  mesh:'M12 2l9 5v10l-9 5-9-5V7zM3 7l9 5 9-5M12 12v10M3 17l9-15 9 15M3 7l9 15 9-15',
  reset:'M3 4v6h6 M3 10a9 9 0 1 1 1.5 7',
  full:'M4 9V4h5m6 0h5v5m0 6v5h-5M9 20H4v-5',
  search:'M17 10A7 7 0 1 1 3 10a7 7 0 1 1 14 0m-2 5 6 6',
  close:'M5 5l14 14M19 5 5 19'
}
for(const el of document.querySelectorAll('[data-icon]'))el.insertAdjacentHTML('afterbegin',
  '<svg width="19" height="19" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="'+icons[el.dataset.icon]+'"/></svg>')
const press=(el,val)=>el.setAttribute('aria-pressed',String(val))
const btn=(label,fn)=>{const b=document.createElement('button');b.textContent=label;b.onclick=fn;return b}
const photo=(src,alt='')=>Object.assign(document.createElement('img'),{src,alt})
const views={overview:'全舱',plan:'俯视',entry:'入口',maze:'排架区',terminal:'机房',inside:'室内',shell:'外壳'}
const viewFor=r=>({正面:'front',背面:'back',左侧:'left',侧面:'left',右侧:'right',俯视:'top',俯视剖面:'top',南向剖面:'front',北向剖面:'back',侧墙立面:'left'})[r.label.split(' · ')[0]]||'iso'
const num=n=>Number(n.toFixed(2))
const loading=$('#load')
function failure(e){console.error(e);loading.hidden=false;loading.querySelector('span').textContent='载入失败，请刷新页面';loading.querySelector('div').hidden=true}
async function init(){
  const data=globalThis.B2_OFFLINE||await (await fetch('./scene.json')).json()
  const {assets,modules}=data
  const find=id=>assets.find(a=>a.id===id)
  const keys=id=>[...new Set(modules.filter(m=>m.id===id).map(m=>m.key))]
  let selected=null,where=null,mode='room',roomPose='overview',angle='iso',metric=true,epoch=0,wire=false
  let progress=0,failed=[]
  const updateLoad=()=>{
    if(mode!=='room')return
    loading.hidden=progress===1&&!failed.length
    $('#load span').textContent=failed.length?'未能载入 '+failed.join('、'):'正在载入场景 · '+Math.round(progress*100)+'%'
    $('#load i').style.width=(progress*100)+'%'
  }
  const viewer=makeViewer($('#canvas'),data,{
    north:az=>$('#compass svg').style.transform='rotate('+az+'rad)',
    error:(id,e)=>{failed.push(id);console.error(id,e)},
    progress:(n,total)=>{progress=n/total;updateLoad()},
    locate:(id,key)=>showRoom('focus',find(id),key),
    pick:({id,key})=>{selected=find(id);where=key;roomPose='picked';heading();syncList(true);toolbar()}
  })
  $('#count').textContent=assets.length+' 款'
  function menu(open){document.body.classList.toggle('open',open);$('#scrim').hidden=!open}
  $('#menu').onclick=()=>menu(!document.body.classList.contains('open'))
  $('#scrim').onclick=()=>menu(false)
  function syncList(scroll){
    for(const b of document.querySelectorAll('#list button')){
      const on=selected?.id===b.dataset.id
      b.setAttribute('aria-current',String(on))
      if(on&&scroll)b.scrollIntoView({block:'nearest'})
    }
  }
  function directory(){
    const list=$('#list'),search=$('#search').value.trim().toLowerCase()
    list.replaceChildren()
    let last
    for(const a of assets){
      const ids=keys(a.id)
      if(![a.id,a.sku,a.label,a.group,a.name,...ids].join(' ').toLowerCase().includes(search))continue
      if(last!==a.group)list.append(Object.assign(document.createElement('h2'),{textContent:last=a.group}))
      const b=btn('',()=>{
        menu(false)
        if(mode==='solo'||!ids.length||a.id==='16')showSolo(a)
        else {
          const term=search.toUpperCase()
          showRoom('focus',a,ids.find(k=>k.toUpperCase()===term)||ids[0])
        }
      })
      b.dataset.id=a.id
      const info=document.createElement('span')
      info.append(a.label,Object.assign(document.createElement('small'),{textContent:a.id+(a.sku?' · '+a.sku:'')+'  /  '+(ids.length?ids.length+' 处':'姿态参考')}))
      const thumb=a.refs.find(r=>r.label==='等轴测'||r.label==='轴测剖面')||a.refs[0]
      b.append(photo(thumb.url),info)
      list.append(b)
    }
    if(!list.childElementCount)list.append(Object.assign(document.createElement('p'),{textContent:'未找到匹配的模型'}))
    syncList(false)
  }
  function rackInstance(a){
    if(a?.sku)return modules.find(m=>m.id===a.id&&(!where||m.key===where))
  }
  function heading(){
    const a=selected
    const single=mode==='solo'
    $('#ref').hidden=!single
    $('#compass').hidden=single
    press($('#room'),!single);press($('#solo'),single)
    $('#tag').textContent=a?'B2  /  '+a.id+(a.sku?'   '+a.sku:''):'NOCTIS   /   B2'
    $('h1').textContent=a?a.label:({overview:'光培舱剖视',plan:'全舱俯视',entry:'南端气闸',maze:'排架通道',terminal:'北端机房',inside:'机房内部',shell:'光培舱外壳'})[roomPose]
    const size=rackInstance(a)?.size??a?.size
    const dims=size?.includes(null)?(a.id.startsWith('14')?'体长 2.1 m · 翼展 2.5 m':'体长 0.85 m'):size?.join(' × ')+' m'
    $('#metrics').textContent=a?dims+(single?'  ·  '+(a.faces||0).toLocaleString()+' 三角面':''):
      ({inside:'20 × 8 × 4.5 m  ·  B3 终端复用',terminal:'20 × 8 × 4.5 m  ·  玻璃透光预览',shell:'36 × 72 × 9 m  ·  Tripo P2.0',plan:'16 台移动架  ·  8 盏 UVC 灯'})[roomPose]||'36 × 72 × 9 m  ·  中央通路 20 m'
    $('#metrics').dataset.target=$('#metrics').textContent
    $('#location').hidden=single||!a
    if(!single&&a){
      const ids=keys(a.id),index=ids.indexOf(where)
      const row=data.rows.find(r=>r.key===where)
      const mod=modules.find(m=>m.key===where)
      const [x,y,z]=mod.at
      const rect=row?.rect
      const px=rect?(rect[0]+rect[1])/2:x,py=rect?(rect[2]+rect[3])/2:y
      $('#cycle').textContent=where+(ids.length>1?'  ·  '+(index+1)+'/'+ids.length+'  换点位':'')
      $('#cycle').disabled=ids.length===1
      $('#cycle').onclick=()=>showRoom('focus',a,ids[(index+1)%ids.length])
      $('#location span').textContent='X '+num(px)+'   Y '+num(py)+'   Z '+z+' m'+(a.sku?' · '+(mod.yaw?'东西向':'南北向'):'')
    }
  }
  function toolbar(){
    const bar=$('#views')
    bar.replaceChildren()
    function add(text,action,on=false){
      const b=btn(text,action);press(b,on);bar.append(b)
    }
    if(mode==='room'){
      if(selected){
        add('全舱',()=>showRoom())
        if(selected.id!=='16')add('定位',()=>showRoom('focus',selected,where),roomPose==='focus')
        if(selected.id==='17')add('室内',()=>showRoom('inside'))
        add('单件比对',()=>showSolo(selected))
      }else for(const [key,label] of Object.entries(views))add(label,()=>showRoom(key),roomPose===key)
    }else{
      add('立体',()=>{angle='iso';viewer.pose(angle);toolbar()},angle==='iso')
      const detail=({ '06':'格栅','13':'玻璃','17':'玻璃' })[selected.id]
      add(detail?'装配效果':'设计尺寸',()=>{metric=true;viewer.proportional(true);toolbar()},metric)
      add('原始比例',()=>{metric=false;viewer.proportional(false);toolbar()},!metric)
      $('#tag').textContent='B2  /  '+selected.id+(selected.sku?'   '+selected.sku+'  ·  '+rackInstance(selected).key:'')+
        (metric&&detail?'  ·  '+detail+'预览':'')+(['15A','15B'].includes(selected.id)?'  ·  已清理浮面':'')
      $('#metrics').textContent=(metric?'':'目标尺寸  ')+$('#metrics').dataset.target
      if(keys(selected.id).length&&selected.id!=='16')add('定位',()=>showRoom('focus',selected,where||keys(selected.id)[0]))
      else add('全舱',()=>showRoom())
    }
  }
  function reference(index,align){
    const r=selected.refs[index]
    $('#paper img').src=r.url
    $('#paper img').alt=selected.label+' '+r.label
    $('#refnote').textContent=r.used?'Tripo 输入图':'装配参考图'
    for(const [i,b] of [...$('#tabs').children].entries())press(b,i===index)
    if(align){
      angle=viewFor(r)
      if(r.label==='侧面')angle='right'
      if(selected.group==='影螳'||selected.id==='09')angle=({left:'right',right:'left'})[angle]||angle
      viewer.pose(angle);toolbar()
    }
  }
  function showRoom(p='overview',a=null,key=null){
    ++epoch
    mode='room';selected=a;where=key;roomPose=p
    heading();toolbar();syncList(true);updateLoad()
    viewer.showRoom(p,a?.id,key)
  }
  async function showSolo(a){
    const run=++epoch
    if(selected!==a)where=null
    selected=a;mode='solo';angle='iso';metric=true
    heading();toolbar();syncList(true)
    $('#tabs').replaceChildren(...a.refs.map((r,i)=>{
      const b=btn(r.label,()=>reference(i,true))
      b.prepend(photo(r.url));return b
    }))
    reference(0,false)
    loading.hidden=false
    $('#load span').textContent='正在载入模型'
    $('#load i').style.width='60%'
    try{
      await viewer.single(a.sku?{...a,size:rackInstance(a).size}:a,angle)
      if(run===epoch){
        viewer.proportional(metric);viewer.pose(angle);loading.hidden=true
        if(!a.file){loading.hidden=false;$('#load span').textContent='等待导出'}
      }
    }catch(e){if(run===epoch)failure(e)}
  }
  $('#search').oninput=directory
  $('#room').onclick=()=>showRoom()
  $('#solo').onclick=()=>showSolo(selected||assets[0])
  $('#reset').onclick=()=>{if(mode==='room')showRoom();else{angle='iso';viewer.pose(angle);toolbar()}}
  $('#wire').onclick=()=>{wire=!wire;press($('#wire'),wire);viewer.setWire(wire)}
  $('#full').onclick=()=>document.fullscreenElement?document.exitFullscreen():document.documentElement.requestFullscreen()
  if(!document.fullscreenEnabled)$('#full').hidden=true
  $('#paper').onclick=$('#zoom').onclick=()=>{$('#zoomed img').src=$('#paper img').src;$('#zoomed').showModal()}
  $('#zoomed').onclick=()=>$('#zoomed').close()
  document.addEventListener('keydown',ev=>{
    if(ev.target.matches('input')||$('#zoomed').open)return
    if(ev.key==='Escape'){menu(false);showRoom()}
    if(mode==='solo'&&['ArrowUp','ArrowDown'].includes(ev.key)){
      ev.preventDefault()
      showSolo(assets[(assets.indexOf(selected)+(ev.key==='ArrowUp'?-1:1)+assets.length)%assets.length])
    }
  })
  directory()
  showRoom()
  await viewer.assemble()
  if(mode==='room'&&selected&&roomPose==='focus')viewer.showRoom('focus',selected.id,where)
  document.body.dataset.ready='yes'
}
init().catch(failure)
