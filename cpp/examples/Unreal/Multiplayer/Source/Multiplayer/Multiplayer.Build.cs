// Build rules for the Michitai Multiplayer runtime module.
// Deliberately desktop-first: FHttpModule plus engine JSON only — no cpr,
// no libcurl, no editor dependencies. Nothing in this module is editor-only,
// so shipping builds carry exactly what they use.

using UnrealBuildTool;

public class Multiplayer : ModuleRules
{
	public Multiplayer(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"HTTP",
			"Json",
			"WebSockets",
			"Sockets",
			"Networking"
		});
	}
}
