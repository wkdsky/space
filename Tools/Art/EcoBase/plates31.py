import sys,io,struct,math
from io31 import *
from PIL import Image,ImageDraw,ImageFont,ImageOps,ImageFilter
from functools import lru_cache
import numpy as np
ink='#101c25';bg='#152631';line='#40505a';chalk='#f1f1e9';ice='#8adadd';gilt='#ffb060'
@lru_cache(None)
def font(size,bold=0):return ImageFont.truetype('C:/Windows/Fonts/'+['consola.ttf','bahnschrift.ttf','consolab.ttf','msyhbd.ttc'][bold],size)
def txt(im,x,y,label,size=27,c=chalk,f=0,a='lm'):
    ImageDraw.Draw(im).text((x,y),label,font=font(size,f),fill=c,anchor=a)
def material(k):return Image.open(tex/('T_Eco_'+k+'.png')).convert('RGBA')
def paste(im,img,x,y,w,h,cover=False):
    ratio=min(w/img.width,h/img.height)
    if cover:img=ImageOps.fit(img,(w,h),Image.Resampling.LANCZOS)
    elif img.size!=(w,h):img=img.resize((int(img.width*ratio),int(img.height*ratio)),Image.Resampling.LANCZOS)
    im.paste(img,(x+(w-img.width)//2,y+(h-img.height)//2),img.getchannel('A') if 'A' in img.getbands() else None)
def rule(im,x,y,w,c=line,b=2):ImageDraw.Draw(im).line((x,y,x+w,y),fill=c,width=b)
def page(i,w,h,title,sub):
    im=Image.new('RGB',(w,h),ink)
    txt(im,48,62,'ARES',47,chalk,1);txt(im,160,52,'07',30,gilt,2)
    txt(im,290,64,title,45,chalk,1)
    txt(im,w-52,64,sub+'     /     R3.1   '+str(i).zfill(2),29,ice,2,'rm')
    rule(im,48,119,w-96)
    return im
def tile(im,img,box,tag,sub='',cover=False):
    x,y,w,h=box
    ImageDraw.Draw(im).rectangle((x,y,x+w-1,y+h-1),bg)
    paste(im,img,x,y,w,h,cover)
    txt(im,x,y+h+41,tag,30,chalk,1)
    txt(im,x+w,y+h+41,sub,25,ice,0,'rm')
def panel(i,lst):
    a=lst[0]
    if i in [6,7,8,9]:
        title,sub,overview,detail={
          6:('COMMAND   /   GRID SUPERVISION','SEC-M3   /   ACCESS','Main desk','THREE BUS FEEDS'),
          7:('HABITAT   /   COMMONS','M3   /   FIELD WIRING','Dining and galley','06 SEATS    /    GALLEY   04 C'),
          8:('HABITAT   /   POD 01','M3   /   BERTH','Twin berth and workstation','MANUAL PRIVACY LOCK'),
          9:('HABITAT   /   POD 03','M3   /   BREACH','Jammed door and berth','POD 03')
        }[i]
        im=page(i,3920,1992,title,sub)
        tile(im,a,(48,154,2688,1728),'01   /   '+overview,detail)
        if i==6:
            tile(im,lst[1],(2768,154,1104,691),'02   /   POD 03    •    Inside the sill','SEC-M3')
            face=material('EmployeeID')
            pair=Image.new('RGB',(2080,512),bg)
            for j in range(2):paste(pair,face.crop((0,j*512,1024,(j+1)*512)),j*1056,0,1024,512)
            tile(im,pair,(2768,945,1104,273),'03   /   Security pass','RECTO    +    VERSO')
            tile(im,lst[2],(2768,1318,1104,564),'04   /   West gallery','CLEAR')
        if i==7:
            tile(im,lst[1],(2768,154,1104,657),'02   /   Field wiring cloth','1.84 m')
            tile(im,material('WiringBlueprint').crop((50,793,1998,1774)),(2768,909,1104,413),'03   /   Distribution detail','E-031')
            tile(im,lst[2],(2768,1420,1104,462),'04   /   Reference manuals','01 – 08')
        if i==8:
            tile(im,lst[2],(2768,154,1104,814),'02   /   Pull and indicator','STANDBY')
            tile(im,lst[1],(2768,1068,1104,814),'03   /   Thumb turn and release','INTERIOR')
        if i==9:
            tile(im,lst[1],(2768,154,1104,584),'02   /   Breach at the strike','INTERIOR')
            tile(im,lst[2],(2768,832,1104,520),'03   /   Peeled edge','SHEAR')
            tile(im,lst[3],(2768,1446,1104,436),'04   /   Bolt and wipe trace','SILL')
    if i==10:
        im=page(i,3184,3012,'RESEARCH   /   FIELD LABORATORY','M3   /   EAST WING')
        tile(im,a,(48,154,3088,1822),'01   /   Section through science deck','TOOLS   /   CULTURE   /   ASSAY   /   RF   /   ARCHIVE')
        for j,b in enumerate(lst[1:]):
            tile(im,b,(48+1558*j,2066,1530,867),['02   /   Field guide','03   /   Deep-space telemetry'][j],['B1   •   B2   •   B3   •   BM','RF   /   PATCH BAY'][j])
    if i==11:
        im=page(i,4040,4674,'CULTURE   /   BIOCONTAINMENT','M3   /   JUVENILE SERIES')
        tile(im,lst[1],(48,154,3944,1844),'01   /   Cryogenic reference series','Ø 1.50 m   /   H 3.40 m')
        for j,(key,title) in enumerate(zip(('B1','B2','B3','BM'),('Biolouse','Mantis nymph','Ice gill','Thermal worm'))):
            tile(im,lst[j+2],(48+j*993,2098,965,1206),key+'   /   '+title,'IN SITU')
        tile(im,a,(48,3402,2090,1180),'02   /   Sample preparation and containment','8.5 × 2.0 m')
        for j,k in enumerate(('B1','B2','B3','BM')):
            x,y=2170+912*(j%2),3402+608*(j//2)
            ImageDraw.Draw(im).rectangle((x,y,x+890,y+571),bg)
            paste(im,material('LabGuide'+k),x,y,572,572)
            txt(im,x+599,y+86,k,68,ice,1)
            rule(im,x+599,y+150,251)
            txt(im,x+599,y+202,('BIOLOUSE','MANTIS','ICE GILL','THERMAL WORM')[j],28,chalk,2)
            txt(im,x+599,y+254,('JUVENILE','NYMPH','JUVENILE','JUVENILE')[j],26,gilt,0)
            txt(im,x+599,y+495,'CRYO   /   0'+str(j+1),23,ice,0)
        txt(im,2170,4622,'03   /   Field guide',30,chalk,1)
        txt(im,3992,4622,'SOL 188.04',25,ice,0,'rm')
    if i==12:
        im=page(i,3880,3572,'FIELD SERVICE   /   DC DISTRIBUTION','1200 V   /   HV-07')
        tile(im,a,(48,154,1878,1198),'01   /   Tool annex','04 SPADES   +   04 SPARES')
        tile(im,lst[1],(1954,154,1878,1198),'02   /   Dual combiner','C / 01    •    55°   /   EDS')
        for j,(label,tag) in enumerate([('03   /   Cartridge','SERVICEABLE'),('04   /   Arc damage','REJECT'),('05   /   Probe spade','PX-2')]):
            tile(im,lst[j+2],(48+j*1270,1450,1244,1100),label,tag)
        tile(im,lst[6],(48,2648,1878,826),'06   /   Pickup approach','45°')
        tile(im,lst[5],(1954,2648,1878,826),'07   /   Exterior transfers','C / 01    +    C / 02')
    return im
def atlas():
    rows=[
      ['Ceramic','Ceramic_Normal','Ceramic_Roughness','Steel_Metallic','Steel_Roughness'],
      ['Fabric','Fabric_Normal','WipedBloodDecal','POD03_Damage','PodWater'],
      ['CoreBurnt','CoreBurnt_Normal','ProbeSpade','CombinerID','HabManuals'],
      ['SpecimenB1','SpecimenB2','SpecimenB3','SpecimenBM','Braid_blue'],
      ['LabGuideB1','LabGuideB2','LabGuideB3','LabGuideBM','DustBrace']]
    im=page(13,4062,4456,'MATERIAL LIBRARY   /   REVISED MAPS','ARES-07    •    PBR     /     01 – 25')
    for r,row in enumerate(rows):
        for j,k in enumerate(row):
            x=48+j*798;y=154+r*856
            t=material(k)
            color=(165,159,151) if k in ('POD03_Damage','WipedBloodDecal') else bg
            ImageDraw.Draw(im).rectangle((x,y,x+773,y+773),color)
            paste(im,t,x,y,774,774)
            txt(im,x,y+814,k,30,chalk,1)
            txt(im,x+774,y+814,str(t.width)+'²',25,ice,0,'rm')
    return im
def details():
    # Reuse the in-situ macro shot, with no second camera pass for the same ID.
    with writing([png(7),png(9)]):
        with Image.open(png(7)) as frame:seven=frame.convert('RGB')
        with Image.open(png(9)) as frame:nine=frame.convert('RGB')
        with Image.open(png(6)) as frame:card=frame.crop((2950,435,3536,835))
        # Exclude the ninth, repeated volume at the far end of the shelf.
        if seven.getpixel((2888,1650))!=Image.new('RGB',(1,1),bg).getpixel((0,0)):
            spines=seven.crop((2934,1420,3772,1882))
            ImageDraw.Draw(seven).rectangle((2768,1420,3872,1882),bg)
            paste(seven,spines,2768,1420,1104,462)
            seven.save(png(7),compress_level=4)
        if nine.getpixel((3412,1570))!=Image.new('RGB',(1,1),ink).getpixel((0,0)):
            bolt=nine.crop((2965,1446,3663,1882))
            ImageDraw.Draw(nine).rectangle((2768,1446,3872,1959),ink)
            tile(nine,bolt,(2768,1446,630,436),'04   /   Bolt and wipe trace')
            tile(nine,card,(3428,1446,444,436),'05   /   Employee ID')
            nine.save(png(9),compress_level=4)
if __name__=='__main__':
    if sys.argv[1]=='details':details();sys.exit(0)
    i=int(sys.argv[1])
    if i==13:
        with writing([png(13)]):atlas().save(png(13),compress_level=4)
    else:
        frames=[]
        while header:=sys.stdin.buffer.read(4):
            n=struct.unpack('<I',header)[0]
            frames.append(Image.open(io.BytesIO(sys.stdin.buffer.read(n))).convert('RGBA'))
        if i in (10,11) and len(frames)==2:
            sheet=frames[0].convert('RGB')
            paste(sheet,frames[1],*((48,154,3088,1822) if i==10 else (48,3402,2090,1180)))
        elif i==12 and len(frames)==4:
            sheet=frames[0].convert('RGB')
            for pic,rect in zip(frames[1:],[(48,154,1878,1198),(2588,1450,1244,1100),(48,2648,1878,826)]):
                paste(sheet,pic,*rect)
        else:sheet=panel(i,frames)
        sheet.save(png(i),compress_level=4)
