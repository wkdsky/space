"""Exercise the self-contained viewer in a real WebKitGTK window.
Run on a dedicated 1280x800 or larger X11 test display (Linux, WebKitGTK 4.1,
GTK 3, libXtst, software or hardware WebGL2). The script sends physical pointer
events to the test display. From an unpacked asset directory, run:
    python3 scripts/verify_viewer_webkit.py Triton_Viewer.html
On systems with Xvfb:
    LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a -s "-screen 0 1280x800x24" python3 scripts/verify_viewer_webkit.py Triton_Viewer.html
An X11 test display and a working WebGL2 backend are required.
See the file produced by a successful run for this machine's measurements.
"""
from ctypes import *
from ctypes.util import find_library
from pathlib import Path
import json,time,hashlib,sys
gtk=CDLL(find_library('gtk-3')); w=CDLL(find_library('webkit2gtk-4.1')); js=CDLL(find_library('javascriptcoregtk-4.1')); g=CDLL(find_library('glib-2.0'))
P,I,U,S=c_void_p,c_int,c_uint,c_char_p
def api(lib,k,ret,*types):
 f=getattr(lib,k);f.restype=ret;f.argtypes=types;return f
def gtkf(k,ret,*types):return api(gtk,k,ret,*types)
def web(k,ret,*types):return api(w,k,ret,*types)
print('GTK init',flush=True)
gtkf('gtk_init',None,P,P)(None,None)
print('GTK creates window',flush=True)
win=gtkf('gtk_window_new',P,I)(0)
gtkf('gtk_window_set_default_size',None,P,I,I)(win,1000,720)
gtkf('gtk_window_set_decorated',None,P,I)(win,0)
GTKView=web('webkit_web_view_new',P)()
print('WebKit view',GTKView,flush=True)
settings=web('webkit_web_view_get_settings',P,P)(GTKView)
web('webkit_settings_set_enable_webgl',None,P,I)(settings,1)
gtkf('gtk_container_add',None,P,P)(win,GTKView);gtkf('gtk_widget_show_all',None,P)(win)
file=Path(sys.argv[1] if len(sys.argv)>1 else 'assets/Triton_Viewer.html').resolve()
web('webkit_web_view_load_uri',None,P,S)(GTKView,file.as_uri().encode())
evaljs=web('webkit_web_view_evaluate_javascript',None,P,S,c_ssize_t,S,S,P,P,P)
finish=web('webkit_web_view_evaluate_javascript_finish',P,P,P,P);jstr=api(js,'jsc_value_to_string',S,P)
cbType=CFUNCTYPE(None,P,P,P); timerType=CFUNCTYPE(I,P)
mainquit=gtkf('gtk_main_quit',None)
records=[]
drag_sent=False
def actual_drag():
    # Real XTEST mouse events inside the isolated test display.
    X=CDLL(find_library('X11')); xt=CDLL(find_library('Xtst'))
    disp=api(X,'XOpenDisplay',P,S)(None)
    move=api(xt,'XTestFakeMotionEvent',I,P,I,I,I,c_ulong)
    button=api(xt,'XTestFakeButtonEvent',I,P,U,I,c_ulong)
    for x,y in [(430,320),(434,322)]:move(disp,-1,x,y,15)
    button(disp,1,1,10)
    for x,y in [(448,325),(470,330),(508,347),(562,365)]:move(disp,-1,x,y,20)
    button(disp,1,0,10);api(X,'XSync',I,P,I)(disp,0);api(X,'XCloseDisplay',I,P)(disp)

@cbType
def cb(obj,result,ud):
 global drag_sent
 err=P();v=finish(GTKView,result,byref(err))
 if v:
  text=jstr(v).decode();print('JS',text[:700],flush=True)
  if text=='request-drag' and not drag_sent:
   actual_drag();drag_sent=True
  elif text.startswith('done'):
   records.append(json.loads(text[4:]));mainquit()
@timerType
def clock(ud):
 global ticks
 ticks+=1
 if ticks>=15:mainquit();return 0
 cmd="""(()=>{if(!document.getElementById('status'))return document.readyState;
 let status=document.getElementById('status');
 if(!status.hidden)return status.textContent;
 if(window.finalQA)return 'request-drag';
 if(window.qaStarted)return 'checking';
 window.qaStarted=true;
 const canvas=document.querySelector('canvas'),gl=canvas.getContext('webgl2'),pick=document.querySelector('#preset');
 const snap=act=>new Promise(ok=>{act();requestAnimationFrame(()=>{
 let bytes=new Uint8Array(canvas.width*canvas.height*4);gl.readPixels(0,0,canvas.width,canvas.height,gl.RGBA,gl.UNSIGNED_BYTE,bytes);
 let checksum=2166136261,nonbackground=0;const unique=new Set();
 for(let i=0;i<bytes.length;i+=204){const r=bytes[i],g=bytes[i+1],b=bytes[i+2];unique.add(r*65536+g*256+b);if(r>33||g>33||b>33)nonbackground++;
 checksum=Math.imul(checksum^(r+g*256+b*65536),16777619)>>>0;}
 ok([checksum,unique.size,nonbackground,gl.getError()]);});});
 (async()=>{let result={ua:navigator.userAgent,renderer:gl.getParameter(gl.RENDERER),dims:[canvas.width,canvas.height]};
 result.defaultCorrected=document.querySelector('#shadowDiag').getAttribute('aria-pressed')==='true';
 result.orbit=await snap(()=>document.querySelector('#reset').click());
 result.dims=[canvas.width,canvas.height];result.zoom=await snap(()=>canvas.dispatchEvent(new WheelEvent('wheel',{deltaY:-220,cancelable:true})));
 result.reset=await snap(()=>document.querySelector('#reset').click());
 result.rotate=await snap(()=>canvas.dispatchEvent(new KeyboardEvent('keydown',{key:'ArrowRight',cancelable:true})));
 result.ground=await snap(()=>{pick.value='Walk_Maze_Saddle';pick.dispatchEvent(new Event('change'));});
 result.albedo=await snap(()=>document.querySelector('#albedo').click());
 result.polarCorrected=await snap(()=>{document.querySelector('#albedo').click();pick.value='Orbit_South';pick.dispatchEvent(new Event('change'));});
 result.polarRaw=await snap(()=>document.querySelector('#shadowDiag').click());
 result.legacyVerified=document.querySelector('#shadowDiag').getAttribute('aria-pressed')==='false';
 result.preDrag=await snap(()=>document.querySelector('#shadowDiag').click());
 result.correctedRestored=document.querySelector('#shadowDiag').getAttribute('aria-pressed')==='true';
 window.qaSnap=snap;window.finalQA=result;})();return 'starting';})()"""
 if drag_sent:
  cmd="""(()=>{if(window.dragResult)return 'done'+JSON.stringify(window.finalQA);
     window.qaSnap(()=>window.dispatchEvent(new Event('resize'))).then(p=>{window.finalQA.mouse_drag=p;window.finalQA.afterDragLabel=document.querySelector('#readout').textContent;window.dragResult=true;});return 'sampling-drag';})()"""
 evaljs(GTKView,cmd.encode(),-1,None,None,None,cb,None);return 1
ticks=0;api(g,'g_timeout_add',U,U,P,P)(850,clock,None)
gtkf('gtk_main',None)()
print('RESULT',records,flush=True)
if not records:raise RuntimeError('No browser result before timeout')
r=records[0]
assert r['defaultCorrected'] and r['legacyVerified'] and r['correctedRestored']
assert r['polarRaw']!=r['polarCorrected'] and r['polarCorrected']==r['preDrag']
keys=['polarRaw','polarCorrected','orbit','zoom','reset','rotate','ground','albedo','preDrag','mouse_drag']
assert all(r[k][1]>100 and r[k][2]>1000 and r[k][3]==0 for k in keys)
assert r['orbit']==r['reset']==r['preDrag'] and len(set(r[k][0] for k in ['orbit','zoom','rotate','ground','albedo','mouse_drag']))==6
assert '自由视角' in r['afterDragLabel']
r['source_glb_sha256']=hashlib.sha256((file.parent/'SM_Triton.glb').read_bytes()).hexdigest()
r['viewer_html_sha256']=hashlib.sha256(file.read_bytes()).hexdigest()
r['tested_url_scheme']='file'
r['sample_record_fields']=['pixel_sample_FNV32','distinct_sample_RGB_colors','sample_pixels_above_sky','WebGL_getError']
r['input_method']='WebKitGTK 4.1 on an isolated X11 virtual display, real XTEST pointer movement with button 1 held, DOM wheel and keyboard, preset and pure-albedo mode.'
dest=file.parent/'qa'/'viewer_browser_checks.json'
dest.write_text(json.dumps(r,indent=2,ensure_ascii=False))

