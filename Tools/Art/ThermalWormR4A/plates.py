"""Compose review plates from linear-camera study renders and evaluated vertices."""
from pathlib import Path
from PIL import Image, ImageFont, ImageDraw, ImageFilter, ImageChops
from functools import lru_cache
import numpy as np
import json,sys
D=Path(__file__).parent
O=Path('Saved/MarsEcoBaseRedo/R4A_Worm_Renders')
names=['01_adult_keyframe_sheet','02_adult_before_after_4view','03_juvenile_cute_and_angry','04_juvenile_before_after','','06_topology_and_rig_sheet']
ink='#101c25';fg='#f3f2eb';ice='#8adadd';fire='#ffaf66';muted='#a1b4c0';rule='#38505e'
@lru_cache(None)
def font(size,f):
 return ImageFont.truetype('C:/Windows/Fonts/'+f,size)
def txt(x,y,label,size=32,color=fg,anchor='lm',bold=False):
 f=('msyhbd.ttc' if bold else 'msyh.ttc') if any(ord(c)>255 for c in label) else ('consolab.ttf' if bold else 'consola.ttf')
 draw.text((x,y),label,color,font=font(size,f),anchor=anchor)
def line(x,y,X,Y,color=rule,width=2):
 draw.line((x,y,X,Y),color,width)
def begin(i,h,zh,en):
 global im,draw,num
 num=i;im=Image.new('RGB',(3712,h),ink);draw=ImageDraw.Draw(im)
 txt(56,54,'MARS   /   ECOLOGY',30,ice,bold=True)
 txt(3656,54,'BM    •    R4A',30,ice,'rm',True)
 txt(56,126,zh,54,fg,bold=True)
 txt(116+len(zh)*54,130,en,34,ice,bold=True)
 txt(3656,126,'%02d / 06'%i,46,fire,'rm',True)
 line(56,184,3656,184,width=3)
def end(a,b):
 h=im.height
 line(56,h-89,3656,h-89)
 txt(56,h-46,a,29,muted)
 txt(3656,h-46,b,29,ice,'rm',True)
 im.save(O/(names[num-1]+'.png'),compress_level=4)
@lru_cache(maxsize=8)
def field(w,h):
 y,x=np.ogrid[-1:1:h*1j,-1:1:w*1j]
 v=np.clip(1-.45*(x*x+y*y)-.19*y,0,1)[:,:,None]
 return Image.fromarray(np.uint8([18,29,39]+v*[28,33,38]))
def panel(x,y,w,h,key,scale=1):
 base=field(w,h).copy()
 layer=Image.open(D/(key+'.png')).convert('RGBA')
 # Only uncropped whole-animal renders cast a contact shadow in the layout.
 if key[-1]!='F':
  layer=layer.crop(layer.getbbox())
  ratio=min(w*.93/layer.width,h*.895/layer.height)*scale
  layer=layer.resize((int(layer.width*ratio),int(layer.height*ratio)),Image.Resampling.LANCZOS)
  if key[-1]!='T':
   mask=Image.new('L',(w,h));cx=w*.5;cy=(h+layer.height)*.5-8
   ImageDraw.Draw(mask).ellipse((cx-layer.width*.45,cy-h*.035,cx+layer.width*.45,cy+h*.035),185)
   base.paste((1,7,12),mask=mask.filter(ImageFilter.GaussianBlur(h*.039)))
 else:
  layer=layer.resize((round(h*layer.width/layer.height),h),Image.Resampling.LANCZOS)
 dx=(w-layer.width)//2;dy=(h-layer.height)//2
 base.paste(layer,(dx,dy),layer)
 if key[-2]=='H':
  # Halation from the actual high-intensity red pixels.
  a=np.array(base).astype(np.int16)
  hot=Image.fromarray(np.uint8(np.clip((a[:,:,0]-155)*2-a[:,:,2],0,190)))
  for radius,gain in [(.012,.52),(.051,.57)]:
   glow=Image.new('RGB',base.size)
   glow.paste((255,65,12),mask=hot.filter(ImageFilter.GaussianBlur(h*radius)).point(lambda x:x*gain))
   base=ImageChops.screen(base,glow)
 im.paste(base,(x,y))
def motion():
 begin(1,2270,'熔瓣岩虫  /  成虫合口序列','ADULT     /     UNTAMED TO TAMED')
 for i,(k,p,desc,en,t,h,c) in enumerate([('H','0','张口威吓','DISPLAY','0.00','1.000',fire),('R','35','内喉回卷','RETRACTION','0.42','0.341',fire),('S','70','低伏收颌','SEAL','0.84','0.158',ice),('C','100','冷却驯服','REST','1.20','0.000',ice)]):
  x=56+i*904
  txt(x,288,p+'%',67,c,bold=True);txt(x+196,274,desc,40,bold=True);txt(x+196,324,en,26,muted)
  txt(x+848,291,t+' s',33,c,'rm')
  line(x,370,x+884,370,c,4)
  panel(x,394,888,884,'A'+k+'F')
  panel(x,1294,888,688,'A'+k+'Q')
  txt(x+20,2062,'HeatAlpha',30,muted)
  txt(x+863,2062,h,34,c,'rm')
  line(x+20,2113,x+863,2113,rule,7)
  line(x+20,2113,x+20+843*float(h),2113,c,7)
 end('同一对眼、同一组甲瓣。齿列先向颈鞘内翻，随后吻垫合缝。','CLOSED FRACTION    /    30 FPS    /    1.20 s')
def compare():
 begin(2,3330,'成虫  /  新旧四视图','ADULT     /     FORM COMPARISON')
 for j,lab in enumerate(['正面特写','侧前视角','侧面','背面']):
  x=389+j*820;txt(x+394,248,lab,34,muted,'mm')
 for i,(prefix,ft,lab,color) in enumerate([('oldA','H','原版',fire),('A','H','R4A',fire),('oldA','C','原版',ice),('A','C','R4A',ice)]):
  y=308+i*728
  txt(58,y+236,lab,48,fg,bold=True)
  txt(58,y+320,'攻击态' if ft=='H' else '驯服态',35,color)
  txt(58,y+390,'27 792' if i%2==0 else '18 832',35,muted)
  txt(58,y+433,'TRIANGLES',25,muted)
  for j,tag in enumerate('FQLB'):panel(389+j*820,y,805,704,prefix+ft+tag)
 end('原版与 R4A 均从各自源文件取样。各视角按轮廓独立取景。','ADULT     /     10 SEGMENTS     /     +X FORWARD')
def juvenile():
 begin(3,2660,'幼虫  /  七节圆甲','JUVENILE     /     REST AND DISPLAY')
 for i,(k,lab,t,c) in enumerate([('C','静息','100%',ice),('H','警戒','0%',fire)]):
  y=227+1144*i
  txt(56,y+51,lab,43,c,bold=True);txt(216,y+51,t,43,c,bold=True)
  txt(3656,y+50,'HeatAlpha    '+str(i)+'.00',35,c,'rm')
  for j,(x,w,tag,label) in enumerate([(56,993,'F','正面'),(1065,1359,'Q','侧前视角'),(2440,1216,'L','侧面'),(2440,1216,'T','俯视')]):
   Y=y+115+(472 if j==3 else 0);h=456 if j>1 else 928
   panel(x,Y,w,h,'J'+k+tag)
   txt(x+20,Y+36,label,26,fg)
 end('额盾、颊甲与下颌盾沿用成虫结构。幼虫眼眶更宽，鳞甲倒角更圆，尾端更短。','1.162 m     /     61.2% OF ADULT     /     13 588 TRIS')
def pair():
 begin(4,2540,'幼虫  /  新旧对照','JUVENILE     /     CLOSED FORM')
 for i,(prefix,lab,detail,stat) in enumerate([('oldJ','原版','独立浅色头壳，躯干以软节为主','1.900 m    /    26 952 TRIS'),('J','R4A','额盾延续背甲，吻垫延续腹节','1.162 m    /    13 588 TRIS')]):
  x=56+1810*i
  txt(x,275,lab,48,ice if i else fg,bold=True);txt(x+188,277,detail,33,muted)
  txt(x+1715,279,stat,30,fg,'rm')
  panel(x,359,1790,1030,prefix+'CF')
  panel(x,1405,1790,985,prefix+'CQ')
 end('闭口终帧  /  仅调整相机取景以便比较轮廓。标注长度取自直体绑定姿态。','JUVENILE     /     FRAME 36     /     30 FPS')
if __name__=='__main__':
 for i,fn in enumerate([motion,compare,juvenile,pair],1):
  if str(i) in sys.argv:fn()
