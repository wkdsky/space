"""Offline Noctis terminal and optional 3D command layer."""
from pathlib import Path
r=Path(__file__).resolve().parent
def read(f):return (r/f).read_text(encoding='utf8')
core='\n'.join(read('src/'+f+'.js') for f in ['flow','art','deck','terminal'])
stage='\n'.join(read('src/'+f+'.js') for f in ['world','zero','link','forge','sim','ui','foundry','ops','loft','workshop'])
fragment='<template id="terminalTemplate">'+read('src/terminal.html')+'</template><div id="mill" hidden></div>'
intro=read('src/shell.html').replace('复垦前哨  ·  诺克提斯迷宫','诺克提斯 · 机器人车间').replace('<script>',read('src/hud.html')+read('src/workshop.html')+fragment+'<script>')
lib='\n/*\n'+read('vendor/LICENSE')+'\n*/\n'+read('vendor/three.min.js')
end='\n</script></body></html>\n'
single=read('src/host.js')+"\nif(location.hash==='#host'){bindNoctis(document.getElementById('mill'))}else{\n"+read('src/solo.js')+'\n}'
html=intro+lib+'\n</script><script>\n'+core+'\n</script><script id="full" type="text/plain">\n'+stage+"""
</script><script>
if(window.WebGLRenderingContext && document.createElement("canvas").getContext("webgl2")){
 let code=document.createElement("script");code.textContent=document.getElementById("full").textContent;document.body.appendChild(code)
}else{
 for(let el of Array.from(document.body.children))if(!["mill","terminalTemplate"].includes(el.id))el.style.display="none";
"""+single+'\n}'+end
# Plain screen build never requires GPU support.
plain='<!doctype html><html lang="zh"><meta charset="utf-8"><title>机器人车间 · 离线布局</title><body style="margin:0;background:#101923">'+fragment+'<script>\n'+lib+'\n</script><script>\n'+core+'\n'+single+end
for f,t in [('Noctis_Factory_V7.html',html),('Noctis_Panel_V7.html',plain)]:
 (r/f).write_bytes(t.encode());print(f,len(t))
