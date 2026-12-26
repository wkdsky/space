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
    def xy(x,y):return round(1040+x*14.3),round(1220-y*14.3)
    def path(p,c=ink,w=2):line([xy(*q) for q in p],c,w)
    def zone(p,b='#103f67'):
        q=[xy(*v) for v in p];d.polygon(q,b);line(q+[q[0]],ink,4)
    def breaker(x,y,k,c):
        if k==2:
            circ(x,y,24,c,3,deep);line([(x-10,y+13),(x+10,y-13)],c,5)
            for j in [-1,1]:circ(x+j*12,y+12,4,c,2,c)
        else:
            verts=[(x-28,y+21),(x,y-28),(x+28,y+21),(x-28,y+21)]
            d.polygon(verts,deep);line(verts,c,4)
            d.polygon([(x+5,y-14),(x-9,y+4),(x-2,y+4),(x-5,y+16),(x+10,y),(x+1,y)],c)
    for k in range(-34,36):
        for x0,y0,x1,y1 in [(1040+k*29,30,1040+k*29,2017),(30,1220+k*29,2017,1220+k*29)]:
            line([(x0,y0),(x1,y1)],'#174f78' if k%5==0 else '#103c65',2 if k%5==0 else 1)
    rect((27,27,2021,2021),ice,4,None,14);rect((51,51,1997,1997),ice)
    for k in range(12):
        for sign in [39,2009]:
            t(137+k*161,sign,str(k+1).zfill(2),16,ice,'mm')
            t(sign,137+k*161,chr(65+k),16,ice,'mm')
    rect((51,51,1997,207),ice,2,deep)
    t(85,115,'ARES',78); t(257,86,'-07',40,colors[0])
    t(86,172,'MARS   /   GRID',24,ice)
    t(400,112,'SURFACE DISTRIBUTION    /    M3',61)
    t(400,170,'地表配电与应急抢修图    ·    FIELD WIRING PLAN     /     ENU     /     SHEET  01',28,ice)
    t(1955,103,'E-031    REV.03',31,ice,'rm');t(1955,165,'SEC-M3  /  ENGINEERING',24,ink,'rm')
    for j in range(3):
        for k in range(5):
            x=95+k*27+j*7;line([(x,247+j*20),(x+13,247+j*20)],ice,3)
    t(93,338,'NORTH   000°',22,ice)
    line([(157,389),(157,552)],ink,3);line([(104,498),(210,498)],ice,2)
    d.polygon([(157,357),(139,451),(157,432),(177,451)],ink)
    for j in [24,42]:circ(157,498,j,ice,2)
    t(739,307,'M3   +00.00',23,ice)
    t(739,346,'E 000  /  N 000',18,ice)
    for x in range(755,1065,70):line([(x,388),(x,411)],ice)
    line([(755,400),(1035,400)],ice,3);t(895,436,'20 m',23,ice,'mm')
    # Station footprints and flange-to-flange galleries.
    zone([(-33.7,-19.2),(-19.5,-19.2),(-19.5,7.2),(-33.7,7.2)])
    zone([(19.5,-4),(25.5,-4.7),(27.41,-6),(34,-6),(35.83,-4.64),(40.72,-4.64),(43.5,-2.68),(43.5,2.68),(40.72,4.64),(35.83,4.64),(34,6),(27.41,6),(25.5,4.7),(25.5,11.8),(24.8,12.5),(20.2,12.5),(19.5,11.8)])
    for j in [-1,1]:
        zone([(11.5*j,1.72),(19.5*j,1.72),(19.5*j,-1.72),(11.5*j,-1.72)])
        path([(11.5*j,0),(19.5*j,0)],ice)
    for j in range(4):
        for k in [-1,1]:
            x,y=xy(-26.5+k*2.42,-7.8-j*3.2)
            rect((x-33,y-21,x+33,y+21),ice)
            t(x,y,'%02d'%(j+(1 if k<0 else 5)),20,ice,'mm')
    t(661,1207,'HAB',39,ink,'mm');t(661,1257,'生活舱',22,ice,'mm')
    t(1503,1207,'LAB   /   02',32,ink,'mm');t(1503,1250,'科研与工具舱',23,ice,'mm')
    for k in range(4):circ(1340+16*k,1086,6,ice)
    for r,c in [(170,ink),(157,dim),(109,ice),(65,ice)]:circ(1040,1220,r,c,3,base if r==170 else None)
    for k in range(0,360,5):
        a=radians(k)
        line([(1040+r*cos(a),1220+r*sin(a)) for r in [139 if k%15==0 else 148,158]],ice,2)
    t(1040,1218,'M3',46,ink,'mm');t(1040,1307,'HUB',23,ice,'mm')
    # Shallow burial envelopes, cable routes, breaks and local service labels.
    start=(-10.45,-6.03)
    tracks=[[start,(-12.1,-6.01),(-14.9,-8.15),(-16.7,-5.2),(-16.7,6.6),(-17,9.6),(-19.2,11.4),(-23.1,12),(-33.0,13.22),(-42.7,15),(-43.4,18),(-42.1,20.5),(-39.3,21.6),(-37,23.3),(-38.1,25.9),(-42.1,30.3),(-42.43,33.32),(-42.43,36.5)],
            [start,(-11.6,-6.7),(-13.9,-6.9),(-14.4,-3.9),(-14.3,4.8),(-12.7,13.6),(-14.6,19.3),(-14.3,22.2),(-12,24.1),(-5.9,27.5),(4.19,33.76),(13.4,41),(14,47.1),(20,52)],
            [start,(-11.8,-7.2),(-11.5,-9.9),(-9.7,-12.3),(-8.5,-15.1),(-6.9,-20.9),(-5.9,-23.6),(-4.4,-26.1),(-1.8,-27.3),(2.1,-27.5),(11.03,-28.89),(19.7,-27.8),(29.8,-23.5),(30.57,-20.3),(38,-19)]]
    for i,pts in enumerate(tracks):
        c=colors[i];j=[7,9,9][i]
        for q in [pts[j:j+2],pts[j+1:j+3]]:
            (u,v),(a,b)=map(lambda p:xy(*p),q)
            line([(u,v),(a,b)],'#335575',54)
            dx=a-u;dy=b-v;length=hypot(dx,dy)
            for k in range(12):
                x=u+k/12*dx;y=v+k/12*dy
                line([(x+21*dy/length,y-21*dx/length),(x-21*dy/length,y+21*dx/length)],ice,2)
            for k in range(0,10,2):
                line([(u+dx*m/10,v+dy*m/10) for m in [k,k+1]],c,10)
        path(pts[:j+1],deep,16);path(pts[:j+1],c,9)
        path(pts[j+2:],deep,16);path(pts[j+2:],c,9)
        for point in [pts[j],pts[j+2]]:circ(*xy(*point),9,c,4,deep)
        x,y=xy(*pts[j+1])
        circ(x,y,24,c,3,deep);line([(x-12,y-12),(x+12,y+12)],ink,5);line([(x+12,y-12),(x-12,y+12)],ink,5)
        t(x+34,y+(-46 if i==0 else 44),'D-%02d'%(i+1),24,c)
        x,y=xy(*pts[-2]);rect((x-15,y-15,x+15,y+15),c,4,deep)
    for i,(az,r,w,h,m,turn,tag,x0,y0) in enumerate([(315,60,24,18,9,13,'A / NW',358,314),(25,62,28,20,10,8,'B / NE',1669,379),(115,48,22,16,7,5,'C / SE',1237,1375)]):
        c=colors[i];a=radians(turn);x=r*sin(radians(az));y=r*cos(radians(az))
        def cell(u,v):return xy(x+u*cos(a)-v*sin(a),y+u*sin(a)+v*cos(a))
        for j in range(3):
            for k in range(m):
                u=(k-(m-1)/2)*w/m;v=(j-1)*5.4
                q=[cell(u+s*w/m*.456,v+t*2.46) for s,t in [(-1,-1),(1,-1),(1,1),(-1,1)]]
                d.polygon(q,deep);line(q+[q[0]],c,3)
                for v2 in [-1.26,0,1.26]:line([cell(u-s*w/m*.454,v+v2) for s in [-1,1]],c,1)
                line([cell(u,v+2.46),cell(u,v-2.46)],c,1)
        t(x0,y0,tag,50,c);t(x0,y0+47,'%03d°    %02d m'%(az,r),27)
        breaker(x0+27,y0+102,i,c);t(x0+68,y0+102,'01 跳闸' if i==2 else '01 烧毁',26,c)
    x,y=xy(*start);circ(x,y,16,ink,4,deep);circ(x,y,7,colors[0],3)
    line([(x,y),(933,1436),(1120,1436)],ink,3)
    t(943,1414,'240°  COMMON',25);t(944,1460,'西南共口  /  J-03',21,ice)
    rect((90,1070,497,1625),ice,2,deep,12);t(118,1117,'SERVICE    /    PV',33)
    for j,c in enumerate(colors):
        h=1198+j*135
        t(118,h,'ABC'[j]+'  /  01',31,c);t(320,h,['73.0 m','74.0 m','61.5 m'][j],22,ice,'mm');t(468,h,'TRIP' if j==2 else 'BURN',25,c,'rm')
        line([(118,h+32),(460,h+32)],dim,2)
        t(118,h+69,'检查后复位断路器' if j==2 else '隔离电源   /   更换汇流核心',21,ink)
    rect((51,1749,1997,1997),ice,2,deep)
    t(93,1791,'维修图例     /     FIELD KEY',26,ice)
    for j,w in enumerate(['地表电缆  /  HV','浅埋沙丘  /  DUNE','断点  /  FAULT','烧毁  /  BURNT','跳闸  /  TRIP']):
        x=97+j*383;y=1863
        if j==0:line([(x,y),(x+59,y)],ice,9)
        if j==1:
            for k in range(4):line([(x+13*k,y+13),(x+13*k+17,y-13)],ice,4)
        if j==2:circ(x+28,y,21,ink);t(x+28,y,'X',34,ice,'mm')
        if j>=3:breaker(x+27,y,j-2 if j==4 else 0,colors[2 if j==4 else 0])
        t(x+77,y,w,24)
    t(90,1944,'01   科研区取铲与备用核心      >      02   沿线探测浅埋段      >      03   修复断点及汇流箱      >      04   返回中枢合闸',26,ice)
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
            r(35,43,9,45,amber);t(64,65,('ARES-07    /    ENVIRONMENTAL RECORDS','POD    /    RESPIRATION  %02d'%(i+1),'CYCLE    /    0%d'%(i+1))[j],42 if not j else 34,cyan)
            if j==0:
                t(1592,65,'SOL 046   23:47:10',34);ln([(35,112),(2007,112)])
                for row,event in enumerate(['O2 REV. B   /   21.1 %','AIRFLOW       1.04 m/s','WATER        683.3 L','THERMAL       20.8 C','HATCH 03     RELEASE','EXTERNAL      MOTION']):
                    u=282+row*97;t(59,u,'23:%02d'%(41+row),29,steel if row<4 else amber)
                    t(210,u,event,29,white if row<4 else amber);ln([(60,u+37),(584,u+37)])
                t(56,172,'EVENT LOG    /    灾前记录',30,cyan)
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
        txt(d,x+267,y+88,'POD %02d'%(k+1),127,black)
        txt(d,x+264,y+187,'TWIN CREW  /  ARES-07',33,steel)
        for j in range(15):d.rectangle((x+101+23*j,y+219,x+112+23*j,y+226),black)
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
    txt(d,512,282,'VACUUM   /   BATH',61,black)
    bake('PodFrost',im,rough=.62,metal=.06,strength=.24)

def build():
    from paint3 import bake
    blueprint(bake)
    damage(bake)
    prints(bake)

