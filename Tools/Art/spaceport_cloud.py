"""Pack a periodic cloud density volume into a single 512px mask texture."""
from pathlib import Path
import numpy as np
from PIL import Image

# Keep one texel of wrap padding for bilinear filtering within each slice.
n = 62
rng = np.random.default_rng(716)
z, y, x = np.indices((n,)*3, dtype=np.float32)/n
k = np.fft.fftfreq(n)*n
radius2 = k[:,None,None]**2 + k[None,:,None]**2 + k[None,None,:]**2

def normalized(a):
    return (a-a.mean())/a.std()

def turbulence(low):
    spectrum = np.fft.fftn(rng.standard_normal(x.shape))
    return normalized(np.fft.ifftn(spectrum*(low**2+radius2)**-1.19).real)

def cells(scale):
    # Rounded billows with smaller pockets eroded at their boundaries.
    points = rng.uniform(.09,.91,(scale,scale,scale,3)).astype(np.float32)
    p = np.stack((x,y,z),axis=-1)*scale
    index = np.floor(p).astype(np.int32)
    offset = p-index
    d = np.full(x.shape,4.)
    for delta in np.ndindex(3,3,3):
        step = np.asarray(delta)-1
        sites = points[tuple(np.moveaxis((index+step)%scale,-1,0))]
        d = np.minimum(d,np.sum((offset-step-sites)**2,axis=-1))
    return normalized(-np.sqrt(d))

density = normalized(.78*turbulence(2.6)+.55*cells(6)+.25*cells(13)+.12*turbulence(9))
field = np.clip(128+39*density,0,255).astype(np.uint8)
field = np.pad(field,((0,2),(1,1),(1,1)),mode='wrap')
# RGB/alpha are neighbouring planes. One BC3 sample plus a lerp gives
# trilinear density, including at the join between the last and first slice.
tile = field.reshape(8,8,64,64).transpose(0,2,1,3).reshape(512,512)
mask = np.stack([tile,tile,tile,np.roll(field,-1,axis=0).reshape(8,8,64,64).transpose(0,2,1,3).reshape(512,512)],axis=-1)
dest = Path(__file__).resolve().parents[2]/'SourceArt/FrontEnd/Spaceport/T_Port_Cloud.png'
Image.fromarray(mask).save(dest)
