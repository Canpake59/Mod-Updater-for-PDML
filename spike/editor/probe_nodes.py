# Writes bare node text (no pins) for every function the menu mod needs; paste into a graph to get full pin lists.
import uuid
SETTINGS = "/Script/Engine.BlueprintGeneratedClass'/PDML/Blueprints/Settings/BPFL_PDML_Settings.BPFL_PDML_Settings_C'"
LOADER = "/Script/Engine.BlueprintGeneratedClass'/PDML/Blueprints/Utilities/BPFL_ModLoader.BPFL_ModLoader_C'"
def cls(p): return f"/Script/CoreUObject.Class'{p}'"
calls = [
    (SETTINGS, "GetKeybindSettingValue"), (SETTINGS, "GetToggleSettingValue"), (SETTINGS, "IsChordDown"),
    (SETTINGS, "GetModLoaderManager"), (LOADER, "GetModLoaderManager"),
    (cls("/Script/Engine.KismetSystemLibrary"), "LaunchURL"), (cls("/Script/Engine.KismetSystemLibrary"), "K2_SetTimer"),
    (cls("/Script/Engine.KismetMathLibrary"), "Now"), (cls("/Script/Engine.KismetMathLibrary"), "ToUnixTimestamp"),
    (cls("/Script/UMG.TextBlock"), "SetText"), (cls("/Script/UMG.PanelWidget"), "ClearChildren"),
    (cls("/Script/UMG.PanelWidget"), "AddChild"), (cls("/Script/Engine.KismetTextLibrary"), "Conv_StringToText"),
    (cls("/Script/UMG.Widget"), "SetVisibility"), (cls("/Script/UMG.UserWidget"), "AddToViewport"),
    (cls("/Script/Engine.GameplayStatics"), "GetPlayerController"), (cls("/Script/Engine.GameplayStatics"), "CreateSaveGameObject"),
    (cls("/Script/Engine.GameplayStatics"), "DoesSaveGameExist"),
]
out = []
for i, (parent, name) in enumerate(calls):
    out.append(f'''Begin Object Class=/Script/BlueprintGraph.K2Node_CallFunction Name="K2Node_CallFunction_{i}"
   FunctionReference=(MemberParent="{parent}",MemberName="{name}")
   NodePosX={(i % 6) * 400}
   NodePosY={(i // 6) * 300}
   NodeGuid={uuid.uuid4().hex.upper()}
End Object''')
out.append(f'''Begin Object Class=/Script/UMGEditor.K2Node_CreateWidget Name="K2Node_CreateWidget_0"
   NodePosX=0
   NodePosY=1000
   NodeGuid={uuid.uuid4().hex.upper()}
End Object''')
open("F:/PD3ModUpdater/spike/editor/probe_nodes.t3d", "w", encoding="utf-8", newline="\r\n").write("\n".join(out) + "\n")
