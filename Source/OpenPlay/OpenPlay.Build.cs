using UnrealBuildTool;

/// <summary>Open Play for the engine: the subsystem, the Blueprint nodes and the network of the engine.</summary>
public class OpenPlay : ModuleRules
{
	public OpenPlay(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"DeveloperSettings",
			"Engine",
			"OpenPlayCore",
		});
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"HTTP",
			"WebSockets",
		});
	}
}
