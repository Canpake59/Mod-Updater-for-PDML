"""Adds WBP_ModUpdateRow.Pending (bool) once; safe to re-run."""
import unreal

lib = unreal.BlueprintEditorLibrary
bp = unreal.load_asset("/ModUpdater/WBP_ModUpdateRow")
cdo = unreal.get_default_object(bp.generated_class())
try:
    cdo.get_editor_property("Pending")
    unreal.log("MUPEND already present")
except Exception:
    lib.add_member_variable(bp, "Pending", lib.get_basic_type_by_name("bool"))
    lib.compile_blueprint(bp)
    unreal.EditorAssetLibrary.save_loaded_asset(bp)
    unreal.log("MUPEND added")
