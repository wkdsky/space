from eco import *
import build as previous

def glass():
    mat=mats['glass'];nt=mat.node_tree;nt.nodes.clear()
    def node(k,x,y):
        n=nt.nodes.new('ShaderNode'+k);n.location=(x,y);return n
    link=nt.links.new
    # Thin-wall dielectric. No transmission ray is bent and no coat is stacked.
    f=node('Fresnel',-670,225);f.inputs['IOR'].default_value=1.045
    m=node('MapRange',-440,225)
    m.inputs[3].default_value=.034;m.inputs[4].default_value=.415
    link(f.outputs[0],m.inputs[0])
    t=node('BsdfTransparent',-390,-60);t.inputs[0].default_value=(.936,.983,.997,1)
    g=node('BsdfAnisotropic',-390,-225);g.inputs[0].default_value=(.55,.82,1.,1);g.inputs['Roughness'].default_value=.083
    mix=node('MixShader',-90,70)
    for i,n in enumerate([m,t,g]):link(n.outputs[0],mix.inputs[i])
    link(mix.outputs[0],node('OutputMaterial',150,40).inputs[0])

def sky(s):
    # Distant wind-cut mesas in the world shader, never in the survey mesh.
    nt=s.world.node_tree
    def n(k):
        obj=nt.nodes.new('ShaderNode'+k);return obj
    link=nt.links.new
    def calc(op,a,b):
        v=n('Math');v.operation=op;link(a,v.inputs[0])
        if isinstance(b,float):v.inputs[1].default_value=b
        else:link(b,v.inputs[1])
        return v.outputs[0]
    ray=n('TexCoord').outputs['Normal']
    sep=n('SeparateXYZ');link(ray,sep.inputs[0])
    flat=n('CombineXYZ')
    for i in (0,1):link(sep.outputs[i],flat.inputs[i])
    def noise(freq):
        a=n('TexNoise');a.inputs['Scale'].default_value=freq
        a.inputs['Detail'].default_value=4.3
        link(flat.outputs[0],a.inputs['Vector'])
        return a.outputs[0]
    alt=calc('SUBTRACT',sep.outputs[2],0.0)
    alt.node.name='Horizon angle'
    band=n('ValToRGB');link(calc('ADD',calc('MULTIPLY',alt,1.9),.62),band.inputs[0])
    cr=band.color_ramp
    cr.elements[0].color=(.465,.55,.68,1);cr.elements[1].color=(1.8,1.04,.55,1)
    cr.elements.new(.66).color=(2.53,1.86,1.19,1)
    color=band.outputs[0]
    for f,h,a,c in [(5.6,.148,.128,(1.51,.904,.54,1)),(10.3,.177,.11,(1.16,.645,.393,1)),(17.4,.207,.094,(.88,.46,.29,1))]:
        delta=calc('SUBTRACT',calc('ADD',alt,calc('MULTIPLY',noise(f),a)),h)
        mask=n('MapRange');link(delta,mask.inputs[0]);mask.inputs[2].default_value=.006
        mix=n('MixRGB');link(mask.outputs[0],mix.inputs[0]);link(color,mix.inputs[1]);mix.inputs[2].default_value=c
        color=mix.outputs[0]
    bg=nt.nodes.get('Background');old=bg.inputs[0].links[0].from_socket
    mix=n('MixRGB');link(n('LightPath').outputs['Is Camera Ray'],mix.inputs[0]);link(old,mix.inputs[1]);link(color,mix.inputs[2])
    link(mix.outputs[0],bg.inputs[0])
    for i,o in enumerate(nt.nodes):o.location=(-2400+(i%9)*280,-(i//9)*460)
    # Distance veil visible only in render. Expose the onset as a per-camera setting.
    nt=mats['mars'].node_tree
    target=nt.nodes.get('Material Output').inputs[0]
    fade=n('MapRange');fade.name='Exterior haze';fade.inputs[1].default_value=94;fade.inputs[2].default_value=210
    fade.inputs[4].default_value=.76
    link(n('CameraData').outputs['View Distance'],fade.inputs[0])
    sh=n('MixShader');link(fade.outputs[0],sh.inputs[0]);link(target.links[0].from_socket,sh.inputs[1])
    glow=n('Emission');glow.inputs[0].default_value=(.68,.321,.166,1);link(glow.outputs[0],sh.inputs[2]);link(sh.outputs[0],target)

def lighting():
    previous.lighting()
    s=bpy.context.scene
    def light(name,pos,energy,radius,color,area=False):
        l=bpy.data.lights.new(name,'AREA' if area else 'POINT')
        l.energy=energy;l.color=color
        if area:l.shape='DISK';l.size=radius
        else:l.shadow_soft_size=radius
        ob=bpy.data.objects.new(name,l);ob.location=pos
        group('Sol 47 | photography').objects.link(ob)
    for j,depth in enumerate([.95,3.7,7,10.2]):
        for i in range(8):
            a=i*pi/4+pi/8
            light('Well bounce',(3.58*cos(a),3.58*sin(a),-depth),59*.68**j,.57,(.48,.74,1) if i%3 else (1,.59,.275))
    for x,y,z,p,w in [(-26,1,9,940,7),(-26,-10,9,700,7),(22.5,9.3,7.52,440,3.8),(27,0,7.68,750,5),(35,0,7.68,680,5),(40,0,7.6,500,4)]:
        light('Liner bounce',(x,y,z-(2.03 if x<0 else 1.52)),p*.72,w,(.81,.91,1),True)
    sky(s)
    s.cycles.transparent_max_bounces=32
    s.world.node_tree.nodes['Horizon angle'].inputs[1].default_value=.29
    cam=s.camera;cam.location=(34,-148,104)
    cam.rotation_euler=(Vector((-20,-10,0))-cam.location).to_track_quat('-Z','Y').to_euler()
    cam.data.lens=37.6
    s.render.resolution_x=2700;s.render.resolution_y=1392
