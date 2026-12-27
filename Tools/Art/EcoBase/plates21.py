"""Scaled review plates drawn from the actual Blender meshes and survey samples."""
import io,sys,json,math
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from io21 import *
import numpy as np
from PIL import Image,ImageDraw,ImageFont
ink='#12242f';text='#edf6f6';faint='#a3bbc3';accent='#ff9256'
def font(n,b=False,mono=False):
    face=('consolab.ttf' if b else 'consola.ttf') if mono else ('msyhbd.ttc' if b else 'msyh.ttc')
    return ImageFont.truetype('C:/Windows/Fonts/'+face,n)

import struct
def site():
    data=json.loads(report.read_text(encoding='utf8'));solar=data['solar']
    out=Image.new('RGB',(2792,1776),ink);out.paste(Image.open(png(2)))
    d=ImageDraw.Draw(out,'RGBA')
    def xy(p):return (round(1212+12*p[0]),round(1008-12*p[1]))
    def tag(p,s,c=text,n=28):
        x,y=xy(p);f=font(n,True,True);w=f.getlength(s)
        d.rounded_rectangle((x-w/2-14,y-n*.82,x+w/2+14,y+n*.82),6,ink)
        d.text((x,y),s,font=f,fill=c,anchor='mm')
    def line(y,s,n=28,c=text,b=False,m=False):
        d.text((2172,y),s,font=font(n,b,m),fill=c)
    line(65,'MARS    /    M3     +     R2.1     02',28,accent,True,True)
    line(125,'M3 GRID',52,text,True)
    line(225,'176 × 148 m',28)
    for i,k in enumerate('ABC'):
        col=['#ff8f32','#62baff','#ffdf50'][i];a=solar[k]
        y=482+219*i
        d.line((2172,y-27,2728,y-27),'#39505b',2)
        line(y,f"{k}   {a['azimuth']:03}°  /  {a['distance']} m    3 × {a['columns']}",34,col,True,True)
        tag([(-35,49),(26,71),(44,-33)][i],k,col,30)
    tag((0,-35),'SOUTH',text,25);tag((-67,-4),'LZ-01   /   40 × 40','#80e7e8',27)
    tag((-26,-24),'HAB',text,24);tag((32,11),'LAB',text,24)
    d.line((2172,1120,2728,1120),'#39505b',2)
    line(1162,'LZ-01',36,'#80e7e8',True)
    line(1680,'SM_MARS    /    LOCAL ENU    /    m',25,accent,True,True)
    d.rounded_rectangle((695,1624,1127,1723),8,ink)
    for i in range(3):
        x=730+i*120;d.rectangle((x,1655,x+120,1668),text if i%2==0 else '#65838f')
    for x,l in [(90,'0'),(210,'10'),(330,'20'),(450,'30 m')]:d.text((x+640,1691),l,font=font(22,True,True),fill=text,anchor='mm')
    d.polygon([(1990,63),(1955,173),(1990,151),(2025,173)],ink)
    d.text((1990,203),'N',font=font(38,True,True),fill=ink,anchor='mm')
    out.save(png(2))

def layout(i):
    stream=sys.stdin.buffer
    def frame():
        n=struct.unpack('<I',stream.read(4))[0]
        return Image.open(io.BytesIO(stream.read(n))).convert('RGB')
    frames=[frame() for _ in range({4:3,9:2,10:4,12:4}[i])]
    w,h=frames[0].size;g=round(w*.009);b=round(w*.05)
    def paste(img,x,y,txt):
        out.paste(img,(x,y+b))
        d.text((x+g,y+b//2),txt,font=font(round(b*.46),True),fill=text,anchor='lm')
    if i==4:
        u,v=frames[1].size
        out=Image.new('RGB',(w+g+u,h+b),ink);d=ImageDraw.Draw(out)
        paste(frames[0],0,0,'M3 / LIFT')
        paste(frames[1],w+g,0,'CALL')
        paste(frames[2],w+g,h-v,'SHAFT')
    if i==9:
        side=frames[1];u,v=side.size
        out=Image.new('RGB',(w+g+u,h+b),ink);d=ImageDraw.Draw(out)
        paste(frames[0],0,0,'LAB')
        paste(side,w+g,0,'TOOLS')
    if i==10:
        out=Image.new('RGB',(2*w+g,2*(h+b)+g),ink);d=ImageDraw.Draw(out)
        for j,st in enumerate(['A / PV','A / CELL','A / AXIS','C / 01']):
            paste(frames[j],(w+g)*(j%2),(h+b+g)*(j//2),st)
    if i==12:
        out=Image.new('RGB',(2*w+g,2*(h+b)+g),ink);d=ImageDraw.Draw(out)
        for j,st in enumerate(['W / HAB','E / LAB','W / DINING','E / TOOLS']):
            paste(frames[j],(w+g)*(j%2),(h+b+g)*(j//2),st)
    out.save(png(i))

def wire():
    rows=json.load(sys.stdin.buffer)
    S=2;W,H=2760,2070
    canvas=Image.new('RGB',(W*S,H*S),'#0f2029')
    d=ImageDraw.Draw(canvas)
    def label(x,y,s,n,c=text,b=False,m=False):d.text((x*S,y*S),s,font=font(n*S,b,m),fill=c)
    label(67,40,'M3    /    SURFACE MESH',50,text,True)
    label(1895,60,'R2.1      /     MESH  INSPECTION     +     ENU',28,accent,True,True)
    for i,(title,name,eye,verts,faces) in enumerate(rows):
        x=56+890*(i%3);y=202+612*(i//3)
        d.rectangle((x*S,y*S,(x+867)*S,(y+592)*S),'#182e3b')
        label(x+26,y+18,'%02d'%(i+1),28,accent,True,True)
        label(x+85,y+14,title,30,text,True)
        label(x+28,y+535,name,23,faint,True,True)
        label(x+517,y+535,f'{len(verts):>6} V   {len(faces):>6} F',23,text,True,True)
        z=np.array(eye,float);z/=np.linalg.norm(z)
        u=np.cross([0,0,1],z);u/=np.linalg.norm(u)
        v=np.cross(z,u)
        xyz=np.array(verts)@np.array([u,-v,z]).T
        r=min(784/max(.01,np.ptp(xyz[:,0])),442/max(.01,np.ptp(xyz[:,1])))
        xyz[:,:2]=(xyz[:,:2]-(xyz[:,:2].min(0)+xyz[:,:2].max(0))/2)*r+[x+435,y+297]
        pts=[tuple(p) for p in np.round(xyz[:,:2]*S).astype(int).tolist()]
        seq=sorted(faces,key=lambda f:sum(xyz[j,2] for j in f)/len(f))
        for f in seq:
            p=[pts[j] for j in f]
            area=sum((a[0]*b[1]-b[0]*a[1]) for a,b in zip(p,p[1:]+p[:1]))
            if area>=0:continue
            c=tuple(int(k*(.83+.2*min(1,abs(area)/(550*S*S)))) for k in (63,106,125))
            d.polygon(p,c)
            d.line(p+p[:1],fill='#a5dfec',width=2 if i not in (0,2,4,8) else 1)
    result=canvas.resize((W,H),Image.Resampling.LANCZOS)
    with writing([png(11)]):result.save(png(11))

if __name__=='__main__':
    k=int(sys.argv[-1])
    if k==2:site()
    elif k==11:wire()
    else:layout(k)
