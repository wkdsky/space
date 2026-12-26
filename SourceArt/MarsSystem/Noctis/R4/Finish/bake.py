"""Bake 4 m foundry finishes and a 50 m concentric inlay in the existing floor UV frame."""
import numpy as np
from PIL import Image
from pathlib import Path
out=Path(__file__).resolve().parent
n=2048
rng=np.random.default_rng(47402)
def noise(x,y=None):
    a=rng.standard_normal((y or x,x),dtype=np.float32)
    a=np.pad(a,2,mode='wrap')
    return np.array(Image.fromarray(a).resize((n,n),Image.Resampling.BICUBIC,box=(2,2,x+2,(y or x)+2)))
def sat(x):return np.clip(x,0,1)
def save(k,s,a):
    Image.fromarray((255*sat(a)+.5).astype('uint8')).save(out/f'T_N4_{k}_{s}.png',compress_level=4)
def bake(k,base,ao,rough,metal,h):
    save(k,'BaseColor',np.stack(base,-1)/255)
    save(k,'ORM',np.stack(np.broadcast_arrays(ao,rough,metal),-1))
    dx,dy=[(np.roll(h,1,i)-np.roll(h,-1,i))*.5 for i in (1,0)]
    v=1/np.sqrt(1+dx**2+dy**2)
    save(k,'Normal',np.stack([dx*v,dy*v,v],-1)*.5+.5)
y,x=np.mgrid[:n,:n].astype('f')/n
grain=noise(n)
mid=noise(170)
def slab():
    stain=noise(6)+noise(13)*.56+noise(34)*.28+.13*mid
    oil=sat((-stain-1.18)*2.4)
    pores=sat((noise(730)+grain*.35-1.46)*1.6)
    wear=noise(65)*3.8+grain*6+mid*5
    ash=sat((noise(8)+noise(29)*.36-1.16)*2)
    a=wear+noise(14)*4-16*oil-24*pores-12*ash
    bake('Screed',(128+a,119+a,106+a),1-pores*.32,.69+mid*.05+grain*.039-oil*.37+ash*.13,.012,grain*.105+mid*.24-pores*.62+noise(532)*.21)
def rock():
    # Offset beds broken by crossing joints. Periodic in both axes.
    warp=noise(5)*.009+noise(17)*.004+noise(52)*.0018+mid*.00095
    v=y+warp+.024*np.sin(x*6.283185)+.026*np.sin(y*12.56637)
    u=x+warp*.8+.034*np.sin(y*12.56637)+noise(14)*.005
    def bed(q):
        f=q%1
        return np.minimum(f,1-f)
    d=np.minimum(bed(8*v),bed(u*4+np.floor(v*8)*.375)*1.7)
    step=sat(d*14)**.55
    seam=sat((.32-bed(28*v+x))*.86)
    split=sat(1-bed(4*u-3*v)*31)*sat(noise(9)*2)
    r=noise(35,108)*.44+noise(119,351)*.21+noise(14,45)*.68
    block=np.cos(np.floor(8*v)*2.3561945+np.floor(4*u+np.floor(v*8)*.375)*3.1415926)
    ferric=sat(noise(9,22)*.52+.28+block*.31)
    a=block*9+r*10+grain*5+mid*4-24*(1-step)-seam*33-26*split
    bake('Dolerite',(85+a+ferric*33,76+a-ferric*6,72+a-ferric*14),(.45+.55*sat(d*5))*(1-seam*.7-.55*split),.78+.08*mid+.05*r,.038+ferric*.052,step*5-seam*3+block*1.45+r*3.1+grain*.106+mid*.35-2*split)
def enamel():
    f=np.minimum(np.abs((x*2)%1-.5),np.abs(y-.5)*2)
    groove=sat(2-f*380)
    edge=sat(1-np.abs(f-.009)*155)
    chips=edge*sat(noise(85)*.83+mid*.41+grain*.35+.45)
    a=mid*2+grain*3+noise(27)*2+noise(156,8)*2+chips*47-groove*65
    bake('Enamel',(117+a,126+a,131+a),1-.48*groove,.48+mid*.044+grain*.03+noise(6)*.044-chips*.22,.19+chips*.75,-groove*1.48+edge*.28+grain*.043+mid*.06-chips*.3)
def inlay():
    r=50*np.hypot(x-.5,y-.5)
    theta=np.arctan2(y-.5,x-.5)
    ring=np.minimum(abs((r-.32)%4-0.0),4-(r-.32)%4)
    ray=abs((theta*16/np.pi+.5)%1-.5)*r*np.pi/16
    d=np.minimum(ring-.115,ray-.043)
    band=sat(.52-d*50)
    gap=sat(1-abs(d-.024)*39)
    stud=np.hypot(ring,abs(ray-.23))
    bolt=sat((.066-stud)*49)
    inner=sat((.032-stud)*55)
    score=sat(1-abs(ring-.27)*43)+sat(1-abs(ray-.144)*43)
    brass=sat(1-abs(r-8.77)*16)*(np.sin(theta*96)>.05)
    a=grain*5+band*15-gap*51+bolt*85-inner*54
    bake('Joint',(76+a+brass*115,78+a+brass*53,79+a-brass*27),1-gap*.65-inner*.43-score*.24,.72-.38*band+grain*.05+gap*.12,.9*band+.11*brass,band*.89-gap*1.25+bolt*1.83-inner*1.12-score*.38)
    save('Joint','Coverage',sat(band+gap+score*.54+brass))
for fn in (slab,rock,enamel,inlay):fn()
