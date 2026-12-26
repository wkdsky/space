// Original vector parts for the embedded terminal. 100 x 76 drawing units.
const MachineArt=(()=>{
 const R=(x,y,w,h,c,r=1,s='#101a22',z=1.8)=>`<rect x="${x}" y="${y}" width="${w}" height="${h}" fill="${c}" rx="${r}" stroke="${s}" stroke-width="${z}"/>`;
 const P=(p,c,s='#101a22',z=1.75)=>`<path d="${p}" fill="${c}" stroke="${s}" stroke-width="${z}" stroke-linejoin="round" stroke-linecap="round"/>`;
 const C=(x,y,r,c,s='#101a22',z=2)=>`<circle cx="${x}" cy="${y}" r="${r}" fill="${c}" stroke="${s}" stroke-width="${z}"/>`;
 const G=(t,v)=>`<g transform="${t}">${v}</g>`,rep=(n,fn)=>Array.from({length:n},(_,i)=>fn(i)).join('');
 const dk='#14202c',st='#435568',light='#bfd1d7',hi='#f4fcf4',ice='#67fbf1',a='#ffa848',b='#566e7b',wh='#dae6e3',rust='#a55728';
 function slab(x,y,w,h,c,d=6){
  let r=Math.min(5,h*.23,w*.18),p=`M${x+r} ${y}h${w-2*r}l${r} ${r}v${h-2*r}l-${r} ${r}h-${w-2*r}l-${r} -${r}v-${h-2*r}Z`;
  return G('translate(0 '+d+')',P(p,st))+P(p,c)+P('M'+(x+r)+' '+(y+2)+'h'+(w-2*r),'none','#ffffff70',1.8)
 }
 function chip(){
  return rep(4,i=>G('rotate('+90*i+' 50 38)',rep(6,j=>R(29+j*8,5,4.5,14,'#fec782',0,dk,1))))+slab(22,10,56,52,'#438ca8',4)+slab(29,16,42,39,dk,3)+R(35,20,30,30,'#2bc4c0',2,ice,1.6)+R(40,25,20,20,'#a5ffef',1,'#318e9a')+P('M43 39l9-12 -1 8h7l-10 10 1-6Z','#267999','none')
 }
 function body(t=0){
  return slab(9,19,82,40,st,6)+slab(13,10,74,41,t?rust:'#d48c3e',8)+slab(23,13,54,37,t?b:wh,5)+slab(31,7,38,22,t?wh:a,4)+R(37,13,26,11,dk,2)+R(41,16,18,4,ice,1,'none')+rep(5,j=>R(32+8*j,37,4,10,dk,1,'none'))+R(30,55,40,8,dk)+rep(2,i=>G('translate('+i*64+' 0)',R(12,21,12,21,b,2)+R(15,23,6,12,light,1,'none')+C(18,51,4,a)))
 }
 function wheels(){
  return R(21,19,58,11,st)+R(21,48,58,11,st)+slab(33,15,34,43,'#5d78ab')+slab(40,19,20,31,light,3)+rep(4,i=>G('translate('+(7+65*(i%2))+' '+(6+34*Math.floor(i/2))+')',R(0,0,21,29,'#172535',4)+rep(5,k=>R(2,1+5.4*k,17,3,'#5f7089',.6,'none'))+R(7,4,7,21,'#849ce2',1)))
 }
 function gun(){
  return R(34,24,60,8,'#93a4a9')+R(34,35,60,8,st)+R(84,21,12,24,st,2)+R(87,23,4,19,light,1,'none')+slab(14,20,42,25,'#ee8761',4)+R(6,24,18,22,b,3)+slab(27,44,23,18,st,4)+rep(4,j=>R(30+j*4,46,2,13,'#f5ad52',.5,'none'))+R(26,12,21,9,b)+R(39,14,7,5,ice)+rep(4,i=>R(28+i*6,25,3,10,dk,0,'none'))
 }
 function legs(n){
  return rep(n,i=>{let j=i%2,v=(i-j)/2,y=10+v*(50/(n/2-1));return G((j?'translate(100 0) scale(-1 1) ':'')+'translate(0 '+y+')',P('M45 0L25 -7 13 -4 6 6 13 10 21 2 38 9Z',b)+C(24,-2,6,a)+R(5,3,13,10,light,2))})+slab(31,12,38,47,'#778ecf',4)+slab(37,19,26,31,st,3)+C(50,34,8,light)+C(50,34,4,ice)
 }
 function bot(k){
  let c=k==='L'?a:k==='M'?'#4ecfba':'#f16e36',heavy=k==='T';
  let hull=slab(22,14,56,41,c,6)+slab(28,12,44,30,wh,6)+R(33,24,34,15,dk,3)+R(37,27,25,5,ice,1,'none')+R(43,49,14,5,b);
  return (k==='L'?wheels():legs(heavy?8:6))+hull+G('translate(22 -1) scale(.62 .41)',heavy?special(ice,1):gun())+(k!=='L'?G('translate(20 38) scale(.66 .42)',heavy?special('#ff8a7e',3):special(ice,1)):'')
 }
 const head=slab(15,17,70,41,wh,6)+slab(24,21,52,24,dk,3)+R(29,25,42,10,'#52dfed',2)+rep(2,i=>R(10+71*i,25,10,21,b,3))+R(50,6,3,11,b)+C(51,6,4,ice)+R(39,49,22,4,st);
 const weapon=slab(9,24,71,25,b,6)+slab(24,17,37,23,light,3)+R(35,21,13,7,dk)+R(79,27,13,20,st)+R(25,51,38,9,st)+rep(3,i=>R(27+i*9,37,6,8,a));
 const special=(c,n)=>weapon+R(45,21,50,26,dk,4)+rep(n,i=>R(49,25+i*17/n,43,13/n,c,1,'none'))+R(86,17,6,34,b,3)+R(89,21,4,26,c,1);
 const boost=slab(11,16,78,42,st,6)+slab(17,10,66,45,'#9181cb')+slab(23,15,54,33,dk)+P('M35 29L50 19 65 29M35 41L50 31 65 41','none','#d9ccff',5)+R(38,56,24,6,ice,2);
 const reinforced=x=>x+C(78,54,15,'#9b78d0')+P('M70 54H86M78 46V62','none','#fff',4);
 let art={K:head,B:body(),P:legs(6),W:weapon,N:reinforced(head),F:reinforced(body(1)),V:reinforced(legs(8)),J:gun(),Z:special(ice,1),E:special('#ff8a7e',3),U:boost};
 for(let k of 'LMT')art[k]=bot(k);
  let defs=`<defs>${Object.entries(art).map(([k,v])=>`<symbol id="art${k}" viewBox="0 0 100 76">${v}</symbol>`).join('')}</defs>`;
 function use(k,x,y,w,h){return `<use href="#art${k}" x="${x}" y="${y}" width="${w}" height="${h}"/>`}
 function icon(k){return `<svg viewBox="0 0 100 76" aria-hidden="true">${use(k,0,0,100,76)}</svg>`}
 return {icon,defs,use,R,P,C,G}
})();
