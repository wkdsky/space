W='FIT   /   Weapons'
D='FIT   /   Docks'
F='FIT   /   Open skins'
group(W)
for x,y,z,k in [(x,y,z,1) for y in (-520,520) for x,z in [(130,130),(-320,135)]]+[(-120,0,238,1.2)]:
    for n in ('Mount','Cradle','Gun'):
        part('SM_Laser_'+n,(x,y,z+(48*k if n=='Gun' else 0)),k=k)
    turn('Saddle',(x,y,z),Z,[(-43,32),(-28,43),(-10,39),(-6,43),(0,42)],'graphite',48,bev=1)
    ring((x,y,z-4),Z,42,3,2,'orange')
for y in [-520,520]:
    part('SM_Nose_RecessHousing',(648,y,6))
    part('SM_Nose_RecessBarrel',(678,y,6))
    oval('Beak adapter',[(606,y,-3,35,25),(621,y,0,64,35),(641,y,5,73,42),(649,y,6,73,42),(650,y,6,71,40)],'graphite')
part('SM_Mech_MainCannon',(0,0,-65))
for x in (-190,0,184):
    box((x,0,-51),(27,164,17),'graphite',4,'Main crosshead')
    for s in (-1,1):rod((x,60*s,-56),(x,111*s,-25),7,'foil')
group(D)
# Source meshes face +Y. The starboard module is a yawed copy, maintaining screen handedness.
mods=[('Material',-65,-1,136),('Weapon',125,1,154)]
docksets={}
for kind,x,s,width in mods:
    group(D);before=set(layer.objects)
    p=V((x,s*646,-5));yaw=pi if s<0 else 0
    def dockpart(n,y,z,roll=0):
        return part('SM_Dock_'+kind+'_'+n,p+Y*y*s+Z*z,yaw,roll=radians(roll))
    dockpart('Mount',0,0)
    # Station ID and status LEDs on the stationary rack.
    text('01    /    MATTER' if s<0 else '02    /    ARMAMENT',p+Y*s*.38+Z*23,8,Y*s)
    for i in range(8):
        box(p+X*(i-3.5)*9+Y*s*.35+Z*13,(6,.52,1.2),'foil' if i>=4 else 'gold' if s>0 else 'ion',.2)
    dockpart('Body',35,-110);dockpart('Screen',65,-90,8);dockpart('Tray',65,-130)
    for a in [-1,1]:
        # Shutters slide behind a lightweight secondary fairing on the installed module.
        box(p-Y*s*35+Z*a*83,(width+6,43,55),'graphite',8,'Shutter pocket')
        box(p-Y*s*5+Z*a*83,(width+3,7,54),'graphite',3,'Shutter hood')
        for j in range(3):
            box(p-Y*s*1.4+Z*a*(66+6*j),(width-19-13*j,2,2.8),'foil',.94,'Rail')
        dockpart('UpperDoor' if a>0 else 'LowerDoor',-12,54*a)
        A=p+X*a*53-Y*s*65+Z*28;B=p+X*a*53+Y*s*31-Z*85
        rod(A,B,2,'nickel');rod(A,A.lerp(B,.5),3,'graphite')
        # Sealed transition from the curved pressure skin to the planar rack.
        box(p+X*a*(width/2+1)-Y*s*24,(5,49,118),'graphite',1.7)
        box(p+Z*a*58-Y*s*39,(width+5,49,4),'foil',1)
        box(p+Z*a*58+Y*s*0.1,(width-8,2,2),'orange' if s>0 else 'teal',.6)
    docksets[kind]=list(set(layer.objects)-before)
    group(F)
    original=next(o for o in C['01   /   Pressure skins'].objects if o.name.endswith(str(s)) and ('-1' in o.name)==(s<0))
    shell=original.copy();layer.objects.link(shell);shell.name='Removable inner liner | '+kind
    # An installed module replaces the wall inside its own frame only. Stock skins stay intact.
    cut=box(p-Y*s*80,(width+1,198,114.5),'graphite',0,'Bay volume')
    mod=shell.modifiers.new('Service aperture','BOOLEAN');mod.operation='DIFFERENCE';mod.object=cut;mod.solver='EXACT'
    slot=box(p+Y*s,(width-2,33,222),'graphite',0,'Bay volume')
    track=shell.modifiers.new('Shutter return','BOOLEAN');track.operation='DIFFERENCE';track.object=slot;track.solver='EXACT'
    slot.hide_render=True;slot.hide_set(True);slot.display_type='WIRE'
    cut.hide_render=True;cut.hide_set(True);cut.display_type='WIRE'
group('Datum   /   Collision')
for n in ('Cabin','Left','Right','Bridge'):
    o=part('SM_Refit_Col_'+n,(0,0,0));o.display_type='WIRE'
group('09   /   Livery')
for ob in list(C['02   /   Aero'].objects):
    if ob.name.startswith(('Ink | T','Ink | 0','Slash')):
        C['02   /   Aero'].objects.unlink(ob);layer.objects.link(ob)
stock=[k for k in C if k[0]=='0']
for n in (W,D,F,'Datum   /   Collision'):C[n].hide_render=True
