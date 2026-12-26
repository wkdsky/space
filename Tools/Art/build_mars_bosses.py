"""Rebuild the Tuantuan rig and clips in the Mars source scene."""
import bpy,json,runpy
from pathlib import Path
OUT=Path('D:/projects/space/SourceArt/MarsSystem/Mars/Bosses/Refined');OUT.mkdir(parents=True,exist_ok=True)
boss_names = ('Tuantuan',)
for old in list(bpy.data.objects):
 if old.name.startswith(tuple('SK_MP_'+name for name in boss_names)) or (old.type=='ARMATURE' and old.data.name.startswith(tuple(name+'_Skeleton' for name in boss_names))):
  data=old.data
  bpy.data.objects.remove(old,do_unlink=True)
  if not data.users:
   (bpy.data.armatures if isinstance(data,bpy.types.Armature) else bpy.data.meshes).remove(data)
for old in list(bpy.data.actions):
 if old.name.startswith(tuple('A_MP_'+name+'_' for name in boss_names)):bpy.data.actions.remove(old)
manifest=OUT/'manifest.json'
records=json.loads(manifest.read_text()) if manifest.exists() else {}
records['Tuantuan']=runpy.run_path(str(Path(__file__).with_name('build_tuantuan.py')))['build'](OUT)

def save_bosses():
 versions=bpy.context.preferences.filepaths.save_version
 try:
  bpy.context.preferences.filepaths.save_version=0
  bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'Mars_Bosses.blend'))
 finally:
  bpy.context.preferences.filepaths.save_version=versions
 manifest.write_text(json.dumps(records,indent=2)+'\n')
 print(json.dumps(records))

save_bosses()
