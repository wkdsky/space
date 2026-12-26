"""Build the single-file viewer with Python 3 standard library, no network."""
from pathlib import Path
root=Path(__file__).resolve().parent
def load(rel):
    return (root/rel).read_text(encoding='utf-8')
app='\n'.join(load('src/'+name+'.js') for name in ('world','zero','link','sim','ui','foundry','ops'))
output=load('src/shell.html').replace('<script>',load('src/hud.html')+'<script>')+'\n/*\n'+load('vendor/LICENSE')+'\n*/\n'+load('vendor/three.min.js')+'\n</script><script>\n'+app+'\n</script></body></html>\n'
(root/'Noctis_Zero_3D.html').write_bytes(output.encode('utf-8'))
print('Noctis_Zero_3D.html',len(output.encode('utf-8')),'bytes')
