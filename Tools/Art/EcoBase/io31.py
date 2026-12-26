"""Isolate the offline delta from the R3 backup before loading any builders."""
import io3
from pathlib import Path
base=io3.art
io3.art=base.parent/'R3_1'
io3.tex=io3.art/'Textures'
io3.master=io3.art/'EcoBase_R3_1_Master.blend'
io3.report=io3.art/'R3_1_Build_Report.json'
io3.images=io3.images.parent/'R3_1_Renders'
io3.names[13]='13_texture_atlas_sheet_delta'
# Same atomic per-target protocol, different audit destination and owner.
from contextlib import contextmanager
import os,ctypes as ct,json,time,subprocess
from io3 import root,art,tex,master,report,images,names,png
audit=images.parent/'R3_1_Audit_Report.md'
def inspect(paths):
    cmd=r"""
    $p=Get-CimInstance Win32_Process
    $ps=$p|Where-Object {$_.Name -match '^(blender|codex|cl\.exe|link\.exe|dotnet|UnrealBuildTool|python|UnrealEditor)' -or $_.ParentProcessId -in ($p|Where-Object Name -like 'codex*').ProcessId}
    $ps|ForEach-Object {if ($_.ProcessId -ne $PID) {"$($_.ProcessId) $($_.Name) $($_.CommandLine)"}}
    Get-Content "$env:LOCALAPPDATA/UnrealBuildTool/Log.txt" -Tail 4 -ErrorAction SilentlyContinue
    exit 0"""
    state=subprocess.check_output(['powershell','-NoProfile','-Command',cmd],cwd=root).decode(errors='ignore')
    for line in state.splitlines():
        if ' blender.exe ' in line.lower() and not line.startswith((str(os.getpid())+' ',str(os.getppid())+' ')) and 'ecobase' in line.lower():
            raise RuntimeError('Other Blender writer '+line[:100])
    subprocess.check_output(['git','--no-optional-locks','status','--short','-uall','--',str(art),str(images),str(Path(__file__).parent),str(audit)],cwd=root)
    return [(p.stat().st_mtime_ns,p.stat().st_size) if p.exists() else None for p in paths]
@contextmanager
def writing(paths):
    paths=sorted(set(paths))
    assert all(p.parent in (art,tex,images,Path(__file__).parent) or p==audit for p in paths)
    while True:
        locks=[]
        before=inspect(paths)
        try:
            for p in paths:
                rel=p.relative_to(root)
                lk=root/'Saved/CodexLocks/files'/(str(rel)+'.lock')
                lk.parent.mkdir(parents=True,exist_ok=True)
                start=ct.c_ulonglong()
                args=[ct.byref(ct.c_ulonglong()) for _ in range(3)]
                ct.windll.kernel32.GetProcessTimes(ct.c_void_p(-1),ct.byref(start),*args)
                try:f=lk.open('x')
                except FileExistsError:break
                locks.append(lk)
                with f:json.dump(dict(session='MarsR3.1',pid=os.getpid(),start_FILETIME=start.value,scope=str(rel)),f)
            else:
                if before==inspect(paths):
                    for p in paths:p.parent.mkdir(parents=True,exist_ok=True)
                    yield
                    return
        finally:
            for lk in locks:lk.unlink()
        time.sleep(2)
io3.writing=writing
def seed():
    src=base/'Textures'
    files=[tex/p.name for p in src.glob('*.png') if not (tex/p.name).exists()]
    with writing(files):
        for dst in files:
            if not dst.exists():dst.write_bytes((src/dst.name).read_bytes())
if __name__=='__main__':seed()
