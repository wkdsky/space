"""Write glTF 2.0 in metres. Geometry is baked by semantic group to limit draw calls."""
from browser import ROOT as R
from collections import defaultdict
import numpy as np
import math,json,base64,struct
def encode(data,name):
    geom,tx=data['geometries'],data['textures']
    buf=bytearray()
    gltf={'asset':{'version':'2.0','generator':'Noctis level kit 3.0'},'scene':0,'scenes':[{'name':name,'nodes':[]}],'nodes':[],'bufferViews':[],'accessors':[],'materials':[],'meshes':[]}
    def add(k,d):
        L=gltf.setdefault(k,[]);L.append(d);return len(L)-1
    def block(raw,target=0):
        buf.extend(b'\0'*(-len(buf)%4))
        item={'buffer':0,'byteOffset':len(buf),'byteLength':len(raw)}
        if target:item['target']=target
        buf.extend(raw);return add('bufferViews',item)
    def acc(ar,kind,component=5126,normalized=False,bounds=False):
        desc={'bufferView':block(ar.tobytes(),34963 if kind=='SCALAR' else 34962),'componentType':component,'count':len(ar),'type':kind}
        if bounds:desc.update(min=ar.min(0).tolist(),max=ar.max(0).tolist())
        if normalized:desc['normalized']=True
        return add('accessors',desc)
    matKeys={}
    def material(shader,texture,alpha):
        key=(shader,texture,alpha)
        if key in matKeys:return matKeys[key]
        base={'metallicFactor':.06,'roughnessFactor':.87,'baseColorFactor':[1,1,1,float(alpha)]}
        m={'name':('Light' if shader=='lit' else 'Matte')+('_Sign'+texture if texture!='-1' else ''),'doubleSided':True,'pbrMetallicRoughness':base}
        if texture!='-1':
            idx=add('images',{'mimeType':'image/png','bufferView':block(base64.b64decode(tx[texture]))})
            base['baseColorTexture']={'index':add('textures',{'source':idx})}
        if float(alpha)<1:m['alphaMode']='BLEND'
        if shader=='lit':
            gltf['extensionsUsed']=['KHR_materials_unlit'];m['extensions']={'KHR_materials_unlit':{}}
        matKeys[key]=add('materials',m);return matKeys[key]
    meshes={};faces=0;verts=0
    for key,lumps in data['parts'].items():
        which,tag,shade,tex,alpha=key.split('|')
        if which!=name:continue
        parts=defaultdict(list)
        for v in lumps:parts[str(v[0])].append(v[1:])
        ps=[];ns=[];cs=[];tr=[];uv=[];off=0
        for gid,values in parts.items():
            g=geom[gid];arr=np.asarray(values,dtype='f8');n=len(arr)
            mat=arr[:,3:].reshape((-1,4,4));linear=mat[:,:3,:3]
            pos=np.asarray(g['position']).reshape((-1,3));norm=np.asarray(g['normal']).reshape((-1,3));sz=len(pos)
            world=pos@linear+mat[:,3:4,:3]
            normals=norm@np.linalg.inv(linear).transpose(0,2,1)
            normlen=np.linalg.norm(normals,axis=2,keepdims=True)
            normals/=np.maximum(normlen,1e-8);normals[normlen[:,:,0]<1e-7]=[0,1,0]
            col=np.broadcast_to(arr[:,None,:3],(n,sz,3))
            if g['rgb']:col=col*np.array(g['rgb']).reshape((1,sz,3))
            if tex!='-1':
                coords=np.array(g['tex']).reshape((-1,2));coords[:,1]=1-coords[:,1];uv.append(np.tile(coords,(n,1)))
            index=np.array(g['tri']) if g['tri'] else np.arange(sz)
            index=(index[None,:]+np.arange(n)[:,None]*sz+off).reshape(n,-1,3)
            neg=np.linalg.det(linear)<0
            if neg.any():index[neg]=index[neg,:,::-1]
            tr.append(index.reshape(-1))
            ps.append(world.reshape((-1,3)));ns.append(normals.reshape((-1,3)));cs.append(col.reshape((-1,3)))
            off+=sz*n
        if not off:continue
        P=np.vstack(ps).astype('<f4');N=np.vstack(ns).astype('<f4')
        assert np.isfinite(P).all() and np.isfinite(N).all()
        rgb=np.vstack(cs).clip(0,1);C=np.ones((len(rgb),4),dtype='u1')*255;C[:,:3]=np.rint(rgb*255).astype('u1')
        attrs={'POSITION':acc(P,'VEC3',bounds=True),'NORMAL':acc(N,'VEC3'),'COLOR_0':acc(C,'VEC4',5121,True)}
        if uv:attrs['TEXCOORD_0']=acc(np.vstack(uv).astype('<f4'),'VEC2')
        ind=np.concatenate(tr).astype('<u4')
        assert len(ind)%3==0 and int(ind.max())<len(P)
        mi=material(shade,tex,alpha)
        meshes.setdefault(tag,[]).append({'attributes':attrs,'indices':acc(ind,'SCALAR',5125),'material':mi})
        faces+=len(ind)//3;verts+=off
    parents={}
    for tag,primitives in meshes.items():
        section=tag.split('.')[0]
        if section not in parents:
            parents[section]=add('nodes',{'name':section+'_Group','children':[]})
            gltf['scenes'][0]['nodes'].append(parents[section])
        mid=add('meshes',{'name':tag,'primitives':primitives})
        ni=add('nodes',{'mesh':mid,'name':tag});gltf['nodes'][parents[section]]['children'].append(ni)
    buf.extend(b'\0'*(-len(buf)%4));gltf['buffers']=[{'byteLength':len(buf)}]
    raw=json.dumps(gltf,ensure_ascii=False,separators=(',',':'),allow_nan=False).encode()
    raw+=b' '*(-len(raw)%4)
    path=R/'mesh'/(name+'.glb')
    with path.open('wb') as f:
        f.write(struct.pack('<4sIIII',b'glTF',2,28+len(raw)+len(buf),len(raw),0x4E4F534A))
        f.write(raw);f.write(struct.pack('<II',len(buf),0x004E4942));f.write(buf)
    return {'file':path.name,'groups':len(meshes),'triangles':faces,'vertices':verts,'maps':len(gltf.get('images',[])),'bytes':path.stat().st_size}
def export_mesh(page):
    snapshot=page.evaluate((R/'tools/snapshot.js').read_text(encoding='utf8'))
    assert snapshot['ctr']>20000
    report=[encode(snapshot,x) for x in ('Mine','CavernClosure','Fleet','Hall','HallRoof','PressProxy','ChamberActors')]
    print(report)
    (R/'reports'/'mesh.json').write_text(json.dumps(report,indent=2),encoding='utf8')
