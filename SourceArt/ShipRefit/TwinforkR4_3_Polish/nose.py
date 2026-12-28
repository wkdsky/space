# Match the squircle tangent to the central display and roll into the outer ceramic cheeks.
group('Flight bezel')
def collar(rows,m):
    return form('Bezel',(0,0,5),X,rows,m,.216,128,True)
collar([(302.1,72,52),(304,74.6,52),(309,75.8,52.4),(310.8,75.2,52.5),
        (311.6,74.5,52.2),(311.7,73.7,51.8),(311.2,72,51.8),(310,71.2,51.7),
        (309,70.4,51.55),(302.1,70.4,51.55)],'magnesium')
collar([(310,74,51.5),(311.3,74.5,52.15),(311.8,74,51.95),(312,73.45,51.65),
        (311.9,72.9,51.45),(311.4,72.6,51.1),(310,72.6,51)],'nickel')
# Sweep the return as a closed, rounded slot with a recessed planar emitter.
for sign in (-1,1):
    def guide(t):
        return V((312.15-.87*t*t,sign*(85.5-2.9*t*t-.85*t),7+43*t))
    def lens(size,depth,offset,m):
        rows=[]
        for t in [-1.035,-1.029,-1.016,*np.linspace(-1,1,65),1.016,1.029,1.035]:
            w=sqrt(max(.003,1-(max(0,abs(t)-1)/.035)**2))
            p=guide(t)+X*offset
            rows.append([p+Y*(size*y*w)+X*(depth*x*w) for x,y in rim2(1,1,.55,20)])
        grid('Bezel light guide',rows,m)
    lens(4.05,1.43,-.10,'foil')
    lens(3.49,1.48,.18,'graphite')
    lens(2.42,1.06,.77,'teal')
    lens(1.22,.54,1.49,'display')
    for a in (-1,1):
        rawpipe([guide(t)+Y*(a*2.67)+X*1.32 for t in np.linspace(-.993,.993,65)],.45,'magnesium','Guide edge')
parts[hull('CabinArmor')][0].extend(layer.objects)
