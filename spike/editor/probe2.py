import uuid
G = lambda: uuid.uuid4().hex.upper()
SETTINGS = "/Script/Engine.BlueprintGeneratedClass'/PDML/Blueprints/Settings/BPFL_PDML_Settings.BPFL_PDML_Settings_C'"
STATE = "/Script/Engine.BlueprintGeneratedClass'/ModUpdater/SaveGame_ModUpdater_State.SaveGame_ModUpdater_State_C'"
parts = [
f'''Begin Object Class=/Script/BlueprintGraph.K2Node_CallFunction Name="K2Node_CallFunction_50"
   FunctionReference=(MemberParent="{SETTINGS}",MemberName="GetCategoryNameFromModName")
   NodePosX=0
   NodePosY=1400
   NodeGuid={G()}
End Object''',
f'''Begin Object Class=/Script/BlueprintGraph.K2Node_DynamicCast Name="K2Node_DynamicCast_0"
   TargetType="{STATE}"
   NodePosX=400
   NodePosY=1400
   NodeGuid={G()}
End Object''',
f'''Begin Object Class=/Script/BlueprintGraph.K2Node_MacroInstance Name="K2Node_MacroInstance_0"
   MacroGraphReference=(MacroGraph="/Script/Engine.EdGraph'/Engine/EditorBlueprintResources/StandardMacros.StandardMacros:ForLoop'",GraphBlueprint="/Script/Engine.Blueprint'/Engine/EditorBlueprintResources/StandardMacros.StandardMacros'")
   NodePosX=800
   NodePosY=1400
   NodeGuid={G()}
End Object''',
f'''Begin Object Class=/Script/BlueprintGraph.K2Node_GetArrayItem Name="K2Node_GetArrayItem_0"
   NodePosX=1200
   NodePosY=1400
   NodeGuid={G()}
End Object''',
f'''Begin Object Class=/Script/BlueprintGraph.K2Node_BreakStruct Name="K2Node_BreakStruct_0"
   StructType="/Script/CoreUObject.ScriptStruct'/Script/Slate.InputChord'"
   NodePosX=0
   NodePosY=1700
   NodeGuid={G()}
End Object''',
f'''Begin Object Class=/Script/BlueprintGraph.K2Node_CallFunction Name="K2Node_CallFunction_51"
   FunctionReference=(MemberParent="/Script/CoreUObject.Class'/Script/Engine.KismetInputLibrary'",MemberName="Key_GetDisplayName")
   NodePosX=400
   NodePosY=1700
   NodeGuid={G()}
End Object''',
f'''Begin Object Class=/Script/BlueprintGraph.K2Node_CallArrayFunction Name="K2Node_CallArrayFunction_0"
   FunctionReference=(MemberParent="/Script/CoreUObject.Class'/Script/Engine.KismetArrayLibrary'",MemberName="Array_Length")
   NodePosX=800
   NodePosY=1700
   NodeGuid={G()}
End Object''',
f'''Begin Object Class=/Script/BlueprintGraph.K2Node_MakeArray Name="K2Node_MakeArray_0"
   NodePosX=1200
   NodePosY=1700
   NodeGuid={G()}
End Object''',
f'''Begin Object Class=/Script/BlueprintGraph.K2Node_VariableGet Name="K2Node_VariableGet_0"
   VariableReference=(MemberParent="{STATE}",MemberName="Summary")
   NodePosX=0
   NodePosY=2000
   NodeGuid={G()}
End Object''',
f'''Begin Object Class=/Script/BlueprintGraph.K2Node_VariableSet Name="K2Node_VariableSet_0"
   VariableReference=(MemberName="Acked",bSelfContext=True)
   NodePosX=400
   NodePosY=2000
   NodeGuid={G()}
End Object''',
f'''Begin Object Class=/Script/BlueprintGraph.K2Node_ExecutionSequence Name="K2Node_ExecutionSequence_0"
   NodePosX=800
   NodePosY=2000
   NodeGuid={G()}
End Object''',
]
open("F:/PD3ModUpdater/spike/editor/probe2.t3d", "w", encoding="utf-8", newline="\r\n").write("\n".join(parts) + "\n")
