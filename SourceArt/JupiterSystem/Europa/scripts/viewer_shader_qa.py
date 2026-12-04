"""Run viewer ES 3 shaders/geometry/uniforms in a real, offscreen EGL context."""
import sys,json,ctypes as C,os
from pathlib import Path
import numpy as np
from PIL import Image
root=Path(__file__).resolve().parent;sys.path.insert(0,str(root))
from glb_io import read_glb
import re,subprocess,hashlib
out=Path(sys.argv[1]).resolve();work=Path(sys.argv[2]).resolve()
page=(out/'Europa_viewer.html').read_text()
rig=json.loads(re.search(r'<script type="application/json" id="rig">(.*?)</script>',page,re.S)[1])
w,h=720,377
transform=page[page.index('const add='):page.index('const groups=')]
body="""
const result={};
for(const c of rig.cameras) {
 current=c;eye=yup(c.eye_m);target=yup(c.target_m);up=unit(yup(c.up));sun=unit(yup(c.sun_from));scale=c.ortho_width_m;fov=c.horizontal_fov_deg*Math.PI/180;
 result[c.id]={vp:Array.from(matrix(720,377)),light:sun};
}
process.stdout.write(JSON.stringify(result));
"""
js="let current,eye,target,up,sun,scale,fov;const rig="+json.dumps(rig)+";"+transform+body
q={'shaders':re.findall(r'const (?:vertex|fragment)=`(.*?)`;',page,re.S),'frames':json.loads(subprocess.check_output(['node','-e',js])),'width':w,'height':h}
assert len(q['shaders'])==2
E=C.CDLL('libEGL.so.1');G=C.CDLL('libGLESv2.so.2')
P=C.c_void_p; I=C.c_int;U=C.c_uint; F=C.c_float; B=C.c_char_p
def f(lib,ns,ret,*args):
 g=getattr(lib,ns);g.restype=ret;g.argtypes=args;return g
def ints(*v):return (I*len(v))(*v)
def buf(v):return np.ascontiguousarray(v)
getp=f(E,'eglGetProcAddress',P,B)
disp=C.CFUNCTYPE(P,U,P,C.POINTER(I))(getp(b'eglGetPlatformDisplayEXT'))(0x31dd,None,None)
assert f(E,'eglInitialize',U,P,P,P)(disp,None,None)
cfg=P();cnt=I()
assert f(E,'eglChooseConfig',U,P,P,P,I,P)(disp,ints(0x3033,1,0x3040,0x40,0x3024,8,0x3023,8,0x3022,8,0x3025,16,0x3038),C.byref(cfg),1,C.byref(cnt))
assert cnt.value and f(E,'eglBindAPI',U,U)(0x30a0)
ctx=f(E,'eglCreateContext',P,P,P,P,P)(disp,cfg,None,ints(0x3098,3,0x3038))
w,h=q['width'],q['height'];surf=f(E,'eglCreatePbufferSurface',P,P,P,P)(disp,cfg,ints(0x3057,w,0x3056,h,0x3038))
assert f(E,'eglMakeCurrent',U,P,P,P,P)(disp,surf,surf,ctx)
g=lambda name,ret,*args:f(G,'gl'+name,ret,*args)
pr=g('CreateProgram',U)()
for t,src in zip([0x8B31,0x8B30],q['shaders']):
 s=g('CreateShader',U,U)(t);ss=B(src.encode());g('ShaderSource',None,U,I,P,P)(s,1,C.byref(ss),None);g('CompileShader',None,U)(s);ok=I();g('GetShaderiv',None,U,U,P)(s,0x8B81,C.byref(ok));assert ok.value;g('AttachShader',None,U,U)(pr,s)
g('LinkProgram',None,U)(pr);g('UseProgram',None,U)(pr)
p,ix,n,uv,doc=read_glb(out/'SM_Europa.glb')
def yup(p):return np.column_stack([p[:,0],p[:,2],-p[:,1]])
def buffer(target,a):
 b=U();g('GenBuffers',None,I,P)(1,C.byref(b));g('BindBuffer',None,U,U)(target,b.value);g('BufferData',None,U,C.c_ssize_t,P,U)(target,a.nbytes,a.ctypes.data,0x88e4)
for nm,v in [('position',yup(p)),('normal',yup(n)),('uv',uv)]:
 a=buf(v.astype('f4'));buffer(0x8892,a);i=g('GetAttribLocation',I,U,B)(pr,nm.encode());g('EnableVertexAttribArray',None,U)(i);g('VertexAttribPointer',None,U,I,U,U,I,P)(i,a.shape[1],0x1406,0,0,None)
buffer(0x8893,buf(ix.astype('u4')))
tex=U();g('GenTextures',None,I,P)(1,C.byref(tex));g('BindTexture',None,U,U)(0xde1,tex.value)
im=np.array(Image.open(out/'T_Europa_BaseColor.png').convert('RGB'))
g('TexImage2D',None,U,I,I,I,I,I,U,U,P)(0xde1,0,0x1907,im.shape[1],im.shape[0],0,0x1907,0x1401,im.ctypes.data)
g('GenerateMipmap',None,U)(0xde1);g('TexParameteri',None,U,U,I)(0xde1,0x2801,0x2703)
for en in [0xB71,0xB44]:g('Enable',None,U)(en)
g('Viewport',None,I,I,I,I)(0,0,w,h);loc=lambda key:g('GetUniformLocation',I,U,B)(pr,key.encode())
outcomes={}
for k in ['front','walk_lineae','walk_chaos','walk_new_chaosB']:
 v=q['frames'][k];vp=buf(np.array(v['vp'],'f4'));light=buf(np.array(v['light'],'f4'))
 g('UniformMatrix4fv',None,I,I,U,P)(loc('vp'),1,0,vp.ctypes.data);g('Uniform3fv',None,I,I,P)(loc('light'),1,light.ctypes.data)
 g('ClearColor',None,F,F,F,F)(.072,.112,.148,1.);g('Clear',None,U)(0x4100);g('DrawElements',None,U,I,U,P)(4,ix.size,0x1405,None)
 rgb=np.zeros((h,w,4),dtype='u1');g('ReadPixels',None,I,I,I,I,U,U,P)(0,0,w,h,0x1908,0x1401,rgb.ctypes.data)
 assert g('GetError',U)()==0 and rgb[:,:,:3].std()>18 and np.percentile(rgb[:,:,0],90)>110
 img=Image.fromarray(rgb[::-1,:,:3])
 img.save(work/('gles_'+k+'.png'))
 outcomes[k]={'rendered':True,'pixels_sha256':hashlib.sha256(rgb.tobytes()).hexdigest(),'min_rgb':int(rgb[:,:,:3].min()),'max_rgb':int(rgb[:,:,:3].max())}
vendor=g('GetString',B,U)(0x1F01).decode()
(work/'gles_result.json').write_text(json.dumps(dict(source_glb_sha256=rig['sha256'],runtime=vendor,shader_source='Verbatim embedded vertex/fragment code from final HTML',matrix='Verbatim viewer transform evaluated for each preset',backend='EGL surfaceless OpenGL ES 3, independent test outside browser WebGL API',width=q['width'],height=q['height'],camera_results=outcomes),indent=2))
print('Real EGL/OpenGL ES 3 shader raster validation passed',vendor)
