"""迷雾云贴图导入（计划 DevDocs/5-Flow/Plans/迷雾.md F-4；设计见地图渲染器卡「新设计：迷雾」，样张 Scripts/three/fog_thin.html）。

用户 2026-10-29 定「丁」：没见过的地方 = 蓝灰云底 + 两层轻薄流动的薄云。云底和薄云都在后处理 M_XWFogPost 里画
（Scripts/create_xw_fog_post.py：按视线和两层云片的交点叠真半透明的薄云；用户看过抖动透空的网点后定，原来的薄云网格材质删了）。
这个脚本只把 Scripts/gen_fog_cloud_tex.py 生成的 ArtGen/fog/fog_cloud.png（R 明暗 · G 厚度 · B 扭动）导入成
/Game/XW/Materials/T_XWFogCloud（双线性、带 mip、线性色），并删掉不再用的 M_XWFogCloud。先跑它，再跑 create_xw_fog_post.py。

py -3 Scripts/gen_fog_cloud_tex.py
UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW-redesign/Scripts/create_xw_fog_cloud.py" -unattended -nopause
"""
import os
import unreal

DIR = '/Game/XW/Materials'
CLOUD_TEX = 'T_XWFogCloud'
OLD_MAT = '/Game/XW/Materials/M_XWFogCloud'   # 薄云网格的材质（F-2b ~ F-4 前半），改到后处理里画后不用了
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary

png = os.path.join(ROOT, 'ArtGen', 'fog', 'fog_cloud.png')
assert os.path.exists(png), 'run py -3 Scripts/gen_fog_cloud_tex.py first'
task = unreal.AssetImportTask()
task.set_editor_property('filename', png)
task.set_editor_property('destination_path', DIR)
task.set_editor_property('destination_name', CLOUD_TEX)
task.set_editor_property('replace_existing', True)
task.set_editor_property('automated', True)
task.set_editor_property('save', False)
tools.import_asset_tasks([task])
cloud_tex = unreal.load_asset('%s/%s' % (DIR, CLOUD_TEX))
assert cloud_tex, 'import failed: ' + png
cloud_tex.set_editor_property('filter', unreal.TextureFilter.TF_BILINEAR)
cloud_tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
cloud_tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_DEFAULT)
cloud_tex.set_editor_property('srgb', False)
eal.save_asset('%s/%s' % (DIR, CLOUD_TEX))

if eal.does_asset_exist(OLD_MAT):
    eal.delete_asset(OLD_MAT)
unreal.log_warning('XW_FOGCLOUD imported %s/%s' % (DIR, CLOUD_TEX))
