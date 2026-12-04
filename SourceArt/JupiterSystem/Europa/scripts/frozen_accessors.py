"""Compare raw glTF accessor bytes and reconstructed, face-ordered corner buffers."""
import hashlib,json,struct
from pathlib import Path
import numpy as np

def h(data): return hashlib.sha256(data).hexdigest()
def streams(path):
    data=path.read_bytes(); length,tag=struct.unpack_from('<I4s',data,12)
    assert tag==b'JSON'
    doc=json.loads(data[20:20+length]);glbin=memoryview(data)[28+length:];pr=doc['meshes'][0]['primitives'][0]
    out={}
    for semantic,i in [('indices',pr['indices']),*pr['attributes'].items()]:
        desc=doc['accessors'][i];bv=doc['bufferViews'][desc['bufferView']]
        dim={'SCALAR':1,'VEC2':2,'VEC3':3}[desc['type']]
        dt=np.dtype({5126:'<f4',5125:'<u4',5123:'<u2',5121:'u1'}[desc['componentType']])
        stride=bv.get('byteStride',dim*dt.itemsize)
        values=np.ndarray((desc['count'],dim),dtype=dt,buffer=glbin,offset=bv.get('byteOffset',0)+desc.get('byteOffset',0),strides=(stride,dt.itemsize))
        out[semantic]=(desc,values)
    img=doc['bufferViews'][doc['images'][0]['bufferView']]
    return (doc,h(data),out,bytes(glbin[img['byteOffset']:img['byteOffset']+img['byteLength']]))
def compare(base,out):
    old,sh0,a,image0=streams(base/'SM_Europa.glb');new,sh1,b,image1=streams(out/'SM_Europa.glb')
    assert sh0=='87cc5afd81e1b4b87f6cf3f89feb51b089dcc19c5053037d4ba62aeaeb911c2b'
    result={}
    for key in ('POSITION','indices','NORMAL','TEXCOORD_0'):
        a0,x=a[key]; a1,y=b[key]
        result[key]=dict(v1_sha256=h(x.tobytes()),v2_sha256=h(y.tobytes()),byte_length=x.nbytes,byte_identical=x.tobytes()==y.tobytes(),descriptor_equal=(a0==a1),component_type=a0['componentType'],count=a0['count'])
    ids0=a['indices'][1].ravel();ids1=b['indices'][1].ravel()
    p0=a['POSITION'][1][ids0];p1=b['POSITION'][1][ids1];n0=a['NORMAL'][1][ids0];n1=b['NORMAL'][1][ids1]
    n0d=n0.astype(float);n1d=n1.astype(float)
    amax=np.rad2deg(np.arctan2(np.linalg.norm(np.cross(n0d,n1d),axis=1),np.einsum('ij,ij->i',n0d,n1d))).max()
    corner=dict(count=len(ids0),positions_equal=p0.tobytes()==p1.tobytes(),normals_equal=n0.tobytes()==n1.tobytes(),v1_corner_POSITION_sha256=h(p0.tobytes()),v2_corner_POSITION_sha256=h(p1.tobytes()),v1_corner_NORMAL_sha256=h(n0.tobytes()),v2_corner_NORMAL_sha256=h(n1.tobytes()),max_position_delta_m=float(np.linalg.norm(p0.astype(float)-p1,axis=1).max()),max_normal_delta_deg=float(amax))
    files={}
    for p in [base/'Europa_landmarks.json',*sorted((base/'review_data').glob('route_*.csv'))]:
        rel=p.relative_to(base);f=out/rel
        x=h(p.read_bytes());y=h(f.read_bytes());files[str(rel)]=dict(v1=x,v2=y,byte_identical=x==y)
    p0=old['materials'][0]['pbrMetallicRoughness'];p1=new['materials'][0]['pbrMetallicRoughness']
    assert p1['roughnessFactor']==.8 and p1['metallicFactor']==0.
    assert len(files)==7 and all(z['byte_identical'] for z in files.values())
    assert all(result[k]['byte_identical'] and result[k]['descriptor_equal'] for k in ('POSITION','indices','NORMAL'))
    assert corner['max_position_delta_m']==corner['max_normal_delta_deg']==0.0 and corner['positions_equal'] and corner['normals_equal']
    assert not result['TEXCOORD_0']['byte_identical'];assert image0!=image1 and image1==(out/'T_Europa_BaseColor.png').read_bytes()
    import copy
    switched=copy.deepcopy(old)
    switched['materials'][0]['pbrMetallicRoughness']['roughnessFactor']=p1['roughnessFactor']
    imgidx=new['images'][0]['bufferView']
    switched['bufferViews'][imgidx]['byteLength']=new['bufferViews'][imgidx]['byteLength']
    switched['buffers'][0]['byteLength']=new['buffers'][0]['byteLength']
    assert switched==new
    return dict(v1_glb_sha256=sh0,v2_glb_sha256=sh1,accessors=result,face_ordered_corners=corner,frozen_files=files,all_other_glTF_JSON_fields_unchanged=True,v1_roughness=p0['roughnessFactor'],v2_roughness=p1['roughnessFactor'],baseline_reference_in_landmarks=json.loads((out/'Europa_landmarks.json').read_text())['sha256'],v2_image_sha256=h(image1))
