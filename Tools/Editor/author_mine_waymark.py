"""Paint the inside wall just before the D1 fork in the loaded mine."""
import unreal as u
ed=u.get_editor_subsystem(u.EditorActorSubsystem)
actors={a.get_actor_label():a for a in ed.get_all_level_actors()}
mine=actors['NM_Settlement']
dest='/Game/Space/Planets/MarsSystem/Mars/Environment/Noctis/Mine'
name='M_NM_ReclaimPaint'
lib=u.EditorAssetLibrary
mat=lib.load_asset(dest+'/'+name) if lib.does_asset_exist(dest+'/'+name) else u.AssetToolsHelpers.get_asset_tools().create_asset(name,dest,u.Material,u.MaterialFactoryNew())
E=u.MaterialEditingLibrary
E.delete_all_material_expressions(mat)
mat.set_editor_properties(dict(material_domain=u.MaterialDomain.MD_DEFERRED_DECAL,blend_mode=u.BlendMode.BLEND_TRANSLUCENT))
def node(cls,x,y,**kw):
    a=E.create_material_expression(mat,cls,x,y)
    a.set_editor_properties(kw)
    return a
def output(key,a):
    assert E.connect_material_property(a,'',getattr(u.MaterialProperty,'MP_'+key))
uv=node(u.MaterialExpressionTextureCoordinate,-980,130)
pin=u.CustomInput()
pin.set_editor_property('input_name','UV')
# Decal UV is local Z,Y. Paint a double pass with a dry edge and runs.
code="""
float2 p=UV.yx;
float2 cell=floor(p*340);
float fleck=frac(52.982*frac(dot(cell,float2(.06711,.00584))));
float2 coarse=floor(p*166);
float chip=frac(52.982*frac(dot(coarse,float2(.06711,.00584))));
float d=1;
float2 a[7]={float2(.115,.21),float2(.138,.175),float2(.425,.73),float2(.832,.795),float2(.254,.31),float2(.70,.693),float2(.51,.732)};
float2 b[7]={float2(.824,.777),float2(.74,.695),float2(.842,.798),float2(.77,.375),float2(.249,.139),float2(.695,.49),float2(.505,.61)};
float r[7]={.042,.023,.039,.044,.005,.006,.004};
[unroll] for(int i=0;i<7;i++){
 float2 q=p-a[i],v=b[i]-a[i];
 float t=saturate(dot(q,v)/dot(v,v));
 d=min(d,length(q-v*t)-r[i]*(1-.21*t));
}
d+=.008*(chip-.5)+.012*(fleck-.5);
float paint=1-smoothstep(-.008,.009,d);
float spray=step(.88,fleck)*(1-smoothstep(.002,.042,d))*.72;
return saturate(max(paint,spray)*(.83+.17*fleck)*(.38+.62*step(.043,chip)));
"""
mask=node(u.MaterialExpressionCustom,-600,130,inputs=[pin],code=code,output_type=u.CustomMaterialOutputType.CMOT_FLOAT1)
assert E.connect_material_expressions(uv,'',mask,'UV')
output('OPACITY',mask)
for key,y,c in [('BASE_COLOR',-180,(.76,.265,.018)),('EMISSIVE_COLOR',330,(.12,.045,.005))]:
    output(key,node(u.MaterialExpressionConstant3Vector,-360,y,constant=u.LinearColor(*c,1)))
E.recompile_material(mat)
assert lib.save_loaded_asset(mat,False)
t=mine.get_actor_transform()
p=u.MathLibrary.transform_location(t,u.Vector(-12068,-3935,-233))
rot=u.MathLibrary.compose_rotators(u.Rotator(yaw=-99),t.rotation.rotator())
label='NM_D1_ReclaimArrow'
a=actors.get(label) or ed.spawn_actor_from_class(u.DecalActor,p,rot)
a.set_actor_label(label)
a.set_folder_path('Mars/NoctisMine/Reclaim')
a.set_editor_property('tags',['PlanetSurfaceContent'])
d=a.get_component_by_class(u.DecalComponent)
d.set_mobility(u.ComponentMobility.MOVABLE)
a.set_actor_location_and_rotation(p,rot,False,True)
d.set_editor_properties(dict(decal_size=u.Vector(100,129,87),fade_screen_size=.001))
d.set_decal_material(mat)
k=u.AttachmentRule.KEEP_WORLD
a.attach_to_actor(actors['Mars_PlanetAnchor'],'',k,k,k,False)
a.set_owner(actors['Mars_PlanetAnchor'])
