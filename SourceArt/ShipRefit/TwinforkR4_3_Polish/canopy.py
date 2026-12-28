# Retain the production actuators, carriage, displays and trays in their existing frames.
station=source('stations')
station=station.replace("(-47,1.6),(50,1.6)","(-47,1.6),(45,1.6),(48,2.2),(50,2.2)")
run43(station[:station.index('    for a in [-1,1]:\n        # Fixed rails')]+"""
    for a in (-1,1):
        bar((a*(L-1),-101,0),(3,146,114),'magnesium')
        bar((0,-105,a*58),(2*L-3,138,1.5),'graphite')
        for i in range(5):
            y=-151+26*i
            bar((a*(L-3),y,0),(1.8,7,97),'foil')
            bar((a*(L-4),y,0),(1.3,2,75),'display' if i%2==0 else 'copper')
            for j in [-1,1]:
                bar((a*(L-4),y,44*j),(2.1,16,6),'graphite')
        for j in range(4):
            bar((a*(L-17),-168,29+j*4),(17,3,1.9),'nickel')
        for z in [-48,48]:
            bar((a*27,-167,z),(50,2,1.4),'ion')
        # Split trunnion pins just inside the upper lip.
        tube((a*(L-9),-17,52),X,3.65,13.3,'magnesium')
        trim((a*(L-6),-17,52),X,3.9,1,2,'copper')
        bar((a*(L-3),-27,53),(4,23,8),'foil')
    item('UpperDoor')
    for a in (-1,1):
        x=a*(L-20)
        box((x,-6.7,-13),(6,8.0,14),'magnesium',1.1)
        box((a*(L-29),-4.6,-50),(3,3.8,58),'foil',.85)
        box((a*(L-29),-6.6,-50),(1,.64,47),'display',.28)
        tube((x,-11,-9),X,3.4,8,'foil')
        trim((x,-11,-9),X,3.6,1,2,'orange')
    label(code,0,2,-45 if wm else -82,7,'graphite')
    blade((23,2,-45 if wm else -82),5,1.2,c)
""" +station[station.index("    item('Body')"):])
