"""Split the existing palette-mapped security camera FBX at its swivel joint."""
import math
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

SOURCE = Path(__file__).resolve().parents[2] / 'SourceArt/MarsSystem/Mars/Station/Refined'
NAME = 'SM_MP_Security_Camera'


def export_part(objects, suffix, origin):
    bpy.ops.object.select_all(action='DESELECT')
    # The original lens faces Blender -Y. The split assets face Unreal +X.
    to_pivot = Matrix.Rotation(math.pi / 2, 4, 'Z') @ Matrix.Translation(-origin)
    for obj in objects:
        obj.data.transform(to_pivot @ obj.matrix_world)
        obj.matrix_world = Matrix.Identity(4)
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    obj = bpy.context.object
    obj.name = NAME + '_' + suffix
    bpy.ops.object.material_slot_remove_unused()
    bpy.ops.export_scene.fbx(filepath=str(SOURCE / (NAME + '_' + suffix + '.fbx')),
                             use_selection=True, object_types={'MESH'}, apply_unit_scale=True,
                             axis_forward='-Y', axis_up='Z', bake_anim=False, add_leaf_bones=False)
    bpy.data.objects.remove(obj, do_unlink=True)


def build():
    previous_selection = list(bpy.context.selected_objects)
    previous_active = bpy.context.view_layer.objects.active
    bpy.ops.object.select_all(action='DESELECT')
    bpy.ops.import_scene.fbx(filepath=str(SOURCE / (NAME + '.fbx')))
    original, = bpy.context.selected_objects
    bpy.context.view_layer.objects.active = original
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.mesh.separate(type='LOOSE')
    bpy.ops.object.mode_set(mode='OBJECT')
    parts = sorted(bpy.context.selected_objects, key=lambda obj: -sum(
        (obj.matrix_world @ vertex.co).y for vertex in obj.data.vertices) / len(obj.data.vertices))
    assert len(parts) == 6, 'Expected a mounting plate, arm, body, two lens parts and red indicator'
    export_part(parts[:2], 'Mount', Vector((0, .06, 0)))
    export_part(parts[2:], 'Gimbal', Vector((0, -.35, -.17)))
    for obj in previous_selection:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = previous_active


if __name__ == '__main__':
    build()
