import sys,io,struct,math
from io3 import *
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
    txt(im,w-52,64,sub+'     /     R3   '+str(i).zfill(2),29,ice,2,'rm')
    rule(im,48,119,w-96)
    return im
def tile(im,img,box,tag,sub='',cover=False):
    x,y,w,h=box
    ImageDraw.Draw(im).rectangle((x,y,x+w-1,y+h-1),bg)
    paste(im,img,x,y,w,h,cover)
    txt(im,x,y+h+41,tag,30,chalk,1)
    txt(im,x+w,y+h+41,sub,25,ice,0,'rm')
def circle(im,k,x,y,w):
    buf=material(k);alpha=Image.new('L',buf.size)
    ImageDraw.Draw(alpha).ellipse((2,2,buf.width-3,buf.height-3),255)
    buf.putalpha(alpha);paste(im,buf,x,y,w,w)
def panel(i,lst):
    a=lst[0]
    if i==5:
        im=page(i,3920,2440,'M2   /   DISPERSION ARRAY','OPTICAL BENCH     •     42759   /   01')
        tile(im,a,(48,154,2678,1616),'01   /   Relay and projection','Ø 340   /   950 c-c    •    550 mm throw')
        tile(im,lst[1],(2754,154,1118,673),'02   /   Cam and lamp','90 – 180 mm')
        tile(im,lst[2],(2754,925,1118,845),'03   /   Receiver','Ø 560')
        tile(im,lst[3],(48,1857,1040,501),'04   /   Exploded view','1 + 3')
        for j in range(3):
            x=1150+j*536
            circle(im,'Decoder'+str(j+1),x,1868,464)
            txt(im,x+232,2385,'M2     /     0'+str(j+1),25,ice,2,'mm')
        for j,k in enumerate(['CamDial','Etch12']):
            x=2780+j*548;circle(im,k,x,1868,464)
            txt(im,x+232,2385,['0°    /    135°    /    270°','ETCH     /     01.2'][j],24,gilt,2,'mm')
    if i in [6,7,9]:
        im=page(i,3712,1860,{6:'COMMAND   /   GRID SUPERVISION',7:'HABITAT   /   COMMONS',9:'HABITAT   /   POD 03'}[i],{6:'SEC-M3   /   ACCESS',7:'M3   /   FIELD WIRING',9:'M3   /   BREACH'}[i])
        tile(im,a,(48,154,2512,1610),{6:'01   /   Main desk',7:'01   /   Dining and galley',9:'01   /   Section through berth and wet room'}[i],{6:'RX   •   M3   /   3 BUS',7:'06 SEATS    /    GALLEY   04 C',9:'POD 03'}[i])
        if i==6:
            tile(im,lst[1],(2592,154,1072,590),'02   /   West gallery','M3')
            badge=material('EmployeeID')
            paste(im,badge,2592,833,1072,916)
            txt(im,2592,1804,'03   /   Security pass',30,chalk,1)
            txt(im,3664,1804,'RECTO     +     VERSO',25,ice,0,'rm')
        if i==7:
            tile(im,lst[1],(2592,154,1072,976),'02   /   Field wiring cloth','1.84 m')
            img=material('WiringBlueprint')
            tile(im,img.crop((50,793,1998,1774)),(2592,1226,1072,538),'03   /   Distribution detail','E-031')
        if i==9:
            tile(im,lst[1],(2592,154,1072,850),'02   /   Interior latch','SHEAR')
            tile(im,material('POD03_Damage'),(2592,1101,520,663),'03   /   Impact')
            b=Image.new('RGB',(548,548),(164,158,147))
            paste(b,material('WipedBloodDecal'),0,0,548,548)
            tile(im,b,(3144,1101,520,663),'04   /   Sill trace')
    if i==10:
        im=page(i,3184,3012,'RESEARCH   /   FIELD LABORATORY','M3   /   EAST WING')
        tile(im,a,(48,154,3088,1822),'01   /   Section through science deck','TOOLS   /   CULTURE   /   ASSAY   /   RF   /   ARCHIVE')
        for j,b in enumerate(lst[1:]):
            tile(im,b,(48+1558*j,2066,1530,867),['02   /   Field guide','03   /   Deep-space telemetry'][j],['B3   •   B2   •   B1','RF   /   PATCH BAY'][j])
    if i==11:
        im=page(i,2944,3336,'CULTURE   /   BIOCONTAINMENT','M3   /   SCIENCE')
        tile(im,a,(48,154,2848,1682),'01   /   Negative pressure chamber and geological samples','8.5 × 2.0 m')
        tile(im,lst[1],(48,1930,2848,1320),'02   /   Cryogenic reference series','B1     •     B2     •     B3     •     BM')
    if i==12:
        im=page(i,3712,2520,'FIELD SERVICE   /   DC DISTRIBUTION','1200 V   /   HV-07')
        tile(im,a,(48,154,1794,1142),'01   /   Tool annex','04   +   04')
        tile(im,lst[1],(1870,154,1794,1142),'02   /   Dual combiner','C / 01    •    55°   /   EDS')
        for j,(label,tag) in enumerate([('03   /   Cartridge','SERVICEABLE'),('04   /   Arc damage','REJECT'),('05   /   Probe spade','Ti  /  Cu')]):
            tile(im,lst[j+2],(48+j*1215,1392,1186,1040),label,tag)
    return im
def atlas():
    rows=[
    ['WiringBlueprint','EmployeeID','HabKiosk','HabManuals','POD03_Damage','WipedBloodDecal'],
    ['HubScope1','HubScope2','HubScope3','CamDial','LampVernier','ConsoleKeys'],
    ['Etch11','Etch22','Etch33','Decoder1','Decoder2','Decoder3'],
    ['CoreModule','CoreBurnt','ProbeSpade','CombinerInterior','EDS','PV'],
    ['SpecimenB1','SpecimenB2','SpecimenB3','SpecimenBM','LabScope','LabRF'],
    ['LabGuideB1','LabGuideB2','LabGuideB3','LabStrata','LeafAtlas','Linen'],
    ['Ceramic','Ceramic_Normal','Ceramic_Roughness','Composite','Composite_Normal','Composite_Roughness'],
    ['Fabric','Fabric_Normal','Fabric_Roughness','Steel_Metallic','CoreBurnt_Emissive','Basalt']]
    im=page(13,4860,7018,'MATERIAL LIBRARY   /   SOURCE MAPS','ARES-07    •    PBR     /     01 – 48')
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
def plan():
    data=json.loads(report.read_text('utf8'));g=data['terrain']
    img=Image.open(png(2)).convert('RGB')
    w,h=img.size;scale=w/138
    def xy(x,y,*q):return round(w*.5+x*scale),round(h*.5+(16-y)*scale)
    def envelope(ext):
        m=Image.new('L',img.size)
        d=ImageDraw.Draw(m);cx,cy,rad=g['circle'];rad+=ext
        d.ellipse((*xy(cx-rad,cy+rad),*xy(cx+rad,cy-rad)),fill=255)
        for a,b,u,v in g['rectangles_center_xy_half_extents']:
            d.rounded_rectangle((*xy(a-u-ext,b+v+ext),*xy(a+u+ext,b-v-ext)),int(scale*ext),fill=255)
        return m
    from PIL import ImageChops
    for k,c in [(0,'#efebce'),(6,'#90ffea')]:
        m=envelope(k);mask=ImageChops.subtract(m.filter(ImageFilter.MaxFilter(5)),m.filter(ImageFilter.MinFilter(5)))
        if k:
            y,x=np.ogrid[:h,:w]
            mask=Image.fromarray(np.where(((x-y)%31)<18,np.asarray(mask),0).astype('uint8'))
        img.paste(c,(0,0,w,h),mask)
    d=ImageDraw.Draw(img)
    for k,col in zip('ABC',['#ff8729','#5dbdff','#ffdb3a']):
        bank=data['solar'][k];cable=bank['cable']
        pts=cable['centerline'];trace=list(map(lambda p:xy(*p),pts))
        d.line(trace,ink,13);d.line(trace,col,7)
        arc=np.cumsum(np.r_[0,np.linalg.norm(np.diff(pts,axis=0),axis=1)])
        begin,end=cable['buried_m']
        for i,t in enumerate(arc):
            if begin<t<end and int(t*1.26)%2==0:d.line((trace[i-1],trace[i]),ink,9)
        x,y=xy(*cable['break_ENU'])
        d.ellipse((x-22,y-22,x+22,y+22),ink,col,4)
        for j in [-1,1]:d.line((x-10,y-10*j,x+10,y+10*j),chalk,3)
        x,y=xy(*{'A':(-43,56.35),'B':(51,46),'C':(44,-33)}[k])
        d.rounded_rectangle((x-238,y-55,x+238,y+55),10,ink)
        txt(img,x,y-23,'%s    /    %.2f m     +%d°'%(k,cable['length_m'],bank['yaw_deg']),29,col,2,'mm')
        txt(img,x,y+22,'COVER   %g – %g m    /    X %g m'%(begin,end,cable['break_m']),23,chalk,0,'mm')
    d.rounded_rectangle((62,60,756,221),14,ink)
    txt(img,98,112,'ARES  07     /     M3    +    ENU',42,chalk,1)
    txt(img,98,177,'02     SURFACE DISTRIBUTION     /     R3',26,ice,2)
    x=w-138;d.polygon([(x,67),(x-34,193),(x,167),(x+34,193)],ink)
    txt(img,x,229,'N',40,ink,2,'mm')
    d.rounded_rectangle((60,h-258,1606,h-57),12,ink)
    for j,(color,title) in enumerate([('#efebce','FINISHED GRADE'),('#90ffea','6 m  FEATHER    /    NOMINAL'),(gilt,'X    BURIED FAULT')]):
        x=[93,518,1166][j];txt(img,x,h-198,title,29,color,2)
    rule(img,96,h-148,round(scale*20),chalk,7)
    for j in [0,10,20]:
        u=96+round(scale*j);d.line((u,h-162,u,h-133),fill=chalk,width=5)
        txt(img,u,h-98,str(j)+' m',22,ice)
    txt(img,681,h-113,'DASHED    /    SAND COVER      •      PLAN    /    1 DIV = 10 m',23,chalk)
    return img
if __name__=='__main__':
    i=int(sys.argv[1])
    if i==13:
        with writing([png(13)]):atlas().save(png(13),compress_level=4)
    else:
        frames=[]
        while header:=sys.stdin.buffer.read(4):
            n=struct.unpack('<I',header)[0]
            frames.append(Image.open(io.BytesIO(sys.stdin.buffer.read(n))).convert('RGBA'))
        (plan() if i==2 else panel(i,frames)).save(png(i),compress_level=4)
