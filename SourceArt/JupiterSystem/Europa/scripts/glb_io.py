"""Read this pack's glTF 2.0 binary primitive with node transform verified."""
import json
import struct
from pathlib import Path
import numpy as np

def read_glb(path):
    data = Path(path).read_bytes()
    assert data[:4] == b'glTF' and struct.unpack_from('<I',data,4)[0] == 2
    size = struct.unpack_from('<I',data,12)[0]
    doc = json.loads(data[20:20+size])
    raw = memoryview(data)[28+size:]
    comp = {5126:'<f4',5125:'<u4',5123:'<u2',5121:'u1'}
    dims = {'VEC2':2,'VEC3':3,'SCALAR':1,'VEC4':4}
    def accessor(idx):
        a = doc['accessors'][idx]
        v = doc['bufferViews'][a['bufferView']]
        dt = np.dtype(comp[a['componentType']])
        n = dims[a['type']]
        return np.ndarray((a['count'],n), dtype=dt, buffer=raw, offset=v.get('byteOffset',0)+a.get('byteOffset',0),
             strides=(v.get('byteStride',dt.itemsize*n),dt.itemsize)).copy()
    nodes = [n for n in doc['nodes'] if 'mesh' in n]
    assert len(nodes) == 1
    assert all(k not in nodes[0] for k in ('matrix','translation','rotation','scale'))
    prim = doc['meshes'][nodes[0]['mesh']]['primitives'][0]
    att = prim['attributes']
    def zup(arr):
        return np.column_stack((arr[:,0],-arr[:,2],arr[:,1])).astype(float)
    return zup(accessor(att['POSITION'])), accessor(prim['indices']).reshape(-1,3).astype(int), zup(accessor(att['NORMAL'])), accessor(att['TEXCOORD_0']),doc
