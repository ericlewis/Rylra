"""Bake STABUILD's structural settings into the station without loading its example game in play."""
import unreal as u
lib=u.EditorAssetLibrary
def defaults(name):
    path='/Game/Stabuild/Blueprints/'+name
    cls=u.load_class(None,path+'.'+name.split('/')[-1]+'_C')
    assert cls,path
    return u.get_default_object(cls)
manager=defaults('BP_ConstructionManager')
piece=defaults('BP_BuildingComponent')
base=manager.get_editor_property('DefaultStabilityForBaseStructures')
loss=manager.get_editor_property('StabilityLossOnTransmission')
colors=piece.get_editor_property('StabilityColorCurve')
assert 0<loss<base and isinstance(colors,u.CurveLinearColor)
limits={}
for label,key in [('WALL','Wall_2x2'),('DOORWAY','Wall_2x2'),('DOOR','Door'),('FLOOR','Floor_2x2'),('STAIRS','Stairs_26')]:
    ob=defaults('BuildingComponents/BP_BC_'+key)
    limits[getattr(u.OutlandsBuildPiece,label)]=ob.get_editor_property('MaxStability')
assert min(limits.values())>0
folder='/Game/Rylra/Horizon/Systems'
name='DA_StationSupport'
if not lib.does_asset_exist(folder+'/'+name):
    factory=u.DataAssetFactory()
    factory.set_editor_property('data_asset_class',u.RylraSupportProfile)
    profile=u.AssetToolsHelpers.get_asset_tools().create_asset(name,folder,u.RylraSupportProfile,factory)
else:
    profile=lib.load_asset(folder+'/'+name)
for key,val in [('BaseStrength',base),('JointLoss',loss),('Limits',limits),('Colors',colors)]:
    profile.set_editor_property(key,val)
assert lib.save_loaded_asset(profile,False)
u.log('Arc STABUILD base %d, joint %d, caps %s, curve %s'%(base,loss,limits,colors.get_name()))
