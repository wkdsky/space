'''ARES-07 Xenobiology / non-destructive CPU texture bakes.'''
from PIL import Image, ImageDraw, ImageFont, ImageFilter
from functools import lru_cache
from math import *
import numpy as np

N=1024
A=2
ice='#a5f6eb'
ink='#101a26'
amber='#f69a46'
slate='#263c49'
steel='#9caeb3'
gold='#ffd282'
paper='#e0eeea'
keys=('B1','B2','B3','BM')
species=('BIOLOUSE','MANTIS','ICE GILL','THERMAL WORM')
Y,X=np.indices((N,N),dtype=np.float32)
def pix(a):
    return Image.fromarray(np.clip(a,0,255).astype('uint8'))
@lru_cache(None)
def font(size,face):
    return ImageFont.truetype('C:/Windows/Fonts/'+face,size*A)
class Art:
    def __init__(self,c):
        self.i=Image.new('RGB',(N*A,N*A),c)
        self.d=ImageDraw.Draw(self.i)
    def box(self,x,y,u,v,c,r=0,out=None,w=1):
        self.d.rounded_rectangle((x*A,y*A,u*A,v*A),r*A,c,out,w*A)
    def oval(self,x,y,w,h,c,out=None,k=1):
        self.d.ellipse(((x-w)*A,(y-h)*A,(x+w)*A,(y+h)*A),c,out,k*A)
    def path(self,pts,c,w=1):
        self.d.line([(x*A,y*A) for x,y in pts],c,w*A,joint='curve')
    def tri(self,pts,c):
        self.d.polygon([(x*A,y*A) for x,y in pts],c)
    def txt(self,x,y,s,sz,c=paper,f='consolab.ttf'):
        self.d.text((x*A,y*A),str(s),c,font(sz,f),anchor='lm')
    def rgb(self):
        return self.i.resize((N,N),Image.Resampling.LANCZOS)
def haze(r,n=15):
    return np.asarray(pix(128+r.normal(0,38,(n,n))).resize((N,N),Image.Resampling.BICUBIC),dtype='f')/38-3.36
def wear(r):
    m=Image.new('L',(N,N))
    d=ImageDraw.Draw(m)
    for i in range(840):
        a,b=r.uniform(0,N,2)
        t=r.normal(.19,.32)
        l=r.exponential(19)
        d.line((a,b,a+l*cos(t),b+l*sin(t)),int(r.uniform(21,206)),2 if i%17==0 else 1)
    return np.asarray(m.filter(ImageFilter.GaussianBlur(.44)),dtype='f')
def vent(a,x,y,w,h):
    a.box(x,y,x+w,y+h,ink,h/2,steel,1)
    a.box(x+4,y+2,x+w-4,y+h*.53,'#04091a',h/4)
def foil(a,name,r,burn=False):
    from paint3 import bake
    p=np.asarray(a.rgb(),dtype='f')
    dust=haze(r,25)+.36*haze(r,90)
    g=r.standard_normal((N,N),dtype='f')
    scratches=wear(r)
    brush=np.asarray(pix(g*40+127).resize((100,N)).resize((N,N)),dtype='f')-127
    p+=(dust*3+brush*.72+g*3.4+scratches*.46)[:,:,None]
    grey=np.mean(p,axis=2)
    h=92+.31*grey+.98*g+.24*brush-scratches*.45
    metal=np.where((p[:,:,0]-p[:,:,2])>60,83,np.where(grey<75,80,205))
    rough=111-.22*grey+9*dust+5*g+.45*brush-.25*scratches
    glow=np.zeros_like(p)
    if burn:
        cracks=Image.new('L',(N,N))
        d=ImageDraw.Draw(cracks)
        for k in range(43):
            a,b=r.normal(707,85),r.normal(298,64)
            theta=r.uniform(-pi,pi)
            for j in range(r.integers(5,25)):
                theta+=r.normal(0,.59)
                l=r.uniform(5,22)
                c,f=a+cos(theta)*l,b+sin(theta)*l
                d.line((a,b,c,f),255,max(1,6-j//3))
                a,b=c,f
        fault=np.asarray(cracks,dtype='f')/255
        f=np.sqrt((X-715)**2+1.55*(Y-285)**2)
        soot=np.clip(1.42-f*.0018+dust*.19+g*.033,.31,1)
        ash=21+g*6+7*dust+2*haze(r,100)
        p=p*(1-soot[:,:,None])+ash[:,:,None]*soot[:,:,None]
        glow=fault[:,:,None]*np.clip(1-f[:,:,None]/325,0,1)*np.array([210,40,10])
        p=p*(1-.83*fault[:,:,None])+glow*.55
        h-=fault*84+26*soot
        rough=rough*(1-soot)+soot*(211+14*dust+10*g)
        metal=metal*(1-soot)
    bake(name,pix(p),rough=pix(rough),metal=pix(metal),height=pix(h),emit=pix(glow) if burn else None,strength=2.8)

def cores(r,include_burnt=True):
    a=Art('#8b999f')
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
    for x,c in [(24,'#fc7f32'),(948,'#309bef')]:
        a.box(x,148,x+48,426,c,9)
    for x in [62,957]:
        for y in (70,710):
            a.oval(x,y,23,23,ink)
            a.oval(x,y,19,19,steel,ink)
            a.path([(x-11,y+9),(x+11,y-9)],ink,5)
    for k in range(9):
        x=394+k*29
        a.tri([(x,688),(x+17,688),(x+3,729),(x-14,729)],gold)
    a.box(0,778,1023,910,'#e76824')
    for j in range(40):
        x=j*27
        a.path([(x,790),(x-29,895)],'#7f321a',4)
        a.path([(x+3,790),(x-26,895)],'#f58d43',3)
    for j in range(25):
        x=8+41*j
        a.box(x,921,x+30,1014,slate,5,ink,4)
    foil(a,'CoreModule',r)
    if include_burnt:foil(a,'CoreBurnt',r,True)

def probe(r):
    a=Art('#a7b4ba')
    for s in [-1,1]:
        for i in range(4):
            a.path([(512+s*(423-42*i),4),(512+s*(394-42*i),293),(512+s*(332-42*i),370)],slate,6)
        a.path([(512+s*112,1),(512+s*57,318),(512,509)],'#657178',6)
    a.box(170,64,379,146,ink,12)
    a.txt(186,106,'Ti  /  06',37,paper)
    a.box(618,80,833,119,'#ea7239',9)
    a.box(0,541,466,1023,slate,18,steel,8)
    a.txt(79,597,'INDUCT  /  PX-2',43,ice)
    for j in range(7):
        vent(a,55,651+28*j,355,18)
    a.txt(54,917,'MHz',37,amber)
    a.txt(54,963,'36.0',35)
    for j in range(36):
        a.box(479,548+j*13,714,560+j*13,'#bd652e',3,'#743821',2)
        a.path([(480,552+j*13),(713,552+j*13)],'#ffcb93',2)
    blade=a.i.crop((0,0,1024*A,541*A))
    a.box(726,541,1023,1023,'#111b23')
    for j in range(-30,38):
        for s in (-1,1):
            a.path([(727,549+j*18),(1023,549+j*18+254*s)],'#42525b',4)
    a.i.paste(blade,(0,0))
    a.box(0,511,1023,540,'#b8c8cc')
    foil(a,'ProbeSpade',r)

def skins(r):
    from paint3 import bake
    for i,key in enumerate(keys):
        base,tip,glow=[((38,38,44),(162,114,88),(65,216,197)),
                       ((12,19,30),(83,83,122),(236,113,44)),
                       ((12,83,121),(207,251,253),(108,243,255)),
                       ((76,31,15),(239,161,65),(249,166,51))][i]
        v=Y/N*tau
        u=X/N*tau
        q=v*([3,2,5,7][i])+.52*np.cos(6*u)+.28*np.sin(11*u+2*v)
        d=haze(r,42)+.41*haze(r,96)
        grain=r.standard_normal((N,N),dtype='f')
        ridges=(.5+.5*np.sin(q+.14*d))**.5
        veins=(.5+.5*np.sin(14*u+1.34*np.sin(5*v+u)+.29*d))**16
        pits=(.5+.5*np.cos(31*u))**4*(.5+.5*np.sin(35*v+u*6))**6
        mix=np.clip(.29+.52*ridges-.20*veins+.12*d-.18*pits,0,1)[:,:,None]
        p=np.array(base)*(1-mix)+np.array(tip)*mix
        g=(.5+.5*np.cos(8*u+sin(i)))**14*(.5+.5*np.sin(q+.23))**12
        lum=np.clip(g+.09*veins+([.0,.0,.23,.0][i])*ridges,0,1)[:,:,None]*np.array(glow)
        p=p+lum*.69+grain[:,:,None]*5.6
        h=95+92*ridges-39*veins+9*d-31*pits+grain*2
        bake('Specimen'+key,pix(p),rough=pix(132-48*ridges+14*d+8*grain),metal=.07,height=pix(h),emit=pix(lum),strength=3.2)
    tags()

def tags():
    from paint3 import bake
    a=Art(ink)
    for i,k in enumerate(keys):
        y=256*i
        a.box(4,y+7,1019,y+248,'#122331',16,'#758891',3)
        for x in (58,943):a.box(x,y+51,x+23,y+204,[amber,steel,ice,gold][i],4)
        a.d.text((512*A,(y+128)*A),k,paper,font(205,'bahnschrift.ttf'),anchor='mm')
    bake('SpecimenTag',a.rgb(),rough=.39,metal=.58,emit=a.rgb())

def scans(r,include_guides=True):
    from paint3 import bake
    for k,key in enumerate(('GuideB1','GuideB2','GuideB3','Scope','RF','Strata')):
        if k<3 and not include_guides:continue
        a=Art('#081824')
        for i in range(20,1004,32):
            a.path([(i,96),(i,923)],'#19394a')
            a.path([(19,i+44),(1003,i+44)],'#19394a')
        a.box(13,17,1010,102,slate,12)
        a.txt(38,60,('','','','DSO','RF','BORE')[k],51)
        a.txt(520,60,('','','','20 ms','8.419 GHz','387.12 m')[k],41,ice)
        if k<3:
            a.txt(42,177,keys[k],101,ice,'arialbd.ttf')
            a.txt(220,178,species[k],61,paper,'bahnschrift.ttf')
            for j in (174,241,306):
                a.oval(356,551,j,j,None,'#275064',2)
            for j in range(72):
                t=tau*j/72
                a.path([(356+b*cos(t),551+b*sin(t)) for b in [305,316 if j%3 else 326]],steel,2)
            n=[11,8,19][k]
            for j in range(n):
                t=j/(n-1)
                cx=350+sin(t*pi*1.65)*[39,46,93][k]
                cy=312+481*t
                w=[89+34*sin(t*pi)-61*t,36+29*cos(2*pi*t),69-54*t][k]
                a.oval(cx,cy,w,53 if k==1 else 41,slate,ice,3)
                for u in (.75,.47,.21):
                    a.oval(cx,cy,u*w,51 if k==1 else 39,None,'#549aaa',2)
                for s in (-1,1):
                    if k==0 or (k==1 and j in (0,1,4,5)) or (k==2 and j<6):
                        arm=[(cx+s*w,cy),(cx+s*(w+35),cy+6),(cx+s*(w+92),cy+j*4-38),(cx+s*(w+135),cy+j*6+[56,132,4][k])]
                        a.path(arm,ice,4)
                        a.oval(*arm[2],6,6,amber)
                        if k==1:a.path([arm[-1],(cx+s*(w+80),cy+37)],gold,5)
                        if k==2:a.path([arm[-1],(cx+s*w,cy+13)],ice,2)
                if j%3==0:a.oval(cx,cy,9,9,amber)
            for j in range(125,901,7):
                a.path([(21,j),(659,j)],'#285261')
        elif k in [3,4]:
            for j,col in enumerate(['#64ffa4','#ffad4e']):
                y0=340+j*369
                a.txt(50,y0-162,('RMS  401 mV','TRIG  1.5 V','UPLINK  -37 dB','CARRIER  +4 dB')[j+2*(k-3)],36,col)
                pts=[]
                for i in range(932):
                    t=i*.025
                    f=(sin(1.6*t)+.27*sin(5*t+j))*sin(.41*t+j)*122 if k==3 else 86-190*abs(cos(t*.33+j))**36-32*r.random()
                    pts.append((i+46,y0+f+3*r.normal()))
                a.path(pts,'#164943',13)
                a.path(pts,col,4)
                a.path([(42,y0+153),(982,y0+153)],steel,2)
            a.path([(525,118),(525,903)],gold,2)
        else:
            for i in range(7):
                y0=137+108*i
                a.txt(50,y0+43,'%03d m'%(246+21*i),36,ice)
                for j in range(5):
                    a.box(211+66*j,y0,272+66*j,y0+103,[amber,slate,'#af7759','#e3cca7',steel][(j+i)%5])
                a.path([(572+j*4,y0+50+26*sin(.11*j+i)+6*r.normal()) for j in range(103)],ice,3)
        a=a.rgb()
        bake('Lab'+key,a,rough=.26,metal=.14,emit=a,height=Image.new('L',(1024,1024),122))

def guide_desk(triangles,bake):
    # Each side screen is 1.53 m wide. Precompensate for the square UVs.
    # The two half-width materials in the middle form one plan-view comparator.
    width,height=1440,1024
    accents=('#ffb07b','#f5e2a2','#72dcff','#ffa86e')
    def screen():
        out=Image.new('RGB',(width,height),'#051621')
        d=ImageDraw.Draw(out)
        for x in range(0,width,48):d.line((x,0,x,height),'#12303f',2)
        for y in range(0,height,48):d.line((0,y,width,y),'#12303f',2)
        return out
    def scan(im,i,x,y,r,top=False):
        d=ImageDraw.Draw(im)
        for radius in (r*.71,r,r+12):
            d.ellipse((x-radius,y-radius,x+radius,y+radius),outline='#28536a',width=3)
        for tick in range(48):
            a=tau*tick/48
            d.line([(x+t*cos(a),y+t*sin(a)) for t in (r+12,r+(29 if tick%4==0 else 20))],'#68a3b0',3)
        tri=triangles[keys[i]]
        uv=tri[:,:,[0,1 if top else 2]]*[1,-1]
        extent=np.ptp(uv,axis=(0,1)).max()
        factor=r*1.94/(1.16 if top else extent)
        uv=(uv-(uv.min((0,1))+uv.max((0,1)))*.5)*factor+[x,y]
        n=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
        n/=np.maximum(1e-12,np.linalg.norm(n,axis=1)[:,None])
        tint=np.array(list(bytes.fromhex(('77ebf7' if top or i==3 else accents[i][1:]))))
        light=np.clip(n@[-.43,-.5,.74],0,1)
        axis=2 if top else 1
        rim=(1-abs(n[:,axis]))**3
        rgb=np.clip(tint*(.24+.76*light+.44*rim)[:,None]+[0,14,22],0,255).astype('uint8')
        for k in np.argsort(tri[:,:,axis].mean(1)*(1 if top else -1)):
            d.polygon([tuple(q) for q in uv[k]],tuple(map(int,rgb[k])))
        for y0 in range(y-r,y+r,7):
            dx=int(sqrt(max(0,r*r-(y0-y)**2)))
            ImageDraw.Draw(im,'RGBA').line((x-dx,y0,x+dx,y0),(7,37,67,39))
    def store(key,img):
        img=img.resize((N,N),Image.Resampling.LANCZOS)
        bake('LabGuide'+key,img,rough=.31,metal=.08,height=Image.new('L',img.size,128),emit=img)
    middle=screen()
    for j,mat in enumerate(('B1','BM')):
        im=screen()
        d=ImageDraw.Draw(im)
        d.line((720,40,720,984),'#325b72',3)
        for k in range(2):
            i=2*j+k
            x=360+720*k
            accent=accents[i]
            d.rounded_rectangle((x-113,64,x+113,196),7,accent)
            d.text((x,129),keys[i],ink,font(56,'bahnschrift.ttf'),anchor='mm')
            d.text((x,906),species[i],paper,font(34,'bahnschrift.ttf'),anchor='mm')
            scan(im,i,x,523,281)
            scan(middle,i,360+j*720,258+k*508,211,True)
        store(mat,im)
    for j,key in enumerate(('B2','B3')):
        store(key,middle.crop((j*720,0,(j+1)*720,height)))

def build():
    r=np.random.default_rng(30127)
    cores(r)
    probe(r)
    skins(r)
    scans(r)
