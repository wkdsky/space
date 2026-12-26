"""Sculpted B1 carapaces, tripod gait masks and reusable nest clusters."""
from math import sin, cos, pi, tau

def build(model):
    for young in (False, True):
        m=model()
        m.mat='Brood'
        B,D,R,T,S=m.box,m.disk,m.rod,m.rim,m.blob
        shell='bone' if young else 'carapace'
        joint='pearl' if young else 'bronze'
        # Forward +X. Fluted listening vanes surround a blind pointed clypeus.
        S((-3,0,15),(25,12,8),'claw' if not young else 'bronze',14,7)
        S((17,0,18),(11,10,9),shell,12,7)
        R((17,0,23),(29,0,15),7,shell,9,2)
        S((13,0,25),(9,7,4),shell,10,5)
        if not young:
            S((-20,0,17),(14,14,9),'carapace',10,5)
        if young:
            m.mask=(0,0,1,1)
            S((-17,0,20),(15,14,14),'gut',16,10)
            S((-20,0,24),(11,12,10),'nodule',13,7)
            m.mask=(0,0,0,1)
        # Tapered segmented roof. Each transverse plate rolls down to a flared outer lip.
        for j in range(5 if young else 7):
            a=13-j*(4.7 if young else 6.6)
            w=(11 if young else 19)*[.64,.83,.99,1,.96,.83,.61][j]
            z=(31 if young else 34)-.016*(a+5)**2
            for side in (-1,1):
                pts=[]
                for u,h,v in [(0,.2,0),(.35,0,0),(.81,-4,1),(1,-10,3),(.88,-12,3),(.40,-9,1),(0,-5,0)]:
                    pts.append((a-v,side*w*u,z+h))
                m.part(pts+[(x-7.8-2*u,y*1.04,zz-1.5) for u,(x,y,zz) in zip((0,.35,.81,1,.88,.4,0),pts)],
                       [list(range(7)),list(range(7,14))]+[[i,(i+1)%7,7+(i+1)%7,7+i] for i in range(6)],shell)
                R((a,.5*side,z+.2),(a-1,.81*side*w,z-4),.65,joint,6,.4)
                if not young:
                    S((a-4,.83*side*w,z-5),(1.4,1.45,1.5),'nodule',7,4)
                    R((a-5,side*w,z-10),(a-13,side*(w+1),z-13),2,'bronze',6,.2)
            if young:R((a-3,0,z-1),(a-7,0,z+4),2,'bone',6,.22)
        for side in (-1,1):
            i=side
            S((20,i*9,16),(5,2.3,5),'bone' if young else joint,9,5)
            for j in range(9):
                angle=(j-4)*.235
                R((22,9*i,15),(19-6*cos(angle),i*(11+5*cos(angle)),16+9*sin(angle)),.53,
                  'membrane' if j%2 else joint,5,1.45)
            S((23,6*i,18),(2,2,2),'claw',7,4)
            R((25,i*3,14),(31,i*5,9),1.9,joint,6,1.4)
            R((31,i*5,9),(33,i*2,7),1.5,'claw',6,.19)
            m.mask=(.28,.2 if side>0 else .75,.3,1)
            R((23,i*6,18),(29,i*9,22),.9,joint,6,.52)
            R((29,i*9,22),(39,i*14,24),.6,joint,5,.14)
            for j in range(5):
                R((29+1.6*j,i*(9+j*.75),22+j*.34),(31+1.7*j,i*(12+j*.91),26+j*.5),.26,joint,4,.08)
            for j in range(3):
                x=12-13*j
                foot=(x+13*(1-j),side*(31 if young else 29),3)
                coxa=(x,i*8,14)
                hip=(x+4*(1-j),side*16,13)
                elbow=(x+9*(1-j),side*(23 if young else 22),24 if young else 18)
                ankle=(foot[0],side*(29 if young else 28),6)
                r=1.35 if young else 3.1
                phase=.8 if (j+(side==1))%2 else .15
                for k,(a,b) in enumerate(zip((coxa,hip,elbow,ankle),(hip,elbow,ankle,foot))):
                    leg(m,a,b,r*(.81 if k==3 else 1),shell,7,r*.69,phase,
                        (0,.05,.25,.64)[k],(.05,.25,.64,.96)[k])
                    S(b,(r*1.08,r,r),joint,7,4)
                m.mask=(1,phase,.1,1)
                if young:
                    R(foot,(foot[0]+3,foot[1]+i*3,1),r*.88,shell,6,r*.54)
                    R((foot[0]+3,foot[1]+i*3,1),(foot[0]+2,foot[1]+i*5,0),r*.6,'claw',6,.2)
                    D((foot[0]+2,foot[1]+i*4,.5),1.6,1,'bronze',7)
                else:
                    for fork in (-1,1):
                        hook=(foot[0]+fork*3.3+1,foot[1]+i*3.6,3.7)
                        R(foot,hook,2.4,joint,6,1.8)
                        R(hook,(hook[0]+.5-fork,hook[1]+i*1.8,0),1.9,'claw',6,.24)
            m.mask=(0,0,0,1)
        m.save('Young' if young else 'Adult',(43,36,29) if young else (82,59,42),'center')
    m=model()
    R,S=m.rod,m.blob
    S((0,0,-3),(112,84,14),'nest',16,5)
    for i in range(12):
        a=i*2.4
        r=(i+1)**.5*24
        x,y=r*cos(a),r*sin(a)*.78
        S((x,y,9),(18,16,13+(i%3)*4),'gut' if i%3 else 'nodule',8,5)
        for j in range(3):
            q=a+j*tau/3
            R((x+19*cos(q),y+18*sin(q),3),(x+10*cos(q),y+10*sin(q),18+i%3*4),5,'bone',5,1)
        R((x,y,5),(x*1.52,y*1.52,0),5,'bronze',5,.8)
    m.save('Clutch',origin='fixed')
    distant(model)

def leg(m,a,b,r,t,sides,end,phase,lo,hi):
    """Blend motion across a bone so its ends follow the neighbouring joints."""
    start=len(m.v)
    m.mask=(hi,phase,.1,1)
    m.rod(a,b,r,t,sides,end)
    m.colors[start:start+sides]=[(lo,phase,.1,1)]*sides

def distant(model):
    # Keep the six legs, abdomen colours and staggered dorsal plates at distance.
    # Each tier has its own topology, one material section and the same gait mask.
    for young in (False,True):
        species='Young' if young else 'Adult'
        for lod in (1,2):
            m=model()
            m.mat='Brood'
            far=lod==2
            shell='bone' if young else 'carapace'
            joint='pearl' if young else 'bronze'
            S,R=m.blob,m.rod
            S((0,0,15),(25,12,8),'bronze' if young else 'claw',6 if far else 8,3 if far else 4)
            S((18,0,18),(11,10,10),shell,6 if far else 8,3 if far else 5)
            if young:
                m.mask=(0,0,1,1)
                S((-17,0,20),(15,14,14),'gut',7 if far else 11,4 if far else 6)
                m.mask=(0,0,0,1)
            if far:
                S((-1 if young else -6,0,23),(15 if young else 29,12 if young else 19,10),shell,6,4)
            else:
                for j in range(5 if young else 7):
                    x=13-j*(4.7 if young else 6.6)
                    w=(11 if young else 19)*[.64,.83,.99,1,.96,.83,.61][j]
                    z=(31 if young else 34)-.016*(x+5)**2
                    m.prism([(-w,z-11),(-w*.8,z-4),(-w*.36,z),(w*.36,z),(w*.8,z-4),(w,z-11)],
                            0,x-7.9,x,shell)
                    if young:R((x-3,0,z-1),(x-7,0,z+4),1.8,'bone',4,.2)
            for side in (-1,1):
                R((23,5*side,18),(39,14*side,24),1.4 if far else 1.,joint,3,.17)
                if not far:
                    R((23,4*side,15),(33,2*side,7),2.4,'claw',5,.35)
                    S((20,10*side,16),(5,3,6),'membrane',6,3)
                    for j in range(3 if young else 6):
                        R((11-j*6,side*(10 if young else 17),24),(6-j*6,side*(11 if young else 20),20),1.26,joint,4,.32)
                for j in range(3):
                    x=12-13*j
                    start=(x,side*9,14)
                    elbow=(x+9*(1-j),side*(23 if young else 22),24 if young else 18)
                    foot=(x+13*(1-j),side*(31 if young else 29),3)
                    tip=(foot[0]+2,side*(36 if young else 34),0)
                    r=1.62 if young else 3.25
                    phase=.8 if (j+(side==1))%2 else .15
                    n=3 if far else 5
                    leg(m,start,elbow,r,shell,n,r*.79,phase,.05,.25)
                    leg(m,elbow,foot,r,shell,n,r*.59,phase,.25,.96)
                    leg(m,foot,tip,r*.82,'bronze' if young else 'claw',n,r*.38,phase,.96,1)
                    if not far:
                        m.mask=(.25,phase,.1,1)
                        S(elbow,(r,r,r),joint,5,3)
                    m.mask=(0,0,0,1)
            m.save(species,(43,36,29) if young else (82,59,42),'center',lod)
