using UnrealBuildTool;
using System.Collections.Generic;

public class DiffusePBRGeneratorDevHostEditorTarget : TargetRules
{
	public DiffusePBRGeneratorDevHostEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("DiffusePBRGeneratorDevHost");
	}
}
