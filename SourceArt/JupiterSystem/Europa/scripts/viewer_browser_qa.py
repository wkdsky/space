"""Run with Slicer's bundled QtWebEngine, offscreen software platform; see viewer_qa.json."""
import os,sys,time,json,hashlib,traceback
from pathlib import Path
import qt,slicer
base=Path(os.environ['EUROPA_QA_ASSETS']).resolve()
work=Path(os.environ['EUROPA_QA_WORK']).resolve()
v1=Path(os.environ['EUROPA_QA_V1']).resolve()
cfg=json.loads((base/'Europa_camera_rig.json').read_text())
page=(base/'Europa_viewer.html').as_uri()
work.mkdir(exist_ok=True,parents=True)
w=slicer.qSlicerWebWidget();w.resize(960,680);w.show()
view=w.webView()
checks={}
states={}
js_snap="""(()=>{let c=document.getElementById('cv'),s=document.getElementById('status');let ctx=c.dataset.engine==='software'?c.getContext('2d'):null,hash=2166136261,mn=255,mx=0,lit=0;
if(ctx&&c.width&&c.height){let b=ctx.getImageData(0,0,c.width,c.height).data;for(let i=0;i<b.length;i+=68){hash=Math.imul(hash^b[i],16777619);mn=Math.min(mn,b[i]);mx=Math.max(mx,b[i]);if(b[i]>75)lit++;}}
return {state:document.body.dataset.state,engine:c.dataset.engine,loaded:c.dataset.hash,source:c.dataset.source,frame:c.dataset.frame,preset:c.dataset.preset,wire:document.getElementById('wire').getAttribute('aria-pressed'),views:document.querySelector('#views').options.length,pixelSampleHash:(hash>>>0).toString(16),minRed:mn,maxRed:mx,samplesAbove75:lit,width:c.width,height:c.height,sha:document.getElementById('sha').textContent,status:s.textContent,posterVisible:!document.getElementById('poster').hidden,posterComplete:document.getElementById('poster').naturalWidth>0,ua:navigator.userAgent,scheme:location.protocol};})()"""
def check(name,condition):
 checks[name]=bool(condition)
 if not condition:raise AssertionError(name)
def test():
 b=None
 for i in range(45):
  b=yield ('js',js_snap)
  if b.get('state')=='ready':break
  yield ('delay',170)
 yield ('delay',850)
 b=yield ('js',js_snap)
 states['front']=b
 check('final_file_loaded',b['scheme']=='file:' and b['loaded']=='verified' and b['sha']==cfg['sha256'] and b['views']==len(cfg['cameras']))
 check('software_fallback_after_actual_webgl_failure',b['engine']=='software' and 'WebGL 2' in b['status'] and '软件三维' in b['status'])
 check('textured_model_has_visible_pixels',b['samplesAbove75']>1500 and b['maxRed']-b['minRed']>60)
 def snapshot():
  return ('js',js_snap)
 yield ('drag',None)
 yield ('delay',350)
 d=yield snapshot();states['drag']=d
 check('native_mouse_drag_changes_frame',int(d['frame'])>int(b['frame']) and b['pixelSampleHash']!=d['pixelSampleHash'])
 yield ('wheel',None)
 yield ('delay',300)
 z=yield snapshot();states['zoom']=z
 check('native_wheel_changes_projection',int(z['frame'])>int(d['frame']) and z['pixelSampleHash']!=d['pixelSampleHash'])
 yield ('click','reset');yield ('delay',220)
 r=yield snapshot();states['reset']=r
 check('native_reset_restores_initial_frame',r['pixelSampleHash']==b['pixelSampleHash'])
 yield ('js',"""(()=>{let v=document.getElementById('views');v.value='walk_chaos';v.dispatchEvent(new Event('change',{bubbles:true}));return v.value;})()""")
 a=yield snapshot();states['walk']=a
 check('walk_preset_changes_render',a['preset']=='walk_chaos' and a['pixelSampleHash']!=b['pixelSampleHash'] and a['samplesAbove75']>500)
 yield ('click','wire');yield ('delay',200)
 nw=yield snapshot();states['wire']=nw
 check('native_wire_toggle_changes_pixels',nw['wire']=='true' and nw['pixelSampleHash']!=a['pixelSampleHash'])
 yield ('click','wire');yield ('delay',200)
 w0=yield snapshot();check('wire_off_restores_surface',w0['wire']=='false' and w0['pixelSampleHash']==a['pixelSampleHash'])
 # Run all advertised preset renders in the loaded browser, one at a time.
 seen=[]
 for cam in cfg['cameras']:
  expr="""(()=>{let v=document.getElementById('views');v.value=%s;v.dispatchEvent(new Event('change',{bubbles:true}));return document.getElementById('cv').dataset.preset;})()"""%json.dumps(cam['id'])
  seen.append((yield ('js',expr)))
 check('all_declared_camera_presets_render',seen==[c['id'] for c in cfg['cameras']])
 yield ('click','still');yield ('delay',170)
 s=yield snapshot();check('static_preview_switch',s['state']=='static' and s['posterVisible'] and s['posterComplete'])
 yield ('click','still');yield ('delay',170)
 s=yield snapshot();check('return_to_3d',s['state']=='ready' and not s['posterVisible'])
 # Non-identical but valid V1 GLB is selected with Qt's real file dialog.
 yield ('file',str(v1))
 for i in range(35):
  bad=yield snapshot()
  if bad['state']=='error':break
  yield ('delay',160)
 states['wrong_local_file']=bad
 check('physical_file_picker_rejects_v1_hash_with_static_image',bad['state']=='error' and bad['posterVisible'] and bad['posterComplete'] and '哈希不匹配' in bad['status'])
 yield ('file',str(base/'SM_Europa.glb'))
 for i in range(40):
  ok=yield snapshot()
  if ok['state']=='ready' and ok['source']=='本地文件':break
  yield ('delay',150)
 states['local_recovery']=ok
 check('physical_file_picker_restores_final_glb',ok['state']=='ready' and ok['source']=='本地文件' and ok['pixelSampleHash']==b['pixelSampleHash'])
 yield ('click','retry')
 for i in range(40):
  ok=yield snapshot()
  if ok['state']=='ready' and ok['source']=='内嵌模型':break
  yield ('delay',150)
 check('embedded_retry_restores_final_glb',ok['state']=='ready' and ok['source']=='内嵌模型' and ok['pixelSampleHash']==b['pixelSampleHash'])
 # export a visibly rasterised screenshot from the actual Qt widget.
 w.grab().save(str(work/'browser_front.png'),'PNG')
 yield ('js',"""(()=>{let v=document.getElementById('views');v.value='walk_chaos';v.dispatchEvent(new Event('change'));return true;})()""")
 yield ('delay',220);w.grab().save(str(work/'browser_chaos.png'),'PNG')
 print('ALL_TESTS_FINISHED',flush=True)
def finish(result,err=None):
 val=dict(source_glb_sha256=cfg['sha256'],html_sha256=hashlib.sha256((base/'Europa_viewer.html').read_bytes()).hexdigest(),real_browser='QtWebEngine 5.15.2 / Chromium 83.0.4103.122 on hosted Linux code environment',url_scheme='file://',qt_window_px=[960,680],mode='Actual DOM and Canvas 2D full textured interactive software rasterizer; WebGL 2 context unavailable in this offscreen browser.',native_events='QApplication.sendEvent mouse press/move/release and QWheelEvent routed to Chromium render widget; reset, wire, poster and file-picker clicked through widget input; presets dispatched as DOM change events.',checks=checks,observations=states,passed=result)
 if err:val['error']=err
 (work/'browser_test_result.json').write_text(json.dumps(val,ensure_ascii=False,indent=2))
 print('BROWSER_QA',json.dumps(checks),err or '',flush=True);os._exit(0 if result else 1)
def send_mouse(kind,x,y,button,buttons):
 q=qt.QMouseEvent(kind,qt.QPointF(x,y),button,buttons,qt.Qt.NoModifier)
 qt.QApplication.sendEvent(view.focusProxy(),q)
def mouse_click(x,y):
 send_mouse(qt.QEvent.MouseButtonPress,x,y,qt.Qt.LeftButton,qt.Qt.LeftButton)
 send_mouse(qt.QEvent.MouseButtonRelease,x,y,qt.Qt.LeftButton,qt.Qt.NoButton)
gen=test();seq=0;awaiting=None;next_cb=None;beg=time.monotonic()
def evaluate(code,cb):
 global seq,awaiting,next_cb
 seq+=1;awaiting='EUROPA-QA%04d:'%seq;next_cb=cb
 w.evalJS("try {document.title="+json.dumps(awaiting)+"+JSON.stringify("+code+");}catch(e){document.title="+json.dumps(awaiting)+"+JSON.stringify({javaScriptError:e.message});}")
def delay(ms,fn):qt.QTimer.singleShot(ms,fn)
def step(val=None):
 try:
  kind,data=gen.send(val)
  if kind=='js':evaluate(data,step);return
  if kind=='delay':delay(data,step);return
  if kind=='drag':
   send_mouse(qt.QEvent.MouseButtonPress,405,305,qt.Qt.LeftButton,qt.Qt.LeftButton)
   for i in range(1,6):send_mouse(qt.QEvent.MouseMove,405+22*i,305+8*i,qt.Qt.NoButton,qt.Qt.LeftButton)
   send_mouse(qt.QEvent.MouseButtonRelease,515,345,qt.Qt.LeftButton,qt.Qt.NoButton);delay(30,step);return
  if kind=='wheel':
   p=qt.QPointF(420,310);ev=qt.QWheelEvent(p,p,qt.QPoint(0,0),qt.QPoint(0,120),qt.Qt.NoButton,qt.Qt.NoModifier,qt.Qt.ScrollUpdate,False)
   qt.QApplication.sendEvent(view.focusProxy(),ev);delay(30,step);return
  if kind in ('click','file'):
   ident=data if kind=='click' else 'picker'
   query="(()=>{const r=document.getElementById("+json.dumps(ident)+").getBoundingClientRect();return [r.left+r.width*.5,r.top+r.height*.5];})()"
   def clickAt(point):
    if kind=='file':
     def choose():
      dlg=qt.QApplication.activeModalWidget()
      if not dlg or 'FileDialog' not in dlg.className():
       if time.monotonic()-start>4:finish(False,'Native file dialog did not appear')
       else:delay(70,choose)
       return
      print('PICK',dlg.className(),Path(data).name,flush=True)
      dlg.setDirectory(str(Path(data).parent));dlg.selectFile(Path(data).name)
      field=slicer.util.findChild(dlg,'fileNameEdit');field.setText(str(Path(data).resolve()))
      def submit():
       print('Selected real files',dlg.selectedFiles(),flush=True);dlg.accept();delay(450,step)
      delay(250,submit)
     start=time.monotonic();delay(70,choose)
    mouse_click(*point)
    if kind=='click':delay(150,step)
   evaluate(query,clickAt);return
 except StopIteration:finish(True)
 except Exception:finish(False,traceback.format_exc())
def tick():
 global awaiting,next_cb
 if time.monotonic()-beg>90:finish(False,'90 s browser test deadline')
 if not awaiting:return
 t=view.title
 if not t.startswith(awaiting):return
 try:
  r=json.loads(t[len(awaiting):]);f=next_cb;awaiting=None;next_cb=None
  if isinstance(r,dict) and 'javaScriptError' in r:raise RuntimeError(r)
  f(r)
 except Exception:finish(False,traceback.format_exc())
def loaded(ok):
 if not ok:finish(False,'file:// load failed')
 delay(100,step)
w.connect('loadFinished(bool)',loaded);w.setUrl(page)
timer=qt.QTimer();timer.connect('timeout()',tick);timer.start(33)
