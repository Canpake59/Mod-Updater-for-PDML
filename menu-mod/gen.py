"""Generates the ModUpdater menu mod's widget layouts and Blueprint graphs as Unreal clipboard text.

Paste each file from menu-mod/t3d/ into the matching editor (layouts into the widget Hierarchy, graphs into the
Event Graph). Run: python -I menu-mod/gen.py
"""
import os
import uuid

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "t3d")

# ---------------------------------------------------------------- class paths
def bpc(path, name):
    return f"/Script/Engine.BlueprintGeneratedClass'{path}.{name}_C'"


def wbpc(path, name):
    return f"/Script/UMG.WidgetBlueprintGeneratedClass'{path}.{name}_C'"


def ncls(path):
    return f"/Script/CoreUObject.Class'{path}'"


ACTOR = bpc("/ModUpdater/BP_ModUpdater", "BP_ModUpdater")
STATE = bpc("/ModUpdater/SaveGame_ModUpdater_State", "SaveGame_ModUpdater_State")
REQUEST = bpc("/ModUpdater/SaveGame_ModUpdater_Request", "SaveGame_ModUpdater_Request")
SCREEN = wbpc("/ModUpdater/WBP_ModUpdates", "WBP_ModUpdates")
ROW = wbpc("/ModUpdater/WBP_ModUpdateRow", "WBP_ModUpdateRow")
TOAST = wbpc("/ModUpdater/WBP_UpdateToast", "WBP_UpdateToast")
SETTINGS = bpc("/PDML/Blueprints/Settings/BPFL_PDML_Settings", "BPFL_PDML_Settings")
LOADER = bpc("/PDML/Blueprints/Utilities/BPFL_ModLoader", "BPFL_ModLoader")
MATH = ncls("/Script/Engine.KismetMathLibrary")
SYS = ncls("/Script/Engine.KismetSystemLibrary")
STR = ncls("/Script/Engine.KismetStringLibrary")
TEXTLIB = ncls("/Script/Engine.KismetTextLibrary")
ARRAY = ncls("/Script/Engine.KismetArrayLibrary")
GS = ncls("/Script/Engine.GameplayStatics")
INPUT = ncls("/Script/Engine.KismetInputLibrary")
USERWIDGET = ncls("/Script/UMG.UserWidget")
WIDGET = ncls("/Script/UMG.Widget")
TEXTBLOCK = ncls("/Script/UMG.TextBlock")
PANEL = ncls("/Script/UMG.PanelWidget")
BUTTON = ncls("/Script/UMG.Button")
PC = ncls("/Script/Engine.PlayerController")
STACKWIDGET = ncls("/Script/Starbreeze.SBZMenuStackWidget")
STACKSCREEN = ncls("/Script/Starbreeze.SBZMenuStackScreenWidget")
PUSHSCREEN = ncls("/Script/Starbreeze.SBZAsyncAction_PushDynamicScreen")
UISTATICS = ncls("/Script/Starbreeze.SBZUIStatics")
UIMANAGER = ncls("/Script/Starbreeze.SBZUIManager")
MAINMENU_MODE = ncls("/Script/Starbreeze.SBZGameModeMainMenu")
GAMEMODE = ncls("/Script/Engine.GameModeBase")
# The game's own UI pieces (loaded from the installed game at runtime; nothing of them ships in our pak).
TEXTBUTTON = wbpc("/Game/UI/Widgets/Menus/Buttons/WBP_UI_TextButton", "WBP_UI_TextButton")
ACTIONBUTTON = wbpc("/Game/UI/Widgets/Menus/Generic/WBP_UI_ActionButton", "WBP_UI_ActionButton")
MENUBUTTON = ncls("/Script/Starbreeze.SBZMenuButton")

DEFAULT_OBJ = {
    MATH: "/Script/Engine.Default__KismetMathLibrary", SYS: "/Script/Engine.Default__KismetSystemLibrary",
    STR: "/Script/Engine.Default__KismetStringLibrary", TEXTLIB: "/Script/Engine.Default__KismetTextLibrary",
    ARRAY: "/Script/Engine.Default__KismetArrayLibrary", GS: "/Script/Engine.Default__GameplayStatics",
    INPUT: "/Script/Engine.Default__KismetInputLibrary",
    UISTATICS: "/Script/Starbreeze.Default__SBZUIStatics",
    SETTINGS: "/PDML/Blueprints/Settings/BPFL_PDML_Settings.Default__BPFL_PDML_Settings_C",
    LOADER: "/PDML/Blueprints/Utilities/BPFL_ModLoader.Default__BPFL_ModLoader_C",
}
BP_LIBS = {SETTINGS, LOADER}  # Blueprint function libraries take a hidden __WorldContext pin


# ---------------------------------------------------------------- pin types
class T:
    def __init__(self, cat, obj=None, sub="", array=False):
        self.cat, self.obj, self.sub, self.array = cat, obj, sub, array

    def arr(self):
        return T(self.cat, self.obj, self.sub, True)

    def text(self):
        obj = f'"{self.obj}"' if self.obj else "None"
        s = f'PinType.PinCategory="{self.cat}",PinType.PinSubCategory="{self.sub}",PinType.PinSubCategoryObject={obj}'
        if self.array:
            s += ",PinType.ContainerType=Array"
        return s


EXEC, BOOL, INT, INT64 = T("exec"), T("bool"), T("int"), T("int64")
REAL, STRING, NAME, TEXT = T("real", sub="double"), T("string"), T("name"), T("text")
WILD = T("wildcard")
STRUCT = lambda p: T("struct", f"/Script/CoreUObject.ScriptStruct'{p}'")
DATETIME, CHORD, KEY = STRUCT("/Script/CoreUObject.DateTime"), STRUCT("/Script/Slate.InputChord"), STRUCT("/Script/InputCore.Key")
TIMER = STRUCT("/Script/Engine.TimerHandle")
OBJ = lambda c: T("object", c)
CLS = lambda c: T("class", c)
VIS = T("byte", "/Script/CoreUObject.Enum'/Script/UMG.ESlateVisibility'")


def guid():
    return uuid.uuid4().hex.upper()


class Pin:
    def __init__(self, node, name, ty, out=False, default=None, default_obj=None, hidden=False, friendly=None):
        self.node, self.name, self.ty, self.out = node, name, ty, out
        self.default, self.default_obj, self.hidden, self.friendly = default, default_obj, hidden, friendly
        self.id, self.links = guid(), []

    def text(self):
        s = f'PinId={self.id},PinName="{self.name}",'
        ref = getattr(self, "member_ref", None)
        if self.friendly:
            s += f'PinFriendlyName=NSLOCTEXT("K2Node", "{self.friendly}", "{self.friendly}"),'
        if self.out:
            s += 'Direction="EGPD_Output",'
        s += self.ty.text() + ","
        if ref:
            s += f'PinType.PinSubCategoryMemberReference=(MemberParent="{ref[0]}",MemberName="{ref[1]}"),'
        if self.default is not None:
            s += f'DefaultValue="{self.default}",'
        if self.default_obj:
            s += f'DefaultObject="{self.default_obj}",'
        if self.links:
            s += "LinkedTo=(" + "".join(f"{p.node.name} {p.id}," for p in self.links) + "),"
        if self.hidden:
            s += "bHidden=True,"
        return f"   CustomProperties Pin ({s})"


class Node:
    def __init__(self, g, cls, kind, props):
        g.count[kind] = g.count.get(kind, 0) + 1
        self.name = f"{kind}_{g.count[kind] + 100}"
        self.cls, self.props, self.pins, self.extra = cls, props, [], []
        self.x, self.y = g.cursor()
        g.nodes.append(self)

    def add(self, *a, **k):
        p = Pin(self, *a, **k)
        self.pins.append(p)
        return p

    def __getitem__(self, name):
        for p in self.pins:
            if p.name == name:
                return p
        raise KeyError(f"{self.name} has no pin {name}: {[p.name for p in self.pins]}")

    def text(self):
        lines = [f'Begin Object Class={self.cls} Name="{self.name}"']
        lines += [f"   {p}" for p in self.props]
        lines += [f"   NodePosX={self.x}", f"   NodePosY={self.y}", f"   NodeGuid={guid()}"]
        lines += [p.text() for p in self.pins]
        lines += self.extra
        lines.append("End Object")
        return "\n".join(lines)


class Graph:
    """Builds K2 nodes. Exec chains: g.then(node) wires the previous node's exec output to node."""

    def __init__(self, self_class):
        self.self_class, self.nodes, self.count = self_class, [], {}
        self.row, self.col, self.last = 0, 0, None

    def cursor(self):
        x, y = self.col * 340, self.row * 520
        self.col += 1
        return x, y

    def section(self):
        self.row, self.col, self.last = self.row + 1, 0, None

    @staticmethod
    def link(a, b):
        if a.out == b.out:
            raise ValueError(f"link {a.node.name}.{a.name} -> {b.node.name}.{b.name}: same direction")
        a.links.append(b)
        b.links.append(a)

    def then(self, node, from_pin=None):
        src = from_pin or (self.last["then"] if self.last else None)
        if src is not None:
            self.link(src, node["execute"])
        self.last = node
        return node

    def text(self):
        return "\n".join(n.text() for n in self.nodes) + "\n"

    # ------------------------------------------------------------ node kinds
    def event(self, parent, member):
        n = Node(self, "/Script/BlueprintGraph.K2Node_Event", "K2Node_Event",
                 [f'EventReference=(MemberParent="{parent}",MemberName="{member}")', "bOverrideFunction=True"])
        n.add("OutputDelegate", T("delegate"), out=True)
        n.add("then", EXEC, out=True)
        self.last = n
        return n

    def custom_event(self, name, params=()):
        n = Node(self, "/Script/BlueprintGraph.K2Node_CustomEvent", "K2Node_CustomEvent",
                 [f'CustomFunctionName="{name}"', "bIsEditable=True"])
        n.add("OutputDelegate", T("delegate"), out=True)
        n.add("then", EXEC, out=True)
        for pname, ty in params:
            n.add(pname, ty, out=True)
            cont = ",ContainerType=Array" if ty.array else ""
            obj = f',PinSubCategoryObject="{ty.obj}"' if ty.obj else ""
            n.extra.append(f'   CustomProperties UserDefinedPin (PinName="{pname}",PinType=(PinCategory="{ty.cat}",'
                           f'PinSubCategory="{ty.sub}"{obj}{cont}),DesiredPinDirection=EGPD_Output)')
        self.last = n
        return n

    def bound_event(self, widget_var, widget_bp_name, kind="button"):
        """Click handler for a widget variable. kind: "button" (UMG Button.OnClicked), "menu" (the game's
        SBZMenuButton.OnButtonSelected, e.g. WBP_UI_TextButton), "action" (WBP_UI_ActionButton.ButtonSelected).
        Matches what the editor's '+' creates: without bInternalEvent and the delegate pin's member reference,
        a paste silently turns it into an unbound custom event."""
        n = Node(self, "/Script/BlueprintGraph.K2Node_ComponentBoundEvent", "K2Node_ComponentBoundEvent", [])
        if kind == "menu":
            prop, owner_cls, sig_parent, sig = "OnButtonSelected", MENUBUTTON, "/Script/CoreUObject.Package'/Script/Starbreeze'", "OnMenuButtonSelected__DelegateSignature"
        elif kind == "action":
            prop, owner_cls, sig_parent, sig = "ButtonSelected", ACTIONBUTTON, ACTIONBUTTON, "ButtonSelected__DelegateSignature"
        else:
            prop, owner_cls, sig_parent, sig = "OnClicked", BUTTON, "/Script/CoreUObject.Package'/Script/UMG'", "OnButtonClickedEvent__DelegateSignature"
        fn = f"BndEvt__{widget_bp_name}_{widget_var}_{n.name}_{sig}"
        n.props = [f'DelegatePropertyName="{prop}"', f'DelegateOwnerClass="{owner_cls}"',
                   f'ComponentPropertyName="{widget_var}"',
                   f'EventReference=(MemberParent="{sig_parent}",MemberName="{sig}")',
                   "bInternalEvent=True", f'CustomFunctionName="{fn}"']
        owner = self.self_class
        n.add("OutputDelegate", T("delegate", sub=""), out=True).member_ref = (owner, fn)
        n.add("then", EXEC, out=True)
        if kind == "menu":
            n.add("Button", OBJ(MENUBUTTON), out=True)
        self.last = n
        return n

    def call(self, parent, member, ins=(), outs=(), pure=False, target=None, chain=True, defaults=None):
        """parent None = function on self. target: class of a visible self pin (member function on another object)."""
        if parent is None:
            ref = f'FunctionReference=(MemberName="{member}",bSelfContext=True)'
        else:
            ref = f'FunctionReference=(MemberParent="{parent}",MemberName="{member}")'
        n = Node(self, "/Script/BlueprintGraph.K2Node_CallFunction", "K2Node_CallFunction", [ref])
        if not pure:
            n.add("execute", EXEC)
            n.add("then", EXEC, out=True)
        if target:
            n.add("self", OBJ(target), friendly="Target")
        elif parent in DEFAULT_OBJ:
            n.add("self", OBJ(parent), default_obj=DEFAULT_OBJ[parent], hidden=True, friendly="Target")
        defaults = defaults or {}
        for pname, ty in ins:
            n.add(pname, ty, default=defaults.get(pname))
        if parent in BP_LIBS:
            n.add("__WorldContext", OBJ(ncls("/Script/CoreUObject.Object")), hidden=True)
        for pname, ty in outs:
            n.add(pname, ty, out=True)
        if not pure and chain:
            self.then(n)
        return n

    def array_fn(self, member, elem, ins=(), outs=(), pure=False):
        n = Node(self, "/Script/BlueprintGraph.K2Node_CallArrayFunction", "K2Node_CallArrayFunction",
                 [f'FunctionReference=(MemberParent="{ARRAY}",MemberName="{member}")'])
        if not pure:
            n.add("execute", EXEC)
            n.add("then", EXEC, out=True)
        n.add("self", OBJ(ARRAY), default_obj=DEFAULT_OBJ[ARRAY], hidden=True, friendly="Target")
        n.add("TargetArray", elem.arr())
        for pname, ty in ins:
            n.add(pname, ty)
        for pname, ty in outs:
            n.add(pname, ty, out=True)
        if not pure:
            self.then(n)
        return n

    def get(self, var, ty):
        n = Node(self, "/Script/BlueprintGraph.K2Node_VariableGet", "K2Node_VariableGet",
                 [f'VariableReference=(MemberName="{var}",bSelfContext=True)'])
        n.add(var, ty, out=True)
        return n[var]

    def member(self, owner_cls, owner_pin, var, ty):
        n = Node(self, "/Script/BlueprintGraph.K2Node_VariableGet", "K2Node_VariableGet",
                 [f'VariableReference=(MemberParent="{owner_cls}",MemberName="{var}")'])
        n.add(var, ty, out=True)
        self.link(owner_pin, n.add("self", OBJ(owner_cls), friendly="Target"))
        return n[var]

    def set(self, var, ty, value=None, default=None):
        n = Node(self, "/Script/BlueprintGraph.K2Node_VariableSet", "K2Node_VariableSet",
                 [f'VariableReference=(MemberName="{var}",bSelfContext=True)'])
        n.add("execute", EXEC)
        n.add("then", EXEC, out=True)
        p = n.add(var, ty, default=default)
        n.add("Output_Get", ty, out=True)
        if value is not None:
            self.link(value, p)
        return self.then(n)

    def set_member(self, owner_cls, owner_pin, var, ty, value):
        n = Node(self, "/Script/BlueprintGraph.K2Node_VariableSet", "K2Node_VariableSet",
                 [f'VariableReference=(MemberParent="{owner_cls}",MemberName="{var}")'])
        n.add("execute", EXEC)
        n.add("then", EXEC, out=True)
        p = n.add(var, ty)
        if value is not None:
            self.link(value, p)
        n.add("Output_Get", ty, out=True)
        self.link(owner_pin, n.add("self", OBJ(owner_cls), friendly="Target"))
        return self.then(n)

    def branch(self, cond):
        n = Node(self, "/Script/BlueprintGraph.K2Node_IfThenElse", "K2Node_IfThenElse", [])
        n.add("execute", EXEC)
        self.link(cond, n.add("Condition", BOOL, default="true"))
        n.add("then", EXEC, out=True)
        n.add("else", EXEC, out=True)
        self.then(n)
        return n

    def sequence(self, count=2):
        n = Node(self, "/Script/BlueprintGraph.K2Node_ExecutionSequence", "K2Node_ExecutionSequence", [])
        n.add("execute", EXEC)
        for i in range(count):
            n.add(f"then_{i}", EXEC, out=True)
        self.then(n)
        return n

    def cast(self, obj_pin, cls, short):
        n = Node(self, "/Script/BlueprintGraph.K2Node_DynamicCast", "K2Node_DynamicCast", [f'TargetType="{cls}"'])
        n.add("execute", EXEC)
        n.add("then", EXEC, out=True)
        n.add("CastFailed", EXEC, out=True)
        self.link(obj_pin, n.add("Object", OBJ(ncls("/Script/CoreUObject.Object"))))
        n.add(f"As{short}", OBJ(cls), out=True)
        n.add("bSuccess", BOOL, out=True, hidden=True)
        self.then(n)
        return n

    def index(self, array_pin, elem, idx_pin):
        n = Node(self, "/Script/BlueprintGraph.K2Node_GetArrayItem", "K2Node_GetArrayItem", [])
        self.link(array_pin, n.add("Array", elem.arr()))
        self.link(idx_pin, n.add("Dimension 1", INT))
        n.add("Output", elem, out=True)
        return n["Output"]

    def make_array(self, elem, item_pins=(), item_defaults=()):
        n = Node(self, "/Script/BlueprintGraph.K2Node_MakeArray", "K2Node_MakeArray", [])
        n.add("Array", elem.arr(), out=True)
        items = list(item_pins) or [None] * len(item_defaults)
        for i, src in enumerate(items):
            p = n.add(f"[{i}]", elem, default=item_defaults[i] if item_defaults else None)
            if src is not None:
                self.link(src, p)
        return n["Array"]

    def for_loop(self, first_pin, last_pin):
        n = Node(self, "/Script/BlueprintGraph.K2Node_MacroInstance", "K2Node_MacroInstance",
                 ["MacroGraphReference=(MacroGraph=\"/Script/Engine.EdGraph'/Engine/EditorBlueprintResources/StandardMacros.StandardMacros:ForLoop'\","
                  "GraphBlueprint=\"/Script/Engine.Blueprint'/Engine/EditorBlueprintResources/StandardMacros.StandardMacros'\","
                  "GraphGuid=55C904AF4B45FE1761FB55A8DB9FB801)"])
        n.add("execute", EXEC)
        for pname, src in (("FirstIndex", first_pin), ("LastIndex", last_pin)):
            p = n.add(pname, INT)
            if isinstance(src, Pin):
                self.link(src, p)
            else:
                p.default = str(src)
        n.add("LoopBody", EXEC, out=True)
        n.add("Index", INT, out=True)
        n.add("Completed", EXEC, out=True)
        self.then(n)
        return n

    def create_widget(self, cls, default_path, exposed=()):
        n = Node(self, "/Script/UMGEditor.K2Node_CreateWidget", "K2Node_CreateWidget", [])
        n.add("execute", EXEC)
        n.add("then", EXEC, out=True)
        n.add("Class", CLS(USERWIDGET), default_obj=default_path)
        n.add("ReturnValue", OBJ(cls), out=True)
        n.add("OwningPlayer", OBJ(PC))
        for pname, ty, src in exposed:
            self.link(src, n.add(pname, ty))
        self.then(n)
        return n

    def push_screen(self, screen_class_path):
        """The game's own 'push a screen onto the menu stack' (as WBP_MenuRoot does). Returns the node:
        exec outs then / PrePush / PostPush, data out MenuWidget."""
        n = Node(self, "/Script/BlueprintGraph.K2Node_AsyncAction", "K2Node_AsyncAction",
                 [f'ProxyFactoryFunctionName="SBZAsyncAction_PushDynamicScreen"', f'ProxyFactoryClass="{PUSHSCREEN}"',
                  f'ProxyClass="{PUSHSCREEN}"', 'ProxyActivateFunctionName="Activate"'])
        n.add("execute", EXEC)
        n.add("then", EXEC, out=True)
        n.add("PrePush", EXEC, out=True)
        n.add("PostPush", EXEC, out=True)
        n.add("MenuWidget", OBJ(STACKSCREEN), out=True)
        n.add("WorldContextObject", OBJ(ncls("/Script/CoreUObject.Object")), hidden=True)
        n.add("MenuScreenClass", CLS(STACKSCREEN), default_obj=screen_class_path)
        self.then(n)
        return n

    # ------------------------------------------------------------ helpers for pure math
    def m(self, fn, a, b, out=BOOL, ty=INT, parent=MATH, names=("A", "B")):
        n = self.call(parent, fn, ins=[(names[0], ty), (names[1], ty)], outs=[("ReturnValue", out)], pure=True)
        if isinstance(a, Pin):
            self.link(a, n[names[0]])
        else:
            n[names[0]].default = str(a)
        if isinstance(b, Pin):
            self.link(b, n[names[1]])
        else:
            n[names[1]].default = str(b)
        return n["ReturnValue"]

    def not_(self, a):
        n = self.call(MATH, "Not_PreBool", ins=[("A", BOOL)], outs=[("ReturnValue", BOOL)], pure=True)
        self.link(a, n["A"])
        return n["ReturnValue"]

    def to_text(self, s):
        n = self.call(TEXTLIB, "Conv_StringToText", ins=[("InString", STRING)], outs=[("ReturnValue", TEXT)], pure=True)
        if isinstance(s, Pin):
            self.link(s, n["InString"])
        else:
            n["InString"].default = s
        return n["ReturnValue"]

    def concat(self, a, b):
        return self.m("Concat_StrStr", a, b, out=STRING, ty=STRING, parent=STR)

    def is_valid(self, obj_pin):
        n = self.call(SYS, "IsValid", ins=[("Object", OBJ(ncls("/Script/CoreUObject.Object")))],
                      outs=[("ReturnValue", BOOL)], pure=True)
        self.link(obj_pin, n["Object"])
        return n["ReturnValue"]

    def set_timer(self, fn, seconds, looping):
        return self.call(SYS, "K2_SetTimer",
                         ins=[("Object", OBJ(ncls("/Script/CoreUObject.Object"))), ("FunctionName", STRING),
                              ("Time", REAL), ("bLooping", BOOL), ("bMaxOncePerFrame", BOOL),
                              ("InitialStartDelay", REAL), ("InitialStartDelayVariance", REAL)],
                         outs=[("ReturnValue", TIMER)],
                         defaults={"FunctionName": fn, "Time": str(seconds), "bLooping": "true" if looping else "false",
                                   "bMaxOncePerFrame": "false", "InitialStartDelay": "0.0",
                                   "InitialStartDelayVariance": "0.0"})

    def set_text(self, textblock_pin, text_pin):
        n = self.call(TEXTBLOCK, "SetText", ins=[("InText", TEXT)], target=TEXTBLOCK)
        self.link(textblock_pin, n["self"])
        self.link(text_pin, n["InText"])
        return n

    def set_vis(self, widget_pin, vis):
        n = self.call(WIDGET, "SetVisibility", ins=[("InVisibility", VIS)], target=WIDGET, defaults={"InVisibility": vis})
        self.link(widget_pin, n["self"])
        return n


# ================================================================ graphs
def chord_key(g, chord_pin):
    """Breaks an InputChord; returns (Key pin, Key-is-valid pin)."""
    brk = Node(g, "/Script/BlueprintGraph.K2Node_BreakStruct", "K2Node_BreakStruct",
               ["StructType=\"/Script/CoreUObject.ScriptStruct'/Script/Slate.InputChord'\""])
    g.link(chord_pin, brk.add("InputChord", CHORD))
    brk.add("Key", KEY, out=True)
    for f in ("bShift", "bCtrl", "bAlt", "bCmd"):
        brk.add(f, BOOL, out=True)
    v = g.call(INPUT, "Key_IsValid", ins=[("Key", KEY)], outs=[("ReturnValue", BOOL)], pure=True)
    g.link(brk["Key"], v["Key"])
    return brk["Key"], v["ReturnValue"]


def actor_graph():
    g = Graph(ACTOR)
    st = lambda: g.get("State", OBJ(STATE))
    sm = lambda var, ty: g.member(STATE, st(), var, ty)

    # BeginPlay: settings category, first request id from the clock, timers, first ping.
    g.event(ncls("/Script/Engine.Actor"), "ReceiveBeginPlay")
    cat = g.call(SETTINGS, "GetCategoryNameFromModName", ins=[("ModName", NAME)], outs=[("CategoryName", NAME)],
                 defaults={"ModName": "ModUpdater"})
    conv = g.call(STR, "Conv_NameToString", ins=[("InName", NAME)], outs=[("ReturnValue", STRING)], pure=True)
    g.link(cat["CategoryName"], conv["InName"])
    g.set("CategoryName", STRING, conv["ReturnValue"])
    now = g.call(MATH, "Now", outs=[("ReturnValue", DATETIME)], pure=True)
    unix = g.call(MATH, "ToUnixTimestamp", ins=[("Time", DATETIME)], outs=[("ReturnValue", INT64)], pure=True)
    g.link(now["ReturnValue"], unix["Time"])
    toint = g.call(MATH, "Conv_Int64ToInt", ins=[("InInt", INT64)], outs=[("ReturnValue", INT)], pure=True)
    g.link(unix["ReturnValue"], toint["InInt"])
    g.set("NextRequestId", INT, toint["ReturnValue"])
    g.set_timer("Poll", 1.0, True)
    g.set_timer("KeyCheck", 0.05, True)
    g.call(None, "Ping")

    # Ping: ask the agent to confirm it runs (it echoes the id as LastRequestId).
    g.section()
    g.custom_event("Ping")
    g.set("PingId", INT, g.get("NextRequestId", INT))
    sr = g.call(None, "SendRequest", ins=[("Action", INT), ("Folders", STRING.arr())], defaults={"Action": "4"})

    # SendRequest(Action, Folders): write ModUpdater_Request.sav with a fresh RequestId.
    g.section()
    ev = g.custom_event("SendRequest", [("Action", INT), ("Folders", STRING.arr())])
    mk = g.call(GS, "CreateSaveGameObject", ins=[("SaveGameClass", CLS(ncls("/Script/Engine.SaveGame")))],
                outs=[("ReturnValue", OBJ(ncls("/Script/Engine.SaveGame")))])
    mk["SaveGameClass"].default_obj = "/ModUpdater/SaveGame_ModUpdater_Request.SaveGame_ModUpdater_Request_C"
    c = g.cast(mk["ReturnValue"], REQUEST, "Save Game Mod Updater Request")
    req = c["AsSave Game Mod Updater Request"]
    g.set_member(REQUEST, req, "RequestId", INT, g.get("NextRequestId", INT))
    g.set_member(REQUEST, req, "Action", INT, ev["Action"])
    g.set_member(REQUEST, req, "ModFolders", STRING.arr(), ev["Folders"])
    save = g.call(GS, "SaveGameToSlot", ins=[("SaveGameObject", OBJ(ncls("/Script/Engine.SaveGame"))), ("SlotName", STRING),
                                             ("UserIndex", INT)], outs=[("ReturnValue", BOOL)],
                  defaults={"SlotName": "ModUpdater_Request", "UserIndex": "0"})
    g.link(req, save["SaveGameObject"])
    g.set("NextRequestId", INT, g.m("Add_IntInt", g.get("NextRequestId", INT), 1, out=INT))

    # Poll (every 1 s): reload state; toast once when updates exist; detect a missing agent.
    g.section()
    g.custom_event("Poll")
    g.set("Elapsed", INT, g.m("Add_IntInt", g.get("Elapsed", INT), 1, out=INT))
    seq = g.sequence(2)
    exists = g.call(GS, "DoesSaveGameExist", ins=[("SlotName", STRING), ("UserIndex", INT)], outs=[("ReturnValue", BOOL)],
                    defaults={"SlotName": "ModUpdater_State", "UserIndex": "0"}, chain=False)
    g.link(seq["then_0"], exists["execute"])
    g.last = exists
    g.branch(exists["ReturnValue"])
    b_exists = g.last
    load = g.call(GS, "LoadGameFromSlot", ins=[("SlotName", STRING), ("UserIndex", INT)],
                  outs=[("ReturnValue", OBJ(ncls("/Script/Engine.SaveGame")))],
                  defaults={"SlotName": "ModUpdater_State", "UserIndex": "0"}, chain=False)
    g.link(b_exists["then"], load["execute"])
    g.last = load
    cs = g.cast(load["ReturnValue"], STATE, "Save Game Mod Updater State")
    g.set("State", OBJ(STATE), cs["AsSave Game Mod Updater State"])
    acked = g.m("GreaterEqual_IntInt", sm("LastRequestId", INT), g.get("PingId", INT))
    g.set("Acked", BOOL, g.m("BooleanOR", g.get("Acked", BOOL), acked, ty=BOOL))

    g.section()
    g.last = None
    b_ack = g.branch(g.get("Acked", BOOL))
    g.link(seq["then_1"], b_ack["execute"])
    # acked: toast once
    tog = g.call(SETTINGS, "GetToggleSettingValue", ins=[("ConfigName", STRING), ("UniqueName", NAME)],
                 outs=[("Value", BOOL), ("Successful", BOOL)], defaults={"UniqueName": "ShowNotification"}, chain=False)
    g.link(g.get("CategoryName", STRING), tog["ConfigName"])
    g.link(b_ack["then"], tog["execute"])
    g.last = tog
    show = g.m("BooleanOR", tog["Value"], g.not_(tog["Successful"]), ty=BOOL)  # default on if not set yet
    cond = g.m("BooleanAND", g.not_(g.get("ToastDone", BOOL)), sm("CheckComplete", BOOL), ty=BOOL)
    cond = g.m("BooleanAND", cond, g.m("Greater_IntInt", sm("UpdateCount", INT), 0), ty=BOOL)
    cond = g.m("BooleanAND", cond, show, ty=BOOL)
    cond = g.m("BooleanAND", cond, g.not_(g.is_valid(g.get("Screen", OBJ(SCREEN)))), ty=BOOL)
    g.branch(cond)
    g.set("ToastDone", BOOL, default="true")
    key = g.call(SETTINGS, "GetKeybindSettingValue", ins=[("ConfigName", STRING), ("UniqueName", NAME)],
                 outs=[("PrimaryKeybind", CHORD), ("SecondaryKeybind", CHORD), ("PrimarySuccessful", BOOL),
                       ("SecondarySuccessful", BOOL)], defaults={"UniqueName": "OpenModUpdates"})
    g.link(g.get("CategoryName", STRING), key["ConfigName"])
    kkey, kvalid = chord_key(g, key["PrimaryKeybind"])
    kname = g.call(INPUT, "Key_GetDisplayName", ins=[("Key", KEY), ("bLongDisplayName", BOOL)],
                   outs=[("ReturnValue", TEXT)], pure=True, defaults={"bLongDisplayName": "true"})
    g.link(kkey, kname["Key"])
    kstr = g.call(TEXTLIB, "Conv_TextToString", ins=[("InText", TEXT)], outs=[("ReturnValue", STRING)], pure=True)
    g.link(kname["ReturnValue"], kstr["InText"])
    # PDML returns no key until the player changes the binding; the default is F7.
    ksel = g.call(MATH, "SelectString", ins=[("A", STRING), ("B", STRING), ("bPickA", BOOL)],
                  outs=[("ReturnValue", STRING)], pure=True, defaults={"B": "F7"})
    g.link(kstr["ReturnValue"], ksel["A"])
    g.link(kvalid, ksel["bPickA"])
    msg = g.concat(g.concat(sm("Summary", STRING), " - press "), ksel["ReturnValue"])
    st_ = g.call(None, "ShowToast", ins=[("Message", STRING)])
    g.link(g.concat(msg, " to view"), st_["Message"])
    # not acked: ping again every 3 s; after 15 s say the agent is missing (once)
    g.last = None
    every3 = g.m("EqualEqual_IntInt", g.m("Percent_IntInt", g.get("Elapsed", INT), 3, out=INT), 0)
    b3 = g.branch(every3)
    g.link(b_ack["else"], b3["execute"])
    g.call(None, "Ping", chain=False)
    g.link(b3["then"], g.nodes[-1]["execute"])
    ping_node = g.nodes[-1]
    g.last = None
    late = g.m("BooleanAND", g.m("GreaterEqual_IntInt", g.get("Elapsed", INT), 15), g.not_(g.get("Missing", BOOL)), ty=BOOL)
    b15 = g.branch(late)
    g.link(b3["else"], b15["execute"])
    g.link(ping_node["then"], b15["execute"])
    g.set("Missing", BOOL, default="true")
    g.call(None, "ShowToast", ins=[("Message", STRING)],
           defaults={"Message": "Mod Updater: the updater component is not installed. Reinstall Mod Updater to get update checks."})

    # ShowToast(Message): replace any toast, auto-hide after 8 s.
    g.section()
    ev = g.custom_event("ShowToast", [("Message", STRING)])
    g.call(None, "HideToast")
    cw = g.create_widget(TOAST, "/ModUpdater/WBP_UpdateToast.WBP_UpdateToast_C", [("Message", STRING, ev["Message"])])
    g.set("Toast", OBJ(TOAST), cw["ReturnValue"])
    av = g.call(USERWIDGET, "AddToViewport", ins=[("ZOrder", INT)], target=USERWIDGET, defaults={"ZOrder": "50"})
    g.link(cw["ReturnValue"], av["self"])
    g.set_timer("HideToast", 8.0, False)

    g.section()
    g.custom_event("HideToast")
    b = g.branch(g.is_valid(g.get("Toast", OBJ(TOAST))))
    rm = g.call(WIDGET, "RemoveFromParent", target=WIDGET)
    g.link(g.get("Toast", OBJ(TOAST)), rm["self"])

    # KeyCheck (every 0.05 s): open/close on the key's press edge.
    g.section()
    g.custom_event("KeyCheck")
    key = g.call(SETTINGS, "GetKeybindSettingValue", ins=[("ConfigName", STRING), ("UniqueName", NAME)],
                 outs=[("PrimaryKeybind", CHORD), ("SecondaryKeybind", CHORD), ("PrimarySuccessful", BOOL),
                       ("SecondarySuccessful", BOOL)], defaults={"UniqueName": "OpenModUpdates"})
    g.link(g.get("CategoryName", STRING), key["ConfigName"])
    pcn = g.call(GS, "GetPlayerController", ins=[("PlayerIndex", INT)], outs=[("ReturnValue", OBJ(PC))], pure=True,
                 defaults={"PlayerIndex": "0"})
    pcn.add("WorldContextObject", OBJ(ncls("/Script/CoreUObject.Object")), hidden=True)
    down = g.call(SETTINGS, "IsChordDown", ins=[("Target", OBJ(PC)), ("Chord", CHORD)], outs=[("bIsDown", BOOL)])
    g.link(pcn["ReturnValue"], down["Target"])
    g.link(key["PrimaryKeybind"], down["Chord"])
    # Unset binding (PDML gives no key until the player changes it): fall back to F7.
    _, kvalid = chord_key(g, key["PrimaryKeybind"])
    f7 = g.call(PC, "IsInputKeyDown", ins=[("Key", KEY)], outs=[("ReturnValue", BOOL)], pure=True, target=PC,
                defaults={"Key": "F7"})
    g.link(pcn["ReturnValue"], f7["self"])
    is_down = g.m("BooleanOR", g.m("BooleanAND", kvalid, down["bIsDown"], ty=BOOL),
                  g.m("BooleanAND", g.not_(kvalid), f7["ReturnValue"], ty=BOOL), ty=BOOL)
    seq = g.sequence(2)
    g.last = None
    pressed = g.m("BooleanAND", is_down, g.not_(g.get("KeyWasDown", BOOL)), ty=BOOL)
    bp = g.branch(pressed)
    g.link(seq["then_0"], bp["execute"])
    g.call(None, "ToggleScreen")
    g.last = None
    sk = g.set("KeyWasDown", BOOL, is_down)
    g.link(seq["then_1"], sk["execute"])

    g.section()
    g.custom_event("ToggleScreen")
    b = g.branch(g.is_valid(g.get("Screen", OBJ(SCREEN))))
    g.call(None, "CloseScreen")
    g.last = None
    op = g.call(None, "OpenScreen", chain=False)
    g.link(b["else"], op["execute"])

    g.section()
    g.custom_event("OpenScreen")
    # A real game menu screen: only the main menu has the menu stack it goes on.
    gm = g.call(GS, "GetGameMode", outs=[("ReturnValue", OBJ(GAMEMODE))], pure=True)
    gm.add("WorldContextObject", OBJ(ncls("/Script/CoreUObject.Object")), hidden=True)
    cast = g.cast(gm["ReturnValue"], MAINMENU_MODE, "SBZGameModeMainMenu")
    push = g.push_screen("/ModUpdater/WBP_ModUpdates.WBP_ModUpdates_C")
    g.call(None, "HideToast")
    g.last = None
    sc = g.cast(push["MenuWidget"], SCREEN, "WBP_ModUpdates")
    g.link(push["PrePush"], sc["execute"])
    self_ = Node(g, "/Script/BlueprintGraph.K2Node_Self", "K2Node_Self", [])
    self_.add("self", OBJ(ACTOR), out=True)
    g.set_member(SCREEN, sc["AsWBP_ModUpdates"], "Owner", OBJ(ACTOR), self_["self"])
    g.set("Screen", OBJ(SCREEN), sc["AsWBP_ModUpdates"])

    g.section()
    g.custom_event("CloseScreen")
    b = g.branch(g.is_valid(g.get("Screen", OBJ(SCREEN))))
    rc = g.call(SCREEN, "RequestClose", target=SCREEN)
    g.link(g.get("Screen", OBJ(SCREEN)), rc["self"])

    g.section()
    g.custom_event("UpdateAll")
    sr = g.call(None, "SendRequest", ins=[("Action", INT), ("Folders", STRING.arr())], defaults={"Action": "1"})
    g.link(g.make_array(STRING, item_defaults=["*"]), sr["Folders"])
    return g


def screen_graph():
    g = Graph(SCREEN)
    owner = lambda: g.get("Owner", OBJ(ACTOR))
    g.event(USERWIDGET, "Construct")
    g.set_timer("Refresh", 0.5, True)
    g.call(None, "Refresh")

    g.section()
    g.custom_event("Refresh")
    state = lambda: g.member(ACTOR, owner(), "State", OBJ(STATE))
    sm = lambda var, ty: g.member(STATE, state(), var, ty)
    g.branch(g.m("BooleanAND", g.is_valid(owner()), g.is_valid(state()), ty=BOOL))
    g.set_text(g.get("SummaryText", OBJ(TEXTBLOCK)), g.to_text(sm("Summary", STRING)))
    g.set_text(g.get("BannerText", OBJ(TEXTBLOCK)), g.to_text(sm("Banner", STRING)))
    n_rows = g.array_fn("Array_Length", OBJ(ROW), outs=[("ReturnValue", INT)], pure=True)
    g.link(g.get("Rows", OBJ(ROW).arr()), n_rows["TargetArray"])
    n_mods = g.array_fn("Array_Length", STRING, outs=[("ReturnValue", INT)], pure=True)
    g.link(sm("ModFolder", STRING.arr()), n_mods["TargetArray"])
    g.branch(g.m("BooleanAND", g.m("EqualEqual_IntInt", n_rows["ReturnValue"], 0), g.m("Greater_IntInt", n_mods["ReturnValue"], 0), ty=BOOL))
    loop = g.for_loop(0, g.m("Subtract_IntInt", n_mods["ReturnValue"], 1, out=INT))
    g.last = None
    cw = g.create_widget(ROW, "/ModUpdater/WBP_ModUpdateRow.WBP_ModUpdateRow_C",
                         [("Index", INT, loop["Index"]), ("Owner", OBJ(ACTOR), owner())])
    g.link(loop["LoopBody"], cw["execute"])
    add = g.array_fn("Array_Add", OBJ(ROW), ins=[("NewItem", OBJ(ROW))], outs=[("ReturnValue", INT)])
    g.link(g.get("Rows", OBJ(ROW).arr()), add["TargetArray"])
    g.link(cw["ReturnValue"], add["NewItem"])
    ac = g.call(PANEL, "AddChild", ins=[("Content", OBJ(WIDGET))], outs=[("ReturnValue", OBJ(ncls("/Script/UMG.PanelSlot")))], target=PANEL)
    g.link(g.get("RowsBox", OBJ(ncls("/Script/UMG.VerticalBox"))), ac["self"])
    g.link(cw["ReturnValue"], ac["Content"])

    g.section()
    g.bound_event("UpdateAllButton", "WBP_ModUpdates", "menu")
    c = g.call(ACTOR, "UpdateAll", target=ACTOR)
    g.link(owner(), c["self"])
    n_rows2 = g.array_fn("Array_Length", OBJ(ROW), outs=[("ReturnValue", INT)], pure=True)
    g.link(g.get("Rows", OBJ(ROW).arr()), n_rows2["TargetArray"])
    loop2 = g.for_loop(0, g.m("Subtract_IntInt", n_rows2["ReturnValue"], 1, out=INT))
    g.last = None
    row = g.index(g.get("Rows", OBJ(ROW).arr()), OBJ(ROW), loop2["Index"])
    sp = g.set_member(ROW, row, "Pending", BOOL, None)
    sp["Pending"].default = "true"
    g.link(loop2["LoopBody"], sp["execute"])
    rr = g.call(ROW, "Refresh", target=ROW)
    g.link(row, rr["self"])
    g.section()
    g.bound_event("BackButton", "WBP_ModUpdates", "action")
    g.call(None, "RequestClose")

    # RequestClose: leave the screen the game's way (pops our screen off the menu stack) if it is the top screen.
    g.section()
    g.custom_event("RequestClose")
    g.branch(g.get("bHasStackFocus", BOOL))
    ui = g.call(UISTATICS, "GetUIManager", outs=[("ReturnValue", OBJ(UIMANAGER))], pure=True)
    ui.add("WorldContextObject", OBJ(ncls("/Script/CoreUObject.Object")), hidden=True)
    pop = g.call(UIMANAGER, "PopStack", outs=[("ReturnValue", NAME)], target=UIMANAGER)
    g.link(ui["ReturnValue"], pop["self"])

    # Removed from the stack (Esc / Back / PopStack): the updater no longer has a screen open.
    g.section()
    g.event(STACKWIDGET, "OnRemovedFromStack")
    # The game does not hide a popped dynamic screen, and may push the same instance again later: hide it (never
    # RemoveFromParent - a removed screen cannot get UI_Cancel any more and the menu gets stuck).
    hide = g.call(WIDGET, "SetVisibility", ins=[("InVisibility", VIS)], defaults={"InVisibility": "Collapsed"})
    b = g.branch(g.is_valid(owner()))
    g.set_member(ACTOR, owner(), "Screen", OBJ(SCREEN), None)

    g.section()
    g.event(STACKWIDGET, "OnAddedToStack")
    g.call(WIDGET, "SetVisibility", ins=[("InVisibility", VIS)], defaults={"InVisibility": "SelfHitTestInvisible"})
    return g


def row_graph():
    g = Graph(ROW)
    owner = lambda: g.get("Owner", OBJ(ACTOR))
    idx = lambda: g.get("Index", INT)
    g.event(USERWIDGET, "Construct")
    g.set_timer("Refresh", 0.5, True)
    g.call(None, "Refresh")

    g.section()
    g.custom_event("Refresh")
    state = lambda: g.member(ACTOR, owner(), "State", OBJ(STATE))
    item = lambda var, elem=STRING: g.index(g.member(STATE, state(), var, elem.arr()), elem, idx())
    g.branch(g.m("BooleanAND", g.is_valid(owner()), g.is_valid(state()), ty=BOOL))
    g.set("Status", INT, item("Status", INT))
    # Pending: clicked Update but the agent has not picked it up yet. Clears once the status moves on.
    g.set("Pending", BOOL, g.m("BooleanAND", g.get("Pending", BOOL), g.m("EqualEqual_IntInt", g.get("Status", INT), 1), ty=BOOL))
    g.set_text(g.get("NameText", OBJ(TEXTBLOCK)), g.to_text(g.concat("://", item("DisplayName"))))
    line = g.call(MATH, "SelectString", ins=[("A", STRING), ("B", STRING), ("bPickA", BOOL)], outs=[("ReturnValue", STRING)],
                  pure=True, defaults={"A": "Starting update..."})
    g.link(item("StatusText"), line["B"])
    g.link(g.get("Pending", BOOL), line["bPickA"])
    g.set_text(g.get("StatusLine", OBJ(TEXTBLOCK)), g.to_text(line["ReturnValue"]))
    g.set_text(g.get("NoteText", OBJ(TEXTBLOCK)), g.to_text(item("UpdateNote")))
    g.set("Folder", STRING, item("ModFolder"))
    g.set("Url", STRING, item("ModPageUrl"))
    ignored = lambda: g.m("EqualEqual_IntInt", g.get("Status", INT), 6)
    # Status 7: turned off after a crash. The second button then reads TURN ON (action 5) and UPDATE is hidden.
    turned_off = lambda: g.m("EqualEqual_IntInt", g.get("Status", INT), 7)
    sel = g.call(MATH, "SelectString", ins=[("A", STRING), ("B", STRING), ("bPickA", BOOL)], outs=[("ReturnValue", STRING)],
                 pure=True, defaults={"A": "UNIGNORE", "B": "IGNORE"})
    g.link(ignored(), sel["bPickA"])
    sel2 = g.call(MATH, "SelectString", ins=[("A", STRING), ("B", STRING), ("bPickA", BOOL)], outs=[("ReturnValue", STRING)],
                  pure=True, defaults={"A": "TURN ON"})
    g.link(sel["ReturnValue"], sel2["B"])
    g.link(turned_off(), sel2["bPickA"])
    sbt = g.call(TEXTBUTTON, "SetButtonText", ins=[("InButtonText", TEXT)], target=TEXTBUTTON)
    g.link(g.get("IgnoreButton", OBJ(TEXTBUTTON)), sbt["self"])
    g.link(g.to_text(sel2["ReturnValue"]), sbt["InButtonText"])
    can_update = g.m("BooleanAND", g.m("EqualEqual_IntInt", g.get("Status", INT), 1), g.not_(g.get("Pending", BOOL)), ty=BOOL)
    actionable = g.m("BooleanOR", g.m("BooleanOR", can_update, ignored(), ty=BOOL), turned_off(), ty=BOOL)
    b = g.branch(actionable)
    bt = g.branch(turned_off())
    hu = g.set_vis(g.get("UpdateButton", OBJ(TEXTBUTTON)), "Collapsed")
    g.last = None
    vu = g.set_vis(g.get("UpdateButton", OBJ(TEXTBUTTON)), "Visible")
    g.link(bt["else"], vu["execute"])
    v_ig = g.set_vis(g.get("IgnoreButton", OBJ(TEXTBUTTON)), "Visible")
    g.link(hu["then"], v_ig["execute"])
    g.last = None
    h1 = g.set_vis(g.get("UpdateButton", OBJ(TEXTBUTTON)), "Collapsed")
    g.link(b["else"], h1["execute"])
    h2 = g.set_vis(g.get("IgnoreButton", OBJ(TEXTBUTTON)), "Collapsed")
    g.last = None
    has_url = g.m("NotEqual_StrStr", g.get("Url", STRING), "", ty=STRING, parent=STR)
    b2 = g.branch(has_url)
    g.link(v_ig["then"], b2["execute"])
    g.link(h2["then"], b2["execute"])
    g.set_vis(g.get("PageButton", OBJ(TEXTBUTTON)), "Visible")
    g.last = None
    h3 = g.set_vis(g.get("PageButton", OBJ(TEXTBUTTON)), "Collapsed")
    g.link(b2["else"], h3["execute"])

    def send(action_pin_or_value):
        c = g.call(ACTOR, "SendRequest", ins=[("Action", INT), ("Folders", STRING.arr())], target=ACTOR)
        g.link(owner(), c["self"])
        if isinstance(action_pin_or_value, Pin):
            g.link(action_pin_or_value, c["Action"])
        else:
            c["Action"].default = str(action_pin_or_value)
        g.link(g.make_array(STRING, [g.get("Folder", STRING)]), c["Folders"])

    g.section()
    g.bound_event("UpdateButton", "WBP_ModUpdateRow", "menu")
    g.set("Pending", BOOL, default="true")
    send(1)
    g.call(None, "Refresh")  # show "Starting update..." right away
    g.section()
    g.bound_event("IgnoreButton", "WBP_ModUpdateRow", "menu")
    si = g.call(MATH, "SelectInt", ins=[("A", INT), ("B", INT), ("bPickA", BOOL)], outs=[("ReturnValue", INT)], pure=True,
                defaults={"A": "3", "B": "2"})
    g.link(ignored(), si["bPickA"])
    si2 = g.call(MATH, "SelectInt", ins=[("A", INT), ("B", INT), ("bPickA", BOOL)], outs=[("ReturnValue", INT)], pure=True,
                 defaults={"A": "5"})
    g.link(si["ReturnValue"], si2["B"])
    g.link(turned_off(), si2["bPickA"])
    send(si2["ReturnValue"])
    g.section()
    g.bound_event("PageButton", "WBP_ModUpdateRow", "menu")
    lu = g.call(SYS, "LaunchURL", ins=[("URL", STRING)])
    g.link(g.get("Url", STRING), lu["URL"])
    return g


def toast_graph():
    g = Graph(TOAST)
    g.event(USERWIDGET, "Construct")
    g.set_text(g.get("MessageText", OBJ(TEXTBLOCK)), g.to_text(g.get("Message", STRING)))
    return g


# ================================================================ widget layouts
# Look and parts follow PDML's Mod Manager, which is built from the game's own UI: SBZUITextBlock with the game's
# text styles (DIN Pro), WBP_ScreenTitle, WBP_UI_TextButton, WBP_UI_ActionButton ("Esc BACK").
STYLES = "/Game/DLCs/00080-DLC0004/UI/Core/Styles"
def text_style(name):
    return f"/Script/Starbreeze.SBZTextStyle'{STYLES}/Fonts/Base/{name}.{name}'"
def color_style(name):
    return f"/Script/Starbreeze.SBZColorStyle'{STYLES}/Colors/Solids/{name}.{name}'"

SBZTEXT = "/Script/Starbreeze.SBZUITextBlock"
SCREENTITLE = "/Game/DLCs/00080-DLC0004/UI/Core/Widgets/ScreenTitle/WBP_ScreenTitle.WBP_ScreenTitle_C"
GAME_TEXTBUTTON = "/Game/UI/Widgets/Menus/Buttons/WBP_UI_TextButton.WBP_UI_TextButton_C"
GAME_ACTIONBUTTON = "/Game/UI/Widgets/Menus/Generic/WBP_UI_ActionButton.WBP_UI_ActionButton_C"
GREEN = (0.11, 0.85, 0.52)      # PDML / game accent
STRIP = (0.04, 0.30, 0.19, 0.95)  # card header strip
CARD = (0.015, 0.05, 0.04, 0.90)  # card body


class W:
    SLOT = {"VerticalBox": "VerticalBoxSlot", "HorizontalBox": "HorizontalBoxSlot", "Border": "BorderSlot",
            "Button": "ButtonSlot", "ScrollBox": "ScrollBoxSlot", "CanvasPanel": "CanvasPanelSlot",
            "SizeBox": "SizeBoxSlot", "Overlay": "OverlaySlot"}

    def __init__(self, kind, name, props=(), slot=(), children=(), var=False):
        self.kind, self.name, self.props, self.slot, self.children = kind, name, list(props), list(slot), list(children)
        self.var = var

    def cls(self):
        return self.kind if "/" in self.kind else f"/Script/UMG.{self.kind}"


def loc(key, value):
    return f'NSLOCTEXT("ModUpdater", "{key}", "{value}")'


def stext(name, value, style, color=None, color_style_name=None, wrap=False, var=True, slot=()):
    """The game's text block with one of its text styles."""
    p = [f"Text={loc(name, value)}", f'Style="{text_style(style)}"']
    if color_style_name:
        p.append(f'ColorStyle="{color_style(color_style_name)}"')
    if color:
        p.append(f"ColorAndOpacity=(SpecifiedColor=(R={color[0]},G={color[1]},B={color[2]},A=1.0))")
    if wrap:
        p.append("AutoWrapText=True")
    return W(SBZTEXT, name, p, slot, var=var)


def game_button(name, label, slot=()):
    """The game's outlined menu button (focus/hover visuals and click sounds come with it)."""
    return W(GAME_TEXTBUTTON, name, [f"DefaultTextValue={loc(name, label)}"], slot, var=True)


def image(name, rgba, slot):
    return W("Image", name, [f"ColorAndOpacity=(R={rgba[0]},G={rgba[1]},B={rgba[2]},A={rgba[3]})"], slot)


def border(name, rgba, padding, slot=(), children=()):
    return W("Border", name, [f"BrushColor=(R={rgba[0]},G={rgba[1]},B={rgba[2]},A={rgba[3]})", padding], slot, children)


def pad(l, t, r, b):
    return f"Padding=(Left={l},Top={t},Right={r},Bottom={b})"


def canvas(left, top, right, bottom, anchors=(0, 0, 0, 0), align=(0, 0), auto=False):
    s = [f"LayoutData=(Offsets=(Left={left},Top={top},Right={right},Bottom={bottom}),"
         f"Anchors=(Minimum=(X={anchors[0]},Y={anchors[1]}),Maximum=(X={anchors[2]},Y={anchors[3]})),"
         f"Alignment=(X={align[0]},Y={align[1]}))"]
    if auto:
        s.append("bAutoSize=True")
    return s


def layout_text(root):
    out = []

    def emit(w):
        lines = [f'Begin Object Class={w.cls()} Name="{w.name}"']
        slot_kind = W.SLOT.get(w.kind)
        for i, c in enumerate(w.children):
            lines.append(f'   Begin Object Class=/Script/UMG.{slot_kind} Name="{slot_kind}_{w.name}_{i}"')
            lines.append("   End Object")
        for i, c in enumerate(w.children):
            sname = f"{slot_kind}_{w.name}_{i}"
            lines.append(f'   Begin Object Name="{sname}"')
            lines.append(f"      Parent=\"{w.cls()}'{w.name}'\"")
            lines.append(f"      Content=\"{c.cls()}'{c.name}'\"")
            lines += [f"      {p}" for p in c.slot]
            lines.append("   End Object")
        for i, c in enumerate(w.children):
            lines.append(f"   Slots({i})=\"/Script/UMG.{slot_kind}'{slot_kind}_{w.name}_{i}'\"")
        lines += [f"   {p}" for p in w.props]
        lines.append(f"   bIsVariable={'True' if w.var else 'False'}")
        lines.append("   bExpandedInDesigner=True")
        lines.append("End Object")
        out.append("\n".join(lines))
        for c in w.children:
            emit(c)

    emit(root)
    out.insert(1, f'Begin Object Class=/Script/UMGEditor.WidgetSlotPair Name="WidgetSlotPair_0"\n   WidgetName="{root.name}"\nEnd Object')
    return "\n".join(out) + "\n"


def row_layout():
    """One mod as a PDML-style card: green header strip with the name, body with status and the game's buttons."""
    bslot = ["VerticalAlignment=VAlign_Center", pad(12, 0, 0, 0)]
    info = W("VerticalBox", "InfoBox", [], ["Size=(SizeRule=Fill)", "VerticalAlignment=VAlign_Center"], [
        stext("StatusLine", "1.0 -> 1.1 - Update available", "SBZS_Body", color=GREEN),
        stext("NoteText", "", "SBZS_Description", wrap=True, slot=[pad(0, 4, 0, 0)]),
    ])
    body = W("HorizontalBox", "RowBox", [], [], [
        info, game_button("UpdateButton", "UPDATE", bslot), game_button("IgnoreButton", "IGNORE", bslot),
        game_button("PageButton", "MOD PAGE", bslot)])
    return W("VerticalBox", "Card", [], [], [
        border("HeaderStrip", STRIP, pad(16, 6, 16, 6), [], [stext("NameText", "://Mod name", "SBZS_Header3")]),
        border("CardBody", CARD, pad(16, 12, 16, 12), [], [body]),
        W("Spacer", "CardGap", ["Size=(X=1.0,Y=12.0)"]),
    ])


def corner_brackets(margin=40, length=44, thick=3):
    """Thin green corner brackets framing the screen, as in the game's menus and PDML's Mod Manager."""
    out = []
    for name, ax, ay in (("TL", 0, 0), ("TR", 1, 0), ("BL", 0, 1), ("BR", 1, 1)):
        x = margin if ax == 0 else -margin
        y = margin if ay == 0 else -margin
        a = (ax, ay, ax, ay)
        out.append(image(f"Corner{name}H", GREEN + (1.0,), canvas(x, y, length, thick, a, (ax, ay))))
        out.append(image(f"Corner{name}V", GREEN + (1.0,), canvas(x, y, thick, length, a, (ax, ay))))
    return out


def screen_layout():
    header = W("VerticalBox", "Header", [], canvas(120, 70, 0, 0, auto=True), [
        stext("TerminalText", "<<CONNECT: MODUPDATER:://CHECK::USR$ROOT>>", "SBZS_Small", color=GREEN, var=False),
        W(SCREENTITLE, "ScreenTitle", [f"TitleText={loc('ScreenTitle', 'MOD UPDATES')}"],
          [pad(-96, 6, 0, 0), "HorizontalAlignment=HAlign_Left"]),  # the game widget pads its text ~96 units
        stext("SummaryText", "Checking for updates...", "SBZS_Body", color=GREEN, slot=[pad(0, 10, 0, 0)]),
        stext("BannerText", "", "SBZS_Body_Important", color=(1.0, 0.78, 0.2), slot=[pad(0, 4, 0, 0)]),
        stext("TabText", "/    INSTALLED MODS    /", "SBZS_Header3", var=False, slot=[pad(0, 18, 0, 0)]),
    ])
    rows = W("ScrollBox", "RowsScroll", [], canvas(120, 320, 120, 150, (0, 0, 1, 1)),
             [W("VerticalBox", "RowsBox", [], [], var=True)])
    back = W(GAME_ACTIONBUTTON, "BackButton", [f"ButtonText={loc('Back', 'BACK')}", 'ActionInput="UI_Cancel"'],
             canvas(120, -62, 0, 0, (0, 1, 0, 1), (0, 1), auto=True), var=True)
    # Right, level with the "INSTALLED MODS" tab: the bottom centre is the game's own bar (party / settings)
    # and the top right is the game's player badge.
    update_all = game_button("UpdateAllButton", "UPDATE ALL", canvas(-120, 222, 0, 0, (1, 0, 1, 0), (1, 0), auto=True))
    hint = stext("HintText", "Updates are installed the next time PAYDAY 3 starts.", "SBZS_Description", var=False,
                 slot=canvas(-120, -66, 0, 0, (1, 1, 1, 1), (1, 1), auto=True))
    backdrop = image("Backdrop", (0.0, 0.015, 0.012, 0.86), canvas(0, 0, 0, 0, (0, 0, 1, 1)))
    return W("CanvasPanel", "Root", [], [], [backdrop] + corner_brackets() + [header, rows, back, update_all, hint])


def toast_layout():
    msg = stext("MessageText", "Mod updates available", "SBZS_Body_Important", slot=[pad(20, 14, 20, 14)])
    border_ = W("Border", "ToastBorder", [f"BrushColor=(R={STRIP[0]},G={STRIP[1]},B={STRIP[2]},A=0.95)"],
                ["LayoutData=(Offsets=(Left=-32.0,Top=32.0,Right=0.0,Bottom=0.0),Anchors=(Minimum=(X=1.0,Y=0.0),Maximum=(X=1.0,Y=0.0)),Alignment=(X=1.0,Y=0.0))",
                 "bAutoSize=True"], [msg])
    return W("CanvasPanel", "Root", [], [], [border_])


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    files = {"layout_row.t3d": layout_text(row_layout()), "layout_screen.t3d": layout_text(screen_layout()),
             "layout_toast.t3d": layout_text(toast_layout()), "graph_actor.t3d": actor_graph().text(),
             "graph_screen.t3d": screen_graph().text(), "graph_row.t3d": row_graph().text(),
             "graph_toast.t3d": toast_graph().text()}
    for name, body in files.items():
        with open(os.path.join(OUT, name), "w", encoding="utf-8", newline="\r\n") as f:
            f.write(body)
        print(name, body.count("Begin Object"), "objects")
