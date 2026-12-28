"""Open curtain walls, hanging steel and shattered safety glass. Shared port mesh helpers."""
def plate(mat,*points):
    poly(list(points),[tuple(range(len(points)))],mat)

def glass_gap(a,b,c,d,depth,rnd,detail):
    # The opening has a back, soffit, floor and reveals. Glass only survives
    # in the gasket along the perimeter. Bright bevels catch light in silhouette.
    normal=(b-a).cross(d-a).normalized()
    inset=normal*depth
    plate(B,a-inset,b-inset,c-inset,d-inset)
    for p,q in ((a,b),(b,c),(c,d),(d,a)):
        plate(D,p,q,q-inset,p-inset)
    height=(d-a).length
    width=(b-a).length
    count=max(1,round(width/(height*(.47 if detail else .93))))
    for j in range(count):
        start=j/count
        end=(j+1)/count
        if j and rnd.random()<.48:
            p=a.lerp(b,start)
            q=d.lerp(c,start+rnd.uniform(-.39,.39)/count)
            tube(M,p,p.lerp(q,rnd.uniform(.26,1.)),height*.025,n=5)
        if j%3==0 and width>height:
            tube(I,d.lerp(c,start)-inset*.7,a.lerp(b,end)-inset*.7,height*.034,n=5)
        for lower in (True,False):
            p,q=(a,b) if lower else (c,d)
            off=((d-a) if lower else (b-c))
            l=p.lerp(q,start)
            r=p.lerp(q,end)
            if detail and rnd.random()<.37:
                # This bay has shed the entire pane down to its gasket.
                continue
            if detail:
                # A torn chain of unequal chips instead of a regular sawtooth.
                steps=rnd.randint(3,7)
                root=rnd.uniform(.07,.46)
                for k in range(steps):
                    left=l.lerp(r,k/steps)
                    right=l.lerp(r,(k+1)/steps)
                    extent=root*(.16+.91*rnd.random())
                    tip=left.lerp(right,rnd.uniform(-.36,1.35))+off*extent+normal*rnd.uniform(.01,.064)
                    plate(G,left,right,tip)
                    plate(S,left,tip,tip.lerp(right,.085))
                continue
            tip=l.lerp(r,rnd.uniform(.1,.93))+off*rnd.uniform(.045,.38)+normal*rnd.uniform(.002,.11)*height
            plate(G,l,r,tip)
            plate(S,l,tip,tip.lerp(r,.044))
    if detail and width>1.2:
        # Blackened service duct, warm broken interior strip and hanging cable.
        p=a.lerp(d,.73)-inset*.72
        q=b.lerp(c,.73)-inset*.72
        tube(M,p,q,.059,n=6)
        tube(A,p.lerp(q,.16),p.lerp(q,.23),.063,n=6)
        for k in range(round(width/1.7)):
            p=a.lerp(b,(k+.38)/(width/1.7))-inset*.49
            tube(D,p,p+(d-a)*.91+normal*.13,.062,n=6)
        p=d.lerp(c,.22)
        q=d.lerp(c,.81)
        swept(B,droop(p,q,height*.77),.037,5)
        tube(I,q,q+Vector((.23,-.23,-height*.61)),.057,n=5)

def break_glass(first,center,radius,seed,detail=False):
    # Crop the original ribbon in its own tangent space. Long straight edges
    # are a single quad in the pristine kit, so keep both untouched ends.
    rnd=random.Random(seed)
    for i in range(first,len(faces)):
        if ids[i]!=J:continue
        a,b,c,d=[Vector(verts[j]) for j in faces[i]]
        p,q=(a+d)*.5,(b+c)*.5
        v=q-p
        t=(Vector(center)-p).dot(v)/v.length_squared
        extent=radius**2-(p+v*t-Vector(center)).length_squared
        if extent<=0:continue
        half=sqrt(extent)/v.length
        lo=max(0,t-half)
        hi=min(1,t+half)
        if hi<=lo or (hi-lo)*v.length<.12:continue
        if lo*v.length<.12:lo=0
        if (1-hi)*v.length<.12:hi=1
        # Replace the original glass polygon with a recessed black reveal.
        normal=(b-a).cross(d-a).normalized()
        depth=min(v.length*.4,(d-a).length*.55)
        ids[i]=B
        strips.pop(i,None)
        k=len(verts)
        verts.extend(u-normal*(depth+.08) for u in (a,b,c,d))
        faces[i]=tuple(range(k,k+4))
        for l,r in ((0,lo),(hi,1)):
            if r<=l:continue
            bays=max(1,round((r-l)*v.length/(d-a).length))
            strips[len(faces)]=((0,0),(bays,0),(bays,1),(0,1))
            plate(J,a.lerp(b,l),a.lerp(b,r),d.lerp(c,r),d.lerp(c,l))
        glass_gap(a.lerp(b,lo),a.lerp(b,hi),d.lerp(c,hi),d.lerp(c,lo),depth,rnd,detail)

def fissure(points,w):
    for j,(p,q) in enumerate(zip(points,points[1:])):
        p,q=Vector(p),Vector(q)
        v=Vector((w,0,0))
        plate(B,p-v,p+v,q+v,q-v)
        plate(S,p+v,p+v*1.24,q+v)
        if j%2:
            plate(D,p-v,p,q-Vector((w*4,0,0)))
        w*=.85

def spill(x,y,span,seed,scale=1):
    rnd=random.Random(seed)
    # Broken sandwich panel cores and torn fasteners under the glass.
    for j in range(17):
        u=x+rnd.uniform(-span,span)
        v=y-rnd.uniform(0,1.64)*scale
        r=scale*rnd.uniform(.09,.62)
        ring_pts=[(u+r*cos(t),v+.71*r*sin(t),.012) for t in (0,1.28,2.44,4.61,5.72)]
        link([ring_pts,[(p+.18*r,q+.14*r,r*rnd.uniform(.19,.69)) for p,q,z in ring_pts]],
             rnd.choice(('Weathered',D,M)))
        if j%4==0:tube(I,(u,v,.097),(u+r*1.6,v+.71,r*.9),.034,n=5)
    for i in range(39):
        u=x+rnd.uniform(-span,span)
        v=y-rnd.uniform(.1,3.46)*scale
        a=rnd.uniform(0,tau)
        r=scale*rnd.uniform(.081,.55)
        if i%4==0:
            box(rnd.choice((D,I,Q)),u,v,.17*r,r*2,r*1.37,r*.54,rot=a,tilt=rnd.uniform(-.51,.51))
        else:
            plate(rnd.choice((G,S,G,I)),(u,v,.034),(u+r*cos(a),v+r*sin(a),.046),
                  (u-.46*r*sin(a),v+.46*r*cos(a),.04+r*.37))

def sink(first,side,hinge,above,slope):
    # Slumped wing with the opposite end still carried by its own columns.
    for i in range(first,len(verts)):
        x,y,z=verts[i]
        over=max(0,x*side-hinge)
        t=max(0,min(1,(z-above)*.42))
        if over and t:
            fall=over*slope*t
            verts[i]=(x+side*.17*fall,y+.13*fall,z-fall)
