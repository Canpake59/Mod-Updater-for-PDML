# Run inside the Unreal editor: py "F:/PD3ModUpdater/spike/editor/make_spike_savegame.py"
import unreal

path, name = "/ModUpdaterSpike", "SaveGame_ModUpdaterSpike"
lib = unreal.BlueprintEditorLibrary
full = f"{path}/{name}"
if unreal.EditorAssetLibrary.does_asset_exist(full):
    bp = unreal.load_asset(full)
else:
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", unreal.SaveGame)
    bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, path, unreal.Blueprint, factory)

t = lib.get_basic_type_by_name
for var, ty in [("S", t("string")), ("B", t("bool")), ("I", t("int")),
                ("SA", lib.get_array_type(t("string"))), ("IA", lib.get_array_type(t("int"))),
                ("FA", lib.get_array_type(t("real")))]:
    ok = lib.add_member_variable(bp, var, ty)
    unreal.log(f"MU_SPIKE add {var}: {ok}")
lib.compile_blueprint(bp)
unreal.EditorAssetLibrary.save_loaded_asset(bp)
unreal.log(f"MU_SPIKE done {bp.get_path_name()}")
