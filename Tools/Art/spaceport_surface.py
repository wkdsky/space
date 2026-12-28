"""Channel-pack a seamless 4 m panel tile. R paint, G roughness, B stone grain."""
import numpy as np
from pathlib import Path
from PIL import Image, ImageDraw
import random
rng=random.Random(352)
size=512
def layer(n,m=None):
    m=m or n
    a=Image.frombytes('L',(n,m),rng.randbytes(n*m))
    grid=Image.new('L',(n*3,m*3))
    for x in range(3):
        for y in range(3):grid.paste(a,(x*n,y*m))
    return np.asarray(grid.resize((size,size),Image.Resampling.BICUBIC,box=(n,m,n*2,m*2)),float)/255-.5
grain=layer(512)
dirt=layer(4)*.65+layer(12)*.41+layer(43)*.27+layer(135)*.19+grain*.18
brushed=layer(16,512)*.34+grain*.6
paint=Image.new('L',(size,size),0)
d=ImageDraw.Draw(paint)
for i in range(2):
    for j in range(2):
        x,y=i*256,j*256
        d.rounded_rectangle((x+1,y+1,x+255,y+255),radius=6,fill=rng.randint(213,226),outline=132,width=1)
        d.line((x+6,y+3,x+248,y+3),fill=254)
        for a in [x+12,x+244]:
            for b in [y+12,y+244]:
                d.ellipse((a-3,b-3,a+3,b+3),fill=104)
                d.ellipse((a-2,b-2,a+2,b+2),fill=183)
                d.line((a-2,b,a+2,b),fill=75)
        d.rectangle((x+100,y+247,x+155,y+251),fill=121)
        for k in range(7):d.line((x+105+7*k,y+248,x+107+7*k,y+250),fill=238)
for _ in range(530):
    x,y=rng.randrange(size),rng.randrange(size)
    d.line((x,y,x+rng.randrange(2,13),y+rng.randrange(-6,6)),fill=rng.randrange(174,254))
p=np.asarray(paint,float)
r=p+18*dirt+24*brushed
g=128+72*dirt+50*brushed+(216-p)*.5
b=143+dirt*129+grain*42
out=Path(__file__).resolve().parents[2]/'SourceArt/FrontEnd/Spaceport/T_Port_Surface.png'
Image.fromarray(np.stack([r,g,b],axis=-1).clip(0,255).astype('uint8')).save(out,optimize=True)
