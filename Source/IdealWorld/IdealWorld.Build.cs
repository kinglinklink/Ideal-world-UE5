using System.IO;
using UnrealBuildTool;

public class IdealWorld : ModuleRules
{
	public IdealWorld(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// The engine-free core shares this module. Unity builds paste those
		// files onto ones that include Unreal headers, and the macros then
		// rename core symbols. Compile every file on its own.
		bUseUnity = false;

		// UE 5.8 does not put the module root on the include path unless a
		// Public/ folder exists. IdealWorld.h lives in that root, and the
		// engine-free core lives in Core/, so list both. Private paths are
		// what this module's own cpp files search; public paths are kept so
		// the same headers stay visible if another module depends on us.
		// BuildSettingsVersion.Latest leaves bLegacyPublicIncludePaths false,
		// which is correct: engine headers are included from their Public
		// folder ("GameFramework/Actor.h"), not by bare filename.
		string[] HeaderDirs = new string[]
		{
			ModuleDirectory,
			Path.Combine(ModuleDirectory, "Core"),
			Path.Combine(ModuleDirectory, "Game"),
			Path.Combine(ModuleDirectory, "UI"),
		};
		foreach (string Dir in HeaderDirs)
		{
			PublicIncludePaths.Add(Dir);
			PrivateIncludePaths.Add(Dir);
		}

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"PhysicsCore",
			"ProceduralMeshComponent",
			"Slate",
			"SlateCore",
			"ImageWrapper",
			"RenderCore",
			"ApplicationCore",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Chaos",
			"Json",
		});
	}
}
