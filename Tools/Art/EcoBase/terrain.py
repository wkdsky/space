from pathlib import Path
import struct,ctypes as ct,hashlib,numpy as np
root=Path.cwd()
b=(root/'Content/Space/Planets/MarsSystem/Mars/SM_Mars.uasset').read_bytes()
digest=hashlib.sha256(b).hexdigest()
assert digest=='6392014d2a69562204f14956e5cee9be3c97001999225d8959695ffdce196d8d'
decode=ct.CDLL(r'D:\Software\UE_5.8\Engine\Binaries\DotNET\AutomationTool\runtimes\win-x64\native\oo2core.dll').OodleLZ_Decompress
i=b.index(bytes.fromhex('b7756362'))
count,size=struct.unpack_from('>IQ',b,i+12)
off=i+64+4*count
a=bytearray()
for k in range(count):
    n=struct.unpack_from('>I',b,i+64+k*4)[0]
    sz=min(1<<b[i+11],size-len(a))
    buf=ct.create_string_buffer(sz)
    assert decode(b[off:off+n],n,buf,sz,1,0,0,None,0,None,None,None,0,3)==sz
    a+=buf.raw
    off+=n

def attr(key,fmt,n):
    return np.frombuffer(a,fmt,n,a.index(key)+len(key)+29)
xyz=attr(b'Position ','<f4',34733*3).reshape(-1,3)
idx=attr(b'VertexIndex','<i4',207966)[attr(b'VertexInstanceIndex','<i4',207966)].reshape(-1,3)
O=np.array([-2491.469034,29539.239873,1394.966871])
E,N,U=np.array([[-.003510803,.046875876,-.998894552],[.996463525,.084025284,.000440859],[-.083953065,.995360439,.047005097]])
R=np.linalg.norm(O)/100
verts=(xyz-O)@np.array([E,N,U]).T/100
tri=verts[idx]
if np.median(np.sum(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])*(tri[:,0]+[0,0,R]),axis=1))<0:
    idx=idx[:,::-1]
