import unreal
def log(*a): unreal.log("MU_Y " + " ".join(str(x) for x in a))
for p in ["/JukeboxMod/DA_JukeboxMod", "/ModUpdater/DA_ModUpdater"]:
    try:
        da = unreal.load_asset(p)
        s = da.get_editor_property("Settings")
        log(p, "count", len(s))
        for e in s:
            log(p, "type", type(e).__name__)
            log(p, "TEXT", e.export_text())
    except Exception as ex:
        log(p, "ERR", ex)
