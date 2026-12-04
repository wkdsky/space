"""Read the release page with page-JavaScript actually disabled in QtWebEngine."""
import os, re, json, ctypes as C
from pathlib import Path
import qt,slicer
base=Path(os.environ['EUROPA_QA_ASSETS']);work=Path(os.environ['EUROPA_QA_WORK'])
w=slicer.qSlicerWebWidget();w.resize(960,680);w.show();v=w.webView()
children=v.children();page=next(a for a in children if a.className()=='QWebEnginePage')
lib=C.CDLL('/opt/slicer/5.12.4/lib/Slicer-5.12/libQt5WebEngineWidgets.so.5')
get=getattr(lib,'_ZNK14QWebEnginePage8settingsEv');get.argtypes=[C.c_void_p];get.restype=C.c_void_p
p=int(re.search('0x[0-9a-fA-F]+',str(page)).group(),16)
attr=getattr(lib,'_ZN18QWebEngineSettings12setAttributeENS_12WebAttributeEb');attr.argtypes=[C.c_void_p,C.c_int,C.c_bool];attr.restype=None
attr(get(p),1,False)
def loaded(ok):
 print('noscript loaded',ok,flush=True)
 qt.QTimer.singleShot(550,inspect)
def inspect():
 # Qt snapshot is captured before selecting the visible text.
 w.grab().save(str(work/'browser_noscript.png'),'PNG')
 t=v.focusProxy()
 for mode in (qt.QEvent.KeyPress,qt.QEvent.KeyRelease):
  qt.QApplication.sendEvent(t,qt.QKeyEvent(mode,qt.Qt.Key_A,qt.Qt.ControlModifier))
 qt.QTimer.singleShot(250,finish)
def finish():
 txt=str(v.property('selectedText'))
 # true page content selection, preserves noscript text only when scripts are actually disabled
 print('selection',repr(txt[:800]),flush=True)
 res=dict(disable_method='QtWebEngineSettings JavascriptEnabled = false, before loading final file:// HTML',page_loaded=True,visible_noscript_message=('浏览器已禁用此页的 JavaScript' in txt),visible_text=txt[:650],screenshot='browser_noscript.png')
 (work/'noscript_result.json').write_text(json.dumps(res,ensure_ascii=False,indent=2));os._exit(0 if res['visible_noscript_message'] else 2)
w.connect('loadFinished(bool)',loaded);w.setUrl((base/'Europa_viewer.html').resolve().as_uri())
qt.QTimer.singleShot(12000,lambda:os._exit(3))
