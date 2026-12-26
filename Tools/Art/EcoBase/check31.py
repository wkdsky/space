"""Read back the exported triangles, sidecar PNGs and ENU placements."""
from io31 import *
import zlib,struct,hashlib,re
import numpy as np
from PIL import Image
def check_file(p):
    raw=p.read_bytes()
    head=struct.Struct('<QQQB' if struct.unpack_from('<I',raw,23)[0]>=7500 else '<IIIB')
    indices=[];uv=0
    def scan(start,limit):
        nonlocal uv
        while start+head.size<=limit:
            end,count,size,n=head.unpack_from(raw,start)
            if not end:break
            pos=start+head.size
            name=raw[pos:pos+n]
            pos+=n
            if name==b'LayerElementUV':uv+=1
            if name==b'PolygonVertexIndex':
                number,compress,length=struct.unpack_from('<III',raw,pos+1)
                buf=raw[pos+13:pos+13+length]
                index=np.frombuffer(zlib.decompress(buf) if compress else buf,dtype='<i4',count=number)
                assert (index[2::3]<0).all() and (index<0).sum()*3==number
                indices.append(np.where(index<0,~index,index).reshape(-1,3))
            scan(pos+size,end)
            start=end
    scan(27,len(raw))
    assert len(indices)==uv,(p,len(indices),uv)
    assert b'EcoBase\\R3\\' not in raw,p
    names=set(i.decode() for i in re.findall(rb'T_Eco_\w+\.png',raw))
    assert all((tex/i).exists() for i in names)
    # Per mesh, independent of coincidence between bolted parts.
    tri=[];offset=0
    for f in indices:
        tri.append(f+offset)
        offset+=int(f.max())+1
    a=np.concatenate(tri).astype('int64')
    b=np.roll(a,1,axis=1)
    edges=np.minimum(a,b)*offset+np.maximum(a,b)
    bad=np.count_nonzero(np.unique(edges,return_counts=True)[1]!=2)
    return len(a),int(bad),uv,names
def verify():
    d=json.loads(report.read_text('utf8'))
    result={};maps=set();total=0;pieces=0
    assert set(p.stem for p in art.glob('*.fbx'))==set(d['fbx'])
    for k in d['fbx']:
        n,bad,uv,used=check_file(art/(k+'.fbx'))
        assert n==d['assets'][k]['triangles'] and not bad,(k,n,bad,d['assets'][k]['triangles'])
        maps.update(used);total+=n;pieces+=uv
    assert total==d['export_triangles']
    assert d['packed_sha256'].keys()==set(p.name for p in tex.glob('*.png'))
    for name,value in d['packed_sha256'].items():
        assert hashlib.sha256((tex/name).read_bytes()).hexdigest()==value
        with Image.open(tex/name) as im:
            assert list(im.size)==d['textures'][name]
            im.verify()
    for i in ('B1','B2','B3','BM'):
        rec=d['specimen_delta'][i]
        assert hashlib.sha256((root/rec['source']).read_bytes()).hexdigest()==rec['source_sha256']
        assert rec['triangles_after']==d['assets']['SM_Eco_Specimen'+i]['triangles']
    summary=dict(independent_fbx=len(d['fbx']),triangles=total,meshes_with_uv=pieces,nonmanifold_edges=0,
                 referenced_png=len(maps),packed_png=len(d['textures']),master_only=sorted(d['textures'].keys()-maps))
    print(summary)
    views=[4,6,7,8,9,10,11,12,13,14]
    assert set(images.glob('*.png'))=={png(i) for i in views}
    sizes={}
    for i in views:
        with Image.open(png(i)) as im:
            assert im.width>=3000
            sizes[png(i).name]=im.size
            im.verify()
    print(sizes)
    with writing([report]):
        d=json.loads(report.read_text('utf8'))
        d.update(fbx_readback=summary,review_plates=sizes,review_status='Antigravity and user pending')
        report.write_text(json.dumps(d,ensure_ascii=False,indent=2),encoding='utf8')
if __name__=='__main__':verify()
