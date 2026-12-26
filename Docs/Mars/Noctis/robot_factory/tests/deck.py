import os
from playwright.sync_api import sync_playwright
from pathlib import Path
r=Path(__file__).resolve().parents[1]
with sync_playwright() as d:
 b=d.chromium.launch(executable_path=os.getenv('CHROMIUM') or None,args=['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader','--ignore-gpu-blocklist'])
 p=b.new_page(viewport={'width':1440,'height':900})
 errors=[]
 p.on('pageerror',lambda e:errors.append(e.stack))
 p.on('console',lambda a:errors.append(a.text[:800]) if a.type=='error' else None)
 p.goto((r/'Noctis_Panel_V7.html').as_uri())
 def ev(js):return p.evaluate('()=>{const g=t=>document.getElementById("mill").shadowRoot.querySelector(t);'+js+'}')
 def tap(s):
  q=p.locator('#mill '+s).first
  q.evaluate("el=>{if(el.closest('aside'))el.scrollIntoView({block:'nearest'})}")
  a=q.bounding_box();p.mouse.click(a['x']+a['width']/2,a['y']+a['height']/2)
 def pt(x,y):return ev("let p=new DOMPoint("+str(x*40)+","+str(y*40)+").matrixTransform(g('#plane').getScreenCTM());return [p.x,p.y]")
 def click(x,y):p.mouse.click(*pt(x,y))
 def txt(t):return p.locator('#mill '+t).first.text_content()
 tap('#pause')
 assert '兼容' not in txt('#usage') and '1 跨桥' in txt('#usage')
 wallet=txt('#money')
 tap('[data-k=B]');p.mouse.move(*pt(19.5,13.5))
 assert '冲突 4 格' in txt('#tip')
 assert ev("""return g('#toolsLayer').querySelectorAll('[fill="#ff293e7a"]').length===4&&g('#toolsLayer').querySelectorAll('[fill="#29ff9340"]').length===5""")
 click(19.5,13.5)
 assert '无法放置' in txt('#toast') and txt('#money')==wallet
 p.mouse.move(*pt(21.5,10.5));click(21.5,10.5)
 assert int(txt('#money'))==int(wallet)-16
 p.keyboard.press('Control+z');assert txt('#money')==wallet
 print('PASS 3D mixed red/green coverage mask, projection, collision rejection, place, refund',flush=True)
 tap('#overview')
 tap('[data-port="4,1,0"]');tap('#remove');tap('#okay')
 assert '0 跨桥' in txt('#usage')
 tap('[data-port="4,1,0"]')
 p.mouse.move(*pt(23.5,14.5))
 a=ev("return g('#toolsLayer').innerHTML")
 p.keyboard.press('Tab');assert a!=ev("return g('#toolsLayer').innerHTML")
 p.keyboard.press('Tab')
 click(23.5,14.5)
 tap('[data-port="1,0,2"]')
 assert '自动架桥 × 1' in txt('#pending'),txt('#pending')
 p.keyboard.press('Enter')
 assert '1 跨桥' in txt('#usage')
 tap('#overpass')
 assert ev("return g('#grid').classList.contains('low')")
 p.keyboard.press('Control+z')
 assert '0 跨桥' in txt('#usage')
 p.keyboard.press('Control+z')
 assert '1 跨桥' in txt('#usage')
 print('PASS remove, hand-drawn orthogonal path, Tab orientation, bridge preview, commit, side view, undo twice',flush=True)
 tap('#five');tap('#okay')
 assert '5 条线' in txt('#usage') and p.locator('#mill .tile').count()==37
 assert p.locator('#mill .wire').count()==35
 assert not errors,errors
 print('PASS 37 machines, 35 connected belts on a five-line shop floor, no shader errors',flush=True)
 b.close()
