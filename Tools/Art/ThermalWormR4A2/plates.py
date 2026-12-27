"""Compose the review prints from Cycles layers and evaluated mesh sections."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont,ImageFilter
import numpy as np, json, math
from functools import lru_cache
here=Path(__file__).resolve().parent
out=here.parents[2]/'Saved/MarsEcoBaseRedo/R4A_2_Worm_Renders'
out.mkdir(exist_ok=True,parents=True)
files=["01_adult_red_to_blue_sequence.png","02_adult_closed_and_open_4view.png","03_juvenile_blue_and_red.png","04_evolution_compare_old_r4a_r4a2.png","05_bm_cryo_column_preview.png","06_rig_section_and_color_ramp.png"]
def read(name):return json.loads((here/(name+'.json')).read_text('utf8'))
build=read('build')
samples=read('samples')
ice='#89e5ff';muted='#95afbe';white='#eff7fa';hot='#ff865f';line='#345061'
colors=[hot,'#fc7586','#f8a5df','#9fb9ff',ice]
@lru_cache(None)
def font(name,sz):return ImageFont.truetype('C:/Windows/Fonts/'+name,sz)
def txt(x,y,value,size=32,color=white,anchor='lm',family='consolab.ttf'):
 if any(ord(c)>500 for c in value):family='msyhbd.ttc'
 d.text((x,y),value,color,font=font(family,size),anchor=anchor)
def rule(x,y,w,color=line,h=2):d.rectangle((x,y,x+w-1,y+h-1),color)
def sheet(i,title,subtitle,width,height):
 global im,d,W,H,index
 W,H,index=width,height,i
 im=Image.new('RGB',(W,H),'#0b1822');d=ImageDraw.Draw(im)
 txt(64,54,'A R E S     /     0 7        +        X E N O B I O L O G Y',27,muted)
 txt(60,136,title,62)
 txt(W-64,54,'BM   /   THERMAL WORM      •      R4A.2',31,ice,'rm')
 txt(W-64,139,subtitle,37,white,'rm')
 rule(64,211,W-128)
 rule(64,209,134,ice,6)
def finish(note):
 rule(64,H-103,W-128)
 txt(64,H-53,note,29,muted)
 txt(W-64,H-53,f'BM     /     0{index}    —    06',31,ice,'rm')
 im.save(out/files[index-1],compress_level=4)
@lru_cache(30)
def backdrop(w,h,c):
 y,x=np.ogrid[-1:1:h*1j,-1:1:w*1j]
 a=np.array([13,28,39])
 halo=np.exp(-1.7*x*x-1.4*(y+.21)**2)
 target=np.array([23,21,25])+.072*np.array(list(bytes.fromhex(c[1:])))
 return Image.fromarray(np.uint8(a+halo[:,:,None]*target))
def art(name,x,y,w,h,c):
 im.paste(backdrop(w,h,c),(x,y))
 a=Image.open(here/(name+'.png')).convert('RGBA')
 front=name.endswith('F')
 if front:
  # Feather only the cropped neck at the edges of a front detail.
  alpha=np.array(a.getchannel('A'),dtype='f')
  u=np.linspace(-1,1,a.width);v=np.linspace(-1,1,a.height)
  alpha*=np.clip((1-abs(u))*15,0,1)
  alpha*=np.clip((1-abs(v[:,None]))*15,0,1)
  a.putalpha(Image.fromarray(alpha.astype('uint8')))
 else:
  a=a.crop(a.getbbox())
 a.thumbnail((int(w*(1 if front else .92)),int(h*(1 if front else .89))),Image.Resampling.LANCZOS)
 x0=x+(w-a.width)//2;y0=y+(h-a.height)//2
 if not front and not name.endswith('T'):
  mask=Image.new('L',(w,h));u=ImageDraw.Draw(mask)
  cy=y0-y+a.height
  u.ellipse((int(w*.14),cy-h*.05,int(w*.86),cy+h*.03),185)
  im.paste('#020a10',(x,y,x+w,y+h),mask.filter(ImageFilter.GaussianBlur(h*.035)))
 im.paste(a,(x0,y0),a)
def sequence():
 sheet(1,'成虫   /   收颌与冷却','CLOSING      /      1.20 s      •      30 fps',4448,2030)
 for j,k in enumerate('HDPIC'):
  x=64+868*j;c=colors[j];p=samples[k]
  txt(x,285,'HEAT   %d %%'%round(p['heat'][0]*100),41,c)
  txt(x+823,285,'%5.3f s'%(p['frame']/30),31,muted,'rm')
  rule(x,335,848,c,5)
  art('A'+k+'F',x,350,848,835,c)
  art('A'+k+'Q',x,1205,848,597,c)
  txt(x,1862,'瓣角   %.1f°'%p['hinge_deg'],31,c)
  txt(x+848,1862,'F %05.2f'%p['frame'],31,muted,'rm')
 finish('上排为正面口器特写，下排为侧前方全身。按游戏 HeatAlpha 曲线取样，帧间距随热度变化。')
def views(baby):
 sheet(3 if baby else 2,'幼虫   /   釉面卵石甲' if baby else '成虫   /   火山岩叠甲',
       'JUVENILE     /     07 SEGMENTS' if baby else 'ADULT     /     10 SEGMENTS',4192,2160)
 for j,(tag,caption) in enumerate([('F','正面特写'),('L','侧面'),('T','俯视') if baby else ('B','背面'),('Q','侧前方')]):
  x=64+j*1021
  txt(x,279,caption,38)
  txt(x+964,279,['FRONT','PROFILE','DORSAL' if baby else 'REAR','THREE QUARTER'][j],29,muted,'rm')
  for row,k in enumerate('CH' if baby else 'HC'):
   y=340+row*849;c=ice if k=='C' else hot
   art(('J' if baby else 'A')+k+tag,x,y,1001,826,c)
   rule(x,y,1001,c,4)
   if j==0:txt(x+25,y+52,'00  /  REST' if k=='C' else '01  /  ALERT',28,c)
 stats=build[int(baby)]
 finish('直体长  %.3f m      /      %s  三角面      /      69  骨      /      外甲晶眸随两片上瓣转动'%(stats['rest_length_m'],format(stats['tris'],',')))
def generations():
 sheet(4,'三代对照   /   静息态','ARCHIVE     00    —    R4A    —    R4A.2',3788,2888)
 for j,pre in enumerate(['old','prev','']):
  x=64+j*1228;c=[muted,'#edbd98',ice][j]
  txt(x,289,['原版   /   分色面甲','R4A   /   内嵌面部','R4A.2   /   外置晶眸'][j],40,c)
  rule(x,352,1204,c,4)
  for y,h,name,caption in [(370,945,'JCF','幼虫   /   正面'),(1335,704,'JCQ','幼虫   /   全身'),(2059,696,'ACQ','成虫   /   全身')]:
   art(pre+name,x,y,1204,h,c)
   txt(x+28,y+43,caption,26,c)
 finish('同一摄影棚灯光与镜头方向  /  各代均取闭合末帧，独立适配画幅，图中尺寸不代表实际体长。')
def anatomy():
 sheet(6,'口器   /   铰链与纵剖','KINEMATICS     /     HEAT RESPONSE',3840,2300)
 data=read('section');group=data['groups'];keys=list(data['axes'])
 ids={v:k for k,r in group.items() for v in r}
 def dot(a,b,r,fill):d.ellipse((a-r,b-r,a+r,b+r),fill)
 for j,label in enumerate(['外甲双眼与四瓣转轴','张口纵剖   /   0.00 s','闭甲纵剖   /   1.20 s']):
  x=64+1244*j
  im.paste(backdrop(1224,1120,ice),(x,250))
  txt(x+40,322,label,40)
  txt(x+1184,325,['AXES','OPEN','SEALED'][j],28,muted,'rm')
  rule(x+40,384,1144)
  cold=j==2
  mesh=np.array(data['cold' if cold else 'hot'])
  bones={k:np.array(v) for k,v in data['bones' if cold else 'raised'].items()}
  origin=bones['Neck_Collar_Sheath']
  if j==0:
   def proj(p):
    _,y,z=p-origin
    return (x+612-y*1130,863-z*1130)
   for f in sorted(data['faces'],key=lambda f:mesh[f,0].mean()):
    k=ids[f[0]]
    if k not in keys+['Eye','Orbit','Glint']:continue
    pts=[proj(mesh[i]) for i in f];eye=k in ['Eye','Glint']
    d.polygon(pts, '#508999' if eye else '#1c364b')
    d.line(pts+pts[:1],ice if eye else '#648291',2)
   for k in keys:
    p=bones[k];v=np.array(data['axes'][k])*.13
    d.line([proj(p-v),proj(p+v)],hot,9)
    dot(*proj(p),16,hot);dot(*proj(p),6,'#13202c')
    u,v=proj(p)
    txt(x+98 if u<x+612 else x+1126,491 if v<863 else 1235,k[-2:],38,ice,'mm')
   txt(x+612,844,'47°',49,hot,'mm')
   txt(x+612,904,'4  AXES',27,white,'mm')
   continue
  # Longitudinal section through upper lens and diametrically opposite valve.
  theta=np.deg2rad(56.25)
  V=np.array([0,np.sin(theta),np.cos(theta)])
  N=np.array([0,np.cos(theta),-np.sin(theta)])
  local=mesh-origin
  sd=local@N-.00008
  def screen(pt):return (x+620-(pt[0]-.21)*1040,874-(pt@V)*1040)
  palette={'Collar':('#455b72','#9fb9c6'),'Gullet':('#803c3b','#ff8d70'),'Enamel':('#ffe8be','#fff0dc'),
    'Eye':('#126a85',ice),'Orbit':('#253c53','#7494b9')}
  for k in keys:palette[k]=('#285370','#83c4eb')
  segments={}
  for face in data['triangles']:
   k=ids[face[0]]
   if k not in palette or any(ids[z]!=k for z in face):continue
   cuts=[]
   for n in range(3):
    a,b=face[n-1],face[n]
    if (sd[a]>0)==(sd[b]>0):continue
    point=local[a]+(local[b]-local[a])*sd[a]/(sd[a]-sd[b])
    cuts.append((tuple(sorted((a,b))),screen(point)))
   if len(cuts)!=2:continue
   graph=segments.setdefault(k,{})
   for n,(edge,pt) in enumerate(cuts):
    graph.setdefault(edge,[pt,[]])[1].append(cuts[1-n][0])
  for k in ['Collar']+keys+['Gullet','Enamel','Orbit','Eye']:
   graph=segments.get(k,{})
   while graph:
    edge=next((a for a,(_,l) in graph.items() if len(l)==1),next(iter(graph)))
    path=[]
    while edge in graph:
     pt,edges=graph.pop(edge);path.append(pt)
     edge=next((a for a in edges if a in graph),None)
    fill,outline=palette[k]
    if k=='Eye' and not cold:fill,outline='#d7351b','#ffa365'
    if k!='Gullet':d.polygon(path,fill)
    d.line(path+([] if k=='Gullet' else path[:1]),outline,5)
  u,v=screen(np.zeros(3));dot(u,v,14,ice);dot(u,v,6,'#051a26')
  txt(u+27,v,'COL',26,ice)
  rule(x+80,1300,104,muted,5);txt(x+210,1300,'100 mm',26,muted)
  if cold:
   txt(x+1164,1300,'ΔX  %.2f mm'%build[0]['closed_axial_setback_mm'],29,white,'rm')
 for l,item in enumerate(['上瓣晶眸   /   UL + UR','喉鞘轮廓','齿列','矿甲','颈环挂点   /   Neck_Collar_Sheath']):
  u=[82,830,1290,1620,2000][l]
  dot(u,1436,12,[ice,'#ff8d70','#ffe8be','#83c4eb',ice][l]);txt(u+33,1436,item,33)
 txt(W-64,1436,'69 BONES    /    1 MORPH',33,ice,'rm')
 rule(64,1506,W-128)
 txt(64,1584,'HeatAlpha',43)
 txt(W-64,1584,'SCENE LINEAR    /    sRGB DISPLAY',29,muted,'rm')
 def ramp(table,h):
  x,c=zip(*table);x=np.array(x);c=np.array(c)
  j=(np.searchsorted(x,h,side='right')-1).clip(0,len(x)-2)
  q=(h-x[j])/(x[j+1]-x[j]);q=(q*q*(3-2*q))[:,None]
  return c[j]*(1-q)+c[j+1]*q
 def srgb(x):return np.where(x<=.0031308,12.92*x,1.055*x**(1/2.4)-.055)
 def linear(c):return ((np.array(c)/255+.055)/1.055)**2.4
 left=540;w=W-left-75
 h=np.linspace(1,0,w)
 recipe=read('shader')
 base=(linear([139,33,24])*h[:,None]+linear([50,76,104])*(1-h[:,None]))*ramp(recipe['pigment'],h)
 for j,(name,field) in enumerate([('成虫甲面基色',base),('眼眸与裂隙',ramp(recipe['flux'],h))]):
  y=1710+134*j
  txt(64,y+49,name,34)
  strip=Image.fromarray(np.uint8(np.clip(srgb(field),0,1)[None,:,:]*255))
  im.paste(strip.resize((w,98)),(left,y))
 for p in [1,.85,.7,.55,.45,.35,.2,.1,0]:
  X=left+int((1-p)*(w-1))
  txt(X,1665,'%.2f'%p,30,white,'mm')
  rule(X,1690,2,muted,17)
 txt(64,2045,'两龄各 147 个时点   /   齿列与喉鞘对四瓣相交  0   /   开合途中瓣间相交  0',38,ice)
 txt(64,2129,'闭合接缝最大偏差  < 0.0001 mm     •     成虫齿尖轴向退距  %.2f mm     •     幼虫  %.2f mm'%tuple(b['closed_axial_setback_mm'] for b in build),34,white)
 finish('成虫纵剖取自变形网格，切面由背侧偏转 56.25°，穿过上瓣晶眸。色带显示材质输入，未叠加灯光与曝光。')
if __name__=='__main__':
 sequence();views(False);views(True);generations();anatomy()
