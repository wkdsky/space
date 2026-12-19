const fs=require('node:fs');
const path=require('node:path');
const {createHash}=require('node:crypto');
const {buildSync}=require('esbuild');

const project=path.resolve(__dirname,'../../..');
const out=path.join(project,'Saved/B3Tripo/mars-b3-review/dist');
const glbs=path.join(project,'SourceArt/MarsSystem/Mars/B3/Tripo');
const inputs=path.join(project,'Docs/b3/B3_Tripo多视图建模资产包');
const manifest=JSON.parse(fs.readFileSync(path.join(glbs,'catalog.json'),'utf8'));

for(const sub of ['models','ref'])fs.mkdirSync(path.join(out,sub),{recursive:true});
for(const file of ['index.html','style.css'])fs.copyFileSync(path.join(__dirname,file),path.join(out,file));
fs.copyFileSync(path.join(glbs,'../Assembly/B3_BridgeDeploy.glb'),path.join(out,'models/B3_BridgeDeploy.glb'));
const catalog=[];
for(const {id,name,faces,sha256,modelId,source} of manifest){
  const file=name+'.glb';
  const bytes=fs.readFileSync(path.join(glbs,file));
  if(createHash('sha256').update(bytes).digest('hex')!==sha256)throw Error('Changed GLB: '+file);
  fs.writeFileSync(path.join(out,'models',file),bytes);
  const dir=path.join(inputs,fs.readdirSync(inputs).find(s=>s.startsWith(id+'_')&&fs.statSync(path.join(inputs,s)).isDirectory()));
  const sources=[];
  for(const image of fs.readdirSync(dir).filter(s=>s.endsWith('.png'))){
    const key=image.startsWith('07_')?'pier':image.startsWith('08_')?'entry':path.basename(image,'.png').split('_').pop();
    fs.copyFileSync(path.join(dir,image),path.join(out,'ref',id+'_'+key+'.png'));
    sources.push(key);
  }
  const sort=['front','back','left','right','top','iso','pier','entry'];
  if(sort.slice(0,4).some(k=>!sources.includes(k)))throw Error('Missing view: '+id);
  sources.sort((a,b)=>sort.indexOf(a)-sort.indexOf(b));
  catalog.push({id,name,faces,modelId,sources,source:source||"P1"});
}
fs.writeFileSync(path.join(out,'catalog.json'),JSON.stringify(catalog,null,2));
const three=path.dirname(require.resolve('three'));
const license=fs.readFileSync(path.join(three,'../LICENSE'),'utf8');
const banner='/* Three.js and meshoptimizer (Copyright 2016-2024 Arseny Kapoulkine)\n'+license+'*/';
buildSync({
  entryPoints:[path.join(__dirname,'viewer.js')],outfile:path.join(out,'viewer.js'),
  bundle:true,minify:true,format:'esm',target:'es2022',banner:{js:banner},
  nodePaths:[path.resolve(three,'../../')]
});
console.log('B3 viewer built with '+catalog.length+' models, '+catalog.flatMap(a=>a.sources).length+' views.');

