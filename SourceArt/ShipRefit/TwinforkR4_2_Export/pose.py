"""UE component transforms in a right handed local work frame with the same numeric XYZ."""
def T(x=0,y=0,z=0):return Mat.Translation((x,y,z))
def R(axis,a):return Mat.Rotation(radians(a),4,axis)
def dock_pose(kind,t):
    def phase(a,b):
        u=min(1,max(0,(t-a)/(b-a)))
        return u*u*(3-2*u)
    d=phase(0,.18)
    p=V((0,-150+215*phase(.10,.50),15)).lerp(V((0,35,-110)),phase(.46,.70))
    f=phase(.7,1)
    result=dict(Mount=T(),Body=T(*p),
        UpperDoor=T(0,-12*min(4*d,1),54*d),LowerDoor=T(0,-12*min(4*d,1),-54*d),
        Screen=T(*p)@T(0,65-35*f,20)@R('X',188*f-180),
        Tray=T(*p)@T(0,46-16*f,-20)@R('X',90*(1-f)))
    for i in (-1,1):
        a=V((i*(53 if kind=='Material' else 62),-65,28))
        b=p+V((a.x,-4,25))
        result['Rod'+str(i)]=T(*((a+b)*.5))@(b-a).to_track_quat('Z','Y').to_matrix().to_4x4()@Mat.Diagonal((1,1,max(.01,(b-a).length/100),1))
    return result
