"""Modular deck and wall skins. All geometry stays in the hall tangent frame."""
def build(model):
    for part,mode in [('Floor','deck'),('Roof','ceiling')]:
        m=model()
        for j in range(24):
            for i in range(18):
                x,y=i*200-1800,j*200-2400
                t=mode
                if i in (1,16):t='drain'
                elif part=='Floor' and j in (3,4,11,12,19,20) and i not in (0,17):t='darkpanel'
                m.part([(x,y,0),(x+200,y,0),(x+200,y+200,0),(x,y+200,0)],[[0,1,2,3] if part=='Floor' else [3,2,1,0]],t,wrap=-1)
        if part=='Floor':
            for y in (-1600,0,1600):
                for s in (-1,1):
                    for j in range(12):
                        x=j*250-1500
                        m.box((x+125,y+182*s,.25),(249,9,.3),'lagoon',top='marine' if j in (0,11) else 'lagoon')
        else:
            for i in (-1,1):
                for j in range(12):
                    for x in (509,1260):
                        p=(x*i,400*j-2200)
                        m.box((*p,-4),(49,345,10),'pearl',12)
                        m.box((*p,-10),(31,311,5),'ink',10)
                        m.box((*p,-13),(18,286,4),'sky',8)
        m.save(part,origin='fixed')
    m=model()
    B=m.box
    # 4 m service bay, inside face points -Y.
    for x in (-100,100):
        for j,t in enumerate(('darkpanel','wall','panel','ceiling')):
            B((x,0,100+200*j),(200,12,200),'slate',front=t)
    for z,d,t in [(38,36,'ink'),(393,18,'steel'),(618,25,'slate'),(696,52,'ink'),(784,24,'blue')]:
        B((0,-12,z),(398,18,d),t,front='radiator' if z==696 else t)
    for z in (644,665):m.rod((-198,-20,z),(198,-20,z),8,'steel' if z==644 else 'lagoon',8)
    for s in (-1,1):
        x=s*187
        B((x,-14,402),(21,24,786),'slate',3)
        B((x,-29,514),(11,7,196),'steel',front='rail')
        B((x,-29,194),(14,7,67),'ink',front='marine')
        B((x,-24,70),(25,17,134),'ink',4,0,front='darkpanel')
        m.rod((s*186,-16,602),(s*186,-119,797),12,'slate',6)
        # Recessed downlight tracks in the shoulder of the bay.
        B((s*130,-15,601),(86,25,11),'ink',4,1)
        B((s*130,-28,600),(73,4,5),'sky',2,1)
        B((s*165,-9,277),(12,9,189),'pearl',4,1)
        B((s*165,-14,315),(4,4,94),'jade')
    m.save('Liner',origin='fixed')
    m=model()
    B=m.box
    B((0,0,0),(144,14,264),'pearl',5,1,front='panel')
    for x in (-56,56):
        B((x,-8.5,0),(21,3,259),'slate',2,1,front='darkpanel')
        B((x,-10,28),(6,2,100),'jade')
    B((0,-9,42),(83,6,39),'ink',5,1,front='glass')
    B((0,-9,-93),(112,5,39),'slate',4,1,front='vent')
    m.save('DoorLeaf',origin='fixed')
    m=model()
    for j in range(16):
        x=225*j-1687.5
        m.box((x,0,613),(225,12,374),'pearl',front='service' if j%3==0 else 'panel')
        m.box((x,-11,437),(221,22,25),'ink',front='rail')
        m.box((x,-16,744),(222,33,80),'slate',front='vent')
        if 6<=j<=9:
            m.box((x,-6,343),(225,10,155),'blue',front='bluepanel')
            m.box((x,-14,412),(225,3,7),'lagoon')
    m.save('Lintel',origin='fixed')
    m=model()
    for s in (-1,1):
        m.box((s*158,0,145),(22,42,290),'slate',6,0)
        m.box((s*158,-23,162),(9,6,113),'ink',front='strip')
    m.box((0,0,277),(346,45,25),'ice',4,1,front='darkpanel')
    m.box((0,-23,277),(136,6,6),'lagoon')
    m.save('Casing',origin='fixed')
    fitout(model)
    airlock(model)


def fitout(model):
    # The pressure collector sits behind the rotor. Leave the grille and its reader separate.
    m=model()
    B=m.box
    # Ground-level nozzle with insulated, split-return riser and an offset card reader.
    B((0,0,144),(269,20,284),'pearl',34,1,front='panel')
    m.disk((0,-11,128),111,10,'seal',24,1,cap='grille')
    m.rim((0,0,128),1,32,[(8,126),(16,126),(22,121),(22,116),(9,111)],
          ['ink','steel','jade','seal'])
    B((0,-2,454),(160,30,375),'pearl',11,1,front='service')
    B((0,-18,446),(128,19,300),'slate',12,1,front='duct')
    B((0,-12,281),(193,32,52),'blue',8,1,front='vent')
    B((0,-13,619),(174,51,65),'blue',10,1,front='coolpanel')
    B((0,-24,415),(151,16,42),'ice',6,1,front='panel')
    B((0,-33,415),(99,4,10),'ink',3,1)
    B((0,-36,415),(77,4,4),'sky')
    for s in (-1,1):
        for j in range(2):
            x=s*(93+j*22)
            m.rod((x,-11,246),(x,-11,647),8 if j else 10,'steel' if j else 'brass',8)
        for z in (323,462,574):
            B((105*s,-13,z),(53,31,14),'ink',4,0,front='rail')
        B((s*131,-1,145),(23,37,213),'slate',7,1,front='hatch')
        B((s*131,-21,158),(9,6,101),'sky',2,1)
        B((s*88,-19,270),(46,28,20),'ink',2,1)
        for j in range(3):
            B((s*(75+j*13),-34,270),(8,3,7),'amber')
        B((s*73,-18,445),(6,6,264),'jade',2,1)
    m.save('FanShroud',origin='fixed')

    # One crossbeam per ventilation pair, including the long runs of pipe.
    m=model()
    B=m.box
    for s in (-1,1):
        B((s*1693,0,653),(191,137,114),'slate',22,1,front='vent')
        m.rod((s*1792,0,525),(s*1571,0,690),29,'steel',8)
        B((s*1391,0,677),(454,117,72),'ink',21,0,front='duct')
        for j in (0,1):
            z=653+44*j
            y=(j*2-1)*43
            m.rod((s*1670,y,z),(0,y,z),25-j*6,'brass' if j else 'steel',10)
        for i in range(5):
            x=s*(130+324*i)
            B((x,0,686),(25,144,115),'slate',14,0,front='darkpanel')
            B((x,0,762),(15,44,70),'steel')
            for side in (-1,1):
                B((x,side*74,677),(14,6,35),'amber' if i in (0,4) else 'jade')
            if i<4:
                B((x+s*162,0,730),(299,89,22),'ink',front='rail')
                m.rod((x,0,633),(x+s*156,0,734),7,'steel',6)
                m.rod((x+s*156,0,734),(x+s*324,0,633),7,'steel',6)
    B((0,0,685),(252,146,122),'blue',17,1,front='radiator')
    B((0,0,622),(234,81,13),'seal',15)
    for y in (-76,76):
        B((0,y,642),(196,6,6),'sky')
    m.save('Manifold',origin='fixed')

    # The window reveal and services share a single draw call on the control room front.
    m=model()
    B=m.box
    for s in (-1,1):
        x=s*348
        B((x,0,96),(394,35,24),'slate',7,0,front='rail')
        B((x,0,255.7),(395,43,18),'ink',6,0)
        B((x,-9,339),(393,18,156),'slate',front='darkpanel')
        B((x,-16,333),(270,13,92),'blue',8,1,front='radiator')
        B((x,-26,285),(284,25,13),'steel',5,0)
        B((x,-25,361),(265,8,9),'seal')
        for j in (-1,1):
            xx=x+j*167
            B((xx,-16,336),(48,19,132),'pearl',6,1,front='service')
            B((xx,-26,338),(14,5,62),'ink',4,1)
            B((xx,-30,347),(6,4,31),'amber')
            B((x+188*j,0,182),(12,28,138),'steel',3,2)
            B((x+j*81,-17,179),(5,7,138),'slate')
            B((x+j*81,-17,240),(14,11,15),'ink',2,1)
            B((x+j*77,-22,254),(136,4,7),'sky')
        for z in (389,404):
            m.rod((s*58,-20,z),(s*535,-20,z),6,'brass' if z==389 else 'steel',8)
        for xx in (109,274,423,527):
            B((s*xx,-20,396),(12,24,45),'ink',4,0,front='rail')
        B((s*124,-14,305),(37,14,60),'ink',7,1,front='grille')
        B((s*180,-18,164),(18,19,205),'ink',5,1,front='strip')
    B((0,-11,336),(191,14,91),'ink',11,1,front='darkpanel')
    B((0,-22,365),(168,11,17),'slate',5,1)
    B((0,-29,365),(134,4,6),'jade')
    m.save('ObservationFrame',origin='fixed')

    m=model()
    B=m.box
    for i in range(3):
        x=(i-1)*174
        B((x,0,163),(174,13,326),'ink',front='panel' if i!=1 else 'service')
        B((x,-9,71),(172,10,137),'slate',front='darkpanel')
        B((x,-8,301),(172,14,68),'slate',front='vent')
        B((x,-8,157),(172,8,19),'blue',front='rail')
    for x in (-251,-87,87,251):
        B((x,-8,175),(16,17,346),'steel',3,2)
        B((x,-17,223),(14,7,81),'ink',3,1,front='strip')
    B((0,-11,31),(508,16,29),'ink',front='rail')
    B((0,-11,341),(517,37,17),'ink')
    m.save('ConsoleWall',origin='fixed')

def airlock(model):
    # Reuse the collision liner's arc and hub transition. Adjacent surface
    # strips share edges instead of laying painted fills over the deck.
    from math import sin,cos
    m=model()
    R=25556.92778590236
    def skin(a,b,p,q,tile,sign=1):
        y,z=p
        yy,zz=q
        m.part([(a,sign*y,z),(b,sign*y,z),(b,sign*yy,zz),(a,sign*yy,zz)],
               [[0,1,2,3] if sign>0 else [3,2,1,0]],tile,wrap=-1)
    # Each strip lies on one continuous cross section. No hidden back plates.
    def bay(a,b,i):
        base=[(90,0,'deck'),(179,0,'deck'),(190,0,'ink'),
              (197,0,'lagoon' if i%3 else 'steel'),(206,0,'steel'),(295,0,'drain'),
              (314,0,'ink'),(314,24,'darkpanel'),(326,38,'steel'),
              (326,149,'panel'),(326,165,'ink'),(325,171,'jade' if i%2 else 'steel'),
              (326,178,'ink'),(326,318,'service' if i%4==1 else 'wall'),
              (326,416,'panel'),(316,431,'blue'),(315,491,'radiator'),
              (273,535,'darkpanel'),(247,547,'steel'),(229,547,'ink'),
              (220,547,'sky' if i%3 else 'slate'),(211,547,'ink'),(0,547,'ceiling')]
        for s in (-1,1):
            p=(0,0)
            for y,z,tile in base:
                skin(a,b,p,(y,z),tile,s)
                p=y,z
    for i in range(20):
        a=1652+(4865-1652)*i/20
        bay(a,a+(4865-1652)/20,i)
    for i,a in enumerate(range(1590,4840,340)):
        c=a+13
        for s in (-1,1):
            m.box((c,315*s,268),(26,42,545),'slate',5,0,side='darkpanel')
            m.box((c,294*s,253),(19,9,422),'pearl',3,1,front='service')
            m.box((c,288*s,127),(10,6,76),'ink',2,1)
            m.box((c,284*s,127),(6,3,46),'sky')
            m.box((c,289*s,394),(11,6,32),'steel',2,1)
            m.box((c,284*s,391),(8,5,12),'amber')
            m.box((c,268*s,498),(33,89,86),'slate',14,0,side='hatch')
        m.box((c,0,535),(29,495,52),'steel',6,0)
        m.box((c,0,508),(21,375,9),'ink',3,2,side='rail')
        for s in (-1,1):m.box((c,s*151,502),(13,53,5),'jade',2)
    for x,d,half,top in [(3797.5,135,285,394),(4830.5,29,240,424)]:
        for s in (-1,1):
            m.box((x,(half+342)*.5*s,top*.5),(d,342-half,top+6),'slate',4,0,side='service')
            m.box((x,(half-1)*s,top*.56),(d*.65,7,top*.64),'blue',2,1)
            m.box((x,(half-5)*s,top*.58),(d*.36,4,top*.28),'sky',1,1)
        m.box((x,0,(top+556)*.5),(d+1,679,556-top),'slate',8,0,side='vent')
        m.box((x,0,top),(d*.72,half*1.58,10),'steel',3,0)
    m.box((4854,0,-1.4),(22,476,4.8),'steel',1,0,top='rail')
    for p in m.v:
        t=p.x/R
        lift=min(55.7,R/cos(t)-R-.1+max(0,p.x-1670)*.04)
        r=R+lift+p.z
        p.x=r*sin(t)
        p.z=r*cos(t)-R
    m.save('Transit',origin='fixed')

