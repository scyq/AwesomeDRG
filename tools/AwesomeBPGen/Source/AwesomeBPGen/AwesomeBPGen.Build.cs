using UnrealBuildTool;

public class AwesomeBPGen : ModuleRules
{
	public AwesomeBPGen(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp17;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"Json",
			});

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"AssetRegistry",
				"AssetTools",
				"BlueprintGraph",
				"InputCore",
				"Kismet",
				"KismetCompiler",
				"Slate",
				"SlateCore",
				"UnrealEd",
			});
	}
}
