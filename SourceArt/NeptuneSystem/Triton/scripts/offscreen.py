"""Small offscreen OpenGL ES 3 renderer using Mesa EGL; no Python GL binding required."""
import ctypes as ct
from ctypes.util import find_library
import os
from pathlib import Path
import numpy as np

os.environ.setdefault("EGL_PLATFORM","surfaceless")
egl=ct.CDLL(find_library("EGL"))
gles=ct.CDLL(find_library("GLESv2"))
P,I,U,F,B=ct.c_void_p,ct.c_int,ct.c_uint,ct.c_float,ct.c_ubyte

def bind(lib,name,restype,*types):
    fn=getattr(lib,name)
    fn.restype=restype
    fn.argtypes=types
    return fn

def arr(typ,*args): return (typ*len(args))(*args)
def address(data): return data.ctypes.data_as(P)

class Renderer:
    def __init__(self,xyz,norm,uv,indices,image,roughness,w=2048,h=1536):
        self.w,self.h=w,h
        eg=lambda name,rest,*args:bind(egl,'egl'+name,rest,*args)
        display=eg('GetDisplay',P,P)(None)
        ver1=I();ver2=I()
        assert eg('Initialize',U,P,P,P)(display,ct.byref(ver1),ct.byref(ver2)),"eglInitialize"
        assert eg('BindAPI',U,U)(0x30a0)
        attrs=arr(I,0x3033,1,0x3040,0x40,0x3024,8,0x3023,8,0x3022,8,0x3021,8,0x3025,24,0x3038)
        config=P(); n=I()
        assert eg('ChooseConfig',U,P,P,P,I,P)(display,attrs,ct.byref(config),1,ct.byref(n)) and n.value
        self.surface=eg('CreatePbufferSurface',P,P,P,P)(display,config,arr(I,0x3057,w,0x3056,h,0x3038))
        self.context=eg('CreateContext',P,P,P,P,P)(display,config,None,arr(I,0x3098,3,0x3038))
        assert self.surface and self.context
        assert eg('MakeCurrent',U,P,P,P,P)(display,self.surface,self.surface,self.context)
        signatures={
         'CreateShader':(U,U),'ShaderSource':(None,U,I,P,P),'CompileShader':(None,U),'GetShaderiv':(None,U,U,P),'GetShaderInfoLog':(None,U,I,P,P),
         'CreateProgram':(U,),'AttachShader':(None,U,U),'LinkProgram':(None,U),'GetProgramiv':(None,U,U,P),'GetProgramInfoLog':(None,U,I,P,P),
         'GetUniformLocation':(I,U,ct.c_char_p),'UseProgram':(None,U),'Uniform1i':(None,I,I),'Uniform1f':(None,I,F),
         'Uniform3fv':(None,I,I,P),'UniformMatrix4fv':(None,I,I,B,P),
         'GenVertexArrays':(None,I,P),'BindVertexArray':(None,U),'GenBuffers':(None,I,P),'BindBuffer':(None,U,U),
         'BufferData':(None,U,ct.c_ssize_t,P,U),'EnableVertexAttribArray':(None,U),'VertexAttribPointer':(None,U,I,U,B,I,P),
         'GenTextures':(None,I,P),'ActiveTexture':(None,U),'BindTexture':(None,U,U),'TexParameteri':(None,U,U,I),'TexParameterf':(None,U,U,F),'TexImage2D':(None,U,I,I,I,I,I,U,U,P),'GenerateMipmap':(None,U),
         'GenFramebuffers':(None,I,P),'BindFramebuffer':(None,U,U),'FramebufferTexture2D':(None,U,U,U,U,I),'CheckFramebufferStatus':(U,U),
         'DrawBuffers':(None,I,P),'ReadBuffer':(None,U),'Enable':(None,U),'Disable':(None,U),'ClearColor':(None,F,F,F,F),'Clear':(None,U),
         'Viewport':(None,I,I,I,I),'DrawElements':(None,U,I,U,P),'Finish':(None,),'ReadPixels':(None,I,I,I,I,U,U,P),'GetString':(ct.c_char_p,U),'GetError':(U,),
        }
        for name,signature in signatures.items(): setattr(self,name,bind(gles,'gl'+name,*signature))
        self.device=self.GetString(0x1f01).decode()
        root=Path(__file__).resolve().parent
        self.program=self.compile((root/'terrain.vert').read_text(),(root/'terrain.frag').read_text())
        self.shadow=self.compile("""#version 300 es
layout(location=0) in vec3 aPos; uniform mat4 lightVP;
void main(){gl_Position=lightVP*vec4(aPos,1.);}""","""#version 300 es
precision mediump float;void main(){}""")
        self.vao=self.gen('VertexArrays');self.BindVertexArray(self.vao)
        for loc,data in enumerate((xyz,norm,uv)):
            data=np.ascontiguousarray(data,dtype='f4')
            self.BindBuffer(0x8892,self.gen('Buffers'))
            self.BufferData(0x8892,data.nbytes,address(data),0x88e4)
            self.VertexAttribPointer(loc,data.shape[1],0x1406,0,0,None)
            self.EnableVertexAttribArray(loc)
        idx=np.ascontiguousarray(indices,dtype='u4')
        self.count=idx.size
        self.BindBuffer(0x8893,self.gen('Buffers'))
        self.BufferData(0x8893,idx.nbytes,address(idx),0x88e4)
        tx=0x0de1;self.base=self.gen('Textures');self.ActiveTexture(0x84c0);self.BindTexture(tx,self.base)
        rgba=np.ascontiguousarray(image.convert('RGBA'),dtype='u1')
        self.TexImage2D(tx,0,0x8058,rgba.shape[1],rgba.shape[0],0,0x1908,0x1401,address(rgba))
        self.TexParameteri(tx,0x2801,0x2703);self.TexParameteri(tx,0x2800,0x2601)
        self.TexParameteri(tx,0x2802,0x812f);self.TexParameteri(tx,0x2803,0x812f)
        if b'GL_EXT_texture_filter_anisotropic' in (self.GetString(0x1f03) or b''): self.TexParameterf(tx,0x84fe,8)
        self.GenerateMipmap(tx)
        self.depth=self.gen('Textures');self.ActiveTexture(0x84c1);self.BindTexture(tx,self.depth)
        self.shadow_size=2048
        self.TexImage2D(tx,0,0x81a6,self.shadow_size,self.shadow_size,0,0x1902,0x1405,None)
        for p in (0x2800,0x2801):self.TexParameteri(tx,p,0x2600)
        for p in (0x2802,0x2803):self.TexParameteri(tx,p,0x812f)
        self.fb=self.gen('Framebuffers');self.BindFramebuffer(0x8d40,self.fb)
        self.FramebufferTexture2D(0x8d40,0x8d00,tx,self.depth,0)
        self.DrawBuffers(1,arr(U,0));self.ReadBuffer(0)
        assert self.CheckFramebufferStatus(0x8d40)==0x8cd5
        self.BindFramebuffer(0x8d40,0)
        self.UseProgram(self.program)
        self.Uniform1i(self.loc(self.program,'baseMap'),0);self.Uniform1i(self.loc(self.program,'depthMap'),1)
        self.Uniform1f(self.loc(self.program,'roughness'),roughness)
        self.Uniform1f(self.loc(self.program,'flatMode'),0)
        self.Enable(0xb71);self.Enable(0xb44)
        err=self.GetError()
        assert not err, hex(err)

    def loc(self,prog,name):return self.GetUniformLocation(prog,name.encode())
    def gen(self,name):
        obj=U();getattr(self,'Gen'+name)(1,ct.byref(obj));return obj.value
    def compile(self,vs,fs):
        pr=self.CreateProgram()
        for text,typ in ((vs,0x8b31),(fs,0x8b30)):
            sh=self.CreateShader(typ);src=ct.c_char_p(text.encode())
            self.ShaderSource(sh,1,ct.byref(src),None);self.CompileShader(sh);ok=I();self.GetShaderiv(sh,0x8b81,ct.byref(ok))
            if not ok.value:
                msg=ct.create_string_buffer(4096);self.GetShaderInfoLog(sh,4096,None,msg);raise RuntimeError(msg.value)
            self.AttachShader(pr,sh)
        self.LinkProgram(pr);self.GetProgramiv(pr,0x8b82,ct.byref(ok))
        if not ok.value:
            msg=ct.create_string_buffer(4096);self.GetProgramInfoLog(pr,4096,None,msg);raise RuntimeError(msg.value)
        return pr
    def mat(self,program,name,m):
        a=np.ascontiguousarray(np.asarray(m).T,'f4')
        self.UniformMatrix4fv(self.loc(program,name),1,0,address(a))
    def vec(self,program,name,x):
        a=np.ascontiguousarray(x,'f4');self.Uniform3fv(self.loc(program,name),1,address(a))
    def draw(self,w,h,vp,lvp,eye,sun):
        assert w<=self.w and h<=self.h
        self.BindFramebuffer(0x8d40,self.fb);self.Viewport(0,0,self.shadow_size,self.shadow_size)
        self.Clear(0x0100);self.UseProgram(self.shadow);self.mat(self.shadow,'lightVP',lvp)
        self.DrawElements(4,self.count,0x1405,None)
        self.BindFramebuffer(0x8d40,0);self.Viewport(0,0,w,h)
        self.ClearColor(.046,.065,.084,1);self.Clear(0x4000|0x0100)
        self.UseProgram(self.program)
        self.mat(self.program,'VP',vp);self.mat(self.program,'lightVP',lvp)
        self.vec(self.program,'eye',eye);self.vec(self.program,'toSun',sun)
        self.DrawElements(4,self.count,0x1405,None)
        a=np.zeros((h,w,4),'u1');self.ReadPixels(0,0,w,h,0x1908,0x1401,address(a))
        err=self.GetError()
        assert not err,hex(err)
        return a[::-1,:,:3]
