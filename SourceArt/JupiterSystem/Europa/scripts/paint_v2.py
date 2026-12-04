"""Europa V2 intrinsic ice and salt colour, sampled in Blender +Z-up metres.

The only inputs are frozen mesh positions, face order and V1 geographic landmarks.
There is no light vector, camera, UV-dependent pattern or shading-normal input.
RGB is returned in the sRGB encoding of the project's albedo palette.
"""
import numpy as np
from scipy.spatial import cKDTree


RADIUS = 260.
ICE = np.array([232., 240., 244.])
BLUE_ICE = np.array([189., 213., 224.])
RUST = np.array([142., 84., 62.])
OCHRE = np.array([184., 126., 95.])


def unit(p):
    return p / np.maximum(np.linalg.norm(p,axis=-1,keepdims=True),1.e-12)


def smooth(a,b,x):
    u=np.clip((x-a)/(b-a),0.,1.)
    return u*u*(3.-2.*u)


def mix(a,b,t):
    return a+(b-a)*np.asarray(t)[...,None]


def dot(a,b):
    return np.einsum('...i,...i->...',a,b)


def lattice(p,span,table):
    """One long-wave cubic field, with a fixed random table and no short octaves."""
    cell=p/span+.31
    n=np.floor(cell).astype(int)
    u=cell-n;u=u*u*(3.-2*u)
    x,y,z=n.T
    dx,dy,dz=u.T
    def row(j,k):
        a=table[x%13,(y+j)%13,(z+k)%13]
        b=table[(x+1)%13,(y+j)%13,(z+k)%13]
        return a+(b-a)*dx
    a=row(0,0);b=row(1,0);c=row(0,1);d=row(1,1)
    return (a+(b-a)*dy)*(1.-dz)+(c+(d-c)*dy)*dz


def polygon_alpha(x,y,polygon,feather):
    """Signed edge distance to one deliberately selected physical floe."""
    inside=np.zeros(x.shape,bool)
    distance=np.full(x.shape,np.inf)
    for a,b in zip(polygon,polygon[1:]+polygon[:1]):
        ax,ay=a;bx,by=b
        dx,dy=bx-ax,by-ay
        if abs(dy)>1.e-10:
            inside^=((ay>y)!=(by>y)) & (x<(bx-ax)*(y-ay)/dy+ax)
        t=np.clip(((x-ax)*dx+(y-ay)*dy)/(dx*dx+dy*dy),0,1)
        distance=np.minimum(distance,np.hypot(x-ax-t*dx,y-ay-t*dy))
    signed=np.where(inside,distance,-distance)
    return smooth(-feather,feather,signed)


def segment_dist(x,y,polyline):
    d2=np.full(x.shape,np.inf)
    for (ax,ay),(bx,by) in zip(polyline,polyline[1:]):
        vx,vy=bx-ax,by-ay
        along=np.clip(((x-ax)*vx+(y-ay)*vy)/(vx*vx+vy*vy),0,1)
        d2=np.minimum(d2,(x-ax-along*vx)**2+(y-ay-along*vy)**2)
    return np.sqrt(d2)


# These polygons follow the actual major shear traces and their hanging walls.
# Only selected tops and banks are coloured. Several adjacent slabs coalesce
# optically with the regional plain, leaving the outer footprint open.
SLABS = [
    [
        ([(-26,12),(-20,18),(-9,24),(-4,31),(2,29),(6,23),(5,15),(3,9),(-9,10),(-17,8)], [204,224,231], .96),
        ([(-20,-9),(-12,-12),(-4,-6),(5,-6),(10,-3),(3,4),(-9,6),(-16,4)], [238,240,231], 1.),
        ([(9,9),(14,11),(20,11),(24,14),(22,20),(18,23),(12,20)], [231,238,241], .83),
        ([(-24,-21),(-20,-17),(-13,-15),(-11,-19),(-12,-24),(-18,-27),(-25,-25)], [215,231,235], .82),
    ],
    [
        ([(-26,-15),(-22,-17),(-17,-16),(-13,-11),(-9,-10),(-4,-4),(-9,-2),(-15,-2),(-20,-7),(-25,-8)], [236,240,233], .98),
        ([(-12,11),(-5,10),(1,12),(8,15),(14,16),(18,19),(14,23),(8,25),(0,22),(-7,18)], [196,217,227], .94),
        ([(0,6),(5,6),(9,8),(17,12),(21,16),(19,17),(13,15),(7,12),(0,10)], [231,239,240], .90),
    ]
]


class EuropaPaint:
    def __init__(self,vertices_zup_m,faces,design):
        self.design=design
        v=np.asarray(vertices_zup_m,dtype=np.float64)
        f=np.asarray(faces,dtype=int)
        self.t=v[f]
        vnorm=np.linalg.norm(v,axis=1)
        # Compute the intrinsic inclination magnitude at real shared vertices.
        a=self.t[:,1]-self.t[:,0];b=self.t[:,2]-self.t[:,0]
        cross=np.cross(a,b);vn=np.zeros_like(v)
        for j in range(3):
            np.add.at(vn,f[:,j],cross)
        slope=np.arctan2(np.linalg.norm(np.cross(unit(vn),unit(v)),axis=1),dot(unit(vn),unit(v)))
        self.slope=slope[f]
        self.radius=vnorm[f]
        self.a=a;self.b=b
        aa=dot(a,a);ab=dot(a,b);bb=dot(b,b);den=aa*bb-ab*ab
        self.coeff1=(a*bb[:,None]-b*ab[:,None])/den[:,None]
        self.coeff2=(b*aa[:,None]-a*ab[:,None])/den[:,None]
        # Regional search accelerators only. They do not define pigment edges.
        self.lines=[]
        for i,l in enumerate(design['lines']):
            dirs=unit(np.asarray(l['dirs']));st=np.asarray(l['arc_m'])
            dv=np.diff(dirs,axis=0);crossdirs=unit(np.cross(dirs[:-1],dv))
            stations=np.array([p['arc_m'] for p in design['vents'] if p['line_id']==l['id']])
            cdir=np.array(design['crossing']['dir']);cross_st=st[np.argmax(dirs@cdir)]
            self.lines.append((i,cKDTree(dirs),dirs,dv,dot(dv,dv),crossdirs,st,stations,cross_st))
        self.chaos=[]
        for i,c in enumerate(design['chaos']):
            center=np.array(c['dir']);east=unit(np.cross([0.,0.,1.],center));north=np.cross(center,east)
            self.chaos.append((i,center,east,north,c['fault_traces_east_north_m']))
        rng=np.random.default_rng(63829)
        self.tables=[rng.uniform(-1.,1.,(13,13,13)) for _ in range(3)]

    def plains(self,p):
        # The coordinate frames of the two provinces are unrelated. A gentle
        # long-wave deformation avoids grid-aligned material contours.
        frame=np.array([[.800,-.279,.530],[.525,.741,-.417],[-.287,.610,.738]])
        warp=14.*np.sin(p[:,[1,2,0]]/107.+np.array([.3,-1.1,2.2]))
        prov=lattice((p+warp)@frame,132.,self.tables[0])
        sub=lattice((p-warp[:,[2,0,1]])@frame.T,83.,self.tables[1])
        cold=smooth(-.31,.50,.90*prov+.26*sub)
        # Broad white panes and cold blue drifts. The narrowest global transition
        # still spans metres to tens of metres.
        albedo=mix(ICE,BLUE_ICE,.13+.65*cold)
        warm=smooth(.05,.58,sub-.33*prov)
        return mix(albedo,np.array([236.,239.,233.]),.44*warm)

    def project_line(self,dirs,cache,reach):
        i,tree,p,dv,d2,side,st,stations,cst=cache
        nearest,idx=tree.query(dirs,distance_upper_bound=(reach+6)/RADIUS)
        ix=np.flatnonzero(np.isfinite(nearest))
        if not len(ix):return ix,None,None
        u=dirs[ix];ind=idx[ix]
        a=np.clip(ind-1,0,len(dv)-1);b=np.clip(ind,0,len(dv)-1)
        def foot(j):
            frac=np.clip(dot(u-p[j],dv[j])/d2[j],0,1)
            q=unit(p[j]+dv[j]*frac[:,None])
            return frac,q,dot(u-q,u-q)
        at,ap,ad=foot(a);bt,bp,bd=foot(b);left=ad<=bd
        j=np.where(left,a,b);t=np.where(left,at,bt);q=np.where(left[:,None],ap,bp)
        across=np.sign(dot(u,side[j]))*2*RADIUS*np.arcsin(np.clip(np.linalg.norm(u-q,axis=1)/2,0,1))
        s=st[j]+(st[j+1]-st[j])*t
        ok=np.abs(across)<reach
        return ix[ok],s[ok],across[ok]

    def line_color(self,col,dirs,relief,cache):
        i,_,_,_,_,_,st,vents,junction=cache
        ix,s,x=self.project_line(dirs,cache,34. if i<2 else 16.)
        if not len(ix):return
        original=col[ix]
        end=smooth(2.,38. if i<2 else 42.,np.minimum(s,st[-1]-s))
        phase=.92*i
        if i>=2:
            # Old, thinner fractures are interrupted, slightly doubled and asymmetric.
            center=.78*np.sin(s/34.+phase)+.61*np.sin(s/61.+1.9*i)
            lane=x-center
            strength=.21+.65*smooth(-.28,.73,.65*np.sin(s/59.+2.3*i)+.38*np.sin(s/28.+phase)+.16*np.cos(s/83.+i))
            width=2.1+1.65*smooth(-.6,.66,np.cos(s/69.-i)+.23*np.sin(s/32.+i))
            main=1.-smooth(.12*width,1.55*width,np.abs(lane))
            sub=(1-smooth(.24,1.85,np.abs(lane+2.80+.78*np.sin(s/41.+i))))*.30
            a=end*strength*np.clip(main+sub,0,1)
            target=mix(np.array([157.,112.,92.]),OCHRE,.33+.28*np.sin(s/72.+i))
            if i in (2,5):target=mix(target,np.array([165.,149.,139.]),.36+0.*s)
            col[ix]=mix(original,target,a)
            return

        widened=1-smooth(6,34,np.min(np.abs(s[:,None]-vents),axis=1))
        floor=4.0*widened
        crest=8.94+5.4*widened
        sg=np.where(x>=0,1.,-1.)
        intrinsic=relief[ix]
        dist=np.abs(x)
        # Fresh material moves between inner slope and shoulder along the trace.
        # The two lobes carry independent low-frequency pigment histories.
        weather=.48*np.sin(s/41.+.82*sg+phase)+.31*np.cos(s/65.-1.23*sg+1.7*phase)+.22*np.sin(s/22.+.92*sg+.5*phase)
        shoulder=crest*(.72+.17*np.cos(s/44.+phase+sg))+.30*sg*np.sin(s/29.+i)
        width=2.95+3.65*smooth(-.63,.52,weather)+.88*widened
        shape=1.-smooth(.12*width,1.45*width,np.abs(dist-shoulder))
        # Patchy burial of individual banks at mapped, nonperiodic stations.
        # The minimum diffusely stained width can close through intact white ice.
        keys=np.array([0.,.09,.17,.29,.39,.49,.57,.68,.75,.88,.96,1.])
        banks=(
            ([.22,.90,.73,.61,.25,.72,.88,.69,.20,.92,.42,.16],
             [.43,.51,.85,.18,.69,.94,.56,.23,.72,.66,.82,.31]),
            ([.44,.91,.60,.13,.82,.51,.85,.63,.14,.71,.44,.21],
             [.11,.37,.92,.74,.37,.87,.20,.42,.88,.81,.29,.15]),
        )[i]
        frac=s/st[-1]
        seg=np.clip(np.searchsorted(keys,frac)-1,0,len(keys)-2)
        t=smooth(keys[seg],keys[seg+1],frac)
        source=np.asarray(banks)
        side=(sg>0).astype(int)
        deposit=source[side,seg]*(1.-t)+source[side,seg+1]*t
        aged=.04+.93*smooth(.13,.89,.53*deposit+.47*smooth(-.68,.62,weather))
        # The younger L1 crosscuts L2. Colour follows its physical interruption.
        geom_gate=np.ones_like(s)
        if i==1:
            geom_gate=.24+.76*smooth(7.,43.,np.abs(s-junction))
        strength=end*geom_gate
        broad=(1.-smooth(.43*width,2.10*width,np.abs(dist-shoulder)))
        glaze=.09+.18*smooth(-.50,.48,np.sin(s/56.+phase)*.68+.36*sg)
        base=mix(original,np.array([206.,182.,165.]),broad*strength*glaze)
        ore=mix(RUST,OCHRE,.20+.64*smooth(-.60,.60,.56*np.cos(s/58.+i+sg*.9)-.45*weather))
        strength_real=(.81+.19*smooth(-1.20,1.2,intrinsic))
        base=mix(base,ore,strength*shape*aged*strength_real)
        # Incomplete frost cap: one broad lens can flex around the bank. Built-in
        # irregularity is longitudinal at decametre scales, without short strokes.
        mantle=smooth(.18,.71,np.cos(s/38.+i*.56+sg*.95)*.63+np.sin(s/21.+sg*.39+i)*.37)
        boundary=crest+.65+1.22*np.sin(s/42.+phase+.74*sg)
        frost=(1-smooth(1.0,4.25,abs(dist-boundary)))*mantle
        base=mix(base,original+.18*(ICE-original),strength*frost*.67)
        # Cool refrozen material is confined to the true low trough and is weak
        # at the taper, where the physical trough closes.
        lead=(1.-smooth(floor+1.0,floor+4.15,dist))*(1-smooth(-1.32,-.48,intrinsic))
        cold=mix(BLUE_ICE,np.array([161.,191.,201.]),.52+.28*np.sin(s/67.+phase))
        col[ix]=mix(base,cold,lead*strength*(.48+.16*np.cos(s/47.+phase)))

    def chaos_color(self,col,points,dirs,relief,slope,entry):
        i,z,e,n,traces=entry
        # Rectangular broad phase is only for cost. All colour contributions drop
        # to zero within it at their individual slab edges and at true relief limits.
        dx=dirs@e*RADIUS;dy=dirs@n*RADIUS
        ids=np.flatnonzero((dirs@z>.90)&(np.abs(dx)<46.)&(np.abs(dy)<44.))
        if not len(ids):return
        flat=np.hypot(dx[ids],dy[ids]);ang=np.arctan2(flat/RADIUS,dirs[ids]@z)
        rescale=RADIUS*ang/np.maximum(flat,1.e-12)
        x=dx[ids]*rescale;y=dy[ids]*rescale
        h=relief[ids];tilt=slope[ids];base=col[ids]
        # Only selected real raised / tilted block tops present distinguishable
        # ice facies. The remaining peripheral ice directly inherits the plain.
        for poly,tint,opacity in SLABS[i]:
            group=polygon_alpha(x,y,poly,1.55)
            raised=smooth(-.22,.46,h)
            top=(1-smooth(10.5,22.,tilt))
            a=opacity*group*raised*(.74+.26*top)
            base=mix(base,np.asarray(tint,dtype=float),a)
        # Geometry controls all near/far limits of the blue-grey low seams. Short
        # splays become visibly intermittent where their real floors recover.
        dist=np.column_stack([segment_dist(x,y,line) for line in traces])
        d=np.min(dist*np.array([1.,1.08,1.20,1.35]),axis=1)
        wet=(1-smooth(-.91,-.16,h))*(1.-smooth(2.,6.8,d))
        pressure=(1-smooth(1.8,8.6,d))*smooth(6.2,16.,tilt)*(1-smooth(.05,1.4,h))
        base=mix(base,np.array([179.,205.,217.]),.62*pressure)
        brine=mix(np.array([160.,189.,204.]),np.array([175.,202.,212.]),.35+.26*np.sin((.77*x+.61*y)/16.+i))
        base=mix(base,brine,.85*wet)
        col[ids]=base

    def evaluate(self,point_zup_m,face_index):
        points=np.asarray(point_zup_m,dtype=np.float64)
        face=np.asarray(face_index,dtype=int)
        dirs=unit(points)
        # A surface compositional mask follows real mesh radius. Triangle
        # interpolation of vertex radii avoids falsely staining planar chord sag
        # on the clean plains. Face orientation uses slopes averaged at vertices.
        dp=points-self.t[face,0]
        u=dot(dp,self.coeff1[face]);v=dot(dp,self.coeff2[face])
        weights=np.stack([1.-u-v,u,v],axis=-1)
        relief=dot(self.radius[face],weights)-RADIUS
        slope=np.rad2deg(dot(self.slope[face],weights))
        col=self.plains(dirs*RADIUS)
        for cache in reversed(self.lines):
            self.line_color(col,dirs,relief,cache)
        for entry in self.chaos:
            self.chaos_color(col,points,dirs,relief,slope,entry)
        return np.clip(np.rint(col),0,255).astype(np.uint8)
