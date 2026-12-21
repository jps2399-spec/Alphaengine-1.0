// Copyright Forgeworks Studio. Built on Unreal Engine; use is governed by the Unreal Engine EULA in LICENSE.txt.

using UnrealBuildTool;

public class AIConnect : ModuleRules
{
	public AIConnect(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"ApplicationCore",
				"Core",
				"CoreUObject",
				"DeveloperSettings",
				"Engine",
				"ModelContextProtocol",
				"ModelContextProtocolEngine",
				"Settings",
				"Slate",
				"SlateCore",
				"ToolMenus",
				"UnrealEd"
			});
	}
}
