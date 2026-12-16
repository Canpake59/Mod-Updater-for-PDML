"""Drops the duplicate variables (Name_0, Name_1) that re-running make_assets.py created.
Only for Blueprints whose graphs use every real variable; never run it on the SaveGame classes."""
import unreal

lib = unreal.BlueprintEditorLibrary
for path in ["/ModUpdater/BP_ModUpdater", "/ModUpdater/WBP_ModUpdates", "/ModUpdater/WBP_ModUpdateRow",
             "/ModUpdater/WBP_UpdateToast"]:
    bp = unreal.load_asset(path)
    removed = lib.remove_unused_variables(bp)
    lib.compile_blueprint(bp)
    unreal.EditorAssetLibrary.save_loaded_asset(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    unreal.log(f"MUCLEAN {path}: removed {removed}")
unreal.log("MUCLEAN api " + ",".join(n for n in dir(lib) if "variable" in n.lower()))
