using UnrealBuildTool;
using System.Collections.Generic;

public class UE5_RogueliteDemoTarget : TargetRules
{
	public UE5_RogueliteDemoTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("TP_ThirdPerson");
	}
}
