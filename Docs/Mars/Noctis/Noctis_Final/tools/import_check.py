"""Independent glTF loader round trip. Only the whitelisted files can be served."""
from browser import browser,ROOT
import http.server,threading,json
main=b"""<script type="importmap">{"imports":{"three":"/three.module.js"}}</script>
<script type=module>
import * as T from "three"; import { GLTFLoader } from '/loaders/GLTFLoader.js';
const log=[];
for (let n of ['Mine','CavernClosure','Fleet','Hall','HallRoof','PressProxy','ChamberActors']){
 let result=await new GLTFLoader().loadAsync('/'+n+'.glb'), triangles=0,count=0;
 result.scene.traverse(o=>{if(o.isMesh){count++;triangles+=(o.geometry.index?.count||o.geometry.attributes.position.count)/3}});
 log.push({scene:n,meshes:count,triangles,bounds:new T.Box3().setFromObject(result.scene).getSize(new T.Vector3()).toArray()});
}
window.results=log;</script>"""
allowed={s:ROOT/'vendor/check'/s for s in ['three.module.js','loaders/GLTFLoader.js','utils/BufferGeometryUtils.js']}
allowed.update({s:ROOT/'mesh'/s for s in ['Mine.glb','CavernClosure.glb','Fleet.glb','Hall.glb','HallRoof.glb','PressProxy.glb','ChamberActors.glb']})
class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        name=self.path[1:]
        if name and name not in allowed:self.send_error(404);return
        data=allowed[name].read_bytes() if name else main
        self.send_response(200)
        self.send_header('Content-Type',('application/javascript' if name.endswith('.js') else 'model/gltf-binary') if name else 'text/html')
        self.send_header('Content-Length',str(len(data)));self.end_headers();self.wfile.write(data)
    def log_message(self,*args):pass
if __name__=='__main__':
    with http.server.ThreadingHTTPServer(('127.0.0.1',0),Handler) as server:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        try:
            with browser() as page:
                page.goto(f'http://127.0.0.1:{server.server_port}/')
                page.wait_for_function('!!window.results',polling=100,timeout=100000)
                result=page.evaluate('window.results')
                stats=json.loads((ROOT/'reports/mesh.json').read_text(encoding='utf8'))
                assert [r['triangles'] for r in result]==[r['triangles'] for r in stats]
                print(result)
                (ROOT/'reports/roundtrip.json').write_text(json.dumps(result,indent=2),encoding='utf8')
        finally:server.shutdown()
