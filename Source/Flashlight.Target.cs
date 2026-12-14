using UnrealBuildTool;
public class FlashlightTarget : TargetRules
{
	public FlashlightTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Flashlight");
	}
}
