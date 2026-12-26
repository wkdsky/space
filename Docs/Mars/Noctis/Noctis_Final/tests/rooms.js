let receipt=null;window.addEventListener('noctis:lift-ready',e=>receipt=e.detail);
let step=t=>{for(let i=0;i<t*12;i++)stepSim(1/12);renderSim();updateInfo()},report=[];
for(let first of [0,1]){
 initRun();accessView();step(.2);
 let a=first?'右':'左',b=first?'左':'右';
 function click(a){let b=Array.from($('walk').querySelectorAll('button')).find(x=>x.innerText.includes(a)&&!x.disabled);if(!b)throw Error(a+' not found in '+$('walk').textContent);b.click();step(16)}
 let clear=()=>{let m=0;while($('walk').innerText.includes('击破平台')&&m++<10)click('击破平台')};
 click('绕行'+a+'侧');clear();click('进入'+a+'电脑房');keyAction(first);
 if(pass.ok.some(Boolean))throw Error('early access');
 click('走出');click('进入密钥室');click('领取');
 inspectRoom(first);keyAction(first);if(pass.ok.some(Boolean))throw Error('inspect exploit');
 click('去'+a+'平台');click('进入'+a+'电脑房');click('在电脑上刷卡');
 if(ready()||!pass.ok[first]||pass.ok[1-first]||Math.abs(liftDoors[0].position.x)>1.2)throw Error('premature');
 click('走出');click('经密钥');click('去'+b+'平台');clear();
 click('进入'+b+'电脑房');click('在电脑上刷卡');
 if(!ready()||Math.abs(liftDoors[0].position.x)<2)throw Error('missing');
 click('走出');click('返回电梯');click('交接');$('sheet').querySelector('button.action').click();if(!foundryLive)throw Error('lift');ZUI.leave(false);step(1);
 if(!receipt||stageDone||receipt.held.length||receipt.readers.some(v=>!v))throw Error('handoff side effects');
 report.push({first:a,received:receipt,stageDone,layer});receipt=null
}
return report
