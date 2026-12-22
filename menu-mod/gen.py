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
TILE = wbpc("/ModUpdater/WBP_ModTile", "WBP_ModTile")
CATALOG = bpc("/ModUpdater/SaveGame_ModUpdater_Catalog", "SaveGame_ModUpdater_Catalog")
DETAILS = bpc("/ModUpdater/SaveGame_ModUpdater_Details", "SaveGame_ModUpdater_Details")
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
RENDER = ncls("/Script/Engine.KismetRenderingLibrary")
IMAGE = ncls("/Script/UMG.Image")
EDITBOX = ncls("/Script/UMG.EditableTextBox")
GRID = ncls("/Script/UMG.UniformGridPanel")
GRIDSLOT = ncls("/Script/UMG.UniformGridSlot")
TEX2D = ncls("/Script/Engine.Texture2D")
SAVEGAME = ncls("/Script/Engine.SaveGame")

DEFAULT_OBJ = {
    MATH: "/Script/Engine.Default__KismetMathLibrary", SYS: "/Script/Engine.Default__KismetSystemLibrary",
    STR: "/Script/Engine.Default__KismetStringLibrary", TEXTLIB: "/Script/Engine.Default__KismetTextLibrary",
    ARRAY: "/Script/Engine.Default__KismetArrayLibrary", GS: "/Script/Engine.Default__GameplayStatics",
    INPUT: "/Script/Engine.Default__KismetInputLibrary", RENDER: "/Script/Engine.Default__KismetRenderingLibrary",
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


EXEC, BOOL, INT, INT64, BYTE = T("exec"), T("bool"), T("int"), T("int64"), T("byte")
REAL, STRING, NAME, TEXT = T("real", sub="double"), T("string"), T("name"), T("text")
WILD = T("wildcard")
STRUCT = lambda p: T("struct", f"/Script/CoreUObject.ScriptStruct'{p}'")
DATETIME, CHORD, KEY = STRUCT("/Script/CoreUObject.DateTime"), STRUCT("/Script/Slate.InputChord"), STRUCT("/Script/InputCore.Key")
TIMER = STRUCT("/Script/Engine.TimerHandle")
OBJ = lambda c: T("object", c)
CLS = lambda c: T("class", c)
VIS = T("byte", "/Script/CoreUObject.Enum'/Script/UMG.ESlateVisibility'")
HALIGN = T("byte", "/Script/CoreUObject.Enum'/Script/SlateCore.EHorizontalAlignment'")
VALIGN = T("byte", "/Script/CoreUObject.Enum'/Script/SlateCore.EVerticalAlignment'")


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
        self.pending_join = None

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
        elif getattr(self, "pending_join", None):
            for p in self.pending_join:
                self.link(p, node["execute"])
        self.pending_join = None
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
        elif kind == "commit":
            prop, owner_cls, sig_parent, sig = "OnTextCommitted", EDITBOX, "/Script/CoreUObject.Package'/Script/UMG'", "OnEditableTextBoxCommittedEvent__DelegateSignature"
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
        if kind == "commit":
            n.add("Text", TEXT, out=True)
            n.add("CommitMethod", T("byte", "/Script/CoreUObject.Enum'/Script/SlateCore.ETextCommit'"), out=True)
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
        d = n.add("Dimension 1", INT)
        if isinstance(idx_pin, Pin):
            self.link(idx_pin, d)
        else:
            d.default = str(idx_pin)
        n.add("Output", elem, out=True)
        return n["Output"]

    def make_array(self, elem, item_pins=(), item_defaults=()):
        items = list(item_pins) or [None] * len(item_defaults)
        n = Node(self, "/Script/BlueprintGraph.K2Node_MakeArray", "K2Node_MakeArray", [f"NumInputs={len(items)}"])
        n.add("Array", elem.arr(), out=True)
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

    def load_slot(self, slot, cls, short, var):
        """If the slot's save exists: load it, cast to cls and store it in var. Returns (exists branch, cast node);
        the cast's then is the success path."""
        ex = self.call(GS, "DoesSaveGameExist", ins=[("SlotName", STRING), ("UserIndex", INT)], outs=[("ReturnValue", BOOL)],
                       defaults={"SlotName": slot, "UserIndex": "0"})
        b = self.branch(ex["ReturnValue"])
        ld = self.call(GS, "LoadGameFromSlot", ins=[("SlotName", STRING), ("UserIndex", INT)],
                       outs=[("ReturnValue", OBJ(SAVEGAME))], defaults={"SlotName": slot, "UserIndex": "0"})
        c = self.cast(ld["ReturnValue"], cls, short)
        self.set(var, OBJ(cls), c[f"As{short}"])
        return b, c

    def select_int(self, a, b, pick_a):
        n = self.call(MATH, "SelectInt", ins=[("A", INT), ("B", INT), ("bPickA", BOOL)], outs=[("ReturnValue", INT)], pure=True)
        for name, v in (("A", a), ("B", b), ("bPickA", pick_a)):
            if isinstance(v, Pin):
                self.link(v, n[name])
            else:
                n[name].default = str(v).lower() if isinstance(v, bool) else str(v)
        return n["ReturnValue"]

    def length(self, array_pin, elem):
        n = self.array_fn("Array_Length", elem, outs=[("ReturnValue", INT)], pure=True)
        self.link(array_pin, n["TargetArray"])
        return n["ReturnValue"]

    def int_str(self, i):
        n = self.call(STR, "Conv_IntToString", ins=[("InInt", INT)], outs=[("ReturnValue", STRING)], pure=True)
        self.link(i, n["InInt"])
        return n["ReturnValue"]

    def join(self, *nodes):
        """Continue the exec chain after several branches: every given exec output links to the next node."""
        self.pending_join = list(nodes)
        self.last = None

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


# The actor's outbox: one array per request field, index 0 is sent next.
OUT_VARS = [("OutAction", INT), ("OutFolders", STRING), ("OutQuery", STRING), ("OutSort", INT), ("OutPage", INT),
            ("OutModId", INT), ("OutModFolder", STRING), ("OutCategory", INT)]
OUT_PARAMS = [("Action", INT), ("Folders", STRING), ("Query", STRING), ("Sort", INT), ("Page", INT), ("ModId", INT),
              ("ModFolder", STRING), ("Category", INT)]


def enqueue(g, action, folders="", query="", sort=0, page=1, mod_id=0, mod_folder="", category=0):
    c = g.call(None, "Enqueue", ins=OUT_PARAMS)
    for (pname, _), v in zip(OUT_PARAMS, (action, folders, query, sort, page, mod_id, mod_folder, category)):
        if isinstance(v, Pin):
            g.link(v, c[pname])
        else:
            c[pname].default = str(v)
    return c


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
    g.set_timer("Flush", 0.25, True)
    g.call(None, "Ping")

    # Ping: ask the agent to confirm it runs (it echoes the id as LastRequestId).
    g.section()
    g.custom_event("Ping")
    g.set("PingId", INT, g.get("NextRequestId", INT))
    sr = g.call(None, "SendRequest", ins=[("Action", INT), ("Folders", STRING.arr())], defaults={"Action": "4"})

    # SendRequest(Action, Folders): the old entry point (rows, Update all, Ping); now queues in the outbox.
    g.section()
    ev = g.custom_event("SendRequest", [("Action", INT), ("Folders", STRING.arr())])
    j = g.call(STR, "JoinStringArray", ins=[("SourceArray", STRING.arr()), ("Separator", STRING)],
               outs=[("ReturnValue", STRING)], pure=True, defaults={"Separator": "|"})
    g.link(ev["Folders"], j["SourceArray"])
    enqueue(g, ev["Action"], j["ReturnValue"])

    # The browser's requests.
    g.section()
    ev = g.custom_event("Browse", [("Query", STRING), ("Sort", INT), ("Page", INT), ("Category", INT)])
    g.set("LastBrowseId", INT, default="-1")  # waiting: the real id is set when Flush writes it
    enqueue(g, 10, query=ev["Query"], sort=ev["Sort"], page=ev["Page"], category=ev["Category"])
    g.section()
    ev = g.custom_event("ShowDetails", [("ModId", INT)])
    g.set("LastDetailsId", INT, default="-1")
    enqueue(g, 11, mod_id=ev["ModId"])
    g.section()
    ev = g.custom_event("DownloadMod", [("ModId", INT)])
    enqueue(g, 12, mod_id=ev["ModId"])
    g.section()
    ev = g.custom_event("LinkMod", [("ModId", INT), ("Folder", STRING)])
    enqueue(g, 13, mod_id=ev["ModId"], mod_folder=ev["Folder"])

    # Enqueue: append to the outbox. A Browse replaces an unsent Browse, a Details an unsent Details, a Ping an
    # unsent Ping (a tile click never drops a page request); Download, Link and the installed-mods actions are never
    # replaced.
    g.section()
    ev = g.custom_event("Enqueue", OUT_PARAMS)
    g.set("ReplaceIdx", INT, default="-1")
    loop = g.for_loop(0, g.m("Subtract_IntInt", g.length(g.get("OutAction", INT.arr()), INT), 1, out=INT))
    g.last = None
    old = g.index(g.get("OutAction", INT.arr()), INT, loop["Index"])
    is_bd = lambda x: g.m("BooleanOR", g.m("EqualEqual_IntInt", x, 10), g.m("EqualEqual_IntInt", x, 11), ty=BOOL)
    replaceable = g.m("BooleanOR", is_bd(ev["Action"]), g.m("EqualEqual_IntInt", ev["Action"], 4), ty=BOOL)
    br = g.branch(g.m("BooleanAND", g.m("EqualEqual_IntInt", old, ev["Action"]), replaceable, ty=BOOL))
    g.link(loop["LoopBody"], br["execute"])
    g.set("ReplaceIdx", INT, loop["Index"])
    g.last = None
    b = g.branch(g.m("GreaterEqual_IntInt", g.get("ReplaceIdx", INT), 0))
    g.link(loop["Completed"], b["execute"])
    rm = g.call(None, "RemoveOut", ins=[("Index", INT)])
    g.link(g.get("ReplaceIdx", INT), rm["Index"])
    g.join(rm["then"], b["else"])
    for (name, ty), (pname, _) in zip(OUT_VARS, OUT_PARAMS):
        add = g.array_fn("Array_Add", ty, ins=[("NewItem", ty)], outs=[("ReturnValue", INT)])
        g.link(g.get(name, ty.arr()), add["TargetArray"])
        g.link(ev[pname], add["NewItem"])

    g.section()
    ev = g.custom_event("RemoveOut", [("Index", INT)])
    for name, ty in OUT_VARS:
        r = g.array_fn("Array_Remove", ty, ins=[("IndexToRemove", INT)])
        g.link(g.get(name, ty.arr()), r["TargetArray"])
        g.link(ev["Index"], r["IndexToRemove"])

    # Flush (every 0.25 s): write the first queued request once the agent has acknowledged the last one (one
    # request file, so a second write before the agent reads it would replace the first). Sends anyway after 20 s
    # without an answer, so a lost acknowledgement cannot block the menu for good.
    g.section()
    g.custom_event("Flush")
    g.branch(g.m("Greater_IntInt", g.length(g.get("OutAction", INT.arr()), INT), 0))
    first = g.last
    g.set("FlushWait", INT, g.m("Add_IntInt", g.get("FlushWait", INT), 1, out=INT))
    b_sent = g.branch(g.m("NotEqual_IntInt", g.get("SentId", INT), 0))
    exists_b, cast = g.load_slot("ModUpdater_State", STATE, "Save Game Mod Updater State", "State")
    after_load = g.last
    g.last = None
    acked = g.m("GreaterEqual_IntInt", sm("LastRequestId", INT), g.get("SentId", INT))
    ok = g.m("BooleanOR", g.m("BooleanOR", g.m("EqualEqual_IntInt", g.get("SentId", INT), 0), acked, ty=BOOL),
             g.m("GreaterEqual_IntInt", g.get("FlushWait", INT), 80), ty=BOOL)
    b_ok = g.branch(ok)
    for src in (after_load["then"], exists_b["else"], cast["CastFailed"], b_sent["else"]):
        g.link(src, b_ok["execute"])
    mk = g.call(GS, "CreateSaveGameObject", ins=[("SaveGameClass", CLS(SAVEGAME))], outs=[("ReturnValue", OBJ(SAVEGAME))])
    mk["SaveGameClass"].default_obj = "/ModUpdater/SaveGame_ModUpdater_Request.SaveGame_ModUpdater_Request_C"
    c = g.cast(mk["ReturnValue"], REQUEST, "Save Game Mod Updater Request")
    req = c["AsSave Game Mod Updater Request"]
    out = lambda name, ty: g.index(g.get(name, ty.arr()), ty, 0)
    g.set_member(REQUEST, req, "RequestId", INT, g.get("NextRequestId", INT))
    g.set_member(REQUEST, req, "Action", INT, out("OutAction", INT))
    split = g.call(STR, "ParseIntoArray", ins=[("SourceString", STRING), ("Delimiter", STRING), ("CullEmptyStrings", BOOL)],
                   outs=[("ReturnValue", STRING.arr())], pure=True, defaults={"Delimiter": "|", "CullEmptyStrings": "true"})
    g.link(out("OutFolders", STRING), split["SourceString"])
    g.set_member(REQUEST, req, "ModFolders", STRING.arr(), split["ReturnValue"])
    g.set_member(REQUEST, req, "Query", STRING, out("OutQuery", STRING))
    g.set_member(REQUEST, req, "Sort", INT, out("OutSort", INT))
    g.set_member(REQUEST, req, "Page", INT, out("OutPage", INT))
    g.set_member(REQUEST, req, "ModId", INT, out("OutModId", INT))
    g.set_member(REQUEST, req, "ModFolder", STRING, out("OutModFolder", STRING))
    g.set_member(REQUEST, req, "Category", INT, out("OutCategory", INT))
    save = g.call(GS, "SaveGameToSlot", ins=[("SaveGameObject", OBJ(SAVEGAME)), ("SlotName", STRING), ("UserIndex", INT)],
                  outs=[("ReturnValue", BOOL)], defaults={"SlotName": "ModUpdater_Request", "UserIndex": "0"})
    g.link(req, save["SaveGameObject"])
    g.set("SentId", INT, g.get("NextRequestId", INT))
    g.set("FlushWait", INT, default="0")
    b10 = g.branch(g.m("EqualEqual_IntInt", out("OutAction", INT), 10))
    g.set("LastBrowseId", INT, g.get("NextRequestId", INT))
    g.join(g.last["then"], b10["else"])
    b11 = g.branch(g.m("EqualEqual_IntInt", out("OutAction", INT), 11))
    g.set("LastDetailsId", INT, g.get("NextRequestId", INT))
    g.join(g.last["then"], b11["else"])
    g.set("NextRequestId", INT, g.m("Add_IntInt", g.get("NextRequestId", INT), 1, out=INT))
    rm = g.call(None, "RemoveOut", ins=[("Index", INT)], defaults={"Index": "0"})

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
    g.set_timer("BrowseTick", 0.25, True)
    g.set_timer("DetailsTick", 0.25, True)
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
    g.call(None, "HandleBack")
    g.section()
    g.bound_event("BackHit", "WBP_ModUpdates", "button")
    g.call(None, "HandleBack")
    # Esc (the screen no longer pops itself: bPopStackOnBackPressed is off, see make_assets.py).
    g.section()
    g.event(STACKSCREEN, "OnBackPressed")
    g.call(None, "HandleBack")
    # Back: an open sort/category box closes; the details view goes back to the list; otherwise leave the screen. Esc may also press BACK, so a
    # second back within 0.2 s is ignored.
    g.section()
    g.custom_event("HandleBack")
    def now():
        n = g.call(GS, "GetTimeSeconds", outs=[("ReturnValue", REAL)], pure=True)
        n.add("WorldContextObject", OBJ(ncls("/Script/CoreUObject.Object")), hidden=True)
        return n["ReturnValue"]
    g.branch(g.m("Greater_DoubleDouble", g.m("Subtract_DoubleDouble", now(), g.get("LastBackTime", REAL), out=REAL, ty=REAL),
                 0.2, ty=REAL))
    g.set("LastBackTime", REAL, now())
    pk = g.branch(g.m("BooleanOR", g.get("SortOpen", BOOL), g.get("CatOpen", BOOL), ty=BOOL))
    g.set("SortOpen", BOOL, default="false")
    g.set("CatOpen", BOOL, default="false")
    g.call(None, "ApplyPicks")
    g.last = None
    bk = g.branch(g.get("DetailsOpen", BOOL))  # no box open: details back to the list, else leave
    g.link(pk["else"], bk["execute"])
    g.call(None, "CloseDetails")
    g.last = None
    rq = g.call(None, "RequestClose", chain=False)
    g.link(bk["else"], rq["execute"])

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

    browse_graph(g)
    details_graph(g)

    g.section()
    g.event(STACKWIDGET, "OnAddedToStack")
    g.call(WIDGET, "SetVisibility", ins=[("InVisibility", VIS)], defaults={"InVisibility": "SelfHitTestInvisible"})
    return g


def browse_graph(g):
    """The Browse tab: tabs, search, sort, paging and the 4x3 tile grid, refreshed from the catalog every 0.25 s."""
    owner = lambda: g.get("Owner", OBJ(ACTOR))
    cat = lambda var, ty: g.member(CATALOG, g.get("Catalog", OBJ(CATALOG)), var, ty)
    msg = lambda text: g.set_text(g.get("BrowseMessage", OBJ(TEXTBLOCK)), g.to_text(text))
    tiles = lambda: g.get("Tiles", OBJ(TILE).arr())

    g.section()
    g.bound_event("InstalledTab", "WBP_ModUpdates", "menu")
    g.set("BrowseOpen", BOOL, default="false")
    g.call(None, "CloseDetails")
    g.set_vis(g.get("BrowsePanel", OBJ(WIDGET)), "Collapsed")
    g.set_vis(g.get("RowsBox", OBJ(WIDGET)), "Visible")
    g.set_vis(g.get("UpdateAllButton", OBJ(WIDGET)), "Visible")

    g.section()
    g.bound_event("BrowseTab", "WBP_ModUpdates", "menu")
    g.branch(g.is_valid(owner()))
    g.call(None, "CloseDetails")
    # Only a details request made from now on opens the details view (not one left from an earlier visit).
    g.set("DetailsSeen", INT, g.member(ACTOR, owner(), "LastDetailsId", INT))
    g.set("BrowseOpen", BOOL, default="true")
    g.set_vis(g.get("BrowsePanel", OBJ(WIDGET)), "SelfHitTestInvisible")
    g.set_vis(g.get("RowsBox", OBJ(WIDGET)), "Collapsed")
    g.set_vis(g.get("UpdateAllButton", OBJ(WIDGET)), "Collapsed")
    # The 12 tiles, made once (the screen instance is reused when it is opened again).
    b = g.branch(g.m("EqualEqual_IntInt", g.length(tiles(), OBJ(TILE)), 0))
    loop = g.for_loop(0, 11)
    g.last = None
    cw = g.create_widget(TILE, "/ModUpdater/WBP_ModTile.WBP_ModTile_C", [("Index", INT, loop["Index"]), ("Owner", OBJ(ACTOR), owner())])
    g.link(loop["LoopBody"], cw["execute"])
    add = g.array_fn("Array_Add", OBJ(TILE), ins=[("NewItem", OBJ(TILE))], outs=[("ReturnValue", INT)])
    g.link(tiles(), add["TargetArray"])
    g.link(cw["ReturnValue"], add["NewItem"])
    ac = g.call(GRID, "AddChildToUniformGrid", ins=[("Content", OBJ(WIDGET)), ("InRow", INT), ("InColumn", INT)],
                outs=[("ReturnValue", OBJ(GRIDSLOT))], target=GRID)
    g.link(g.get("TileGrid", OBJ(GRID)), ac["self"])
    g.link(cw["ReturnValue"], ac["Content"])
    g.link(g.m("Divide_IntInt", loop["Index"], 4, out=INT), ac["InRow"])
    g.link(g.m("Percent_IntInt", loop["Index"], 4, out=INT), ac["InColumn"])
    # Every tile fills its cell, so all twelve boxes are the same size whatever their text.
    ha = g.call(GRIDSLOT, "SetHorizontalAlignment", ins=[("InHorizontalAlignment", HALIGN)], target=GRIDSLOT,
                defaults={"InHorizontalAlignment": "HAlign_Fill"})
    g.link(ac["ReturnValue"], ha["self"])
    va = g.call(GRIDSLOT, "SetVerticalAlignment", ins=[("InVerticalAlignment", VALIGN)], target=GRIDSLOT,
                defaults={"InVerticalAlignment": "VAlign_Fill"})
    g.link(ac["ReturnValue"], va["self"])
    cl = g.call(TILE, "Clear", target=TILE)
    g.link(cw["ReturnValue"], cl["self"])
    # The first time this launch: page 1, most downloaded.
    g.last = None
    first = g.branch(g.m("EqualEqual_IntInt", g.member(ACTOR, owner(), "LastBrowseId", INT), 0))
    g.link(loop["Completed"], first["execute"])
    g.link(b["else"], first["execute"])
    rb = g.call(None, "RequestBrowse", ins=[("Page", INT)], defaults={"Page": "1"})

    # RequestBrowse(Page): ask the agent for a page of the current search and sort.
    g.section()
    ev = g.custom_event("RequestBrowse", [("Page", INT)])
    g.set("PageIndex", INT, ev["Page"])
    g.set("BrowseWait", INT, default="0")
    msg("Loading ModWorkshop\u2026")
    g.set_vis(g.get("RetryButton", OBJ(WIDGET)), "Collapsed")
    gt = g.call(EDITBOX, "GetText", outs=[("ReturnValue", TEXT)], pure=True, target=EDITBOX)
    g.link(g.get("SearchBox", OBJ(EDITBOX)), gt["self"])
    ts = g.call(TEXTLIB, "Conv_TextToString", ins=[("InText", TEXT)], outs=[("ReturnValue", STRING)], pure=True)
    g.link(gt["ReturnValue"], ts["InText"])
    c = g.call(ACTOR, "Browse", ins=[("Query", STRING), ("Sort", INT), ("Page", INT), ("Category", INT)], target=ACTOR)
    g.link(owner(), c["self"])
    g.link(ts["ReturnValue"], c["Query"])
    g.link(g.get("SortIndex", INT), c["Sort"])
    g.link(ev["Page"], c["Page"])
    g.link(g.index(g.make_array(INT, item_defaults=[str(cid) for _, cid in CATEGORIES]), INT,
                   g.get("CategoryIndex", INT)), c["Category"])

    # Search: Enter only (losing focus also commits, and should not start a search).
    g.section()
    ev = g.bound_event("SearchBox", "WBP_ModUpdates", "commit")
    g.branch(g.m("EqualEqual_ByteByte", ev["CommitMethod"], 1, ty=BYTE))
    g.call(None, "RequestBrowse", ins=[("Page", INT)], defaults={"Page": "1"})

    # Sort and category: each button opens a box of choices under it (one box at a time); a choice closes the box,
    # shows on the button and loads page 1.
    for button, mine, other in (("SortButton", "SortOpen", "CatOpen"), ("CategoryButton", "CatOpen", "SortOpen")):
        g.section()
        g.bound_event(button, "WBP_ModUpdates", "menu")
        g.set(other, BOOL, default="false")
        g.set(mine, BOOL, g.not_(g.get(mine, BOOL)))
        g.call(None, "ApplyPicks")
    for i in range(len(SORTS)):
        g.section()
        g.bound_event(f"SortOpt{i}", "WBP_ModUpdates", "menu")
        g.call(None, "ChooseSort", ins=[("Index", INT)], defaults={"Index": str(i)})
    for i in range(len(CATEGORIES)):
        g.section()
        g.bound_event(f"CatOpt{i}", "WBP_ModUpdates", "menu")
        g.call(None, "ChooseCategory", ins=[("Index", INT)], defaults={"Index": str(i)})
    for event, var, names, button in (("ChooseSort", "SortIndex", [x.upper() for x in SORTS], "SortButton"),
                                      ("ChooseCategory", "CategoryIndex", [n.upper() for n, _ in CATEGORIES],
                                       "CategoryButton")):
        g.section()
        ev = g.custom_event(event, [("Index", INT)])
        g.set(var, INT, ev["Index"])
        label = g.index(g.make_array(STRING, item_defaults=names), STRING, ev["Index"])
        sbt = g.call(TEXTBUTTON, "SetButtonText", ins=[("InButtonText", TEXT)], target=TEXTBUTTON)
        g.link(g.get(button, OBJ(TEXTBUTTON)), sbt["self"])
        g.link(g.to_text(label), sbt["InButtonText"])
        g.set("SortOpen", BOOL, default="false")
        g.set("CatOpen", BOOL, default="false")
        g.call(None, "ApplyPicks")
        g.call(None, "RequestBrowse", ins=[("Page", INT)], defaults={"Page": "1"})
    # ApplyPicks: show the open box, hide the other.
    g.section()
    g.custom_event("ApplyPicks")
    for var, box in (("SortOpen", "SortPick"), ("CatOpen", "CatPick")):
        b = g.branch(g.get(var, BOOL))
        shown = g.set_vis(g.get(box, OBJ(WIDGET)), "Visible")
        g.last = None
        hidden = g.set_vis(g.get(box, OBJ(WIDGET)), "Collapsed")
        g.link(b["else"], hidden["execute"])
        g.join(shown["then"], hidden["then"])

    g.section()
    g.bound_event("PrevButton", "WBP_ModUpdates", "menu")
    g.branch(g.m("Greater_IntInt", g.get("PageIndex", INT), 1))
    c = g.call(None, "RequestBrowse", ins=[("Page", INT)])
    g.link(g.m("Subtract_IntInt", g.get("PageIndex", INT), 1, out=INT), c["Page"])
    g.section()
    g.bound_event("NextButton", "WBP_ModUpdates", "menu")
    g.branch(g.m("Less_IntInt", g.get("PageIndex", INT), g.get("PageCount", INT)))
    c = g.call(None, "RequestBrowse", ins=[("Page", INT)])
    g.link(g.m("Add_IntInt", g.get("PageIndex", INT), 1, out=INT), c["Page"])
    g.section()
    g.bound_event("RetryButton", "WBP_ModUpdates", "menu")
    c = g.call(None, "RequestBrowse", ins=[("Page", INT)])
    g.link(g.get("PageIndex", INT), c["Page"])

    # BrowseTick (every 0.25 s while the tab is open): show the agent's answer to the latest Browse.
    g.section()
    g.custom_event("BrowseTick")
    g.branch(g.m("BooleanAND", g.get("BrowseOpen", BOOL), g.is_valid(owner()), ty=BOOL))
    seq = g.sequence(2)
    g.last = None
    ex, cast = g.load_slot("ModUpdater_Catalog", CATALOG, "Save Game Mod Updater Catalog", "Catalog")
    first_node = ex["Condition"].links[0].node  # DoesSaveGameExist
    g.link(seq["then_0"], first_node["execute"])
    g.last = None
    mine = g.m("BooleanAND", g.is_valid(g.get("Catalog", OBJ(CATALOG))),
               g.m("EqualEqual_IntInt", cat("ForRequestId", INT), g.member(ACTOR, owner(), "LastBrowseId", INT)), ty=BOOL)
    b_mine = g.branch(mine)
    g.link(seq["then_1"], b_mine["execute"])
    # No answer yet: after 15 s, say the agent is not answering.
    g.last = None
    w = g.set("BrowseWait", INT, g.m("Add_IntInt", g.get("BrowseWait", INT), 1, out=INT))
    g.link(b_mine["else"], w["execute"])
    g.branch(g.m("GreaterEqual_IntInt", g.get("BrowseWait", INT), 60))
    msg("Updater component not responding")
    # An answer: loading, error or a page of mods.
    g.last = None
    s0 = g.branch(g.m("EqualEqual_IntInt", cat("Status", INT), 0))
    g.link(b_mine["then"], s0["execute"])
    msg("Loading ModWorkshop\u2026")
    hide_tiles(g, tiles)
    g.last = None
    s2 = g.branch(g.m("EqualEqual_IntInt", cat("Status", INT), 2))
    g.link(s0["else"], s2["execute"])
    msg(cat("ErrorText", STRING))
    g.set_vis(g.get("RetryButton", OBJ(WIDGET)), "Visible")
    hide_tiles(g, tiles)
    g.last = None
    n = g.length(cat("ModId", INT.arr()), INT)
    none = g.call(MATH, "SelectString", ins=[("A", STRING), ("B", STRING), ("bPickA", BOOL)], outs=[("ReturnValue", STRING)],
                  pure=True, defaults={"A": "No mods found", "B": ""})
    g.link(g.m("EqualEqual_IntInt", g.length(cat("ModId", INT.arr()), INT), 0), none["bPickA"])
    m1 = msg(none["ReturnValue"])
    g.link(s2["else"], m1["execute"])
    g.set_vis(g.get("RetryButton", OBJ(WIDGET)), "Collapsed")
    g.set("PageCount", INT, cat("TotalPages", INT))
    g.set("PageIndex", INT, cat("Page", INT))
    page = g.concat(g.concat(g.concat("Page ", g.int_str(cat("Page", INT))), " of "), g.int_str(cat("TotalPages", INT)))
    g.set_text(g.get("PageText", OBJ(TEXTBLOCK)), g.to_text(page))
    loop = g.for_loop(0, g.m("Subtract_IntInt", g.length(tiles(), OBJ(TILE)), 1, out=INT))
    g.last = None
    i = loop["Index"]
    tile = lambda: g.index(tiles(), OBJ(TILE), i)
    has = g.branch(g.m("Less_IntInt", i, n))
    g.link(loop["LoopBody"], has["execute"])
    f = g.call(TILE, "Fill", ins=TILE_FILL, target=TILE)
    g.link(tile(), f["self"])
    for pname, var, ty in (("ModName", "Name", STRING), ("Author", "Author", STRING), ("Downloads", "Downloads", STRING),
                           ("ThumbPath", "ThumbPath", STRING), ("Badge", "Badge", INT), ("Id", "ModId", INT)):
        g.link(g.index(cat(var, ty.arr()), ty, i), f[pname])
    g.last = None
    cl = g.call(TILE, "Clear", target=TILE)
    g.link(has["else"], cl["execute"])
    g.link(tile(), cl["self"])


def details_graph(g):
    """The details view: opened by a tile click (the actor's LastDetailsId changes), refreshed every 0.25 s."""
    owner = lambda: g.get("Owner", OBJ(ACTOR))
    det = lambda var, ty: g.member(DETAILS, g.get("Details", OBJ(DETAILS)), var, ty)
    txt = lambda name, value: g.set_text(g.get(name, OBJ(TEXTBLOCK)), g.to_text(value))
    action = lambda: g.get("DetailsAction", INT)

    g.section()
    g.custom_event("OpenDetails")
    g.set("DetailsOpen", BOOL, default="true")
    g.set("DetailsWait", INT, default="0")
    g.set("DetailsAction", INT, default="1")  # nothing to click until the answer comes
    g.set_vis(g.get("BrowsePanel", OBJ(WIDGET)), "Collapsed")
    g.set_vis(g.get("DetailsPanel", OBJ(WIDGET)), "SelfHitTestInvisible")
    txt("TitleText", "Loading\u2026")
    for name in ("MetaText", "ShortText", "ReasonText", "DescText", "DepsText"):
        txt(name, "")
    g.set_vis(g.get("DepsTitle", OBJ(WIDGET)), "Collapsed")
    g.set_vis(g.get("ActionButton", OBJ(WIDGET)), "Hidden")
    g.set_vis(g.get("BigImage", OBJ(WIDGET)), "Hidden")
    g.set("DetailsImage", STRING, default="")

    g.section()
    g.custom_event("CloseDetails")
    g.set("DetailsOpen", BOOL, default="false")
    g.set_vis(g.get("DetailsPanel", OBJ(WIDGET)), "Collapsed")
    g.branch(g.get("BrowseOpen", BOOL))
    g.set_vis(g.get("BrowsePanel", OBJ(WIDGET)), "SelfHitTestInvisible")

    g.section()
    g.bound_event("BackButton2", "WBP_ModUpdates", "menu")
    g.call(None, "CloseDetails")

    g.section()
    g.bound_event("PageButton2", "WBP_ModUpdates", "menu")
    g.branch(g.m("NotEqual_StrStr", g.get("DetailsUrl", STRING), "", ty=STRING, parent=STR))
    lu = g.call(SYS, "LaunchURL", ins=[("URL", STRING)])
    g.link(g.get("DetailsUrl", STRING), lu["URL"])

    # The action button: 0 download, 2 update the installed folder, 5 open the page, 6 link the installed folder.
    g.section()
    g.bound_event("ActionButton", "WBP_ModUpdates", "menu")
    g.branch(g.is_valid(owner()))
    b0 = g.branch(g.m("EqualEqual_IntInt", action(), 0))
    c = g.call(ACTOR, "DownloadMod", ins=[("ModId", INT)], target=ACTOR)
    g.link(owner(), c["self"])
    g.link(g.get("DetailsModId", INT), c["ModId"])
    g.last = None
    b2 = g.branch(g.m("EqualEqual_IntInt", action(), 2))
    g.link(b0["else"], b2["execute"])
    c = g.call(ACTOR, "SendRequest", ins=[("Action", INT), ("Folders", STRING.arr())], target=ACTOR, defaults={"Action": "1"})
    g.link(owner(), c["self"])
    g.link(g.make_array(STRING, [g.get("DetailsLink", STRING)]), c["Folders"])
    g.last = None
    b5 = g.branch(g.m("EqualEqual_IntInt", action(), 5))
    g.link(b2["else"], b5["execute"])
    lu = g.call(SYS, "LaunchURL", ins=[("URL", STRING)])
    g.link(g.get("DetailsUrl", STRING), lu["URL"])
    g.last = None
    b6 = g.branch(g.m("EqualEqual_IntInt", action(), 6))
    g.link(b5["else"], b6["execute"])
    c = g.call(ACTOR, "LinkMod", ins=[("ModId", INT), ("Folder", STRING)], target=ACTOR)
    g.link(owner(), c["self"])
    g.link(g.get("DetailsModId", INT), c["ModId"])
    g.link(g.get("DetailsLink", STRING), c["Folder"])

    # DetailsTick: open on a new details request; show the agent's answer for the latest one.
    g.section()
    g.custom_event("DetailsTick")
    g.branch(g.m("BooleanAND", g.get("BrowseOpen", BOOL), g.is_valid(owner()), ty=BOOL))
    seq = g.sequence(2)
    g.last = None
    nb = g.branch(g.m("NotEqual_IntInt", g.member(ACTOR, owner(), "LastDetailsId", INT), g.get("DetailsSeen", INT)))
    g.link(seq["then_0"], nb["execute"])
    g.set("DetailsSeen", INT, g.member(ACTOR, owner(), "LastDetailsId", INT))
    g.branch(g.m("BooleanAND", g.m("NotEqual_IntInt", g.get("DetailsSeen", INT), 0), g.not_(g.get("DetailsOpen", BOOL)), ty=BOOL))
    g.call(None, "OpenDetails")
    g.last = None
    op = g.branch(g.get("DetailsOpen", BOOL))
    g.link(seq["then_1"], op["execute"])
    seq2 = g.sequence(2)
    g.last = None
    ex, _ = g.load_slot("ModUpdater_Details", DETAILS, "Save Game Mod Updater Details", "Details")
    g.link(seq2["then_0"], ex["Condition"].links[0].node["execute"])  # DoesSaveGameExist
    g.last = None
    mine = g.m("BooleanAND", g.is_valid(g.get("Details", OBJ(DETAILS))),
               g.m("EqualEqual_IntInt", det("ForRequestId", INT), g.member(ACTOR, owner(), "LastDetailsId", INT)), ty=BOOL)
    b_mine = g.branch(mine)
    g.link(seq2["then_1"], b_mine["execute"])
    # Not answered yet: after 15 s, say the agent is not answering.
    g.last = None
    w = g.set("DetailsWait", INT, g.m("Add_IntInt", g.get("DetailsWait", INT), 1, out=INT))
    g.link(b_mine["else"], w["execute"])
    g.branch(g.m("GreaterEqual_IntInt", g.get("DetailsWait", INT), 60))
    txt("ReasonText", "Updater component not responding")
    # Loading / error / the mod.
    g.last = None
    s0 = g.branch(g.m("EqualEqual_IntInt", det("Status", INT), 0))
    g.link(b_mine["then"], s0["execute"])
    txt("TitleText", "Loading\u2026")
    g.last = None
    s2 = g.branch(g.m("EqualEqual_IntInt", det("Status", INT), 2))
    g.link(s0["else"], s2["execute"])
    txt("TitleText", "")
    txt("ReasonText", det("ErrorText", STRING))
    g.last = None
    t = txt("TitleText", det("Name", STRING))
    g.link(s2["else"], t["execute"])
    meta = g.concat(g.concat(g.concat(g.concat(g.concat(g.concat(g.concat("by ", det("Author", STRING)), "  \u00b7  v"),
                                                        det("Version", STRING)), "  \u00b7  updated "),
                                      det("Updated", STRING)), "  \u00b7  "), g.concat(det("Downloads", STRING), " downloads"))
    txt("MetaText", meta)
    txt("ShortText", det("ShortDesc", STRING))
    txt("DescText", det("Description", STRING))
    txt("ReasonText", det("ActionReason", STRING))
    g.set("DetailsAction", INT, det("Action", INT))
    g.set("DetailsModId", INT, det("ModId", INT))
    g.set("DetailsLink", STRING, det("LinkFolder", STRING))
    g.set("DetailsUrl", STRING, det("PageUrl", STRING))
    # Button label; "DOWNLOADING 42%" while downloading. Installed / downloading / queued cannot be clicked.
    pct = g.call(MATH, "FTrunc", ins=[("A", REAL)], outs=[("ReturnValue", INT)], pure=True)
    g.link(g.m("Multiply_DoubleDouble", det("Progress", REAL), 100, out=REAL, ty=REAL), pct["A"])
    tail = g.call(MATH, "SelectString", ins=[("A", STRING), ("B", STRING), ("bPickA", BOOL)], outs=[("ReturnValue", STRING)],
                  pure=True, defaults={"B": ""})
    g.link(g.concat(g.concat(" ", g.int_str(pct["ReturnValue"])), "%"), tail["A"])
    g.link(g.m("EqualEqual_IntInt", action(), 3), tail["bPickA"])
    label = g.concat(g.index(g.make_array(STRING, item_defaults=DETAIL_ACTIONS), STRING, action()), tail["ReturnValue"])
    sbt = g.call(TEXTBUTTON, "SetButtonText", ins=[("InButtonText", TEXT)], target=TEXTBUTTON)
    g.link(g.get("ActionButton", OBJ(TEXTBUTTON)), sbt["self"])
    g.link(g.to_text(label), sbt["InButtonText"])
    g.set_vis(g.get("ActionButton", OBJ(WIDGET)), "Visible")
    busy = g.m("BooleanOR", g.m("BooleanOR", g.m("EqualEqual_IntInt", action(), 1), g.m("EqualEqual_IntInt", action(), 3),
                                ty=BOOL), g.m("EqualEqual_IntInt", action(), 4), ty=BOOL)
    en = g.call(WIDGET, "SetIsEnabled", ins=[("bInIsEnabled", BOOL)], target=WIDGET)
    g.link(g.get("ActionButton", OBJ(WIDGET)), en["self"])
    g.link(g.not_(busy), en["bInIsEnabled"])
    # Required mods: one line each.
    g.set("DepsLines", STRING, default="")
    n = g.length(det("DepName", STRING.arr()), INT)
    loop = g.for_loop(0, g.m("Subtract_IntInt", n, 1, out=INT))
    g.last = None
    i = loop["Index"]
    line = g.concat(g.concat(g.index(det("DepName", STRING.arr()), STRING, i), "  ......  "),
                    g.concat(g.index(g.make_array(STRING, item_defaults=DEP_STATES), STRING,
                                     g.index(det("DepState", INT.arr()), INT, i)), "\n"))
    sl = g.set("DepsLines", STRING, g.concat(g.get("DepsLines", STRING), line))
    g.link(loop["LoopBody"], sl["execute"])
    g.last = None
    dt = txt("DepsText", g.get("DepsLines", STRING))
    g.link(loop["Completed"], dt["execute"])
    bd = g.branch(g.m("Greater_IntInt", n, 0))
    v1 = g.set_vis(g.get("DepsTitle", OBJ(WIDGET)), "HitTestInvisible")
    g.last = None
    v2 = g.set_vis(g.get("DepsTitle", OBJ(WIDGET)), "Collapsed")
    g.link(bd["else"], v2["execute"])
    g.join(v1["then"], v2["then"])
    # Picture: load only when the file changed.
    g.branch(g.m("NotEqual_StrStr", det("ImagePath", STRING), g.get("DetailsImage", STRING), ty=STRING, parent=STR))
    g.set("DetailsImage", STRING, det("ImagePath", STRING))
    hb = g.branch(g.m("NotEqual_StrStr", g.get("DetailsImage", STRING), "", ty=STRING, parent=STR))
    imp = g.call(RENDER, "ImportFileAsTexture2D", ins=[("WorldContextObject", OBJ(ncls("/Script/CoreUObject.Object"))),
                                                       ("Filename", STRING)], outs=[("ReturnValue", OBJ(TEX2D))])
    g.link(g.get("DetailsImage", STRING), imp["Filename"])
    setb = g.call(IMAGE, "SetBrushFromTexture", ins=[("Texture", OBJ(TEX2D)), ("bMatchSize", BOOL)], target=IMAGE,
                  defaults={"bMatchSize": "false"})
    g.link(g.get("BigImage", OBJ(IMAGE)), setb["self"])
    g.link(imp["ReturnValue"], setb["Texture"])
    g.set_vis(g.get("BigImage", OBJ(WIDGET)), "HitTestInvisible")
    g.last = None
    hh = g.set_vis(g.get("BigImage", OBJ(WIDGET)), "Hidden")
    g.link(hb["else"], hh["execute"])


def hide_tiles(g, tiles):
    loop = g.for_loop(0, g.m("Subtract_IntInt", g.length(tiles(), OBJ(TILE)), 1, out=INT))
    g.last = None
    cl = g.call(TILE, "Clear", target=TILE)
    g.link(loop["LoopBody"], cl["execute"])
    g.link(g.index(tiles(), OBJ(TILE), loop["Index"]), cl["self"])
    g.last = None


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
    # Changelog: a row with an update opens on a click anywhere but its buttons (RowHit). LogState: -1 no update (the
    # row does not open), 0 not loaded yet, 1 ready, 2 failed (opening it again retries).
    g.set("LogState", INT, item("ChangelogState", INT))
    can_open = lambda: g.m("GreaterEqual_IntInt", g.get("LogState", INT), 0)
    pick = lambda a, b, cond: g.call(MATH, "SelectString", ins=[("A", STRING), ("B", STRING), ("bPickA", BOOL)],
                                     outs=[("ReturnValue", STRING)], pure=True,
                                     defaults={k: v for k, v in (("A", a), ("B", b)) if v is not None})
    bo = g.branch(can_open())
    g.set_vis(g.get("RowHit", OBJ(BUTTON)), "Visible")
    hint = pick("- Hide changelog", "+ Show changelog", None)
    g.link(g.get("Expanded", BOOL), hint["bPickA"])
    g.set_text(g.get("LogHint", OBJ(TEXTBLOCK)), g.to_text(hint["ReturnValue"]))
    opens = g.set_vis(g.get("LogHint", OBJ(TEXTBLOCK)), "HitTestInvisible")
    g.last = None
    nh = g.set_vis(g.get("RowHit", OBJ(BUTTON)), "Collapsed")
    g.link(bo["else"], nh["execute"])
    closed = g.set_vis(g.get("LogHint", OBJ(TEXTBLOCK)), "Collapsed")
    g.join(opens["then"], closed["then"])
    bx = g.branch(g.m("BooleanAND", can_open(), g.get("Expanded", BOOL), ty=BOOL))
    log = pick("Loading changelog...", None, None)
    g.link(item("Changelog"), log["B"])
    g.link(g.m("EqualEqual_IntInt", g.get("LogState", INT), 0), log["bPickA"])
    g.set_text(g.get("ChangelogText", OBJ(TEXTBLOCK)), g.to_text(log["ReturnValue"]))
    shown = g.set_vis(g.get("ChangelogBox", OBJ(WIDGET)), "HitTestInvisible")
    g.last = None
    hidden = g.set_vis(g.get("ChangelogBox", OBJ(WIDGET)), "Collapsed")
    g.link(bx["else"], hidden["execute"])
    g.join(shown["then"], hidden["then"])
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
    g.bound_event("RowHit", "WBP_ModUpdateRow", "button")
    g.set("Expanded", BOOL, g.not_(g.get("Expanded", BOOL)))
    ask = g.branch(g.m("BooleanAND", g.get("Expanded", BOOL), g.m("NotEqual_IntInt", g.get("LogState", INT), 1), ty=BOOL))
    send(6)
    g.join(g.last["then"], ask["else"])
    g.call(None, "Refresh")  # open or close right away
    g.section()
    g.bound_event("PageButton", "WBP_ModUpdateRow", "menu")
    lu = g.call(SYS, "LaunchURL", ins=[("URL", STRING)])
    g.link(g.get("Url", STRING), lu["URL"])
    return g


# Short enough for the tile's text column (about 20 characters); the details view spells them out.
BADGES = ["", "INSTALLED", "UPDATE AVAILABLE", "DOWNLOADING", "QUEUED", "SITE ONLY", "INSTALLED (UNLINKED)"]
SORTS = ["Most downloaded", "Recently updated", "Newest", "Most liked", "Name"]
# ModWorkshop categories for PAYDAY 3 that hold PDML mods (id 0 = all). The API combines category_id with the PDML
# tag as "both"; a second tag would be "either", which is why this filters by category, not tag.
CATEGORIES = [("All categories", 0), ("Music", 872), ("Interface", 857), ("Audio", 882), ("Weapons", 862),
              ("World", 861), ("Misc", 877), ("Pickups", 881), ("Masks", 865), ("Equipment", 863),
              ("Characters", 867), ("Libraries", 876)]
TILE_FILL = [("ModName", STRING), ("Author", STRING), ("Downloads", STRING), ("ThumbPath", STRING), ("Badge", INT),
             ("Id", INT)]


def tile_graph():
    """One mod in the browse grid. The screen fills it from the catalog (Fill) or hides it past the list end (Clear)."""
    g = Graph(TILE)
    ev = g.custom_event("Fill", TILE_FILL)
    g.call(WIDGET, "SetVisibility", ins=[("InVisibility", VIS)], defaults={"InVisibility": "Visible"})
    g.set("ModId", INT, ev["Id"])
    g.set_text(g.get("NameText", OBJ(TEXTBLOCK)), g.to_text(ev["ModName"]))
    g.set_text(g.get("AuthorText", OBJ(TEXTBLOCK)), g.to_text(g.concat("by ", ev["Author"])))
    g.set_text(g.get("DownloadsText", OBJ(TEXTBLOCK)), g.to_text(g.concat(ev["Downloads"], " downloads")))
    label = g.index(g.make_array(STRING, item_defaults=BADGES), STRING, ev["Badge"])
    g.set_text(g.get("BadgeText", OBJ(TEXTBLOCK)), g.to_text(label))
    # A new picture only when the file changed (loading a PNG every refresh would be wasteful).
    g.branch(g.m("NotEqual_StrStr", ev["ThumbPath"], g.get("ThumbShown", STRING), ty=STRING, parent=STR))
    g.set("ThumbShown", STRING, ev["ThumbPath"])
    b = g.branch(g.m("NotEqual_StrStr", ev["ThumbPath"], "", ty=STRING, parent=STR))
    imp = g.call(RENDER, "ImportFileAsTexture2D", ins=[("WorldContextObject", OBJ(ncls("/Script/CoreUObject.Object"))),
                                                       ("Filename", STRING)], outs=[("ReturnValue", OBJ(TEX2D))])
    g.link(ev["ThumbPath"], imp["Filename"])
    setb = g.call(IMAGE, "SetBrushFromTexture", ins=[("Texture", OBJ(TEX2D)), ("bMatchSize", BOOL)], target=IMAGE,
                  defaults={"bMatchSize": "false"})
    g.link(g.get("Thumb", OBJ(IMAGE)), setb["self"])
    g.link(imp["ReturnValue"], setb["Texture"])
    g.set_vis(g.get("Thumb", OBJ(IMAGE)), "HitTestInvisible")
    g.last = None
    h = g.set_vis(g.get("Thumb", OBJ(IMAGE)), "Hidden")
    g.link(b["else"], h["execute"])

    g.section()
    g.custom_event("Clear")
    g.call(WIDGET, "SetVisibility", ins=[("InVisibility", VIS)], defaults={"InVisibility": "Hidden"})
    g.set("ModId", INT, default="0")

    g.section()
    g.bound_event("TileButton", "WBP_ModTile", "button")
    g.branch(g.m("BooleanAND", g.is_valid(g.get("Owner", OBJ(ACTOR))), g.m("Greater_IntInt", g.get("ModId", INT), 0), ty=BOOL))
    c = g.call(ACTOR, "ShowDetails", ins=[("ModId", INT)], target=ACTOR)
    g.link(g.get("Owner", OBJ(ACTOR)), c["self"])
    g.link(g.get("ModId", INT), c["ModId"])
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
    # Panels whose children get their slots at runtime (no slot objects in the paste).
    NO_SLOTS = {"UniformGridPanel"}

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


def layout_text(root, root_slot=()):
    """root_slot: (name, value) slot properties applied to the root where it is pasted (as the editor's own copy)."""
    out = []

    def emit(w):
        lines = [f'Begin Object Class={w.cls()} Name="{w.name}"']
        slot_kind = W.SLOT.get(w.kind)
        if w.kind in W.NO_SLOTS:
            assert not w.children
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
    pair = [f'Begin Object Class=/Script/UMGEditor.WidgetSlotPair Name="WidgetSlotPair_0"', f'   WidgetName="{root.name}"']
    pair += [f'   SlotPropertyNames({i})="{n}"' for i, (n, _) in enumerate(root_slot)]
    pair += [f'   SlotPropertyValues({i})="{v}"' for i, (_, v) in enumerate(root_slot)]
    out.insert(1, "\n".join(pair + ["End Object"]))
    return "\n".join(out) + "\n"


def row_layout():
    """One mod as a PDML-style card: green header strip with the name, body with status and the game's buttons, and
    the changelog below them when the row is open. RowHit lies behind the card and takes the clicks that miss the
    buttons, so everything over it except the buttons lets the mouse through."""
    through, inert = "Visibility=SelfHitTestInvisible", "Visibility=HitTestInvisible"
    bslot = ["VerticalAlignment=VAlign_Center", pad(12, 0, 0, 0)]
    fill = ["HorizontalAlignment=HAlign_Fill", "VerticalAlignment=VAlign_Fill"]
    info = W("VerticalBox", "InfoBox", [inert], ["Size=(SizeRule=Fill)", "VerticalAlignment=VAlign_Center"], [
        stext("StatusLine", "1.0 -> 1.1 - Update available", "SBZS_Body", color=GREEN, wrap=True),
        stext("NoteText", "", "SBZS_Description", wrap=True, slot=[pad(0, 4, 0, 0)]),
        stext("LogHint", "+ Show changelog", "SBZS_Description", slot=[pad(0, 4, 0, 0)]),
    ])
    # Fixed widths: at their own ~445 units the three buttons covered the end of the status line.
    body = W("HorizontalBox", "RowBox", [through], [], [
        info, sized(game_button("UpdateButton", "UPDATE"), 240, bslot),
        sized(game_button("IgnoreButton", "IGNORE"), 240, bslot),
        sized(game_button("PageButton", "MOD PAGE"), 240, bslot)])
    # No scroll box of its own: a long changelog makes the row taller and the list scrolls, wheel included.
    changelog = W("Border", "ChangelogBox", ["BrushColor=(R=0.0,G=0.015,B=0.012,A=0.9)", pad(16, 12, 16, 12),
                                             "Visibility=Collapsed"], [pad(0, 12, 0, 0)],
                  [stext("ChangelogText", "", "SBZS_Description", wrap=True)], var=True)
    header = border("HeaderStrip", STRIP, pad(16, 6, 16, 6), [], [stext("NameText", "://Mod name", "SBZS_Header3")])
    header.props.append(inert)
    card = border("CardBody", CARD, pad(16, 12, 16, 12), [], [W("VerticalBox", "BodyBox", [through], [], [body, changelog])])
    card.props.append(through)
    hit = W("Button", "RowHit", [framed_button_style(), "IsFocusable=False", "Visibility=Collapsed"], fill, var=True)
    return W("VerticalBox", "Card", [through], [], [
        W("Overlay", "CardStack", [through], [], [
            hit, W("VerticalBox", "CardBox", [through], fill + [pad(2, 2, 2, 2)], [header, card])]),
        W("Spacer", "CardGap", ["Size=(X=1.0,Y=12.0)", inert]),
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


def framed_button_style():
    """A button that draws nothing until hovered or pressed, then a white frame like the main menu's MENU button."""
    clear = "TintColor=(SpecifiedColor=(R=0.0,G=0.0,B=0.0,A=0.0))"
    # Hover: a dark box with a 2-unit white frame, like the game's MENU button. The frame takes the fill's opacity
    # (a clear fill hid it), so the fill is opaque; pressed tints it green. (DrawAs=Border without an image draws
    # nothing.)
    box = lambda rgb: (f"DrawAs=RoundedBox,TintColor=(SpecifiedColor=(R={rgb[0]},G={rgb[1]},B={rgb[2]},A=1.0)),"
                       "OutlineSettings=(Width=2.0,Color=(SpecifiedColor=(R=1.0,G=1.0,B=1.0,A=1.0)),"
                       "RoundingType=FixedRadius)")
    return (f"WidgetStyle=(Normal=(DrawAs=NoDrawType,{clear}),Hovered=({box((0.01, 0.03, 0.025))}),"
            f"Pressed=({box((0.04, 0.22, 0.14))}),"
            "NormalPadding=(Left=0,Top=0,Right=0,Bottom=0),PressedPadding=(Left=0,Top=0,Right=0,Bottom=0))")


def back_button():
    # The game's button only highlights its text; BackHit covers the Esc key and the text, outlined on hover like the
    # main menu's MENU button. The game button inside still answers Esc (its action input) but not the mouse.
    return W("Button", "BackHit", [framed_button_style()], canvas(110, -56, 0, 0, (0, 1, 0, 1), (0, 1), auto=True), [
        W(GAME_ACTIONBUTTON, "BackButton", [f"ButtonText={loc('Back', 'BACK')}", 'ActionInput="UI_Cancel"',
                                            "Visibility=HitTestInvisible"], [pad(10, 6, 14, 6)], var=True)], var=True)


def screen_layout():
    header = W("VerticalBox", "Header", [], canvas(120, 70, 0, 0, auto=True), [
        stext("TerminalText", "<<CONNECT: MODUPDATER:://CHECK::USR$ROOT>>", "SBZS_Small", color=GREEN, var=False),
        W(SCREENTITLE, "ScreenTitle", [f"TitleText={loc('ScreenTitle', 'MOD UPDATES')}"],
          [pad(-96, 6, 0, 0), "HorizontalAlignment=HAlign_Left"]),  # the game widget pads its text ~96 units
        stext("SummaryText", "Checking for updates...", "SBZS_Body", color=GREEN, slot=[pad(0, 10, 0, 0)]),
        stext("BannerText", "", "SBZS_Body_Important", color=(1.0, 0.78, 0.2), slot=[pad(0, 4, 0, 0)]),
    ])
    rows = W("ScrollBox", "RowsScroll", [], canvas(120, 320, 120, 150, (0, 0, 1, 1)),
             [W("VerticalBox", "RowsBox", [], [], var=True)])
    back = back_button()
    # Right, level with the "INSTALLED MODS" tab: the bottom centre is the game's own bar (party / settings)
    # and the top right is the game's player badge.
    update_all = game_button("UpdateAllButton", "UPDATE ALL", canvas(-120, 222, 0, 0, (1, 0, 1, 0), (1, 0), auto=True))
    hint = stext("HintText", "Updates are installed the next time PAYDAY 3 starts.", "SBZS_Description", var=False,
                 slot=canvas(-120, -66, 0, 0, (1, 1, 1, 1), (1, 1), auto=True))
    backdrop = image("Backdrop", (0.0, 0.015, 0.012, 0.86), canvas(0, 0, 0, 0, (0, 0, 1, 1)))
    layer = browse_layer()
    layer.slot = canvas(0, 0, 0, 0, (0, 0, 1, 1))
    return W("CanvasPanel", "Root", [], [], [backdrop] + corner_brackets() + [header, rows, layer, back, update_all, hint])


def tile_layout():
    """One mod in the browse grid, boxed like a PDML Mod Manager card: thin green frame, picture left, text right."""
    clear = "TintColor=(SpecifiedColor=(R=1.0,G=1.0,B=1.0,A=0.0))"
    style = (f"WidgetStyle=(Normal=({clear}),Hovered=(TintColor=(SpecifiedColor=(R={GREEN[0]},G={GREEN[1]},B={GREEN[2]},A=0.35))),"
             f"Pressed=(TintColor=(SpecifiedColor=(R={GREEN[0]},G={GREEN[1]},B={GREEN[2]},A=0.55))),"
             "NormalPadding=(Left=0,Top=0,Right=0,Bottom=0),PressedPadding=(Left=0,Top=0,Right=0,Bottom=0))")
    fill = ["HorizontalAlignment=HAlign_Fill", "VerticalAlignment=VAlign_Fill"]
    thumb = W("SizeBox", "ThumbBox", ["WidthOverride=192.0", "HeightOverride=108.0", "bOverride_WidthOverride=True",
                                      "bOverride_HeightOverride=True"], ["VerticalAlignment=VAlign_Top"], [
        W("Overlay", "ThumbOverlay", [], [], [
            image("ThumbBack", (0.03, 0.09, 0.07, 1.0), fill),
            W("Image", "Thumb", ["ColorAndOpacity=(R=1.0,G=1.0,B=1.0,A=1.0)", "Visibility=Hidden"], fill, var=True)])])
    text = W("VerticalBox", "TileText", [], ["Size=(SizeRule=Fill)", pad(12, 0, 0, 0)], [
        stext("NameText", "Mod name", "SBZS_Body", wrap=True),
        stext("AuthorText", "by author", "SBZS_Description", slot=[pad(0, 4, 0, 0)]),
        stext("DownloadsText", "0 downloads", "SBZS_Description"),
        stext("BadgeText", "", "SBZS_Small", color=GREEN, wrap=True, slot=[pad(0, 6, 0, 0)]),
    ])
    body = border("TileBody", (0.015, 0.05, 0.04, 0.80), pad(10, 10, 10, 10), fill,
                  [W("HorizontalBox", "TileRow", [], [], [thumb, text])])
    frame = border("TileFrame", (GREEN[0], GREEN[1], GREEN[2], 0.35), pad(1, 1, 1, 1), fill + [pad(0, 0, 0, 0)], [body])
    return W("Button", "TileButton", [style, "IsFocusable=False", "Clipping=ClipToBounds"], [], [frame], var=True)


def sized(widget, width, slot):
    """The game's buttons are ~445 units wide; a SizeBox keeps a row of them on screen."""
    return W("SizeBox", f"{widget.name}Size", [f"WidthOverride={width}.0", "bOverride_WidthOverride=True"], slot, [widget])


# Dark box, white text: the default white box made typed text hard to read.
WHITE = "(SpecifiedColor=(R=1.0,G=1.0,B=1.0,A=1.0))"
SEARCH_STYLE = ("WidgetStyle=(BackgroundColor=(SpecifiedColor=(R=0.015,G=0.05,B=0.04,A=0.95)),"
                f"ForegroundColor={WHITE},FocusedForegroundColor={WHITE})")

FILL_LAYOUT = ("(Offsets=(Left=0.000000,Top=0.000000,Right=0.000000,Bottom=0.000000),"
               "Anchors=(Minimum=(X=0.000000,Y=0.000000),Maximum=(X=1.000000,Y=1.000000)),Alignment=(X=0.000000,Y=0.000000))")


def pick_box(name, prefix, labels, cols, left, width=300):
    """A dark box of the game's buttons in rows of `cols`, closed until its button opens it."""
    rows = []
    for r in range(0, len(labels), cols):
        rows.append(W("HorizontalBox", f"{name}Row{r // cols}", [], [pad(0, 0, 0, 6)], [
            sized(game_button(f"{prefix}{i}", labels[i]), width, [pad(0 if i % cols == 0 else 8, 0, 0, 0)])
            for i in range(r, min(r + cols, len(labels)))]))
    return W("Border", name, ["BrushColor=(R=0.0,G=0.03,B=0.025,A=0.97)", "Padding=(Left=10,Top=10,Right=10,Bottom=4)",
                              "Visibility=Collapsed"],
             ["HorizontalAlignment=HAlign_Left", "VerticalAlignment=VAlign_Top", pad(left, 0, 0, 0)],
             [W("VerticalBox", f"{name}Rows", [], [], rows)], var=True)


def browse_layer():
    """Tabs and the Browse panel: one full-screen layer pasted into the screen's Root canvas (anchors: fill)."""
    mid = ["VerticalAlignment=VAlign_Center"]
    tabs = W("HorizontalBox", "Tabs", [], canvas(120, 222, 0, 0, auto=True), [
        game_button("InstalledTab", "INSTALLED MODS", mid), game_button("BrowseTab", "BROWSE MODWORKSHOP", mid + [pad(12, 0, 0, 0)])])
    search = W("SizeBox", "SearchSize", ["WidthOverride=440.0", "bOverride_WidthOverride=True"], mid, [
        W("EditableTextBox", "SearchBox", [f"HintText={loc('SearchHint', 'Search PDML mods, then press Enter')}",
                                            SEARCH_STYLE], [], var=True)])
    controls = W("HorizontalBox", "Controls", [], [pad(0, 0, 0, 10)], [
        search,
        sized(game_button("SortButton", SORTS[0].upper()), 300, mid + [pad(16, 0, 0, 0)]),
        sized(game_button("CategoryButton", CATEGORIES[0][0].upper()), 300, mid + [pad(16, 0, 0, 0)]),
        W("Spacer", "ControlsGap", [], ["Size=(SizeRule=Fill)"]),
        sized(game_button("PrevButton", "PREV"), 180, mid),
        stext("PageText", "Page 1 of 1", "SBZS_Body", slot=mid + [pad(12, 0, 12, 0)]),
        sized(game_button("NextButton", "NEXT"), 180, mid),
    ])
    message = W("HorizontalBox", "MessageRow", [], [pad(0, 0, 0, 6)], [
        stext("BrowseMessage", "", "SBZS_Body_Important", color=(1.0, 0.78, 0.2), slot=mid),
        W(GAME_TEXTBUTTON, "RetryButton", [f"DefaultTextValue={loc('RetryButton', 'RETRY')}", "Visibility=Collapsed"],
          mid + [pad(16, 0, 0, 0)], var=True)])
    grid = W("UniformGridPanel", "TileGrid", ["SlotPadding=(Left=6.0,Top=6.0,Right=6.0,Bottom=6.0)"], ["Size=(SizeRule=Fill)"],
             var=True)
    grid.slot = ["HorizontalAlignment=HAlign_Fill", "VerticalAlignment=VAlign_Fill"]
    # The boxes open over the tiles, under their buttons (the search box is 440 wide, each button 300 + 16 gap).
    area = W("Overlay", "GridArea", [], ["Size=(SizeRule=Fill)"], [
        grid,
        pick_box("SortPick", "SortOpt", [x.upper() for x in SORTS], 1, 456),
        pick_box("CatPick", "CatOpt", [n.upper() for n, _ in CATEGORIES], 3, 772, 270)])
    panel = W("VerticalBox", "BrowsePanel", ["Visibility=Collapsed"], canvas(120, 290, 120, 150, (0, 0, 1, 1)),
              [controls, message, area], var=True)
    return W("CanvasPanel", "BrowseLayer", ["Visibility=SelfHitTestInvisible"], [], [tabs, panel, details_panel()])


DETAIL_ACTIONS = ["DOWNLOAD", "INSTALLED", "UPDATE", "DOWNLOADING", "QUEUED FOR NEXT LAUNCH", "OPEN MOD PAGE",
                  "LINK TO THIS PAGE"]
DEP_STATES = ["installed", "will be downloaded too", "must be installed from the site", "installed (not linked)"]


def details_panel():
    """One mod: big picture and required mods on the left; name, facts, the action button and the description on
    the right. Same place as BrowsePanel; the screen shows one or the other."""
    mid = ["VerticalAlignment=VAlign_Center"]
    fill = ["HorizontalAlignment=HAlign_Fill", "VerticalAlignment=VAlign_Fill"]
    top = W("HorizontalBox", "DetailsTop", [], [pad(0, 0, 0, 10)], [
        sized(game_button("BackButton2", "BACK TO LIST"), 300, mid)])
    big = W("SizeBox", "BigThumb", ["WidthOverride=640.0", "HeightOverride=360.0", "bOverride_WidthOverride=True",
                                    "bOverride_HeightOverride=True"], [], [
        W("Overlay", "BigThumbOverlay", [], [], [
            image("BigThumbBack", (0.03, 0.09, 0.07, 1.0), fill),
            W("Image", "BigImage", ["ColorAndOpacity=(R=1.0,G=1.0,B=1.0,A=1.0)", "Visibility=Hidden"], fill, var=True)])])
    left = W("VerticalBox", "DetailsLeft", [], [], [
        big,
        stext("DepsTitle", "REQUIRED MODS", "SBZS_Small", color=GREEN, slot=[pad(0, 14, 0, 4)]),
        stext("DepsText", "", "SBZS_Description", wrap=True)])
    actions = W("HorizontalBox", "ActionRow", [], [pad(0, 14, 0, 4)], [
        sized(game_button("ActionButton", "DOWNLOAD"), 420, mid),
        sized(game_button("PageButton2", "MOD PAGE"), 260, mid + [pad(12, 0, 0, 0)])])
    right = W("VerticalBox", "DetailsRight", [], ["Size=(SizeRule=Fill)", pad(28, 0, 0, 0)], [
        stext("TitleText", "", "SBZS_Header3", wrap=True),
        stext("MetaText", "", "SBZS_Description", slot=[pad(0, 4, 0, 0)]),
        stext("ShortText", "", "SBZS_Body", wrap=True, slot=[pad(0, 10, 0, 0)]),
        actions,
        stext("ReasonText", "", "SBZS_Body_Important", color=(1.0, 0.78, 0.2), wrap=True),
        W("ScrollBox", "DescScroll", [], ["Size=(SizeRule=Fill)", pad(0, 12, 0, 0)], [
            stext("DescText", "", "SBZS_Description", wrap=True)])])
    body = W("HorizontalBox", "DetailsBody", [], ["Size=(SizeRule=Fill)"], [left, right])
    return W("VerticalBox", "DetailsPanel", ["Visibility=Collapsed"], canvas(120, 290, 120, 150, (0, 0, 1, 1)),
             [top, body], var=True)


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
             "graph_toast.t3d": toast_graph().text(), "layout_tile.t3d": layout_text(tile_layout()),
             "graph_tile.t3d": tile_graph().text(),
             "layout_browse.t3d": layout_text(browse_layer(), [("LayoutData", FILL_LAYOUT)]),
             "layout_back.t3d": layout_text(back_button(), [tuple(x.split("=", 1)) for x in back_button().slot])}
    for name, body in files.items():
        with open(os.path.join(OUT, name), "w", encoding="utf-8", newline="\r\n") as f:
            f.write(body)
        print(name, body.count("Begin Object"), "objects")
