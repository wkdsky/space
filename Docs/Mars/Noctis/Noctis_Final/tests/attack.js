let out=[],go=t=>{for(let i=0;i<t*12;i++)stepSim(1/12)};
for(let a of chain){
 initRun();let u=makeBot(2);reassign(u,a);let j=0,spurs=new Set();
 for(;j<800&&!occupied(a);j++){go(1);if(u.spurD>.7)spurs.add(u.spurID)}
 let taken=occupied(a);go(40);
 out.push([a.id,j,taken,u.job,spurs.size,gate(a).hp.filter(x=>x>0).length,a.posts.length,gate(a).initial]);
 initRun();presetPlant(a);let one=putBot(a,1,a.posts.length-2),two=putBot(a,0,a.posts.length-1);
 if([one,two].some(u=>u.obj.position.distanceTo(aisle(a,a.posts[u.post]))>1.3))throw Error('not on post');
 reassign(one,null);reassign(two,null);go(150);if(!one.atHome||!two.atHome)throw Error('no return '+a.id);
}
return out
