"""Bake the shared B1 trim sheet from vector panel layouts, in linear masks and sRGB."""
from pathlib import Path
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter
import numpy as np

OUT = Path(__file__).resolve().parents[2] / "Saved/B1Workshop"
OUT.mkdir(parents=True, exist_ok=True)
rng = np.random.default_rng(5071)
N = 512
S = 488
base = Image.new("RGB", (4096,4096))
normals = Image.new("RGB", (2048,2048))
masks = Image.new("RGBA", (2048,2048))
# Roughness, metal, self illumination. AO comes from recessed panel edges.
inks = {
    'ice':('e4edf5',128,46,0), 'pearl':('b7cfde',120,74,0), 'ink':('202a35',128,65,0),
    'slate':('586d87',146,91,0), 'seal':('121920',194,6,0), 'steel':('9caaae',85,203,0),
    'blue':('337eb4',145,74,0), 'lagoon':('14adc2',101,42,36), 'bottle':('93451c',55,25,0),
    'jade':('42efd4',92,34,109), 'amber':('ff8b32',85,67,97),'sky':('73e3ff',71,22,125),
    'off':('121e2a',56,43,0), 'mist':('5c7a88',70,83,0), 'carbon':('313940',207,0,0),
    'brass':('df7130',106,173,0),'cold':('193f68',138,66,0),'clay':('6f4832',149,21,0)
}
tiles = """ice pearl ink slate seal steel blue lagoon
panel service darkpanel vent radiator tread rail hatch
console display keyboard off grip lock gauge micros
case tank sample chemical bluepanel cold door hood
deck drain wall strip ceiling marine ribs foam
carapace bone nodule gut bronze membrane claw nest
carbon fabric glass brass amber jade sky bottle
drawer pressure lid coolpanel duct bands grille dash""".split()
OUT.joinpath("tiles.txt").write_text(" ".join(tiles))
y,x=np.mgrid[0:S,0:S].astype('f')
def noise(s):
    z=gaussian_filter(rng.normal(size=(S,S)).astype('f'),s)
    return z/z.std()

def tile(name,idx):
    rgb = Image.new('RGB',(S,S))
    pack = Image.new('RGB',(S,S))
    high = Image.new('L',(S,S),128)
    d,p,h=map(ImageDraw.Draw,(rgb,pack,high))
    def draw(op,pts,c,z=128,**kw):
        col,*channels=inks[c]
        for pen,value in ((d,'#'+col),(p,tuple(channels)),(h,z)):
            getattr(pen,op)(pts,fill=value,**kw)
    def rect(a,b,c,e,k,z=128,r=0):
        draw("rounded_rectangle",(a,b,c,e),k,z,radius=r)
    def ring(cx,cy,r,k,z=128):
        draw("ellipse",(cx-r,cy-r,cx+r,cy+r),k,z)
    def line(points,k,z=128,w=2):
        draw('line',points,k,z,width=w)
    def bolts(a,b,r=6):
        for i in (a,S-a):
            for j in (b,S-b):
                ring(i,j,r+2,'seal',78);ring(i,j,r,'steel',126)
                line([(i-r+2,j+1),(i+r-2,j-1)],'ink',92)
    def label(a,b):
        rect(a,b,a+78,b+28,'pearl',130,2)
        for j in range(4,53,3):
            line([(a+j,b+5),(a+j,b+22)],'ink',130,int(rng.integers(1,4)))
        rect(a+59,b+6,a+71,b+21,'lagoon',130)
    def panel(k,pad=14):
        rect(pad-3,pad-3,S-pad+3,S-pad+3,'seal',62,22)
        rect(pad,pad,S-pad,S-pad,k,144,19)
        bolts(pad+20,pad+20)
    def slots(y0,y1,a,b,step=22):
        for j in range(y0,y1,step):
            rect(a,j,b,j+step//2,'seal',76,step//4)
            line([(a+8,j+step//2-1),(b-8,j+step//2-1)],'slate',100,2)
    k={'panel':'pearl','service':'pearl','darkpanel':'ink','bluepanel':'cold','vent':'slate',
       'wall':'steel','deck':'ink','coldpanel':'blue','coolpanel':'cold','glass':'mist',
       'carapace':'ink','bronze':'clay','bone':'ice','membrane':'clay','nodule':'amber',
       'gut':'bottle','nest':'clay','claw':'ink','case':'ice','sample':'pearl','tank':'ice',
       'chemical':'bottle','lid':'steel','drawer':'pearl','hatch':'steel','fabric':'carbon',
       'pressure':'blue','hood':'cold','ceiling':'ink','foam':'slate'}.get(name,name if name in inks else 'ink')
    rect(0,0,S,S,k)
    if name in ('panel','service','bluepanel','darkpanel','coolpanel','wall','deck','ceiling'):
        tone=dict(panel='ice',service='ice',darkpanel='slate',bluepanel='blue',coolpanel='blue',
                  wall='pearl',deck='slate',ceiling='pearl')[name]
        panel(tone)
        if name in ('service','coolpanel','wall'):
            label(56,415)
            slots(326,422,294,430,18)
            line([(13,110),(86,110),(115,81),(115,13)],'ink',69,4)
            line([(146,14),(146,93),(126,113),(126,232),(95,264),(13,264)],'slate',96,3)
            rect(363,48,425,65,'slate',85,5)
            for a in range(367,421,12):rect(a,52,a+5,60,'pearl',94)
        if name in ('bluepanel','panel','wall','darkpanel'):
            for flip in (0,1):
                corner=[(42,159),(42,66),(70,38),(175,38)]
                if flip:corner=[(488-x0,488-y0) for x0,y0 in corner]
                line(corner,'ink',79,6)
                line(corner[1:3],'sky' if name!='panel' else 'lagoon',135,5)
            if name in ('bluepanel','darkpanel'):
                rect(96,415,220,437,'ink',109,6)
                for j in range(6):rect(107+j*18,420,116+j*18,431,'sky' if j<4 else 'steel',144,2)
        if name=='wall':
            rect(14,125,474,194,'cold',119);rect(14,197,474,203,'lagoon',118)
            for j in range(3):
                draw('polygon',[(332+j*32,133),(345+j*32,133),(325+j*32,185),(312+j*32,185)],'pearl')
        if name in ('ceiling','deck'):
            for j in (71,417):
                for i in (68,386):rect(i,j,i+34,j+8,'seal',76,3)
            for a,b in [(0,0),(0,488),(488,0),(488,488)]:
                u,v=1-a/244,1-b/244
                line([(a+14*u,b+95*v),(a+59*u,b+95*v),(a+95*u,b+59*v),(a+95*u,b+14*v)],'ink',80,4)
            if name=='ceiling':
                rect(136,111,352,377,'slate',95,15)
                slots(128,370,152,336,26)
                for i in (57,426):rect(i,149,i+5,339,'sky',145,2)
            else:
                for i in (58,408):
                    for j in (53,431):rect(i,j,i+22,j+5,'lagoon',146,2)
    if name in ('vent','radiator','duct','drain'):
        panel('steel' if name=='vent' else 'ink',10)
        for a in (46,254):slots(58,440,a,a+184,24 if name!='drain' else 15)
        if name=='duct':rect(8,215,480,272,'slate',142);bolts(47,231)
    if name in ('tread','ribs','foam','grille'):
        for j in range(5,S,12 if name=='tread' else 24):
            for i in range(-8,S,24 if name=='foam' else 512):
                rect(i,j,i+(18 if name=='foam' else 504),j+(5 if name=='tread' else 14),'slate',150,4)
        if name=='grille':
            for i in range(0,S,28):rect(i,0,i+8,S,'steel',161)
    if name in ('bands','rail','strip','marine'):
        rect(0,55,S,433,'lagoon' if name=='marine' else 'slate',142)
        rect(0,109,S,369,'ink',65)
        if name=='bands':
            for j in range(-244,S,145):
                draw('polygon',[(j,110),(j+72,110),(j+224,369),(j+152,369)],'brass')
        else:
            rect(0,134,S,344,dict(strip='sky',marine='jade',rail='steel')[name],156)
            for j in range(0,S,121):line([(j,134),(j,344)],'pearl',98,5)
    if name in ('off','glass'):
        draw('polygon',[(0,0),(355,0),(50,488),(0,488)],'ink' if name=='off' else 'steel',128)
        line([(420,0),(115,488)],'slate' if name=='off' else 'pearl',128,3)
    if name in ('handle','grip','drawer','lock','pressure'):
        panel('blue' if name=='pressure' else 'ice' if name=='drawer' else 'steel')
        rect(94,56,394,203,'ink',67,22);rect(102,70,386,190,'seal',66,14)
        rect(99,63,389,125,'steel',195,12);rect(116,74,372,112,'slate',156,5)
        if name=='lock':
            rect(132,240,356,430,'ink',82,14)
            for j in range(3):
                for l in range(4):rect(153+l*48,267+j*43,186+l*48,297+j*43,'slate' if l!=3 else 'jade',138,4)
        if name=='pressure':label(56,411);rect(196,295,290,308,'jade',143,4)
    if name in ('hatch','lid','gauge'):
        for r,c,z in [(242,'ink',69),(227,'steel',164),(215,'seal',67),(209,'pearl',136),(155,'steel',79),(150,'ice',146),(54,'slate',67),(50,'steel',159),(24,'ink',128)]:
            ring(244,244,r,c,z)
        for a in np.arange(12)*np.pi/6:
            dx,dy=np.cos(a),np.sin(a)
            ring(244+186*dx,244+186*dy,7,'slate',88)
            line([(244+101*dx,244+101*dy),(244+137*dx,244+137*dy)],'brass' if name=='gauge' else 'pearl',104,6)
        if name=='gauge':line([(244,244),(319,174)],'amber',160,10)
    if name in ('keyboard','console','micros','dash','display'):
        panel('ink')
        if name in ('keyboard','micros'):
            for j in range(6):
                for i in range(14):
                    if j==5 and 3<i<10:continue
                    a,b=39+i*30,58+j*63
                    rect(a,b,a+26,b+52,'slate' if name=='keyboard' else 'steel',178,4)
                    rect(a+6,b+8,a+11,b+21,'pearl' if name=='keyboard' else 'ink',135,2)
            rect(158,373,335,425,'slate',180,4)
        else:
            for i in range(40,453,20):
                line([(i,42),(i,436)],'cold',126,1);line([(42,i),(436,i)],'cold',126,1)
            for i in range(5):
                rect(48,65+i*68,107,110+i*68,'sky' if i==1 else 'lagoon',148,6)
                rect(365,67+i*68,438,76+i*68,'pearl',128)
                rect(365,88+i*68,388+i*10,95+i*68,'amber' if i==3 else 'jade',128)
            for r in (88,99,110):d.arc((226-r,229-r,226+r,229+r),20,r*2+90,'#61d5d9',width=5)
            for j in range(24):
                a=146+j*8
                rect(a,421-int(36+24*np.sin(j*.53)),a+5,421,'sky',128)
            line([(128+i,228-42*np.cos(i*.07)*np.sin(i*.016)) for i in range(212)],'sky',128,4)
    if name in ('case','tank','sample','chemical','cold'):
        for a,b,c in [(0,38,'slate'),(64,76,'lagoon'),(359,392,'blue'),(435,475,'slate')]:
            rect(0,a,S,b,c,164)
        label(301,250)
        rect(75,141,209,269,'pearl',146,9);ring(142,198,42,'cold',117);ring(142,198,34,'steel',150)
        line([(123,198),(161,198)],'lagoon',127,6);line([(142,179),(142,217)],'lagoon',127,6)
    if name in ('door','hood'):
        panel('blue')
        if name=='door':
            rect(235,0,251,S,'seal',78);rect(64,61,188,168,'ink',67,14)
            rect(74,71,178,158,'mist',111,7);label(297,383)
            for i in (180,261):
                rect(i,202,i+46,311,'slate',159,5);rect(i+12,214,i+34,297,'seal',77,4)
        else:
            slots(74,413,40,144,30);slots(74,413,344,448,30)
            rect(166,87,322,266,'ink',78,15)
            rect(176,97,312,256,'cold',132,11)
            for i in range(7):
                height=(37,52,86,49,96,59,44)[i]
                rect(188+i*16,225-height,196+i*16,225,'amber' if i==4 else 'sky',144,2)
            rect(172,309,315,377,'slate',67,6);label(203,329)
            rect(45,444,443,455,'sky',159,4)
    a=np.array(rgb).astype('f')
    packed=np.array(pack).astype('f')
    z=np.array(high).astype('f')
    grain=noise(.44); clouds=noise(9); mottling=noise(2.6)
    edge=np.minimum.reduce([x,y,S-x,S-y])
    if name in ('carapace','bone','nodule','gut','membrane','claw','nest','bronze'):
        t=np.hypot(x-244,y-244)+clouds*5+mottling*2
        growth=np.sin(.26*t+clouds)
        a+=((clouds*10+mottling*8+growth*5)[...,None])
        z+=mottling*3+growth*3
        if name in ('gut','nest','nodule'):
            from scipy.spatial import cKDTree
            pts=rng.uniform(-100,590,(76,2))
            dd=cKDTree(pts).query(np.stack([x+clouds*2,y+noise(14)*4],axis=2),2)[0]
            rim=np.exp(-abs(dd[:,:,1]-dd[:,:,0])*.16)
            a[:]=a*(1-rim[:,:,None]*.59)+np.maximum(0,1-dd[:,:,:1]/58)*[64,48,34]
            z+=26-49*rim-dd[:,:,0]*.3
        else:
            lip=np.clip((45-edge+clouds*3)/35,0,1)
            a+=lip[:,:,None]*[74,47,26];z-=lip*30
            if name=='membrane':
                folds=np.sin(np.arctan2(y-240,x+50)*48)
                a+=folds[:,:,None]*24; z+=folds*11
        if name in ('carapace','claw','bronze'):
            a+=np.array([27,21,17])+np.maximum(0,12-edge[:,:,None])*np.array([4.3,2.8,1.7])
            packed[:,:,0]=98+mottling*8
        elif name=='gut':
            a+=np.array([48,16,12])
            packed[:,:,2]=np.clip(146-rim*122,0,255)
        elif name=='bone':
            a-=np.array([4,13,21])
            packed[:,:,2]=13
    elif name in ('fabric','carbon'):
        weave=4*np.sin((x+y)*1.3)+5*np.sin((x-y)*1.2)
        a+=weave[:,:,None];z+=weave
    elif name in ('steel','lid','rail','hatch'):
        a+=rng.normal(size=(S,1,1))*5
    wear=gaussian_filter(z,4)-z
    ao=255-np.maximum(wear,0)*1.45-22*np.exp(-edge/10)
    a+=((grain*1.65+clouds*1.5+mottling*1.2-wear*.47)[...,None])
    packed[:,:,0]+=grain*5+clouds*7
    z=gaussian_filter(z,1.25)+grain*.75
    gy,gx=np.gradient(z*.033)
    n=np.stack([-gx,-gy,np.ones_like(gx)],axis=2)
    n=n/np.linalg.norm(n,axis=2)[:,:,None]*127+128
    def write(dst,src,scale):
        im=Image.fromarray(np.pad(np.uint8(np.clip(src,0,255)),((12,12),(12,12),(0,0)),mode="edge"))
        if scale==2:
            # RGB and alpha are independent material channels.
            im=Image.merge(im.mode,[b.resize((256,256),Image.Resampling.LANCZOS) for b in im.split()])
        dst.paste(im,((idx%8)*N//scale,(idx//8)*N//scale))
    write(base,a,1);write(normals,n,2);write(masks,np.dstack((ao,packed)),2)

if __name__=="__main__":
    for i,t in enumerate(tiles):tile(t,i)
    for im,slot in ((base,'D'),(normals,'N'),(masks,'ORME')):
        im.save(OUT/('T_B1_'+slot+'.png'),compress_level=3)
