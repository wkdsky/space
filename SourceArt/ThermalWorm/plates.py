import numpy as np

def resolve(points, movable):
    """Separate the convex hulls along local plate axes and their bisectors.
    Lock the collar and tail. Work across the entire shot to smooth travel."""
    centers=points.mean(axis=2)
    offsets=np.zeros_like(centers)
    _,basis=np.linalg.eigh((points-centers[:,:,None]).transpose(0,1,3,2)@(points-centers[:,:,None]))
    basis=basis.swapaxes(-1,-2)
    dist=np.linalg.norm(centers[:,:,None]-centers[:,None,:],axis=-1)
    f,a,b=np.where(np.triu(dist<.34,1))
    keep=a<movable
    f,a,b=[x[keep] for x in (f,a,b)]
    axis=centers[f,b]-centers[f,a]
    A=basis[f,a];B=basis[f,b]
    dirs=np.concatenate((axis[:,None],A,B,A+B,A-B),axis=1)
    dirs/=np.maximum(1.e-8,np.linalg.norm(dirs,axis=-1,keepdims=True))
    dirs*=np.where((dirs*axis[:,None]).sum(-1)<0,-1.,1.)[:,:,None]
    d=dirs.swapaxes(-1,-2)
    gap=(points[f,b]@d).min(axis=1)-(points[f,a]@d).max(axis=1)
    gap[np.linalg.norm(dirs,axis=-1)<.99]=-1
    pairs=np.arange(len(f))
    for step in range(220):
        if step<150:
            offsets[1:-1]=.5*offsets[1:-1]+.25*(offsets[:-2]+offsets[2:])
        if 5<step<175:
            delta=np.diff(offsets,axis=0)
            excess=delta*np.maximum(0,1-.023/np.maximum(.0001,np.linalg.norm(delta,axis=2,keepdims=True)))
            offsets[:-1]+=.37*excess
            offsets[1:]-=.37*excess
        if step<35 or step%6==0:
            g=gap+((offsets[f,b]-offsets[f,a])[:,None]*dirs).sum(axis=-1)
            selected=g.argmax(axis=-1)
            direction=dirs[pairs,selected]
            limit=.002-gap[pairs,selected]
        need=limit-((offsets[f,b]-offsets[f,a])*direction).sum(-1)
        mask=need>0
        v=direction[mask]*need[mask,None]*.33
        np.add.at(offsets,(f[mask],a[mask]),-v)
        np.add.at(offsets,(f[mask],b[mask]),v)
        offsets[:,:movable,2]=np.maximum(offsets[:,:movable,2],.002-points[:,:movable,:,2].min(axis=2))
        offsets[:,movable:]=0.
    print('Plate movement',np.linalg.norm(offsets,axis=2).max(),'speed',np.linalg.norm(np.diff(offsets,axis=0),axis=2).max(),'residual',need.max(),flush=True)
    return offsets[:,:movable]
