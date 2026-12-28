import os
os.environ['OPENBLAS_NUM_THREADS']='1'
from PIL import Image,ImageDraw,ImageFont
import numpy as np
from scipy.ndimage import gaussian_filter
from pathlib import Path
out=Path(__file__).resolve().parent/'Textures'
rng=np.random.default_rng(175)
y,x=np.indices((512,512),dtype='f')
imgs=[Image.new('RGB',(2048,2048)) for _ in range(4)]
imgs[3]=Image.new('RGBA',(2048,2048))
def im(a):return Image.fromarray(np.clip(a,0,255).astype('uint8'))
def text(d,x,y,s,size,c):
 d.text((x,y),s,fill=c,anchor='mm',font=ImageFont.truetype('C:/Windows/Fonts/bahnschrift.ttf',size))
for k in range(16):
 g=rng.normal(0,1,x.shape)
 n=gaussian_filter(g,9)*32
 edge=np.minimum.reduce([x,y,511-x,511-y])
 seam=np.exp(-abs(edge-20)/3)
 wear=0*np.clip((g+n*.7-1.3)*.66,0,1)*np.exp(-edge/34)
 dust=np.clip((.67+.22*n+.13*g)*(y/512)**3,0,1) if False else 0*x
 col=[(246,246,246),(32,34,39),(169,78,40),(83,88,92),(26,27,30),(245,245,245),(42,41,42),(52,52,53),(239,240,241),(45,47,50),(38,39,44),(152,153,152),(246,247,248),(176,118,44),(74,195,104),(35,39,42)][k]
 rough=[123,205,145,93,184,119,210,182,151,208,178,77,134,164,139,120][k]
 metal=[30,0,28,223,0,45,0,8,21,0,20,235,50,118,20,174][k]
 h=g*.29+n*.18
 fabric=k in (1,7,9,10,12)
 if k==8:h+=.19*np.sin(.76*(x+y))*np.cos(.84*(x-y))
 if fabric:
  rip=((x%43<3)|(y%43<3)).astype('f')
  warp=np.sin(x*1.4)*np.cos(y*1.4)+np.sin((x-y)*1.1)
  crease=np.sin(y*.056+np.sin(x*.014)*1.8+n*.14)
  h+=rip*.63+warp*.27+crease*.63-3*seam
  if k==9:
   # Non-periodic, low relief trouser ripstop. Avoid regular dimples at grazing angles.
   h=.19*g+.18*n+.12*rip+.12*crease
 if k==15:h+=np.clip(4-abs(y%31-15),0,1)*5
 dy,dx=np.gradient(h)
 if k==9:dx*=.23;dy*=.23
 z=127/np.sqrt(1+dx**2*.048+dy**2*.048)
 normal=im(np.dstack((128-z*dx*.22,128+z*dy*.22,128+z)))
 a=np.array(col)+(g*(4 if fabric else 2)+n*2+h*(0.54 if fabric else 1)-seam*14+wear*43)[...,None]
 a+=(np.array([149,87,57])-a)*dust[...,None]*.31
 base=im(a); d=ImageDraw.Draw(base)
 mask=Image.new('RGBA',base.size,tuple(255 if k==zone else 0 for zone in (0,5,8,12)))
 orm=im(np.dstack((249-31*seam-16*dust, np.clip(rough+g*4+n*4+wear*22,184 if k==1 else 0,224 if k==1 else 255),0*x+metal)))
 for img,tile in zip(imgs,[base,normal,orm,mask]):img.paste(tile,(k%4*512,k//4*512))
for img,n in zip(imgs,['BaseColor','Normal','ORM','ColorMask_RGB']):img.save(out/('T_JTS_Suit_'+n+'.png'),compress_level=3)
# Vector art printed on the two keyed magnetic pads. One cell per enum value.
atlas=Image.new('RGBA',(2048,1024))
for i in range(8):
 card=Image.new('RGBA',(512,512));d=ImageDraw.Draw(card)
 dark='#22272c';gold='#e5b74a';silver='#d8d7cd';steel='#737980';white='#fbf4d8'
 def poly(points,c):d.polygon(points,c,outline=dark,width=7)
 def disc(x,y,r,c):d.ellipse((x-r,y-r,x+r,y+r),c,dark,7)
 if i==0:
  d.rounded_rectangle((58,58,454,454),54,'#393b3e',dark,13)
  for x in [100,412]:
   for y in [100,412]:disc(x,y,11,steel)
 if i==1:
  poly([(114,73),(399,73),(414,333),(341,430),(146,423),(88,314)],steel)
  for x,y in [(140,128),(360,356)]:disc(x,y,13,dark)
  for j in range(6):d.line((114+13*j,240,340+10*j,331),silver,3)
  poly([(12,293),(436,72),(489,189),(70,409)],gold)
  paper=np.array(card)
  grain=rng.normal(0,7,(512,512))+gaussian_filter(rng.normal(0,1,(512,512)),(1,9))*31
  strip=(paper[:,:,0]==229)&(paper[:,:,1]==183)
  for chan in range(3):
   paper[:,:,chan][strip]=np.clip(paper[:,:,chan][strip]+grain[strip],0,255)
  paper[:,:,3][strip]=np.clip(231+grain[strip],180,255)
  card=Image.fromarray(paper)
 if i==2:
  d.rounded_rectangle((36,36,476,476),46,silver,dark,10)
  d.ellipse((151,77,357,283),outline=dark,width=14)
  d.arc((71,132,431,246),170,373,fill=dark,width=12)
  d.arc((71,132,431,246),0,183,fill=dark,width=12)
  disc(323,231,20,dark);text(d,256,370,'UEC',134,dark)
 if i==3:
  poly([(96,363),(131,202),(179,141),(192,69),(253,38),(381,88),(320,122),(336,199),(412,370),(321,299),(289,438),(205,438),(166,302)],steel)
  poly([(189,189),(257,155),(314,210),(300,339),(249,403),(181,335)],white)
  poly([(189,189),(257,155),(249,403),(181,335)],silver);disc(265,85,13,dark)
  for x in (204,294):poly([(x,413),(x+42,452),(x-40,452)],gold)
 if i==4:
  d.rounded_rectangle((36,37,476,479),68,'#edc598',white,17)
  poly([(66,380),(151,321),(282,367),(367,320),(445,351),(436,435),(71,435)],'#c26942')
  for w,c in [(67,dark),(51,'#778449'),(9,'#d1ce7e')]:
   d.line([(253,438),(253,116)],c,w);d.ellipse((253-w/2,116-w/2,253+w/2,116+w/2),c)
   for x,y in [(154,193),(355,149)]:d.line([(x,y),(x,y+74),((x+253)//2,y+110),(253,y+110)],c,w,joint='curve')
  poly([(376,470),(465,385),(388,392)],white)
 if i==5:
  disc(256,256,217,gold);d.arc((65,65,447,447),216,309,white,11)
  for x in [183,329]:d.ellipse((x-23,169,x+23,244),dark)
  d.rounded_rectangle((161,319,351,339),9,dark)
 if i==6:
  for flip in (1,-1):
   def wr(pts):poly([(256+flip*(x-256),y) for x,y in pts],silver)
   wr([(52,104),(104,153),(152,105),(105,50),(174,56),(216,100),(215,163),(349,298),(406,294),(455,342),(461,408),(409,355),(357,404),(410,461),(344,453),(297,406),(301,348),(165,215),(101,216),(54,174)])
   d.line((256-flip*67,189,256+flip*67,323),steel,13)
 if i==7:
  d.rounded_rectangle((40,40,472,472),47,steel,dark,12)
  poly([(155,55),(357,55),(456,154),(456,357),(357,456),(155,456),(54,357),(54,155)],white)
  text(d,253,244,'07',244,'#404851');d.rectangle((180,400,332,414),steel)
 card.resize((128,128),Image.Resampling.LANCZOS).save(out/('T_JTS_Pin_'+str(i)+'.png'))
 atlas.paste(card,(512*(i%4),512*(i//4)))
atlas.save(out/'T_JTS_Patches.png')
