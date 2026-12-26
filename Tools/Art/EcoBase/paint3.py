import sys,io,math
from io3 import *
from PIL import Image,ImageDraw,ImageFont,ImageFilter
import numpy as np
from scipy.ndimage import gaussian_filter
pending={}
def pixels(a):return np.clip(np.rint(a),0,255).astype('uint8')
def bake(name,img,rough=.45,metal=.1,height=None,emit=None,strength=2):
    if not isinstance(img,Image.Image):img=Image.fromarray(pixels(img))
    n,m=img.size
    assert n==m and n in (1024,2048),(name,img.size)
    def scalar(a):
        if np.isscalar(a):return np.full((n,n),float(a)*255,'f')
        if isinstance(a,Image.Image):a=a.convert('L')
        a=np.asarray(a,'f')
        if a.ndim==3:a=a.mean(2)
        return np.broadcast_to(a,(n,n))
    def save(k,im):
        if not isinstance(im,Image.Image):im=Image.fromarray(pixels(im))
        assert im.size==img.size,(name,k,im.size)
        b=io.BytesIO();im.save(b,'PNG',compress_level=3)
        pending[tex/('T_Eco_'+name+k+'.png')]=b.getvalue()
    save('',img)
    L=scalar(img)
    h=scalar(height) if height is not None else gaussian_filter(L*.29,.78,mode='wrap')
    dx,dy=[(np.roll(h,-1,i)-np.roll(h,1,i))*strength/510 for i in (1,0)]
    v=127.49/np.sqrt(1+dx*dx+dy*dy)
    save('_Normal',np.stack([128-v*dx,128+v*dy,127.5+v],2))
    save('_Roughness',scalar(rough)+(128-L)*.088 if np.isscalar(rough) else scalar(rough))
    save('_Metallic',scalar(metal))
    if emit is not None:save('_Emissive',emit)
    print(name,n,flush=True)
def flush():
    with writing(pending):
        for p,b in pending.items():
            if not p.exists() or p.read_bytes()!=b:p.write_bytes(b)
    pending.clear()
def field(n,seed):
    rng=np.random.default_rng(seed)
    def noise(k,w=None):
        v=rng.standard_normal((k,w or k),dtype=np.float32)
        if n==k and not w:return v
        return np.array(Image.fromarray(v).resize((n,n),Image.Resampling.BICUBIC))
    return noise
def arch():
    for j,(name,rgb,r,m) in enumerate([
        ('Ceramic',(231,228,217),125,23),('Titanium',(196,167,133),86,218),
        ('Anodized',(65,77,87),110,131),('Composite',(142,153,160),128,78),
        ('Steel',(166,181,191),82,221),('Fabric',(54,63,69),205,0),('Linen',(207,201,181),206,0),
        ('Basalt',(124,65,43),217,9),('PV',(14,34,81),70,140),('Regolith',(167,93,60),224,1)]):
        n=2048 if j in (0,3,4,7,8,9) else 1024
        y,x=np.indices((n,n),dtype=np.float32);noise=field(n,j+57)
        fine=noise(n);cloud=noise(13)+.63*noise(37)+.44*noise(126)+.23*noise(367)
        h=112+2*fine+cloud;rough=r+5*fine+5*cloud;metal=np.full_like(x,m)
        a=np.array(rgb,'f')+(.95*cloud+1.7*fine)[:,:,None]
        def tint(mask,c):a[:]+=(np.array(c,'f')-a)*np.clip(mask[:,:,None],0,1)
        if j in (0,3):
            w=n//(2 if j==0 else 4)
            u=x%w;v=y%w;d=np.minimum(np.minimum(u,w-u),np.minimum(v,w-v))
            seam=np.clip((d-2)/6,0,1)
            tint((1-seam)*.88,(38,46,52));h+=44*seam;rough+=31*(1-seam)
            tint(.12*np.exp(-d/17),(123,99,79))
            if j==3:
                dot=np.hypot(u%16-8,v%16-8)
                h+=5*np.clip(4-dot,0,1);tint((dot<3)*.055,(38,49,63))
                rad=np.hypot(np.minimum(u,w-u)-27,np.minimum(v,w-v)-27)
                tint((rad<8)*.84,(62,71,76));h-=18*(rad<8);tint((rad<5)*1.,(130,145,150))
                stripe=(abs(y-70)<12)&(x>68)&(x<n-68)
                tint(stripe*1.,(235,159,48));tint((stripe&((x+y)%76<32)&(x<420))*1.,(42,47,53))
                tint(((abs(x-55)<3)&(y%512>80)&(y%512<432))*1.,(205,211,205))
            scratch=Image.new('L',(n,n));d0=ImageDraw.Draw(scratch);rnd=np.random.default_rng(j+22)
            for k in range(85):
                X,Y=rnd.integers(0,n,2);l=rnd.integers(12,145);sl=rnd.normal()*.42
                for z in range(8 if j else 2):
                    Y+=rnd.integers(1,6)
                    d0.line((X,Y,X+l*z/8,Y+sl*l*z/8),int(rnd.integers(20,180)),int(rnd.integers(1,4)))
            s=np.asarray(scratch.filter(ImageFilter.GaussianBlur(.67)),'f')/255
            h-=s*14;rough-=s*47;tint(s*(.44 if j else .16),(66,54,41))
        elif j in (1,2,4):
            streak=noise(n,13)+noise(n//3,6)*.39
            f=1 if j!=2 else .26
            a+=((streak*5+cloud*1.5)*f)[:,:,None];h+=streak*2.4*f;rough+=streak*14*f
            edge=np.exp(-np.minimum.reduce([x,n-x,y,n-y])/14)
            rough-=edge*26;a+=(edge*11)[:,:,None]
        elif j in (5,6):
            p=math.tau/8;weave=np.cos(p*x)*np.sin(p*y)+.7*np.cos(2*p*x)+.3*np.sin(p*y*2)+noise(90,450)*.43
            a+=(weave*8+cloud*2)[:,:,None];h+=weave*15;rough-=11*weave
        elif j in (7,9):
            fract=sum(abs(noise(2**k))*2**(-.36*(k-3)) for k in range(3,11))
            a+=((fract-2.6)*17+cloud*6+fine*5)[:,:,None];h+=fract*21+cloud*8+fine*3;rough+=cloud*8
            if j==9:
                a[:]=np.array([163,94,60])+(a-np.array([167,93,60]))*.38
                h[:]=112+(h-112)*.42
                tint(.06*np.sin(y*.13+cloud*.27+noise(8)*4),(230,169,102))
        elif j==8:
            u=(x+.5)*12/n%1;v=(y+.5)*18/n%1
            gap=(np.minimum(np.minimum(u,1-u),np.minimum(v,1-v))<.012)|(abs(u-.5)+abs(v-.5)>.926)
            a+=(6*noise(18,12)+2*cloud)[:,:,None]
            tint(np.clip(1.4-abs(v*16%1-.5)*7,0,1)*.41,(133,166,219))
            silver=np.clip(1.52-abs(u*4%1-.5)*28,0,1)
            tint(silver,(183,201,223));metal+=silver*70;h+=silver*12
            tint(gap*1.,(133,154,184));h-=gap*44;rough+=gap*38
            dirt=np.clip((.24+.064*cloud+.055*fine)*np.exp(-y/275),0,.68)
            tint(dirt,(190,107,49));rough+=dirt*119;metal-=dirt*91;rough+=22
        bake(name,a,rough,metal,h,strength=2.2 if j<7 else 3.)
def coating():
    noise=field(1024,65); h=noise(1024)*2+noise(58)*2+noise(15)
    a=np.repeat((243+h)[:,:,None],3,axis=2)
    bake('Coating',a,120+h*4,128+h,128+h,emit=a)
def equipment():
    n=1024;noise=field(n,343);wear=noise(n,11)*3+noise(n)*2+noise(23)*2
    for name in ['CombinerInterior','EDS']:
        im=Image.new('RGB',(n,n),(34,46,58))
        d=ImageDraw.Draw(im);yellow='#ffba32';white='#e4e9de';cyan='#8ae8e8';dark='#14212b'
        def text(x,y,s,size,c=white):d.text((x,y),s,fill=c,font=ImageFont.truetype('C:/Windows/Fonts/bahnschrift.ttf',size),anchor='mm')
        def warning(top):
            d.rectangle((0,top,1024,top+54),fill=yellow)
            for i in range(0,1030,82):d.polygon([(i,top),(i+37,top),(i+4,top+54),(i-33,top+54)],dark)
        if name=='EDS':
            for Y in (42,915):warning(Y)
            text(512,144,'ARES   /   SAFETY SYSTEMS     •     HV-07',39)
            text(512,322,'EDS',188);text(512,420,'CAPACITOR    /    DISCHARGE',50,yellow)
            for r in (216,223,243):d.ellipse((512-r,678-r,512+r,678+r),outline=yellow,width=4)
            for s in [-1,1]:
                for i in range(12):d.rectangle((471+s*372,520+i*27,552+s*372,533+i*27),fill=cyan if i<3 else '#637586')
            text(511,865,'PUSH   /   3 SEC',32)
        else:
            for i,k in enumerate('ABC'):
                Y=154*i
                d.rounded_rectangle((6,Y+6,1018,Y+148),14,fill=('#fa7633','#317bcb','#f3ba33')[i])
                text(244,Y+78,k+' / 01',131,dark);text(691,Y+51,'DC 1200 V   //   480 A',45,dark)
                text(691,Y+110,'PV     •     '+['NW','NE','SE'][i]+'      |     BUS   07',37,dark)
            warning(471);text(512,601,'PROBE  PORT',134,cyan)
            d.rectangle((0,690,1024,823),fill=yellow);text(552,761,'HIGH VOLTAGE     /    DC',65,dark)
            d.polygon([(38,796),(81,707),(124,796)],dark)
            d.polygon([(81,723),(64,760),(80,760),(73,784),(101,749),(86,749),(92,723)],yellow)
            text(515,903,'TRIP   /   RCD   •   TEST',79,'#ff7642');warning(970)
        base=np.array(im,'f')+wear[:,:,None];burn=np.array(im.convert('L'),'f')
        bake(name,base,112+wear*3-burn*.16,168-burn*.37,gaussian_filter(burn*.16,.8)+wear)
if __name__=='__main__':
    sys.modules['paint3']=sys.modules[__name__]
    for k in sys.argv[1:] or ['arch','equipment','coating','hubtex3','habtex3','labtex3']:
        if k in ('arch','equipment','coating'):globals()[k]()
        else:__import__(k).build()
        flush()
