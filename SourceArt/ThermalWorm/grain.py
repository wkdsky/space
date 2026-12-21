from pathlib import Path
import numpy as np
from PIL import Image

# Shared, tileable microscopic rock relief. Macro wear and crevice occlusion use the mesh masks.
out=Path(__file__).parent
rng=np.random.default_rng(7831)
size=2048
height=np.zeros((size,size),np.float32)
for n,amp in [(48,.35),(128,.2),(256,.12),(512,.12),(1024,.08),(2048,.035)]:
    v=rng.standard_normal((n,n),dtype=np.float32)
    padded=np.pad(v,2,mode='wrap')
    image=Image.fromarray(padded).resize((size,size),Image.Resampling.BICUBIC,box=(2,2,n+2,n+2))
    height+=amp*np.asarray(image)
def save(data,name):
    Image.fromarray(np.clip(data*255+.5,0,255).astype(np.uint8)).save(out/('T_Worm_'+name+'.png'))
normal=np.stack([(np.roll(height,1,1)-np.roll(height,-1,1))*.54,(np.roll(height,-1,0)-np.roll(height,1,0))*.54,np.ones_like(height)],axis=-1)
normal/=np.linalg.norm(normal,axis=2,keepdims=True)
save(normal*.5+.5,'Mineral_N')
save(np.stack([.92+.09*height,.8+.06*np.tanh(height*2),.48+.42*height],axis=-1),'Mineral_Masks')
