"""Lay out the unscaled Blender section and inspection views with measured dimensions."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
import sys
root=Path(__file__).resolve().parent
out=root.parents[2]/'Saved/MenuRedesign/Round1_8_ShipR4_1'
names=["01_hero_earth_menu","02_rear_bridge_clean_docked","03_seam_cutaway_docked","04_cabin_detached_three_quarter","05_cabin_rear_thruster_closeup","06_space_comms_front_closeup","07_docked_vs_detached_check"]
ink='#0d1a26';bg='#142432';rule='#395362';grey='#a5bac9';white='#f5f9fc';blue='#7de6eb';orange='#ff8e46'
def start(w,h):
    global plate,d
    plate=Image.new('RGB',(w,h),ink);d=ImageDraw.Draw(plate)
def label(x,y,msg,sz=32,c=white,f='msyhbd.ttc',a='lm'):
    font=ImageFont.truetype('C:/Windows/Fonts/'+f,sz)
    d.text((x,y),msg,font=font,fill=c,anchor=a)
def mono(x,y,msg,sz=32,c=white,a='lm'):label(x,y,msg,sz,c,'consolab.ttf',a)
def view(n,k):return Image.open(root/'proofs'/(names[n-1]+'_'+str(k)+'.png'))
def paste(im,x,y):plate.paste(im,(x,y),im if im.mode=='RGBA' else None)
def line(points,c=white,w=3):d.line(points,c,w,joint='curve')
def pin(x,y):
    d.ellipse((x-9,y-9,x+9,y+9),fill=ink,outline=white,width=3)
def header(w,s,info):
    d.rectangle((48,44,59,102),fill=orange)
    label(85,68,s,47)
    mono(w-48,72,info,34,blue,'rm')
    line((48,143,w-48,143),rule,2)
def save(n):
    plate.save(out/(names[n-1]+'.png'))
    print(names[n-1],plate.size)
if __name__=='__main__':
 for n in [int(x) for x in sys.argv[1:]] or [3,4,5,7]:
    if n==3:
        start(2240,1570)
        header(2240,'对接剖面    /    双联推进器收容','TWINFORK  R4.1     /     Z +56 CM     /     PLAN')
        paste(view(3,'plan'),48,161)
        # Plan projection is 4 pixels per cm. X origin at pixel 2928.
        mono(502,699,'01   /   FIXED',30,blue)
        label(500,770,'后桥承载脊',53)
        label(501,842,'捕获腔深 71.5 cm',33)
        mono(1536,696,'02   /   RELEASE',30,ink)
        label(1533,770,'双座舱尾壳',53,ink)
        label(1534,842,'沿 +X 向前分离',33,ink)
        line((1534,920,1890,920),ink,5)
        d.polygon([(1890,907),(1914,920),(1890,933)],ink)
        # Dimension from nozzle lip to the plane of the cradle.
        for x in (1032,1302):line((x,275,x,359))
        line((1032,301,1302,301))
        d.polygon([(1032,301),(1054,293),(1054,309)],white)
        d.polygon([(1302,301),(1280,293),(1280,309)],white)
        d.rounded_rectangle((1000,216,1334,274),10,ink)
        label(1167,242,'喷口内藏 67.5 cm',30,white,a='mm')
        label(1584,387,'法兰外缝  1.60–1.61 cm',33,ink)
        line((1305,287,1415,394,1564,394),ink);pin(1305,287)
        label(549,469,'盲腔止挡',34)
        line((710,477,867,477,1018,606));pin(1018,606)
        label(602,1118,'双联喷口',34)
        line((770,1123,904,1123,1056,1010));pin(1056,1010)
        label(1553,1174,'滑轨与导槽',34,ink)
        line((1531,1180,1438,1180,1211,1218),ink);pin(1211,1218)
        line((48,1459,2192,1459),rule,2)
        label(53,1512,'推进器总成最小净距  1.38 cm',32,blue)
        label(842,1512,'对接基准面  X −406.5  /  −405.0 cm',31)
        mono(2187,1516,'BVH     0  /  INTERSECTIONS',31,blue,'rm')
    elif n==4:
        start(2304,1458);paste(view(4,'full'),0,0)
        # Reverse view of the blind socket. It faces away from the overview camera.
        d.rectangle((1703,36,2258,400),ink,outline=rule,width=2)
        paste(view(5,'b').crop((270,217,1510,919)).resize((536,303),Image.Resampling.LANCZOS),1713,46)
        label(1728,373,'后桥内侧  /  反向视角',24)
        mono(2236,375,'CRADLE',23,blue,'rm')
        mono(74,92,'TWINFORK   /   R4.1',30,blue)
        label(70,163,'中央舱分离',54)
        mono(73,238,'+1 000 CM     /     F113',32)
    elif n==5:
        start(3476,1690)
        header(3476,'分离后的对接面','TWINFORK  R4.1     /     DETACHED     /     F113')
        for j,(txt,sub) in enumerate([('中央舱尾部','双联矢量喷口    /    密封法兰    /    侧向导槽'),('鸥翼后桥内侧','封闭捕获腔    /    双导轨    /    四点锁扣')]):
            x=42+1712*j
            paste(view(5,'ab'[j]),x,186)
            mono(x+9,1511,'0'+str(j+1),49,orange if j==0 else blue)
            label(x+110,1506,txt,49)
            label(x+111,1603,sub,36,grey)
    elif n==7:
        start(3512,2312)
        header(3512,'中央舱分离检查    /    三态净距','TWINFORK  R4.1     /     +X     /     CM')
        for j,(name,phase,dist,arm,gap) in enumerate([('对接','DOCKED','1.38','1.50','1.38'),('半分离','HALF','429.89','157.41','157.41'),('完全分离','DETACHED','929.89','515.59','278.42')]):
            x=44+j*1152
            d.rectangle((x,180,x+1120,2159),bg)
            label(x+39,243,name,47)
            mono(x+1080,247,phase+'   /   +'+str(j*500)+' CM',35,blue,'rm')
            paste(view(7,j),x,304)
            line((x+36,1925,x+1084,1925),rule,2)
            for i,(key,value) in enumerate([('后桥',dist),('接驳臂',arm),('全局最小',gap),('BVH 相交对','0')]):
                xx=x+46+i*271
                label(xx,1989,key,32,grey)
                mono(xx,2079,value,57,blue if i==3 else orange if i==2 else white)
        label(51,2231,'测量范围为中央舱总成与后桥、接驳臂及两翼。完全分离时最近点位于翼内侧。',35)
        mono(3462,2237,'F001   /   F063   /   F113',35,blue,'rm')
    save(n)
