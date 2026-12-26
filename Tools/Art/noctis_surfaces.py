"""Bake periodically wrapped DirectX maps. All dimensions below are texels."""
from pathlib import Path
import numpy as np
from PIL import Image

out = Path(__file__).resolve().parents[2]/'Saved/Noctis'
N = 2048
rng = np.random.default_rng(2375)
y,x = np.mgrid[:N,:N].astype('f')
tau = 2*np.pi

def noise(n,m=None):
    # Pad the periodic lattice before bicubic reconstruction.
    m = m or n
    a = np.pad(rng.normal(size=(m,n)).astype('f'),2,mode='wrap')
    return np.asarray(Image.fromarray(a).resize((N,N),Image.Resampling.BICUBIC,box=(2,2,n+2,m+2)))

def band(d,edge,feather=1):
    return np.clip(.5+(edge-d)/feather,0,1)

def bake(name,rgb,shade,h,ao,r,m,emit=0):
    dx,dy = [(np.roll(h,1,i)-np.roll(h,-1,i))*.5 for i in (1,0)]
    inv = 1/np.sqrt(1+dx*dx+dy*dy)
    def save(key,*channels):
        image = np.stack([np.broadcast_to(c,x.shape) for c in channels],-1)
        Image.fromarray((np.clip(image,0,1)*255+.5).astype('uint8')).save(out/f'T_Noctis_{name}_{key}.png',compress_level=2)
    save('BaseColor',*(shade*c/255 for c in rgb))
    save('Normal',.5+.5*dx*inv,.5+.5*dy*inv,.5+.5*inv)
    save('ORM',ao,r,m)
    save('EmissiveMask',emit,emit,emit)

def rock():
    bedding = y+26*noise(4,3)+9*noise(8,6)+3*noise(24)+.85*noise(120)
    grain = noise(22,95)*.6+noise(120,360)*.33+noise(512)*.16+fine*.07
    phase = tau*bedding/N
    fleck = noise(14)+.55*noise(38)+.35*noise(150)+.17*noise(670)
    strata = .6*np.sin(phase*5+.5*noise(5))+.38*np.sin(phase*13)+.15*np.sin(phase*77)
    seam = band(abs(np.sin(phase*9+.65*np.sin(phase*7))),.092,.13)
    split = band(abs(noise(8,5)+.1*grain),.035,.052)*band(noise(9),-.12,.4)
    crevice = np.maximum(seam*band(noise(8,24),-.08,1.1),split)
    h = 8*strata+2*grain-2.75*crevice+noise(64)*2.15+fleck*2.3
    tint = 1+.082*strata+.057*grain+.082*fleck+.051*noise(7)-.23*crevice
    bake('MarsRock',(134,78+6*strata,58+5*strata),tint,h,1-.44*crevice-.05*abs(grain),
         np.clip(.89+.035*grain+.045*crevice,.821,.949),0)

def metal():
    u = (x+512*(y//512))%1024
    a,b = np.minimum(u,1024-u),abs((y+256)%512-256)
    seam = np.minimum(np.minimum(a,b),(a+b-30)*.707)
    rivet = np.hypot(a-42,b-28)
    gap = band(seam,4,3)
    wear = band(seam,10,4)*(1-gap)*band(noise(450),-.28,.5)
    rim = band(rivet,9,2)
    cap = band(rivet,6,2)
    relief = 3.6*band(seam,6,7)+1.7*rim-1.55*cap
    marks = .024*noise(18)+.017*noise(160)+.02*fine
    bake('TitaniumArmor',(204,204,196),1+marks-.49*gap-.23*rim+.13*cap+.10*wear,
         .048*fine-relief,1-.56*gap-.31*rim+.24*cap,
         np.clip(.635+marks-.062*wear+.064*gap,.551,.719),.14+.055*wear)
    brush = noise(6,1500)*.55+noise(64,850)*.25+fine*.2
    scratch = band(noise(24,850),-2.45,.45)
    bake('GunmetalSteel',(87,99,110),1+marks+.046*brush+.25*scratch,
         .075*brush-.19*scratch+.044*fine,1-.08*scratch,
         np.clip(.46+.046*brush-.08*scratch+marks,.351,.549),.82+.075*scratch)

def tread():
    a,b = abs((x+256)%512-256),abs((y+512)%1024-512)
    seam = np.minimum(a,b)
    edge = band(seam,23,3)
    gap = band(seam,3,3)
    # Staggered, round-ended punched slots with a continuous bearing land.
    u = abs((x+64+64*(y//32))%128-64)
    v = abs(y%32-16)
    d = np.hypot(np.maximum(u-39,0),v)
    hole = band(d,8,4)*(1-edge)
    lip = band(d,12,3)*(1-edge)-hole
    stud = band(np.hypot(a-14,abs((y+64)%128-64)),5,2)
    h = .095*fine-4*hole+1.3*lip-2*gap-.9*stud+.85*edge
    bake('DeckGrate',(122,133,137),1-.71*hole+.21*lip-.45*gap-.26*stud+.03*fine+.023*noise(14),
         h,1-.68*hole-.4*gap-.2*stud,.65-.21*lip-.15*edge+.12*hole+.023*fine,.53+.29*lip+.21*edge-.26*hole)
    # Four horizontal tracks: paint, chevron, inset LED and interrupted marker.
    row = y//512
    z = abs(y%512-256)
    stripe = ((x+y*.5)%256<90)*(row==1)
    line = band(z,112,12)*(row>=2)
    gate = ((row==2)|(x%256<170))
    mask = line*gate
    bevel = band(abs(z-144),12,4)*(row>=2)
    bake('AccentTrim',(245,245,242),.88+.025*fine-.57*stripe-.45*bevel+.12*mask,
         .06*fine-.9*bevel-.9*line,1-.32*bevel,.58+.025*fine-.18*mask,.18,mask)

if __name__=='__main__':
    out.mkdir(exist_ok=True)
    fine = rng.normal(size=x.shape).astype('f')
    rock()
    if '--rock' not in __import__('sys').argv:
        metal()
        tread()

