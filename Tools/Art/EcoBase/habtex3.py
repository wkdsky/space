"""Print artwork for R3 habitation. Coordinates on site plan are ENU metres."""
from math import sin, cos, radians, pi, hypot
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageOps
import numpy as np
from functools import lru_cache

@lru_cache(None)
def font(sz, typ='consolab.ttf'):
    return ImageFont.truetype('C:/Windows/Fonts/'+typ,sz)
def txt(d,x,y,t,size,col,align='mm',f='consolab.ttf'):
    if any(ord(q)>500 for q in t):f='msyhbd.ttc'
    d.text((x,y),t,font=font(size,f),fill=col,anchor=align)

def blueprint(bake):
    n=2048
    ink='#e3faff'; ice='#79d9f2'; dim='#357ba0'; base='#072e57'; deep='#031933'
    colors=['#ff8942','#54adff','#ffdb48']
    im=Image.new('RGB',(n,n),base); d=ImageDraw.Draw(im)
    def line(p,c=ink,w=2):d.line(p,fill=c,width=w,joint='curve')
    def rect(p,c=ink,w=2,b=None,r=2):d.rounded_rectangle(p,r,b,c,w)
    def t(x,y,text,s=25,c=ink,a='lm'): txt(d,x,y,text,s,c,a)
    def circ(x,y,r,c=ink,w=2,b=None):d.ellipse((x-r,y-r,x+r,y+r),b,c,w)
    # North is up on the print. The table's long edge faces the viewer from -V.
    ox,oy,scale=1024,1264,16
    def xy(x,y):return round(ox+x*scale),round(oy-y*scale)
    def zone(plan):
        q=[xy(x,y) for x,y in plan]
        d.polygon(q,'#11436d');line(q+[q[0]],ink,6)
    for k in range(-40,41):
        x,y=xy(2*k,2*k)
        c,w=('#20557a',2) if k%5==0 else ('#103f66',1)
        if 59<x<1989:line([(x,60),(x,1988)],c,w)
        if 59<y<1989:line([(60,y),(1988,y)],c,w)
    rect((19,19,2029,2029),ice,3,None,12);rect((59,59,1989,1989),ice,3)
    for k in range(12):
        a=round(59+1930*(k+.5)/12)
        for edge in [39,2009]:
            t(a,edge,'%02d'%(k+1),23,ice,'mm')
            t(edge,a,chr(65+k),23,ice,'mm')
    rect((60,60,773,207),ice,3,deep)
    t(103,133,'ARES-07',78)
    line([(453,94),(453,173)],ice,3)
    t(511,133,'M3 GRID',52,ice)
    t(1872,141,'N',54,ink,'mm')
    circ(1872,272,66,ice,3)
    line([(1787,272),(1957,272)],ice,2)
    d.polygon([(1872,174),(1835,329),(1872,298),(1909,329)],ink)
    d.polygon([(1872,199),(1872,289),(1901,316)],dim)
    for j in range(4):
        x=124+scale*5*j
        d.rectangle((x,1882,x+scale*5,1901),ink if j%2==0 else base,ink,3)
        line([(x,1869),(x,1903)],ink,3)
    line([(444,1869),(444,1903)],ink,3);t(471,1892,'20 m',44)
    # Footprints and straight galleries, with no subsurface data.
    for j in [-1,1]:
        zone([(j*11,1.8),(j*19.5,1.8),(j*19.5,-1.8),(j*11,-1.8)])
        for x in [12.6,18.4]:line([xy(x*j,-1.8),xy(x*j,1.8)],ice,4)
    zone([(-33.7,-19.2),(-19.5,-19.2),(-19.5,7.2),(-33.7,7.2)])
    for j in range(4):
        for k in [-1,1]:
            x,y=xy(-26.6+k*3,-5.3-j*3.7)
            rect((x-37,y-21,x+37,y+21),ice,3,deep)
            line([(x+k*21,y-20),(x+k*21,y+20)],ice,3)
    zone([(19.5,-4.6),(25.5,-4.6),(27.4,-6),(34,-6),(35.8,-4.6),(40.7,-4.6),
          (43.5,-2.7),(43.5,2.7),(40.7,4.6),(35.8,4.6),(34,6),(27.4,6),
          (25.5,4.6),(25.5,11.8),(24.8,12.5),(20.2,12.5),(19.5,11.8)])
    t(*xy(-26.6,1),'HAB',76,ink,'mm')
    t(*xy(31.5,0),'LAB',76,ink,'mm')
    circ(ox,oy,192,ink,6,base)
    circ(ox,oy,174,ice,3);circ(ox,oy,90,ice,3)
    for a in range(0,360,15):
        line([(ox+r*sin(radians(a)),oy+r*cos(radians(a))) for r in [149 if a%45==0 else 163,173]],ice,3)
    for i,(az,r,w,m,turn,tx,ty) in enumerate([(315,60,24,9,13,355,321),(25,62,28,10,8,1786,458),(115,48,22,7,5,1715,1825)]):
        c=colors[i];a=radians(turn);x=r*sin(radians(az));y=r*cos(radians(az))
        px,py=xy(x,y)
        dx,dy=px-ox,py-oy
        count=round(hypot(dx,dy)/48)
        for j in range(count):
            dash=[(ox+dx*k/count,oy+dy*k/count) for k in (j,j+.61)]
            line(dash,deep,16);line(dash,c,10)
        def cell(u,v):return xy(x+u*cos(a)-v*sin(a),y+u*sin(a)+v*cos(a))
        for j in range(3):
            for k in range(m):
                u=(k-(m-1)/2)*w/m;v=(j-1)*5.4
                q=[cell(u+s*w/m*.451,v+t*2.39) for s,t in [(-1,-1),(1,-1),(1,1),(-1,1)]]
                d.polygon(q,deep);line(q+[q[0]],c,4)
                for t2 in [-1.2,0,1.2]:line([cell(u+s*w/m*.45,v+t2) for s in [-1,1]],c,1)
                line([cell(u,v+2.39),cell(u,v-2.39)],c,2)
        circ(px,py,15,c,5,deep)
        rect((tx-52,ty-52,tx+52,ty+52),c,2,c,7)
        t(tx,ty,'ABC'[i],91,deep,'mm')
    circ(ox,oy,90,ice,4,deep);t(ox,oy,'M3',97,ink,'mm')
    im=im.transpose(Image.Transpose.ROTATE_180)
    rng=np.random.default_rng(945)
    y,x=np.indices((n,n),dtype='float32')
    weave=np.sin(x*2.1)*np.cos(y*2.1)*2 + rng.normal(0,1.5,(n,n)).astype('f')
    fold=sum(np.exp(-np.square((x-i+1.4*np.sin(y/88))/6)) for i in [512,1024,1536])+np.exp(-np.square((y-1024)/4))
    a=np.array(im).astype('f');inkmask=a[:,:,0]/255
    out=Image.fromarray(np.clip(a+(weave+fold*5)[:,:,None],0,255).astype('uint8'))
    bake('WiringBlueprint',out,rough=111+weave*3+inkmask*14,metal=0,height=125+inkmask*7+weave*.6-fold*12,strength=1.1)

def damage(bake):
    rng=np.random.default_rng(3742)
    n=1024;y,x=np.indices((n,n),dtype='float32')
    def noise(k):
        g=Image.fromarray(rng.normal(0,1,(k,k)).astype('f'))
        return np.array(g.resize((n,n),Image.Resampling.BICUBIC))
    coarse=noise(32);fine=noise(400);grain=noise(1024)
    a=x-503;b=y-534
    r=np.sqrt((a+coarse*3)**2+(b*1.17)**2)+fine*1.9
    angle=np.arctan2(b,a)
    dent=np.exp(-(r/180)**2);lip=np.exp(-((r-221-12*coarse)/55)**2)
    crack=Image.new('L',(n,n));d=ImageDraw.Draw(crack)
    for j in range(85):
        t=rng.uniform(0,pi*2);p=rng.uniform(95,198);length=rng.uniform(78,280)
        for k in range(17):
            u=p+k*length/17
            pt=(503+cos(t)*u+rng.normal(0,3),534+sin(t)*u*.9+rng.normal(0,4))
            if k:d.line([prev,pt],int(rng.integers(140,255)),max(1,int((18-k)*(0.62 if j%6==0 else .16))))
            prev=pt
    scratch=np.asarray(crack.filter(ImageFilter.GaussianBlur(.68)))/255.
    scuff=np.clip(dent*1.7+lip*.8+coarse*.2+fine*.35+grain*.1-.69,0,1)*np.clip((410-r)/150,0,1)
    rgba=np.zeros((n,n,4),'f')
    rgba[:,:,:3]=np.array([86,80,71])+(grain*9+fine*12+scuff*37+scratch*93)[:,:,None]
    rgba[:,:,3]=np.clip(dent*.74+lip*.22+scratch*1.7+scuff*.9,0,1)*255
    def out():return Image.fromarray(np.clip(rgba,0,255).astype('uint8'))
    bake('POD03_Damage',out(),rough=150+fine*13-scratch*60,metal=175+scratch*62,height=164-dent*141+lip*45-42*scratch-19*scuff+grain*1.7,strength=4.0)
    wipe=Image.new('L',(n,n));d=ImageDraw.Draw(wipe)
    for j in range(510):
        start,end=rng.uniform(65,335),rng.uniform(540,956)
        off=rng.normal(0,94);slope=rng.normal(0,32)
        pts=[(u,472+off+slope*(u/850)+.00053*(u-492)**2+6*sin(u/92)) for u in np.linspace(start,end,35)]
        d.line(pts,int(rng.uniform(9,111)),int(rng.integers(1,6)))
    for j in range(280):
        u,v=rng.normal(428,108),rng.normal(532,84);r=rng.uniform(1,9)
        d.ellipse((u-r,v-r,u+r*1.62,v+r),int(rng.uniform(20,117)))
    streak=np.asarray(wipe.filter(ImageFilter.GaussianBlur(.95)))
    rgba[:,:,:3]=np.array([72,35,21])+(coarse*4+fine*4+grain*2)[:,:,None]
    rgba[:,:,3]=streak*np.clip(.77+coarse*.34+fine*.14+grain*.18,0,1.3)
    bake('WipedBloodDecal',out(),rough=174+fine*10-streak*.14,metal=.0,height=121+streak*.04+fine*.36,strength=1)

def prints(bake):
    black='#091925';cyan='#65ddfc';white='#eaf9ff';amber='#ffad54';steel='#476680'
    rng=np.random.default_rng(432)
    im=Image.new('RGB',(2048,2048),black);d=ImageDraw.Draw(im)
    for j in range(3):
        h=(0,1024,1536)[j];w=2048 if not j else 1024
        for i in range(1 if not j else 2):
            x=i*w
            def t(a,b,s,k=28,c=white): txt(d,x+a,h+b,s,k,c,'lm')
            def ln(p,c=steel,k=2):d.line([(x+a,h+b) for a,b in p],c,k)
            def r(a,b,l,z,c):d.rectangle((x+a,h+b+min(z,0),x+a+l,h+b+max(z,0)),c)
            d.rounded_rectangle((x+8,h+8,x+w-8,h+w//2-8),24,outline=steel,width=5)
            r(35,43,9,45,amber);t(64,65,('ENVIRONMENT','POD    /    RESPIRATION  %02d'%(i+1),'CYCLE    /    0%d'%(i+1))[j],42 if not j else 34,cyan)
            if j==0:
                t(1560,65,'ARCHIVE  /  SOL 046',34);ln([(35,112),(2007,112)])
                for row,event in enumerate(['O2 REV. B   /   21.1 %','AIRFLOW       1.04 m/s','WATER        683.3 L','THERMAL       20.8 C','HATCH 03     RELEASE','EXTERNAL      MOTION']):
                    u=282+row*97;t(59,u,'23:%02d'%(41+row),29,steel if row<4 else amber)
                    t(210,u,event,29,white if row<4 else amber);ln([(60,u+37),(584,u+37)])
                t(56,172,'EVENT LOG',30,cyan)
                for k in range(12):
                    rad=34+25*k;d.ellipse((1014-rad,514-rad,1014+rad,514+rad),outline='#214c63',width=2)
                for k in range(180):
                    a=k*pi/90;ln([(1014+sin(a)*b,514+cos(a)*b) for b in [332,354 if k%5 else 369]],cyan,3)
                    if k%15==0:ln([(1014+sin(a)*b,514+cos(a)*b) for b in [55,320]])
                for a in [0,88,168,256]:d.arc((715,215,1313,813),a,a+69,cyan,13)
                for k in range(300):
                    a=rng.uniform(0,2*pi);b=rng.uniform(64,264);r(1014+cos(a)*b,514+sin(a)*b,4,4,white)
                ln([(1014,514),(1189,256)],amber,4)
                r(1182,250,18,18,amber);t(1090,318,'03',34,amber)
                t(1433,180,'REMOTE SENSORS',37,cyan)
                for k in range(3):
                    u=258+k*198;t(1438,u,['RELATIVE HUMIDITY   63%','CO2 FILTER      322 PPM','MOTION       ZONE 03'][k])
                    ln([(1440+l*3,u+90+16*sin(l*.131)+rng.uniform(-17,17)) for l in range(179)],cyan if k<2 else amber,3)
                    ln([(1438,u+150),(1973,u+150)])
                for k in range(226):r(62+8.49*k,968,5,-rng.integers(8,76),cyan if k%19 else amber)
            else:
                t(48,188,('97.5 %','08 : 02')[j-1],98);t(54,283,('OXYGEN SATURATION','WAKE   /   LOCAL')[j-1],27,cyan)
                for k in range(3):ln([(468+l*2,167+86*k+24*sin(.1*l+k*2)+8*sin(.6*l)) for l in range(245)],(cyan,white,amber)[k],4)
                for k in range(56):r(51+k*16,471,10,-rng.integers(19,59),cyan if k<49 else amber)
    for y in range(4,2048,5):d.line((12,y,2036,y),fill='#142c3a')
    bake('HabKiosk',im,rough=.28,metal=.08,height=im.convert('L').point(lambda x:122+x*.01),emit=im,strength=.5)
    im=Image.new('RGB',(1024,1024),'#d4d1c5');d=ImageDraw.Draw(im)
    for k in range(8):
        x=k%2*512;y=k//2*256
        d.rectangle((x+20,y+35,x+34,y+221),amber if k==2 else steel)
        txt(d,x+274,y+125,'POD %02d'%(k+1),119,black)
    bake('PodNumbers',im,rough=.48,metal=.16,strength=.36)
    im=Image.new('RGB',(1024,1024),black);d=ImageDraw.Draw(im)
    for k in range(8):
        x=k*128
        col=['#ca693f','#153445','#547790','#b5c6ca','#42474c','#8c9f9e','#ecd7be','#3e686f'][k]
        d.rounded_rectangle((x+3,3,x+124,1019),9,col)
        txt(d,x+64,66,'%02d'%(k+1),70,white if k%3!=0 else black)
        d.rectangle((x+12,132,x+116,154),amber if k%2 else black)
        text=['ARES-07','HAB OPS','DOSSIER','THERMAL','BIOLOGY','SENSORS','SOLAR','SEC-M3'][k]
        for j,c in enumerate(text):txt(d,x+64,207+j*69,c,61,white if k%3!=0 else black)
        d.rectangle((x+16,810,x+110,984),'#e7e1d5')
        for j in range(25):d.line((x+23,823+j*5,x+103,823+j*5),black,int(rng.integers(1,5)))
        txt(d,x+64,966,'07-A',25,black)
    bake('HabManuals',im,rough=.61,metal=.015,strength=.45)
    im=Image.new('RGB',(1024,1024),black);d=ImageDraw.Draw(im)
    for k,title in enumerate(['04 C','H2O','MEAL','OVEN']):
        x=k%2*512;y=k//2*512
        d.rounded_rectangle((x+12,y+12,x+500,y+500),31,outline=steel,width=5)
        txt(d,x+256,y+76,['COOL / 02','PURE / 01','HYDRATE','THERMAL'][k],53,cyan)
        txt(d,x+256,y+219,title,124,white)
        for j,c in enumerate([cyan,amber,white]):
            u=x+100+155*j;d.ellipse((u-50,y+345,u+50,y+445),outline=c,width=5)
            txt(d,u,y+395,['+','-','OK'][j],45,c)
    bake('HabService',im,rough=.35,metal=.14,emit=im,strength=.42)
    im=Image.new('RGB',(1024,1024),black);d=ImageDraw.Draw(im)
    for k,word in enumerate(['1234567890-=','QWERTYUIOP[]','ASDFGHJKL;:/','ZXCVBNM,.<>?']):
        for j,c in enumerate(word):
            x=10+j*84;y=20+k*196
            d.rounded_rectangle((x,y,x+78,y+178),11,'#394555',steel,3)
            txt(d,x+39,y+78,c,48,white)
    for j,w in enumerate(['CTRL','ALT','             SPACE              ','ALT','FN']):
        a,b=[(10,168),(174,310),(316,711),(717,853),(859,1014)][j]
        d.rounded_rectangle((a,807,b,996),9,steel);txt(d,(a+b)//2,889,w.strip(),43,white)
    bake('PodKeys',im,rough=.56,metal=.09,strength=1.3)
    im=Image.new('RGB',(1024,1024),'#cce0e1');d=ImageDraw.Draw(im)
    for y in range(336,784,14):d.line((0,y,1024,y),fill='#8dabb7',width=5)
    txt(d,512,282,'BATH',85,black)
    bake('PodFrost',im,rough=.62,metal=.06,strength=.24)

def build():
    from paint3 import bake
    blueprint(bake)
    damage(bake)
    prints(bake)

