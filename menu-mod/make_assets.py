# Run in the Unreal editor (CrimeFactory modkit) after creating the "ModUpdater" Logic Mod:
#   py "F:/PD3ModUpdater/menu-mod/make_assets.py"
# Creates the save classes, widget blueprints and variables the menu mod needs, and the mod's settings.
# Idempotent: existing assets and variables are kept. Log lines start with MU_A.
import unreal

ROOT = "/ModUpdater"
lib = unreal.BlueprintEditorLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary


def log(*a):
    unreal.log("MU_A " + " ".join(str(x) for x in a))


def make(name, factory, asset_class):
    path = f"{ROOT}/{name}"
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    a = tools.create_asset(name, ROOT, asset_class, factory)
    log("created", path, a is not None)
    return a


def bp_with_parent(name, parent):
    f = unreal.BlueprintFactory()
    f.set_editor_property("parent_class", parent)
    return make(name, f, unreal.Blueprint)


def widget(name):
    f = unreal.WidgetBlueprintFactory()
    f.set_editor_property("parent_class", unreal.UserWidget)
    return make(name, f, unreal.WidgetBlueprint)


T = lib.get_basic_type_by_name
ARR = lib.get_array_type


def add_vars(bp, spec, expose=()):
    for name, ty in spec:
        lib.add_member_variable(bp, name, ty)  # no-op (False) if it exists
    for name in expose:
        lib.set_blueprint_variable_instance_editable(bp, name, True)
        lib.set_blueprint_variable_expose_on_spawn(bp, name, True)


state = bp_with_parent("SaveGame_ModUpdater_State", unreal.SaveGame)
request = bp_with_parent("SaveGame_ModUpdater_Request", unreal.SaveGame)
add_vars(state, [("SessionId", T("string")), ("CheckComplete", T("bool")), ("ModFolder", ARR(T("string"))),
                 ("DisplayName", ARR(T("string"))), ("InstalledVersion", ARR(T("string"))),
                 ("LatestVersion", ARR(T("string"))), ("UpdateNote", ARR(T("string"))),
                 ("ModPageUrl", ARR(T("string"))), ("Status", ARR(T("int"))), ("Progress", ARR(T("real"))),
                 ("ErrorText", ARR(T("string"))), ("StatusText", ARR(T("string"))), ("UpdateCount", T("int")),
                 ("Summary", T("string")), ("Banner", T("string")), ("LastRequestId", T("int"))])
add_vars(request, [("RequestId", T("int")), ("Action", T("int")), ("ModFolders", ARR(T("string")))])
for bp in (state, request):
    lib.compile_blueprint(bp)

actor = unreal.load_asset(f"{ROOT}/BP_ModUpdater")
screen = widget("WBP_ModUpdates")
row = widget("WBP_ModUpdateRow")
toast = widget("WBP_UpdateToast")
ref = lambda bp: lib.get_object_reference_type(bp.generated_class())

add_vars(actor, [("NextRequestId", T("int")), ("PingId", T("int")), ("Acked", T("bool")), ("ToastDone", T("bool")),
                 ("KeyWasDown", T("bool")), ("Elapsed", T("int")), ("Missing", T("bool")),
                 ("State", ref(state)), ("Screen", ref(screen)), ("Toast", ref(toast)), ("CategoryName", T("string"))])
add_vars(screen, [("Owner", ref(actor)), ("Rows", ARR(ref(row)))], expose=["Owner"])
add_vars(row, [("Index", T("int")), ("Owner", ref(actor)), ("Folder", T("string")), ("Url", T("string")),
               ("Status", T("int"))], expose=["Index", "Owner"])
add_vars(toast, [("Message", T("string"))], expose=["Message"])
for bp in (actor, screen, row, toast):
    lib.compile_blueprint(bp)

# Settings: group "ModUpdater" with keybind OpenModUpdates (F7) and toggle ShowNotification (on).
da = unreal.load_asset(f"{ROOT}/DA_ModUpdater")
unreal.load_asset("/PDML/Blueprints/Settings/FPDML_Settings_Group")
settings = da.get_editor_property("Settings")
if len(settings) == 0 or "GROUP TITLE" in settings[0].export_text():
    group_text = (
        '(UniqueID_14_9E2388D140FD0F5CC27159BF31691E4B="ModUpdater",'
        'DisplayText_3_953691F04DA81241B9F3138DB0E0E465="Mod Updater",'
        'ToggleSettings_27_FAE3628D469A1EFAAF8BE3B8E5A9E47B=((UniqueID_14_9E2388D140FD0F5CC27159BF31691E4B="ShowNotification",'
        'DisplayText_3_953691F04DA81241B9F3138DB0E0E465="Show update notification",'
        'Description_22_7404AE8143E919CB724171AF879D550B=INVTEXT("Show a message in the main menu when mod updates are available."),'
        'DefaultValue_15_BBFEA5D845784CF86B1D56BB7C708DF3=True,RowIndex_19_426EDEE2459B020856ABB69E390B2F3A=1)),'
        'KeybindSettings_35_53803FDD4EE7EA967CE44DB23314B40E=((UniqueID_14_9E2388D140FD0F5CC27159BF31691E4B="OpenModUpdates",'
        'DisplayText_3_953691F04DA81241B9F3138DB0E0E465="Open Mod Updates",'
        'Description_25_102743E14C02E109C8318EBC1F51B0EF=INVTEXT("Opens the Mod Updates screen in the main menu."),'
        'DefaultPrimary_17_BBFEA5D845784CF86B1D56BB7C708DF3=(Key=F7),RowIndex_22_64A042194EABC5C9509362B86B546B49=0)))')
    try:
        settings.resize(0)
        settings.resize(1)  # default-constructs one FPDML_Settings_Group
        g = settings[0]
        log("element type", type(g))
        g.import_text(group_text)
        settings[0] = g
        da.set_editor_property("Settings", settings)
        eal.save_loaded_asset(da)
        log("settings set", da.get_editor_property("Settings")[0].export_text())
    except Exception as e:
        log("settings ERR", repr(e), [n for n in dir(unreal) if "PDML" in n])
else:
    log("settings exist", settings[0].export_text())

for a in (state, request, actor, screen, row, toast):
    eal.save_loaded_asset(a)
log("done")
