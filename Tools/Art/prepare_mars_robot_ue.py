"""Blender batch. Stage the existing rigid skins and PBR maps for Unreal import."""
from pathlib import Path
import sys
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import rig_mars_robots as rigs

dest = Path(__file__).resolve().parents[2] / 'Saved/RobotSwap'
dest.mkdir(exist_ok=True, parents=True)
for i, key in enumerate(rigs.MODELS):
    robot = rigs.Robot(i)
    glb = rigs.GLB(rigs.OUT / (robot.name + '.glb'))
    parts, _ = rigs.unpack(robot, glb, {})
    # FBX import negates Y. Keep FL at -Y and J_Pitch on its authored side.
    mirror = np.array([1, -1, 1])
    robot.bones = {name: xyz * mirror for name, xyz in robot.bones.items()}
    parts = [(name, bone, xyz * mirror, faces[:, ::-1], normals * mirror, uv, mat)
             for name, bone, xyz, faces, normals, uv, mat in parts]
    # The runtime drives the weapon slides and pitch on the reference pose.
    with rigs.tempfile.TemporaryDirectory(dir=dest) as tmp:
        rigs.export_fbx(robot, glb, parts, dest / ('SK_' + key + '.fbx'), Path(tmp), {}, bake_flip=False)
    for slot in glb.g['materials']:
        pbr = slot['pbrMetallicRoughness']
        for suffix, ref in [('Base', pbr['baseColorTexture']), ('Normal', slot['normalTexture']),
                            ('MR', pbr['metallicRoughnessTexture']), ('Glow', slot['emissiveTexture'])]:
            image = glb.g['images'][glb.g['textures'][ref['index']]['source']]
            ext = '.jpg' if image['mimeType'] == 'image/jpeg' else '.png'
            (dest / ('T_' + slot['name'] + '_' + suffix + ext)).write_bytes(glb.view(image['bufferView']))
    print('STAGED', key, flush=True)
