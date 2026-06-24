using UnrealBuildTool;

public class DiffusePBRGeneratorDevHost : ModuleRules
{
	public DiffusePBRGeneratorDevHost(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.Add("Core");
	}
}
