"""Offline surface maps and medical atlas from the actual specimen triangles."""
import io31,sys,json
from paint3 import *
from PIL import ImageOps
def prepare():
    # UI uses the same UTC clock. Keep the habitat's event times as archived records.
    for i in range(1,4):
        name='HubScope'+str(i)
        im=Image.open(io31.base/'Textures'/('T_Eco_'+name+'.png')).convert('RGB')
        d=ImageDraw.Draw(im)
        d.rectangle((690,111,1019,158),'#051521')
        d.text((990,132),'SOL 188.04    06:55:42    UTC','#ebf4f3',font=ImageFont.truetype('C:/Windows/Fonts/consolab.ttf',17),anchor='rm')
        bake(name,im,rough=.24,metal=.08,height=128,emit=im)
    im=Image.open(io31.base/'Textures/T_Eco_HabKiosk.png').convert('RGB')
    d=ImageDraw.Draw(im)
    d.rectangle((1190,28,2027,103),im.getpixel((1593,33)))
    d.text((1995,65),'ARCHIVE   /   SOL 046   23:47:10','#e3faff',font=ImageFont.truetype('C:/Windows/Fonts/consolab.ttf',34),anchor='rm')
    bake('HabKiosk',im,rough=.28,metal=.08,height=im.convert('L').point(lambda x:122+x*.01),emit=im,strength=.5)
    import habtex31
    habtex31.paint()
    flush()
    n=1024
    y,x=np.indices((n,n),dtype='f')/n
    noise=field(n,317)
    fuzz=noise(n)
    a,b=(x+y)*36,(x-y)*36
    seam=np.where((np.floor(a)+np.floor(b))%2==0,a,b)
    cord=np.sin(np.pi*(seam%1))**.7
    gleam=4*np.cos(8*np.pi*seam)
    for name,color in [('orange',[244,86,20]),('blue',[38,113,224]),('yellow',[249,207,57])]:
        bake('Braid_'+name,np.array(color)*(.63+.4*cord+.012*fuzz+.005*gleam)[:,:,None],
             rough=147-42*cord+fuzz*4,metal=.11,height=94+cord*51+gleam+fuzz,strength=1.7)
    grain=noise(23)+.5*noise(60)+.34*noise(190)+.16*fuzz
    for name,col,depth,metal in [('Skirt',[157,150,141],.29,32),('Brace',[231,228,217],.145,26),('Flange',[158,175,182],.61,213)]:
        z=1-y
        dust=np.exp(-np.maximum(z+grain*.009,0)/depth)*np.clip(.98+.12*grain,0,1)
        rgb=np.array(col)+(grain*3+fuzz*3)[:,:,None]
        rust=np.array([155,77,47])+(grain*9+fuzz*6)[:,:,None]
        rgb=rgb+(rust-rgb)*dust[:,:,None]
        bake('Dust'+name,rgb*(1-.26*np.exp(-z/.11))[:,:,None],rough=120+89*dust+7*fuzz,
             metal=metal*(1-.95*dust),height=128+grain*3+fuzz*(1+5*dust),strength=1.2)
    flush()
def atlas(triangles):
    for j,(code,title,trait,stage,accent) in enumerate([
        ('B1','BIOLOUSE','DORSAL PLATES','JUVENILE','#ffb28b'),
        ('B2','MANTIS','RAPTORIAL LIMBS','NYMPH','#f7e5ab'),
        ('B3','ICE GILL','BRANCHIAL FINS','JUVENILE','#63dfff'),
        ('BM','THERMAL WORM','THERMAL SEAMS','JUVENILE','#ff804d')]):
        im=Image.new('RGB',(1024,1024),'#061722')
        d=ImageDraw.Draw(im)
        def text(x,y,s,size,col='#d9f4f3',anchor='lm',font='consolab.ttf'):
            d.text((x,y),s,col,font=ImageFont.truetype('C:/Windows/Fonts/'+font,size),anchor=anchor)
        for a in range(32,1000,40):
            d.line((a,146,a,884),'#102f40',2)
        for a in range(164,884,40):d.line((27,a,993,a),'#102f40',2)
        for r in [120,236,329]:
            d.ellipse((512-r,521-r,512+r,521+r),outline='#255268',width=2)
        for i in range(120):
            u=np.array([np.cos(i*np.pi/60),np.sin(i*np.pi/60)])
            p=np.array([512,521])
            d.line([tuple(p+u*(309 if i%5==0 else 322)),tuple(p+u*333)],'#58899c',3)
        d.rectangle((30,34,211,133),accent)
        text(120,81,code,89,'#091823','mm')
        text(240,84,title,58,accent,font='bahnschrift.ttf')
        text(980,83,'0%d / 04'%(j+1),35,anchor='rm')
        text(36,195,stage,32,accent)
        text(988,844,trait,32,anchor='rm')
        tris=np.array(triangles[code])
        # Orthographic projection along the same sight line as the front plate.
        xy=tris[:,:,[0,2]]*[1,-1]
        xy=(xy-(xy.min((0,1))+xy.max((0,1)))*.5)*(600/np.ptp(xy,axis=(0,1)).max())+[512,521]
        normals=np.cross(tris[:,1]-tris[:,0],tris[:,2]-tris[:,0])
        normals/=np.maximum(1e-12,np.linalg.norm(normals,axis=1)[:,None])
        tint=np.array(list(bytes.fromhex(accent[1:])))
        for i in np.argsort(-tris[:,:,1].mean(1)):
            light=max(0,normals[i]@[-.5,-.6,.62])
            rim=(1-abs(normals[i,1]))**3
            c=tuple(map(int,np.clip(tint*(.25+.7*light+rim*.27)+[0,16,18],0,255)))
            d.polygon([tuple(q) for q in xy[i]],c)
        for x in [45,957]:
            for y in range(302,755,37):d.line((x,y,x+18,y),'#58899c',4)
        d.line((31,895,992,895),accent,4)
        text(35,955,'ARES 07   /   CRYOBANK',37)
        text(985,955,'SOL 188.04',39,accent,'rm')
        bake('LabGuide'+code,im,rough=.31,metal=.08,height=128,emit=im)
    flush()
if __name__=='__main__':
    if 'atlas' in sys.argv:atlas(json.load(sys.stdin))
    else:prepare()
