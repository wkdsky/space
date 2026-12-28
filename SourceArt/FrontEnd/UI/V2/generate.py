"""Supersampled front-end marks. Run with Python and Pillow."""
from pathlib import Path
from math import sin, cos, pi, radians
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = Path(__file__).resolve().parent
ROOT = OUT.parents[3]
INK, ICE, ORANGE = '#F3F7FB', '#3CE2F2', '#FF6D26'
icons = {}
S = 24

def start(name, stroke=2):
    global draw, mask, radius
    radius = round(S * stroke / 2)
    mask = Image.new('L', (S*24, S*24))
    draw = ImageDraw.Draw(mask)
    icons[name] = mask

def line(*points):
    def xy(p): return tuple(round(v*S) for v in p)
    draw.line([xy(p) for p in points], fill=255, width=2*radius, joint='curve')
    for p in points:
        x, y = xy(p)
        draw.ellipse((x-radius, y-radius, x+radius, y+radius), fill=255)

def arc(x,y,r,a=0,b=360):
    line(*[(x+r*cos(radians(t)),y+r*sin(radians(t))) for t in range(a,b+1,3)])

def box(x,y,w,h,r=1.5):
    draw.rounded_rectangle(tuple(int(v*S) for v in (x-1,y-1,x+w+1,y+h+1)),
                           int((r+1)*S),outline=255,width=S*2)

start('play')
line((3,4),(13,12),(3,20),(6,12),(3,4))
line((12,4),(21,12),(12,20))
start('join')
arc(9,8,3.4)
line((2,19),(2.7,16.6),(5.5,14.5),(12.5,14.5),(15.3,16.6),(16,19))
arc(15,8,3.5,-69,69)
line((17,14),(20,15.5),(22,19))
start('code')
line((12,2),(21,7),(21,17),(12,22),(3,17),(3,7),(12,2))
arc(9.5,12,2.5)
line((12,12),(17,12),(17,13.5))
start('suit')
line((4,15),(3,14),(3,10),(4,9))
line((20,15),(21,14),(21,10),(20,9))
arc(12,10,8,180,360)
line((4,10),(4,16),(7.5,20.5),(16.5,20.5),(20,16),(20,10))
box(7.5,8,9,7,2.6)
start('settings')
pts=[]
for i in range(6):
    for a,r in [(-18,7.8),(-11,10),(11,10),(18,7.8)]:
        t=radians(i*60+a-90)
        pts.append((12+r*cos(t),12+r*sin(t)))
line(*pts,pts[0])
arc(12,12,3.2)
start('credits')
line((12,2.5),(15.2,8.5),(22,9.5),(17,14.5),(18.2,21),(12,17.8),
     (5.8,21),(7,14.5),(2,9.5),(8.8,8.5),(12,2.5))
start('quit')
line((11,3),(5,3),(3,5),(3,19),(5,21),(11,21))
line((10,12),(21,12))
line((16,7),(21,12),(16,17))
start('back')
line((10,5),(3,12),(10,19))
line((3,12),(21,12))
start('close')
line((5,5),(19,19))
line((5,19),(19,5))
start('copy')
box(8,8,13,13,2)
line((15,4.5),(13.5,3),(5,3),(3,5),(3,13.5),(4.5,15))
for muted in (False,True):
    start('mic_off' if muted else 'mic_on')
    if muted:
        line((3,3),(21,21))
        line((9,10),(9,11.5),(10,13))
        line((10,3),(12,2),(14,3),(15,5),(15,10))
        arc(12,11,7,51,180)
        line((19,10),(19,12))
    else:
        box(9,2,6,12,3)
        arc(12,11,7,0,180)
    line((12,18),(12,22))
    line((9,22),(15,22))
start('lock')
arc(12,8,5,180,360)
line((7,8),(7,10))
line((17,8),(17,10))
box(4,10,16,11,2)
line((12,14.5),(12,16.5))
start('host')
line((4,16),(2,6),(8,10),(12,3),(16,10),(22,6),(20,16),(4,16))
line((6,20),(18,20))
start('refresh', 1.75)
arc(12,12,8.6,210,333)
arc(12,12,8.6,30,153)
line((20,3),(20,8),(15,8))
line((4,21),(4,16),(9,16))
start('next', 2.4)
line((9,5),(16,12),(9,19))
start('add', 2.25)
line((4,12),(20,12))
line((12,4),(12,20))
start('delete')
line((3,6),(21,6))
line((9,6),(9,3),(15,3),(15,6))
line((5,6),(6,20),(7,21),(17,21),(18,20),(19,6))
for x in (10,14): line((x,10),(x,17))

def tinted(alpha, rgb):
    im=Image.new('RGBA',alpha.size,rgb)
    im.putalpha(alpha)
    return im

for k,alpha in icons.items():
    icons[k]=alpha.resize((128,128), Image.Resampling.LANCZOS)
    tinted(icons[k],'white').save(OUT/f'T_Icon_{k}.png')

# Shipful lockup in a 3:1 design grid. Draw the fork and four crew at optical size.
m=3
size=(1440*m,480*m)
def layer():return Image.new('L',size)
def poly(a,pts,v=255):
    ImageDraw.Draw(a).polygon([(round(m*x),round(m*y)) for x,y in pts],fill=v)
def capsule(a,x,y,w,h,r,v=255):
    ImageDraw.Draw(a).rounded_rectangle((x*m,y*m,(x+w)*m,(y+h)*m),r*m,fill=v)
mark,fork,lights=layer(),layer(),layer()
for direction in (-1,1):
    def wing(a,pts):poly(a,[(228+direction*x*.91+.16*(225-y),y) for x,y in pts])
    wing(fork,[(25,40),(56,40),(194,376),(130,351),(46,197)])
    wing(mark,[(35,99),(45,207),(105,319),(64,307),(0,365),(0,256)])
    wing(lights,[(45,340),(99,360),(28,421),(27,374)])
    wing(fork,[(140,370),(193,390),(136,401)])
# Crew cabin cut through both wings.
for a in (fork,mark):
    poly(a,[(56,210),(402,210),(389,284),(43,284)],0)
for i in range(4):
    x=86+i*73
    y=222
    a=lights if i==3 else mark
    capsule(a,x,y,56,49,20)
    capsule(a,x+8,y+13,40,20,9,0)
    capsule(a,x-4,y+19,6,18,3)
    capsule(a,x+54,y+19,6,18,3)
    capsule(lights,x+17,y+18,5,9,2)
    capsule(lights,x+32,y+18,5,9,2)
poly(mark,[(391,38),(396,78),(432,84),(393,92),(379,136),(376,92),(337,84),(378,77)])
font_dir=OUT.parents[1]/'Fonts'
def glyph(a,ch,x,y,w,h,pt,weight,lean):
    f=ImageFont.truetype(str(font_dir/'JTSUISans-Bold.otf'),pt*m)
    g=Image.new('L',(pt*m*2,pt*m*2))
    ImageDraw.Draw(g).text((20*m,20*m),ch,font=f,fill=255,stroke_width=round(weight*m),anchor='lt')
    g=g.crop(g.getbbox()).resize((w*m,h*m),Image.Resampling.LANCZOS)
    if lean:
        g=g.transform(((w+lean)*m,h*m),Image.Transform.AFFINE,(1,lean/h,-lean*m,0,1,0),Image.Resampling.BICUBIC)
    a.paste(255,(x*m,y*m,(x*m+g.width),(y*m+g.height)),g)
# An angled leading edge and twin contrails echo the fork.
poly(mark,[(453,155),(667,155),(659,209),(429,209)])
poly(fork,[(470,220),(584,220),(558,232),(458,232)])
poly(lights,[(574,232),(599,220),(634,220),(612,232)])
for ch,x in zip('船人类',(660,900,1135)):
    glyph(mark,ch,x,53,222,247,301,3,38)
title='A SHIPFUL OF HUMANS'
widths=[26 if c==' ' else 10 if c=='I' else 47 if c=='M' else 38 for c in title]
gap=(942-sum(widths))/(len(title)-1)
x=419.
for ch,w in zip(title,widths):
    if ch!=' ':glyph(mark,ch,round(x),351,w,51,78,0,6)
    x+=gap+w
logo=Image.new('RGBA',size)
for a,c,blur,op,dy in [(mark,'#010919',11,.9,7),(fork,'#010919',10,.88,6),
                       (lights,ICE,8,.62,0),(fork,ORANGE,6,.24,0),
                       (fork,ORANGE,0,1,0),(mark,INK,0,1,0),(lights,ICE,0,1,0)]:
    if blur:a=a.filter(ImageFilter.GaussianBlur(blur*m)).point(lambda p:p*op)
    logo.alpha_composite(tinted(a,c),(0,dy*m))
logo=logo.resize((2880,960), Image.Resampling.LANCZOS)
logo.save(OUT/'T_Logo_Full.png')

# Chamfered action face with a 1 px illuminated lip at reference scale.
face=Image.new('RGBA',(1280,240))
d=ImageDraw.Draw(face)
d.polygon([(0,0),(1236,0),(1279,43),(1279,239),(44,239),(0,195)],fill='white')
d.line([(0,195),(44,237),(1279,237)],fill='#D4D4D4',width=6)
face.save(OUT/'T_FE_Action.png')

sheet=Image.new('RGBA',(1920,1080),'#07101C')
d=ImageDraw.Draw(sheet)
def label(x,y,txt,size=20,c=INK,bold=False,anchor='lm'):
    font=ImageFont.truetype(str(OUT.parents[1]/'Fonts'/('JTSUISans-'+('Bold' if bold else 'Regular')+'.otf')),size)
    d.text((x,y),txt,font=font,fill=c,anchor=anchor)
sheet.alpha_composite(logo.resize((828,276),Image.Resampling.LANCZOS),(92,42))
label(110,350,'星 际 合 作 远 征    ·    1–4 人',26,INK,True)
label(1810,103,'FRONT END     /     03',27,ICE,True,'rm')
label(1810,161,'品牌字标与导航图标',34,INK,True,'rm')
for i,col in enumerate([ORANGE,ICE,INK,'#97A8BC','#07101C']):
    x=1110+i*144
    d.rounded_rectangle((x,243,x+124,303),8,fill=col,outline='#34455A')
    label(x,333,col,19)
d.line((110,405,1810,405),fill='#34455A',width=2)
for i,(key,a) in enumerate(icons.items()):
    x=110+(i%6)*286
    y=448+(i//6)*193
    d.rounded_rectangle((x,y,x+268,y+175),13,fill='#101F30',outline='#253B50')
    sheet.alpha_composite(tinted(a.resize((84,84),Image.Resampling.LANCZOS),INK),(x+36,y+25))
    sheet.alpha_composite(tinted(a.resize((24,24),Image.Resampling.LANCZOS),ICE),(x+197,y+55))
    label(x+36,y+140,key,21,INK,True)
    label(x+234,y+140,f'{i+1:02}',17,'#97A8BC',False,'rm')
out=ROOT/'Saved/MenuRedesign/Round3_MainMenu'
out.mkdir(parents=True,exist_ok=True)
sheet.convert('RGB').save(out/'06_icon_and_logo_sheet.png')
