using UnrealBuildTool;
public class StationForge : ModuleRules
{
    public StationForge(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new [] { "Core", "CoreUObject", "Engine", "InputCore", "SpanWalkway", "TwinLatch", "SpanStress" });
        PrivateDependencyModuleNames.AddRange(new [] { "UnrealEd", "BlueprintGraph", "Kismet", "KismetCompiler", "AssetRegistry", "GraphEditor", "SlateCore", "Slate" });
    }
}
