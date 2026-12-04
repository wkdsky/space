"""Unlit measured colour across both geometric interfaces, along a great-circle cross-section."""
import argparse,csv,hashlib,json,sys
from pathlib import Path
import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib import font_manager

def make(src,dst):
    sys.path.insert(0,str(src/'scripts'))
    from audit import Mesh,llvec,sample_glb_surface
    from io import BytesIO
    from PIL import Image
    R=420.
    a,b=llvec([-14.,0.]),llvec([-6.,12.])
    arc=np.arccos(a@b)
    tangent=(b-(a@b)*a)/np.sin(arc)
    pad_distance=R*arc
    d=np.arange(0,pad_distance+49.,.25)
    ray=np.cos(d[:,None]/R)*a+np.sin(d[:,None]/R)*tangent
    releases=[]
    for root in (src,dst):
        m=Mesh(root/'SM_Triton.glb');iw=m.j['bufferViews'][m.j['images'][0]['bufferView']]
        off=iw.get('byteOffset',0)
        img=np.array(Image.open(BytesIO(m.bin[off:off+iw['byteLength']])).convert('RGB'))
        _,rgb=sample_glb_surface(m,ray,img)
        encoded=rgb.clip(0,255)/255.
        linear=np.where(encoded<=.04045,encoded/12.92,((encoded+.055)/1.055)**2.4)
        y=linear@np.array([.2126,.7152,.0722]);light=116*np.cbrt(y)-16
        releases.append((m.sha,encoded,light))
    d2,d3=releases
    output=dst/'qa/Entrance_Pad_Transect.csv'
    with output.open('w',newline='') as f:
        w=csv.writer(f);w.writerow(['v2_glb_sha256','v3_glb_sha256','distance_from_basin_center_m','distance_to_pad_center_m','v2_R','v2_G','v2_B','v2_Lstar','v3_R','v3_G','v3_B','v3_Lstar'])
        for i,s in enumerate(d): w.writerow([d2[0],d3[0],round(s,3),round(abs(s-pad_distance),4),*(d2[1][i]*255).round(3),round(d2[2][i],3),*(d3[1][i]*255).round(3),round(d3[2][i],3)])
    fp=Path('/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc')
    if fp.exists():
        font_manager.fontManager.addfont(fp);plt.rcParams['font.family']=font_manager.FontProperties(fname=fp).get_name()
    ink='#182c36'
    fig=plt.figure(figsize=(11.3,5.0),dpi=175,facecolor='#faf9f5')
    gs=fig.add_gridspec(3,1,left=.09,right=.972,bottom=.17,top=.80,height_ratios=[.55,.55,3.0],hspace=.23)
    fig.text(.09,.936,'热融井底至主坪的连续反照率剖线',fontsize=20,fontweight='bold',color=ink)
    fig.text(.09,.865,'沿两中心的大圆截线，每 0.25 m 从 GLB 真实命中面读取底色。色条为原 sRGB，曲线为 CIE L*。',fontsize=10,color='#445960')
    cuts=[(18,'平底缘'),(37.5,'外肩缘'),(pad_distance-35,'入坪缘'),(pad_distance,'坪心'),(pad_distance+35,'对侧坪缘')]
    for row,(label,(_,rgb,_)) in enumerate(zip(('V2','V3'),releases)):
        ax=fig.add_subplot(gs[row]);ax.imshow(rgb[None,:,:],extent=[d[0],d[-1],0,1],aspect='auto',interpolation='nearest')
        ax.set_ylabel(label,rotation=0,ha='right',va='center',labelpad=6,color=ink,fontweight='bold')
        ax.set_yticks([]);ax.set_xticks([]);ax.spines[:].set_visible(False)
    ax=fig.add_subplot(gs[2]);ax.set_facecolor('#faf9f5')
    for x,label in cuts:
        ax.axvline(x,color='#abb1af',linewidth=.8,linestyle=(0,(2,3)));ax.text(x,96,label,fontsize=8,color='#38474d',va='top',ha='center')
    for (_,_,light),label,col in zip(releases,['V2','V3'],['#92a2a4','#253d50']):
        ax.plot(d,light,label=label,color=col,linewidth=1.8 if label=='V3' else 1.4)
    ax.set_ylim(30,98);ax.set_xlim(0,d[-1]);ax.set_ylabel('明度 L*');ax.set_xlabel('距井底中心的大圆弧长（m）')
    ax.legend(frameon=False,loc='lower right',ncol=2);ax.spines[['top','right']].set_visible(False)
    ax.spines[['left','bottom']].set_color('#839194');ax.tick_params(labelsize=8);ax.grid(axis='y',alpha=.17)
    fig.text(.09,.035,'图中位置标记对应冻结几何的设计半径。与游戏路线分别测量。',fontsize=8,color='#5a686d')
    fig.savefig(dst/'previews/Entrance_Pad_Material_Transect.png',metadata={'Description':'Bilinear samples across frozen GLB geometry','v2_glb_sha256':d2[0],'v3_glb_sha256':d3[0]})
    plt.close(fig)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('v2',type=Path);p.add_argument('v3',type=Path);a=p.parse_args();make(a.v2,a.v3)
