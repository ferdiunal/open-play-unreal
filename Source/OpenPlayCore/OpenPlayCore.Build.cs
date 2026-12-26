using UnrealBuildTool;

/// <summary>The part of the SDK that knows nothing about the engine. It is plain C++20 and is tested without it.</summary>
public class OpenPlayCore : ModuleRules
{
	public OpenPlayCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		// Every file is compiled on its own, as in the tests of the core.
		bUseUnity = false;

		// Only OpenPlayCoreModule.cpp, which registers the module, needs the engine.
		PrivateDependencyModuleNames.Add("Core");
		PrivateDefinitions.Add("OPENPLAY_ENGINE_MODULE=1");
	}
}
