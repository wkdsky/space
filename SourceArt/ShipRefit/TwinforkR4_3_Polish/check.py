# All moving joint transforms follow BP_Twinfork_R1 overrides, including the slide/hinge overlap.
def gear_sweep(lib,level):
    def ease(t):
        t=min(1,max(t,0))
        return 2*t*t if t<.5 else 1-2*(1-t)**2
    def points(me):
        v=np.array([p.co[:] for p in me.vertices])
        f=np.array([t.vertices[:] for t in me.loop_triangles])
        return v,f
    def fast_tree(v,f):return BVHTree.FromPolygons(v.tolist(),f.tolist(),all_triangles=True)
    def move(v,tf):return v@np.array(tf)[:3,:3].T+np.array(tf.translation)
    count=41 if 'fast' in sys.argv else 201
    hit={}
    v,f=points(lib[hull('ForkArmorBays')])
    for x in (250,-470):
        legs=[points(lib[hull('Gear'+s)+('Rear' if x<0 else '')]) for s in ['Upper','Shin','Foot']]
        for y in (-555,555):
            subset=f[(v[f][:,:,2].min(axis=1)<-23)&(np.abs(v[f][:,:,0]-x).min(axis=1)<180)&(np.abs(v[f][:,:,1]-y).min(axis=1)<70)]
            fixed=fast_tree(v,subset)
            for i in range(count):
                fold=ease(i/(count-1))
                slide=ease(fold/.42)
                hip=T(x,y,-62)@R('Y',-92*ease((fold-.28)/.72))
                knee=hip@T(0,0,-70+34*slide)
                ankle=knee@T(0,0,-40)@R('Y',92*slide)
                for j,(tf,(pts,faces)) in enumerate(zip((hip,knee,ankle),legs)):
                    if (x,y,j) in hit:continue
                    world=move(pts,tf)
                    if world[:,2].max()<-99:continue
                    # Broad phase using the exact box of the moving part.
                    lo=world.min(axis=0);hi=world.max(axis=0)
                    near=np.all((v[subset].max(axis=1)>=lo)&(v[subset].min(axis=1)<=hi),axis=1)
                    if not near.any():continue
                    overlaps=fixed.overlap(fast_tree(world,faces))
                    if overlaps:hit[x,y,j]=(i,world[faces[overlaps[0][1]][0]].round(2).tolist())
    print('GEAR',level,count,hit,flush=True)
    return hit
validation=source('verify').replace("and b!='fork'","")
# Add exact part to gear and fuel checks. Reverse travel samples the identical alpha sequence backwards.
validation=validation.replace("        for kind,root in stations42.items():","""        supports=tree(merged(lambda n,w,r:r.startswith('Gear')))
        port=tree(fuel)
        for kind,root in stations42.items():
            clearance=1e6""").replace("                        if k!='Mount':record(k,'fork',cache[key],fixed,i)","""                        record(k,'gear',cache[key],supports,i)
                        record(k,'fuel',cache[key],port,i)
                        clearance=min(clearance,min(p.z+192-math.tan(radians(5))*math.hypot(p.x-root.translation.x,p.y-root.translation.y) for p in mesh[0]))
                        if k!='Mount':record(k,'fork',cache[key],fixed,i)""").replace("            show(kind+'_'","""            print('SLOPE5',level,kind,clearance,flush=True)
            assert clearance>0
            show(kind+'_'""")
validation=validation.replace("enumerate(poses):","enumerate(poses+poses[-2::-1]):")
run43(validation[:validation.index('for report in report42:')])
for level,lib in enumerate(lods):
    report42[level]['gear_sweep']=gear_sweep(lib,level)
if 'export' in sys.argv:run43(validation[validation.index('for report in report42:'):])
