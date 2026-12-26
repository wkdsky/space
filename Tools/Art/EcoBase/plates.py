"""Scaled review plates drawn from the actual Blender meshes and survey samples."""
import io,sys,json,math
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from io_r2 import *
import numpy as np
from PIL import Image,ImageDraw,ImageFont
ink='#12242f';text='#edf6f6';faint='#a3bbc3';accent='#ff9256'
def font(n,b=False,mono=False):
    face=('consolab.ttf' if b else 'consola.ttf') if mono else ('msyhbd.ttc' if b else 'msyh.ttc')
    return ImageFont.truetype('C:/Windows/Fonts/'+face,n)
def detail():
    front=Image.open(png(10)).convert('RGB')
    side=Image.open(io.BytesIO(sys.stdin.buffer.read())).convert('RGB')
    w,h=front.size
    inset=round(w*.332)
    # Keep both camera frames unobstructed.
    out=Image.new('RGB',(w+inset+12,h),ink)
    out.paste(front)
    side=side.crop((int(w*.22),0,int(w*.78),h)).resize((inset,inset),Image.Resampling.LANCZOS)
    out.paste(side,(w+12,0))
    d=ImageDraw.Draw(out)
    x=w+int(inset*.075);y=inset+int(h*.047)
    def put(dy,txt,c,n,b,m=False):
        d.text((x,y+int(h*dy)),txt,font=font(max(10,round(h*n)),b,m),fill=c)
    put(0,'A   /   SOLAR FIELD     315°',accent,.029,True,True)
    put(.06,'可调支座与背部线槽',text,.038,True)
    put(.144,'单板    2.40 × 3.60 m     /     25°',text,.027,False)
    put(.201,'阵列    3 排 × 9 列        /     排距 5.40 m',text,.025,False)
    put(.275,'SM_MARS     +     LOCAL RADIAL FRAME',faint,.022,False,True)
    out.save(png(10))

if __name__=='__main__' and sys.argv[-1]=='detail':detail()

def site():
    import terrain as t
    from PIL import ImageChops
    info=json.loads(report.read_text(encoding='utf8'))['solar']
    pad=info['landing']
    raw=Image.open(png(2)).convert('RGB').crop((0,0,1800,1500))
    result=Image.new('RGB',(2440,1500),ink)
    def xy(p):return (round(900+10*p[0]),round(800-10*p[1]))
    mask=Image.new('L',raw.size,0);md=ImageDraw.Draw(mask)
    for tri in t.tri:
        if tri[:,2].max()<-50 or tri[:,0].min()>90 or tri[:,0].max()<-90 or tri[:,1].min()>80 or tri[:,1].max()<-70:continue
        for n in range(math.ceil(tri[:,2].min()/2),math.ceil(tri[:,2].max()/2)):
            p=[]
            for j in range(3):
                a,b=tri[j-1],tri[j]
                if (a[2]<2*n)!=(b[2]<2*n):p.append(xy(a+(b-a)*(2*n-a[2])/(b[2]-a[2])))
            if len(p)==2:md.line(p,85 if n%5 else 120,2 if n%5 else 3)
    for x,y,w,h in [(0,0,25,25),(-25.5,14.45,29,16),(26.5,13,27,21),(0,-16,6,17)]+[(*info[k]['center_ENU'][:2],*info[k]['footprint']) for k in 'ABC']:
        md.rectangle([xy((x-w/2,y+h/2)),xy((x+w/2,y-h/2))],0)
    raw.paste((255,241,211),(0,0,1800,1500),mask)
    result.paste(raw)
    d=ImageDraw.Draw(result,'RGBA')
    for x in range(100,1800,200):
        for y in range(0,1500,200):
            d.line((x-6,y,x+6,y),'#fff6e496',2);d.line((x,y-6,x,y+6),'#fff6e496',2)
    def tag(pos,txt,c=text,size=26):
        x,y=xy(pos);f=font(size,True,True);w=f.getlength(txt)
        d.rounded_rectangle((x-w/2-12,y-size*.8,x+w/2+12,y+size*.8),6,ink)
        d.text((x,y),txt,font=f,fill=c,anchor='mm')
    def write(x,y,s,n=26,c=text,b=False,m=False):
        d.text((x,y),s,font=font(n,b,m),fill=c)
    write(1854,53,'MARS    /    M3       +       R2.02',26,accent,True,True)
    write(1850,108,'生态基地总平面',51,text,True)
    write(1854,202,'180 × 150 m    正交投影    北向上',26)
    write(1854,260,'等高距 2 m   ·   井轴 O 为高程零点',24,faint)
    for i,k in enumerate('ABC'):
        col=['#ff812e','#4ca7ff','#ffdb37'][i];a=info[k];c=a['cable']
        y=345+201*i
        d.line((1855,y-19,2388,y-19),'#39505b',2)
        write(1855,y,f"{k}   {a['azimuth']:03}°  /  {a['distance']} m   +   3 × {a['columns']}",31,col,True,True)
        s,e=c['buried_m'];bs=c['break_m']
        write(1855,y+64,f"总长 {c['length_m']:.2f} m    浅埋 {e-s:.0f} m",27)
        write(1855,y+116,f"埋段 {s}–{e} m    断点 {k}  +{bs:g} m",24,faint)
        path=c['centerline']
        points=[xy(p) for p in path]
        dist=np.r_[0,np.cumsum(np.linalg.norm(np.diff(path,axis=0),axis=1))]
        for width,color in [(10,ink),(6,col)]:
            for j in range(len(points)-1):
                if s<dist[j]<e and int(dist[j]*.83)%2:continue
                d.line(points[j:j+2],color,width)
        x,y=xy(c['break_ENU'])
        d.ellipse((x-15,y-15,x+15,y+15),ink,col,4)
        for l in [-1,1]:d.line((x-6,y-6*l,x+6,y+6*l),col,3)
        tag((c['break_ENU'][0]+[-7,0,0][i],c['break_ENU'][1]+[0,4,-4][i]),f"{k}+{bs:g}",col,23)
        tag([(-35,48),(26,70),(44,-33)][i],k+'   PV',col,29)
    tag((0,0),'O',size=23);tag((0,-26),'SOUTH',size=22)
    tag((-66,-5),'LZ   /   40 × 40','#80e7e8',25)
    d.line((1855,931,2388,931),'#39505b',2)
    write(1854,965,'LZ    /    降落区候选',34,'#80e7e8',True)
    E,N,U=pad['MC_Station_Landing']
    write(1855,1035,f"E {E:.2f}    N {N:.2f}    U {U:.2f}",25,text,True,True)
    write(1855,1093,f"局部四角高差  {pad['corner_spread_local']:.2f} m",26)
    write(1855,1144,f"至南门步距      {pad['walk_m']:.2f} m",26)
    write(1855,1195,f"距线缆净空  ≥ {min(pad['clearances_m'].values()):.2f} m",26)
    write(1855,1281,'实线为明缆，虚线为浅埋段。',23,faint)
    write(1855,1324,'里程自西南共口沿三维线心量取。',23,faint)
    write(1855,1415,'SM_MARS    /    LOCAL ENU    /    m',23,accent,True,True)
    d.rounded_rectangle((40,1379,398,1463),8,ink)
    for i in range(3):
        x=70+i*100
        d.rectangle((x,1410,x+100,1422),text if i%2==0 else '#65838f')
    for x,l in [(70,'0'),(170,'10'),(270,'20'),(370,'30 m')]:
        d.text((x,1441),l,font=font(20,True,True),fill=text,anchor='mm')
    d.polygon([(1705,54),(1674,149),(1705,129),(1736,149)],ink)
    d.text((1705,177),'N',font=font(34,True,True),fill=ink,anchor='mm')
    with writing([png(2)]):result.save(png(2))

def wire():
    rows=json.load(sys.stdin)
    S=2;W,H=2760,2070
    canvas=Image.new('RGB',(W*S,H*S),'#0f2029')
    d=ImageDraw.Draw(canvas)
    def label(x,y,s,n,c=text,b=False,m=False):d.text((x*S,y*S),s,font=font(n*S,b,m),fill=c)
    label(67,40,'M3    /    生态基地曲面拓扑',50,text,True)
    label(1895,60,'R2.11     /     MESH  INSPECTION     +     ENU',28,accent,True,True)
    label(69,120,'取自主文件的原始控制网格    /    倒角前四边面与封口    /    V 顶点    F 面    /    各视图独立缩放',24,faint)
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
if __name__=='__main__' and sys.argv[-1]=='map':site()
if __name__=='__main__' and sys.argv[-1]=='wire':wire()
