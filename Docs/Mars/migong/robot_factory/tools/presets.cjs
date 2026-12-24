const fs=require('node:fs'),path=require('node:path');
process.chdir(path.join(__dirname,'..'));
const {F,R}=Function(['flow','forge'].map(k=>fs.readFileSync('src/'+k+'.js','utf8')).join('\n')+';return {F:Flow,R:RULE4}')();
fs.mkdirSync('layouts',{recursive:true});
const write=(f,obj)=>fs.writeFileSync(f+'.json',JSON.stringify(obj,null,2)+'\n')
let recipes=Object.values(F.recipes).filter(v=>v.out!=='*').map(v=>({...v,total:F.cost(v.out)}));


write('data/flow',{version:7,dimensions:[F.W,F.H],stepSeconds:F.DT,beltTicks:F.BELT,cap:F.MAX,costOrder:['material','part'],inventoryOrder:['part','material'],rates:F.rates,upgrade:F.upgrade,rally:{...F.targets,'-':'停用'},parts:F.items,recipes,machines:Object.values(F.D).map(m=>{
 let ref=F.node(F.state(),m.k,0,0);
 return {...m,inputsLocal:F.ports(ref,false).map(p=>p.p),outputsLocal:F.ports(ref,true).map(p=>p.p),outputKind:F.table(ref)?'rally':'belt',defaultDest:ref.dest}
}),campaign:R});
for(let k of ['duo','light','twins','mixed','jam','empty','medium','bridge','five','heavy'])write('layouts/'+k,F.blueprint(F.blue(k)));
