"""Bind the two presentation meshes to the same rig and idle as the suit catalog."""
import unreal as u

def bind_preview(mesh,catalog):
    suit=catalog.get_editor_property('suits')[0]
    idle=catalog.get_editor_property('preview_idle')
    assert suit and idle and suit.get_editor_property('skeleton')==idle.get_editor_property('skeleton')
    mesh.modify()
    mesh.set_editor_property('override_materials',[])
    mesh.set_skeletal_mesh_asset(suit)
    mesh.set_animation_mode(u.AnimationMode.ANIMATION_SINGLE_NODE)
    data=mesh.get_editor_property('animation_data')
    data.set_editor_property('anim_to_play',idle)
    data.set_editor_property('saved_looping',True)
    data.set_editor_property('saved_playing',True)
    mesh.set_editor_property('animation_data',data)

def bind_lobby(bp,catalog):
    # Only change the inherited full-body mesh. Leave first-person arms alone.
    sub=u.get_engine_subsystem(u.SubobjectDataSubsystem)
    lib=u.SubobjectDataBlueprintFunctionLibrary
    body=u.get_default_object(bp.generated_class()).mesh
    for handle in sub.k2_gather_subobject_data_for_blueprint(bp):
        obj=lib.get_object_for_blueprint(lib.get_data(handle),bp)
        if isinstance(obj,u.SkeletalMeshComponent) and obj.get_name()==body.get_name():
            bind_preview(obj,catalog)
    bind_preview(body,catalog)
    u.BlueprintEditorLibrary.compile_blueprint(bp)
    body=u.get_default_object(bp.generated_class()).mesh
    assert body.get_editor_property('skeletal_mesh_asset')==catalog.get_editor_property('suits')[0]
    assert body.get_editor_property('animation_data').get_editor_property('anim_to_play')==catalog.get_editor_property('preview_idle')
