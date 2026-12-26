import os,json
from pathlib import Path
from playwright.sync_api import sync_playwright
r=Path(__file__).resolve().parents[1]
with sync_playwright() as dr:
 b=dr.chromium.launch(executable_path=os.getenv("CHROMIUM") or None,args=['--disable-webgl','--disable-gpu'])
 page=b.new_page(viewport=dict(width=1366,height=768))
 errors=[]
 page.on('pageerror',lambda e:(errors.append(str(e.stack)),print(e.stack,flush=True)))
 page.add_init_script("window.trace=[];window.NoctisSend=x=>window.trace.push(JSON.parse(x));")
 url=(r/'Noctis_Panel_V7.html').as_uri()
 page.goto(url)
 def js(x):return page.evaluate('()=>{let q=t=>document.querySelector("#mill").shadowRoot.querySelector(t);'+x+'}')
 def loc(s):return page.locator('#mill '+s).first
 def tap(s):loc(s).click(timeout=3000)
 def see(s):return loc(s).is_visible()
 def title(s):return loc(s).text_content()
 def key(s):page.keyboard.press(s)
 def preset(k):tap('#preset');tap('[data-demo='+k+']');tap('#pause')
 def point(x,y):return js(f'let a=q("#plane").getScreenCTM(),p=new DOMPoint({x}*40,{y}*40).matrixTransform(a);return [p.x,p.y]')
 def pc(x,y):page.mouse.click(*point(x,y))
 def undo():key('Control+z')
 def layout():
  with page.expect_download(timeout=4000) as d:tap('#save')
  return json.loads(Path(d.value.path()).read_text())
 def moment(what):print('PASS',what,flush=True)
 for w,h in [(1920,1080),(1440,900),(1366,768),(1280,720)]:
  page.set_viewport_size({'width':w,'height':h});page.wait_for_timeout(100)
  dims=js("return ['left','app','tools','top'].map(k=>[k,q('#'+k).scrollHeight-q('#'+k).clientHeight,q('#'+k).scrollWidth-q('#'+k).clientWidth])")
  print(w,h,dims,flush=True)
  assert all(x[2]==0 for x in dims)
 page.set_viewport_size(dict(width=1440,height=900))
 preset('empty')
 tap('[data-k=K]');pc(7.5,6)
 pc(7.5,6)
 assert see('#float')
 tap('#cw');assert layout()['nodes'][0]['r']==1
 tap('#ccw');assert layout()['nodes'][0]['r']==0
 key('Space');assert layout()['nodes'][0]['r']==1
 assert '继续' in title('#pause')
 undo();assert layout()['nodes'][0]['r']==0
 tap('#trash');assert not see('#shade') and len(layout()['nodes'])==0
 undo();assert len(layout()['nodes'])==1
 moment('floating actions, CW/CCW, Space, one-click delete, Ctrl+Z')
 preset('jam')
 before=layout()
 def belt(k):
  a=next(n['id'] for n in before['nodes'] if n['k']==k)
  e=next(e for e in before['belts'] if e['a']==a)
  x,y=e['path'][1];pc(x+.5,y+.5)
  assert see('#trash')
 belt('B')
 tap('#trash');assert not see('#shade') and len(layout()['belts'])==4
 undo();assert layout()==before
 belt('K')
 assert '15 / 15' in title('#loadCount')
 credit=title('#money'),title('#parts')
 tap('#trash');assert see('#shade') and '头部 × 15' in title('#dialog')
 tap('[data-close]');assert layout()==before
 tap('#trash');tap('#okay')
 assert len(layout()['belts'])==4
 undo();assert layout()==before
 belt('K');assert '0 / 15' in title('#loadCount')
 assert (title('#money'),title('#parts'))==credit
 moment('empty belt deletes without dialog, occupied belt warning and cancellation, lost goods not restored or credited')
 preset('heavy')
 assert page.locator('#mill [data-need]').count()==5
 assert page.locator('#mill [data-gate]').count()==4
 tap('[data-dest="1,0,A"]');tap('[data-dest="1,1,B"]');tap('[data-dest="1,2,C"]');tap('[data-dest="1,3,D"]')
 assert layout()['nodes'][0]['dest']==list('ABCD')
 tap('[data-dest="1,-1,H"]');assert layout()['nodes'][0]['dest']==list('HHHH')
 undo();assert layout()['nodes'][0]['dest']==list('ABCD')
 pc(24.5,23.5);tap('[data-weapon=Z]')
 assert see('#shade');tap('#okay');assert '激光枪' in title('#inspect')
 undo();assert layout()['nodes'][-1]['weapon']=='E'
 moment('four outlets, bulk standby, Undo, weapon recipe and double sockets')
 with page.expect_download(timeout=3500) as d:tap('#save')
 file=d.value.path()
 page.locator('#mill #file').set_input_files(file)
 tap('#okay')
 assert layout()['nodes'][0]['dest']==list('ABCD')
 moment('file roundtrip')
 page.goto(url+'#host');page.reload()
 assert js("return window.trace[0].op==='Ready'")
 shot=js("""let line=Flow.blue('duo'),bag=[100,950];Flow.tick(line,bag,19,()=>true);
 return {seq:1,revision:3,shop:{line,bin:3,linked:false,bag,layout:'custom'},info:{count:0,clock:19,speed:1,paused:false}}""")
 (r/'data/host_example.json').write_text(json.dumps(shot,ensure_ascii=False,indent=2),encoding='utf8')
 assert page.evaluate('x=>NoctisPanel.receive(x)',shot)
 tap('[data-dest="1,0,C"]');tap('#switch');tap('#map')
 assert js("return JSON.stringify(window.trace.map(s=>s.op))===JSON.stringify(['Ready','Target','Power','OpenMap'])")
 assert loc('[data-dest="1,0,D"]').evaluate("n=>n.classList.contains('pick')")
 assert not page.evaluate('x=>NoctisPanel.receive(x)',shot)
 shot['seq']=2;shot['revision']=4;shot['shop']['line']['nodes'][0]['dest'][0]='C'
 assert page.evaluate('x=>NoctisPanel.receive(x)',shot)
 assert loc('[data-dest="1,0,C"]').evaluate("n=>n.classList.contains('pick')")
 moment('host commands and server acknowledgement, outdated snapshots rejected')
 page.add_init_script('window.WebGLRenderingContext=null')
 page.goto((r/'Noctis_Factory_V7.html').as_uri())
 assert page.locator('#mill .tile').count()==8
 moment('WebGL-disabled fallback')
 assert not errors,errors
 b.close()
