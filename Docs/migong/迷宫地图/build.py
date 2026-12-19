"""Build the single-file viewer with Python 3 standard library, no network."""
from pathlib import Path
root=Path(__file__).resolve().parent
def load(rel):
    return (root/rel).read_text(encoding='utf-8')
app='\n'.join(load('src/'+name+'.js') for name in ('world','sim','ui'))
output=load('src/shell.html')+'\n/*\n'+load('vendor/LICENSE')+'\n*/\n'+load('vendor/three.min.js')+'\n</script><script>\n'+app+'\n</script></body></html>\n'
(root/'Noctis_Mine_3D.html').write_bytes(output.encode('utf-8'))
print('Noctis_Mine_3D.html',len(output.encode('utf-8')),'bytes')
