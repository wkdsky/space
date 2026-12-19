const fs=require('node:fs'), path=require('node:path'), crypto=require('node:crypto')
const sharp=require('sharp'), {buildSync}=require('esbuild')
const {assets,buildPlan}=require('./layout.cjs')
const root=path.resolve(__dirname,'../../..')
const input=path.join(root,'Docs/b2'), refs=path.join(input,'models')
const mars=path.join(root,'SourceArt/MarsSystem/Mars')
const output=path.join(root,'Saved/B2Tripo/mars-b2-review/dist')
const dir=path.join(mars,'B2/Tripo')
const digest=bytes=>crypto.createHash('sha256').update(bytes).digest('hex')
const draft=process.argv.includes('--draft')
const read=f=>JSON.parse(fs.readFileSync(f,'utf8'))
const names={front:'正面',right:'右侧',left:'左侧',back:'背面',top:'俯视',side:'侧面',iso:'等轴测'}
const extra={16:['俯视剖面','轴测剖面','北向剖面','南向剖面','侧墙立面','外观','南端气闸','通风暗缝'],
             17:['正面 · 南','背面 · 北','侧面 · 西','等轴测']}
const order=['front','back','left','right','side','top','iso']
function bundle(){
  for(const f of ['style.css','index.html'])fs.copyFileSync(path.join(__dirname,f),path.join(output,f))
  const three=path.dirname(require.resolve('three'))
  buildSync({entryPoints:[path.join(__dirname,'viewer.js')],outfile:path.join(output,'viewer.js'),bundle:true,
    minify:true,format:'esm',target:'es2022',nodePaths:[path.resolve(three,'../../')],
    banner:{js:'/* Three.js and meshoptimizer (Copyright 2016-2024 Arseny Kapoulkine)\n'+fs.readFileSync(path.join(three,'../LICENSE'),'utf8')+'*/'}})
}
async function main(){
  for(const sub of ['models','ref'])fs.mkdirSync(path.join(output,sub),{recursive:true})
  if(process.argv.includes('--ui'))return bundle()
  const plan=buildPlan(path.join(input,'B2_全室尺寸与设施清单_拓宽版.csv'))
  const catalogFile=path.join(dir,'catalog.json')
  const jobs=fs.existsSync(catalogFile)?read(catalogFile):[]
  const designs=fs.readdirSync(refs,{withFileTypes:true}).filter(d=>d.isDirectory())
  const renders=[]
  for(const a of assets){
    const folder=path.join(refs,designs.find(d=>d.name.startsWith(a.id+'_')).name)
    const files=fs.readdirSync(folder).filter(f=>f.endsWith('.png')).sort()
    if(!extra[a.id])files.sort((a,b)=>order.indexOf(a.split('_').at(-1).slice(0,-4))-order.indexOf(b.split('_').at(-1).slice(0,-4)))
    const receipt=path.join(root,'Saved/B2Tripo/work',a.id+'.json')
    const job=jobs.find(j=>j.id===a.id)||(draft&&fs.existsSync(receipt)?read(receipt):null)
    a.refs=files.map((f,i)=>{
      const key=f.split('_').at(-1).slice(0,-4)
      const url='ref/'+a.id+'-'+i+'.webp'
      const from=path.join(folder,f),to=path.join(output,url)
      if(!fs.existsSync(to)||fs.statSync(from).mtimeMs>fs.statSync(to).mtimeMs)
        renders.push(()=>sharp(from).webp({quality:92}).toFile(to))
      return {url,label:extra[a.id]?.[i]||names[key],used:Object.values(job?.inputs||{}).includes(f)}
    })
    if(job?.sha256){
      const file=path.join(dir,a.name+'.glb')
      if(digest(fs.readFileSync(file))!==job.sha256)throw Error('GLB hash mismatch '+a.id)
      Object.assign(a,{faces:job.faces,quality:job.settings.texture_quality,quad:job.settings.quad,rotation:job.rotation})
      if(job.clean){
        const cleanFile=path.join(dir,'../Assembly',job.clean.file)
        if(digest(fs.readFileSync(cleanFile))!==job.clean.sha256)throw Error('Assembly hash mismatch '+a.id)
        a.faces=job.clean.faces
        renders.push(()=>pack(cleanFile,a))
      }else renders.push(()=>pack(file,a))
    }else if(!draft)throw Error('Missing '+a.id)
  }
  if(assets.flatMap(a=>a.refs).length!==80)throw Error('Expected 80 reference views')
  const reuse=read(path.join(mars,'B3/Tripo/catalog.json')).filter(a=>/^02[A-E]$/.test(a.id)).map(({id,name})=>({id:'B3_'+id,name}))
  for(const a of reuse)renders.push(()=>pack(path.join(mars,'B3/Tripo',a.name+'.glb'),a,768))
  async function run(){while(renders.length)await renders.shift()()}
  await Promise.all([run(),run(),run()])
  fs.writeFileSync(path.join(output,'scene.json'),JSON.stringify({assets,reuse,...plan}))
  if(!draft){
    const assembly=path.join(mars,'B2/Assembly')
    fs.mkdirSync(assembly,{recursive:true})
    const files=Object.fromEntries([...assets,...reuse].map(a=>[a.id,(a.id.startsWith('B3_')?'../../B3':'..')+'/Tripo/'+a.name+'.glb']))
    for(const j of jobs)if(j.clean)files[j.id]='./'+j.clean.file
    const axes={unit:'m',x:'east',y:'north',z:'up',origin:'bottom-center',front:'-Y',source:'GLB Y-up, front +X',sourceYaw:-90,yawUnit:'degrees',wall:'roll around viewer Z by wall × 90°'}
    const transforms=plan.modules
    fs.writeFileSync(path.join(assembly,'B2_Layout.json'),JSON.stringify({axes,files,modules:transforms,designBounds:plan.rows},null,2)+'\n')
  }
  console.log('B2',assets.filter(a=>a.file).length,'models,',plan.modules.length,'placements,',plan.rows.length,'site records')
  if(!process.argv.includes('--data'))bundle()
  if(process.argv.includes('--offline'))offline()
}
function offline(){
  const load=name=>fs.readFileSync(path.join(output,name),'utf8')
  const scene=read(path.join(output,'scene.json'))
  const files=[...scene.assets,...scene.reuse].flatMap(a=>[a.file,...(a.refs||[]).map(r=>r.url)]).filter(Boolean)
  const html=load('index.html').replace('<link rel="stylesheet" href="./style.css">',()=>'<style>'+load('style.css')+'</style>')
  const [head,tail]=html.split('<script type="module" src="./viewer.js"></script>')
  if(!tail)throw Error('Offline script target not found')
  const fd=fs.openSync(path.join(output,'../../B2_Review.html'),'w')
  fs.writeSync(fd,head)
  for(const file of files){
    const bytes=fs.readFileSync(path.join(output,file))
    fs.writeSync(fd,'<script type="application/octet-stream" id="'+file+'">'+bytes.toString('base64')+'</script>\n')
  }
  const source=load('viewer.js').replace(/<\/script/gi,'<\\/script')
  fs.writeSync(fd,`<script type="module">
    const packedScene=${JSON.stringify(scene)}
    function unpack(path){
      const el=document.getElementById(path),b=atob(el.textContent)
      const bytes=new Uint8Array(b.length)
      for(let i=0;i<b.length;i++)bytes[i]=b.charCodeAt(i)
      el.remove()
      return URL.createObjectURL(new Blob([bytes],{type:path.endsWith('.glb')?'model/gltf-binary':'image/webp'}))
    }
    for(const a of [...packedScene.assets,...packedScene.reuse]){
      if(a.file)a.file=unpack(a.file)
      for(const r of a.refs||[])r.url=unpack(r.url)
    }
    globalThis.B2_OFFLINE=packedScene
    ${source}
  </script>${tail}`)
  fs.closeSync(fd)
}
async function pack(file,a,res=2048){
  a.file='models/'+a.id+'.glb'
  const target=path.join(output,a.file)
  if(fs.existsSync(target)&&fs.statSync(target).mtimeMs>fs.statSync(file).mtimeMs)return
  const buf=fs.readFileSync(file)
  const preview=await require('./webglb.cjs')(buf,res)
  fs.writeFileSync(target,preview)
}
main().catch(e=>{console.error(e);process.exitCode=1})
