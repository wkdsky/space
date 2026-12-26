"""Browser harness. Only for regenerating exports/tests. The viewer needs no server."""
from pathlib import Path
from playwright.sync_api import sync_playwright
from contextlib import contextmanager
import os
ROOT=Path(__file__).resolve().parents[1]
@contextmanager
def browser():
    with sync_playwright() as p:
        opts={}
        if os.environ.get('CHROMIUM'):opts['executable_path']=os.environ['CHROMIUM']
        b=p.chromium.launch(headless=True,args=['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader','--ignore-gpu-blocklist'],**opts)
        page=b.new_page(viewport={'width':1440,'height':920})
        errors=[]
        page.on('pageerror',lambda e:errors.append(str(e)+' '+str(e.stack)))
        page.add_init_script('window.requestAnimationFrame=()=>{};')
        try:
            page.goto((ROOT/'Noctis_Zero_3D.html').resolve().as_uri()+'#mine',wait_until='load')
            if errors:raise RuntimeError(errors)
            page.evaluate('()=>{initRun();renderSim();world.updateMatrixWorld(true)}')
            yield page
            if errors:raise RuntimeError(errors)
        finally:b.close()
