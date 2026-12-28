from PIL import Image,ImageDraw,ImageFont
import numpy as np
from scipy.ndimage import gaussian_filter
from pathlib import Path
out=Path(__file__).resolve().parent/'Textures'
rng=np.random.default_rng(175)
y,x=np.indices((512,512),dtype='f')
imgs=[Image.new('RGB',(2048,2048)) for _ in range(4)]
def im(a):return Image.fromarray(np.clip(a,0,255).astype('uint8'))
def text(d,x,y,s,size,c):
 d.text((x,y),s,fill=c,anchor='mm',font=ImageFont.truetype('C:/Windows/Fonts/bahnschrift.ttf',size))
for k in range(16):
 g=rng.normal(0,1,x.shape)
 n=gaussian_filter(g,9)*32
 edge=np.minimum.reduce([x,y,511-x,511-y])
 seam=np.exp(-abs(edge-20)/3)
 wear=np.clip((g+n*.7-1.3)*.66,0,1)*np.exp(-edge/34)
 dust=np.clip((.67+.22*n+.13*g)*(y/512)**3,0,1) if k in (6,8,9) else 0*x
 col=[(238,238,237),(237,240,244),(236,230,219),(99,109,115),(32,37,43),(231,234,235),(44,41,40),(63,70,74),(226,222,216),(51,53,54),(62,68,70),(162,167,168),(36,49,57),(15,29,37),(235,228,213),(43,49,53)][k]
 rough=[123,205,145,93,184,119,210,182,151,208,178,77,134,66,139,120][k]
 metal=[30,0,28,223,0,45,0,8,21,0,20,235,50,118,20,174][k]
 h=g*.29+n*.18
 fabric=k in (1,7,9,10)
 if fabric:
  rip=((x%43<3)|(y%43<3)).astype('f')
  warp=np.sin(x*1.4)*np.cos(y*1.4)+np.sin((x-y)*1.1)
  crease=np.sin(y*.056+np.sin(x*.014)*1.8+n*.14)
  h+=rip*1.63+warp*.66+crease*4.8-3*seam
  if k==9:h+=np.clip(5-np.hypot(x%15-7,y%15-7),0,1)*2
 if k==15:h+=np.clip(4-abs(y%31-15),0,1)*5
 dy,dx=np.gradient(h)
 z=127/np.sqrt(1+dx**2*.048+dy**2*.048)
 normal=im(np.dstack((128-z*dx*.22,128+z*dy*.22,128+z)))
 a=np.array(col)+(g*(4 if fabric else 2)+n*2+h*(1.7 if fabric else 1)-seam*14+wear*43)[...,None]
 a+=(np.array([149,87,57])-a)*dust[...,None]*.31
 base=im(a); d=ImageDraw.Draw(base)
 mask=Image.new('RGB',base.size,((255,0,0) if k in (0,5,8) else (0,255,0) if k==1 else (0,0,255) if k in (2,14) else (0,0,0)))
 if k in (5,12,13,14):
  ink=(33,40,42) if k in (5,14) else (224,226,219)
  d.rounded_rectangle((28,34,484,478),44,outline=ink,width=6)
  if k==12:
   d.ellipse((169,80,343,254),outline=ink,width=12)
   d.line((100,234,412,98),(214,132,63),16)
   text(d,256,356,'U E C',98,ink)
  elif k==13:
   text(d,250,150,'O2   98',99,(120,213,218))
   for i in range(12):d.rectangle((79+30*i,267,94+30*i,365),(108,204,193) if i<10 else (77,93,95))
  else:
   text(d,256,192,'EVA',113,ink);text(d,256,342,'07',134,ink)
 orm=im(np.dstack((249-31*seam-16*dust, np.clip(rough+g*4+n*4+wear*22,184 if k==1 else 0,224 if k==1 else 255),0*x+metal)))
 for img,tile in zip(imgs,[base,normal,orm,mask]):img.paste(tile,(k%4*512,k//4*512))
for img,n in zip(imgs,['BaseColor','Normal','ORM','ColorMask_RGB']):img.save(out/('T_JTS_Suit_'+n+'.png'),compress_level=3)
