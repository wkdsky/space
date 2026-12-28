"""Bake periodic basalt relief into one 512px mask. RG slope, B cavity and strata."""
from pathlib import Path
import numpy as np
from PIL import Image

N=512
rng=np.random.default_rng(3109)
y,x=np.mgrid[:N,:N]/N

def layer(w,h,u=x,v=y):
    grid=rng.uniform(-1,1,(h,w))
    i,j=(u*w)%w,(v*h)%h
    a,b=np.floor(i).astype(int)%w,np.floor(j).astype(int)%h
    s,t=i%1,j%1
    s,t=s*s*(3-2*s),t*t*(3-2*t)
    return ((1-t)*((1-s)*grid[b,a]+s*grid[b,(a+1)%w])
            +t*((1-s)*grid[(b+1)%h,a]+s*grid[(b+1)%h,(a+1)%w]))

def joints(u,v,w,h):
    offsets=rng.uniform(.08,.92,(h,w,2))
    i,j=u*w,v*h
    a,b=np.floor(i).astype(int),np.floor(j).astype(int)
    near,far=10.,10.
    for p in range(-1,2):
        for q in range(-1,2):
            loc=offsets[(b+q)%h,(a+p)%w]
            d=(a+p+loc[:,:,0]-i)**2+(b+q+loc[:,:,1]-j)**2
            far=np.minimum(far,np.maximum(near,d))
            near=np.minimum(near,d)
    return np.sqrt(far)-np.sqrt(near)

chips=layer(123,164)*.47+layer(219,201)*.32+layer(493,478)*.21
u=x+.015*layer(6,8)+.004*layer(29,31)+chips*.003
v=y+.029*layer(3,4)+.011*layer(11,14)+.003*layer(40,61)+chips*.002
split=joints(u,v,5,8)
cracks=joints(u,v,13,29)
ledge=layer(7,36,u,v)
strata=layer(12,67,u,v)+.37*layer(38,136,u,v)
mass=layer(11,12,u,v)*.42+layer(27,39,u,v)*.19
height=(mass+.26*np.tanh(ledge*3)+.16*strata+.14*chips
        -.66*np.exp(-split*18)-.25*np.exp(-cracks*13))
dx,dy=[np.roll(height,1,i)-np.roll(height,-1,i) for i in (1,0)]
slopes=[.5+.45*np.tanh(a*1.75) for a in (dx,dy)]
cavity=.51+.3*height-.32*np.exp(-split*31)-.14*np.exp(-cracks*24)
data=np.stack([*slopes,cavity],axis=-1)
dest=Path(__file__).resolve().parents[2]/'SourceArt/FrontEnd/Spaceport/T_Port_Basalt.png'
Image.fromarray((255*np.clip(data,0,1)).astype('uint8')).save(dest,optimize=True)