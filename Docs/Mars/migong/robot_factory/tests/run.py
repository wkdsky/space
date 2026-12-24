import sys,os,json
from playwright.sync_api import sync_playwright
from pathlib import Path
r=Path(__file__).resolve().parents[1]
with sync_playwright() as driver:
 b=driver.chromium.launch(executable_path=os.getenv('CHROMIUM') or None,args=['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader','--ignore-gpu-blocklist'])
 page=b.new_page(viewport={'width':1440,'height':900})
 errors=[]
 page.on('pageerror',lambda m: (errors.append(str(m.stack)),print(m.stack,flush=True)))
 if not os.getenv('LIVE'):page.add_init_script('window.requestAnimationFrame=()=>{}')
 page.goto((r/'Noctis_Factory_V7.html').as_uri(),timeout=120000)
 def ev(js):return page.evaluate('()=>{'+js+'}')
 def snap(i,js=''):
  ev(js+';ShopUI.status();ShopUI.draw(.01)');page.screenshot(path=str(r.parent/('shot'+str(i)+'.jpg')),quality=91,timeout=25000)
 assert not errors
 if len(sys.argv)>1:
  if sys.argv[1].endswith('.py'):
   exec(compile(Path(sys.argv[1]).read_text(encoding='utf8'),sys.argv[1],'exec'),globals().copy())
  else:
   src=Path(sys.argv[1]).read_text(encoding='utf-8')
   out=ev(src)
   if len(sys.argv)>2:Path(sys.argv[2]).write_text(json.dumps(out,ensure_ascii=False,indent=2),encoding='utf-8')
   else:print(json.dumps(out,ensure_ascii=False)[:2200])
 assert not errors
 b.close()
