using UnrealBuildTool;

public class DiffusePBRGeneratorEditor : ModuleRules
{
	public DiffusePBRGeneratorEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DeveloperSettings"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"UnrealEd",
			"AssetTools",
			"ContentBrowser",
			"ToolMenus",
			"ImageCore",
			"EditorFramework",
			"Projects",
			"InputCore",
			"Slate",
			"SlateCore",
			"ApplicationCore",
			"RenderCore"
		});
	}
}
