# Linear values. Physical-scale texture stack, no linked image files.
def finish(name,rgb,metal=.2,rough=.41,power=0):
    m=M[name]=bpy.data.materials.new('TF03 / '+name)
    m.diffuse_color=(*rgb,1);m.use_nodes=True
    nt=m.node_tree;link=nt.links.new
    def node(t,x,y):
        n=nt.nodes.new('ShaderNode'+t);n.location=(x,y);return n
    bs=next(n for n in nt.nodes if n.type=='BSDF_PRINCIPLED')
    bs.inputs['Metallic'].default_value=metal
    bs.inputs['Roughness'].default_value=rough
    bs.inputs['Base Color'].default_value=(*rgb,1)
    if power:
        bs.inputs['Emission Color'].default_value=(*rgb,1)
        bs.inputs['Emission Strength'].default_value=power
        return
    if name=='Polarised':
        mix=node('MixShader',310,160);trans=node('BsdfTransparent',-50,450)
        trans.inputs[0].default_value=(.57,.82,.89,1)
        fr=node('Fresnel',-450,700);fr.inputs[0].default_value=1.68
        add=node('Math',-185,700);add.operation='ADD';add.inputs[1].default_value=.33
        link(fr.outputs[0],add.inputs[0]);link(add.outputs[0],mix.inputs[0])
        link(trans.outputs[0],mix.inputs[1]);link(bs.outputs[0],mix.inputs[2])
        out=next(n for n in nt.nodes if n.type=='OUTPUT_MATERIAL');out.location=(550,180);link(mix.outputs[0],out.inputs[0])
        return
    if name in ('Chalk','Lens','Rubber','Cerakote'):return
    pos=node('NewGeometry',-1730,130)
    def noise(scale,y,stretch=None):
        tex=node('TexNoise',-1250,y);tex.inputs['Scale'].default_value=scale
        tex.inputs['Detail'].default_value=3
        vec=pos.outputs['Position']
        if stretch:
            mul=node('VectorMath',-1500,y);mul.operation='MULTIPLY'
            mul.inputs[1].default_value=stretch;link(vec,mul.inputs[0]);vec=mul.outputs[0]
        link(vec,tex.inputs[0]);return tex.outputs[0]
    stain=noise(.026,500);grain=noise(1.55,-250,(.07,1,1) if metal>.7 else (1,1,1))
    scratches=noise(.9,-650,(.021,1,1))
    def ramp(value,x,y,a,b,c,d):
        n=node('ValToRGB',x,y);link(value,n.inputs[0])
        for e,t,colr in zip(n.color_ramp.elements,(a,b),(c,d)):e.position=t;e.color=(*colr,1)
        return n.outputs[0]
    c=ramp(stain,-920,560,.2,.78,[v*.69 for v in rgb],[v*1.09 for v in rgb])
    if name in ('Alumina','Pearl','Rescue','Petrol','Basalt','Frost','Soot'):
        ao=node('AmbientOcclusion',-880,300);ao.inputs['Distance'].default_value=12;ao.samples=3
        mix=node('MixRGB',-550,500);mix.blend_type='MULTIPLY';mix.inputs[0].default_value=.55
        link(c,mix.inputs[1]);link(ao.outputs[0],mix.inputs[2])
        wear=ramp(pos.outputs['Pointiness'],-770,10,.54,.67,(0,)*3,(.53,)*3)
        edges=node('MixRGB',-300,400);link(wear,edges.inputs[0]);link(mix.outputs[0],edges.inputs[1])
        edges.inputs[2].default_value=(.41,.46,.48,1);c=edges.outputs[0]
    link(c,bs.inputs['Base Color'])
    link(ramp(grain,-620,-265,.21,.79,(rough-.06,)*3,(rough+.06,)*3),bs.inputs['Roughness'])
    bump=node('Bump',-280,-490);bump.inputs['Strength'].default_value=.18
    bump.inputs['Distance'].default_value=.05 if name!='Foil' else 1.4
    link(ramp(scratches,-760,-670,.62,.77,(0,)*3,(1,)*3) if name!='Foil' else grain,bump.inputs['Height']);link(bump.outputs[0],bs.inputs['Normal'])
finish('Alumina',(.72,.735,.71),.23,.43)
finish('Pearl',(.53,.59,.62),.32,.45)
finish('Frost',(.84,.825,.74),.21,.43)
finish('Basalt',(.07,.107,.14),.84,.36)
finish('Soot',(.036,.046,.058),.81,.36)
finish('Titanium',(.24,.30,.34),.88,.35)
finish('Inox',(.55,.61,.65),.91,.28)
finish('Foil',(.76,.375,.092),.78,.38)
finish('Bronze',(.49,.215,.09),.87,.34)
finish('Petrol',(.008,.168,.212),.46,.39)
finish('Rescue',(.99,.148,.014),.28,.38)
finish('Rubber',(.014,.021,.029),.05,.63)
finish('Cerakote',(.009,.021,.032),.32,.42)
finish('Chalk',(.92,.94,.93))
finish('Lens',(.009,.078,.106),.67,.14)
finish('Polarised',(.018,.128,.167),.57,.115)
finish('Ice',(.11,.83,1),power=5)
finish('Arc',(.039,.38,1),power=3.8)
finish('Amber',(1,.225,.026),power=5)
finish('Lamp',(.77,.93,1),power=8)
finish('Port',(1,.015,.012),power=5)
finish('Stbd',(.018,1,.45),power=4)
finish('Deck',(.055,.072,.10),.45,.33)
