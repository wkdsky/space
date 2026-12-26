from pathlib import Path
from contextlib import contextmanager
import subprocess,os,json,time,ctypes as ct
root=Path(__file__).resolve().parents[3]
art=root/'SourceArt/MarsSystem/Mars/EcoBase/R3'
images=root/'Saved/MarsEcoBaseRedo/R3_Renders'
master=art/'EcoBase_R3_Master.blend'
report=art/'R3_Build_Report.json'
tex=art/'Textures'
names=['']+'''01_overview_no_lz 02_topdown_site_final 03_dome_interior_hero 04_dome_blackout_state 05_three_tubes_closeup 06_main_console_and_id_closeup 07_hab_interior_dining_blueprint 08_pod_intact_cutaway 09_pod03_breached_cutaway 10_lab_full_cutaway 11_specimens_and_island_closeup 12_tools_cores_combiner_closeup 13_texture_atlas_sheet 14_lab_exterior_smoothed_terrain'''.split()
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
        if any(q.parent in (art,images) for q in paths) and ' blender.exe ' in line.lower() and not line.startswith((str(os.getpid())+' ',str(os.getppid())+' ')) and "ecobase" in line.lower() and "render3.py" not in line.lower() and "build3.py" not in line.lower():
            raise RuntimeError('Other R3 writer '+line[:100])
    subprocess.check_output(['git','--no-optional-locks','status','--short','-uall','--',str(art),str(images),str(Path(__file__).parent),str(images.parent/'R3_Audit_Report.md')],cwd=root)
    return [(p.stat().st_mtime_ns,p.stat().st_size) if p.exists() else None for p in paths]
@contextmanager
def writing(paths):
    paths=sorted(set(paths))
    assert all(p.parent in (art,art/"Textures",images,Path(__file__).parent) or p==images.parent/'R3_Audit_Report.md' for p in paths)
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
                with f:json.dump(dict(session='MarsR3-root',pid=os.getpid(),start_FILETIME=start.value,scope=str(rel)),f)
            else:
                if before==inspect(paths):
                    for p in paths:p.parent.mkdir(parents=True,exist_ok=True)
                    yield
                    return
        finally:
            for lk in locks:lk.unlink()
        time.sleep(2)
