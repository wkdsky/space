from pathlib import Path
from contextlib import contextmanager
import subprocess,os,json,time,ctypes as ct
root=Path(__file__).resolve().parents[3]
art=root/'SourceArt/MarsSystem/Mars/EcoBase/R2_1'
images=root/'Saved/MarsEcoBaseRedo/R2_1_Renders'
master=art/'EcoBase_R2_1_Master.blend'
report=art/'R2_1_Build_Report.json'
names=['','01_overview_match','02_topdown_site','03_dome_interior_match','04_elevator_exterior_closeup','05_elevator_interior_closeup','06_hab_exterior_match','07_hab_cutaway','08_lab_exterior_match','09_lab_cutaway','10_solar_array_and_combiner_closeup','11_topology_wireframe_sheet','12_corridor_junctions_closeup']
def png(i):return images/(names[i]+'.png')
def inspect(paths):
    cmd=r"""
    $p=Get-CimInstance Win32_Process
    $ps=$p|Where-Object {$_.Name -match '^(blender|codex|cl\.exe|link\.exe|dotnet|UnrealBuildTool)' -or $_.ParentProcessId -in ($p|Where-Object Name -like 'codex*').ProcessId}
    $ps|ForEach-Object {if ($_.ProcessId -ne $PID) {"$($_.ProcessId) $($_.Name) $($_.CommandLine)"}}
    Get-ChildItem Saved/CodexLocks -File -Recurse|ForEach-Object FullName
    Get-Content "$env:LOCALAPPDATA/UnrealBuildTool/Log.txt" -Tail 3 -ErrorAction SilentlyContinue
    exit 0"""
    state=subprocess.check_output(['powershell','-NoProfile','-Command',cmd],cwd=root).decode(errors='ignore')
    for line in state.splitlines():
        if any(q.parent in (art,images) for q in paths) and ' blender.exe ' in line.lower() and not line.startswith((str(os.getpid())+' ',str(os.getppid())+' ')) and 'ecobase' in line.lower():
            raise RuntimeError('Other R2 writer '+line[:100])
    subprocess.check_output(['git','--no-optional-locks','status','--short','-uall','--',str(art),str(images),str(Path(__file__).parent),str(images.parent/'R2_1_Audit_Report.md')],cwd=root)
    return [(p.stat().st_mtime_ns,p.stat().st_size) if p.exists() else None for p in paths]
@contextmanager
def writing(paths):
    paths=sorted(set(paths))
    assert all(p.parent in (art,images,Path(__file__).parent) or p==images.parent/'R2_1_Audit_Report.md' for p in paths)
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
                with f:json.dump(dict(session='Mars21-root',pid=os.getpid(),start_FILETIME=start.value,scope=str(rel)),f)
            else:
                if before==inspect(paths):
                    for p in paths:p.parent.mkdir(parents=True,exist_ok=True)
                    yield
                    return
        finally:
            for lk in locks:lk.unlink()
        time.sleep(2)
