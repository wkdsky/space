"""Tileable material channels, laser printing, dry transfer and arc damage for R3.1."""
from math import tau, cos, sin
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import gaussian_filter, map_coordinates
from paint3 import bake, field, pixels, flush, tex


def sat(a):
    return np.clip(a, 0, 1)


def rgb(v):
    return np.asarray(v, 'f')


def text(draw, x, y, label, size, color, family='bahnschrift.ttf'):
    font = ImageFont.truetype('C:/Windows/Fonts/' + family, size)
    draw.text((x,y), label, font=font, anchor='mm', fill=color)


def scratches(n, seed, count):
    rng = np.random.default_rng(seed)
    img = Image.new('L', (n,n))
    d = ImageDraw.Draw(img)
    for i in range(count):
        x,y = rng.uniform(0,n,2)
        theta = rng.normal(.16,.48)
        l = 8 + min(200,rng.exponential(27))
        for j in range(rng.integers(1,5)):
            l *= rng.uniform(.65,1.14)
            y += rng.uniform(1,4)
            d.line((x,y,x+cos(theta)*l,y+sin(theta)*l),int(rng.uniform(45,244)))
    return gaussian_filter(np.asarray(img,'f')/255,.55,mode='wrap')


def ceramic():
    n=2048
    y,x=np.indices((n,n),dtype='f')
    noise=field(n,281)
    # Fired panels alternate the mineral tint of their glaze. Rounded corners
    # use a signed distance so the seam, chamfer, dirt and AO share a profile.
    u=abs((x+.5)%1024-512)-494
    v=abs((y+.5)%1024-512)-494
    d=18-np.hypot(np.maximum(u,0),np.maximum(v,0))-np.minimum(np.maximum(u,v),0)
    panel=rgb([(232,229,220),(224,225,223),(227,229,226),(234,229,217)])[(x>=1024).astype(int)+2*(y>=1024)]
    grain=noise(n)
    glaze=noise(764)+.6*noise(420)+.21*noise(155)
    pits=sat((noise(1415)-1.95)*2)
    dragged=scratches(n,811,570)
    dirt=sat(.59+.20*noise(62)+.17*noise(225)+.17*grain)
    ao=np.exp(-np.maximum(0,d-6)/22)*dirt
    bevel=sat((d-2.3)/6)
    joint=sat(4.7-d)
    polished=np.exp(-((d-9.4)/2.8)**2)
    base=panel+(grain*2.6+glaze*2.7-12*pits-30*dragged+9*polished)[...,None]
    base-=ao[...,None]*rgb([31,39,46])
    base=base*(1-joint[...,None])+(rgb([72,76,76])+(grain*6+glaze*5)[...,None])*joint[...,None]
    rough=113+grain*6+glaze*8+ao*61+joint*40-polished*19+dragged*72+30*pits
    high=78+61*bevel-8*joint+1.3*grain+glaze*2.8-12*pits-18*dragged
    bake('Ceramic',base,rough,.015,high,strength=3.8)


def steel():
    n=2048
    noise=field(n,1283)
    fine=noise(n)
    long=noise(n,5)+.44*noise(n//3,2)
    short=noise(n,47)+.43*noise(n//2,104)
    wear=scratches(n,26,1650)
    brushed=.73*long+.53*short+.20*fine
    burnish=noise(38,22)+.45*noise(163,41)
    base=rgb([163,177,189])+(8*brushed+1.7*burnish+1.7*fine+wear*47)[...,None]
    metallic=220+brushed*11+wear*42-4.5*burnish
    rough=91+22*brushed+7*burnish-74*wear+2*fine
    bake('Steel',base,rough,metallic,110+brushed*7-36*wear+fine*1.2,strength=3.5)


def fabric():
    n=2048
    y,x=np.indices((n,n),dtype='f')
    noise=field(n,141)
    # Plain weave. The exposed warp/weft alternates at every crossing.
    u=(x+.65*noise(43,180))*.125
    v=(y+.65*noise(180,43))*.125
    warp=.5+.5*np.cos(u*tau)
    weft=.5+.5*np.cos(v*tau)
    over=.5+.5*np.cos(u*tau*.5)*np.cos(v*tau*.5)
    a=warp*(.36+.64*over)
    b=weft*(1-.64*over)
    twill=np.maximum(a,b)
    lint=noise(n)
    fiber=noise(350,n)*a+noise(n,350)*b
    yarn=noise(7,256)*a+noise(256,7)*b
    edge=abs(x+.5-1024+.7*noise(28))
    fold=np.exp(-(edge/12)**2)
    rail=abs(edge-21)
    hole=abs(y%44-22)
    stitch=sat(1.4-np.hypot(rail/5,hole/19))
    puncture=np.exp(-((rail/7)**2+((hole-17)/6)**2))
    base=rgb([41,51,60])+(29*twill+6*yarn+3*lint+6*fiber-21*fold-28*puncture)[...,None]
    base+=stitch[...,None]*rgb([85,79,67])
    h=81+twill*43+fiber*3+lint*2-58*fold+63*stitch-57*puncture
    bake('Fabric',base,223-27*twill-44*stitch+8*lint,0,h,strength=3.3)


def transfer():
    n=1024
    noise=field(n,111)
    rng=np.random.default_rng(773)
    y,x=np.indices((n,n),dtype='f')
    grain=noise(n)
    # Shared sweep curvature and a few crossing passes, each with its own
    # start point, pressure, fiber spacing and feathered lift at the end.
    film=np.zeros_like(x)
    for i,(cx,cy,length,width,slope,bend) in enumerate([
        (458,509,413,77,-.045,122),(487,572,371,44,.028,90),
        (427,472,333,28,-.042,144),(556,463,382,20,-.11,170),
        (367,559,197,31,-.19,-24)]):
        u=(x-cx)/length
        v=y-cy-bend*u*u-slope*(x-cx)-7*np.sin(x*.015+i)-1.6*noise(21)
        fibers=map_coordinates(noise(n,6),[v+512,x],order=1,mode='wrap')
        streaks=map_coordinates(noise(125,4),[v+512,x],order=1,mode='wrap')
        shape=np.exp(-(v/width)**2)*sat((1-abs(u)+streaks*.086+fibers*.054)*3)
        film+=shape*sat(.38+fibers*.23+streaks*.21+grain*.1)
    film*=sat(.73+noise(19)*.17+noise(103)*.14+grain*.08)
    film=1-np.exp(-film*.69)
    specks=Image.new('L',(n,n))
    d=ImageDraw.Draw(specks)
    for j in range(420):
        xx,yy=rng.normal((354,515),(96,72))
        r=rng.uniform(.4,2.3)
        d.ellipse((xx-r,yy-r,xx+2*r,yy+r),int(rng.uniform(9,65)))
    alpha=np.minimum(112,film*208+gaussian_filter(np.array(specks,'f'),.64))
    tint=rgb([100,18,22])+(3*grain+3*noise(100)-8*film)[...,None]
    base=Image.fromarray(pixels(np.dstack((tint,alpha))))
    bake('WipedBloodDecal',base,177-26*film+6*grain,0,122+film*9,strength=1.7)


def manuals():
    titles = ('PROJECT HAIL DUST', 'TWO-BODY PROBLEM', 'RENDEZVOUS WITH PHOBOS',
              '2009: A DUST ODYSSEY', 'BRAVE NEW DOME', 'WALDEN ON MARS',
              'FOUNDATION VII', 'DO SHEEP DREAM?')
    colors = ['#994f39','#253d50','#c6b395','#58666b','#7d393d','#446256','#d2a463','#453952']
    im = Image.new('RGB', (2048,2048))
    rng = np.random.default_rng(731)
    for i, title in enumerate(titles):
        # Paperbacks are about four times as tall as they are wide in the shelf UVs.
        page = Image.new('RGB',(2048,512),colors[i])
        d = ImageDraw.Draw(page)
        ink = '#222932' if i in (2,6) else '#f8ecd6'
        foil = '#e2b16f' if i not in (2,6) else '#82422e'
        for x in (223,1794):
            d.line((x,73,x,439),foil,6)
            d.line((x+13,73,x+13,439),foil,2)
        text(d,130,258,'%02d'%(i+1),90,ink)
        family = ['georgiab.ttf','bahnschrift.ttf','timesbd.ttf'][i%3]
        font = ImageFont.truetype('C:/Windows/Fonts/'+family,137)
        width = font.getlength(title)
        font = ImageFont.truetype('C:/Windows/Fonts/'+family,int(137*min(1,1460/width)))
        d.text((1017,253),title,ink,font=font,anchor='mm')
        d.rounded_rectangle((1853,186,1991,326),9,foil)
        d.ellipse((1882,216,1962,296),outline=colors[i],width=7)
        d.line((1870,282,1974,230),colors[i],8)
        for j in range(32):
            y = rng.choice([rng.integers(8,44),rng.integers(465,504)])
            x = rng.integers(2048)
            d.line((x,y,x+rng.integers(8,102),y+rng.integers(-4,5)),foil,2)
        y,x = np.indices((512,2048),dtype='f')
        fold = abs(y-(44+i*2+np.sin(x*.008)*3))
        grain = rng.normal(0,3,x.shape)+10*np.exp(-fold/4)-21*np.exp(-abs(fold-6)/3)
        shade = .74+.26*np.sin(y*np.pi/512)**.55-.54*np.exp(-np.minimum(y,511-y)/6)
        paper = Image.fromarray(pixels(np.asarray(page)*shade[...,None]+grain[...,None]))
        im.paste(paper.transpose(Image.Transpose.ROTATE_270).resize((256,2048),Image.Resampling.LANCZOS),(i*256,0))
    bake('HabManuals',im,rough=.72,metal=.008,strength=.29)


def cabinet_ids():
    # UV0 is in two halves: interior headers above, door transfers below.
    im=Image.new('RGB',(2048,2048),'#e6e6da')
    for i,accent in enumerate(('#ff8237','#539ce4','#f8c62c')):
        for j in range(2):
            for inside in (True,False):
                w,h=(2160,340) if inside else (1174,340)
                panel=Image.new('RGB',(w,h),accent if inside else '#e6e6da')
                d=ImageDraw.Draw(panel)
                x=80
                if inside:
                    for k in range(3):
                        x=112+k*96
                        for x0 in (x,w-x-50):
                            d.polygon([(x0,260),(x0+51,260),(x0+100,80),(x0+49,80)],'#203243')
                else:
                    d.rectangle((47,33,93,h-33),accent)
                text(d,w//2,h//2+8,'ABC'[i]+' / 0'+str(j+1),264 if inside else 246,'#112235')
                y=1024*int(not inside)
                y0=y+round(i*1024/3);y1=y+round((i+1)*1024/3)
                im.paste(panel.resize((1024,y1-y0),Image.Resampling.LANCZOS),(j*1024,y0))
    grain=field(2048,55)(2048)
    bake('CombinerID',np.array(im,'f')+grain[...,None]*1.3,144+grain*4,.06,height=127+grain*.3,strength=.31)

def codes():
    im=Image.new('RGB',(1024,1024),'#1c2832')
    d=ImageDraw.Draw(im)
    ink='#18232e'
    for j in range(2):
        y=j*512
        d.rounded_rectangle((6,y+6,1018,y+182),16,'#ffb726')
        text(d,512,y+99,'C / 0'+str(j+1),123,ink)
        d.rounded_rectangle((6,y+208,1018,y+506),16,'#e2e2d7')
        d.rectangle((36,y+239,71,y+476),'#eda61a')
        text(d,527,y+367,'C  /  0'+str(j+1),232,ink)
    grain=field(1024,55)(1024)
    bake('CombinerID',np.array(im,'f')+grain[...,None]*3,122+grain*8,.18,strength=.75)


def probe():
    from labtex3 import Art, vent, foil, ink, slate, steel, ice, amber, paper
    a=Art('#a7b4ba')
    for s in [-1,1]:
        for i in range(4):
            a.path([(512+s*(423-42*i),4),(512+s*(394-42*i),293),(512+s*(332-42*i),370)],slate,6)
        a.path([(512+s*112,1),(512+s*57,318),(512,509)],'#657178',6)
    a.box(170,64,379,146,ink,12)
    a.txt(186,106,'Ti  /  06',37,paper)
    a.box(618,80,833,119,'#ea7239',9)
    a.box(0,511,1023,540,'#b8c8cc')
    # Handle face: chemical-etched silver letters, acoustic mesh and LED seat.
    a.box(0,541,466,1023,'#202e37',16,steel,6)
    a.box(16,557,450,1007,None,9,'#4c606a',2)
    a.txt(43,616,'INDUCT / PX-2',53,paper,'ARIALNB.TTF')
    a.path([(44,665),(418,665)],amber,4)
    a.txt(46,716,'MHz  36.0',49,ice)
    a.box(40,790,281,959,ink,19,'#53636a',4)
    for j in range(7):
        for i in range(10-j%2):
            x=62+22*i+11*(j%2)
            y=814+20*j
            a.oval(x,y+1,8,8,'#495960')
            a.oval(x,y-1,7,7,'#03080d')
    a.oval(361,875,66,62,ink,'#768894',3)
    a.oval(361,875,38,35,'#29e578')
    for j in range(36):
        a.box(479,548+j*13,714,560+j*13,'#bd652e',3,'#743821',2)
        a.path([(480,552+j*13),(713,552+j*13)],'#ffcb93',2)
    a.box(726,541,1023,1023,'#111b23')
    for j in range(-10,33):
        for s in (-1,1):
            lo=max(0,(-j*18) if s>0 else j*18-474)
            hi=min(254,474-j*18 if s>0 else j*18)
            if lo<hi:
                a.path([(727+t*296/254,549+j*18+t*s) for t in (lo,hi)],'#42525b',4)
    foil(a,'ProbeSpade',np.random.default_rng(941))

def burnt():
    from labtex3 import Art, vent, ink, slate, steel, paper, gold
    # Paint a replacement chassis directly on the production UV layout.
    a=Art('#787f83')
    a.box(14,12,1009,759,slate,28,ink,6)
    a.box(26,30,998,751,None,23,steel,2)
    a.box(91,76,934,452,'#1b2933',28,'#5a6a70',4)
    for j in range(12):
        vent(a,530,105+27*j,365,16)
    a.box(113,107,500,418,paper,13)
    a.box(113,107,500,244,'#ec6f30',8)
    a.txt(166,176,'MC-12',85,ink,'bahnschrift.ttf')
    a.txt(155,330,'1200 V',91,ink,'bahnschrift.ttf')
    a.box(62,478,955,665,'#0d1821',14)
    for x,c in [(24,'#dc7032'),(948,'#277dd3')]:
        a.box(x,148,x+48,426,c,9)
    for x in [62,957]:
        for y in (70,710):
            a.oval(x,y,23,23,ink)
            a.oval(x,y,19,19,steel,ink)
            a.path([(x-11,y+9),(x+11,y-9)],ink,5)
    for j in range(9):
        x=394+j*29
        a.tri([(x,688),(x+17,688),(x+3,729),(x-14,729)],gold)
    n=1024
    noise=field(n,819)
    y,x=np.indices((n,n),dtype='f')
    fine=noise(n)
    cloud=noise(12)+.5*noise(30)+.21*noise(72)
    ash=noise(110)+.67*noise(272)+.56*noise(554)+.25*fine
    oxide=sat((abs(noise(103))+.42*abs(noise(269))+.12*ash-.89)*1.7)
    blisters=sat((noise(247)+.3*noise(88)+.13*fine-1.23)*2)
    heat=np.exp(-((x-705)/318)**2-((y-278)/231)**2)
    soot=sat(.25+1.51*heat+.14*cloud+.055*ash+.03*fine)
    slag=sat(heat*1.7-.24+cloud*.08)
    pits=blisters*slag
    carbon=rgb([26,24,22])+(ash*4+fine*2+9*cloud+oxide*28-pits*12)[...,None]
    chassis=np.asarray(a.rgb(),'f')+(fine*2+noise(1024,12)*4)[...,None]
    grey=chassis.mean(2)
    base=chassis*(1-soot[...,None])+carbon*soot[...,None]
    rough=99+soot*112+fine*9+ash*6-oxide*slag*93
    metallic=154*(1-soot)+oxide*slag*149
    h=78+grey*.16+ash*2+fine+slag*(oxide*44+ash*6)-pits*39
    # Intermittent pinpoints below the vent lips, occluded by the lifted fins.
    slot=sat((6-abs((y-113+13.5)%27-13.5))*.6)*((x>535)&(x<885)&(y>104)&(y<421))
    embers=slot*heat*sat(1.1*noise(61,31)+.32*ash-.26)
    glow=embers[...,None]*rgb([183,52,9])
    base+=glow*.53
    h-=slot*18
    # U wraps the handle, V runs along it. Knurl peaks retain traces of orange.
    grip=(y>=775)&(y<914)
    u=x*(tau*19/n)
    v=(y-783)*(tau*47/118)
    ridges=(1-np.cos(u+v))*(1-np.cos(u-v))*.25
    smoke=sat(.27+.69*np.exp(-((y-864)/28)**2)+.15*cloud+.12*ash-.25*ridges)
    rubber=rgb([213,88,26])+(ridges*33+fine*4)[...,None]
    base[grip]=(rubber*(1-smoke[...,None])+carbon*smoke[...,None])[grip]
    h[grip]=(106+53*ridges+ash*4+fine*2)[grip]
    rough[grip]=(127+82*smoke+11*ash-46*ridges)[grip]
    metallic[grip]=7
    # The final horizontal strip is reserved for the heat-buckled fin faces.
    fin=y>=914
    base[fin]=(carbon+rgb([8,9,10])+oxide[...,None]*33)[fin]
    h[fin]=(124+oxide*44+ash*6-blisters*38)[fin]
    rough[fin]=(187+ash*13-oxide*83)[fin]
    metallic[fin]=(48+oxide*156)[fin]
    bake('CoreBurnt',base,rough,metallic,h,emit=glow,strength=3.2)


def paint():
    assert tex.parent.name=='R3_1', 'Call the R3.1 entry point'
    for generate in (ceramic, steel, fabric, transfer, manuals, codes, probe, burnt):
        generate()
    flush()
