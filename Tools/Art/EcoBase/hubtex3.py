"""ARES M3 optical plates, operator instruments and conservatory maps."""
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops
from pathlib import Path
from math import *
from functools import lru_cache
import numpy as np
import random, struct, json

src=Path(__file__).resolve().parents[3]/'Docs/Mars/\u751f\u6001\u57fa\u5730\u5730\u8868/\u4e09\u7b52\u89e3\u8c1c'
example=json.loads((src/'Example.json').read_text('utf8'))
tubes=example['tubes']
assert (example['version'],example['seed'],example['round'])==('M2',42759,1)
def carriage(j,a):
    return 1054-(1054-[0,350,589,825][j])*1.075**((a-135)/180)
def mag(j,p):
    return (1054-p[0])/(carriage(j,p[j])-p[0])

def paths(raw,frame,motif):
    assert struct.unpack_from('<4sI',raw)==(b'ARM2',171) and len(raw)==struct.unpack_from('<I',raw,692)[0]
    assert motif>=9 or frame==motif
    index=frame*19+(0 if motif<9 else motif-8)
    pos,end=struct.unpack_from('<II',raw,8+4*index)
    cells,=struct.unpack_from('<I',raw,pos);pos+=4
    for _ in range(cells):
        x,y,n=struct.unpack_from('<ffI',raw,pos);pos+=12
        for i in range(n):
            count,=struct.unpack_from('<I',raw,pos);pos+=4
            if x*x+y*y<=650**2:
                yield np.frombuffer(raw,'<f4',2*count,pos).reshape(count,2)
            pos+=count*8
    assert pos==end

def stroke(im,lines,t,j,target=False,etch=False):
    p=t['goal' if target else 'start'];g=t['goal']
    deg=radians(t['tilt']+p[j]-g[j])
    scale=(1 if etch else mag(j,p))/mag(j,g)
    unit=im.width/2/(85 if etch else 106.5)
    rot=unit*scale*np.array([[cos(deg),sin(deg)],[-sin(deg),cos(deg)]])
    d=ImageDraw.Draw(im)
    for line in lines:
        xy=line@rot+im.width/2
        if (xy.min(0)>im.width+10).any() or (xy.max(0)<-10).any():continue
        if not target:
            d.line(list(map(tuple,xy)),255,max(3,int(unit*(.67 if etch else 1.22))),joint='curve')
            continue
        phase=0
        for a,b in zip(xy,xy[1:]):
            dist=hypot(*(b-a))
            if dist<.001:continue
            at=-phase
            while at<dist:
                if at+unit*2.95>0:
                    d.line([tuple(a+(b-a)*(max(0,at)/dist)),tuple(a+(b-a)*(min(dist,at+unit*2.95)/dist))],255,round(unit*.92))
                at+=unit*5.0
            phase=(phase+dist)%(unit*5)

def aa(im):return im.resize((1024,1024),Image.Resampling.LANCZOS)
cyan='#52eafa';amber='#ff9237';chalk='#e7f0eb';night='#10212e';slate='#284658'
@lru_cache(128)
def font(n,f):return ImageFont.truetype('C:/Windows/Fonts/'+f,n)
def txt(d,x,y,s,n,c=chalk,f='consolab.ttf',a='lm'):
    d.text((x,y),str(s),font=font(n,f),fill=c,anchor=a)
def optics(bake):
    raw=(src/'Masks.m2').read_bytes()
    for i,t in enumerate(tubes,1):
        real=Image.new('L',(2048,2048));virtual=real.copy()
        for j,m in enumerate(t['order'],1):
            lines=list(paths(raw,t['ids'][0],m))
            stroke(real,lines,t,j);stroke(virtual,lines,t,j,True)
            glass=Image.new('L',real.size)
            stroke(glass,lines,t,j,etch=True);glass=aa(glass)
            plate=Image.new('RGBA',glass.size,(55,131,151,38))
            plate.paste((200,243,255,235),(0,0,1024,1024),glass)
            bake(f'Etch{i}{j}',plate,rough=Image.eval(glass,lambda x:28+.41*x),metal=.14,height=Image.eval(glass,lambda x:188-.35*x),emit=Image.merge('RGB',(glass,)*3).convert('RGB'))
        glow=Image.new('RGB',real.size,'#03111c')
        glow.paste('#047c99',(0,0,*real.size),real.filter(ImageFilter.GaussianBlur(21)))
        glow.paste(cyan,(0,0,*real.size),real)
        glow.paste(amber,(0,0,*real.size),virtual)
        d=ImageDraw.Draw(glow)
        d.ellipse((9,9,2039,2039),outline=cyan,width=5)
        im=aa(glow)
        bake('Decoder'+str(i),im,rough=.27,metal=.05,height=Image.new('L',im.size,128),emit=im)
def grid(d,l,t,r,b,step=40):
    for x in range(l,r+1,step):d.line((x,t,x,b),'#163546',2)
    for y in range(t,b+1,step):d.line((l,y,r,y),'#163546',2)
def screens(bake):
    for i,title in enumerate(['POWER TOPOLOGY','BUS  /  PHASE','OPTICAL ARRAY']):
        im=Image.new('RGB',(2048,1152),'#051521')
        d=ImageDraw.Draw(im)
        grid(d,64,248,1984,910,60)
        d.rectangle((62,49,152,138),fill=cyan)
        txt(d,106,97,'0'+str(i+1),53,night,'arialbd.ttf','mm')
        txt(d,192,98,title,75,chalk,'arialbd.ttf')
        txt(d,1980,84,'ARES 07    /    M3',58,cyan,a='rm')
        txt(d,1980,149,'SOL 047    06:55:42    UTC',32,a='rm')
        d.line((64,193,1984,193),slate,5)
        d.line((64,193,700,193),cyan,8)
        if i==0:
            for j,col in enumerate([amber,'#408aff','#ffda60']):
                y=325+j*253
                d.rounded_rectangle((70,y-94,499,y+94),19,'#0b2232',col,4)
                txt(d,115,y,chr(65+j),100,col,'arialbd.ttf')
                txt(d,245,y-35,['NORTH WEST','NORTH EAST','SOUTH EAST'][j],37)
                txt(d,245,y+37,['18.24','21.30','16.18'][j]+' kW',43,col)
                d.line([(499,y),(690,y),(790,578),(1004,578)],col,12)
                for x in (530,610):
                    d.polygon([(x,y-18),(x+24,y),(x,y+18)],col)
            d.ellipse((952,364,1380,792),night,cyan,10)
            d.arc((984,396,1348,760),215,415,amber,17)
            txt(d,1166,550,'55.72',93,chalk,'arialbd.ttf','mm')
            txt(d,1166,645,'TOTAL  kW',40,cyan,a='mm')
            d.line((1380,578,1520,578),cyan,9)
            for k in range(3):
                y=325+k*253
                d.line([(1517,578),(1517,y),(1650,y)],cyan,8)
                d.ellipse((1620,y-20,1660,y+20),cyan)
                txt(d,1710,y,['HAB','LAB','M2'][k],76)
        elif i==1:
            for x in range(64,1600,120):
                txt(d,x,899,str((x-64)//120*5),30,'#7099aa')
                d.line((x,546,x,574),chalk,4)
            for j,c in enumerate([amber,'#4986ff',cyan]):
                points=[(x,562+236*sin((x-64)*pi/315+j*tau/3)+4*sin(x*.25+2*j)) for x in range(64,1540)]
                d.line(points,c,9)
                txt(d,1640,324+216*j,['LINE RMS','FREQUENCY','HARMONICS'][j],44,c)
                txt(d,1640,400+216*j,['478.9 V','60.0 Hz','0.32 %'][j],67)
            d.line((64,562,1540,562),chalk,2)
        else:
            for j,t in enumerate(tubes):
                x=398+j*625
                for q,val in enumerate(t['start'][1:]):
                    r=193-42*q
                    d.ellipse((x-r,470-r,x+r,470+r),outline=slate,width=23)
                    d.arc((x-r,470-r,x+r,470+r),135,135+val,[cyan,amber,'#74ffbe'][q],23)
                txt(d,x,470,f'M2.{j+1}',53,a='mm')
                txt(d,x,727,t['name'],56,cyan,'msyhbd.ttc','mm')
                txt(d,x,820,' / '.join(str(n) for n in t['order']),44,a='mm')
                txt(d,x,893,'LAMP   '+str(t['start'][0])+' mm',38,amber,a='mm')
        for j,(name,val) in enumerate([('NET','SYNC'),('DC','48.9 V'),('UPS','94.7 %'),('LINK','M2-1')]):
            x=64+j*492
            d.rectangle((x,975,x+442,1100),'#102d3e')
            txt(d,x+24,1039,name,47,cyan)
            txt(d,x+416,1039,val,53,a='rm')
        im=aa(im)
        bake('HubScope'+str(i+1),im,rough=.24,metal=.08,height=Image.new('L',im.size,128),emit=im)
def card(bake):
    # QR v1-L encodes ARES07/M3/4281.
    rows='111111100010101111111 100000100000101000001 101110101010001011101 101110100000101011101 101110100100101011101 100000100111001000001 111111101010101111111 000000001010000000000 111011111010111000100 111100011000101101000 101111111010111110011 001110010101010010000 010110110010010100101 000000001110110110010 111111101110110011111 100000101001110010011 101110101100100111110 101110100110101011010 101110101000110011001 100000101111010101010 111111101111110011011'.split()
    im=Image.new('RGB',(1024,1024),'#ccd6d4');d=ImageDraw.Draw(im)
    for j in range(2):
        y=512*j
        for x in range(-320,1024,11):
            d.line([(x+z*.64+15*sin(.1*z+.02*x),y+z) for z in range(512)],'#b8c9c8',1)
        d.rectangle((0,y,1024,y+94),night)
        txt(d,287,y+49,'ARES-07 / SEC-M3',52,amber,'arialbd.ttf')
        txt(d,953,y+49,'07',70,cyan,'arialbd.ttf','mm')
        d.polygon([(56,y+70),(98,y+17),(126,y+56),(108,y+56),(98,y+45),(76,y+70)],chalk)
        d.polygon([(106,y+70),(133,y+70),(177,y+30),(150,y+30)],amber)
        d.rectangle((0,y+430,1024,y+511),'#e65b23')
        txt(d,44,y+470,['STAFF   /   SYSTEMS ENGINEER','RETURN TO M3 SECURITY OFFICE'][j],43)
        for x in range(793,1012,32):d.polygon([(x,y+445),(x+15,y+445),(x-14,y+496),(x-29,y+496)],chalk)
    d.rounded_rectangle((48,120,326,404),16,slate)
    for y in range(149,394,29):d.line((62,y,308,y),'#466377',1)
    d.ellipse((116,152,253,284),night)
    d.polygon([(119,200),(132,265),(146,281),(144,303),(72,334),(59,384),(315,384),(299,334),(225,305),(224,277),(247,257),(238,211),(214,200)],night)
    d.polygon([(140,305),(186,358),(223,305),(204,354),(185,370),(157,351)],amber)
    txt(d,357,151,'PERSONNEL 07-4281',35,slate)
    txt(d,357,221,'LIN YU',78,night,'arialbd.ttf')
    txt(d,357,298,'CLEARANCE    M3',37,night)
    txt(d,357,366,'HAB    /    HUB',36,slate)
    d.rectangle((718,117,1008,406),chalk)
    for j,row in enumerate(rows):
        for i,n in enumerate(row):
            if n=='1':d.rectangle((758+10*i,157+10*j,767+10*i,166+10*j),night)
    d.rectangle((0,642,1024,714),night)
    # Code 39, start/stop and employee number.
    x=60
    for code in [0x094,0x025,0x061,0x112,0x121,0x094]:
        for bit in range(9):
            width=24 if code&(256>>bit) else 10
            if bit%2==0:d.rectangle((x,747,x+width-1,862),night)
            x+=width
        x+=10
    txt(d,64,904,'*  4  2  8  1  *     /    PRINT   REV  02',32,night)
    rng=random.Random(71)
    wear=Image.new('L',im.size);ink=ImageDraw.Draw(wear)
    for _ in range(480):
        x=rng.randrange(1024);y=rng.randrange(1024)
        ink.line((x,y,x+rng.randint(3,65),y+rng.randint(-12,8)),rng.randrange(7,91),1)
    im.paste('#b3a190',(0,0,1024,1024),wear)
    bake('EmployeeID',im,rough=Image.eval(wear,lambda v:76+v),metal=.18,height=wear,strength=.58)
def instruments(bake):
    im=Image.new('RGB',(2048,2048),'#162634');d=ImageDraw.Draw(im)
    for r,c,w in [(1013,slate,8),(976,chalk,9),(749,slate,6)]:
        d.ellipse((1024-r,1024-r,1024+r,1024+r),outline=c,width=w)
    def at(a,r):
        t=radians(a-135)
        return 1024+r*sin(t),1024-r*cos(t)
    for a in range(271):
        c=amber if a%135==0 else cyan if a%45==0 else chalk
        d.line([at(a,976),at(a,889 if a%15==0 else 921 if a%5==0 else 949)],c,9 if a%5==0 else 4)
        if not a%15:txt(d,*at(a,827),str(a)+'\xb0',47,c,a='mm')
    txt(d,1024,1829,'M2   /   CAM',62,amber,a='mm')
    txt(d,1024,1906,'1.075     |     1:1',39,a='mm')
    bake('CamDial',aa(im),rough=.32,metal=.65,strength=.68)
    im=Image.new('RGB',(2048,1024),night);d=ImageDraw.Draw(im)
    txt(d,110,136,'ARES 07   /   LAMP TRAVEL',106,cyan)
    txt(d,1930,136,'mm',124,amber,a='rm')
    for i in range(91):
        x=124+20*i
        d.line((x,974,x,626 if i%10==0 or i==45 else 721 if i%5==0 else 851),amber if i==45 else chalk,10 if i%5==0 else 6)
        if i%10==0 or i==45:txt(d,x,312 if i==45 else 483,90+i,86 if i==45 else 94,amber if i==45 else chalk,a='mm')
    bake('LampVernier',aa(im),rough=.36,metal=.59,strength=.53)
    im=Image.new('RGB',(1820,700),'#1a2a37');d=ImageDraw.Draw(im)
    for j,row in enumerate(['ESC 1 2 3 4 5 6 7 8 9 0 - DEL','TAB Q W E R T Y U I O P [ ]','CAP A S D F G H J K L ; : RET','SFT Z X C V B N M , . / UP FN','CTL ALT M1 M2 M3 SET SYS LCK RUN END < DN >']):
        for i,key in enumerate(row.split()):
            x=140*i;y=140*j
            d.rounded_rectangle((x+2,y+2,x+137,y+137),20,('#e76420' if key in ['ESC','RET','RUN'] else slate if j==4 or i==0 else night),'#6f7c86',4)
            txt(d,x+69,y+68,key,68 if len(key)==1 else 45,chalk,a='mm')
            if len(key)==1:txt(d,x+91,y+109,str(13*j+i).zfill(2),22,cyan)
    bake('ConsoleKeys',aa(im),rough=.43,metal=.29,strength=.65)
    im=Image.new('RGB',(2048,2048),night);d=ImageDraw.Draw(im)
    for j,s in enumerate(('SEC-M3    /    INSERT   ID','MAIN   /    480 V    DC','FIBRE     A     B     C',' 0    15    30    45    60   75   90 ')):
        y=j*512
        d.rounded_rectangle((20,y+24,2028,y+485),54,slate,amber if j==1 else '#85a5be',11)
        txt(d,1024,y+219,s,129 if j<3 else 91,amber if j==1 else chalk,a='mm')
        for i in range(91):
            x=125+20*i
            d.line((x,y+449,x,y+(320 if not i%15 else 371 if not i%5 else 420)),chalk,9)
    bake('DeskControl',aa(im),rough=.34,metal=.58,strength=.8)
    im=Image.new('RGB',(1024,1024),'#99320b');d=ImageDraw.Draw(im)
    for j in range(-1024,1024,60):
        for k in (-1,1):
            p=1024 if k<0 else 0
            d.line((j,p,j+1024,1024-p),'#ff9737',32)
            d.line((j+5,p,j+1029,1024-p),'#ee5710',21)
    bake('Grip',im,rough=.51,metal=.36,strength=2.1)
def habitat(bake):
    rng=np.random.default_rng(570)
    def noise(n):
        return np.asarray(Image.fromarray(rng.normal(0,1,(n,n)).astype('f')).resize((1024,1024),Image.Resampling.BICUBIC))
    soil=noise(512)*6+noise(140)*12+noise(48)*4+noise(16)*5
    rgb=np.dstack([53+soil,31+.74*soil,20+.56*soil])
    bake('Loam',Image.fromarray(rgb.clip(0,255).astype('uint8')),rough=np.clip(169-soil,0,255),metal=.015,height=np.clip(100+soil*2,0,255),strength=1.7)
    yy,xx=np.mgrid[0:1:1024j,0:1:1024j];x=abs((xx*3)%1-.5)
    col=np.array([(71,120,39),(102,149,53),(34,92,55)])[np.minimum(2,(xx*3).astype('i'))]
    veins=yy+.17*x**.76+noise(25)*.002
    ridge=(np.maximum(np.cos(veins*tau*20),0)**11)
    stem=np.exp(-(x/.016)**2)
    n=noise(184)*2+noise(19)*3+noise(1024)*3
    a=58*stem+27*ridge+9*np.cos(veins*tau*101)+12*np.cos(x*tau*3)+n-yy*32
    im=Image.fromarray(np.clip(col+np.dstack([a,a,.55*a]),0,255).astype('uint8'))
    bake('LeafAtlas',im,rough=np.clip(121-.5*a,38,161),metal=.01,height=np.clip(114+80*stem+32*ridge+n,0,255),strength=1.25)
def surface(baker):
    # Dielectric and conductive coatings age independently of printed or glowing content.
    rng=np.random.default_rng(17901)
    y,x=np.indices((1024,1024),dtype='f')
    def field(n):
        return np.asarray(Image.fromarray(rng.standard_normal((n,n),dtype=np.float32)).resize((1024,1024),Image.Resampling.BICUBIC))
    def bake(name,image,rough,metal,height=None,emit=None,strength=2):
        screen=name.startswith(('Decoder','HubScope'))
        glass=name.startswith('Etch')
        organic=name in ('Loam','LeafAtlas')
        value=np.array(image.convert('L'),'f')
        fine=field(1024)
        variation=.54*field(124)+.46*field(29)+.52*field(450)
        if height is None:height=np.asarray(image.convert('L').filter(ImageFilter.GaussianBlur(.78)),'f')*.29
        else:height=np.asarray(height,'f')
        h=height+.79*fine
        r=(255*rough if np.isscalar(rough) else np.asarray(rough,'f'))+2*fine+4.5*variation
        m=255*metal+(.9 if glass or organic or screen else 4.5)*variation
        if screen:
            circle=name.startswith('Decoder')
            edge=512-np.hypot(x-511.5,y-511.5) if circle else np.minimum.reduce([x,1023-x,y,1023-y])
            lip=np.clip((9-edge)*.11,0,1)
            mask=Image.new('L',image.size);d=ImageDraw.Draw(mask)
            for j in range(155):
                a,b=rng.integers(2,1022,2);dx,dy=rng.normal([18,7],[11,8])
                d.line((a,b,a+dx,b+dy),int(rng.integers(19,170)),1)
            scratches=np.asarray(mask.filter(ImageFilter.GaussianBlur(.52)),'f')/255
            h=h-13*lip-30*scratches
            r+=11*lip+40*scratches
            m=m+16*lip-7*scratches
            # One partial thumb print at the service edge, only present in roughness.
            s=np.hypot((x-rng.uniform(540,773))*.85,y-rng.uniform(712,815))
            r+=np.exp(-(s/51)**2)*(12+5*np.sin(s*1.8+variation))
        elif glass:
            m=m+value*.076
        elif not organic:
            ink=np.clip((value-86)*.009,0,1)
            m=m*(1-.58*ink)+fine*1.4
            r+=ink*18
        else:
            m=m*.21
        baker(name,image,rough=r,metal=m,height=h,emit=emit,strength=strength)
    return bake

def build():
    from paint3 import bake
    bake=surface(bake)
    card(bake);screens(bake);instruments(bake);optics(bake);habitat(bake)
