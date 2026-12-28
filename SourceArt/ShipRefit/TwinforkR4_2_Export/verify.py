def combine42(pairs):
    vs=[];fs=[]
    for pts,faces in pairs:
        n=len(vs)
        vs.extend(pts)
        fs.extend((a+n,b+n,c+n) for a,b,c in faces)
    return vs,fs
def transformed(g,tf):return ([tf@p for p in g[0]],g[1])
def check42():
    reports=[]
    for level,lib in enumerate(lods):
        g={key:data(me) for key,me in lib.items()}
        def get(n,tf=T()):return transformed(g[n],tf)
        def merged(keys):return combine42(get(n,w) for n,w,r in placements if keys(n,w,r))
        def show(k,v):
            report[k]=v
            print('BVH',level,k,v,flush=True)
        report={}
        reports.append(report)
        show('ground_cm',min(p.z for p in merged(lambda n,w,r:r=='GearFoot')[0]))
        show('belly_clearance_cm',127+min(p.z for p in g[hull('MainCannon')][0]))
        cabin=merged(lambda n,w,r:r=='cabin')
        far=combine42([g[hull('ForkArmorBays')],merged(lambda n,w,r:r!='cabin' and n!=hull('ForkArmor') and r not in ('pin','slide','eject'))])
        for name,dx,retract,raiseZ,push in [('locked',0,0,0,0),('eject',120,158,32,120),('half',500,158,32,50),('separated',1000,158,32,0)]:
            free=combine42(get(n,T(0,retract*(1 if w.translation.y>0 else -1),raiseZ if r=='pin' else 0)@w if r!='eject' else T(push)@w) for n,w,r in placements if r in ('slide','pin','eject'))
            ta=tree(transformed(cabin,T(dx)));tb=tree(combine42([far,free]))
            hits=len(ta.overlap(tb))
            show('cabin_vs_equipped_frame_'+name,hits)
            if hits:
                for n,w,r in placements:
                    if r=='cabin' and tree(get(n,T(dx)@w)).overlap(tb):print('HIT',name,n,[(m,len(tree(get(n,T(dx)@w)).overlap(tree(get(m,u))))) for m,u,parent in placements if parent!='cabin' and tree(get(n,T(dx)@w)).overlap(tree(get(m,u)))])
        skin=tree(g[hull('CabinArmor')])
        for n,w,r in placements:
            if r=='cabin' and n not in [hull('CabinFrame'),hull('CabinArmor')]:
                hits=skin.overlap(tree(get(n,w)))
                if n=='SM_Ship_CentralTerminal':
                    assert abs(min(pt.x for pt in get(n,w)[0])-302)<.001
                    hits=skin.overlap(tree(get(n,T(.002)@w)))
                if hits:print('SKIN',n,w.translation,len(hits),[tuple(round(f,1) for f in g[hull('CabinArmor')][0][g[hull('CabinArmor')][1][i][0]]) for i,j in hits[:2]])
                report.setdefault('cabin_mounts',{}).setdefault(n,[]).append(len(hits))
        seat=[(n,tree(get(n,w))) for n,w,r in placements if n.startswith(('SM_Comms','SM_Ship_Central'))]
        show('comms_terminal_pairs',[(a,b,len(x.overlap(y))) for (a,x),(b,y) in itertools.combinations(seat,2) if x.overlap(y)])
        fixed=tree(g[hull('ForkArmorBays')])
        for n,w,r in placements:
            if r=='ship' and ('Laser_Mount' in n or 'Nose_RecessHousing' in n):
                hits=fixed.overlap(tree(get(n,w)))
                report.setdefault('fork_mounts',{}).setdefault(n,[]).append(len(hits))
                if hits:print('FORK',n,w.translation,len(hits),[tuple(round(f,1) for f in g[hull('ForkArmorBays')][0][g[hull('ForkArmorBays')][1][i][0]]) for i,j in hits[:3]])
        fuel=geom(obs(3),flipY)
        saddle=get(dock('Weapon','Mount'),stations42['Weapon'])
        show('fuel_longitudinal_cm',round(min(p.x for p in fuel[0])-max(p.x for p in saddle[0]),4))
        show('fuel_conservative_cm',round(228-21-max(p.x for p in saddle[0]),4))
        show('fuel_to_saddle_BVH',len(tree(fuel).overlap(tree(saddle))))
        # Test deployment on both sides. Evaluate rods in their own scaled frames at every sample.
        for kind,root in stations42.items():
            hit={}
            def record(a,b,A,B,i):
                over=A.overlap(B)
                if over:
                    if a+' / '+b not in hit and b!='fork':
                        print('CONTACT',kind,a,b,i,[tuple(round(v,2) for v in g[dock(kind,a)][0][g[dock(kind,a)][1][j][0]]) for j,_ in over[:3]],flush=True)
                    h=hit.setdefault(a+' / '+b,[i,i,0]);h[1]=i;h[2]+=len(over)
            repeat=201 if 'fast' not in sys.argv else 41
            poses=[dock_pose(kind,i/(repeat-1)) for i in range(repeat)]
            cache={}
            for i,pose in enumerate(poses):
                bodies={}
                for k,tf in pose.items():
                    key=(k,tuple(sum((list(r) for r in tf),[])))
                    if key not in cache:
                        mesh=get('SM_Dock_Strut' if k.startswith('Rod') else dock(kind,k),root@tf)
                        cache[key]=tree(mesh)
                        if k!='Mount':record(k,'fork',cache[key],fixed,i)
                    bodies[k]=cache[key]
                for a,b in itertools.combinations(bodies,2):
                    record(a,b,bodies[a],bodies[b],i)
            show(kind+'_'+str(repeat),hit)
        # Whole hardpoint envelope. The arm pairs are limited, the roof is free in yaw.
        for idx,(x,y,z,k) in enumerate(mounts):
            faults=[]
            mount=tree(g[laser(['Mount','MountAft','MountRoof'][idx])])
            panel=skin if idx==2 else fixed
            for yaw in (range(0,360,15) if idx==2 else [-6,0,6]):
                yaw_tf=R('Z',yaw)
                if mount.overlap(tree(get(laser('Cradle'),yaw_tf))):faults.append(('base',yaw))
                for pitch in ([-8,0,40,80] if idx==2 else [-6,0,6]):
                    for back in [0,6]:
                        local=yaw_tf@T(0,0,48)@R('Y',-pitch)@T(-back)
                        for s in ([1] if not y else [-1,1]):
                            world=T(x,s*y,z)@Mat.Scale(k,4)@local
                            if panel.overlap(tree(get(laser('Gun'),world))):faults.append(('skin',yaw,pitch,back))
            show('hardpoint_'+str(idx),faults[:5])
        for top in [True,False]:
            label='turret' if top else 'nose'
            def meshkey(a):return laser(a) if top else nose(a)
            ma=tree(g[meshkey('Mount' if top else 'Housing')])
            cr=tree(g[laser('Cradle')])
            hit={}
            pitches=list(range(-8,81,4)) if top else [-6,0,6]
            yaws=[0] if top else [-6,0,6]
            for y,p,b in itertools.product(yaws,pitches,[0,6]):
                tf=R('Z',y)@(T(0,0,48) if top else T(32))@R('Y',-p)@T(-b)
                gun=tree(get(meshkey('Gun' if top else 'Barrel'),tf))
                for name,base42 in [('mount',ma)]+([('cradle',cr)] if top else []):
                    if gun.overlap(base42):hit.setdefault(name,[]).append((y,p,b))
            show(label,{k:(len(v),v[:3]) for k,v in hit.items()})
    return reports
report42=check42()
for report in report42:
    for k,v in report.items():
        if k in ('ground_cm','belly_clearance_cm','fuel_longitudinal_cm','fuel_conservative_cm'):continue
        if k in ('fork_mounts','cabin_mounts'):assert not any(any(q) for q in v.values()),(k,v)
        else:assert not v,(k,v)
