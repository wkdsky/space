'''Paths, textures and file leases for the incremental R3.2 pass.'''
from pathlib import Path
import sys, json, hashlib, subprocess, contextlib, os, time, ctypes as ct
import io31
root=io31.root
here=Path(__file__).resolve().parent
base=io31.art
art=base.parent/'R3_2'
worm=base.parent/'R4A_2_Worm'
tex=art/'Textures'
master=art/'EcoBase_R3_2_Master.blend'
report=art/'R3_2_Build_Report.json'
images=io31.images.parent/'R3_2_Renders'
plates=[images/(s+'.png') for s in ('01_tool_annex_overview_and_45deg','02_console_pilot_lamps_on_off','03_combiner_status_lamps_on_off','04_lab_bm_specimen_updated')]
static=worm/'SM_Eco_SpecimenBM_R4A2.fbx'
original=base/'EcoBase_R3_1_Master.blend'
labels=tex/'T_Eco_PowerMark.png'
card=tex/'T_Eco_LabGuideBM.png'
emissive=tex/'T_Eco_LabGuideBM_Emissive.png'
def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def inspect(files):
    io31.inspect(files)
    subprocess.check_output(['git','--no-optional-locks','status','--short','-uall','--',str(art),str(images),str(here)],cwd=root)
    return {p:(p.stat().st_mtime_ns,p.stat().st_size) if p.exists() else None for p in files}
@contextlib.contextmanager
def writing(files):
    files=sorted(set(files))
    assert all(p.parent in (art,tex,images) for p in files)
    start=ct.c_ulonglong()
    ct.windll.kernel32.GetProcessTimes(ct.c_void_p(-1),ct.byref(start),*[ct.byref(ct.c_ulonglong()) for _ in range(3)])
    while True:
        snapshot=inspect(files)
        held=[]
        try:
            for p in files:
                rel=p.relative_to(root)
                lock=root/'Saved/CodexLocks/files'/(str(rel)+'.lock')
                lock.parent.mkdir(parents=True,exist_ok=True)
                try:f=lock.open('x')
                except FileExistsError:break
                held.append(lock)
                with f:json.dump(dict(session='MarsEco-R3.2',pid=os.getpid(),start_FILETIME=start.value,scope=str(rel)),f)
            else:
                if snapshot==inspect(files):
                    for p in files:p.parent.mkdir(parents=True,exist_ok=True)
                    yield
                    return
        finally:
            for lock in held:lock.unlink()
        time.sleep(2)
def power_marks():
    from PIL import Image,ImageDraw,ImageFont
    press=Image.new('RGB',(2048,1536),'#18232c')
    d=ImageDraw.Draw(press)
    for i,k in enumerate('ABC'):
        y=i*384+192
        d.text((1024,y-5),k,font=ImageFont.truetype('C:/Windows/Fonts/bahnschrift.ttf',316),anchor='mm',fill='#f6f3df')
    return press

def desk_plates(bake):
    import labtex3,spec31
    triangles={}
    for code in labtex3.keys:
        path=static if code=='BM' else base/('SM_Eco_Specimen'+code+'.fbx')
        xyz,f,_,_=spec31.triangles(spec31.read_fbx(path.read_bytes()))
        triangles[code]=xyz[f]
    labtex3.guide_desk(triangles,bake)

def maps():
    plates={}
    def collect(name,img,**kwargs):
        plates[name]=img
    desk_plates(collect)
    im=plates['LabGuideBM']
    press=power_marks()
    # Keep the relative texture reference in the unmodified static FBX resolvable.
    normal=tex/'T_Juvenile_Normal.png'
    with writing([card,emissive,labels,normal]):
        if not normal.exists():normal.write_bytes((worm/'Textures'/normal.name).read_bytes())
        assert sha(normal)==sha(worm/'Textures'/normal.name)
        for p in (card,emissive):im.save(p)
        press.save(labels)
if __name__=='__main__':maps()
