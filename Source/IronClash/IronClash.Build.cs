using UnrealBuildTool;

public class IronClash : ModuleRules
{
	public IronClash(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Core/ and Presentation/ files use file-local helpers with the same names.
		bUseUnity = false;
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "AudioMixer" });
		PrivateDependencyModuleNames.AddRange(new string[] { "EngineSettings", "Slate", "SlateCore", "PhysicsCore", "RenderCore", "RHI" });
	}
}
