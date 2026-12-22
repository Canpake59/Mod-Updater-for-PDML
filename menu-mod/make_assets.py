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


def has_var(bp, name):
    # add_member_variable does not skip an existing name: it adds "Name_0". Ask the compiled class instead.
    try:
        unreal.get_default_object(bp.generated_class()).get_editor_property(name)
        return True
    except Exception:
        return False


def add_vars(bp, spec, expose=()):
    for name, ty in spec:
        if not has_var(bp, name):
            lib.add_member_variable(bp, name, ty)
    for name in expose:
        lib.set_blueprint_variable_instance_editable(bp, name, True)
        lib.set_blueprint_variable_expose_on_spawn(bp, name, True)


state = bp_with_parent("SaveGame_ModUpdater_State", unreal.SaveGame)
request = bp_with_parent("SaveGame_ModUpdater_Request", unreal.SaveGame)
add_vars(state, [("SessionId", T("string")), ("CheckComplete", T("bool")), ("ModFolder", ARR(T("string"))),
                 ("DisplayName", ARR(T("string"))), ("InstalledVersion", ARR(T("string"))),
                 ("LatestVersion", ARR(T("string"))), ("UpdateNote", ARR(T("string"))),
                 ("ModPageUrl", ARR(T("string"))), ("Status", ARR(T("int"))), ("Progress", ARR(T("real"))),
                 ("ErrorText", ARR(T("string"))), ("StatusText", ARR(T("string"))),
                 ("Changelog", ARR(T("string"))), ("ChangelogState", ARR(T("int"))), ("UpdateCount", T("int")),
                 ("Summary", T("string")), ("Banner", T("string")), ("LastRequestId", T("int"))])
add_vars(request, [("RequestId", T("int")), ("Action", T("int")), ("ModFolders", ARR(T("string"))),
                   ("Query", T("string")), ("Sort", T("int")), ("Page", T("int")), ("ModId", T("int")),
                   ("ModFolder", T("string")), ("Category", T("int"))])
# The browser's answers (written by the agent; property names must match core/src/browse_state.cpp).
catalog = bp_with_parent("SaveGame_ModUpdater_Catalog", unreal.SaveGame)
details = bp_with_parent("SaveGame_ModUpdater_Details", unreal.SaveGame)
add_vars(catalog, [("ForRequestId", T("int")), ("Status", T("int")), ("ErrorText", T("string")), ("Page", T("int")),
                   ("TotalPages", T("int")), ("ModId", ARR(T("int"))), ("Name", ARR(T("string"))),
                   ("Author", ARR(T("string"))), ("Downloads", ARR(T("string"))), ("ThumbPath", ARR(T("string"))),
                   ("Badge", ARR(T("int")))])
add_vars(details, [("ForRequestId", T("int")), ("Status", T("int")), ("ErrorText", T("string")), ("ModId", T("int")),
                   ("Name", T("string")), ("Author", T("string")), ("Version", T("string")), ("Updated", T("string")),
                   ("Downloads", T("string")), ("ShortDesc", T("string")), ("Description", T("string")),
                   ("PageUrl", T("string")), ("ImagePath", T("string")), ("Action", T("int")),
                   ("ActionReason", T("string")), ("Progress", T("real")), ("LinkFolder", T("string")),
                   ("DepName", ARR(T("string"))), ("DepState", ARR(T("int")))])
for bp in (state, request, catalog, details):
    lib.compile_blueprint(bp)

actor = unreal.load_asset(f"{ROOT}/BP_ModUpdater")
screen = widget("WBP_ModUpdates")
row = widget("WBP_ModUpdateRow")
toast = widget("WBP_UpdateToast")
tile = widget("WBP_ModTile")
ref = lambda bp: lib.get_object_reference_type(bp.generated_class())

add_vars(actor, [("NextRequestId", T("int")), ("PingId", T("int")), ("Acked", T("bool")), ("ToastDone", T("bool")),
                 ("KeyWasDown", T("bool")), ("Elapsed", T("int")), ("Missing", T("bool")),
                 ("State", ref(state)), ("Screen", ref(screen)), ("Toast", ref(toast)), ("CategoryName", T("string")),
                 # request outbox (gen.py OUT_VARS) and the browser's request ids
                 ("OutAction", ARR(T("int"))), ("OutFolders", ARR(T("string"))), ("OutQuery", ARR(T("string"))),
                 ("OutSort", ARR(T("int"))), ("OutPage", ARR(T("int"))), ("OutModId", ARR(T("int"))),
                 ("OutModFolder", ARR(T("string"))), ("OutCategory", ARR(T("int"))), ("SentId", T("int")), ("FlushWait", T("int")),
                 ("ReplaceIdx", T("int")), ("LastBrowseId", T("int")), ("LastDetailsId", T("int"))])
add_vars(screen, [("Owner", ref(actor)), ("Rows", ARR(ref(row))), ("Tiles", ARR(ref(tile))), ("Catalog", ref(catalog)),
                  ("Details", ref(details)), ("BrowseOpen", T("bool")), ("SortIndex", T("int")),
                  ("PageIndex", T("int")), ("PageCount", T("int")), ("BrowseWait", T("int")),
                  # details view
                  ("DetailsOpen", T("bool")), ("DetailsSeen", T("int")), ("DetailsWait", T("int")),
                  ("DetailsAction", T("int")), ("DetailsModId", T("int")), ("DetailsLink", T("string")),
                  ("DetailsUrl", T("string")), ("DetailsImage", T("string")), ("DepsLines", T("string")),
                  ("LastBackTime", T("real")),
                  # sort and category boxes
                  ("SortOpen", T("bool")), ("CatOpen", T("bool")), ("CategoryIndex", T("int"))],
         expose=["Owner"])
add_vars(tile, [("Index", T("int")), ("Owner", ref(actor)), ("ModId", T("int")), ("ThumbShown", T("string"))],
         expose=["Index", "Owner"])
add_vars(row, [("Index", T("int")), ("Owner", ref(actor)), ("Folder", T("string")), ("Url", T("string")),
               ("Status", T("int")),
               # the changelog under the row (gen.py row_graph)
               ("Expanded", T("bool")), ("LogState", T("int"))], expose=["Index", "Owner"])
add_vars(toast, [("Message", T("string"))], expose=["Message"])
for bp in (actor, screen, row, toast, tile):
    lib.compile_blueprint(bp)
# Esc must not pop the screen by itself: OnBackPressed (gen.py HandleBack) closes the details view first.
unreal.get_default_object(screen.generated_class()).set_editor_property("bPopStackOnBackPressed", False)
eal.save_loaded_asset(screen)
log("bPopStackOnBackPressed", unreal.get_default_object(screen.generated_class()).get_editor_property("bPopStackOnBackPressed"))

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

for a in (state, request, catalog, details, actor, screen, row, toast, tile):
    eal.save_loaded_asset(a)
log("done")
