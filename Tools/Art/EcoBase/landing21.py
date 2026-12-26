from eco import *
from solar21 import basis,hit

def landing(solar):
    # Re-survey the site selected by R2 in its own tangent plane.
    import json
    from io21 import root
    survey=json.loads((root/'SourceArt/MarsSystem/Mars/EcoBase/R2/R2_Build_Report.json').read_text(encoding='utf8'))
    x,y=survey['solar']['landing']['nominal_EN']
    p=Vector(radial(x,y)); m=basis(p); z=m.col[2]
    def pt(x,y,h=0):return p+m@Vector((x,y,h))
    def surface(x,y):return hit(pt(x,y),z)
    def height(x,y):return (surface(x,y)-p).dot(z)
    heights=[height(i,j) for i in range(-20,21) for j in range(-20,21)]
    corners=[surface(i,j) for i in (-20,20) for j in (-20,20)]
    top=max(heights)+.14
    a=pt(0,0,top+1.25)
    group('SM_Eco_LandingPad')
    matl('cement',(.32,.275,.238),.11,.72)
    matl('tarmac',(.15,.141,.137),.13,.65)
    matl('paint',(.85,.814,.663),0,.72)
    def plan(r):
        return [(r,-r+3),(r,r-3),(r-3,r),(-r+3,r),(-r,r-3),(-r,-r+3),(-r+3,-r),(r-3,-r)]
    def octagon(name,r,h,dh,mat):
        return sweep(name,[[pt(i,j,u) for i,j in plan(r)] for u in (h-dh,h)],mat,False,.022)
    octagon('LZ | upper',17.5,top,.23,'cement')
    toe=plan(20); inner=plan(17.5)
    rows=[]
    for i in range(8):
        for k in range(32):
            b,c=[Vector(loop[i-1]).lerp(Vector(loop[i]),k/32) for loop in (toe,inner)]
            h=height(*b)-.045
            rows.append([pt(*c,top),pt(*b,h),pt(*b,h-.23),pt(*c,top-.23)])
    sweep('LZ | battered edge',rows,'cement',True,0)
    for r,w,mat in [(16.9,.24,'paint'),(16.45,.08,'yellow'),(11,.13,'paint')]:
        sweep('LZ | stencil',[[pt(i,j,top+h) for (i,j),h in ((b,0),(c,0),(c,.012),(b,.012))] for b,c in zip(plan(r),plan(r-w))],mat,True,0)
    for i in [-1,1]:
        for u in [-12,-8,-4,0,4,8,12]:
            for x,y,w,l in [(u,0,.035,32),(0,u,32,.035)]:
                if i==-1:box('LZ | joint',pt(x,y,top+.002),(w,l,.004),'tarmac',0,m)
            for x,y,w,l in [(u,i*15.5,.68,.86),(i*15.5,u,.86,.68)]:
                if abs(y)>14 and abs(x)<8:continue
                box('LZ | marker',pt(x,y,top+.009),(w,l,.018),'paint',.003,m)
        for j in [-1,1]:
            center=pt(15*i,15*j,top)
            for b,r,h,mat in [(0,1.04,.37,'dark'),(.37,.87,.82,'white'),(1.19,.85,.18,'orange'),(1.37,.69,.23,'black'),(1.60,.55,.54,'cyan'),(2.14,.60,.1,'steel')]:
                cyl('LZ | approach beacon',center+z*(b+h/2),r,h,mat,.035,m,12)
        label('LZ | ID','LZ-01',pt(0,13.75*i,top+.023),4.2,'paint',m)
    group('SM_Eco_LandingReference')
    def deck(x,y,u):return pt(x,y,top+1.25+u)
    def loft(name,sections,mat):
        rows=[]
        for y,c,w,h,b in sections:
            rows.append([deck(c+w*x,y,b+h*u) for x,u in [(-.72,0),(.72,0),(1,.34),(.86,.68),(.56,1),(-.56,1),(-.86,.68),(-1,.34)]])
        sweep(name,rows,mat,False,.055)
    loft('VTOL | lifting body',[(-7,0,2.5,2.2,.2),(-3,0,3.24,3.25,0),(2,0,2.81,3.35,.08),(6,0,1.73,1.76,.35),(8.85,0,.68,.73,.55)],'white')
    loft('VTOL | flight deck',[(.3,0,1.3,1.05,3),(2.2,0,1.63,1.52,2.61),(5,0,1.27,1.01,1.98),(6.1,0,.78,.47,1.77)],'visor')
    for s in [-1,1]:
        loft('VTOL | delta',[(-6.35,s*4.9,3.25,.32,.91),(-3.8,s*5.1,3.84,.66,.95),(2,s*2.86,1.05,.85,.7),(4.8,s*1.68,.45,.49,.9)],'grey')
        loft('VTOL | nacelle',[(y,5.39*s,w,2*w,1.79-w) for y,w in [(-7,.94),(-5.2,1.32),(-2.1,1.22),(1.8,.72),(2.58,.39)]],'dark')
        loft('VTOL | heat shield',[(y,5.39*s,w,2*w,1.79-w) for y,w in [(-5.7,1.28),(-4,1.4),(-2.4,1.31),(.55,.96)]],'white')
        for y,w,mat in [(-7,.99,'steel'),(-6.6,1.09,'orange'),(-6.23,1.15,'black')]:
            rod('VTOL | nozzle',deck(5.39*s,y-.17,1.79),deck(5.39*s,y+.17,1.79),w,mat)
        beam('VTOL | fin',deck(3.12*s,-3.6,1.5),deck(4.3*s,-6.35,4.77),.28,2,'white')
        for y in (-4,2):
            toe=pt(s*2.84,y,top+.1)
            rod('VTOL | gear',toe,deck(1.83*s,y,1),.19,'dark')
            box('VTOL | foot',toe,(1.25,1.72,.20),'steel',.06,m)
    clearance={}
    for k in 'ABC':
        line=np.array(solar[k]['cable']['centerline'])
        local=(line-np.array(p))@np.array(m)
        clearance[k]=float(np.max(abs(local[:,:2]),axis=1).min()-20-.15-np.linalg.norm(np.diff(local,axis=0),axis=1).max()/2)
    assert min(clearance.values())>0
    return dict(nominal_EN=survey['solar']['landing']['nominal_EN'],MC_Station_Landing=tuple(p),Mars_LandingAnchor=tuple(a),
        size=[40,40,16],radial_up=tuple(z),corners_ENU=[tuple(q) for q in corners],
        pad_height=top,local_relief_1m=max(heights)-min(heights),clearances_m=clearance,
        approach=[tuple(a+z*t) for t in (80,40,16,0)],hull_clearance_m=1.25)
