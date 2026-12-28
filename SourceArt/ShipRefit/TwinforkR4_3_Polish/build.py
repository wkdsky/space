"""Blender 5.2 -b --factory-startup -P build.py -- export. Reuse the archived R4.2 construction sets."""
import sys,json,collections,itertools
from pathlib import Path
dst=Path(__file__).resolve().parent
ref=dst.parent/'TwinforkR4_1'
archive=dst.parent/'TwinforkR4_2_Export'
def source(name,folder=archive):return (folder/(name+'.py')).read_text(encoding='utf8')
def run43(code):exec(compile(code,'<R43>','exec'),globals())
def execute(file):run43(file.read_text(encoding='utf8'))
def local(name):run43(source(name,dst))
# Work in cm. The original cell is Blender handed, replacement equipment uses numerical UE axes.
old=source('build')
run43(old[old.index('src='):old.index("execute(dst/'pose.py')")])
run43(source('pose').replace("UpperDoor=T(0,-12*min(4*d,1),54*d),LowerDoor=T(0,-12*min(4*d,1),-54*d),","UpperDoor=T(0,-6,61)@R('X',104*d),"))
run43(old[old.index('def part'):old.index("run41('cell')")])
cell=source('cell',ref)
run43(cell[:cell.index('    for k in range(2):')]+cell[cell.index('    pipe([cheek(2+'):])
# Construct only the fixed chassis. None of the old landing hardware is used.
run43(source('chassis',ref).split('for x in (250,-470):')[0])
run43(old[old.index("run41('interface')"):old.index('# Dedicated rear')])
run43(old[old.index("parts[hull('ForkFrame')][0].extend"):old.index("execute(dst/'modules.py')")])
modules=source('modules').split("execute(dst/'stations.py')")[0]
run43(modules.replace("e=.32,d=Y,k=24","e=.32,d=Y,k=96").replace("m,.56,k=12","m,.48,k=40"))
local('nose')
local('legs')
local('canopy')
local('tessellate')
local('check')
if 'export' in sys.argv:
    package=source('package').replace("execute(dst/'fbx.py')","local('export')").replace('Twinfork_R4_2','Twinfork_R4_3')
    run43(package)
