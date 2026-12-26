'''Pod-specific prints for the R3.1 retrofit.'''
import math
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from habtex3 import txt

def paint():
    from paint3 import bake,field
    blue='#084b9a'
    ice='#a6f3ff'
    im=Image.new('RGB',(1024,1024),blue)
    d=ImageDraw.Draw(im)
    for y in (40,980):
        d.line((0,y,1024,y),ice,12)
    d.rounded_rectangle((315,108,709,241),33,ice)
    txt(d,512,177,'A7 / 03',78,'#053e74')
    txt(d,512,397,'WATER',263,'white',f='arialbd.ttf')
    txt(d,512,617,'POTABLE',154,ice)
    d.line((125,731,899,731),ice,5)
    txt(d,512,841,'2.0 L',117,'white')
    bake('PodWater',im,rough=.34,metal=.06,strength=1.15)
    # A narrow strip of damaged enamel starts at the lock-side return.
    # Short secondary abrasions cluster around a few longer pry marks.
    n=1024
    noise=field(n,316)
    rng=np.random.default_rng(42)
    y,x=np.indices((n,n),dtype='f')
    fine=noise(n)
    grit=noise(378)+fine*.67
    r=np.hypot(x+noise(32)*4,(y-458+noise(22)*6)*.55)
    hollow=np.exp(-(r/162)**2)
    lip=np.exp(-((r-169)/35)**2)
    im=Image.new('L',(n,n))
    d=ImageDraw.Draw(im)
    for angle in [-1.22,-1.11,-.82,-.4,-.18,.27,.63,.96,1.16]:
        reach=rng.uniform(230,452)
        delta=rng.uniform(-20,15)
        for i in range(9):
            a=angle+rng.normal(0,.026)
            z=458+delta+rng.normal(0,6)
            length=reach*rng.uniform(.26,1.05)
            weight=rng.uniform(66,240)
            last=(0,z)
            for t in np.linspace(.04,1,25):
                u=t*length
                v=(u*math.cos(a),z+u*math.sin(a)+rng.normal(0,1.6))
                if rng.random()>.17:
                    d.line((last,v),fill=int(weight*(1-t*.5)),width=max(1,int((1-t)*rng.uniform(1,10))))
                last=v
    gouge=np.array(im.filter(ImageFilter.GaussianBlur(.9)),dtype='f')/255
    worn=np.clip((.74+noise(63)*.53+grit*.25)*hollow-.17,0,1)
    rgba=np.empty((n,n,4),dtype='f')
    rgba[:,:,:3]=[62,66,69]+(fine*9+grit*8+worn*78+gouge*71)[:,:,None]
    rgba[:,:,3]=255*np.clip(worn+lip*.14+gouge*1.97+hollow*.15,0,.94)
    rgba[:,:,3]*=np.clip(x/6,0,1)
    bake('POD03_Damage',rgba,rough=134+grit*6-worn*45,metal=128+worn*120+gouge*110,
         height=126-hollow*91+lip*40-gouge*64-worn*24+grit*.8,strength=5.5)
