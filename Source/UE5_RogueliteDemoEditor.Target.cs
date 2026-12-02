using UnrealBuildTool;
using System.Collections.Generic;

public class UE5_RogueliteDemoEditorTarget : TargetRules
{
	public UE5_RogueliteDemoEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("TP_ThirdPerson");
	}
}
