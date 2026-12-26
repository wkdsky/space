from eco import *
import eco
from io3 import tex
pivots={}
def pivot(name,xyz):
    pivots[name]=[list(row) for row in Matrix.Translation(Vector(xyz))]
def face(o,axis='-Y',rect=(0,0,1,1)):
    me=o.data
    uv=me.uv_layers.active or me.uv_layers.new(name='UV0')
    ix='XYZ'.index(axis[-1]);sign=-1 if '-' in axis else 1
    u,v=[(1,2),(0,2),(0,1)][ix]
    co=np.array([tuple(p.co) for p in me.vertices])
    pts=(co-co.min(0))/np.maximum(np.ptp(co,axis=0),1e-8)
    if sign*(-1 if ix==1 else 1)<0:pts[:,u]=1-pts[:,u]
    a,b,c,d=rect
    # Keep print UV0 exclusive to the graphic. Return faces use stock edge material.
    coated=o.active_material and o.active_material.get('set') not in ('WipedBloodDecal','POD03_Damage','PodFrost')
    if coated and len(me.materials)==1:me.materials.append(mats['dark'])
    for poly in me.polygons:
        front=poly.normal[ix]*sign>.5
        if coated:poly.material_index=0 if front else 1
        side=max(range(3),key=lambda j:abs(poly.normal[j]))
        for i in poly.loop_indices:
            p=pts[me.loops[i].vertex_index]
            if front:uv.data[i].uv=(a+(c-a)*p[u],1-d+(d-b)*p[v])
            elif coated:
                uv.data[i].uv=(p[(side+1)%3]*.30+side*.333,p[(side+2)%3]*.45+(.5 if poly.normal[side]>0 else 0))
            else:uv.data[i].uv=(.001+.0005*p[u],.001+.0005*p[v])
    return o
def bind(mat,name,decal=False,tint=None):
    nt=mat.node_tree;bs=nt.nodes.get('Principled BSDF')
    if bs is None:return
    for node in list(nt.nodes):
        if node!=bs and node.type!='OUTPUT_MATERIAL':nt.nodes.remove(node)
    def node(k,x,y):
        obj=nt.nodes.new('ShaderNode'+k);obj.location=(x,y);return obj
    link=nt.links.new
    bs.location=(0,200);nt.nodes.get('Material Output').location=(380,180)
    for i,(suffix,socket) in enumerate([('','Base Color'),('_Roughness','Roughness'),('_Metallic','Metallic'),('_Normal','Normal'),('_Emissive','Emission Color')]):
        p=tex/('T_Eco_'+name+suffix+'.png')
        if i==4 and not p.exists():continue
        texnode=node('TexImage',-820,660-340*i)
        img=bpy.data.images.load(str(p),check_existing=True)
        if i in [1,2,3] and img.colorspace_settings.name!='Non-Color':img.colorspace_settings.name='Non-Color'
        texnode.image=img
        sock=texnode.outputs[0]
        if not i and decal:link(texnode.outputs[1],bs.inputs['Alpha'])
        if i==3:
            nm=node('NormalMap',-405,-360);link(sock,nm.inputs[1]);sock=nm.outputs[0]
            nm.inputs[0].default_value=.17 if name in ['Steel','Titanium','Coating'] else .62
        if tint and i in (0,4):
            mul=node('MixRGB',-425,520-i*320);mul.blend_type='MULTIPLY'
            mul.inputs[0].default_value=1;mul.inputs[2].default_value=(*tint,1)
            link(sock,mul.inputs[1]);sock=mul.outputs[0]
        if tint and i in (1,2):
            mul=node('Math',-420,600-338*i);mul.operation='MULTIPLY'
            mul.inputs[1].default_value=bs.inputs[socket].default_value/(.47 if i==1 else .5)
            link(sock,mul.inputs[0]);sock=mul.outputs[0]
        link(sock,bs.inputs[socket])
    mat['set']=name
def skin(name,emit=0,alpha=1,decal=False):
    mat=matl(name,(.52,.56,.58),.1,.43,emit,alpha)
    if 'set' not in mat:bind(mat,name,decal)
    return mat
def palette3():
    palette()
    matl('fabric',(.12,.13,.16));matl('linen',(.62,.61,.58))
    off=matl('ScreenOff',(0,0,0),0,.91);off.use_fake_user=True
    off.node_tree.nodes['Principled BSDF'].inputs['Specular IOR Level'].default_value=.035
def finish():
    tiles=dict(white='Ceramic',titan='Titanium',steel='Steel',dark='Anodized',floor='Composite',pearl_grip='Composite',fabric='Fabric',linen='Linen',mars='Regolith',ferric='Basalt',mono='PV',dust='PV',pv='PV')
    for key,m in mats.items():
        if not m.users or 'set' in m or key in ['ScreenOff','glass']:continue
        if key.startswith('basalt'):tiles[key]='Basalt'
        if key in tiles:bind(m,tiles[key])
        elif m.node_tree.nodes.get('Principled BSDF'):
            bind(m,'Coating',tint=tuple(m.diffuse_color[:3]))
    # Use additive, transparent light shells so the radiograph remains legible through both walls.
    for key,power in [('BeamCore',.22),('BeamHalo',.101),('LabGel',.025)]:
        if key not in mats:continue
        mat=mats[key];nt=mat.node_tree
        transparent=nt.nodes.new('ShaderNodeBsdfTransparent');transparent.location=(80,-870)
        if key=='LabGel':transparent.inputs[0].default_value=(.84,.967,1,1)
        bs=nt.nodes.get('Principled BSDF')
        glow=nt.nodes.new('ShaderNodeEmission');glow.location=(80,-1050)
        glow.inputs[1].default_value=power
        nt.links.new(bs.inputs['Emission Color'].links[0].from_socket,glow.inputs[0])
        add=nt.nodes.new('ShaderNodeAddShader');add.location=(330,-870)
        for j,obj in enumerate([transparent,glow]):nt.links.new(obj.outputs[0],add.inputs[j])
        nt.links.new(add.outputs[0],nt.nodes.get('Material Output').inputs[0])
    off=mats['ScreenOff']
    for ob in bpy.context.scene.objects:
        if ob.type!='MESH' or not ob.active_material:continue
        m=ob.active_material;key=m.get('set','')
        if key.startswith(('Decoder','HubScope','LabGuide','LabScope','LabRF','LabStrata','HabKiosk')) or ob.name.startswith(('COPDisplay','Bedside screen')):
            ob['power_screen']=True
            if off.name not in ob.data.materials:ob.data.materials.append(off)
        if key=='PV':face(ob,'+Z')
        if ob.name.startswith('Lab | sterile backing'):ob.data.materials[0]=mats['dark']
        if key.startswith(('Etch','PodFrost','WipedBlood','POD03_Damage')):ob.visible_shadow=False
def project(me):
    if me.uv_layers:return
    lay=me.uv_layers.new(name='UV0')
    co=np.empty(len(me.vertices)*3,np.float32);me.vertices.foreach_get('co',co)
    n=np.empty(len(me.polygons)*3,np.float32);me.polygons.foreach_get('normal',n);n=n.reshape(-1,3)
    k=np.empty(len(n),np.int32);me.polygons.foreach_get('loop_total',k)
    vi=np.empty(len(me.loops),np.int32);me.loops.foreach_get('vertex_index',vi)
    xyz=co.reshape(-1,3)[vi]
    axis=np.repeat(np.abs(n).argmax(1),k)
    i=np.arange(len(vi))
    uv=xyz[i[:,None],np.stack([axis==0,np.where(axis==2,1,2)],1).astype(int)]
    uv[:,0]*=np.repeat(np.sign(n[np.arange(len(n)),np.abs(n).argmax(1)]),k)*np.where(axis==1,-1,1)
    key=me.materials[0].get('set','') if me.materials else ''
    span={'Ceramic':4.6,'Composite':4.8,'Regolith':13.7,'Basalt':1.56,'Fabric':.55,'Linen':.58}.get(key,1.16)
    lay.data.foreach_set('uv',(uv/span+.4321).astype('f').ravel())
