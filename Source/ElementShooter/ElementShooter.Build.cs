// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ElementShooter : ModuleRules
{
	public ElementShooter(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"UMG",
			"Slate",
			"OnlineSubsystemSteam",
			"OnlineSubsystem", 
			"Niagara",
			"PhysicsCore",
			"MultiplayerSessions",
		});

		PrivateDependencyModuleNames.AddRange(new string[] { });

		PublicIncludePaths.AddRange(new string[] {
			"ElementShooter",
			"ElementShooter/Variant_Platforming",
			"ElementShooter/Variant_Platforming/Animation",
			"ElementShooter/Variant_Combat",
			"ElementShooter/Variant_Combat/AI",
			"ElementShooter/Variant_Combat/Animation",
			"ElementShooter/Variant_Combat/Gameplay",
			"ElementShooter/Variant_Combat/Interfaces",
			"ElementShooter/Variant_Combat/UI",
			"ElementShooter/Variant_SideScrolling",
			"ElementShooter/Variant_SideScrolling/AI",
			"ElementShooter/Variant_SideScrolling/Gameplay",
			"ElementShooter/Variant_SideScrolling/Interfaces",
			"ElementShooter/Variant_SideScrolling/UI"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
