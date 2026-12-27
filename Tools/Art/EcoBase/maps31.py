"""Offline surface maps and medical atlas from the actual specimen triangles."""
import io31,sys,json
from paint3 import *
from PIL import ImageOps
def prepare():
    from hubtex3 import screens
    screens(bake)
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
    from labtex3 import guide_desk
    guide_desk({code:np.asarray(tris,'f') for code,tris in triangles.items()},bake)
    flush()

if __name__=='__main__':
    if 'atlas' in sys.argv:atlas(json.load(sys.stdin))
    else:prepare()
