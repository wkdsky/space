"""Independent bufferView and accessor byte comparison. Compare all frozen records and camera matrices."""
import argparse, hashlib, json, struct
from pathlib import Path
from copy import deepcopy
import numpy as np
from frozen_data_v3 import V2, FROZEN, CAMS, CSVS

def sha(x):return hashlib.sha256(x).hexdigest()
def read_model(p):
    b=p.read_bytes();assert b[:4]==b'glTF'
    version,total=struct.unpack_from('<II',b,4)
    assert (version,total)==(2,len(b))
    chunks={}
    offset=12
    while offset<len(b):
        n,t=struct.unpack_from('<I4s',b,offset)
        chunks[t]=b[offset+8:offset+8+n]
        offset+=8+n
    g=json.loads(chunks[b'JSON']);binbuf=chunks[b'BIN\x00']
    def view(k):
        d=g['bufferViews'][k];o=d.get('byteOffset',0)
        return binbuf[o:o+d['byteLength']]
    p=g['meshes'][0]['primitives'][0]
    mapping={**p['attributes'],'indices':p['indices']}
    attrs={}
    for sem,k in mapping.items():
        ac=g['accessors'][k];d=g['bufferViews'][ac['bufferView']]
        assert 'byteStride' not in d and ac.get('byteOffset',0)==0
        raw=view(ac['bufferView'])
        dtype=np.dtype({5126:'<f4',5123:'<u2',5125:'<u4'}[ac['componentType']])
        size={'SCALAR':1,'VEC2':2,'VEC3':3}[ac['type']]
        a=np.frombuffer(raw,dtype=dtype).reshape(ac['count'],size)
        attrs[sem]=(a,raw)
    imgid=g['images'][0]['bufferView'];img=view(imgid)
    start=g['bufferViews'][imgid]['byteOffset']
    return g,attrs,img,binbuf[:start],sha(b)

def count_fields(v):
    if isinstance(v,dict):return sum(count_fields(x) for x in v.values())
    if isinstance(v,list):return sum(count_fields(x) for x in v)
    return int(type(v) in (int,float))

def verify(base,out):
    ga,a,old_tex,old_body,old_hash=read_model(base/'SM_Triton.glb')
    gb,b,new_tex,body,cur=read_model(out/'SM_Triton.glb')
    assert old_hash==V2 and old_hash!=cur
    assert old_body==body
    j=deepcopy(gb);iv=ga['images'][0]['bufferView']
    j['bufferViews'][iv]['byteLength']=ga['bufferViews'][iv]['byteLength'];j['buffers'][0]['byteLength']=ga['buffers'][0]['byteLength']
    assert j==ga
    assert set(a)==set(b)=={'POSITION','NORMAL','indices','TEXCOORD_0'}
    comparisons={}
    for sem,(x,raw) in a.items():
        y,new=b[sem]
        assert raw==new and x.shape==y.shape,(sem,x.shape,y.shape)
        comparisons[sem]={'v2_sha256':sha(raw),'v3_sha256':sha(new),'byte_length':len(raw),'changed_bytes':0,'changed_values':0,'maximum_abs_value_difference':0,'shape':list(x.shape)}
    fi=b['indices'][0].ravel();assert len(fi)==46728
    pos=b['POSITION'][0];norm=b['NORMAL'][0];uv=b['TEXCOORD_0'][0]
    phys,reverse=np.unique(pos,axis=0,return_inverse=True);faces=reverse[fi].reshape(-1,3)
    assert len(phys)==7790 and len(faces)==15576
    tr=phys[faces].astype(float);fn=np.cross(tr[:,1]-tr[:,0],tr[:,2]-tr[:,0])
    ed=np.sort(np.concatenate([faces[:,[0,1]],faces[:,[1,2]],faces[:,[2,0]]]),axis=1)
    e,cnt=np.unique(ed,axis=0,return_counts=True)
    assert np.all(cnt==2) and np.all(np.sum(fn*tr[:,0],axis=1)>0)
    assert new_tex==(out/'T_Triton_BaseColor.png').read_bytes() and new_tex!=old_tex
    records={}
    for n in FROZEN:
        old=(base/n).read_bytes();now=(out/n).read_bytes()
        assert old.replace(V2.encode(),cur.encode())==now and (out/'qa/v2_reference'/n).read_bytes()==old,n
        records[n]={'v2_bytes_sha256':sha(old),'v3_bytes_sha256':sha(now),'hash_binding_occurrences':old.count(V2.encode()),'changed_bytes_after_hash_rebind':0,'archival_baseline_byte_identical':True}
        if n.endswith('.csv'):records[n]['data_rows']=len(old.splitlines())-1
        else:records[n]['numeric_fields_compared']=count_fields(json.loads(old))
    ea=json.loads((base/'Engineering.json').read_bytes());eb=json.loads((out/'Engineering.json').read_bytes())
    checks=dict()
    for k,orig in ea.items():
        if k in ('glb_sha256','material_uv','v2_uv_and_albedo_audit'):continue
        assert orig==eb[k],k
        checks[k]={'numeric_fields':count_fields(orig),'changed_values':0}
    mat=dict(eb['material_uv']);mat['texture_sha256']=ea['material_uv']['texture_sha256']
    assert mat==ea['material_uv'] and eb['material_uv']['texture_sha256']==sha(new_tex)
    ncam=[len(json.loads((out/n).read_bytes())['cameras']) for n in CAMS];assert ncam==[26,3]
    marks=json.loads((out/FROZEN[0]).read_bytes())
    assert len(ea['routes'])==len(marks['route_ids'])==7
    result={'v2_glb_sha256':V2,'v3_glb_sha256':cur,'method':'Independent GLB chunk reader. Compares the raw bufferView bytes and every encoded number; metadata structure normalized only for two byteLength fields. Data record comparisons allow replacement of the 64-character source SHA only. Exact V2 reference files are supplied.',
       'accessors':comparisons,'all_binary_data_before_png':{'length':len(body),'sha256':sha(body),'changed_bytes':0},'gltf_json_changes':['buffers[0].byteLength','image bufferView byteLength'],
       'corners':{'count':len(fi),'position_sha256':sha(pos[fi].tobytes()),'normal_sha256':sha(norm[fi].tobytes()),'uv_sha256':sha(uv[fi].tobytes()),'changed_order_positions_winding_normals_uv':0},
       'topology':{'raw_attribute_vertices':len(pos),'physical_vertices':len(phys),'edges':len(e),'triangles':len(faces),'non_two_incident_edges':int(np.sum(cnt!=2)),'degenerate_or_inward_faces':int(np.sum(np.sum(fn*tr[:,0],axis=1)<=0))},
       'original_cameras':ncam[0],'additional_frozen_cameras':ncam[1],'landmarks':len(marks['landmarks']),'routes':len(ea['routes']),'route_ids':marks['route_ids'],
       'record_checks':records,'engineering_keys_with_zero_differences':checks,'original_material_shader_parameters_identical':ga['materials']==gb['materials'],
       'v3_embedded_png_identical_to_external':True,'v2_png_sha256':sha(old_tex),'v3_png_sha256':sha(new_tex)}
    (out/'qa/FreezeDiff_V2_V3.json').write_text(json.dumps(result,indent=2,ensure_ascii=False)+'\n')
    print('geometry, UV and all 29 cameras exactly equal',cur)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('v2',type=Path);p.add_argument('v3',type=Path)
    opts=p.parse_args();verify(opts.v2,opts.v3)
