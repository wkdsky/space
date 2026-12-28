"""Layered eroded desert ranges, crater blocks and launch pad guard rails."""
from mathutils import noise as terrain_noise

def stone_noise(x,y,z=0):
    return terrain_noise.noise(Vector((x,y,z)),noise_basis='PERLIN_ORIGINAL')

def erode_rim():
    # Split the old silhouettes on shared edges. Displacement is continuous in
    # object space, including across face boundaries. Leave molten surfaces flat.
    import bmesh
    mesh=bmesh.new()
    points=[mesh.verts.new(v) for v in verts]
    for f,m in zip(faces,ids):
        mesh.faces.new([points[i] for i in f]).material_index=['Basalt',K,L].index(m)
    bmesh.ops.triangulate(mesh,faces=list(mesh.faces))
    bmesh.ops.subdivide_edges(mesh,edges=list(mesh.edges),cuts=3,use_grid_fill=True)
    mesh.normal_update()
    for v in mesh.verts:
        if v.co.z<-.1 or any(f.material_index==2 for f in v.link_faces):continue
        x,y,z=v.co
        d=stone_noise(x*.28,y*.28,z*.65)+.43*stone_noise(x*.87,y*.87,z*1.72)
        v.co+=v.normal*min(.87,min(e.calc_length() for e in v.link_edges)*.48)*d
    mesh.verts.index_update()
    verts[:]=[tuple(v.co) for v in mesh.verts]
    faces[:]=[tuple(v.index for v in f.verts) for f in mesh.faces]
    ids[:]=[['Basalt',K,L][f.material_index] for f in mesh.faces]
    strips.clear()
    mesh.free()

def uplift_beds():
    # Work in metres. Undo the anisotropic scale of the old, low crater only
    # at export. Each slab tapers below the salt pan at its outer hinge.
    rock=random.Random(17931)
    def bed(angle,radius,span,run,lift,depth,hot):
        c,s=cos(angle),sin(angle)
        skew=rock.uniform(-.38,.38)
        dip=rock.uniform(-.25,.25)
        twist=rock.uniform(-.32,.32)
        phase=rock.uniform(0,50)
        nu,nv=(16,26) if lift>60 else (8,11) if lift>18 else (5,6)
        def point(i,j,h,bevel):
            u=i/nu
            v=2*j/nv-1
            grain=stone_noise(u*4,v*3,phase)
            top=stone_noise(u*2,v*1.6,phase+.7)
            edge=stone_noise(0,v*2.1,phase+2)
            # The broken end projects over the void. The core below the
            # overhang narrows back towards the buried outer end.
            radial=radius+run*(u+skew*v*.4+(1-u)*(.16*edge+.16*v*v+.27*(1-h)))
            lateral=span*(.5*v*(1-.21*u+.068*grain)+twist*u+.04*edge)
            height=lift*(1-u)**1.27*(1+dip*v+.21*top+.084*grain-.14*v*v)
            height+=depth*((h-1)*(.96-.39*u)+.054*grain)-4.6*u
            radial+=bevel*(2*u-1)
            lateral+=bevel*v
            return ((radial*c-lateral*s)/9,(radial*s+lateral*c)/9,(height+5.8)/.94)
        def surface(rows,mat,flip=False):
            n=len(rows[0])
            f=[]
            for i in range(len(rows)-1):
                for j in range(n-1):
                    a=i*n+j
                    b=a+n
                    # Prefer the diagonal with the wider minimum angle at
                    # the folded edge, including the thin recessed middle bed.
                    def quality(tris):
                        result=1.
                        for indices in tris:
                            p,q,r=(Vector(rows[k//n][k%n]) for k in indices)
                            score=(q-p).cross(r-p).length_squared/max((p-q).length_squared,
                                (p-r).length_squared,(q-r).length_squared)**2
                            result=min(result,score)
                        return result
                    f.extend(max(((a,b,b+1),(a,b+1,a+1)),((a,b,a+1),(a+1,b,b+1)),key=quality))
            poly(sum(rows,[]),[tri[::-1] for tri in f] if flip else f,mat)
        # Fractured basalt, pale sedimentary seam, a recessed glowing split
        # and a chipped lid. The exact same vertices meet along each edge.
        rim=([(0,j) for j in range(nv+1)]+[(i,nv) for i in range(1,nu+1)]+
             [(nu,j) for j in reversed(range(nv))]+[(i,0) for i in reversed(range(1,nu))]+[(0,0)])
        for h,m,reverse in [(1,K,False),(0,'Basalt',True)]:
            surface([[point(i,j,h,0) for j in range(nv+1)] for i in range(nu+1)],m,reverse)
        t=rock.uniform(.43,.62)
        for low,high,mat in [((0,0),(t-.12,.63),'Basalt'),((t-.12,.63),(t,-.38),K),
                             ((t,-.38),(t+.052,-.38),L if hot else 'Basalt'),
                             ((t+.052,-.38),(.86,.55),'Basalt'),((.86,.55),(1,0),K)]:
            surface([[point(i,j,h,b) for i,j in rim] for h,b in (low,high)],mat)
    # Broken fans, seen obliquely across the beam. Leave the central approach
    # and the processing plant clear and interrupt the silhouette with gaps.
    for degrees,r,h,w in [(-148,524,28,74),(-130,551,38,81),(-116,578,45,62),
                           (-104,529,31,69),(-91,526,19,53),(-77,508,13,62),
                           (-61,546,28,75),(-47,579,42,83),(-33,542,36,52),
                           (-14,546,24,57),(17,532,32,93),(51,566,27,64),
                           (83,548,23,74),(113,538,30,73),(156,568,35,86)]:
        a=math.radians(degrees)
        run=rock.uniform(63,89)
        bed(a,r,w,run,h,h*.65,True)
        for sign in (-1,1):
            j=a+sign*w*rock.uniform(.42,.69)/r
            bed(j,r+rock.uniform(6,32),w*rock.uniform(.31,.65),run*.76,
                h*rock.uniform(.41,.88),h*.48,sign==1)
        for j in range(4):
            bed(a+rock.uniform(-.08,.08),r+rock.uniform(39,74),rock.uniform(9,26),
                rock.uniform(16,35),rock.uniform(6,14),7,False)

    # An outer shock has raised isolated plates beyond the glare. The road
    # through the middle and the industrial pads sit in the two unbroken arcs.
    for degrees,r,h,w in [(-119,746,66,149),(-104,765,111,238),(-94,749,49,93),
                           (-66,769,74,149),(-54,759,97,218),(-42,742,55,105)]:
        a=math.radians(degrees)
        bed(a,r,w,h*1.64,h,h*.83,True)
        bed(a-.077,r+36,w*.53,h*1.87,h*.64,h*.55,False)
        bed(a+.073,r+51,w*.47,h*1.36,h*.42,h*.42,True)
        for j in range(5):
            bed(a+rock.uniform(-.06,.06),r+rock.uniform(41,76),rock.uniform(8,23),
                rock.uniform(13,24),rock.uniform(4,10),6,False)

def ranges():
    # A continuous salt pan and isolated low alluvial fans, with open sky between.
    decal('Badlands',0,0,-.62,14000,14000)
    for x,y,w,d,h,rot in [(-1990,1040,830,282,34,-.14),(2370,428,710,440,29,.55),
                           (-1510,-1610,714,330,24,.11),(732,-2370,920,364,41,.04),
                           (1240,2150,510,285,19,.3),(-1390,638,390,201,8,.56),
                           (880,-628,535,210,9,-.47),(-960,-369,330,142,6,.32)]:
        rows=[]
        for j in range(29):
            row=[]
            v=j/14.-1
            for i in range(81):
                u=i/40.-1
                px=x+w*u*cos(rot)-d*v*sin(rot)
                py=y+w*u*sin(rot)+d*v*cos(rot)
                a=stone_noise(px*.0047,py*.0047,.47)
                b=stone_noise(px*.019,py*.019,3.83)
                c=stone_noise(px*.042,py*.042,.62)
                t=max(0,1.-u*u-v*v)
                z=h*t*t*(.83+.51*a+.23*b+.072*c)-1.5
                row.append((px,py,z))
            rows.append(row)
        poly(sum(rows,[]),[(k,k+1,k+82,k+81) for j in range(28) for k in range(81*j,81*j+80)],'Badlands')
    save('Playa',0)

def perimeter():
    # Original 52 lower modules remain in place. Supply the six absent spans
    # on either flank, then carry the posts and tension rails around the corners.
    for side in range(4):
        a=side*pi/2
        def bar(m,u,r,z,w,d,h,b=0):
            box(m,u*cos(a)-r*sin(a),u*sin(a)+r*cos(a),z,w,d,h,b,a)
        for j in range(16):
            u=j*4-30
            if side%2 and abs(u)<12:
                bar(D,u,32,.25,4,.42,.5,.07)
                for dx in (-1.85,1.85):
                    bar(W,u+dx,32,.61,.24,.45,1.22,.05)
                    bar(A,u+dx,32,1.245,.16,.28,.065)
                for z in (.65,1.1):bar(M,u,32,z,3.8,.13,.094)
            bar('Rubber',u,31.78,.25,3.35,.054,.26)
            for offset in (-1.41,1.41):
                bar(O,u+offset,31.741,.25,.33,.04,.16)
            bar(I,u-2,32,1.49,.165,.19,1.98,.035)
            bar(Q,u-2,32,2.4,.26,.32,.24,.052)
            if j%2==0:
                bar(D,u-2,32,2.55,.35,.39,.1,.024)
                bar(A,u-2,32,2.65,.2,.24,.13,.04)
            for z in (1.43,1.73,2.03):bar(M,u,32,z,4,.037,.037)
        bar(D,0,32,2.32,64,.137,.13)
        bar(S,0,32,2.405,64,.155,.045)
        bar(Q,-32,32,.67,.43,.43,1.34,.065)
    save('SecurityRail',0)

