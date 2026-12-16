# Logs what the editor's Python API can do for the menu mod. Output lines start with MU_X.
import unreal
def log(*a): unreal.log("MU_X " + " ".join(str(x) for x in a))
log("WidgetTree", hasattr(unreal, "WidgetTree"))
log("WidgetBlueprintFactory", hasattr(unreal, "WidgetBlueprintFactory"))
for cls in ["WidgetBlueprint", "BlueprintEditorLibrary", "EditorUtilityLibrary", "WidgetBlueprintLibrary"]:
    c = getattr(unreal, cls, None)
    log(cls, [m for m in dir(c) if not m.startswith("_")] if c else None)
da = unreal.load_asset("/ModUpdaterSpike/DA_ModUpdaterSpike")
log("DA class", da.get_class().get_path_name())
for name in ["mod_data", "settings", "Settings", "ModData"]:
    try:
        v = da.get_editor_property(name)
        log("DA prop", name, type(v), v)
    except Exception as e:
        log("DA prop", name, "ERR", e)
try:
    s = da.get_editor_property("settings")
    log("settings type", type(s))
except Exception as e:
    log("settings err", e)
log("struct names", [n for n in dir(unreal) if "PDML" in n or "ModMeta" in n or "Keybind" in n or "Setting" in n and "PDML" in n])
