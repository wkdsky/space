"""Convert the Blockbench rigid-part animation to a weighted, foot-pivoted FBX."""
import math
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector


def export(source, destination):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    assert bpy.ops.wm.fbx_import(filepath=str(source)) == {'FINISHED'}
    scene = bpy.context.scene
    parts = [obj for obj in scene.objects if obj.type == 'MESH']
    source_actions = {action.name: action for action in bpy.data.actions}
    joints = sorted({slot.name_display for action in source_actions.values() for slot in action.slots})
    sources = {name: bpy.data.objects[name] for name in joints}
    def use_action(action):
        for name, obj in sources.items():
            slot = next((slot for slot in action.slots if slot.name_display == name), None)
            obj.animation_data.action = action if slot else None
            if slot:
                obj.animation_data.action_slot = slot
        start, end = map(round, action.frame_range)
        scene.frame_set(start)
        return start, end

    # The exported object frame has one leg raised. DEATH starts on all four feet.
    use_action(source_actions['DEATH'])
    vertices = [obj.matrix_world @ vertex.co for obj in parts for vertex in obj.data.vertices]
    minimum = Vector(tuple(min(point[i] for point in vertices) for i in range(3)))
    maximum = Vector(tuple(max(point[i] for point in vertices) for i in range(3)))
    print('GridBUG source bounds in metres:', tuple(minimum), tuple(maximum))

    # Bake centimetres into both the mesh and armature to keep Unreal animation tracks at unit scale.
    scene.unit_settings.system = 'METRIC'
    scene.unit_settings.scale_length = .01
    basis = (Matrix.Translation((0, 0, -100 * minimum.z)) @ Matrix.Scale(100, 4)
             @ Matrix.Rotation(-math.pi / 2, 4, 'Z'))
    rest = {name: obj.matrix_world.copy() for name, obj in sources.items()}
    armature = bpy.data.armatures.new('GridBUGSkeleton')
    rig = bpy.data.objects.new('Armature', armature)
    scene.collection.objects.link(rig)
    bpy.ops.object.select_all(action='DESELECT')
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    for name, matrix in [('Root', Matrix.Identity(4)), *rest.items()]:
        bone = armature.edit_bones.new(name)
        bone.head = (basis @ matrix).translation if name != 'Root' else (0, 0, 0)
        bone.tail = bone.head + Vector((0, 10, 0))
        if name != 'Root':
            bone.parent = armature.edit_bones['Root']
    bpy.ops.object.mode_set(mode='OBJECT')

    converted = []
    palette = bpy.data.materials.new('GridBUGTexture')
    for part in parts:
        anchor = part
        while anchor and anchor.name not in sources:
            anchor = anchor.parent
        geometry = part.data.copy()
        geometry.transform(basis @ part.matrix_world)
        geometry.materials.clear()
        geometry.materials.append(palette)
        colors = geometry.color_attributes.new(name='CoreMask', type='BYTE_COLOR', domain='CORNER')
        for color in colors.data:
            color.color = (float(anchor is not None and anchor.name == 'beveled_cuboid'), 0, 0, 1)
        skin = bpy.data.objects.new(part.name + '_skin', geometry)
        scene.collection.objects.link(skin)
        skin.vertex_groups.new(name=anchor.name if anchor else 'Root').add(
            list(range(len(geometry.vertices))), 1.0, 'REPLACE')
        skin.select_set(True)
        converted.append(skin)
    rig.select_set(False)
    bpy.context.view_layer.objects.active = converted[0]
    bpy.ops.object.join()
    mesh = bpy.context.view_layer.objects.active
    mesh.name = 'GridBUG'
    mesh.parent = rig
    mesh.modifiers.new('Rigid part weights', 'ARMATURE').object = rig

    def start_baked_action(name):
        rig.animation_data_create().action = bpy.data.actions.new(name)

    def key(bone, frame):
        for field in ('location', 'rotation_quaternion', 'scale'):
            bone.keyframe_insert(data_path=field, frame=frame, group=bone.name)

    for name, action in source_actions.items():
        action.name = 'Source_' + name
        start, end = use_action(action)
        first = {name: obj.matrix_world.inverted() for name, obj in sources.items()}
        start_baked_action(name)
        for frame in range(start, end + 1):
            scene.frame_set(frame)
            for name, obj in sources.items():
                bone = rig.pose.bones[name]
                deformation = basis @ rest[name] @ first[name] @ obj.matrix_world @ rest[name].inverted() @ basis.inverted()
                bone.matrix = deformation @ bone.bone.matrix_local
                key(bone, frame)
        rig.animation_data.action = None

    for name, height, tilt in [('IDLE', 2.7, 0), ('HIT', 1.2, .12)]:
        start_baked_action(name)
        for frame, pulse in [(1, 0), (6, 1), (12, 0)]:
            for bone in rig.pose.bones:
                bone.matrix_basis = Matrix.Identity(4)
                if bone.name == 'beveled_cuboid':
                    bone.matrix_basis = Matrix.Translation((0, 0, height * pulse)) @ Matrix.Rotation(tilt * pulse, 4, 'X')
                key(bone, frame)
        rig.animation_data.action = None

    for obj in parts + list(sources.values()):
        bpy.data.objects.remove(obj, do_unlink=True)
    for action in source_actions.values():
        bpy.data.actions.remove(action)
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    def write(path, animated):
        assert bpy.ops.export_scene.fbx(filepath=str(path), use_selection=True, object_types={'ARMATURE', 'MESH'},
                                       add_leaf_bones=False, bake_anim=animated, bake_anim_use_all_actions=False,
                                       bake_anim_use_nla_strips=False, bake_anim_simplify_factor=0,
                                       apply_unit_scale=True) == {'FINISHED'}

    write(destination, False)
    mesh.select_set(False)
    for action in list(bpy.data.actions):
        rig.animation_data.action = action
        scene.frame_start, scene.frame_end = map(round, action.frame_range)
        write(destination.with_name(f'A_GridBUG_{action.name}.fbx'), True)


if __name__ == '__main__':
    source_path, output_path = map(Path, sys.argv[sys.argv.index('--') + 1:])
    export(source_path, output_path)
